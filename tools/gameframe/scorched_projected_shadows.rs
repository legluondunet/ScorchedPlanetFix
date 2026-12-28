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
    union_rect: Option<[u32;4]>,
    union_frames: u64,
    size: (u32, u32),
    disabled: bool,
    vertices: Vec<f32>,
    clip: [u32; 4],
    alpha_write: bool,
    runs: u64,
    triangles: u64,
    pixels: u64,
    diagnostic_key_down: bool,
    diagnostic_armed: bool,
    diagnostic_overflow: bool,
    diagnostic_vertices: Vec<f32>,
    diagnostic_runs: Vec<([u32;4],usize,usize)>,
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
    pub(super) fn reset_history(&mut self) { self.history_valid = false; self.union_rect = None; }

    pub(super) fn reset_diagnostic_geometry(&mut self) {
        self.diagnostic_vertices.clear();
        self.diagnostic_runs.clear();
        self.diagnostic_overflow = false;
    }

    // Only the requested frame records geometry. The cap history already
    // exists for normal rendering, so no additional permanent GPU target.
    fn diagnostic_record(&mut self, rect: [u32;4]) {
        if !self.diagnostic_armed || self.diagnostic_overflow { return; }
        let start = self.diagnostic_vertices.len()/2;
        if self.diagnostic_vertices.len().saturating_add(self.vertices.len()) > 6_000_000 {
            self.diagnostic_overflow = true;
            return;
        }
        self.diagnostic_vertices.extend_from_slice(&self.vertices);
        self.diagnostic_runs.push((rect,start,self.vertices.len()/2));
    }

    pub(super) unsafe fn diagnostic_swap(&mut self, gl: &Gl, f: &Frame,
            vbo: u32, coverage: &Program, hwnd: crate::win32::HWND, frame: u64) {
        if !diagnostic_enabled() { return; }
        let key = unsafe { GetForegroundWindow() == hwnd && GetAsyncKeyState(0x7b) < 0 };
        let trigger = key && !self.diagnostic_key_down;
        self.diagnostic_key_down = key;
        if self.diagnostic_armed {
            self.diagnostic_armed = false;
            if self.history_valid && !f.front && self.cap_ready && self.size == (f.ow,f.oh)
                && !self.diagnostic_overflow && !self.diagnostic_runs.is_empty() {
                let result = unsafe { self.diagnostic_dump(gl,f,vbo,coverage,frame) };
                match result {
                    Ok(path) => crate::log::log!("SCORCHED_SHADOW_DUMP saved={} frame={}",path.display(),frame),
                    Err(e) => crate::log::log!("SCORCHED_SHADOW_DUMP failed={e} frame={frame}"),
                }
            } else {
                crate::log::log!("SCORCHED_SHADOW_DUMP skipped=missing-or-incomplete-history frame={frame}");
            }
            self.reset_diagnostic_geometry();
        }
        if trigger && !f.front && crate::scorched_pad::visual_phase() == 2 {
            self.reset_diagnostic_geometry();
            self.diagnostic_armed = true;
            crate::log::log!("SCORCHED_SHADOW_DUMP armed frame={frame}");
        }
    }

    unsafe fn diagnostic_dump(&mut self, gl: &Gl, f: &Frame, vbo: u32,
            coverage: &Program, frame: u64) -> std::io::Result<std::path::PathBuf> {
        let n = (f.ow as usize).checked_mul(f.oh as usize)
            .filter(|&n| n>0 && n<=8_388_608)
            .ok_or_else(|| std::io::Error::other("diagnostic size limit"))?;
        let mut scene = vec![0u8;n*4];
        let mut history = vec![0u8;n*4];
        let mut raw = vec![0u8;n*4];
        unsafe {
            // Complete final game draw first, before history reset/swap.
            f.bind_back(gl);
            (gl.PixelStorei)(PACK_ALIGNMENT,1);
            (gl.ReadPixels)(0,0,f.ow as i32,f.oh as i32,RGBA,UNSIGNED_BYTE,scene.as_mut_ptr().cast());
            (gl.BindFramebuffer)(FRAMEBUFFER,self.history_fbo);
            (gl.ReadPixels)(0,0,f.ow as i32,f.oh as i32,RGBA,UNSIGNED_BYTE,history.as_mut_ptr().cast());
            // Replay only the recorded projected silhouette geometry into
            // the private mask, ignoring interleaved surfaces/occlusion.
            // Never draw any of this geometry to the native colour target.
            (gl.BindFramebuffer)(FRAMEBUFFER,self.fbo);
            (gl.Viewport)(0,0,f.ow as i32,f.oh as i32);
            (gl.Disable)(DEPTH_TEST);
            (gl.DepthMask)(0);
            (gl.Disable)(BLEND);
            (gl.Disable)(SCISSOR_TEST);
            (gl.ColorMask)(1,1,1,1);
            (gl.ClearColor)(0.,0.,0.,0.);
            (gl.Clear)(COLOR_BUFFER_BIT);
            (gl.UseProgram)(coverage.id);
            (gl.Uniform2f)(coverage.loc("uScreen"),f.w as f32,f.h as f32);
            (gl.BindBuffer)(ARRAY_BUFFER,vbo);
            (gl.BufferData)(ARRAY_BUFFER,(self.diagnostic_vertices.len()*4) as isize,
                self.diagnostic_vertices.as_ptr().cast(),STREAM_DRAW);
            (gl.EnableVertexAttribArray)(0);
            (gl.VertexAttribPointer)(0,2,FLOAT,0,8,std::ptr::null());
            for &(rect,start,count) in &self.diagnostic_runs {
                state::scissor(gl,rect,f.w,f.h,f.ow,f.oh);
                (gl.DrawArrays)(TRIANGLES,start as i32,count as i32);
            }
            (gl.ReadPixels)(0,0,f.ow as i32,f.oh as i32,RGBA,UNSIGNED_BYTE,raw.as_mut_ptr().cast());
            f.bind_back(gl);
        }
        write_diagnostic(f.ow,f.oh,frame,&scene,&raw,&history)
    }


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
            self.reset_history();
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
                             program: &Program, count_run: bool) -> bool {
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
            (gl.Viewport)(0,0,f.ow as i32,f.oh as i32);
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
            (gl.Disable)(DEPTH_TEST);
            (gl.DepthMask)(0);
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
        if count_run {
            self.fast_runs += 1;
            if self.fast_runs == 1 {
                crate::log::log!("SCORCHED_PROJECTED_SHADOWS fast-path=gl45-texture-barrier mrt=2");
            }
        }
        true
    }

    pub(super) fn union_pending(&self) -> bool { self.union_rect.is_some() }

    // Same-pixel scene/history feedback, with NEIGHBOUR samples only from
    // the detached, read-only union mask. No native alpha/depth change.
    pub(super) unsafe fn finish_union(&mut self, gl: &Gl, f: &Frame, program: &Program) {
        let Some(rect) = self.union_rect.take() else { return; };
        if !self.history_valid || f.front || self.size != (f.ow,f.oh) { return; }
        if unsafe { self.fast_composite(gl,f,rect,program,false) } {
            self.union_frames += 1;
            if self.union_frames == 1 || self.union_frames % 600 == 0 {
                crate::log::log!("SCORCHED_SHADOW_UNION frames={} rect={:?} pass=gl45",self.union_frames,rect);
            }
        }
    }

    // Only the silhouettes of all consecutive certified shadow triangles
    // enter this mask. Overlap is idempotent (opaque white, no blending).
    pub(super) unsafe fn flush(&mut self, gl: &Gl, f: &Frame, vbo: u32,
                               coverage: &Program, composite: &Program, fast: Option<&Program>, union: bool) {
        if !self.pending() { return; }
        let Some(rect) = bounds(&self.vertices, self.clip, f.w, f.h) else {
            self.vertices.clear();
            return;
        };
        // AA's conditional confirmation taps reach 3 native pixels.
        // Include one extra pixel for bilinear support at fractional scale.
        self.diagnostic_record(rect);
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
            (gl.ClearColor)(0.,0.,0.,0.);
            // AC: alpha accumulates raw projected coverage across all
            // runs. Clear it once per drawable/frame, then clear only RGB
            // in the local guard for the original per-run filter.
            let keep_union = union && self.fast_api.is_some();
            if keep_union {
                if self.union_rect.is_none() {
                    (gl.Disable)(SCISSOR_TEST);
                    (gl.Clear)(COLOR_BUFFER_BIT);
                }
                (gl.ColorMask)(1,1,1,0);
            }
            state::scissor(gl, guard, f.w, f.h, f.ow, f.oh);
            (gl.Clear)(COLOR_BUFFER_BIT);
            (gl.ColorMask)(1,1,1,1);
            state::scissor(gl, rect, f.w, f.h, f.ow, f.oh);
            (gl.UseProgram)(coverage.id);
            (gl.Uniform2f)(coverage.loc("uScreen"), f.w as f32, f.h as f32);
            (gl.BindBuffer)(ARRAY_BUFFER, vbo);
            (gl.BufferData)(ARRAY_BUFFER, (self.vertices.len()*4) as isize,
                self.vertices.as_ptr().cast(), STREAM_DRAW);
            (gl.EnableVertexAttribArray)(0);
            (gl.VertexAttribPointer)(0, 2, FLOAT, 0, 8, std::ptr::null());
            (gl.DrawArrays)(TRIANGLES, 0, (self.vertices.len()/2) as i32);
            let resolved = fast.is_some_and(|p| self.fast_composite(gl,f,rect,p,true));
            if keep_union && resolved {
                self.union_rect = Some(match self.union_rect {
                    None => rect,
                    Some(r) => [r[0].min(rect[0]),r[1].min(rect[1]),r[2].max(rect[2]),r[3].max(rect[3])],
                });
            } else if keep_union {
                self.union_rect = None;
            }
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

#[link(name="user32")]
unsafe extern "system" {
    fn GetAsyncKeyState(key: i32) -> i16;
    fn GetForegroundWindow() -> crate::win32::HWND;
}

pub(super) fn diagnostic_enabled() -> bool {
    static ENABLED: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ENABLED.get_or_init(|| {
        let enabled=std::env::var("SCORCHED_GLIDE_SHADOW_DUMP").as_deref()==Ok("1");
        if enabled { crate::log::log!("SCORCHED_SHADOW_DUMP enabled=1 key=F12"); }
        enabled
    })
}

// RGB equality is the exact same history validity test used by the cap.
// Magenta = final RGB differs from the last recorded shadow result.
// Otherwise grayscale records accumulated coverage. Inverse compositing
// is an estimate, subject to RGB8 quantization and same-colour overwrites.
fn diagnostic_pixel(scene: &[u8], history: &[u8]) -> ([u8;3],[u8;3]) {
    let c = history[3];
    let actual = [scene[0],scene[1],scene[2]];
    if c == 0 { return ([0;3],actual); }
    if scene[..3] != history[..3] { return ([255,0,255],actual); }
    let opacity = 0.72*f32::from(c)/255.;
    let undo = |v:u8| ((f32::from(v)-6.*opacity)/(1.-opacity)).round().clamp(0.,255.) as u8;
    ([c;3],[undo(actual[0]),undo(actual[1]),undo(actual[2])])
}

fn write_diagnostic(w:u32,h:u32,frame:u64,scene:&[u8],raw:&[u8],history:&[u8])
        -> std::io::Result<std::path::PathBuf> {
    use std::io::Write;
    let dir = std::env::var_os("GLIDE_LOG").and_then(|p|
        std::path::PathBuf::from(p).parent().map(std::path::Path::to_path_buf))
        .unwrap_or(std::env::current_dir()?);
    let stamp = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)
        .unwrap_or_default().as_millis();
    let path=dir.join(format!("ScorchedShadow-{stamp}-{frame}.bmp"));
    let file=std::fs::OpenOptions::new().write(true).create_new(true).open(&path)?;
    let mut out=std::io::BufWriter::new(file);
    let row_bytes=(w as usize*6+3)&!3;
    let image_bytes=(row_bytes*h as usize*2) as u32;
    let mut hdr=[0u8;54];
    hdr[..2].copy_from_slice(b"BM");
    hdr[2..6].copy_from_slice(&(54+image_bytes).to_le_bytes());
    hdr[10..14].copy_from_slice(&54u32.to_le_bytes());
    hdr[14..18].copy_from_slice(&40u32.to_le_bytes());
    hdr[18..22].copy_from_slice(&(w*2).to_le_bytes());
    hdr[22..26].copy_from_slice(&(h*2).to_le_bytes());
    hdr[26..28].copy_from_slice(&1u16.to_le_bytes());
    hdr[28..30].copy_from_slice(&24u16.to_le_bytes());
    hdr[34..38].copy_from_slice(&image_bytes.to_le_bytes());
    out.write_all(&hdr)?;
    let mut row=vec![0u8;row_bytes];
    for panel in 0..2 {
        // BMP and GL both use bottom-up row order.
        for y in 0..h as usize {
            for x in 0..w as usize {
                let i=(y*w as usize+x)*4;
                let (left,right)=if panel==0 {
                    diagnostic_pixel(&scene[i..i+4],&history[i..i+4])
                } else {
                    ([scene[i],scene[i+1],scene[i+2]],[raw[i];3])
                };
                row[x*3..x*3+3].copy_from_slice(&[left[2],left[1],left[0]]);
                let j=(w as usize+x)*3;
                row[j..j+3].copy_from_slice(&[right[2],right[1],right[0]]);
            }
            out.write_all(&row)?;
        }
    }
    out.flush()?;
    Ok(path)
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

    // AC: a full raw union footprint certifies an interior, but only
    // the still-valid, already-shadowed centre may be topped up.
    fn union_delta(previous: f32, same_pixel: bool, taps: [f32;9]) -> f32 {
        if !same_pixel || previous <= 0. || previous >= 1. ||
            taps.iter().any(|&v| v < 0.999) { return 0.; }
        0.72 * (1.-previous) / (1.-0.72*previous)
    }
    #[test]
    fn union_resolves_only_full_still_valid_interiors() {
        let (partial,cov) = apply_cap(0.8,0.,191./255.,false);
        let full = apply_cap(0.8,0.,1.,false).0;
        let delta = union_delta(cov,true,[1.;9]);
        assert!((partial*(1.-delta)+(6./255.)*delta-full).abs()<1e-6);
        for (c,same,taps) in [
            (0.,true,[1.;9]), (1.,true,[1.;9]),
            (cov,false,[1.;9]), (cov,true,[1.,1.,1.,1.,1.,1.,1.,1.,0.]),
        ] { assert_eq!(union_delta(c,same,taps),0.); }
    }

    #[test]
    fn diagnostic_distinguishes_coverage_and_changed_pixels() {
        assert_eq!(diagnostic_pixel(&[40,50,60,0],&[0,0,0,0]),([0;3],[40,50,60]));
        assert_eq!(diagnostic_pixel(&[40,50,60,0],&[39,50,60,255]),([255,0,255],[40,50,60]));
        let (cov,undo)=diagnostic_pixel(&[60,32,18,0],&[60,32,18,255]);
        assert_eq!(cov,[255;3]);
        assert!(undo[0]>190 && undo[1]>90 && undo[2]>45);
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
