// SPDX-License-Identifier: GPL-3.0-or-later
//! GameFrame adapter to the common native x86 SDL3 input session.
//! SDL3 native joystick plus game-local queued Start/Escape.
use std::ffi::{c_char,c_void,CStr};
use std::sync::atomic::{AtomicU32,Ordering};

type Report=extern "C" fn(*const c_char,u32,u32,u32,u32);
unsafe extern "C" {
    fn sc_pad_session_visual_phase()->u32;
    fn sc_pad_session_begin_game(window:*mut c_void,report:Report);
    fn sc_pad_session_outer_tick(window:*mut c_void,report:Report);
    fn sc_pad_session_menu_evidence(evidence:u32,report:Report);
    fn sc_pad_session_stop(report:Report);
    fn sc_save_thumbnail_install(capture:extern "C" fn(*mut u16)->i32, report:Report);
}
#[link(name="kernel32")]
unsafe extern "system" {
    fn GetCurrentThreadId()->u32;
}
#[link(name="user32")]
unsafe extern "system" {
    fn GetWindowThreadProcessId(window:*mut c_void,pid:*mut u32)->u32;
}
static SAVE_THUMBNAIL:std::sync::Once=std::sync::Once::new();
static OWNER:AtomicU32=AtomicU32::new(0);
static VISUAL_PHASE:AtomicU32=AtomicU32::new(5);
pub fn visual_phase()->u32{VISUAL_PHASE.load(Ordering::Acquire)}
static MENU_EVIDENCE:AtomicU32=AtomicU32::new(0);
pub fn menu_evidence(icons:u32){MENU_EVIDENCE.store(icons,Ordering::Release);}

extern "C" fn report(kind:*const c_char,id:u32,held:u32,pressed:u32,released:u32){
    if kind.is_null(){return;}
    let kind=unsafe{CStr::from_ptr(kind)}.to_string_lossy();
    shim::log::write(format_args!(
        "SDL3_PAD mode=observe event={kind} id={id} held=0x{held:08X} pressed=0x{pressed:08X} released=0x{released:08X}"
    ));
}

pub fn begin_early(){
    if std::env::var("SCORCHED_SDL3_NATIVE").ok().as_deref()!=Some("1"){
        report(b"native_not_authorized\0".as_ptr().cast(),0,0,0,0);
        return;
    }
    let thread=unsafe{GetCurrentThreadId()};
    // Only the same game thread may later tick and stop this session.
    let _=OWNER.compare_exchange(0,thread,Ordering::AcqRel,Ordering::Acquire);
    if OWNER.load(Ordering::Acquire)==thread{
        unsafe{sc_pad_session_begin_game(crate::window::scorched_pad_window() as *mut c_void,report);}
    }
}
pub fn tick(window:crate::win32::HWND){
    let hwnd=window as *mut c_void;
    let thread=unsafe{GetCurrentThreadId()};
    if !hwnd.is_null(){
        if unsafe{GetWindowThreadProcessId(hwnd,std::ptr::null_mut())}!=thread{return;}
        let _=OWNER.compare_exchange(0,thread,Ordering::AcqRel,Ordering::Acquire);
    }
    if OWNER.load(Ordering::Acquire)!=thread{return;}
    VISUAL_PHASE.store(unsafe{sc_pad_session_visual_phase()},Ordering::Release);
    SAVE_THUMBNAIL.call_once(|| unsafe{sc_save_thumbnail_install(capture_thumbnail,report)});
    // A missing/destroyed adopted window neutralizes state; never use the
    // renderer's temporary fallback HWND as a game input destination.
    unsafe{
        sc_pad_session_menu_evidence(MENU_EVIDENCE.swap(0,Ordering::AcqRel),report);
        sc_pad_session_outer_tick(hwnd,report);
    }
}
pub fn stop(){
    let thread=unsafe{GetCurrentThreadId()};
    if OWNER.load(Ordering::Acquire)!=thread{return;}
    unsafe{sc_pad_session_stop(report);}
    VISUAL_PHASE.store(5,Ordering::Release);
    MENU_EVIDENCE.store(0,Ordering::Release);
    OWNER.store(0,Ordering::Release);
}

// Tag the snapshot at submission time, on the game thread, rather than
// sampling the phase later on the asynchronous renderer.
pub fn save_thumbnail_snapshot_requested()->bool{
    static ENABLED:std::sync::OnceLock<bool>=std::sync::OnceLock::new();
    *ENABLED.get_or_init(||std::env::var("SCORCHED_SAVE_THUMBNAIL").ok().as_deref()==Some("1"))
        && visual_phase()==2
}

// OpenGL readback is bottom-up RGBA8; the native save stores top-down RGB565.
pub fn thumbnail_rgb565(frame:&[u8])->Vec<u16>{
    if frame.len()!=64*64*4{return Vec::new();}
    let mut out=vec![0u16;4096];
    for y in 0..64{
        for x in 0..64{
            let i=((63-y)*64+x)*4;
            out[y*64+x]=((frame[i] as u16>>3)<<11)|
                ((frame[i+1] as u16>>2)<<5)|(frame[i+2] as u16>>3);
        }
    }
    out
}
extern "C" fn capture_thumbnail(out:*mut u16)->i32{
    let phase=visual_phase();
    if out.is_null()||phase!=2{
        report(b"save_thumbnail_non_mission\0".as_ptr().cast(),phase,0,0,0);
        return 0;
    }
    let pixels=crate::cmd::read_save_thumbnail();
    if pixels.len()!=4096 || pixels.iter().all(|&p|p==pixels[0]){
        report(b"save_thumbnail_snapshot_invalid\0".as_ptr().cast(),pixels.len() as u32,0,0,0);
        return 0;
    }
    let zero=pixels.iter().filter(|&&p|p==0).count();
    let marker=pixels.iter().filter(|&&p|p==0x0821).count();
    let mut sorted=pixels.clone();
    sorted.sort_unstable();
    sorted.dedup();
    report(b"save_thumbnail_snapshot_pixels\0".as_ptr().cast(),sorted.len() as u32,zero as u32,marker as u32,0);
    unsafe{std::ptr::copy_nonoverlapping(pixels.as_ptr(),out,pixels.len());}
    1
}
#[cfg(test)]
mod thumbnail_tests{
    use super::*;
    #[test]
    fn readback_rgb565_top_down(){
        let mut rgba=vec![0u8;64*64*4];
        for y in 0..64{
            for x in 0..64{
                let i=(y*64+x)*4;
                if y>=32{rgba[i]=255;}else{rgba[i+2]=255;}
            }
        }
        let result=thumbnail_rgb565(&rgba);
        assert_eq!(result.len(),4096);
        assert_eq!(result[0],0xf800);
        assert_eq!(result[4095],0x001f);
        assert!(thumbnail_rgb565(&[0;32]).is_empty());
    }
}
