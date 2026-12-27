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
    history_fbo: u32,
    history_tex: u32,
    result_fbo: u32,
    result_tex: u32,
    cap_ready: bool,
    fast_fbo: u32,
    fast_color: u32,
    fast_api: Option<FastApi>,
    fast_runs: u64,
    history_valid: bool,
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

// Both private RGBA8 targets use exact pixel-centre lookups. The history
// alpha stores accumulated coverage; its RGB stores the actual prior
// rendered result, for checking if an intervening native draw replaced it.
unsafe fn history_target(gl: &Gl, fbo: &mut u32, tex: &mut u32, w: u32, h: u32) -> bool {
    unsafe {
        if *fbo == 0 { (gl.GenFramebuffers)(1, fbo); }
        if *tex == 0 { (gl.GenTextures)(1, tex); }
        if *fbo == 0 || *tex == 0 { return false; }
        (gl.BindTexture)(TEXTURE_2D, *tex);
        (gl.TexImage2D)(TEXTURE_2D, 0, RGBA8 as i32, w as i32, h as i32,
            0, RGBA, UNSIGNED_BYTE, std::ptr::null());
        (gl.TexParameteri)(TEXTURE_2D, TEXTURE_MIN_FILTER, NEAREST);
        (gl.TexParameteri)(TEXTURE_2D, TEXTURE_MAG_FILTER, NEAREST);
        (gl.TexParameteri)(TEXTURE_2D, TEXTURE_WRAP_S, CLAMP_TO_EDGE);
        (gl.TexParameteri)(TEXTURE_2D, TEXTURE_WRAP_T, CLAMP_TO_EDGE);
        (gl.BindFramebuffer)(FRAMEBUFFER, *fbo);
        (gl.FramebufferTexture2D)(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, *tex, 0);
        (gl.CheckFramebufferStatus)(FRAMEBUFFER) == FRAMEBUFFER_COMPLETE
    }
}

// Only use the direct read/modify/write path on GL 4.5+ with both
// functions actually available on the current WGL context. Otherwise X
// is still the exact portable path. No new mandatory GL entry points.
#[derive(Clone, Copy)]
pub(super) struct FastApi {
    barrier: unsafe extern "system" fn(),
    draw_buffers: unsafe extern "system" fn(i32, *const u32),
}

pub(super) unsafe fn fast_api(gl: &Gl) -> Option<FastApi> {
    unsafe {
        let version = (gl.GetString)(VERSION);
        if version.is_null() { return None; }
        let v = std::ffi::CStr::from_ptr(version.cast()).to_str().ok()?;
        let mut parts = v.split(|c: char| !c.is_ascii_digit());
        let major = parts.next()?.parse::<u32>().ok()?;
        let minor = parts.next()?.parse::<u32>().ok()?;
        if (major, minor) < (4, 5) { return None; }
        let barrier = crate::win32::wglGetProcAddress(c"glTextureBarrier".as_ptr().cast());
        let buffers = crate::win32::wglGetProcAddress(c"glDrawBuffers".as_ptr().cast());
        if (barrier as usize) < 4 || barrier as isize == -1 ||
            (buffers as usize) < 4 || buffers as isize == -1 { return None; }
        Some(FastApi {
            barrier: std::mem::transmute(barrier),
            draw_buffers: std::mem::transmute(buffers),
        })
    }
}

impl ProjectedShadows {
    // Lazy clear on the first projected run of a new frame / drawable.
    pub(super) fn reset_history(&mut self) { self.history_valid = false; }

    pub(super) fn pending(&self) -> bool { !self.vertices.is_empty() }

    pub(super) fn compatible(&self, clip: [u32; 4], alpha_write: bool) -> bool {
        !self.pending() || (self.clip == clip && self.alpha_write == alpha_write)
    }

    // Allocate before accepting any triangles, so an unavailable FBO
    // selects native shadows for the whole session, not alternating draws.
    pub(super) unsafe fn prepare(&mut self, gl: &Gl, f: &Frame, fast_shader: bool) -> bool {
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
            self.cap_ready = false;
            self.fast_api = None;
            self.fast_color = 0;
            self.history_valid = false;
            if ok && crate::scorched_shadow_trace::cap_enabled() {
                self.cap_ready = history_target(gl, &mut self.history_fbo, &mut self.history_tex, f.ow, f.oh) &&
                    history_target(gl, &mut self.result_fbo, &mut self.result_tex, f.ow, f.oh);
                if !self.cap_ready {
                    crate::log::log!("SCORCHED_PROJECTED_SHADOWS cap-unavailable=fbo fallback=origin-soft");
                } else if crate::scorched_shadow_trace::fast_enabled() {
                    if fast_shader {
                        self.fast_api = fast_api(gl);
                        if self.fast_api.is_some() && self.fast_fbo == 0 {
                            (gl.GenFramebuffers)(1, &mut self.fast_fbo);
                        }
                        if self.fast_fbo == 0 { self.fast_api = None; }
                    }
                    if self.fast_api.is_none() {
                        crate::log::log!("SCORCHED_PROJECTED_SHADOWS fast-unavailable=api-or-fbo fallback=origin-cap");
                    }
                }
            }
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
        crate::log::log!("SCORCHED_PROJECTED_SHADOWS ready={}x{} opacity=0.72 penumbra=1.5-native-pixels cap={} fast={}",
            f.ow, f.oh, self.cap_ready, self.fast_api.is_some());
        true
    }

    pub(super) fn add(&mut self, t: &[Vertex; 3], clip: [u32;4], alpha_write: bool) {
        debug_assert!(!self.pending() || (self.clip == clip && self.alpha_write == alpha_write));
        self.clip = clip;
        self.alpha_write = alpha_write;
        for v in t { self.vertices.extend_from_slice(&[v.x, v.y]); }
    }

    // Render one fragment per pixel after a texture barrier; read only
    // that same pixel from the scene and history attachments (GL 4.5
    // texture-barrier read/modify/write). The two outputs replace the
    // separate resolve, history blit, native alpha and native RGB passes.
    unsafe fn fast_composite(&mut self, gl: &Gl, f: &Frame, rect: [u32;4],
                             program: &Program) -> bool {
        let Some(api) = self.fast_api else { return false; };
        unsafe {
            let color = f.scorched_draw_color();
            (gl.BindFramebuffer)(FRAMEBUFFER, self.fast_fbo);
            if self.fast_color != color {
                (gl.FramebufferTexture2D)(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, color, 0);
                (gl.FramebufferTexture2D)(FRAMEBUFFER, COLOR_ATTACHMENT0+1, TEXTURE_2D, self.history_tex, 0);
                (api.draw_buffers)(2, [COLOR_ATTACHMENT0,COLOR_ATTACHMENT0+1].as_ptr());
                if (gl.CheckFramebufferStatus)(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE {
                    self.fast_api = None;
                    self.fast_color = 0;
                    crate::log::log!("SCORCHED_PROJECTED_SHADOWS fast-unavailable=draw-fbo fallback=origin-cap");
                    return false;
                }
                self.fast_color = color;
            }
            if !self.history_valid {
                (gl.BindFramebuffer)(FRAMEBUFFER, self.history_fbo);
                (gl.Disable)(SCISSOR_TEST);
                (gl.ColorMask)(1,1,1,1);
                (gl.ClearColor)(0.,0.,0.,0.);
                (gl.Clear)(COLOR_BUFFER_BIT);
                self.history_valid = true;
                (gl.BindFramebuffer)(FRAMEBUFFER, self.fast_fbo);
            }
            state::scissor(gl, rect, f.w, f.h, f.ow, f.oh);
            (gl.UseProgram)(program.id);
            (gl.Uniform2f)(program.loc("uScreen"), f.w as f32,f.h as f32);
            (gl.Uniform2f)(program.loc("uOutput"), f.ow as f32,f.oh as f32);
            (gl.Uniform1i)(program.loc("uAlphaWrite"), self.alpha_write as i32);
            (gl.ActiveTexture)(TEXTURE0+1);
            (gl.BindTexture)(TEXTURE_2D, self.texture);
            (gl.Uniform1i)(program.loc("uMask"),1);
            (gl.ActiveTexture)(TEXTURE0+2);
            (gl.BindTexture)(TEXTURE_2D,color);
            (gl.Uniform1i)(program.loc("uScene"),2);
            (gl.ActiveTexture)(TEXTURE0+3);
            (gl.BindTexture)(TEXTURE_2D,self.history_tex);
            (gl.Uniform1i)(program.loc("uHistory"),3);
            (gl.ColorMask)(1,1,1,1);
            (gl.Disable)(BLEND);
            (api.barrier)();
            (gl.DrawArrays)(0x0005,0,4);
            // Do not leave any feedback attachment bound as a sampler.
            (gl.BindTexture)(TEXTURE_2D,0);
            (gl.ActiveTexture)(TEXTURE0+2);
            (gl.BindTexture)(TEXTURE_2D,0);
            (gl.ActiveTexture)(TEXTURE0+1);
            (gl.BindTexture)(TEXTURE_2D,0);
            (gl.ActiveTexture)(TEXTURE0);
            f.bind_back(gl);
        }
        self.fast_runs += 1;
        if self.fast_runs == 1 {
            crate::log::log!("SCORCHED_PROJECTED_SHADOWS fast-path=gl45-texture-barrier mrt=2");
        }
        true
    }

    // Only the silhouettes of all consecutive certified shadow triangles
    // enter this mask. Overlap is idempotent (opaque white, no blending).
    pub(super) unsafe fn flush(&mut self, gl: &Gl, f: &Frame, vbo: u32,
                               coverage: &Program, composite: &Program, fast: Option<&Program>) {
        if !self.pending() { return; }
        let Some(rect) = bounds(&self.vertices, self.clip, f.w, f.h) else {
            self.vertices.clear();
            return;
        };
        // AA's conditional confirmation taps reach 3 native pixels.
        // Include one extra pixel for bilinear support at fractional scale.
        let guard_pad = if crate::scorched_shadow_trace::seam_enabled() { PAD+1 } else { PAD };
        let guard = [
            rect[0].saturating_sub(guard_pad), rect[1].saturating_sub(guard_pad),
            rect[2].saturating_add(guard_pad).min(f.w), rect[3].saturating_add(guard_pad).min(f.h),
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
            let resolved = fast.is_some_and(|p| self.fast_composite(gl,f,rect,p));
            if !resolved {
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
                if self.cap_ready {
                    // All earlier native draws have already executed. Sample the
                    // actual back-buffer colour while writing to a separate FBO.
                    // No texture is ever sampled while attached to the draw FBO.
                    if !self.history_valid {
                        (gl.BindFramebuffer)(FRAMEBUFFER, self.history_fbo);
                        (gl.Disable)(SCISSOR_TEST);
                        (gl.ColorMask)(1,1,1,1);
                        (gl.ClearColor)(0.,0.,0.,0.);
                        (gl.Clear)(COLOR_BUFFER_BIT);
                        self.history_valid = true;
                    }
                    (gl.BindFramebuffer)(FRAMEBUFFER, self.result_fbo);
                    state::scissor(gl, rect, f.w, f.h, f.ow, f.oh);
                    // Use the entire viewport quad clipped by exactly the same
                    // scissor as the history blit. Avoid fractional-scale
                    // rounding differences between raster and scissor bounds.
                    (gl.Uniform4f)(composite.loc("uRect"), 0.,0., f.w as f32,f.h as f32);
                    (gl.ColorMask)(1,1,1,1);
                    (gl.Disable)(BLEND);
                    (gl.ActiveTexture)(TEXTURE0 + 2);
                    (gl.BindTexture)(TEXTURE_2D, f.scorched_draw_color());
                    (gl.Uniform1i)(composite.loc("uScene"), 2);
                    (gl.ActiveTexture)(TEXTURE0 + 3);
                    (gl.BindTexture)(TEXTURE_2D, self.history_tex);
                    (gl.Uniform1i)(composite.loc("uHistory"), 3);
                    (gl.Uniform1i)(composite.loc("uAlphaOnly"), 2);
                    (gl.DrawArrays)(0x0005, 0, 4);
                    // The destination scissor limits the copy to the updated
                    // pixel rectangle. Use identical coordinates, not scaling.
                    (gl.BindFramebuffer)(READ_FRAMEBUFFER, self.result_fbo);
                    (gl.BindFramebuffer)(DRAW_FRAMEBUFFER, self.history_fbo);
                    (gl.BlitFramebuffer)(0,0,f.ow as i32,f.oh as i32,0,0,f.ow as i32,f.oh as i32,
                        COLOR_BUFFER_BIT, NEAREST as u32);
                    // Unbind history and native colour before drawing to the
                    // native target again. The copy pass samples result only.
                    (gl.BindTexture)(TEXTURE_2D, 0);
                    (gl.ActiveTexture)(TEXTURE0 + 2);
                    (gl.BindTexture)(TEXTURE_2D, self.result_tex);
                    f.bind_back(gl);
                }
                // Maintain the native alpha buffer if the original draws wrote
                // it: the unblurred mask is exact at output pixel centres.
                if self.alpha_write {
                    (gl.ColorMask)(0,0,0,1);
                    (gl.Uniform1i)(composite.loc("uAlphaOnly"), 1);
                    (gl.DrawArrays)(0x0005, 0, 4);
                }
                (gl.ColorMask)(1,1,1,0);
                if self.cap_ready {
                    (gl.Disable)(BLEND);
                    (gl.Uniform1i)(composite.loc("uAlphaOnly"), 3);
                    (gl.DrawArrays)(0x0005, 0, 4);
                    // Unit 2 currently owns the resolved result, not the native
                    // colour attachment. Leave all auxiliary units unbound.
                    (gl.ActiveTexture)(TEXTURE0 + 2);
                    (gl.BindTexture)(TEXTURE_2D, 0);
                    (gl.ActiveTexture)(TEXTURE0 + 1);
                } else {
                    (gl.Enable)(BLEND);
                    (gl.BlendFuncSeparate)(0x302, 0x303, 1, 0);
                    (gl.Uniform1i)(composite.loc("uAlphaOnly"), 0);
                    (gl.DrawArrays)(0x0005, 0, 4);
                }
                (gl.BindTexture)(TEXTURE_2D, 0);
                (gl.ActiveTexture)(TEXTURE0);
            }
            // Caller sets dirty; the full next native scene state is
            // reapplied before drawing. LFB, clear, and present set their own.
        }
        self.runs += 1;
        self.triangles += (self.vertices.len()/6) as u64;
        self.pixels += u64::from(rect[2]-rect[0])*u64::from(rect[3]-rect[1]);
        self.vertices.clear();
        if self.runs == 1 || self.runs % 1000 == 0 {
            crate::log::log!("SCORCHED_PROJECTED_SHADOWS runs={} triangles={} native_pixels={} fast_runs={}",
                self.runs, self.triangles, self.pixels, self.fast_runs);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    // Mirror the shader's coverage accumulation and incremental blend.
    fn apply_cap(current: f32, prior_cov: f32, incoming: f32, same_pixel: bool) -> (f32,f32) {
        let old = if same_pixel { prior_cov } else { 0. };
        let next = (old + incoming).min(1.);
        let delta = 0.72 * (next-old) / (1. - 0.72*old);
        (current*(1.-delta) + (6./255.)*delta, next)
    }
    #[test]
    fn cap_avoids_double_darkening_and_joins_half_coverage() {
        let full = apply_cap(0.8,0.,1.,false);
        let twice = apply_cap(full.0,full.1,1.,true);
        assert_eq!(twice,full);
        let half = apply_cap(0.8,0.,0.5,false);
        let joined = apply_cap(half.0,half.1,0.5,true);
        assert!((joined.0-full.0).abs()<1e-6);
        assert_eq!(joined.1,1.);
        let overwritten = apply_cap(0.4,1.,1.,false);
        assert_eq!(overwritten,apply_cap(0.4,0.,1.,false));
    }
    // Mirror AA's nine samples and directional support. GLSL integration
    // is also checked with synthetic masks in the local OpenGL test.
    fn seam_coverage(m: [f32;9]) -> (f32,f32) {
        let c = (m[0]+m[2]+m[6]+m[8]+2.*(m[1]+m[3]+m[5]+m[7])+4.*m[4])/16.;
        let [a,b,d,e] = [m[0].min(m[8]),m[1].min(m[7]),m[2].min(m[6]),m[3].min(m[5])];
        let support = a.min(b).max(d.min(e)).min(a.max(b).min(d.max(e)));
        let t = ((support-0.75)/0.25).clamp(0.,1.);
        (c,c.max(support*t*t*(3.-2.*t)))
    }
    #[test]
    fn seam_fills_narrow_lines_but_not_open_edges() {
        for mask in [
            [1.,0.,1.,1.,0.,1.,1.,0.,1.],
            [1.,1.,1.,0.,0.,0.,1.,1.,1.],
            [0.,1.,1.,1.,0.,1.,1.,1.,0.],
        ] {
            let (before,after) = seam_coverage(mask);
            assert!(before < 1.);
            assert_eq!(after,1.);
        }
        for mask in [
            [0.;9], [1.;9],
            [0.,1.,1.,0.,1.,1.,0.,1.,1.],
            [0.,0.,0.,0.,1.,1.,0.,1.,1.],
            [1.,0.,0.,1.,0.,0.,1.,0.,0.],
        ] {
            let (before,after) = seam_coverage(mask);
            assert_eq!(after,before);
        }
    }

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
