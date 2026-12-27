//! Test V: union the verified projected silhouettes between actual draws.
//! Ignore harmless state changes, but never move a shadow past another
//! framebuffer operation. The native projected geometry follows the scene.
use super::{frame::Frame, shaders::Program, state};
use crate::{cmd::{Cmd, Vertex}, gl::*};

const PAD: u32 = 3; // native game pixels; bilinear 9-tap tent radius 1.5

#[derive(Default)]
pub(super) struct ProjectedShadows {
    fbo: u32,
    texture: u32,
    size: (u32, u32),
    disabled: bool,
    vertices: Vec<f32>,
    clip: [u32; 4],
    alpha_write: bool,
    runs: u64,
    triangles: u64,
    pixels: u64,
}

// These commands only change logical state (not framebuffer contents).
// The mask geometry is already alpha/depth/chroma-independent; the clip
// and alpha write are captured separately. Everything else is a barrier.
pub(super) fn state_only(c: &Cmd) -> bool {
    use Cmd::*;
    matches!(c, ColorCombine(_) | AlphaCombine(_) | ConstantColor(_) |
        AlphaBlend(_) | DepthMode(_) | DepthFunc(_) | DepthMask(_) |
        ChromaMode(_) | ChromaValue(_) | FogMode(_) | FogColor(_) |
        FogTable(_) | Gamma(_) | TexCombine(_) | TexFilter(..) |
        TexClamp(..) | TexSource(_) | MipMap(..) | LodBias(_) |
        AlphaTest(_) | DepthBias(_) | Clip(_) | ColorMask(..))
}

fn bounds(xy: &[f32], clip: [u32; 4], w: u32, h: u32) -> Option<[u32; 4]> {
    let (mut lo, mut hi) = ([f32::INFINITY; 2], [f32::NEG_INFINITY; 2]);
    for v in xy.chunks_exact(2) {
        for k in 0..2 {
            lo[k] = lo[k].min(v[k]);
            hi[k] = hi[k].max(v[k]);
        }
    }
    let p = PAD as f32;
    let r = [
        ((lo[0]-p).floor().max(0.0) as u32).max(clip[0].min(w)),
        ((lo[1]-p).floor().max(0.0) as u32).max(clip[1].min(h)),
        ((hi[0]+p).ceil().max(0.0) as u32).min(clip[2].min(w)),
        ((hi[1]+p).ceil().max(0.0) as u32).min(clip[3].min(h)),
    ];
    (r[2] > r[0] && r[3] > r[1]).then_some(r)
}

impl ProjectedShadows {
    pub(super) fn pending(&self) -> bool { !self.vertices.is_empty() }

    pub(super) fn compatible(&self, clip: [u32; 4], alpha_write: bool) -> bool {
        !self.pending() || (self.clip == clip && self.alpha_write == alpha_write)
    }

    // Allocate before accepting any triangles, so an unavailable FBO
    // selects native shadows for the whole session, not alternating draws.
    pub(super) unsafe fn prepare(&mut self, gl: &Gl, f: &Frame) -> bool {
        if self.disabled { return false; }
        if self.fbo != 0 && self.size == (f.ow, f.oh) { return true; }
        unsafe {
            if self.fbo == 0 {
                (gl.GenFramebuffers)(1, &mut self.fbo);
                (gl.GenTextures)(1, &mut self.texture);
            }
            (gl.ActiveTexture)(TEXTURE0 + 1);
            (gl.BindTexture)(TEXTURE_2D, self.texture);
            (gl.TexImage2D)(TEXTURE_2D, 0, RGBA8 as i32, f.ow as i32, f.oh as i32,
                0, RGBA, UNSIGNED_BYTE, std::ptr::null());
            (gl.TexParameteri)(TEXTURE_2D, TEXTURE_MIN_FILTER, LINEAR);
            (gl.TexParameteri)(TEXTURE_2D, TEXTURE_MAG_FILTER, LINEAR);
            (gl.TexParameteri)(TEXTURE_2D, TEXTURE_WRAP_S, CLAMP_TO_EDGE);
            (gl.TexParameteri)(TEXTURE_2D, TEXTURE_WRAP_T, CLAMP_TO_EDGE);
            (gl.BindFramebuffer)(FRAMEBUFFER, self.fbo);
            (gl.FramebufferTexture2D)(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, self.texture, 0);
            let ok = self.fbo != 0 && self.texture != 0 &&
                (gl.CheckFramebufferStatus)(FRAMEBUFFER) == FRAMEBUFFER_COMPLETE;
            f.bind_back(gl);
            (gl.BindTexture)(TEXTURE_2D, 0);
            (gl.ActiveTexture)(TEXTURE0);
            if !ok {
                self.disabled = true;
                crate::log::log!("SCORCHED_PROJECTED_SHADOWS unavailable=fbo fallback=native");
                return false;
            }
        }
        self.size = (f.ow, f.oh);
        crate::log::log!("SCORCHED_PROJECTED_SHADOWS ready={}x{} opacity=0.72 penumbra=1.5-native-pixels",
            f.ow, f.oh);
        true
    }

    pub(super) fn add(&mut self, t: &[Vertex; 3], clip: [u32;4], alpha_write: bool) {
        debug_assert!(!self.pending() || (self.clip == clip && self.alpha_write == alpha_write));
        self.clip = clip;
        self.alpha_write = alpha_write;
        for v in t { self.vertices.extend_from_slice(&[v.x, v.y]); }
    }

    // Only the silhouettes of all consecutive certified shadow triangles
    // enter this mask. Overlap is idempotent (opaque white, no blending).
    pub(super) unsafe fn flush(&mut self, gl: &Gl, f: &Frame, vbo: u32,
                               coverage: &Program, composite: &Program) {
        if !self.pending() { return; }
        let Some(rect) = bounds(&self.vertices, self.clip, f.w, f.h) else {
            self.vertices.clear();
            return;
        };
        let guard = [
            rect[0].saturating_sub(PAD), rect[1].saturating_sub(PAD),
            rect[2].saturating_add(PAD).min(f.w), rect[3].saturating_add(PAD).min(f.h),
        ];
        unsafe {
            (gl.BindFramebuffer)(FRAMEBUFFER, self.fbo);
            (gl.Viewport)(0, 0, f.ow as i32, f.oh as i32);
            (gl.Disable)(DEPTH_TEST);
            (gl.DepthMask)(0);
            (gl.Disable)(BLEND);
            (gl.ColorMask)(1, 1, 1, 1);
            state::scissor(gl, guard, f.w, f.h, f.ow, f.oh);
            (gl.ClearColor)(0.,0.,0.,0.);
            (gl.Clear)(COLOR_BUFFER_BIT);
            state::scissor(gl, rect, f.w, f.h, f.ow, f.oh);
            (gl.UseProgram)(coverage.id);
            (gl.Uniform2f)(coverage.loc("uScreen"), f.w as f32, f.h as f32);
            (gl.BindBuffer)(ARRAY_BUFFER, vbo);
            (gl.BufferData)(ARRAY_BUFFER, (self.vertices.len()*4) as isize,
                self.vertices.as_ptr().cast(), STREAM_DRAW);
            (gl.EnableVertexAttribArray)(0);
            (gl.VertexAttribPointer)(0, 2, FLOAT, 0, 8, std::ptr::null());
            (gl.DrawArrays)(TRIANGLES, 0, (self.vertices.len()/2) as i32);
            f.bind_back(gl);
            state::scissor(gl, rect, f.w, f.h, f.ow, f.oh);
            (gl.UseProgram)(composite.id);
            (gl.ActiveTexture)(TEXTURE0 + 1);
            (gl.BindTexture)(TEXTURE_2D, self.texture);
            (gl.Uniform1i)(composite.loc("uMask"), 1);
            (gl.Uniform2f)(composite.loc("uScreen"), f.w as f32, f.h as f32);
            (gl.Uniform2f)(composite.loc("uOutput"), f.ow as f32, f.oh as f32);
            (gl.Uniform4f)(composite.loc("uRect"), rect[0] as f32, rect[1] as f32,
                rect[2] as f32, rect[3] as f32);
            // Maintain the native alpha buffer if the original draws wrote
            // it: the unblurred mask is exact at output pixel centres.
            if self.alpha_write {
                (gl.ColorMask)(0,0,0,1);
                (gl.Uniform1i)(composite.loc("uAlphaOnly"), 1);
                (gl.DrawArrays)(0x0005, 0, 4);
            }
            (gl.ColorMask)(1,1,1,0);
            (gl.Enable)(BLEND);
            (gl.BlendFuncSeparate)(0x302, 0x303, 1, 0);
            (gl.Uniform1i)(composite.loc("uAlphaOnly"), 0);
            (gl.DrawArrays)(0x0005, 0, 4);
            (gl.BindTexture)(TEXTURE_2D, 0);
            (gl.ActiveTexture)(TEXTURE0);
            // Caller sets dirty; the full next native scene state is
            // reapplied before drawing. LFB, clear, and present set their own.
        }
        self.runs += 1;
        self.triangles += (self.vertices.len()/6) as u64;
        self.pixels += u64::from(rect[2]-rect[0])*u64::from(rect[3]-rect[1]);
        self.vertices.clear();
        if self.runs == 1 || self.runs % 1000 == 0 {
            crate::log::log!("SCORCHED_PROJECTED_SHADOWS runs={} triangles={} native_pixels={}",
                self.runs, self.triangles, self.pixels);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn padded_bounds_respect_clip() {
        let v = [100.,50.,120.,55.,140.,60.];
        assert_eq!(bounds(&v,[0,0,640,480],640,480),Some([97,47,143,63]));
        assert_eq!(bounds(&v,[110,0,640,60],640,480),Some([110,47,143,60]));
        assert_eq!(bounds(&v,[200,0,640,480],640,480),None);
    }
    #[test]
    fn state_changes_are_not_draw_barriers_but_buffer_and_swap_are() {
        assert!(state_only(&Cmd::ConstantColor(0xff080808)));
        assert!(state_only(&Cmd::AlphaCombine([2,0,1,2,0])));
        assert!(state_only(&Cmd::Clip([0,0,640,480])));
        assert!(state_only(&Cmd::ColorMask(true,true)));
        assert!(!state_only(&Cmd::RenderBuffer(0)));
        assert!(!state_only(&Cmd::Swap));
    }
}
