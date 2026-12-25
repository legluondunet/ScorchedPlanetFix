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

// GameFrame's front readback is top-down RGB565 at 1024 words per row.
// The qualified 3dfx mission uses a 640x480 logical surface.
fn sample_thumbnail(frame:&[u16],out:&mut [u16;4096])->bool{
    if frame.len()!=1024*480{return false;}
    for y in 0..64{
        for x in 0..64{
            out[y*64+x]=frame[((y*480+240)/64)*1024+(x*640+320)/64];
        }
    }
    out.iter().any(|&p|p!=out[0])
}
extern "C" fn capture_thumbnail(out:*mut u16)->i32{
    let phase=visual_phase();
    if out.is_null()||phase!=2{
        report(b"save_thumbnail_non_mission\0".as_ptr().cast(),phase,0,0,0);
        return 0;
    }
    let frame=crate::cmd::read(crate::consts::BUFFER_FRONT);
    let mut thumbnail=[0u16;4096];
    if !sample_thumbnail(&frame,&mut thumbnail){
        report(b"save_thumbnail_front_invalid\0".as_ptr().cast(),frame.len() as u32,0,0,0);
        return 0;
    }
    unsafe{std::ptr::copy_nonoverlapping(thumbnail.as_ptr(),out,thumbnail.len());}
    1
}
#[cfg(test)]
mod thumbnail_tests{
    use super::*;
    #[test]
    fn sample_top_down_rgb565(){
        let mut frame=vec![0u16;1024*480];
        for y in 0..480{
            frame[y*1024..y*1024+640].fill(if y<240{0xf800}else{0x001f});
        }
        let mut result=[0u16;4096];
        assert!(sample_thumbnail(&frame,&mut result));
        assert_eq!(result[0],0xf800);
        assert_eq!(result[4095],0x001f);
        assert!(!sample_thumbnail(&[0;32],&mut result));
        frame.fill(0x0821);
        assert!(!sample_thumbnail(&frame,&mut result));
    }
}
