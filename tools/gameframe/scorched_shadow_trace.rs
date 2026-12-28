// Tests T/U: bounded provenance and opt-in RGB-only origin markers.
// No changes to vertices, render state, command order, or simulation.
use crate::{api::shadow::Shadow, cmd::Vertex, consts::*};
use std::cell::RefCell;
use std::sync::OnceLock;
use std::ffi::c_void;

pub fn visual_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| matches!(std::env::var("SCORCHED_GLIDE_SHADOW_ORIGINS").as_deref(), Ok("1")))
}
// V is separately opt-in. Diagnostic RGB markers still take precedence.
pub fn soft_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| !visual_enabled() &&
        matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").as_deref(), Ok("origin-soft" | "origin-cap" | "origin-fast" | "origin-seam" | "origin-union")))
}
// X: same certified silhouettes as V, with a per-pixel accumulation cap.
pub fn cap_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| soft_enabled() &&
        matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").as_deref(), Ok("origin-cap" | "origin-fast" | "origin-seam" | "origin-union")))
}
pub fn fast_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| cap_enabled() &&
        matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").as_deref(), Ok("origin-fast" | "origin-seam" | "origin-union")))
}
// AA: repair under-coverage narrowly enclosed on multiple axes.
pub fn seam_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| cap_enabled() &&
        matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").as_deref(), Ok("origin-seam")))
}
// AC: preserve the unfiltered union in the mask alpha and resolve
// insufficient interior coverage once, after the last native draw.
pub fn union_enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| fast_enabled() &&
        std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").as_deref()==Ok("origin-union"))
}
fn tag_enabled() -> bool { visual_enabled() || soft_enabled() }
pub fn enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| matches!(std::env::var("SCORCHED_GLIDE_SHADOW_TRACE").as_deref(), Ok("1")))
}

#[link(name = "kernel32")]
unsafe extern "system" {
    fn GetModuleHandleA(name: *const u8) -> *mut c_void;
    fn GetModuleHandleExA(flags: u32, addr: *const u8, module: *mut *mut c_void) -> i32;
    fn GetCurrentProcess() -> *mut c_void;
    fn ReadProcessMemory(process: *mut c_void, addr: *const c_void, dest: *mut c_void,
                         len: usize, done: *mut usize) -> i32;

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

// These offsets are from the immutable, verified retail RWDLVOOD.DLL.
// Only read the parent stack for the exact matching function and call bytes;
// on any mismatch the trace falls back to S's immediate caller.
fn read_bytes<const N: usize>(addr: usize) -> Option<[u8; N]> {
    if addr == 0 { return None; }
    let mut result = [0u8; N];
    let mut done = 0usize;
    let ok = unsafe { ReadProcessMemory(GetCurrentProcess(), addr as *const c_void,
        result.as_mut_ptr().cast(), N, &mut done) };
    (ok != 0 && done == N).then_some(result)
}
fn u32_at(bytes: &[u8], offset: usize) -> u32 {
    u32::from_le_bytes(bytes[offset..offset+4].try_into().unwrap())
}
fn renderware_base() -> Option<usize> {
    static BASE: OnceLock<Option<usize>> = OnceLock::new();
    *BASE.get_or_init(|| {
        let base = unsafe { GetModuleHandleA(b"rwdlvood.dll\0".as_ptr()) } as usize;
        if base == 0 { return None; }
        let verified = read_bytes::<13>(base + 0x3a10) ==
                Some([0x83,0xec,0x0c,0x53,0x56,0x57,0x33,0xdb,0x8b,0x74,0x24,0x1c,0x55])
            && read_bytes::<7>(base + 0x3c6a) ==
                Some([0xe8,0x13,0x53,0,0,0x85,0xdb])
            && read_bytes::<5>(base + 0x3cb8) == Some([0xe8,0x53,0xfd,0xff,0xff]);
        crate::log::log!("SCORCHED_SHADOW_RWD base=0x{:08X} verified={} flat_rva=0x3A10",
            base, verified);
        verified.then_some(base)
    })
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
struct Origin {
    parent: usize,
    outer: usize,
    material: usize,
}
fn native_origin(caller: Caller, entry_stack: usize) -> Origin {
    if caller.api != "grDrawTriangle" || entry_stack == 0 { return Origin::default(); }
    let Some(base) = renderware_base() else { return Origin::default(); };
    if caller.addr != base + 0x3c6f { return Origin::default(); }
    // Flat polygon routine: 12 local bytes, 4 nonvolatile registers,
    // 3 Glide arguments and the Glide return address = 44 bytes.
    // The following two words are the polygon and secondary argument.
    let Some(words) = read_bytes::<16>(entry_stack + 44) else { return Origin::default(); };
    let parent = u32_at(&words, 0) as usize;
    let polygon = u32_at(&words, 4) as usize;
    // The checked wrapper at RVA 3ca0 forwards two arguments before calling
    // the flat routine. Only for its exact return site is the next parent known.
    let outer = if parent == base + 0x3cbd { u32_at(&words, 12) as usize } else { 0 };
    let material = read_bytes::<4>(polygon).map(|p| u32_at(&p, 0) as usize).unwrap_or(0);
    Origin { parent, outer, material }
}
// The exact parent above is the primary evidence. Additional game-image
// words on the live stack are only hints, NOT a proven unwind. Restrict
// these hints to the retail code range and verify the actual process module.
fn game_stack_hints(entry_stack: usize) -> Vec<usize> {
    let mut result = Vec::new();
    if entry_stack == 0 { return result; }
    let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
    if base == 0 { return result; }
    if let Some(bytes) = read_bytes::<192>(entry_stack + 44) {
        for offset in (0..bytes.len()).step_by(4) {
            let addr = u32_at(&bytes, offset) as usize;
            if let Some(rva) = addr.checked_sub(base) {
                if (0x1000..0xb4000).contains(&rva) && !result.contains(&rva)
                    && native_rva(addr).is_some() {
                    result.push(rva);
                    if result.len() >= 12 { break; }
                }
            }
        }
    }
    result
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct Caller { addr: usize, api: &'static str }
struct Sample {
    caller: Caller,
    origin: Origin,
    material_words: Option<[u8; 12]>,
    stack_hints: Vec<usize>,
    ac: [u32; 5],
    count: u32,
    first: u32,
    last: u32,
    bounds: [f32; 4],
    w: [f32; 2],
    alpha: [f32; 2],
}
impl Sample {
    fn new(caller: Caller, origin: Origin, ac: [u32; 5], ordinal: u32, entry_stack: usize) -> Self {
        Self { caller, origin, material_words: read_bytes::<12>(origin.material),
            stack_hints: if origin.parent != 0 { game_stack_hints(entry_stack) } else { Vec::new() },
            ac, count: 0, first: ordinal, last: ordinal,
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
    entry_stack: usize,
    ordinal: u32,
    overflow: u32,
    samples: Vec<Sample>,
    marker_counts: [u64; 4],
}
thread_local! { static FRAME: RefCell<Frame> = RefCell::new(Frame::default()); }

// Keep the native outermost caller even when a Glide API calls another Glide API.
pub struct Scope(bool);
impl Drop for Scope {
    fn drop(&mut self) {
        if self.0 { FRAME.with(|f| { let mut f = f.borrow_mut(); f.caller = None; f.entry_stack = 0; }); }
    }
}
pub fn enter(addr: usize, entry_stack: usize, api: &'static str) -> Scope {
    if !enabled() && !tag_enabled() { return Scope(false); }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        if (!f.active && !tag_enabled()) || f.caller.is_some() { return Scope(false); }
        f.caller = Some(Caller {addr, api});
        f.entry_stack = entry_stack;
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
fn origin_game_base() -> Option<usize> {
    static BASE: OnceLock<Option<usize>> = OnceLock::new();
    *BASE.get_or_init(|| {
        let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
        if base == 0 { return None; }
        // Confirm the observed sites against the retail EN/ES/IT executable.
        // On other editions, leave the original scene entirely unchanged.
        let verified = read_bytes::<10>(base+0x7f5f4) ==
            Some([0x50,0x55,0xff,0xd6,0x5d,0x5f,0x5e,0x5b,0xc2,0x04])
            && read_bytes::<12>(base+0x9f3f4) ==
            Some([0x56,0x55,0xff,0x15,0xa8,0xbd,0x4b,0x00,0x8b,0xc6,0x5d,0x5f])
            && read_bytes::<10>(base+0xa1a36) ==
            Some([0xff,0x54,0x9d,0x54,0x33,0xc0,0x5d,0x5b,0xc2,0x08]);
        crate::log::log!("SCORCHED_SHADOW_ORIGINS game_base=0x{:08X} verified={} edition=en-es-it",
            base, verified);
        verified.then_some(base)
    })
}
fn classify_origin(rva: usize, fields: (u32,u32)) -> i32 {
    match (rva, fields) {
        (0x7f5f8 | 0x9f3fc, (255,0)) => 1,
        (0x9f3fc, (49419263,0)) => 2,
        (0xa1a3a, (255,1052688)) => 3,
        _ => 0,
    }
}
// Test U: identify the material before commands leave the live game thread.
// Never use the process-specific pointer values as persistent identifiers.
// The original candidate predicate, checked module signatures and exact
// observed fields are required; unknown combinations fall back to native.
pub fn origin_marker(s: &Shadow) -> i32 {
    if !tag_enabled() || !candidate(s) || crate::scorched_pad::visual_phase() != 2 {
        return 0;
    }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        let marker = (|| {
            let base = origin_game_base()?;
            let origin = native_origin(f.caller?, f.entry_stack);
            let rva = origin.parent.checked_sub(base)?;
            if !matches!(rva, 0x7f5f8 | 0x9f3fc | 0xa1a3a) { return None; }
            let words = read_bytes::<12>(origin.material)?;
            Some(classify_origin(rva, (u32_at(&words,4), u32_at(&words,8))))
        })().unwrap_or(0);
        f.marker_counts[marker as usize] += 1;
        if soft_enabled() {
            // The observed flat shadow path has constant alpha=255,
            // no texture alpha, no depth test and no chroma rejection.
            if marker == 1 && s.ac == [2,0,1,2,0] { 4 } else { 0 }
        } else { marker }
    })
}
#[cfg(test)]
mod origin_tests {
    use super::classify_origin;
    #[test]
    fn exact_origin_and_material_required() {
        assert_eq!(classify_origin(0x7f5f8,(255,0)),1);
        assert_eq!(classify_origin(0x9f3fc,(255,0)),1);
        assert_eq!(classify_origin(0x9f3fc,(49419263,0)),2);
        assert_eq!(classify_origin(0xa1a3a,(255,1052688)),3);
        assert_eq!(classify_origin(0xa1a3a,(255,0)),0);
        assert_eq!(classify_origin(0x7f5f8,(49419263,0)),0);
        assert_eq!(classify_origin(0x7f5f9,(255,0)),0);
    }
}
pub fn observe(s: &Shadow, t: &[Vertex; 3]) {
    if !enabled() || !candidate(s) { return; }
    FRAME.with(|f| {
        let mut f = f.borrow_mut();
        if !f.active || crate::scorched_pad::visual_phase() != 2 { return; }
        f.ordinal += 1;
        let ordinal = f.ordinal;
        let caller = f.caller.unwrap_or(Caller {addr: 0, api: "unknown"});
        let entry_stack = f.entry_stack;
        let origin = native_origin(caller, entry_stack);
        if let Some(sample) = f.samples.iter_mut().find(|p| p.caller == caller && p.origin == origin && p.ac == s.ac) {
            sample.add(t, ordinal);
        } else if f.samples.len() < 64 {
            let mut sample = Sample::new(caller, origin, s.ac, ordinal, entry_stack);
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
    if !enabled() && !tag_enabled() { return; }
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
                    let material = s.material_words.map(|m| (u32_at(&m, 4), u32_at(&m, 8)));
                    crate::log::log!("SCORCHED_SHADOW_PARENT frame={} parent=0x{:08X} parent_game_rva={:?} outer=0x{:08X} outer_game_rva={:?} material=0x{:08X} material_fields={:?} triangles={} stack_game_rva_hints={:X?}",
                        f.count, s.origin.parent, native_rva(s.origin.parent), s.origin.outer,
                        native_rva(s.origin.outer), s.origin.material, material, s.count, s.stack_hints);
                }
            }
            f.samples.clear();
            f.ordinal = 0;
            f.overflow = 0;
        }
        f.count += 1;
        if tag_enabled() && f.count % 60 == 0 {
            if f.marker_counts.iter().any(|&n| n != 0) {
                crate::log::log!("SCORCHED_SHADOW_ORIGINS frame={} native={} red={} cyan={} yellow={}",
                    f.count, f.marker_counts[0], f.marker_counts[1], f.marker_counts[2], f.marker_counts[3]);
            }
            f.marker_counts = [0; 4];
        }
        f.active = enabled() && f.count % 60 == 0 && crate::scorched_pad::visual_phase() == 2;
    });
}
