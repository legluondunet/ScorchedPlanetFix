//! Test R: optional GPU coverage mask for contiguous batches of candidate
//! native projections. No game memory, timing, depth or frame-clear change.
use super::{frame::Frame, shaders::{Program, FLOATS}, state::{self, State}};
use crate::gl::*;

const RADIUS: u32 = 3;
const MAX_BATCHES: u32 = 64;
type BlendEquation = unsafe extern "system" fn(u32);

#[derive(Default)]
pub(super) struct ShadowMask {
    fbo: u32,
    texture: u32,
    size: (u32, u32),
    equation: Option<BlendEquation>,
    disabled: bool,
    frame: Option<u32>,
    used: u32,
    pixels: u64,
    draws: u64,
    skipped: u64,
}

fn fog_cutoff(table: &[u8; 64]) -> f32 {
    // At and beyond the first sample after the last <128 entry every
    // interpolation is >=128, even if the table is not monotone.
    match table.iter().rposition(|&x| x < 128) {
        None => f32::INFINITY,
        Some(63) => 0.0,
        Some(i) => {
            let i = i + 1;
            let w = 2.0_f32.powi((i / 4) as i32) * [1.0, 8.0/7.0, 4.0/3.0, 1.6][i % 4];
            0.99999 / w // conservative against roundoff
        }
    }
}

fn bounds(batch: &[f32], s: &State, w: u32, h: u32) -> Option<[u32; 4]> {
    let cutoff = fog_cutoff(&s.fog_table);
    if cutoff.is_infinite() { return None; }
    let mut lo = [f32::INFINITY; 2];
    let mut hi = [f32::NEG_INFINITY; 2];
    for tri in batch.chunks_exact(3 * FLOATS) {
        // Fog uses linear screen-space oow. A fragment cannot be nearer
        // than the nearest vertex. Include the whole triangle if uncertain.
        if tri.chunks_exact(FLOATS).all(|v| v[3].is_finite() && v[3] < cutoff) { continue; }
        for v in tri.chunks_exact(FLOATS) {
            if !v[0].is_finite() || !v[1].is_finite() { return None; }
            for k in 0..2 {
                lo[k] = lo[k].min(v[k]);
                hi[k] = hi[k].max(v[k]);
            }
        }
    }
    if !lo[0].is_finite() { return None; }
    let [x0, y0, x1, y1] = s.clip;
    let pad = RADIUS as f32;
    let rect = [
        ((lo[0] - pad).floor().max(0.0) as u32).max(x0.min(w)),
        ((lo[1] - pad).floor().max(0.0) as u32).max(y0.min(h)),
        ((hi[0] + pad).ceil().max(0.0) as u32).min(x1.min(w)),
        ((hi[1] + pad).ceil().max(0.0) as u32).min(y1.min(h)),
    ];
    (rect[2] > rect[0] && rect[3] > rect[1]).then_some(rect)
}

impl ShadowMask {
    unsafe fn prepare(&mut self, gl: &Gl, f: &Frame) -> bool {
        if self.disabled { return false; }
        if self.size == (f.w, f.h) && self.fbo != 0 { return true; }
        unsafe {
            if self.equation.is_none() {
                let p = crate::win32::wglGetProcAddress(c"glBlendEquation".as_ptr().cast());
                if (p as usize) < 4 || (p as isize) == -1 {
                    self.disabled = true;
                    crate::log::log!("SCORCHED_SHADOW_MASK unavailable=blend-equation fallback=native");
                    return false;
                }
                self.equation = Some(std::mem::transmute::<_, BlendEquation>(p));
            }
            if self.fbo == 0 {
                (gl.GenFramebuffers)(1, &mut self.fbo);
                (gl.GenTextures)(1, &mut self.texture);
            }
            // Unit 1 is private to the mask. Scene texture unit 0 and its
            // binding cache remain untouched.
            (gl.ActiveTexture)(TEXTURE0 + 1);
            (gl.BindTexture)(TEXTURE_2D, self.texture);
            (gl.TexImage2D)(TEXTURE_2D, 0, RGBA8 as i32, f.w as i32, f.h as i32, 0,
                RGBA, UNSIGNED_BYTE, std::ptr::null());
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
                crate::log::log!("SCORCHED_SHADOW_MASK unavailable=framebuffer fallback=native");
                return false;
            }
            self.size = (f.w, f.h);
            crate::log::log!("SCORCHED_SHADOW_MASK ready={}x{} alpha_cap=153/255 blur=9tap",
                f.w, f.h);
        }
        true
    }

    /// Returns true only if this has fully replaced the submitted draw.
    pub(super) unsafe fn draw(&mut self, gl: &Gl, f: &Frame, scene: &Program,
                              composite: &Program, s: &State, batch: &[f32],
                              frame: u32) -> bool {
        let Some(rect) = bounds(batch, s, f.w, f.h) else { return false; };
        if self.frame != Some(frame) {
            self.frame = Some(frame);
            self.used = 0;
            self.pixels = 0;
        }
        let area = u64::from(rect[2]-rect[0]) * u64::from(rect[3]-rect[1]);
        // Budget the extra coverage passes, not native draw calls.
        if self.used >= MAX_BATCHES || self.pixels + area > 3 * u64::from(f.w)*u64::from(f.h) {
            self.skipped += 1;
            if self.skipped == 1 || self.skipped % 1000 == 0 {
                crate::log::log!("SCORCHED_SHADOW_MASK budget_fallbacks={}", self.skipped);
            }
            return false;
        }
        unsafe {
            if !self.prepare(gl, f) { return false; }
            let equation = self.equation.unwrap();
            let n = (batch.len() / FLOATS) as i32;
            let marker = scene.loc("uScorchedShadowTrial");
            let mut clear_rect = rect;
            clear_rect[0] = rect[0].saturating_sub(RADIUS);
            clear_rect[1] = rect[1].saturating_sub(RADIUS);
            clear_rect[2] = rect[2].saturating_add(RADIUS).min(f.w);
            clear_rect[3] = rect[3].saturating_add(RADIUS).min(f.h);
            // Clear only the sampled region plus filter guard pixels.
            (gl.BindFramebuffer)(FRAMEBUFFER, self.fbo);
            (gl.Viewport)(0, 0, f.w as i32, f.h as i32);
            state::scissor(gl, clear_rect, f.w, f.h, f.w, f.h);
            (gl.ColorMask)(1, 1, 1, 1);
            (gl.ClearColor)(0.0, 0.0, 0.0, 0.0);
            (gl.Clear)(COLOR_BUFFER_BIT);
            state::scissor(gl, rect, f.w, f.h, f.w, f.h);
            (gl.Enable)(BLEND);
            equation(0x8008); // GL_MAX: overlapping triangles cannot accumulate.
            (gl.BlendFuncSeparate)(1, 1, 1, 1);
            (gl.Uniform1i)(marker, 4);
            (gl.DrawArrays)(TRIANGLES, 0, n);
            equation(0x8006); // GL_FUNC_ADD, the native pipeline default.
            // Back to native framebuffer before compositing. Far fragments
            // are drawn normally; near fragments have been moved to the mask.
            f.bind_back(gl);
            state::scissor(gl, s.clip, f.w, f.h, f.ow, f.oh);
            state::blend(gl, s.blend);
            let a = s.color_mask.1 as u8;
            (gl.ColorMask)(1, 1, 1, a);
            (gl.Uniform1i)(marker, 3);
            (gl.DrawArrays)(TRIANGLES, 0, n);
            // Composite once at the original batch's position in draw order.
            // The coverage texture is filtered only here, never the scene.
            (gl.UseProgram)(composite.id);
            (gl.ActiveTexture)(TEXTURE0 + 1);
            (gl.BindTexture)(TEXTURE_2D, self.texture);
            (gl.Uniform1i)(composite.loc("uMask"), 1);
            (gl.Uniform2f)(composite.loc("uScreen"), f.w as f32, f.h as f32);
            (gl.Uniform2f)(composite.loc("uOutput"), f.ow as f32, f.oh as f32);
            (gl.Uniform4f)(composite.loc("uRect"), rect[0] as f32, rect[1] as f32,
                rect[2] as f32, rect[3] as f32);
            (gl.ColorMask)(1, 1, 1, 0);
            (gl.Enable)(BLEND);
            (gl.BlendFuncSeparate)(0x302, 0x303, 1, 0);
            (gl.DrawArrays)(0x0005, 0, 4);
            // Restore every changed persistent scene state. Depth is disabled
            // by the eligibility predicate and never touched here.
            (gl.BindTexture)(TEXTURE_2D, 0);
            (gl.ActiveTexture)(TEXTURE0);
            (gl.UseProgram)(scene.id);
            (gl.Uniform1i)(marker, 0);
            (gl.ColorMask)(1, 1, 1, a);
            state::blend(gl, s.blend);
            self.used += 1;
            self.pixels += area;
            self.draws += 1;
            if self.draws == 1 || self.draws % 10000 == 0 {
                crate::log::log!("SCORCHED_SHADOW_MASK draws={} frame={} batches={} native_pixels={} budget_fallbacks={}",
                    self.draws, frame, self.used, self.pixels, self.skipped);
            }
        }
        true
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn bounds_only_include_possible_near_triangles_and_clip() {
        let mut s = State::new(640, 480);
        s.fog_table = [255; 64];
        s.fog_table[..12].fill(0);
        let mut tri = vec![0.0; 3 * FLOATS];
        for i in 0..3 {
            tri[i*FLOATS] = 100.0 + 20.0*i as f32;
            tri[i*FLOATS + 1] = 50.0 + 10.0*i as f32;
            tri[i*FLOATS + 3] = 0.01;
        }
        assert!(bounds(&tri, &s, 640, 480).is_none());
        tri[3] = 1.0;
        assert_eq!(bounds(&tri, &s, 640, 480), Some([97,47,143,73]));
        s.clip = [110, 0, 640, 60];
        assert_eq!(bounds(&tri, &s, 640, 480), Some([110,47,143,60]));
        s.fog_table.fill(255);
        assert!(bounds(&tri, &s, 640, 480).is_none());
        s.fog_table[63] = 0;
        assert_eq!(fog_cutoff(&s.fog_table), 0.0);
    }
}
