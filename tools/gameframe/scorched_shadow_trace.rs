// Test S: bounded, read-only provenance of the Q/R candidate geometry.
// No changes to vertices, render state, command order, or simulation.
use crate::{api::shadow::Shadow, cmd::Vertex, consts::*};
use std::cell::RefCell;
use std::sync::OnceLock;
use std::ffi::c_void;

pub fn enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRACE").as_deref(), Ok("1")))
}

#[link(name = "kernel32")]
unsafe extern "system" {
    fn GetModuleHandleA(name: *const u8) -> *mut c_void;
    fn GetModuleHandleExA(flags: u32, addr: *const u8, module: *mut *mut c_void) -> i32;
}

// Verify the actual module instead of mistaking a wrapper address for game code.
fn native_rva(addr: usize) -> Option<usize> {
    if addr == 0 { return None; }
    unsafe {
        let base = GetModuleHandleA(std::ptr::null());
        let mut module = std::ptr::null_mut();
        if base.is_null() || GetModuleHandleExA(6, addr as *const u8, &mut module) == 0
            || module != base { return None; }
        addr.checked_sub(base as usize)
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct Caller { addr: usize, api: &'static str }
struct Sample {
    caller: Caller,
    ac: [u32; 5],
    count: u32,
    first: u32,
    last: u32,
    bounds: [f32; 4],
    w: [f32; 2],
    alpha: [f32; 2],
}
impl Sample {
    fn new(caller: Caller, ac: [u32; 5], ordinal: u32) -> Self {
        Self { caller, ac, count: 0, first: ordinal, last: ordinal,
            bounds: [f32::INFINITY, f32::INFINITY, f32::NEG_INFINITY, f32::NEG_INFINITY],
            w: [f32::INFINITY, f32::NEG_INFINITY],
            alpha: [f32::INFINITY, f32::NEG_INFINITY] }
    }
    fn add(&mut self, t: &[Vertex; 3], ordinal: u32) {
        self.count += 1;
        self.last = ordinal;
        for v in t {
            self.bounds[0] = self.bounds[0].min(v.x);
            self.bounds[1] = self.bounds[1].min(v.y);
            self.bounds[2] = self.bounds[2].max(v.x);
            self.bounds[3] = self.bounds[3].max(v.y);
            self.w[0] = self.w[0].min(v.oow);
            self.w[1] = self.w[1].max(v.oow);
            self.alpha[0] = self.alpha[0].min(v.a);
            self.alpha[1] = self.alpha[1].max(v.a);
        }
    }
}
#[derive(Default)]
struct Frame {
    count: u64,
    active: bool,
    caller: Option<Caller>,
    ordinal: u32,
    overflow: u32,
    samples: Vec<Sample>,
}
thread_local! { static FRAME: RefCell<Frame> = RefCell::new(Frame::default()); }

// Keep the native outermost caller even when a Glide API calls another Glide API.
pub struct Scope(bool);
impl Drop for Scope {
    fn drop(&mut self) {
        if self.0 { FRAME.with(|f| f.borrow_mut().caller = None); }
    }
}
pub fn enter(addr: usize, api: &'static str) -> Scope {
    if !enabled() { return Scope(false); }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        if !f.active || f.caller.is_some() { return Scope(false); }
        f.caller = Some(Caller {addr, api});
        Scope(true)
    })
}
fn candidate(s: &Shadow) -> bool {
    s.constant == 0xff08_0808 && s.fog_mode == 2 && s.fog_color & 0x00ff_ffff == 0
        && s.depth_mode == DEPTHBUFFER_DISABLE && s.depth_mask == 0 && s.chroma == 0
        && s.alpha_test == [5, 0] && s.blend == [1, 5, 4, 0] && s.tex_fn == 1
        && s.cc == [1, 0, 1, 2, 0] && s.color_mask[0] != 0
        && s.render_buffer == BUFFER_BACK
        && s.ac[3] != OTHER_TEXTURE && !matches!(s.ac[1], FACTOR_TEXTURE_ALPHA | 0xc)
}
pub fn observe(s: &Shadow, t: &[Vertex; 3]) {
    if !enabled() || !candidate(s) { return; }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        if !f.active || crate::scorched_pad::visual_phase() != 2 { return; }
        f.ordinal += 1;
        let ordinal = f.ordinal;
        let caller = f.caller.unwrap_or(Caller {addr: 0, api: "unknown"});
        if let Some(sample) = f.samples.iter_mut().find(|p| p.caller == caller && p.ac == s.ac) {
            sample.add(t, ordinal);
        } else if f.samples.len() < 24 {
            let mut sample = Sample::new(caller, s.ac, ordinal);
            sample.add(t, ordinal);
            f.samples.push(sample);
        } else {
            f.overflow += 1;
        }
    });
}
// At the game-thread swap, print one compact summary per sampled frame.
// All other frames run without collection. Sample one in 60 swaps, not per draw.
pub fn frame_end() {
    if !enabled() { return; }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        if f.active {
            if f.ordinal > 0 {
                crate::log::log!("SCORCHED_SHADOW_TRACE frame={} triangles={} sites={} overflow={}",
                    f.count, f.ordinal, f.samples.len(), f.overflow);
                for s in &f.samples {
                    crate::log::log!("SCORCHED_SHADOW_SITE frame={} api={} caller=0x{:08X} game_rva={:?} ac={:?} triangles={} ord={}..{} bbox={:?} oow={:?} alpha={:?}",
                        f.count, s.caller.api, s.caller.addr, native_rva(s.caller.addr),
                        s.ac, s.count, s.first, s.last, s.bounds, s.w, s.alpha);
                }
            }
            f.samples.clear();
            f.ordinal = 0;
            f.overflow = 0;
        }
        f.count += 1;
        f.active = f.count % 60 == 0 && crate::scorched_pad::visual_phase() == 2;
    });
}
