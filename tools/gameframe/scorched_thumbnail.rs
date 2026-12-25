// SPDX-License-Identifier: GPL-3.0-or-later
//! Scope the RGB565/ARGB1555 repair to exact saved thumbnail tiles.
//! A save contains V2 + 16-byte name + 64x64 RGB565. The menu copies the
//! words into one of two 128x128 atlas textures. Do not reinterpret any
//! other texture or modify the original save/texture memory.
use std::io::Read;
use std::sync::OnceLock;

const SIDE: usize = 64;
const ATLAS: usize = 128;
const HEADER: usize = 21;
const BYTES: usize = SIDE * SIDE * 2;

pub fn enabled() -> bool {
    static ENABLED: OnceLock<bool> = OnceLock::new();
    *ENABLED.get_or_init(|| std::env::var("SCORCHED_SAVE_THUMBNAIL").ok().as_deref() == Some("1"))
}

fn saved_thumbnail(slot: usize) -> Option<[u8; BYTES]> {
    // These are the game's original relative file names. Only read the
    // fixed-size header and image, never the rest of the save.
    let mut f = std::fs::File::open(format!("sp{slot:02}.sav")).ok()?;
    let mut header = [0u8; HEADER];
    f.read_exact(&mut header).ok()?;
    if &header[..5] != b"V\x02\x00\x00\x00" { return None; }
    let mut data = [0u8; BYTES];
    f.read_exact(&mut data).ok()?;
    // Legacy placeholder images are not recoverable. Leave them unchanged.
    let first = &data[..2];
    if data.chunks_exact(2).all(|p| p == first) { return None; }
    Some(data)
}

fn tile_matches(raw: &[u8], x: usize, y: usize, saved: &[u8; BYTES]) -> bool {
    (0..SIDE).all(|r| {
        let start = ((y + r) * ATLAS + x) * 2;
        raw[start..start + SIDE * 2] == saved[r * SIDE * 2..(r + 1) * SIDE * 2]
    })
}

fn decode_565(raw: &[u8], rgba: &mut [u8], x: usize, y: usize) {
    for row in y..y+SIDE {
        for col in x..x+SIDE {
            let i = row * ATLAS + col;
            let v = u16::from_le_bytes([raw[i*2], raw[i*2+1]]);
            let r = ((v >> 11) & 31) as u8;
            let g = ((v >> 5) & 63) as u8;
            let b = (v & 31) as u8;
            rgba[i*4..i*4+4].copy_from_slice(&[
                (r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2), 255
            ]);
        }
    }
}

pub fn repair(raw: &[u8], rgba: &mut [u8], address: u32, mip_levels: usize) {
    // Call only from the largest level of an ARGB1555 128x128 texture
    // being decoded for the native menu. Bound I/O to at most eight
    // small reads, only at texture-cache refresh, not per draw/frame.
    if !enabled() || crate::scorched_pad::visual_phase() != 0 ||
        raw.len() != ATLAS*ATLAS*2 || rgba.len() != ATLAS*ATLAS*4 { return; }
    let mut repaired = 0u8;
    for slot in 0..8 {
        if repaired == 0xf { break; }
        let Some(saved) = saved_thumbnail(slot) else { continue };
        // Native slot index modulo four determines the atlas quadrant.
        let tile = slot % 4;
        if repaired & (1 << tile) != 0 { continue; }
        let x = (tile % 2)*SIDE;
        let y = (tile / 2)*SIDE;
        if tile_matches(raw, x, y, &saved) {
            decode_565(raw, rgba, x, y);
            repaired |= 1 << tile;
            crate::log::log!("SCORCHED_SAVE_THUMBNAIL_TEXTURE repaired slot={} address=0x{:X} quadrant={} levels={} source=RGB565 destination=RGBA8", slot, address, tile, mip_levels);
        }
    }
    // Diagnostic for a recognized atlas-size texture with no full match.
    // Log at most 32 non-matches over a session, without changing its pixels.
    if repaired == 0 {
        use std::sync::atomic::{AtomicU32, Ordering};
        static UNMATCHED: AtomicU32 = AtomicU32::new(0);
        if UNMATCHED.fetch_add(1, Ordering::Relaxed) < 32 {
            crate::log::log!("SCORCHED_SAVE_THUMBNAIL_TEXTURE no_match address=0x{:X} levels={}", address, mip_levels);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn exact_tile_only_and_opaque_rgb565() {
        let mut saved = [0u8; BYTES];
        saved[..2].copy_from_slice(&0xf800u16.to_le_bytes());
        saved[2..4].copy_from_slice(&0x07e0u16.to_le_bytes());
        saved[4..6].copy_from_slice(&0x001fu16.to_le_bytes());
        let mut raw = vec![0x33; ATLAS*ATLAS*2];
        for row in 0..SIDE {
            let offset = ((row+SIDE)*ATLAS+SIDE)*2;
            raw[offset..offset+SIDE*2].copy_from_slice(&saved[row*SIDE*2..(row+1)*SIDE*2]);
        }
        assert!(tile_matches(&raw,SIDE,SIDE,&saved));
        assert!(!tile_matches(&raw,0,0,&saved));
        let unchanged = raw.clone();
        let mut rgba = vec![0x22; ATLAS*ATLAS*4];
        decode_565(&raw,&mut rgba,SIDE,SIDE);
        let offset = (SIDE*ATLAS+SIDE)*4;
        assert_eq!(&rgba[offset..offset+16], &[255,0,0,255,0,255,0,255,0,0,255,255,0,0,0,255]);
        assert_eq!(&rgba[..4], &[0x22;4]);
        assert_eq!(raw, unchanged);
        raw[(SIDE*ATLAS+SIDE)*2+1] ^= 1;
        assert!(!tile_matches(&raw,SIDE,SIDE,&saved));
    }
}
