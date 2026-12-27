//! Optional exact dirty-page acceleration for the early Glide LFB.
//! The application writes to the same stable staging pointer as before.
//! Windows tracks writes to MEM_WRITE_WATCH pages, so untouched pages
//! are known to still contain the original marker. No guessing from HUD
//! geometry, no change to LFB ordering or decoding.
use std::{ffi::c_void, ops::{Deref,DerefMut}, ptr::NonNull};
use super::scorched_lfb_scan::{self,Scan};

const PAGE_BYTES: usize = 4096;
const PAGE_WORDS: usize = PAGE_BYTES / 4;
const MEM_COMMIT: u32 = 0x1000;
const MEM_RESERVE: u32 = 0x2000;
const MEM_WRITE_WATCH: u32 = 0x200000;
const MEM_RELEASE: u32 = 0x8000;
const PAGE_READWRITE: u32 = 4;
#[link(name="kernel32")]
unsafe extern "system" {
    fn VirtualAlloc(base: *mut c_void, size: usize, alloc_type: u32, protect: u32) -> *mut c_void;
    fn VirtualFree(base: *mut c_void, size: usize, free_type: u32) -> i32;
    fn GetWriteWatch(flags: u32, base: *mut c_void, size: usize, pages: *mut *mut c_void,
                      count: *mut usize, granularity: *mut u32) -> u32;
    fn ResetWriteWatch(base: *mut c_void, size: usize) -> u32;
}

fn enabled() -> bool {
    static ENABLE: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ENABLE.get_or_init(|| std::env::var("SCORCHED_GLIDE_LFB_WRITEWATCH").as_deref()==Ok("1"))
}

pub struct WriteBuffer {
    storage: Storage,
    queries: u64,
    pages: u64,
    scanned_bytes: u64,
}
enum Storage {
    Plain(Vec<u32>),
    Tracked(Tracked),
}
struct Tracked {
    ptr: NonNull<u32>,
    len: usize,
    marker: u32,
    active: bool,
    addresses: Vec<*mut c_void>,
}
// The owning LFB mutex serializes access, as it did with Vec<u32>; the
// native API already requires the game to finish its writes before
// returning control to Glide. The allocation never moves or resizes.
unsafe impl Send for Tracked {}

impl Drop for Tracked {
    fn drop(&mut self) { unsafe { VirtualFree(self.ptr.as_ptr().cast(),0,MEM_RELEASE); } }
}

#[derive(Debug)]
pub struct DirtyPages {
    // Sorted, nonoverlapping ranges in u32 words, inclusive/exclusive.
    ranges: Vec<(usize,usize)>,
}
impl DirtyPages {
    fn from_addresses(base: usize, bytes: usize, pages: &mut [*mut c_void]) -> Option<Self> {
        pages.sort_unstable_by_key(|p| *p as usize);
        let mut ranges: Vec<(usize,usize)> = Vec::new();
        for p in pages {
            let offset = (*p as usize).checked_sub(base)?;
            if offset % PAGE_BYTES != 0 || offset >= bytes { return None; }
            let start = offset / 4;
            let end = (offset.checked_add(PAGE_BYTES)?).min(bytes)/4;
            if let Some(last) = ranges.last_mut() {
                if start <= last.1 {
                    last.1 = last.1.max(end);
                    continue;
                }
            }
            ranges.push((start,end));
        }
        Some(Self {ranges})
    }
    // A page can contain one or more complete source rows; include any
    // partially covered row, then coalesce overlaps. The visible rectangle
    // is still scanned at exact pixel precision by the existing SIMD code.
    fn rows(&self, words_per_row: usize, h: usize) -> Vec<(usize,usize)> {
        let mut rows: Vec<(usize,usize)> = Vec::new();
        for &(start,end) in &self.ranges {
            let y0 = (start/words_per_row).min(h);
            let y1 = end.div_ceil(words_per_row).min(h);
            if y0>=y1 { continue; }
            if let Some(last) = rows.last_mut() {
                if y0<=last.1 {last.1=last.1.max(y1);continue;}
            }
            rows.push((y0,y1));
        }
        rows
    }
    fn page_count(&self) -> u64 {
        self.ranges.iter().map(|(a,b)| (b-a).div_ceil(PAGE_WORDS) as u64).sum()
    }
}

impl WriteBuffer {
    pub fn new(len: usize, marker: u32) -> Self {
        Self::new_with(len,marker,enabled())
    }
    fn new_with(len: usize, marker: u32, watch: bool) -> Self {
        let storage = if watch {
            match Tracked::new(len,marker) {
                Some(t) => {
                    crate::log::log!("SCORCHED_LFB_WRITEWATCH enabled=1 page_bytes={}",PAGE_BYTES);
                    Storage::Tracked(t)
                }
                None => {
                    crate::log::log!("SCORCHED_LFB_WRITEWATCH unavailable=allocation-or-reset fallback=full-scan");
                    Storage::Plain(vec![marker;len])
                }
            }
        } else { Storage::Plain(vec![marker;len]) };
        Self {storage,queries:0,pages:0,scanned_bytes:0}
    }

    pub fn dirty_prefix(&mut self, words: usize, marker: u32) -> Option<DirtyPages> {
        let Storage::Tracked(t) = &mut self.storage else {return None;};
        if !t.active {return None;}
        if marker!=t.marker || words>t.len || words%PAGE_WORDS!=0 || words==0 {
            t.active=false;
            crate::log::log!("SCORCHED_LFB_WRITEWATCH unavailable=layout-or-marker fallback=full-scan");
            return None;
        }
        let bytes = words*4;
        let mut count=t.addresses.len();
        let mut granularity=0u32;
        // Don't reset while querying: our own marker writes happen below.
        let status=unsafe {GetWriteWatch(0,t.ptr.as_ptr().cast(),bytes,t.addresses.as_mut_ptr(),&mut count,&mut granularity)};
        let dirty = if status==0 && granularity as usize==PAGE_BYTES && count<=t.addresses.len() {
            DirtyPages::from_addresses(t.ptr.as_ptr() as usize,bytes,&mut t.addresses[..count])
        } else {None};
        let Some(dirty)=dirty else {
            t.active=false;
            crate::log::log!("SCORCHED_LFB_WRITEWATCH unavailable=query status={} granularity={} count={} fallback=full-scan",status,granularity,count);
            return None;
        };
        self.queries+=1;
        self.pages+=dirty.page_count();
        self.scanned_bytes+=dirty.ranges.iter().map(|(a,b)| ((b-a)*4) as u64).sum::<u64>();
        if self.queries==1 || self.queries%10_000==0 {
            crate::log::log!("SCORCHED_LFB_WRITEWATCH captures={} dirty_pages={} dirty_bytes={}",self.queries,self.pages,self.scanned_bytes);
        }
        Some(dirty)
    }

    pub fn clear_prefix(&mut self, words: usize, marker: u32, dirty: Option<&DirtyPages>) {
        if let Some(pages)=dirty {
            if let Storage::Tracked(t)=&mut self.storage {
                if t.active {
                    if pages.ranges.is_empty() {return;}
                    let buf=unsafe {std::slice::from_raw_parts_mut(t.ptr.as_ptr(),t.len)};
                    for &(start,end) in &pages.ranges {buf[start..end].fill(marker);}
                    // Reset only the same prefix the native implementation
                    // clears. Dirty pages outside it must be retained for a
                    // later resolution change, not accidentally forgotten.
                    if unsafe {ResetWriteWatch(t.ptr.as_ptr().cast(),words*4)}!=0 {
                        t.active=false;
                        crate::log::log!("SCORCHED_LFB_WRITEWATCH unavailable=reset fallback=full-scan");
                    }
                    return;
                }
            }
        }
        self[..words].fill(marker);
    }
}
impl Tracked {
    fn new(len: usize, marker: u32) -> Option<Self> {
        let bytes=len.checked_mul(4)?;
        if bytes==0 || bytes%PAGE_BYTES!=0 {return None;}
        let ptr=NonNull::new(unsafe {VirtualAlloc(std::ptr::null_mut(),bytes,
            MEM_RESERVE|MEM_COMMIT|MEM_WRITE_WATCH,PAGE_READWRITE)}.cast::<u32>())?;
        let t=Self {ptr,len,marker,active:true,addresses:vec![std::ptr::null_mut();bytes/PAGE_BYTES]};
        unsafe {std::slice::from_raw_parts_mut(ptr.as_ptr(),len)}.fill(marker);
        if unsafe {ResetWriteWatch(ptr.as_ptr().cast(),bytes)}!=0 {return None;}
        Some(t)
    }
}
impl Deref for WriteBuffer {
    type Target=[u32];
    fn deref(&self)->&[u32] {
        match &self.storage {
            Storage::Plain(v)=>v,
            Storage::Tracked(t)=>unsafe {std::slice::from_raw_parts(t.ptr.as_ptr(),t.len)},
        }
    }
}
impl DerefMut for WriteBuffer {
    fn deref_mut(&mut self)->&mut [u32] {
        match &mut self.storage {
            Storage::Plain(v)=>v,
            Storage::Tracked(t)=>unsafe {std::slice::from_raw_parts_mut(t.ptr.as_ptr(),t.len)},
        }
    }
}

fn combine(bounds: &mut Option<(usize,usize,usize,usize)>, scan: Scan, offset: usize) -> bool {
    match scan {
        Scan::Reference => false,
        Scan::Fast(None)=>true,
        Scan::Fast(Some((x0,y0,x1,y1)))=>{
            *bounds=Some(match *bounds {
                Some((a,b,c,d))=>(a.min(x0),b.min(y0+offset),c.max(x1),d.max(y1+offset)),
                None=>(x0,y0+offset,x1,y1+offset)
            });
            true
        }
    }
}
pub fn scan16(buf:&[u16],stride:usize,w:usize,h:usize,marker:u16,dirty:Option<&DirtyPages>)->Scan {
    let Some(d)=dirty else {return scorched_lfb_scan::scan16(buf,stride,w,h,marker);};
    if stride==0 || stride%2!=0 || w>stride || stride.checked_mul(h).is_none_or(|n|n>buf.len()) {
        return Scan::Reference;
    }
    let mut bounds=None;
    for (a,b) in d.rows(stride/2,h) {
        if !combine(&mut bounds,scorched_lfb_scan::scan16(&buf[a*stride..b*stride],stride,w,b-a,marker),a) {
            return Scan::Reference;
        }
    }
    Scan::Fast(bounds)
}
pub fn scan32(buf:&[u32],stride:usize,w:usize,h:usize,marker:u32,dirty:Option<&DirtyPages>)->Scan {
    let Some(d)=dirty else {return scorched_lfb_scan::scan32(buf,stride,w,h,marker);};
    if stride==0 || w>stride || stride.checked_mul(h).is_none_or(|n|n>buf.len()) {return Scan::Reference;}
    let mut bounds=None;
    for (a,b) in d.rows(stride,h) {
        if !combine(&mut bounds,scorched_lfb_scan::scan32(&buf[a*stride..b*stride],stride,w,b-a,marker),a) {
            return Scan::Reference;
        }
    }
    Scan::Fast(bounds)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn exact_pages_and_resolution_prefix() {
        let marker=0x08210821;
        let mut buf=WriteBuffer::new_with(8*PAGE_WORDS,marker,true);
        // Actual Windows allocation must support tracking on the CI runner.
        assert!(buf.dirty_prefix(4*PAGE_WORDS,marker).unwrap().ranges.is_empty());
        buf[2*PAGE_WORDS+7]=0;
        buf[6*PAGE_WORDS+9]=0;
        let dirty=buf.dirty_prefix(4*PAGE_WORDS,marker).unwrap();
        assert_eq!(dirty.ranges,vec![(2*PAGE_WORDS,3*PAGE_WORDS)]);
        buf.clear_prefix(4*PAGE_WORDS,marker,Some(&dirty));
        assert_eq!(buf[2*PAGE_WORDS+7],marker);
        assert!(buf.dirty_prefix(4*PAGE_WORDS,marker).unwrap().ranges.is_empty());
        let dirty=buf.dirty_prefix(8*PAGE_WORDS,marker).unwrap();
        assert_eq!(dirty.ranges,vec![(6*PAGE_WORDS,7*PAGE_WORDS)]);
        assert_eq!(buf[6*PAGE_WORDS+9],0);
        buf.clear_prefix(8*PAGE_WORDS,marker,Some(&dirty));
        assert!(buf.iter().all(|v|*v==marker));
    }
    #[test]
    fn plain_fallback_keeps_the_same_prefix_semantics() {
        let marker=0x08210821;
        let mut buf=WriteBuffer::new_with(8*PAGE_WORDS,marker,false);
        buf[7]=0;buf[6*PAGE_WORDS+9]=0;
        assert!(buf.dirty_prefix(4*PAGE_WORDS,marker).is_none());
        buf.clear_prefix(4*PAGE_WORDS,marker,None);
        assert_eq!(buf[7],marker);
        assert_eq!(buf[6*PAGE_WORDS+9],0);
    }
    #[test]
    fn dirty_row_scans_match_full_scan() {
        let marker=0x08210821;
        let mut buf=WriteBuffer::new_with(8*PAGE_WORDS,marker,true);
        buf[2*PAGE_WORDS+7]=0;
        buf[5*PAGE_WORDS+11]=0;
        buf[7*PAGE_WORDS+700]=0; // outside visible width but within reset prefix
        let d=buf.dirty_prefix(8*PAGE_WORDS,marker).unwrap();
        let a=scan32(&buf,1024,640,8,marker,Some(&d));
        if let Scan::Fast(b)=a {assert_eq!(b,Some((7,2,12,6)));}
        let as16=unsafe{std::slice::from_raw_parts(buf.as_ptr().cast::<u16>(),buf.len()*2)};
        let a=scan16(as16,1024,640,16,marker as u16,Some(&d));
        if let Scan::Fast(b)=a {assert_eq!(b,Some((14,4,378,16)));}
        buf.clear_prefix(8*PAGE_WORDS,marker,Some(&d));
        assert!(buf.iter().all(|v|*v==marker));
    }
}
