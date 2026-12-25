// SPDX-License-Identifier: GPL-3.0-or-later
//! Passive game-thread Glide API timings. One in four complete inter-swap
//! intervals is sampled when Log=1. Nested exported calls count only once.
//! LFB capture timing is an overlapping subset of the API totals.
use std::cell::RefCell;
use std::sync::OnceLock;
use std::time::{Duration, Instant};

#[derive(Clone,Copy)]
pub enum Group { Draw, Lfb, Read, Texture, State, Query, Other }
const GROUPS:usize=7;

#[derive(Default)]
struct Calls {
    count:[u64;GROUPS],
    ns:[u128;GROUPS],
    capture_count:u64,
    capture_ns:u128,
    scan_pixels:u128,
}
impl Calls {
    fn add(&mut self,group:Group,ns:u128){
        self.count[group as usize]+=1;
        self.ns[group as usize]+=ns;
    }
    fn merge(&mut self,other:&Calls){
        for i in 0..GROUPS{
            self.count[i]+=other.count[i];
            self.ns[i]+=other.ns[i];
        }
        self.capture_count+=other.capture_count;
        self.capture_ns+=other.capture_ns;
        self.scan_pixels+=other.scan_pixels;
    }
    fn api_ns(&self)->u128{self.ns.iter().sum()}
}
#[derive(Default)]
struct Budget{
    sampled:u32,
    unsampled:u32,
    sampled_ns:u128,
    unsampled_ns:u128,
    calls:Calls,
}
impl Budget{
    fn record(&mut self,active:bool,elapsed:Duration,calls:&Calls){
        if active{
            self.sampled+=1;
            self.sampled_ns+=elapsed.as_nanos();
            self.calls.merge(calls);
        }else{
            self.unsampled+=1;
            self.unsampled_ns+=elapsed.as_nanos();
        }
    }
    fn ready(&self)->bool{
        self.sampled_ns+self.unsampled_ns>=2_000_000_000 ||
            self.sampled+self.unsampled>=240
    }
    fn log(&self,frame:u32){
        let c=&self.calls;
        let us=|g:Group|c.ns[g as usize]/1000;
        crate::log::log!("SCORCHED_API_BUDGET frame_end={} sampled_frames={} unsampled_frames={} sampled_outside_us={} unsampled_outside_us={} api_us={} draw_us={} lfb_us={} read_us={} texture_us={} state_us={} query_us={} other_us={} api_calls={} lfb_calls={} lfb_capture_calls={} lfb_capture_us={} lfb_scan_pixels={}",
            frame,self.sampled,self.unsampled,self.sampled_ns/1000,self.unsampled_ns/1000,
            c.api_ns()/1000,us(Group::Draw),us(Group::Lfb),us(Group::Read),
            us(Group::Texture),us(Group::State),us(Group::Query),us(Group::Other),
            c.count.iter().sum::<u64>(),c.count[Group::Lfb as usize],
            c.capture_count,c.capture_ns/1000,c.scan_pixels);
    }
}
#[derive(Default)]
struct State{
    index:u32,
    active:bool,
    depth:u32,
    current:Calls,
    budget:Budget,
}
impl State{
    fn start_next(&mut self){
        self.index=self.index.wrapping_add(1);
        // Every fourth inter-swap interval; leave the other three as reference.
        self.active=self.index%4==1;
        self.depth=0;
        self.current=Calls::default();
    }
    fn finish(&mut self,outside:Option<Duration>)->Option<Budget>{
        if let Some(duration)=outside{
            if self.depth==0{
                self.budget.record(self.active,duration,&self.current);
            }
        }
        self.active=false;
        self.depth=0;
        self.current=Calls::default();
        self.budget.ready().then(||std::mem::take(&mut self.budget))
    }
    fn enter(&mut self)->Option<bool>{
        if !self.active{return None}
        self.depth+=1;
        Some(self.depth==1)
    }
    fn leave(&mut self,group:Group,ns:Option<u128>){
        if self.depth==0{return}
        self.depth-=1;
        if let Some(ns)=ns{self.current.add(group,ns);}
    }
}
thread_local! { static STATE:RefCell<State>=RefCell::new(State::default()); }
fn enabled()->bool{
    static LOG:OnceLock<bool>=OnceLock::new();
    *LOG.get_or_init(||std::env::var("SCORCHED_FIX_LOG").ok().as_deref()==Some("1"))
}

/// Entry and exit are called on the swap owner thread only. No timing
/// guards are active during grBufferSwap itself (already measured separately).
pub fn begin_interval(){
    if enabled(){let _=STATE.try_with(|s|s.borrow_mut().start_next());}
}
pub fn end_interval(frame:u32,outside:Option<Duration>){
    if !enabled(){return}
    let report=STATE.try_with(|s|s.borrow_mut().finish(outside)).ok().flatten();
    if let Some(report)=report{report.log(frame);}
}

pub struct ApiGuard{group:Group,active:bool,start:Option<Instant>}
pub fn enter(group:Group)->ApiGuard{
    let outer=if enabled(){
        STATE.try_with(|s|s.borrow_mut().enter()).ok().flatten()
    }else{None};
    ApiGuard{group,active:outer.is_some(),start:outer.filter(|outer|*outer).map(|_|Instant::now())}
}
impl Drop for ApiGuard{
    fn drop(&mut self){
        if !self.active{return}
        let ns=self.start.map(|start|start.elapsed().as_nanos());
        let _=STATE.try_with(|s|s.borrow_mut().leave(self.group,ns));
    }
}

// Measure only actual outstanding-buffer captures. Includes marker scan,
// conversion, clearing and queueing; it overlaps the enclosing API timer.
pub struct CaptureGuard{start:Option<Instant>,pixels:u128}
pub fn lfb_capture(w:u32,h:u32)->CaptureGuard{
    let active=enabled() && STATE.try_with(|s|s.borrow().active).unwrap_or(false);
    CaptureGuard{start:active.then(Instant::now),pixels:w as u128*h as u128}
}
impl Drop for CaptureGuard{
    fn drop(&mut self){
        let Some(start)=self.start else{return};
        let ns=start.elapsed().as_nanos();
        let _=STATE.try_with(|s|{
            let mut s=s.borrow_mut();
            if s.active{
                s.current.capture_count+=1;
                s.current.capture_ns+=ns;
                s.current.scan_pixels+=self.pixels;
            }
        });
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test] fn sampled_intervals_exclude_nested_and_unsampled_calls(){
        let mut s=State::default();
        s.start_next();
        assert_eq!(s.enter(),Some(true));
        assert_eq!(s.enter(),Some(false));
        s.leave(Group::Lfb,None);
        s.leave(Group::Draw,Some(12_000));
        assert!(s.finish(Some(Duration::from_millis(32))).is_none());
        for _ in 0..3{
            s.start_next();
            assert_eq!(s.enter(),None);
            assert!(s.finish(Some(Duration::from_millis(30))).is_none());
        }
        assert_eq!(s.budget.sampled,1);
        assert_eq!(s.budget.unsampled,3);
        assert_eq!(s.budget.calls.api_ns(),12_000);
        assert_eq!(s.budget.calls.count[Group::Draw as usize],1);
        assert_eq!(s.budget.calls.count[Group::Lfb as usize],0);
        assert_eq!(s.budget.sampled_ns,32_000_000);
        assert_eq!(s.budget.unsampled_ns,90_000_000);
        s.start_next();
        assert_eq!(s.enter(),Some(true));
        s.leave(Group::Lfb,Some(6_000));
        s.current.capture_ns=4_000;
        s.current.capture_count=1;
        s.current.scan_pixels=640*480;
        let b=s.finish(Some(Duration::from_secs(2))).unwrap();
        assert_eq!(b.sampled,2);
        assert_eq!(b.calls.api_ns(),18_000);
        assert_eq!(b.calls.capture_ns,4_000); // subset, never added twice
        assert_eq!(b.calls.capture_count,1);
        assert_eq!(b.calls.scan_pixels,307_200);
        assert_eq!(s.budget.sampled,0);
    }
}
