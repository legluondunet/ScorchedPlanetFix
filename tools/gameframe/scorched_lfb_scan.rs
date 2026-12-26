//! Exact marker bounds for the pinned Glide early-LFB write buffer.
//! Only the unswizzled scan is accelerated. Pixel conversion and clearing
//! remain in the upstream LFB implementation.
type Bounds = (usize, usize, usize, usize); // exclusive right and bottom

pub enum Scan {
    Reference,
    Fast(Option<Bounds>),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Backend {
    Reference,
    Sse2,
    Avx2,
}

fn backend() -> Backend {
    static BACKEND: std::sync::OnceLock<Backend> = std::sync::OnceLock::new();
    *BACKEND.get_or_init(|| {
        let reference = std::env::var("SCORCHED_GLIDE_LFB_SCAN")
            .is_ok_and(|s| s.eq_ignore_ascii_case("reference"));
        let selected = if reference {
            Backend::Reference
        } else if std::arch::is_x86_feature_detected!("avx2") {
            Backend::Avx2
        } else if std::arch::is_x86_feature_detected!("sse2") {
            Backend::Sse2
        } else {
            Backend::Reference
        };
        crate::log::log!("SCORCHED_LFB_SCAN backend={:?}", selected);
        selected
    })
}

pub fn scan16(buf: &[u16], stride: usize, w: usize, h: usize, marker: u16) -> Scan {
    scan16_with(backend(), buf, stride, w, h, marker)
}
pub fn scan32(buf: &[u32], stride: usize, w: usize, h: usize, marker: u32) -> Scan {
    scan32_with(backend(), buf, stride, w, h, marker)
}
fn valid(len: usize, stride: usize, w: usize, h: usize) -> bool {
    w <= stride && stride.checked_mul(h).is_some_and(|n| n <= len)
}
fn scan16_with(b: Backend, buf: &[u16], stride: usize, w: usize, h: usize, marker: u16) -> Scan {
    if !valid(buf.len(), stride, w, h) { return Scan::Reference; }
    match b {
        Backend::Reference => Scan::Reference,
        Backend::Sse2 => Scan::Fast(unsafe { sse16(buf, stride, w, h, marker) }),
        Backend::Avx2 => Scan::Fast(unsafe { avx16(buf, stride, w, h, marker) }),
    }
}
fn scan32_with(b: Backend, buf: &[u32], stride: usize, w: usize, h: usize, marker: u32) -> Scan {
    if !valid(buf.len(), stride, w, h) { return Scan::Reference; }
    match b {
        Backend::Reference => Scan::Reference,
        Backend::Sse2 => Scan::Fast(unsafe { sse32(buf, stride, w, h, marker) }),
        Backend::Avx2 => Scan::Fast(unsafe { avx32(buf, stride, w, h, marker) }),
    }
}

#[cfg(target_arch = "x86")]
use std::arch::x86::*;
#[cfg(target_arch = "x86_64")]
use std::arch::x86_64::*;

// Each SIMD mask has one bit per byte, so a dirty pixel contributes
// two or four set bits. Ignore row padding and handle the tail exactly.
macro_rules! rows {
    ($buf:ident, $stride:ident, $w:ident, $h:ident, $lanes:expr, $bytes:expr, $ptr:ident, $dirty:expr, $px:ident, $changed:expr) => {{
        let (mut x0, mut y0, mut x1, mut y1) = (usize::MAX, usize::MAX, 0usize, 0usize);
        for y in 0..$h {
            let row = &$buf[y * $stride..y * $stride + $w];
            let mut x = 0;
            while x + $lanes <= $w {
                let $ptr = unsafe { row.as_ptr().add(x) };
                let dirty: u32 = $dirty;
                if dirty != 0 {
                    x0 = x0.min(x + dirty.trailing_zeros() as usize / $bytes);
                    x1 = x1.max(x + (31 - dirty.leading_zeros()) as usize / $bytes + 1);
                    y0 = y0.min(y);
                    y1 = y + 1;
                }
                x += $lanes;
            }
            while x < $w {
                let $px = row[x];
                if $changed {
                    x0 = x0.min(x);
                    x1 = x1.max(x + 1);
                    y0 = y0.min(y);
                    y1 = y + 1;
                }
                x += 1;
            }
        }
        if x0 == usize::MAX { None } else { Some((x0, y0, x1, y1)) }
    }};
}

#[target_feature(enable = "sse2")]
unsafe fn sse16(buf: &[u16], stride: usize, w: usize, h: usize, marker: u16) -> Option<Bounds> {
    let m = _mm_set1_epi16(marker as i16);
    rows!(buf, stride, w, h, 8, 2, ptr, {
        let v = unsafe { _mm_loadu_si128(ptr.cast()) };
        !(_mm_movemask_epi8(_mm_cmpeq_epi16(v, m)) as u32) & 0xffff
    }, px, px != marker)
}
#[target_feature(enable = "sse2")]
unsafe fn sse32(buf: &[u32], stride: usize, w: usize, h: usize, marker: u32) -> Option<Bounds> {
    let m = _mm_set1_epi32((marker & 0xff_ffff) as i32);
    let rgb = _mm_set1_epi32(0xff_ffff);
    rows!(buf, stride, w, h, 4, 4, ptr, {
        let v = unsafe { _mm_loadu_si128(ptr.cast()) };
        !(_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_and_si128(v, rgb), m)) as u32) & 0xffff
    }, px, px & 0xff_ffff != marker & 0xff_ffff)
}
#[target_feature(enable = "avx2")]
unsafe fn avx16(buf: &[u16], stride: usize, w: usize, h: usize, marker: u16) -> Option<Bounds> {
    let m = _mm256_set1_epi16(marker as i16);
    rows!(buf, stride, w, h, 16, 2, ptr, {
        let v = unsafe { _mm256_loadu_si256(ptr.cast()) };
        !(_mm256_movemask_epi8(_mm256_cmpeq_epi16(v, m)) as u32)
    }, px, px != marker)
}
#[target_feature(enable = "avx2")]
unsafe fn avx32(buf: &[u32], stride: usize, w: usize, h: usize, marker: u32) -> Option<Bounds> {
    let m = _mm256_set1_epi32((marker & 0xff_ffff) as i32);
    let rgb = _mm256_set1_epi32(0xff_ffff);
    rows!(buf, stride, w, h, 8, 4, ptr, {
        let v = unsafe { _mm256_loadu_si256(ptr.cast()) };
        !(_mm256_movemask_epi8(_mm256_cmpeq_epi32(_mm256_and_si256(v, rgb), m)) as u32)
    }, px, px & 0xff_ffff != marker & 0xff_ffff)
}

#[cfg(test)]
mod tests {
    use super::*;
    fn reference(w: usize, h: usize, changed: impl Fn(usize, usize) -> bool) -> Option<Bounds> {
        let (mut x0, mut y0, mut x1, mut y1) = (usize::MAX, usize::MAX, 0, 0);
        for y in 0..h {
            for x in 0..w {
                if changed(x, y) {
                    x0 = x0.min(x); y0 = y0.min(y);
                    x1 = x1.max(x + 1); y1 = y1.max(y + 1);
                }
            }
        }
        (x0 != usize::MAX).then_some((x0,y0,x1,y1))
    }
    #[test]
    fn exact_bounds_on_supported_backends() {
        let mut backends = Vec::new();
        if std::arch::is_x86_feature_detected!("sse2") { backends.push(Backend::Sse2); }
        if std::arch::is_x86_feature_detected!("avx2") { backends.push(Backend::Avx2); }
        let m16 = 0x0821u16;
        let m32 = 0x08210821u32;
        let mut rng = 0x23aab178u32;
        for w in [0,1,3,4,7,8,15,16,17,31,32,33,63,64,65,640] {
            for h in [0,1,2,7,15] {
                let stride = w + 11;
                for pattern in 0..9 {
                    // Start at an unaligned SIMD address.
                    let mut a = vec![m16;stride*h+1];
                    let mut b = vec![m32;stride*h+1];
                    for y in 0..h {
                        for x in 0..stride {
                            rng = rng.wrapping_mul(1664525).wrapping_add(1013904223);
                            let i = 1+y*stride+x;
                            let changed = x >= w || match pattern {
                                0 => false,
                                1 => x == 0 && y == 0,
                                2 => x+1 == w && y+1 == h,
                                3 => true,
                                4 => rng % 17 == 0,
                                5 => rng % 3 == 0,
                                6 => x == w/2 && y == h/2,
                                7 => y == h/2,
                                _ => x == w/2,
                            };
                            // Variation in alpha alone must never expand bounds.
                            b[i] = (m32 & 0xff_ffff) | (rng & 0xff00_0000);
                            if changed {
                                a[i] ^= 0xffff;
                                b[i] ^= 0xff_ffff;
                            }
                        }
                    }
                    let (a,b) = (&a[1..],&b[1..]);
                    let r16 = reference(w,h,|x,y| a[y*stride+x]!=m16);
                    let r32 = reference(w,h,|x,y| b[y*stride+x]&0xff_ffff!=m32&0xff_ffff);
                    for &backend in &backends {
                        match scan16_with(backend,a,stride,w,h,m16) {
                            Scan::Fast(bounds) => assert_eq!(bounds,r16,"16-bit {backend:?} {w}x{h} pattern {pattern}"),
                            _ => panic!("valid input must use fast path"),
                        }
                        match scan32_with(backend,b,stride,w,h,m32) {
                            Scan::Fast(bounds) => assert_eq!(bounds,r32,"32-bit {backend:?} {w}x{h} pattern {pattern}"),
                            _ => panic!("valid input must use fast path"),
                        }
                    }
                }
            }
        }
    }
    #[test]
    fn invalid_inputs_and_reference_mode_fall_back() {
        assert!(matches!(scan16_with(Backend::Sse2,&[0;2],2,3,1,0),Scan::Reference));
        assert!(matches!(scan32_with(Backend::Avx2,&[0;2],2,2,2,0),Scan::Reference));
        assert!(matches!(scan16_with(Backend::Sse2,&[],usize::MAX,1,2,0),Scan::Reference));
        assert!(matches!(scan32_with(Backend::Reference,&[0;4],2,2,2,0),Scan::Reference));
    }
}
