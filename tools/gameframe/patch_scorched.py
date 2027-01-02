#!/usr/bin/env python3
"""Scorched Planet-specific, pinned GameFrame fix: native desktop 4:3, one game window, configurable FPS.

Applied only to an ephemeral checkout of tanepiper/game-frame at its exact pinned
commit in GitHub Actions, never to the upstream source or CyberGladiatorsFix.
Hard fail if upstream changes any patch anchor: prevent silent incompatible fixes.
"""
from pathlib import Path
import sys
import re

ROOT = Path(__file__).resolve().parents[2] / "third_party/game-frame/wrappers/glide/src"


def replace(path: str, before: str, after: str) -> None:
    file = ROOT / path
    data = file.read_text(encoding="utf-8")
    count = data.count(before)
    if count != 1:
        raise RuntimeError(f"Pin mismatch {path}: expected one anchor, found {count}: {before[:90]!r}")
    file.write_text(data.replace(before, after, 1), encoding="utf-8")


def apply_fog_trial_patch() -> None:
    # Issue #26: opt-in A/B isolation of the fog stage, not a production fix.
    # Preserve the game-requested state and every other uniform/pipeline stage.
    replace("render/state.rs",
            '        (gl.Uniform1i)(p.loc("uFog"), fog);',
            """        let fog = scorched_fog_trial(s, fog);
        (gl.Uniform1i)(p.loc("uFog"), fog);""")
    state = ROOT / "render/state.rs"
    with state.open("a", encoding="utf-8") as out:
        out.write(r"""

// Temporary Scorched-only fog A/B trial; no settings file or save changes.
#[derive(Clone, Copy, PartialEq, Eq)]
enum ScorchedFogTrial { Normal, Observe, Off }

fn scorched_fog_trial_from(value: &str) -> ScorchedFogTrial {
    match value {
        "observe" => ScorchedFogTrial::Observe,
        "off" => ScorchedFogTrial::Off,
        _ => ScorchedFogTrial::Normal,
    }
}

fn scorched_fog_effective(trial: ScorchedFogTrial, requested: i32) -> i32 {
    if trial == ScorchedFogTrial::Off { 0 } else { requested }
}

fn scorched_fog_trial(s: &State, requested: i32) -> i32 {
    use std::sync::{OnceLock, atomic::{AtomicU8, Ordering}};
    static TRIAL: OnceLock<ScorchedFogTrial> = OnceLock::new();
    static SEEN: AtomicU8 = AtomicU8::new(0);
    let trial = *TRIAL.get_or_init(|| {
        scorched_fog_trial_from(&std::env::var("SCORCHED_GLIDE_FOG_TRIAL").unwrap_or_default())
    });
    let effective = scorched_fog_effective(trial, requested);
    if trial != ScorchedFogTrial::Normal {
        // One sample per shader fog mode, not per draw call.
        let bit = 1u8 << requested.clamp(0, 2);
        if SEEN.fetch_or(bit, Ordering::Relaxed) & bit == 0 {
            crate::log::log!("SCORCHED_FOG_TRIAL mode={} raw=0x{:08X} requested={} effective={} color=0x{:08X} table_first={} table_last={} table_min={} table_max={}",
                if trial == ScorchedFogTrial::Off {"off"} else {"observe"},
                s.fog_mode, requested, effective, s.fog_color,
                s.fog_table[0], s.fog_table[63],
                s.fog_table.iter().copied().min().unwrap_or(0),
                s.fog_table.iter().copied().max().unwrap_or(0));
        }
    }
    effective
}

#[cfg(test)]
mod scorched_fog_trial_tests {
    use super::*;
    #[test]
    fn only_explicit_off_bypasses_the_shader_fog() {
        for value in ["", "0", "1", "OFF", "invalid", "observe", "off"] {
            for mode in 0..=2 {
                let effective = scorched_fog_effective(scorched_fog_trial_from(value), mode);
                assert_eq!(effective, if value == "off" { 0 } else { mode });
            }
        }
    }
}
""")


def apply_horizon_trial_patch() -> None:
    # Issue #26: the no-fog screenshot still has a black band. Mark the
    # origin of dark pixels, rather than globally increasing brightness.
    replace("render/shaders.rs",
            "uniform int uFog;        // 0 off, 1 iterated alpha, 2 table",
            """uniform int uFog;        // 0 off, 1 iterated alpha, 2 table
uniform int uScorchedHorizon; // diagnostic-only false colours""")
    replace("render/shaders.rs",
            """    if (uFog == 2) c = mix(c, uFogColor, fogTable(vOow) / 255.0);
    else if (uFog == 1) c = mix(c, uFogColor, vColor.a);
    oColor = vec4(c, a);""",
            """    vec3 beforeFog = c;
    if (uFog == 2) c = mix(c, uFogColor, fogTable(vOow) / 255.0);
    else if (uFog == 1) c = mix(c, uFogColor, vColor.a);
    // Keep alpha, chroma and rasterization unchanged. Mark only fragments
    // whose final RGB is nearly black (8/255 or below before presentation).
    if (uScorchedHorizon == 3 || uScorchedHorizon == 4) {
        // Only the exact flat RGB(8,8,8) state receives marker 3/4.
        // Respect all of the existing alpha/chroma tests. The colour bands
        // reveal whether the horizon and the shadows share fog coordinates.
        int band;
        if (uScorchedHorizon == 3) {
            float f = fogTable(vOow);
            band = f < 64.0 ? 0 : f < 128.0 ? 1 : f < 192.0 ? 2 :
                   f < 230.0 ? 3 : f < 250.0 ? 4 : f < 254.5 ? 5 : 6;
        } else {
            float w = 1.0 / max(vOow, 1e-9);
            band = w < 16.0 ? 0 : w < 64.0 ? 1 : w < 256.0 ? 2 :
                   w < 1024.0 ? 3 : w < 4096.0 ? 4 : w < 16384.0 ? 5 : 6;
        }
        if      (band == 0) c = vec3(1.0, 0.0, 0.0); // red
        else if (band == 1) c = vec3(1.0, 0.5, 0.0); // orange
        else if (band == 2) c = vec3(1.0, 1.0, 0.0); // yellow
        else if (band == 3) c = vec3(0.0, 1.0, 0.0); // green
        else if (band == 4) c = vec3(0.0, 1.0, 1.0); // cyan
        else if (band == 5) c = vec3(0.0, 0.0, 1.0); // blue
        else                c = vec3(1.0, 0.0, 1.0); // magenta
    } else if (uScorchedHorizon != 0 && all(lessThanEqual(c, vec3(8.0 / 255.0)))) {
        if (any(greaterThan(beforeFog, vec3(8.0 / 255.0)))) {
            c = vec3(0.0, 1.0, 0.0); // green: darkened by fog
        } else if (uScorchedHorizon == 2 && uCC.x == 1 && uCC.z == 1 &&
                   uCCInvert == 0) {
            // FUNC_LOCAL + LOCAL_CONSTANT, no inversion: the dark RGB
            // was supplied directly by the game (no texture or lighting).
            c = vec3(0.0, 0.0, 1.0);
        } else if (uTexFn != 0 && uTexFn != 10 && uCC.w == 1 &&
                   all(lessThanEqual(tex.rgb, vec3(8.0 / 255.0)))) {
            c = vec3(1.0, 1.0, 0.0); // yellow: dark sampled texture
        } else if (uScorchedHorizon == 2 && uCC.x == 3 && uCC.y == 1 &&
                   uCC.w == 1 && uCCInvert == 0 && uCC.z == 1 &&
                   all(lessThanEqual(uConst.rgb, vec3(8.0 / 255.0)))) {
            c = vec3(1.0, 0.5, 0.0); // orange: texture x dark constant
        } else if (uScorchedHorizon == 2 && uCC.x == 3 && uCC.y == 1 &&
                   uCC.w == 1 && uCCInvert == 0 && uCC.z == 0 &&
                   all(lessThanEqual(vColor.rgb, vec3(8.0 / 255.0)))) {
            c = vec3(1.0, 0.0, 0.0); // red: texture x dark iterated vertex colour
        } else {
            c = vec3(1.0, 0.0, 1.0); // magenta: dark before fog, other source
        }
    }
    oColor = vec4(c, a);""")
    replace("render/shaders.rs",
            '"uConst", "uChroma", "uKey", "uFog", "uFogTable", "uFogColor",',
            '"uConst", "uChroma", "uKey", "uFog", "uFogTable", "uFogColor", "uScorchedHorizon",')
    replace("render/state.rs",
            '        (gl.Uniform1i)(p.loc("uFog"), fog);',
            """        (gl.Uniform1i)(p.loc("uFog"), fog);
        let horizon = scorched_horizon_trial();
        // This uniform is zero by default after linking; an environment
        // variable is read once per process, so normal mode needs no GL call.
        let marker = scorched_horizon_marker(horizon);
        if marker != 0 {
            // In the selective trials, reset to zero for every ineligible
            // state. No false-colour carry-over to terrain, HUD or menus.
            let selected = scorched_horizon_state_marker(horizon, s, fog);
            (gl.Uniform1i)(p.loc("uScorchedHorizon"), selected);
            if selected >= 3 {
                scorched_horizon_distance_table(s);
            }
        }
        if horizon != ScorchedHorizonTrial::Normal && marker < 3 {
            scorched_horizon_state(s, fog);
        }""")
    replace("render/state.rs",
            "            (gl.DepthFunc)(NEVER + (s.depth_func & 7));",
            """            (gl.DepthFunc)(NEVER + scorched_horizon_depth_func(scorched_horizon_trial(), s.depth_func));""")
    replace("render/mod.rs",
            """            (gl.ClearColor)(c(16), c(8), c(0), alpha as f32 / 255.0);""",
            """            let [r, g, b] = state::scorched_horizon_clear_rgb([c(16), c(8), c(0)]);
            (gl.ClearColor)(r, g, b, alpha as f32 / 255.0);""")
    with (ROOT / "render/state.rs").open("a", encoding="utf-8") as out:
        out.write(r"""

// Explicit, process-local diagnostics. Neither mode is enabled by default.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum ScorchedHorizonTrial { Normal, Classify, Source, DepthAlways, FlatFog, FlatW }

fn scorched_horizon_trial_from(value: &str) -> ScorchedHorizonTrial {
    match value {
        "classify" => ScorchedHorizonTrial::Classify,
        "source" => ScorchedHorizonTrial::Source,
        "depth-always" => ScorchedHorizonTrial::DepthAlways,
        "flat-fog" => ScorchedHorizonTrial::FlatFog,
        "flat-w" => ScorchedHorizonTrial::FlatW,
        _ => ScorchedHorizonTrial::Normal,
    }
}

fn scorched_horizon_trial() -> ScorchedHorizonTrial {
    static TRIAL: std::sync::OnceLock<ScorchedHorizonTrial> = std::sync::OnceLock::new();
    *TRIAL.get_or_init(|| {
        let trial = scorched_horizon_trial_from(
            &std::env::var("SCORCHED_GLIDE_HORIZON_TRIAL").unwrap_or_default());
        if trial != ScorchedHorizonTrial::Normal {
            crate::log::log!("SCORCHED_HORIZON_TRIAL mode={trial:?}");
        }
        trial
    })
}

fn scorched_horizon_marker(trial: ScorchedHorizonTrial) -> i32 {
    match trial {
        ScorchedHorizonTrial::Classify => 1,
        ScorchedHorizonTrial::Source => 2,
        ScorchedHorizonTrial::FlatFog => 3,
        ScorchedHorizonTrial::FlatW => 4,
        _ => 0,
    }
}

fn scorched_horizon_state_marker(trial: ScorchedHorizonTrial, s: &State, fog: i32) -> i32 {
    let marker = scorched_horizon_marker(trial);
    if marker >= 3 && scorched_atmosphere_kind(s, fog) != 1 { 0 } else { marker }
}

// Record the exact native fog table for the marked flat state. At most four
// distinct tables per process, not per draw or frame.
fn scorched_horizon_distance_table(s: &State) {
    use std::sync::{Mutex, OnceLock};
    static SEEN: OnceLock<Mutex<Vec<[u8; 64]>>> = OnceLock::new();
    let mut seen = SEEN.get_or_init(|| Mutex::new(Vec::new())).lock().unwrap_or_else(|e| e.into_inner());
    if seen.len() >= 4 || seen.contains(&s.fog_table) { return; }
    seen.push(s.fog_table);
    crate::log::log!("SCORCHED_HORIZON_DISTANCE constant=0x{:08X} table={:?}", s.constant, s.fog_table);
}

fn scorched_horizon_depth_func(trial: ScorchedHorizonTrial, requested: u32) -> u32 {
    if trial == ScorchedHorizonTrial::DepthAlways { 7 } else { requested & 7 }
}

fn scorched_horizon_clear(trial: ScorchedHorizonTrial, rgb: [f32; 3]) -> [f32; 3] {
    if matches!(trial, ScorchedHorizonTrial::Classify | ScorchedHorizonTrial::Source) && rgb == [0.0; 3] {
        [0.0, 1.0, 1.0] // cyan: black game clear colour, not a drawn triangle
    } else { rgb }
}

pub(super) fn scorched_horizon_clear_rgb(rgb: [f32; 3]) -> [f32; 3] {
    scorched_horizon_clear(scorched_horizon_trial(), rgb)
}

// Bounded, once-per-state telemetry for fog/depth draws or dark flat RGB.
// Do not trace individual triangles or grow the log without limit.
fn scorched_horizon_state(s: &State, effective_fog: i32) {
    use std::sync::{Mutex, OnceLock};
    static SEEN: OnceLock<Mutex<Vec<[u32; 17]>>> = OnceLock::new();
    // In a flat-constant draw the RGB is itself the source. Keep every
    // observed dark constant separate; do not treat unrelated changing
    // constants (for example fade or object state) as new states.
    let [r, g, b] = rgb(s.constant);
    let dark_flat = s.cc[0] == FUNC_LOCAL && s.cc[2] == LOCAL_CONSTANT &&
        s.cc[4] == 0 && r <= 8.0/255.0 && g <= 8.0/255.0 && b <= 8.0/255.0;
    let flat_rgb = if dark_flat { s.constant & 0x00ff_ffff } else { u32::MAX };
    if s.fog_mode == 0 && s.depth_mode == DEPTHBUFFER_DISABLE && !dark_flat { return; }
    let key = [s.fog_mode, s.depth_mode, s.depth_func, s.depth_mask as u32,
        s.cc[0], s.cc[1], s.cc[2], s.cc[3], s.cc[4], s.tex_fn,
        s.chroma as u32, s.alpha_test[0], s.blend[0], s.blend[1],
        s.source.is_some() as u32, s.uses_texture() as u32, flat_rgb];
    let mut seen = SEEN.get_or_init(|| Mutex::new(Vec::new())).lock().unwrap_or_else(|e| e.into_inner());
    if seen.len() >= 48 || seen.contains(&key) { return; }
    seen.push(key);
    crate::log::log!("SCORCHED_HORIZON_STATE raw_fog=0x{:X} fog={} color=0x{:08X} depth_mode={} depth_func={} depth_write={} cc={:?} tex_fn={} source={} texture_used={} chroma={} alpha_test={:?} blend={:?} constant=0x{:08X}",
        s.fog_mode, effective_fog, s.fog_color, s.depth_mode, s.depth_func,
        s.depth_mask, s.cc, s.tex_fn, s.source.is_some(), s.uses_texture(),
        s.chroma, s.alpha_test, s.blend, s.constant);
    if dark_flat {
        crate::log::log!("SCORCHED_HORIZON_FLAT rgb=0x{:06X} fog={} depth_mode={} texture_used={}",
            flat_rgb, effective_fog, s.depth_mode, s.uses_texture());
    }
}

#[cfg(test)]
mod scorched_horizon_trial_tests {
    use super::*;
    #[test]
    fn selective_distance_markers_exclude_other_states() {
        let mut s = State::new(640, 480);
        for (trial, marker) in [(ScorchedHorizonTrial::FlatFog, 3), (ScorchedHorizonTrial::FlatW, 4)] {
            s.fog_mode = 2;
            s.blend = [1, 5, 4, 0];
            s.alpha_test = [5, 0];
            s.cc = [1, 0, 1, 2, 0];
            s.constant = 0xff08_0808;
            assert_eq!(scorched_horizon_state_marker(trial, &s, 2), marker);
            assert_eq!(scorched_horizon_state_marker(trial, &s, 0), 0);
            s.constant = 0xff00_0000;
            assert_eq!(scorched_horizon_state_marker(trial, &s, 2), 0);
            s.constant = 0xff08_0808;
            s.cc = [3, 1, 0, 1, 0];
            assert_eq!(scorched_horizon_state_marker(trial, &s, 2), 0);
        }
    }

    #[test]
    fn horizon_diagnostics_are_independent_and_opt_in() {
        for value in ["", "0", "1", "invalid", "Classify", "off", "classify", "source", "depth-always", "flat-fog", "flat-w"] {
            let trial = scorched_horizon_trial_from(value);
            assert_eq!(scorched_horizon_marker(trial), match value {
                "classify" => 1, "source" => 2, "flat-fog" => 3, "flat-w" => 4, _ => 0
            });
            for func in 0..=15 {
                assert_eq!(scorched_horizon_depth_func(trial, func),
                    if value == "depth-always" { 7 } else { func & 7 });
            }
            assert_eq!(scorched_horizon_clear(trial, [0.0; 3]),
                if matches!(value, "classify" | "source") { [0.0, 1.0, 1.0] } else { [0.0; 3] });
            assert_eq!(scorched_horizon_clear(trial, [0.1, 0.0, 0.0]), [0.1, 0.0, 0.0]);
        }
    }
}
""")


def apply_atmosphere_patch() -> None:
    # Optional visual enhancement, not a claim about native Voodoo accuracy.
    # Limit it to the three fog-enabled world states observed in test D.
    replace("render/shaders.rs",
            "uniform int uScorchedHorizon; // diagnostic-only false colours",
            """uniform int uScorchedHorizon; // diagnostic-only false colours
uniform int uScorchedAtmosphere; // 0 original, 1/2 legacy, 3/4 selective far fog""")
    replace("render/shaders.rs",
            "    if (uFog == 2) c = mix(c, uFogColor, fogTable(vOow) / 255.0);",
            """    if (uFog == 2) {
        float f = fogTable(vOow) / 255.0;
        // A restrained, slightly warm neutral haze, not a global gamma lift.
        // At maximum fog the terrain joins the same colour as the flat band.
        const vec3 haze = vec3(48.0, 35.0, 30.0) / 255.0;
        if (uScorchedAtmosphere == 1) {
            c = haze;
        } else if (uScorchedAtmosphere == 2 && uTexFn != 0 && uTexFn != 10) {
            c = mix(c, haze, f * f);
        } else if (uScorchedAtmosphere == 3 ||
                   (uScorchedAtmosphere == 4 && uTexFn != 0 && uTexFn != 10)) {
            // Test I: near shadows <64/255; the far flat band is 230..<250.
            // Keep native opacity and the exact native RGB below 192/255.
            // Fade only the fog colour (not the whole object) through the
            // gap to full warm haze at 230/255; no changes to alpha/depth.
            float farWeight = smoothstep(192.0 / 255.0, 230.0 / 255.0, f);
            c = mix(c, mix(uFogColor, haze, farWeight), f);
        } else {
            c = mix(c, uFogColor, f);
        }
    }""")
    replace("render/shaders.rs",
            '"uFogColor", "uScorchedHorizon",',
            '"uFogColor", "uScorchedHorizon", "uScorchedAtmosphere",')
    replace("render/state.rs",
            "        if fog == 2 {",
            """        // Explicit diagnostic modes take precedence. Update the uniform
        // on every draw while enabled so nothing leaks into the HUD or menus.
        let atmosphere = scorched_atmosphere_mode();
        if atmosphere != ScorchedAtmosphereMode::Off {
            let kind = if horizon == ScorchedHorizonTrial::Normal {
                scorched_atmosphere_filter(atmosphere, scorched_atmosphere_kind(s, fog))
            } else { 0 };
            (gl.Uniform1i)(p.loc("uScorchedAtmosphere"), kind);
            scorched_atmosphere_log(kind);
        }
        if fog == 2 {""")
    with (ROOT / "render/state.rs").open("a", encoding="utf-8") as out:
        out.write(r"""

// Launcher supplies this process-local value from [3DFX] in the root INI.
// One build can test either treatment by itself; the selected mode is fixed
// for the entire process to keep the comparison and uniform reset predictable.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum ScorchedAtmosphereMode { Off, Both, HorizonOnly, FogOnly, FarHorizon, FarWorld }

fn scorched_atmosphere_from(value: &str, trial: &str) -> ScorchedAtmosphereMode {
    if value != "1" { return ScorchedAtmosphereMode::Off; }
    match trial {
        "" | "both" => ScorchedAtmosphereMode::Both,
        "horizon-only" => ScorchedAtmosphereMode::HorizonOnly,
        "fog-only" => ScorchedAtmosphereMode::FogOnly,
        "far-horizon" => ScorchedAtmosphereMode::FarHorizon,
        "far-world" => ScorchedAtmosphereMode::FarWorld,
        _ => ScorchedAtmosphereMode::Off,
    }
}

fn scorched_atmosphere_mode() -> ScorchedAtmosphereMode {
    static MODE: std::sync::OnceLock<ScorchedAtmosphereMode> = std::sync::OnceLock::new();
    *MODE.get_or_init(|| {
        let mode = scorched_atmosphere_from(
            &std::env::var("SCORCHED_GLIDE_ENHANCED_ATMOSPHERE").unwrap_or_default(),
            &std::env::var("SCORCHED_GLIDE_ATMOSPHERE_TRIAL").unwrap_or_default());
        crate::log::log!("SCORCHED_ATMOSPHERE enabled={} mode={mode:?}",
            (mode != ScorchedAtmosphereMode::Off) as u8);
        mode
    })
}

fn scorched_atmosphere_filter(mode: ScorchedAtmosphereMode, kind: i32) -> i32 {
    match (mode, kind) {
        (ScorchedAtmosphereMode::Both | ScorchedAtmosphereMode::HorizonOnly, 1) => 1,
        (ScorchedAtmosphereMode::Both | ScorchedAtmosphereMode::FogOnly, 2) => 2,
        (ScorchedAtmosphereMode::FarHorizon | ScorchedAtmosphereMode::FarWorld, 1) => 3,
        (ScorchedAtmosphereMode::FarWorld, 2) => 4,
        _ => 0,
    }
}

fn scorched_atmosphere_kind(s: &State, effective_fog: i32) -> i32 {
    // Black table fog, no depth test/write, original opaque world-draw
    // combiner/blend/alpha setup. Never touch fog-free UI or other effects.
    if effective_fog != 2 || s.fog_mode != 2 || s.fog_color & 0x00ff_ffff != 0 ||
        s.depth_mode != DEPTHBUFFER_DISABLE || s.depth_mask || s.chroma ||
        s.alpha_test != [5, 0] || s.blend != [1, 5, 4, 0] || s.tex_fn != 1 {
        return 0;
    }
    if s.cc == [1, 0, 1, 2, 0] && s.constant == 0xff08_0808 && !s.uses_texture() {
        1 // flat RGB(8,8,8): far horizon and some nearby shadows
    } else if (s.cc == [3, 1, 0, 1, 0] || s.cc == [3, 1, 1, 1, 0]) && s.uses_texture() {
        2 // textured world; shader also checks actual texture binding
    } else { 0 }
}

fn scorched_atmosphere_log(kind: i32) {
    use std::sync::atomic::{AtomicU8, Ordering};
    static SEEN: AtomicU8 = AtomicU8::new(0);
    if kind == 0 { return; }
    let bit = 1u8 << kind;
    if SEEN.fetch_or(bit, Ordering::Relaxed) & bit == 0 {
        crate::log::log!("SCORCHED_ATMOSPHERE matched={} haze=0x30231E",
            match kind {
                1 => "flat_horizon",
                2 => "textured_world",
                3 => "far_flat fog_ramp=192..230",
                4 => "far_textured fog_ramp=192..230",
                _ => "unknown",
            });
    }
}

#[cfg(test)]
mod scorched_atmosphere_tests {
    use super::*;
    #[test]
    fn only_explicit_one_enables_enhancement() {
        for value in ["", "0", "true", "off", "2"] {
            for trial in ["", "both", "horizon-only", "fog-only", "far-horizon", "far-world", "invalid"] {
                assert_eq!(scorched_atmosphere_from(value, trial), ScorchedAtmosphereMode::Off);
            }
        }
        for (trial,mode,kinds) in [
            ("",ScorchedAtmosphereMode::Both,[0,1,2]),
            ("both",ScorchedAtmosphereMode::Both,[0,1,2]),
            ("horizon-only",ScorchedAtmosphereMode::HorizonOnly,[0,1,0]),
            ("fog-only",ScorchedAtmosphereMode::FogOnly,[0,0,2]),
            ("far-horizon",ScorchedAtmosphereMode::FarHorizon,[0,3,0]),
            ("far-world",ScorchedAtmosphereMode::FarWorld,[0,3,4]),
            ("invalid",ScorchedAtmosphereMode::Off,[0,0,0]),
        ] {
            assert_eq!(scorched_atmosphere_from("1", trial), mode);
            for (kind,expected) in kinds.iter().copied().enumerate() {
                assert_eq!(scorched_atmosphere_filter(mode, kind as i32), expected);
            }
        }
    }
    #[test]
    fn only_matching_black_fog_world_states_are_enhanced() {
        let mut s = State::new(640, 480);
        assert_eq!(scorched_atmosphere_kind(&s, 0), 0);
        s.fog_mode = 2;
        s.blend = [1, 5, 4, 0];
        s.alpha_test = [5, 0];
        s.cc = [1, 0, 1, 2, 0];
        s.constant = 0xff08_0808;
        assert_eq!(scorched_atmosphere_kind(&s, 2), 1);
        assert_eq!(scorched_atmosphere_kind(&s, 0), 0);
        s.constant = 0xff00_0000;
        assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
        for cc in [[3, 1, 0, 1, 0], [3, 1, 1, 1, 0]] {
            s.cc = cc;
            assert_eq!(scorched_atmosphere_kind(&s, 2), 2);
            s.fog_color = 0x0000_0001;
            assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
            s.fog_color = 0;
            s.chroma = true;
            assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
            s.chroma = false;
            s.depth_mask = true;
            assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
            s.depth_mask = false;
            s.blend = [1, 0, 1, 0];
            assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
            s.blend = [1, 5, 4, 0];
            s.fog_mode = 0;
            assert_eq!(scorched_atmosphere_kind(&s, 2), 0);
            s.fog_mode = 2;
        }
    }
}
""")


def apply_shadow_trial_patch() -> None:
    # First shadow A/B: reuse the native flat projection. The measured near
    # fog band is a candidate, not established caster identity (bird bodies
    # can share it). Never recolour the horizon or change depth/order/timing.
    replace("render/shaders.rs",
            "uniform int uScorchedAtmosphere; // 0 original, 1/2 legacy, 3/4 selective far fog",
            """uniform int uScorchedAtmosphere; // 0 original, 1/2 legacy, 3/4 selective far fog
uniform int uScorchedShadowTrial; // 0 native, 1 isolate, 2 attenuate native alpha""")
    replace("render/shaders.rs",
            "    oColor = vec4(c, a);",
            """    // The existing source-alpha blend already composites with the
    // terrain. Change opacity only after the native alpha/chroma tests;
    // leave the far fog colour, texture, depth and all other draws intact.
    if (uScorchedShadowTrial != 0 && uFog == 2 && uTexFn == 10) {
        float shadowFog = fogTable(vOow);
        if (uScorchedShadowTrial == 1 && shadowFog < 64.0) discard;
        if (uScorchedShadowTrial == 2 && shadowFog < 128.0) {
            float nativeWeight = smoothstep(64.0, 128.0, shadowFog);
            a *= mix(96.0 / 255.0, 1.0, nativeWeight);
        }
    }
    oColor = vec4(c, a);""")
    replace("render/shaders.rs",
            '"uFogColor", "uScorchedHorizon", "uScorchedAtmosphere",',
            '"uFogColor", "uScorchedHorizon", "uScorchedAtmosphere", "uScorchedShadowTrial",')
    # Update at batch submission, not only dirty state transitions: a
    # mission/menu transition or triangle/line switch may reuse the state.
    replace("render/mod.rs",
            "            (gl.DrawArrays)(self.prim, 0, n as i32);",
            """            let trial = state::scorched_shadow_trial();
            if trial != 0 {
                let marker = state::scorched_shadow_marker(
                    trial, &self.state, crate::scorched_pad::visual_phase(),
                    self.prim == TRIANGLES, g.frame.front);
                (gl.Uniform1i)(g.programs.scene.loc("uScorchedShadowTrial"), marker);
                state::scorched_shadow_log(marker);
            }
            (gl.DrawArrays)(self.prim, 0, n as i32);""")
    with (ROOT / "render/state.rs").open("a", encoding="utf-8") as out:
        out.write(r"""

// Diagnostic only. Do not expose a production setting until shadow
// provenance (including birds, buildings and other levels) is established.
fn scorched_shadow_from(value: &str) -> i32 {
    match value {
        "hide-near" => 1,
        "alpha-near" => 2,
        _ => 0,
    }
}

pub(super) fn scorched_shadow_trial() -> i32 {
    static TRIAL: std::sync::OnceLock<i32> = std::sync::OnceLock::new();
    *TRIAL.get_or_init(|| {
        let trial = scorched_shadow_from(
            &std::env::var("SCORCHED_GLIDE_SHADOW_TRIAL").unwrap_or_default());
        if trial != 0 {
            crate::log::log!("SCORCHED_SHADOW_TRIAL mode={} scope=mission-back-triangles",
                if trial == 1 { "hide-near" } else { "alpha-near" });
        }
        trial
    })
}

fn scorched_shadow_candidate(trial: i32, s: &State, phase: u32,
                            triangles: bool, front: bool) -> i32 {
    if matches!(trial, 1 | 2) && phase == 2 && triangles && !front &&
        s.color_mask.0 && scorched_atmosphere_kind(s, 2) == 1 {
        trial
    } else { 0 }
}

pub(super) fn scorched_shadow_marker(trial: i32, s: &State, phase: u32,
                                    triangles: bool, front: bool) -> i32 {
    if scorched_horizon_trial() != ScorchedHorizonTrial::Normal ||
        scorched_fog_trial(s, 2) != 2 {
        return 0;
    }
    scorched_shadow_candidate(trial, s, phase, triangles, front)
}

pub(super) fn scorched_shadow_log(marker: i32) {
    use std::sync::atomic::{AtomicBool, Ordering};
    static SEEN: AtomicBool = AtomicBool::new(false);
    if marker != 0 && !SEEN.swap(true, Ordering::Relaxed) {
        crate::log::log!("SCORCHED_SHADOW_TRIAL matched=flat-candidate mode={} fog_hide_lt=64 fog_alpha_ramp=64..128 peak_alpha_scale=96/255",
            if marker == 1 { "hide-near" } else { "alpha-near" });
    }
}

#[cfg(test)]
mod scorched_shadow_tests {
    use super::*;
    #[test]
    fn disabled_unless_explicit_and_never_touches_other_states() {
        for value in ["", "0", "1", "on", "soft", "invalid"] {
            assert_eq!(scorched_shadow_from(value), 0);
        }
        assert_eq!(scorched_shadow_from("hide-near"), 1);
        assert_eq!(scorched_shadow_from("alpha-near"), 2);
        let mut s = State::new(640, 480);
        s.fog_mode = 2;
        s.blend = [1, 5, 4, 0];
        s.alpha_test = [5, 0];
        s.cc = [1, 0, 1, 2, 0];
        s.constant = 0xff08_0808;
        for trial in [1, 2] {
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), trial);
            assert_eq!(scorched_shadow_candidate(0, &s, 2, true, false), 0);
            for phase in [0, 1, 3, 4, 5] {
                assert_eq!(scorched_shadow_candidate(trial, &s, phase, true, false), 0);
            }
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, false, false), 0);
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, true), 0);
            s.cc = [3, 1, 1, 1, 0];
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), 0);
            s.cc = [1, 0, 1, 2, 0];
            s.depth_mask = true;
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), 0);
            s.depth_mask = false;
            s.color_mask.0 = false;
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), 0);
            s.color_mask.0 = true;
            s.constant = 0xff00_0000;
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), 0);
            s.constant = 0xff08_0808;
            s.fog_mode = 0;
            assert_eq!(scorched_shadow_candidate(trial, &s, 2, true, false), 0);
            s.fog_mode = 2;
        }
    }
}
""")



def apply_shadow_mask_trial_patch() -> None:
    # R: coverage union before alpha blend, scoped to native Q candidates.
    (ROOT / "render/scorched_shadow_mask.rs").write_text(
        Path(__file__).with_name("scorched_shadow_mask.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    replace("render/state.rs",
            '        "alpha-near" => 2,',
            '        "alpha-near" => 2,\n        "soft-near" => 3,')
    replace("render/state.rs",
            'if trial == 1 { "hide-near" } else { "alpha-near" }',
            'match trial { 1 => "hide-near", 2 => "alpha-near", _ => "soft-near" }')
    replace("render/state.rs", "matches!(trial, 1 | 2)", "matches!(trial, 1 | 2 | 3)")
    replace("render/state.rs",
            'peak_alpha_scale=96/255",\n            if marker == 1 { "hide-near" } else { "alpha-near" });',
            'alpha_scale_q2=96/255 alpha_cap_r=153/255",\n            match marker { 1 => "hide-near", 2 => "alpha-near", _ => "soft-near" });')
    replace("render/state.rs",
            '        assert_eq!(scorched_shadow_from("alpha-near"), 2);',
            '        assert_eq!(scorched_shadow_from("alpha-near"), 2);\n        assert_eq!(scorched_shadow_from("soft-near"), 3);')
    replace("render/state.rs", "for trial in [1, 2] {", "for trial in [1, 2, 3] {")
    replace("render/shaders.rs",
            "uniform int uScorchedShadowTrial; // 0 native, 1 isolate, 2 attenuate native alpha",
            "uniform int uScorchedShadowTrial; // 0 native, 1 isolate, 2 attenuate, 3 far replay, 4 coverage")
    replace("render/shaders.rs",
            "        if (uScorchedShadowTrial == 1 && shadowFog < 64.0) discard;",
            """        if (uScorchedShadowTrial == 3 && shadowFog < 128.0) discard;
        if (uScorchedShadowTrial == 4) {
            if (shadowFog >= 128.0) discard;
            // Keep the native alpha test and never increase opacity above
            // the original fragment. GL_MAX unions overlapping coverage.
            float coverage = mix(min(a, 153.0 / 255.0), a,
                                 smoothstep(64.0, 128.0, shadowFog));
            oColor = vec4(coverage);
            return;
        }
        if (uScorchedShadowTrial == 1 && shadowFog < 64.0) discard;""")
    replace("render/shaders.rs", "const LFB_FS: &str", r"""// Coverage texture in native game pixels. 9 bilinear taps form a
// separable tent filter; only the outer silhouette gets a penumbra.
const SHADOW_FS: &str = r#"#version 130
uniform sampler2D uMask;
uniform vec2 uScreen;
uniform vec2 uOutput;
out vec4 oColor;
void main() {
    vec2 uv = gl_FragCoord.xy / uOutput;
    vec2 stepUV = 1.5 / uScreen;
    float a = 0.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            float weight = float((i == 0 ? 2 : 1) * (j == 0 ? 2 : 1));
            a += weight * texture(uMask, uv + vec2(float(i), float(j)) * stepUV).r;
        }
    }
    oColor = vec4(vec3(6.0 / 255.0), a / 16.0);
}
"#;

const LFB_FS: &str""")
    replace("render/shaders.rs", "    pub present: Program,", "    pub present: Program,\n    pub shadow: Option<Program>,")
    replace("render/shaders.rs", "        Ok(Programs {", """        // An optional shader must never stop the normal renderer starting.
        let shadow = if super::state::scorched_shadow_trial() == 3 {
            match program(gl, QUAD_VS, SHADOW_FS, &[]) {
                Ok(id) => Some(with_uniforms(gl, id, &["uRect", "uScreen", "uMask", "uOutput"])),
                Err(e) => {
                    crate::log::log!("SCORCHED_SHADOW_MASK unavailable=shader fallback=native: {e}");
                    None
                }
            }
        } else { None };
        Ok(Programs {
            shadow,""")
    replace("render/mod.rs", "mod shaders;", "mod shaders;\nmod scorched_shadow_mask;")
    replace("render/mod.rs", "    lfb_size: (u32, u32),",
            "    lfb_size: (u32, u32),\n    shadow_mask: scorched_shadow_mask::ShadowMask,")
    replace("render/mod.rs", "lfb_size: (0, 0) });",
            "lfb_size: (0, 0), shadow_mask: Default::default() });")
    replace("render/mod.rs", """        let Some(g) = &self.gpu else {
            self.batch.clear();""",
            """        let Some(g) = &mut self.gpu else {
            self.batch.clear();""")
    replace("render/mod.rs", """            let trial = state::scorched_shadow_trial();
            if trial != 0 {
                let marker = state::scorched_shadow_marker(
                    trial, &self.state, crate::scorched_pad::visual_phase(),
                    self.prim == TRIANGLES, g.frame.front);
                (gl.Uniform1i)(g.programs.scene.loc("uScorchedShadowTrial"), marker);
                state::scorched_shadow_log(marker);
            }
            (gl.DrawArrays)(self.prim, 0, n as i32);""",
            """            let trial = state::scorched_shadow_trial();
            let mut replaced = false;
            if trial != 0 {
                let marker = state::scorched_shadow_marker(
                    trial, &self.state, crate::scorched_pad::visual_phase(),
                    self.prim == TRIANGLES, g.frame.front);
                state::scorched_shadow_log(marker);
                if marker == 3 {
                    if let Some(p) = &g.programs.shadow {
                        replaced = g.shadow_mask.draw(gl, &g.frame, &g.programs.scene,
                            p, &self.state, &self.batch, self.frames);
                    }
                }
                // Failed/irrelevant coverage draws use exactly the native draw.
                (gl.Uniform1i)(g.programs.scene.loc("uScorchedShadowTrial"),
                    if marker == 3 { 0 } else { marker });
            }
            if !replaced { (gl.DrawArrays)(self.prim, 0, n as i32); }""")


def apply_frame_clear_trial_patch() -> None:
    # Test H: isolate stale colour-buffer pixels. Scorched normally requests
    # no explicit clear during missions; leave that behaviour as the default.
    replace("render/mod.rs", "struct Renderer {", r"""// Renderer-local, opt-in trial. No change to native Glide state or depth.
struct ScorchedFrameClearTrial {
    enabled: bool,
    touched: bool,
    clears: u64,
}

impl ScorchedFrameClearTrial {
    fn new() -> Self {
        let enabled = Self::enabled_from(
            &std::env::var("SCORCHED_GLIDE_FRAME_CLEAR_TRIAL").unwrap_or_default());
        if enabled {
            log!("SCORCHED_FRAME_CLEAR_TRIAL mode=color scope=mission-back-buffer");
        }
        Self { enabled, touched: false, clears: 0 }
    }

    fn enabled_from(value: &str) -> bool { value == "color" }

    fn reset(&mut self) { self.touched = false; }

    fn note_native_clear(&mut self) { self.touched = true; }

    // Consume the first drawing command even when ineligible. Never erase
    // earlier LFB or geometry, a native clear, or the visible front buffer.
    fn first_draw(&mut self, phase: u32, front: bool) -> bool {
        if self.touched { return false; }
        self.touched = true;
        self.enabled && phase == 2 && !front
    }
}

#[cfg(test)]
mod scorched_frame_clear_tests {
    use super::*;
    fn trial(enabled: bool) -> ScorchedFrameClearTrial {
        ScorchedFrameClearTrial { enabled, touched: false, clears: 0 }
    }

    #[test]
    fn only_explicit_color_trial_and_first_mission_back_draw() {
        for value in ["", "0", "1", "COLOR", "depth", "invalid"] {
            assert!(!ScorchedFrameClearTrial::enabled_from(value));
        }
        assert!(ScorchedFrameClearTrial::enabled_from("color"));
        assert!(!trial(false).first_draw(2, false));
        for phase in [0, 1, 3, 4, 5] {
            let mut t = trial(true);
            assert!(!t.first_draw(phase, false));
            assert!(!t.first_draw(2, false));
        }
        let mut t = trial(true);
        assert!(t.first_draw(2, false));
        assert!(!t.first_draw(2, false));
        t.reset();
        assert!(!t.first_draw(2, true));
        assert!(!t.first_draw(2, false));
        t.reset();
        t.note_native_clear();
        assert!(!t.first_draw(2, false));
        t.reset();
        assert!(t.first_draw(2, false));
    }
}

struct Renderer {""")
    replace("render/mod.rs",
            "    dirty: bool,",
            "    dirty: bool,\n    scorched_frame_clear: ScorchedFrameClearTrial,")
    replace("render/mod.rs",
            "        dirty: true,",
            "        dirty: true,\n        scorched_frame_clear: ScorchedFrameClearTrial::new(),")
    replace("render/mod.rs",
            "    unsafe fn exec(&mut self, c: Cmd) {",
            r"""    unsafe fn scorched_trial_before_command(&mut self, c: &Cmd) {
        if !self.scorched_frame_clear.enabled { return; }
        match c {
            Cmd::Open { .. } | Cmd::Swap => self.scorched_frame_clear.reset(),
            Cmd::Clear { .. } => self.scorched_frame_clear.note_native_clear(),
            Cmd::Triangle(_) | Cmd::Line(_) | Cmd::Point(_) | Cmd::Lfb(_) => {
                let Some(g) = &self.gpu else { return; };
                let phase = crate::scorched_pad::visual_phase();
                if self.scorched_frame_clear.first_draw(phase, g.frame.front) {
                    // Must run before the first draw of this frame and after
                    // the previous swap flushed its batch. Bind the intended
                    // FBO, clear colour only, and reapply scene state before
                    // the next draw. No depth clear or texture changes.
                    if !self.batch.is_empty() { return; }
                    unsafe {
                        let gl = &g.gl;
                        g.frame.bind_back(gl);
                        (gl.Disable)(SCISSOR_TEST);
                        (gl.ColorMask)(1, 1, 1, 1);
                        (gl.ClearColor)(0.0, 0.0, 0.0, 1.0);
                        (gl.Clear)(COLOR_BUFFER_BIT);
                    }
                    self.dirty = true;
                    self.scorched_frame_clear.clears += 1;
                    let count = self.scorched_frame_clear.clears;
                    if count == 1 || count % 600 == 0 {
                        log!("SCORCHED_FRAME_CLEAR_TRIAL color_clears={} frame={} phase={}",
                            count, self.frames, phase);
                    }
                }
            }
            _ => {}
        }
    }

    unsafe fn exec(&mut self, c: Cmd) {
        unsafe { self.scorched_trial_before_command(&c) };""")


def main() -> None:
    apply_fog_trial_patch()
    apply_horizon_trial_patch()
    apply_atmosphere_patch()
    apply_shadow_trial_patch()
    apply_shadow_mask_trial_patch()
    apply_frame_clear_trial_patch()
    # Keep GameFrame's existing GLIDE_LOG output file and write a shared
    # session identifier as soon as the DLL initializes, even if rendering
    # fails before the menu probe starts. The launcher uses its own log.
    replace("lib.rs", '        shim::log::init("glide", "GLIDE_LOG");',
            '''        shim::log::init("glide", "GLIDE_LOG");
        shim::log::write(format_args!(
            "SCORCHED_SESSION: session_id={} signature={} component=gameframe",
            std::env::var("SCORCHED_FIX_SESSION_ID").unwrap_or_else(|_| "untracked".into()),
            std::env::var("SCORCHED_FIX_SIGNATURE").unwrap_or_else(|_| "unknown".into()),
        ));''')

    # An explicit launcher-controlled debug switch is required: without it,
    # upstream shim::log::write falls back to stderr even when GLIDE_LOG is
    # absent. Patch the Scorched-only, ephemeral checkout (NOT upstream).
    replace("../../shim/src/log.rs",
            'pub fn write(msg: std::fmt::Arguments) {',
            '''pub fn write(msg: std::fmt::Arguments) {
    if std::env::var("SCORCHED_FIX_LOG").ok().as_deref() != Some("1") {
        return;
    }''')

    # No ChangeDisplaySettings/ChangeDisplaySettingsEx hooks are needed:
    # GameFrame is a borderless OpenGL wrapper and never switches screen modes.
    replace("win32.rs", "    pub fn ShowWindow(w: HWND, cmd: i32) -> BOOL;",
            "    pub fn ShowWindow(w: HWND, cmd: i32) -> BOOL;\n"
            "    pub fn SetForegroundWindow(w: HWND) -> BOOL;\n"
            "    pub fn IsWindow(w: HWND) -> BOOL;\n"
            "    pub fn GetWindowTextA(w: HWND, name: *mut u8, max: i32) -> i32;\n"
            "    pub fn GetSystemMetrics(index: i32) -> i32;")

    replace("window.rs", "use std::ptr::null_mut;",
            """use std::ptr::null_mut;
use std::sync::atomic::{AtomicUsize, Ordering};

/// The early fallback surface is created before this particular game has a HWND.
static OWN: AtomicUsize = AtomicUsize::new(0);
/// Game-provided HWND onto which the renderer has moved; keep checking if destroyed.
static ADOPTED: AtomicUsize = AtomicUsize::new(0);

/// No display-mode switching, only size the client to the *existing* desktop.
fn desktop_size(w: u32, h: u32) -> (u32, u32) {
    if std::env::var_os("SCORCHED_GLIDE_DESKTOP").is_some() {
        let (sw, sh) = unsafe { (GetSystemMetrics(0), GetSystemMetrics(1)) };
        if sw > 0 && sh > 0 { return (sw as u32, sh as u32); }
    }
    (w, h)
}

/// The original Scorched Planet window is created *after* grSstOpen and is
/// also the keyboard/mouse input target. Adopt it on a later frame instead
/// of leaving OpenGL in a separate fallback window.
unsafe extern "system" fn find_scorched(w: HWND, out: isize) -> BOOL {
    let mut pid=0;
    unsafe { GetWindowThreadProcessId(w, &mut pid) };
    if pid!=unsafe { GetCurrentProcessId() } || unsafe { IsWindowVisible(w) }==0 {
        return 1;
    }
    let mut title=[0u8;128];
    let n=unsafe { GetWindowTextA(w,title.as_mut_ptr(),title.len() as i32) }.max(0) as usize;
    if &title[..n]!=b"Scorched Planet" { return 1; }
    unsafe { *(out as *mut HWND)=w; }
    0
}

/// Called on the game thread at grBufferSwap, while it owns the HWND.
/// Returns a different HWND once to enqueue a Cmd::Open (render context move).
pub fn adopt_scorched(w: u32, h: u32) -> Option<HWND> {
    if std::env::var_os("SCORCHED_GLIDE_ADOPT_WINDOW").is_none() { return None; }
    let previous=ADOPTED.load(Ordering::Relaxed) as HWND;
    if !previous.is_null() && unsafe { IsWindow(previous) }!=0 {
        return None;
    }
    let mut game: HWND=null_mut();
    unsafe { EnumWindows(find_scorched,&mut game as *mut _ as isize); }
    if game.is_null() { return None; }
    let sized=size(game,w,h);
    ADOPTED.store(sized as usize,Ordering::Relaxed);
    let fallback=OWN.load(Ordering::Relaxed) as HWND;
    if !fallback.is_null() && fallback!=sized {
        unsafe { ShowWindow(fallback,0); }
    }
    // The early fallback can cause the console/desktop to stay in front when
    // the actual game's HWND is adopted. Ask Windows for foreground ONCE,
    // immediately after hiding fallback, while the user-initiated launch is
    // still starting. Win32 may deny the request due to foreground lock;
    // never force focus in the frame loop or steal it after Alt-Tab.
    let activated=unsafe { SetForegroundWindow(sized) }!=0;
    log!("SCORCHED_WINDOW: initial foreground request accepted={activated}");
    log!("SCORCHED_WINDOW: adopted original game HWND {sized:?}; fallback hidden; input and OpenGL on one HWND");
    Some(sized)
}
""")
    # Exclude our fallback HWND from the game's real window search. Otherwise
    # the first visible window can always be the fallback and never switches.
    replace("window.rs",
            "    let found = unsafe { &mut *(out as *mut (HWND, bool)) };",
            """    if &name[..n]==b"GlideWrapper" { return 1; } // never treat fallback as the game's window
    let found = unsafe { &mut *(out as *mut (HWND, bool)) };""")
    replace("window.rs",
            "pub fn prepare(w: u32, h: u32) -> HWND {\n"
            "    static OWN: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);",
            "pub fn prepare(w: u32, h: u32) -> HWND {\n"
            "    let (w,h)=desktop_size(w,h);")
    replace("window.rs",
            "pub fn size(hwnd: HWND, w: u32, h: u32) -> HWND {\n    unsafe {",
            "pub fn size(hwnd: HWND, w: u32, h: u32) -> HWND {\n"
            "    let (w,h)=desktop_size(w,h);\n    unsafe {")

    # Preserve exact original Glide framebuffer dimensions, change only window
    # and pacing. Queue a second Open command on the game's normal frame loop
    # after it creates its real HWND. The render thread already supports moving
    # its OpenGL context to a new HWND in Renderer::open.
    replace("api/sst.rs",
            "use std::sync::atomic::{AtomicU32, Ordering};",
            """use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::{Mutex, OnceLock};
use std::time::{Duration, Instant};

// Validated precise pacing: avoid paying the scheduler's sleep overshoot on every frame.
// No phase catch-up: even after a late frame, the next deadline is based
// on actual completion, not the old deadline. The game still sees at most
// the configured cadence, independent of the monitor's refresh rate.
const SCORCHED_PACING_GUARD: Duration = Duration::from_micros(800);

// Only the explicit diagnostic override selects the former limiter.
fn scorched_pacing_precise(value: &str) -> bool { value != "legacy" }

fn scorched_pacing_limit(value: &str) -> u32 {
    const MAX_FPS: u32 = 60;
    value.parse::<u32>().ok().filter(|fps| (1..=MAX_FPS).contains(fps)).unwrap_or(MAX_FPS)
}

fn scorched_pacing_period(fps: u32) -> Duration {
    Duration::from_nanos((1_000_000_000u64 + fps as u64 - 1) / fps as u64)
}

fn scorched_coarse_sleep(remaining: Duration, precise: bool) -> Duration {
    if precise { remaining.saturating_sub(SCORCHED_PACING_GUARD) }
    else { remaining }
}

#[derive(Default)]
struct ScorchedPacingStats {
    frames: u32,
    waited: u32,
    late_before: u32,
    wake_late_us: u128,
    max_wake_late_us: u128,
    busy_late_us: u128,
    max_busy_late_us: u128,
    spin_us: u128,
    elapsed_us: u128,
}
impl ScorchedPacingStats {
    fn record(&mut self, period: Duration, had_slack: bool, late: Duration, spin: Duration) {
        self.frames += 1;
        let late_us = late.as_micros();
        self.elapsed_us += (period + late).as_micros();
        self.spin_us += spin.as_micros();
        if had_slack {
            self.waited += 1;
            self.wake_late_us += late_us;
            self.max_wake_late_us = self.max_wake_late_us.max(late_us);
        } else {
            self.late_before += 1;
            self.busy_late_us += late_us;
            self.max_busy_late_us = self.max_busy_late_us.max(late_us);
        }
    }
}

#[derive(Default)]
struct ScorchedPacingClock {
    next: Option<Instant>,
    stats: ScorchedPacingStats,
}

fn limit_scorched_fps() {
    // Limit game calls independently of VSync, even on high-refresh displays.
    static CONFIG: OnceLock<(u32,bool,bool)> = OnceLock::new();
    let (fps, precise, report) = *CONFIG.get_or_init(|| {
        let fps=scorched_pacing_limit(
            &std::env::var("SCORCHED_GLIDE_FPS_LIMIT").unwrap_or_default());
        let precise=scorched_pacing_precise(
            &std::env::var("SCORCHED_GLIDE_PACING_TRIAL").unwrap_or_default());
        let report=std::env::var("SCORCHED_FIX_LOG").as_deref()==Ok("1");
        if report {
            log!("SCORCHED_PACING mode={} limit={} guard_us={}",
                if precise {"precise"} else {"legacy"},fps,
                if precise {SCORCHED_PACING_GUARD.as_micros()} else {0});
        }
        (fps,precise,report)
    });
    static NEXT: OnceLock<Mutex<ScorchedPacingClock>> = OnceLock::new();
    let clock=NEXT.get_or_init(||Mutex::new(ScorchedPacingClock::default()));
    let mut clock=clock.lock().unwrap_or_else(|e|e.into_inner());
    let now=Instant::now();
    let period=scorched_pacing_period(fps);
    let deadline=clock.next;
    let mut spin=Duration::ZERO;
    if let Some(deadline)=deadline {
        if deadline>now {
            let coarse=scorched_coarse_sleep(deadline.duration_since(now),precise);
            if !coarse.is_zero() { std::thread::sleep(coarse); }
            if precise {
                // A short final pause only when there was time remaining.
                // No spin during expensive frames, no change to global timer
                // resolution or thread priority, no extra render/physics calls.
                let spin_start=Instant::now();
                if spin_start<deadline {
                    while Instant::now()<deadline { std::hint::spin_loop(); }
                    if report { spin=spin_start.elapsed(); }
                }
            }
        }
    }
    // Real completion plus the requested period; never shorten the next
    // frame to make up for a slow frame or scheduler hiccup.
    let complete=Instant::now();
    clock.next=Some(complete+period);
    if report {
        if let Some(deadline)=deadline {
            clock.stats.record(period,now<deadline,complete.saturating_duration_since(deadline),spin);
        }
        if clock.stats.frames>=120 {
            let s=std::mem::take(&mut clock.stats);
            drop(clock);
            log!("SCORCHED_PACING_WINDOW mode={} frames={} fps={:.3} waited={} late_before={} wake_late_us={} max_wake_late_us={} busy_late_us={} max_busy_late_us={} spin_us={}",
                if precise {"precise"} else {"legacy"},s.frames,
                s.frames as f64*1_000_000.0/s.elapsed_us.max(1) as f64,
                s.waited,s.late_before,s.wake_late_us,s.max_wake_late_us,
                s.busy_late_us,s.max_busy_late_us,s.spin_us);
        }
    }
}

#[cfg(test)]
mod scorched_pacing_tests {
    use super::*;
    #[test]
    fn precise_by_default_with_explicit_legacy_override_preserves_the_cap() {
        for value in ["","0","1","precise","Precise","invalid"] {
            assert!(scorched_pacing_precise(value));
        }
        assert!(!scorched_pacing_precise("legacy"));
        for value in ["","invalid","-1","0","61","120","240","4294967296"] {
            assert_eq!(scorched_pacing_limit(value),60);
        }
        for fps in 1u32..=60 {
            assert_eq!(scorched_pacing_limit(&fps.to_string()),fps);
            let ns=scorched_pacing_period(fps).as_nanos();
            assert!(ns*fps as u128>=1_000_000_000);
            assert!((ns-1)*(fps as u128)<1_000_000_000);
        }
        assert_eq!(scorched_coarse_sleep(Duration::from_micros(500),true),Duration::ZERO);
        assert_eq!(scorched_coarse_sleep(Duration::from_micros(1_200),true),Duration::from_micros(400));
        assert_eq!(scorched_coarse_sleep(Duration::from_micros(1_200),false),Duration::from_micros(1_200));
    }
    #[test]
    fn telemetry_distinguishes_sleep_overshoot_from_busy_frames() {
        let mut s=ScorchedPacingStats::default();
        let period=scorched_pacing_period(60);
        let us=Duration::from_micros;
        s.record(period,true,us(10),us(300));
        s.record(period,true,us(500),us(0));
        s.record(period,false,us(2000),us(0));
        assert_eq!(s.frames,3);
        assert_eq!(s.waited,2);
        assert_eq!(s.late_before,1);
        assert_eq!(s.wake_late_us,510);
        assert_eq!(s.max_wake_late_us,500);
        assert_eq!(s.busy_late_us,2000);
        assert_eq!(s.max_busy_late_us,2000);
        assert_eq!(s.spin_us,300);
        assert_eq!(s.elapsed_us,period.as_micros()*3+2510);
    }
}
""")
    replace("api/sst.rs",
            """    super::lfb::finish_write();
    push(Cmd::Swap);
    flush();
    super::movie::frame();""",
            """    super::lfb::finish_write();
    if let Some(hwnd)=crate::window::adopt_scorched(
        crate::config::get().output(screen().0,screen().1).0,
        crate::config::get().output(screen().0,screen().1).1,
    ) {
        let (w,h)=screen();
        push(Cmd::Open { width:w, height:h, out:crate::config::get().output(w,h), hwnd:hwnd as usize });
        log!("SCORCHED_WINDOW: queued OpenGL context move onto native game/input window");
    }
    push(Cmd::Swap);
    flush();
    limit_scorched_fps();
    super::movie::frame();""")
    # Passive Windows-only game-thread CPU accounting. It distinguishes a
    # busy 2.7s legacy fade loop from a 2.7s Sleep/OS wait without freezing,
    # poking game state, hooking APIs, or modifying original EXE bytes.
    replace("win32.rs", "#[repr(C)]\n#[derive(Clone, Copy, Default)]\npub struct RECT {",
            """#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SCORCHED_FILETIME { pub low: u32, pub high: u32 }

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct RECT {""")
    replace("win32.rs", '    pub fn GetCurrentProcessId() -> u32;',
            '''    pub fn GetCurrentProcessId() -> u32;
    pub fn GetCurrentThread() -> HMODULE;
    pub fn GetThreadTimes(h: HMODULE, created: *mut SCORCHED_FILETIME,
        exited: *mut SCORCHED_FILETIME, kernel: *mut SCORCHED_FILETIME,
        user: *mut SCORCHED_FILETIME) -> BOOL;''')

    # Diagnostic only: measure the wall-clock time OUTSIDE vs INSIDE
    # grBufferSwap. Existing logs showed a 9.212s / 114-frame menu interval
    # when New Game was selected, but could not tell whether the game waited
    # before calling Glide again, or our wrapper/render queue blocked.
    # Do not change FadeLow, simulated time, frame limiter or game input.
    replace("api/sst.rs", "fn limit_scorched_fps() {",
            """// Accumulate matched wall-clock intervals rather than reporting only
// exceptional >=80ms stalls. CPU accounting is for the calling game
// thread, not the asynchronous OpenGL renderer.
#[derive(Default)]
struct ScorchedFrameBudget {
    frames: u32,
    outside_us: u128,
    inside_us: u128,
    pad_us: u128,
    queue_us: u128,
    limiter_us: u128,
    cpu_samples: u32,
    outside_cpu_100ns: u128,
    inside_cpu_100ns: u128,
}
impl ScorchedFrameBudget {
    fn record(&mut self, outside: Duration, inside: Duration, pad: Duration,
              queue: Duration, limiter: Duration, cpu: Option<(u64,u64)>) {
        self.frames+=1;
        self.outside_us+=outside.as_micros();
        self.inside_us+=inside.as_micros();
        self.pad_us+=pad.as_micros();
        self.queue_us+=queue.as_micros();
        self.limiter_us+=limiter.as_micros();
        if let Some((outside_cpu,inside_cpu))=cpu {
            self.cpu_samples+=1;
            self.outside_cpu_100ns+=outside_cpu as u128;
            self.inside_cpu_100ns+=inside_cpu as u128;
        }
    }
    fn total_us(&self)->u128 { self.outside_us+self.inside_us }
    fn other_us(&self)->u128 {
        self.inside_us.saturating_sub(self.pad_us+self.queue_us+self.limiter_us)
    }
    fn complete_cpu_ms(&self,ticks:u128)->Option<u128> {
        (self.cpu_samples==self.frames && self.frames!=0).then_some(ticks/10_000)
    }
}
struct ScorchedFrameSample {
    start: Instant,
    start_cpu: Option<u64>,
    outside: Option<Duration>,
    outside_cpu: Option<u64>,
}
struct ScorchedFrameClock {
    last_end: Option<Instant>,
    last_end_cpu: Option<u64>,
    frame: u32,
    reports: u32,
    budget: ScorchedFrameBudget,
}
static SCORCHED_FRAME_CLOCK: OnceLock<Mutex<ScorchedFrameClock>> = OnceLock::new();

fn scorched_clock() -> &'static Mutex<ScorchedFrameClock> {
    SCORCHED_FRAME_CLOCK.get_or_init(|| Mutex::new(ScorchedFrameClock {
        last_end: None,
        last_end_cpu: None,
        frame: 0,
        reports: 0,
        budget: ScorchedFrameBudget::default(),
    }))
}

/// Called only from game grBufferSwap. This gap excludes *all* time inside
/// the previous Glide presentation, including the FPS cap and movie frame.
fn scorched_frame_enter() -> Option<ScorchedFrameSample> {
    static LOG_TIMING: OnceLock<bool> = OnceLock::new();
    if !*LOG_TIMING.get_or_init(|| std::env::var("SCORCHED_FIX_LOG")
        .ok().as_deref() == Some("1")) {
        return None;
    }
    let now=Instant::now();
    let cpu_now=scorched_thread_cpu_100ns();
    let mut state=scorched_clock().lock().unwrap_or_else(|e|e.into_inner());
    state.frame=state.frame.saturating_add(1);
    let frame=state.frame;
    let outside=state.last_end.map(|end| now.saturating_duration_since(end));
    let gap=outside.map(|duration|duration.as_millis());
    let outside_cpu=state.last_end_cpu.zip(cpu_now)
        .and_then(|(before,after)|after.checked_sub(before));
    let cpu_gap_ms=outside_cpu.map(|ticks|ticks/10_000);
    let report=if let Some(gap_ms)=gap {
        if gap_ms >= 80 && state.reports < 32 {
            state.reports+=1;
            Some(gap_ms)
        } else { None }
    } else { None };
    drop(state);
    crate::scorched_api_budget::end_interval(frame,outside);
    if let Some(gap_ms)=report {
        log!("SCORCHED_GAME_FRAME_GAP frame={frame} outside_wrapper_ms={gap_ms} game_thread_cpu_ms={cpu_gap_ms:?}");
    }
    Some(ScorchedFrameSample{start:now,start_cpu:cpu_now,outside,outside_cpu})
}

fn scorched_frame_leave(sample: Option<ScorchedFrameSample>, marks:[Option<Instant>;4]) {
    if let Some(sample)=sample {
        let now=Instant::now();
        let end_cpu=scorched_thread_cpu_100ns();
        let inside=now.saturating_duration_since(sample.start);
        let inside_ms=inside.as_millis();
        let mut state=scorched_clock().lock().unwrap_or_else(|e|e.into_inner());
        state.last_end=Some(now);
        state.last_end_cpu=end_cpu;
        let frame=state.frame;
        let report=inside_ms >= 80 && state.reports < 32;
        if report { state.reports+=1; }
        // No preceding swap for the first frame; exclude it from the
        // periodic budget. Never manufacture missing thread CPU samples.
        if let Some(outside)=sample.outside {
            let duration=|a:usize,b:usize|marks[a].zip(marks[b])
                .map(|(start,end)|end.saturating_duration_since(start)).unwrap_or_default();
            let inside_cpu=sample.start_cpu.zip(end_cpu)
                .and_then(|(before,after)|after.checked_sub(before));
            state.budget.record(outside,inside,duration(0,1),duration(1,2),duration(2,3),
                sample.outside_cpu.zip(inside_cpu));
        }
        let budget=if state.budget.total_us()>=2_000_000 || state.budget.frames>=240 {
            Some(std::mem::take(&mut state.budget))
        }else{None};
        drop(state);
        if report {
            log!("SCORCHED_GLIDE_FRAME_DELAY frame={frame} inside_wrapper_ms={inside_ms}");
        }
        if let Some(b)=budget {
            log!("SCORCHED_FRAME_BUDGET frame_end={} frames={} elapsed_ms={} fps={:.1} outside_swap_ms={} inside_swap_ms={} game_thread_outside_cpu_ms={:?} game_thread_inside_cpu_ms={:?} cpu_samples={} pad_ms={} queue_flush_ms={} limiter_ms={} other_inside_ms={}",
                frame,b.frames,b.total_us()/1000,b.frames as f64*1_000_000.0/b.total_us().max(1) as f64,
                b.outside_us/1000,b.inside_us/1000,b.complete_cpu_ms(b.outside_cpu_100ns),
                b.complete_cpu_ms(b.inside_cpu_100ns),b.cpu_samples,b.pad_us/1000,
                b.queue_us/1000,b.limiter_us/1000,b.other_us()/1000);
        }
        crate::scorched_api_budget::begin_interval();
    }
}

#[cfg(test)]
mod scorched_frame_budget_tests {
    use super::*;
    #[test]
    fn wall_clock_partition_and_cpu_validity() {
        let mut b=ScorchedFrameBudget::default();
        let ms=Duration::from_millis;
        b.record(ms(25),ms(5),ms(1),ms(2),ms(1),Some((210_000,20_000)));
        b.record(ms(45),ms(5),ms(1),ms(1),ms(0),Some((400_000,30_000)));
        assert_eq!(b.frames,2);
        assert_eq!(b.total_us(),80_000);
        assert_eq!(b.outside_us,70_000);
        assert_eq!(b.inside_us,10_000);
        assert_eq!(b.pad_us,2_000);
        assert_eq!(b.queue_us,3_000);
        assert_eq!(b.limiter_us,1_000);
        assert_eq!(b.other_us(),4_000);
        assert_eq!(b.complete_cpu_ms(b.outside_cpu_100ns),Some(61));
        assert_eq!(b.complete_cpu_ms(b.inside_cpu_100ns),Some(5));
        b.record(ms(10),ms(5),ms(0),ms(0),ms(0),None);
        assert_eq!(b.cpu_samples,2);
        assert_eq!(b.complete_cpu_ms(b.outside_cpu_100ns),None);
    }
}

fn limit_scorched_fps() {""")
    replace("api/sst.rs", "fn scorched_clock() ->",
            """fn scorched_thread_cpu_100ns() -> Option<u64> {
    let mut created=crate::win32::SCORCHED_FILETIME::default();
    let mut exited=crate::win32::SCORCHED_FILETIME::default();
    let mut kernel=crate::win32::SCORCHED_FILETIME::default();
    let mut user=crate::win32::SCORCHED_FILETIME::default();
    let ok=unsafe { crate::win32::GetThreadTimes(
        crate::win32::GetCurrentThread(), &mut created, &mut exited,
        &mut kernel, &mut user) };
    if ok==0 { return None; }
    let ticks=|v:crate::win32::SCORCHED_FILETIME|
        ((v.high as u64)<<32) | v.low as u64;
    Some(ticks(kernel).saturating_add(ticks(user)))
}

fn scorched_clock() ->""")
    replace("api/sst.rs",
            '    shim::call!("grBufferSwap", _interval);\n    super::lfb::finish_write();',
            '    shim::call!("grBufferSwap", _interval);\n    let frame_started=scorched_frame_enter();\n    super::lfb::finish_write();')
    replace("api/sst.rs",
            '    limit_scorched_fps();\n    super::movie::frame();',
            '    limit_scorched_fps();\n    super::movie::frame();\n    scorched_frame_leave(frame_started,[pad_start,queue_start,limiter_start,limiter_end]);')


    # The existing source has a unitary render thread, limiting game-frame
    # callbacks limits both rendering and original-game simulation speed.

    # The menu itself is not identified yet. Capture a low-overhead, opt-in
    # Glide-frame profile first; never infer "menu" from frame rate alone.
    # Profiles go to the dedicated DLL log through GLIDE_LOG.
    replace("api/sst.rs",
            "static WIDTH: AtomicU32 = AtomicU32::new(640);",
            """static WIDTH: AtomicU32 = AtomicU32::new(640);
static SCORCHED_PASSTHRU: AtomicU32 = AtomicU32::new(0);
pub fn scorched_passthru() -> u32 {
    SCORCHED_PASSTHRU.load(Ordering::Relaxed)
}""")
    replace("api/sst.rs",
            '    log!("grSstPassthruMode {mode}");',
            '    SCORCHED_PASSTHRU.store(mode, Ordering::Relaxed);\n    log!("grSstPassthruMode {mode}");')

    replace("render/mod.rs", "struct Renderer {", """/// Temporary frame-type probe. It makes NO assertion that 'idle' means menu.
struct ScorchedMenuProbe {
    enabled: bool,
    since: std::time::Instant,
    frames: u32,
    kinds: [u32; 3], // frames containing 3D, LFB-only, or neither
    totals: [u64; 3], // 3D primitives, LFB images, clears
    current: [u32; 3],
    last_kind: &'static str,
}

impl ScorchedMenuProbe {
    fn new() -> Self {
        let enabled=std::env::var_os("SCORCHED_MENU_PROBE").is_some();
        if enabled {
            log!("SCORCHED_MENU_PROBE: begin signature={} (telemetry only; no automatic menu classification)",
                std::env::var("SCORCHED_FIX_SIGNATURE").unwrap_or_else(|_| "unknown".into()));
        }
        Self {
            enabled, since: std::time::Instant::now(), frames: 0,
            kinds: [0;3], totals: [0;3], current: [0;3], last_kind: "unknown",
        }
    }

    fn record(&mut self, cmd: &Cmd) {
        if !self.enabled { return; }
        match cmd {
            Cmd::Triangle(_) | Cmd::ScorchedOriginTriangle(_, _) | Cmd::Line(_) | Cmd::Point(_) => self.current[0]+=1,
            Cmd::Lfb(_) => self.current[1]+=1,
            Cmd::Clear { .. } => self.current[2]+=1,
            Cmd::Swap => {
                self.frames+=1;
                let kind=if self.current[0]>0 {"3d"}
                    else if self.current[1]>0 {"lfb-only"} else {"no-primitives"};
                let index=if kind=="3d" {0} else if kind=="lfb-only" {1} else {2};
                self.kinds[index]+=1;
                for (i,v) in self.current.iter().enumerate() { self.totals[i]+=*v as u64; }
                if kind!=self.last_kind {
                    log!("SCORCHED_MENU_PROBE: transition={} passthru={} frame_calls=3d:{},lfb:{},clear:{}",
                        kind,crate::api::sst::scorched_passthru(),
                        self.current[0],self.current[1],self.current[2]);
                    self.last_kind=kind;
                }
                self.current=[0;3];
                let elapsed=self.since.elapsed();
                if elapsed>=std::time::Duration::from_secs(2) {
                    log!("SCORCHED_MENU_PROBE: interval_ms={} frames={} passthru={} kinds=3d:{},lfb-only:{},no-primitives:{} commands=3d:{},lfb:{},clear:{}",
                        elapsed.as_millis(),self.frames,crate::api::sst::scorched_passthru(),
                        self.kinds[0],self.kinds[1],self.kinds[2],
                        self.totals[0],self.totals[1],self.totals[2]);
                    self.since=std::time::Instant::now();
                    self.frames=0;
                    self.kinds=[0;3];
                    self.totals=[0;3];
                }
            }
            _ => {}
        }
    }
}

struct Renderer {""")
    replace("render/mod.rs",
            "    spent: [std::time::Duration; 5],",
            "    spent: [std::time::Duration; 5],\n    scorched_menu_probe: ScorchedMenuProbe,")
    replace("render/mod.rs",
            "        spent: [std::time::Duration::ZERO; 5],",
            "        spent: [std::time::Duration::ZERO; 5],\n        scorched_menu_probe: ScorchedMenuProbe::new(),")
    replace("render/mod.rs",
            "            unsafe { r.exec(c) };",
            "            r.scorched_menu_probe.record(&c);\n            unsafe { r.exec(c) };")


    # Bitmap text and conservative four-region visual fingerprint for the
    # original OPTIONS root menu. The supplied screenshot is the calibration
    # image, but no game artwork is copied into distributed artifacts.
    glyph_header=(Path(__file__).resolve().parents[1]/"input/scorched_menu_version.h").read_text(encoding="utf-8")
    glyph_entries=re.findall(r"'(.)',\{([0-9,]+)\}\}",glyph_header)
    if len(glyph_entries)!=33:
        raise RuntimeError("Unexpected shared version glyph table")
    rust_glyphs="\n        ".join(f"'{c}'=>[{rows}]," for c,rows in glyph_entries)
    (ROOT / "render" / "menu_overlay.rs").write_text(r'''//! Menu signature and optional FPS presentation overlays. Game buffers stay intact.
//! Color-shape detection is specific to the verified original 4:3 root menu.
use crate::gl::*;
use crate::render::shaders::Program;
use crate::log::log;

pub struct MenuOverlay {
    tex: u32, bitmap: Vec<u8>, width:i32, height:i32,
    ticks:u32, hits:u32, misses:u32, visible:bool,
    fps: Option<FpsOverlay>,
}
const FPS_W:i32=92;
const FPS_H:i32=22;
struct FpsOverlay {
    tex:u32, since:Option<std::time::Instant>, frames:u32,
    value:Option<u32>, dirty:bool,
}
fn measured_fps(frames:u32,ms:u128)->u32 {
    if ms==0{return 0;}
    ((frames as u128*1000+ms/2)/ms).min(999) as u32
}
impl FpsOverlay {
    fn new()->Self{
        Self{tex:0,since:None,frames:0,value:None,dirty:true}
    }
    fn presented(&mut self,now:std::time::Instant){
        let Some(since)=self.since else {self.since=Some(now);return;};
        self.frames=self.frames.saturating_add(1);
        let ms=now.saturating_duration_since(since).as_millis();
        if ms>=1000 {
            let value=Some(measured_fps(self.frames,ms));
            self.dirty|=self.value!=value;
            self.value=value;
            self.frames=0;
            self.since=Some(now);
        }
    }
    fn bitmap(&self)->[u8;(FPS_W*FPS_H*4) as usize]{
        let text=self.value.map(|v|format!("FPS {:>3}",v)).unwrap_or_else(||"FPS ---".into());
        let mut pixels=[0u8;(FPS_W*FPS_H*4) as usize];
        for p in pixels.chunks_exact_mut(4){p[3]=255;}
        for (i,c) in text.chars().enumerate(){
            for (y,r) in glyph(c).iter().enumerate(){
                for x in 0..5usize {
                    if r&(1<<(4-x))==0{continue;}
                    for dy in 0..2 {for dx in 0..2 {
                        let at=((4+y*2+dy)*FPS_W as usize+4+i*12+x*2+dx)*4;
                        pixels[at..at+4].copy_from_slice(&[224,204,128,255]);
                    }}
                }
            }
        }
        pixels
    }
}
fn glyph(c:char)->[u8;7]{
    match c {
        __SCORCHED_VERSION_GLYPHS__
        _=>[31,17,2,4,4,0,4],
    }
}
fn text_image(text:&str)->(i32,i32,Vec<u8>){
    let chars:Vec<char>=text.chars().take(72).collect();
    let w=chars.len() as i32*12;
    let h=14;
    let mut pixels=vec![0u8;w as usize*h as usize*4];
    for (i,c) in chars.iter().enumerate(){
        for (y,mask) in glyph(*c).iter().enumerate(){
            for x in 0..5usize {
                if (mask&(1<<(4-x)))==0 {continue;}
                for dy in 0..2 {for dx in 0..2 {
                    let px=i*12+x*2+dx;let py=y*2+dy;
                    let at=(py*w as usize+px)*4;
                    pixels[at..at+4].copy_from_slice(&[224,204,128,255]); // Pale gold, legible on the red menu
                }}
            }
        }
    }
    (w,h,pixels)
}

fn version_rect(w:i32,h:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32)->(f32,f32,f32,f32){
    let sx=vw as f32/640.0;
    let sy=vh as f32/400.0;
    let sw=w as f32*sx/2.0;
    let sh=h as f32*sy/2.0;
    ((x0+vw) as f32-6.0*sx-sw,(ch-y0) as f32-4.0*sy-sh,sw,sh)
}

#[derive(Clone,Copy)]
enum Color { Yellow, Blue, White }
unsafe fn color_fraction(gl:&Gl,cw:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32,
                         u:f32,v:f32,want:Color)->f32{
    // Four tiny color-family checks, normalized to the active centered 4:3 image.
    let side=((vw as f32*0.01).round() as i32).clamp(8,18);
    let px=x0+(vw as f32*u).round() as i32;
    let py=y0+vh-(vh as f32*v).round() as i32-side;
    if px<0||py<0||px+side>cw||py+side>ch{return 0.;}
    let mut rgba=vec![0u8;(side*side*4) as usize];
    unsafe{(gl.ReadPixels)(px,py,side,side,RGBA,UNSIGNED_BYTE,rgba.as_mut_ptr().cast());}
    let hits=rgba.chunks_exact(4).filter(|c|{
        let (r,g,b)=(c[0] as u32,c[1] as u32,c[2] as u32);
        match want {
            Color::Yellow=>r>140&&g>75&&b<80,
            Color::Blue=>b>85&&b*5>r*6&&g>15,
            Color::White=>r>165&&g>150&&b>130,
        }
    }).count();
    hits as f32/(side*side) as f32
}
/// The heading stays visible while popups cover individual menu buttons.
/// A new recognition needs two independent corner icons; while already in
/// the root menu, one surviving icon plus the title maintains recognition.
fn menu_icons(title:f32,globe:f32,new_game:f32,quit:f32)->u32{
    if title<=0.16{return 0;}
    (globe>0.07) as u32+(new_game>0.08) as u32+(quit>0.08) as u32
}
#[cfg(test)]
fn matches_menu(title:f32,globe:f32,new_game:f32,quit:f32,already_visible:bool)->bool{
    menu_icons(title,globe,new_game,quit)>=if already_visible {1}else{2}
}
unsafe fn root_menu(gl:&Gl,cw:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32)->u32{
    if vw<640||vh<480{return 0;}
    unsafe{(gl.BindFramebuffer)(READ_FRAMEBUFFER,0);}
    // Stable title plus surviving corner icons: popups and hovered buttons
    // can obscure the globe, New Game or Quit individually.
    let yellow=unsafe{color_fraction(gl,cw,ch,x0,y0,vw,vh,0.290,0.130,Color::Yellow)};
    let globe=unsafe{color_fraction(gl,cw,ch,x0,y0,vw,vh,0.864,0.400,Color::Blue)};
    let new_game=unsafe{color_fraction(gl,cw,ch,x0,y0,vw,vh,0.093,0.394,Color::White)};
    let quit=unsafe{color_fraction(gl,cw,ch,x0,y0,vw,vh,0.864,0.752,Color::White)};
    // Low-frequency calibration record for color/DPI differences under Wine.
    static SAMPLES:std::sync::atomic::AtomicU32=std::sync::atomic::AtomicU32::new(0);
    if SAMPLES.fetch_add(1,std::sync::atomic::Ordering::Relaxed)%120==0 {
        log!("SCORCHED_MENU_OVERLAY: scores title={:.2} globe={:.2} new={:.2} quit={:.2}",
            yellow,globe,new_game,quit);
    }
    menu_icons(yellow,globe,new_game,quit)
}
/// Only remove the known 40+400+40 layout on non-flight screens.
fn padded_400(phase:u32, outer:[bool;4], inner:[bool;2])->bool{
    matches!(phase,0|1|3|4) && outer.iter().all(|&black|black)
        && inner.iter().all(|&color|color)
}
unsafe fn black_row(gl:&Gl,x:i32,y:i32,w:i32,row:&mut [u8])->bool{
    unsafe{(gl.ReadPixels)(x,y,w,1,RGBA,UNSIGNED_BYTE,row.as_mut_ptr().cast());}
    row.chunks_exact(4).all(|p|p[0]<=4&&p[1]<=4&&p[2]<=4)
}
/// Read the unmodified presentation, not the label or the stretched image.
pub unsafe fn crop_400(gl:&Gl,x:i32,y:i32,w:i32,h:i32,phase:u32)->bool{
    if !matches!(phase,0|1|3|4)||w<160||h<120{return false;}
    unsafe{(gl.BindFramebuffer)(READ_FRAMEBUFFER,0);}
    let mut row=vec![0u8;w as usize*4];
    // Check both outside edges and just outside the original 40-line padding.
    let outside=h*38/480;
    let inside=h*48/480;
    let mut outer=[false;4];
    for (i,&offset) in [1,outside,h-1-outside,h-2].iter().enumerate(){
        outer[i]=unsafe{black_row(gl,x,y+offset,w,&mut row)};
        if !outer[i]{return false;}
    }
    let mut inner=[false;2];
    for (i,&offset) in [inside,h-1-inside].iter().enumerate(){
        unsafe{(gl.ReadPixels)(x,y+offset,w,1,RGBA,UNSIGNED_BYTE,row.as_mut_ptr().cast());}
        // Both picture edges must contain real content, not merely a fade to black.
        inner[i]=row.chunks_exact(4).filter(|p|p[0]>12||p[1]>12||p[2]>12).count()>w as usize/40;
    }
    padded_400(phase,outer,inner)
}
impl MenuOverlay {
    pub fn new()->Self{
        let signature=std::env::var("SCORCHED_FIX_SIGNATURE").unwrap_or_default();
        let (width,height,bitmap)=text_image(&signature);
        log!("SCORCHED_MENU_OVERLAY: label={} root-menu recognition enabled (fail-closed)",signature);
        let fps=if std::env::var("SCORCHED_SHOW_FPS").as_deref()==Ok("1") {
            Some(FpsOverlay::new())
        }else{None};
        Self{tex:0,bitmap,width,height,ticks:0,hits:0,misses:0,visible:false,fps}
    }
    pub fn fps_presented(&mut self){
        if let Some(fps)=self.fps.as_mut(){fps.presented(std::time::Instant::now());}
    }
    // Draw only into the final display framebuffer. No readback and no
    // change to native Glide state or the game's buffers. One small texture
    // is reused; its pixels are updated only when the displayed value changes.
    pub unsafe fn draw_fps(&mut self,gl:&Gl,lfb:&Program,cw:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32){
        let Some(fps)=self.fps.as_mut() else {return;};
        if cw<=0||ch<=0||vw<=0||vh<=0{return;}
        unsafe {
            (gl.ActiveTexture)(TEXTURE0);
            if fps.tex==0 {
                (gl.GenTextures)(1,&mut fps.tex);
                (gl.BindTexture)(TEXTURE_2D,fps.tex);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_MIN_FILTER,NEAREST);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_MAG_FILTER,NEAREST);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_WRAP_S,CLAMP_TO_EDGE);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_WRAP_T,CLAMP_TO_EDGE);
                fps.dirty=true;
            }
            (gl.BindTexture)(TEXTURE_2D,fps.tex);
            if fps.dirty {
                let pixels=fps.bitmap();
                (gl.TexImage2D)(TEXTURE_2D,0,RGBA8 as i32,FPS_W,FPS_H,0,RGBA,UNSIGNED_BYTE,pixels.as_ptr().cast());
                fps.dirty=false;
            }
            (gl.BindFramebuffer)(FRAMEBUFFER,0);
            (gl.Disable)(SCISSOR_TEST);
            (gl.Disable)(DEPTH_TEST);
            (gl.DepthMask)(0);
            (gl.ColorMask)(1,1,1,1);
            (gl.Disable)(BLEND);
            (gl.Viewport)(0,0,cw,ch);
            (gl.UseProgram)(lfb.id);
            (gl.Uniform1i)(lfb.loc("uImg"),0);
            (gl.Uniform1i)(lfb.loc("uChroma"),0);
            (gl.Uniform2f)(lfb.loc("uScreen"),cw as f32,ch as f32);
            let sx=vw as f32/640.0;
            let sy=vh as f32/400.0;
            let left=x0 as f32+6.0*sx;
            let top=(ch-y0-vh) as f32+4.0*sy;
            (gl.Uniform4f)(lfb.loc("uRect"),left,top,left+46.0*sx,top+11.0*sy);
            (gl.DrawArrays)(0x0005,0,4);
        }
    }
    pub unsafe fn analyze(&mut self,gl:&Gl,
                       cw:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32)->Option<u32>{
        if cw<=0||ch<=0{return None;}
        let mut evidence=None;
        self.ticks=self.ticks.wrapping_add(1);
        // Hidden: sample every 3 frames; visible: sample every frame.
        // Short hover/transition flickers are ignored for up to 3 frames.
        // Loss of the title and menu anchors for 4 frames hides the label
        // well before a video or mission is meaningfully visible.
        if self.visible||self.ticks%3==0 {
            let icons=unsafe{root_menu(gl,cw,ch,x0,y0,vw,vh)};
            let is_menu=icons>=if self.visible {1}else{2};
            evidence=Some(if self.visible{icons}else{0});
            if is_menu {
                self.hits=self.hits.saturating_add(1);
                self.misses=0;
            }else{
                self.hits=0;
                self.misses=self.misses.saturating_add(1);
            }
            let now=if self.visible {self.misses<4}else{self.hits>=2};
            if now!=self.visible {
                self.visible=now;
                log!("SCORCHED_MENU_OVERLAY: visible={now}");
            }
        }
        evidence
    }
    pub unsafe fn draw(&mut self,gl:&Gl,lfb:&Program,cw:i32,ch:i32,x0:i32,y0:i32,vw:i32,vh:i32){
        let phase=crate::scorched_pad::visual_phase();
        if !matches!(phase,0|5)||vw<=0||vh<=0{return;}
        if !self.visible||self.bitmap.is_empty()||self.width<=0{return;}
        unsafe {
            if self.tex==0 {
                (gl.GenTextures)(1,&mut self.tex);
                (gl.BindTexture)(TEXTURE_2D,self.tex);
                (gl.TexImage2D)(TEXTURE_2D,0,RGBA8 as i32,self.width,self.height,
                    0,RGBA,UNSIGNED_BYTE,self.bitmap.as_ptr().cast());
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_MIN_FILTER,NEAREST);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_MAG_FILTER,NEAREST);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_WRAP_S,CLAMP_TO_EDGE);
                (gl.TexParameteri)(TEXTURE_2D,TEXTURE_WRAP_T,CLAMP_TO_EDGE);
            }
            (gl.BindFramebuffer)(FRAMEBUFFER,0);
            (gl.Disable)(SCISSOR_TEST);
            (gl.Disable)(DEPTH_TEST);
            (gl.DepthMask)(0);
            (gl.ColorMask)(1,1,1,1);
            (gl.Enable)(BLEND);
            (gl.BlendFuncSeparate)(0x0302,0x0303,1,0x0303);
            (gl.Viewport)(0,0,cw,ch);
            (gl.UseProgram)(lfb.id);
            (gl.ActiveTexture)(TEXTURE0);
            (gl.BindTexture)(TEXTURE_2D,self.tex);
            (gl.Uniform1i)(lfb.loc("uImg"),0);
            (gl.Uniform1i)(lfb.loc("uChroma"),0);
            (gl.Uniform2f)(lfb.loc("uScreen"),cw as f32,ch as f32);
            // Match the Matrox 640x400 logical overlay coordinates. OpenGL
            // y0 is bottom-based; the LFB quad uses a top-based coordinate.
            let (left,top,small_w,small_h)=version_rect(self.width,self.height,ch,x0,y0,vw,vh);
            (gl.Uniform4f)(lfb.loc("uRect"),left,top,left+small_w,top+small_h);
            (gl.DrawArrays)(0x0005,0,4);
            (gl.Disable)(BLEND);
        }
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn fps_uses_elapsed_time_not_the_limit() {
        assert_eq!(measured_fps(60,1000),60);
        assert_eq!(measured_fps(25,1250),20);
        assert_eq!(measured_fps(23,1100),21);
        assert_eq!(measured_fps(2000,1000),999);
        let mut fps=FpsOverlay::new();
        let now=std::time::Instant::now();
        fps.presented(now);
        assert_eq!(fps.value,None);
        for i in 1..=25 {fps.presented(now+std::time::Duration::from_millis(i*40));}
        assert_eq!(fps.value,Some(25));
        assert_eq!(fps.bitmap().len(),(FPS_W*FPS_H*4) as usize);
    }
    #[test] fn bottom_right_version_stays_inside_centered_viewport() {
        for (x,y,w,h,ch) in [(240,0,1440,1080,1080),(0,60,640,480,600)] {
            let (l,t,sw,sh)=version_rect(360,14,ch,x,y,w,h);
            assert!(l>x as f32&&t>(ch-y-h) as f32);
            assert!(l+sw<(x+w) as f32&&t+sh<(ch-y) as f32);
            assert!(((x+w) as f32-l-sw-6.0*w as f32/640.0).abs()<0.01);
            assert!(((ch-y) as f32-t-sh-4.0*h as f32/400.0).abs()<0.01);
        }
    }
    #[test] fn normalize_only_proven_nonflight_padding() {
        for phase in [0,1,3,4] {
            assert!(padded_400(phase,[true;4],[true;2]));
            assert!(!padded_400(phase,[true,true,false,true],[true;2]));
            assert!(!padded_400(phase,[true;4],[true,false]));
        }
        for phase in [2,5,99] {
            assert!(!padded_400(phase,[true;4],[true;2]));
        }
    }
    #[test] fn embedded_glyphs_not_game_images() {
        let (w,h,b)=text_image("ScorchedPlanetFix 2.0.0-deadbeef");
        assert!(w>0&&h==14&&b.len()==(w*h*4) as usize);
        assert!(b.chunks_exact(4).any(|p|p[3]==255));
    }
    #[test] fn submenu_overlays_keep_signature_with_surviving_menu_icons() {
        // Approximate color scores from the four supplied 1920x1080 Wine
        // screenshots, including hovered Quit, Language, Quit and New Game
        // popup states. Each hides a different icon, never the title.
        for scores in [
            (0.98,0.14,0.94,1.00), // hovered Quit
            (0.98,0.00,0.94,1.00), // Language
            (0.98,0.14,0.94,0.00), // Quit confirmation
            (0.98,0.14,0.00,1.00), // New Game
        ] {
            assert!(matches_menu(scores.0,scores.1,scores.2,scores.3,false));
        }
        // Hold an established root menu with just one unobscured icon.
        assert!(matches_menu(0.98,0.14,0.00,0.00,true));
        assert!(!matches_menu(0.98,0.14,0.00,0.00,false));
        // Gameplay/video without the menu title must never match.
        assert!(!matches_menu(0.00,0.40,0.70,0.70,true));
        assert!(!matches_menu(0.98,0.00,0.00,0.00,true));
        // Physical Matrox popup score patterns; same shared evidence contract.
        assert_eq!(menu_icons(1.0,0.0,1.0,1.0),2);
        assert_eq!(menu_icons(1.0,0.0,0.0,1.0),1);
        assert_eq!(menu_icons(1.0,0.0,1.0,0.0),1);
        assert_eq!(menu_icons(0.0,0.0,1.0,1.0),0);
    }
}
'''.replace("__SCORCHED_VERSION_GLYPHS__",rust_glyphs), encoding="utf-8")
    replace("render/mod.rs", "mod frame;", "mod frame;\nmod menu_overlay;")
    replace("render/mod.rs",
            "    spent: [std::time::Duration; 5],",
            "    spent: [std::time::Duration; 5],\n    menu_overlay: menu_overlay::MenuOverlay,")
    replace("render/mod.rs",
            "        spent: [std::time::Duration::ZERO; 5],",
            "        spent: [std::time::Duration::ZERO; 5],\n        menu_overlay: menu_overlay::MenuOverlay::new(),")
    replace("render/mod.rs",
            "unsafe { g.frame.present(&g.gl, &g.programs.present, self.state.gamma, cw, ch, g.dc) };",
            "unsafe { g.frame.present(&g.gl, &g.programs.present, &g.programs.lfb, &mut self.menu_overlay, self.state.gamma, cw, ch, g.dc) };\n                    self.menu_overlay.fps_presented();")
    replace("render/mod.rs",
            "g.frame.show(&g.gl, &g.programs.present, self.state.gamma, cw, ch, g.dc, g.frame.back ^ 1)",
            "g.frame.show(&g.gl, &g.programs.present, &g.programs.lfb, &mut self.menu_overlay, self.state.gamma, cw, ch, g.dc, g.frame.back ^ 1)")
    replace("render/frame.rs",
            "pub unsafe fn present(&mut self, gl: &Gl, p: &Program, gamma: f32, cw: i32, ch: i32, dc: crate::win32::HDC)",
            "pub unsafe fn present(&mut self, gl: &Gl, p: &Program, lfb: &Program, overlay: &mut crate::render::menu_overlay::MenuOverlay, gamma: f32, cw: i32, ch: i32, dc: crate::win32::HDC)")
    replace("render/frame.rs",
            "self.show(gl, p, gamma, cw, ch, dc, self.back);",
            "self.show(gl, p, lfb, overlay, gamma, cw, ch, dc, self.back);")
    replace("render/frame.rs",
            "pub unsafe fn show(&self, gl: &Gl, p: &Program, gamma: f32, cw: i32, ch: i32, dc: crate::win32::HDC, which: usize)",
            "pub unsafe fn show(&self, gl: &Gl, p: &Program, lfb: &Program, overlay: &mut crate::render::menu_overlay::MenuOverlay, gamma: f32, cw: i32, ch: i32, dc: crate::win32::HDC, which: usize)")
    # Preserve the calibrated menu fingerprint on the original backbuffer.
    # A second presentation pass scales only proven 640x400 content within
    # the 640x480 source. The 3D framebuffer and all game-side reads stay intact.
    replace("render/frame.rs",
            "            if gamma == 1.0 || gamma <= 0.0 {",
            """            let mut crop = 0i32;
            loop {
            if gamma == 1.0 || gamma <= 0.0 {""")
    replace("render/frame.rs",
            "let filter = if (vw, vh) == (self.ow as i32, self.oh as i32)",
            "let filter = if crop == 0 && (vw, vh) == (self.ow as i32, self.oh as i32)")
    replace("render/frame.rs",
            "(gl.BlitFramebuffer)(0, 0, self.ow as i32, self.oh as i32, x0, y0,",
            "(gl.BlitFramebuffer)(0, crop, self.ow as i32, self.oh as i32 - crop, x0, y0,")
    replace("render/frame.rs",
            '(gl.Uniform1f)(p.loc("uGamma"), gamma);',
            """(gl.Uniform1f)(p.loc("uGamma"), gamma);
                let edge=crop as f32/self.oh as f32;
                (gl.Uniform2f)(p.loc("uCropY"),edge,1.0-edge);""")
    replace("render/shaders.rs",
            "uniform float uGamma;",
            "uniform float uGamma;\nuniform vec2 uCropY;")
    replace("render/shaders.rs",
            "vec3 c = texture(uImg, vec2(vUV.x, 1.0 - vUV.y)).rgb;",
            "vec3 c = texture(uImg, vec2(vUV.x, mix(uCropY.x, uCropY.y, 1.0 - vUV.y))).rgb;")
    replace("render/frame.rs",
            '            crate::gl::check(gl, "in the frame");',
            """            if crop != 0 { break; }
            // Publish once, after all GL reads and classification have finished.
            let evidence=overlay.analyze(gl, cw, ch, x0, y0, vw, vh);
            crate::scorched_pad::menu_evidence(evidence);
            let phase=crate::scorched_pad::visual_phase();
            let padded=self.w==640 && self.h==480 && self.oh>=480 &&
                crate::render::menu_overlay::crop_400(gl,x0,y0,vw,vh,phase);
            static LAST_CROP:std::sync::atomic::AtomicBool=std::sync::atomic::AtomicBool::new(false);
            if LAST_CROP.swap(padded,std::sync::atomic::Ordering::Relaxed)!=padded {
                crate::log::log!("SCORCHED_ASPECT: source={}x{} phase={} padded_400={} output={}x{}",
                    self.w,self.h,phase,padded,vw,vh);
            }
            if !padded { break; }
            crop=(self.oh/12) as i32;
            }
            overlay.draw(gl, lfb, cw, ch, x0, y0, vw, vh);
            overlay.draw_fps(gl, lfb, cw, ch, x0, y0, vw, vh);
            crate::gl::check(gl, "in the frame");""")

    # The exact same C input adapter used by Matrox is linked as a private
    # static x86 library. This does not add a Glide export or a DLL import
    # of SDL3; runtime loading is still optional and launcher-authorized.
    replace("lib.rs", "#[cfg(windows)]\nmod window;",
            "#[cfg(windows)]\nmod window;\n#[cfg(windows)]\nmod scorched_pad;")
    replace("window.rs", "static ADOPTED: AtomicUsize = AtomicUsize::new(0);",
            """static ADOPTED: AtomicUsize = AtomicUsize::new(0);
pub fn scorched_pad_window() -> HWND {
    let hwnd=ADOPTED.load(Ordering::Relaxed) as HWND;
    if !hwnd.is_null() && unsafe { IsWindow(hwnd) }!=0 { hwnd }
    else { null_mut() }
}""")
    replace("api/sst.rs",
            "    push(Cmd::Swap);\n    flush();\n    limit_scorched_fps();",
            """    let pad_start=frame_started.as_ref().map(|_|Instant::now());
    crate::scorched_pad::tick(crate::window::scorched_pad_window());
    let queue_start=frame_started.as_ref().map(|_|Instant::now());
    push(Cmd::Swap);
    flush();
    let limiter_start=frame_started.as_ref().map(|_|Instant::now());
    limit_scorched_fps();
    let limiter_end=frame_started.as_ref().map(|_|Instant::now());""")
    replace("api/sst.rs", '    shim::call!("grGlideInit");',
            '    shim::call!("grGlideInit");\n    crate::scorched_pad::begin_early();')
    replace("api/sst.rs", '    shim::call!("grGlideShutdown");\n    flush();',
            '    shim::call!("grGlideShutdown");\n    crate::scorched_pad::stop();\n    flush();')
    # Explicit native library search via a build script in this ephemeral
    # checkout. No new Cargo crate or dependency resolution is needed.
    build = ROOT.parent / "build.rs"
    if build.exists():
        raise RuntimeError("Unexpected upstream Glide build.rs")
    build.write_text("""fn main() {
    println!("cargo:rerun-if-env-changed=SCORCHED_PAD_LIB_DIR");
    let path=std::env::var("SCORCHED_PAD_LIB_DIR")
        .expect("Scorched SDL3 private static library directory missing");
    let library=std::path::Path::new(&path).join("scorched_pad.lib");
    assert!(library.is_file(), "Scorched SDL3 private static library missing");
    println!("cargo:rerun-if-changed={}",library.display());
    println!("cargo:rustc-link-search=native={path}");
    println!("cargo:rustc-link-lib=static=scorched_pad");
    println!("cargo:rustc-link-lib=kernel32");
    println!("cargo:rustc-link-lib=user32");
}
""", encoding="utf-8")
    (ROOT / "scorched_pad.rs").write_text(
        (Path(__file__).resolve().parent / "scorched_pad.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    # Passive, sampled profiling of the pinned synchronous Glide exports.
    # Run last so the existing exact patch anchors are not affected.
    replace("lib.rs", "mod scorched_pad;", "mod scorched_pad;\n#[cfg(windows)]\nmod scorched_api_budget;")
    (ROOT / "scorched_api_budget.rs").write_text(
        (Path(__file__).resolve().parent / "scorched_api_budget.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    export_groups = {
        "draw.rs": ("Draw",15), "lfb.rs": ("Lfb",14), "lfbread.rs": ("Read",3),
        "gutex.rs": ("Texture",12), "tex.rs": ("Texture",21), "rle.rs": ("Texture",2),
        "state.rs": ("State",27), "query.rs": ("Query",25), "sst.rs": ("Other",16),
        "movie.rs": ("Other",3), "mp.rs": ("Other",4), "pci.rs": ("Other",14),
    }
    exported = re.compile(
        r'#\[unsafe\(no_mangle\)\]\s*pub\s+(?:unsafe\s+)?extern\s+"system"\s+fn\s+(\w+)\s*\([^{}]*?\)\s*(?:->\s*[^{}]+?)?\s*\{')
    for name,(group,expected) in export_groups.items():
        path=ROOT / "api" / name
        source=path.read_text(encoding="utf-8")
        matches=list(exported.finditer(source))
        if len(matches)!=expected or source.count("#[unsafe(no_mangle)]")!=expected:
            raise RuntimeError(f"Pin mismatch for sampled API timing: {name}")
        def add_guard(match):
            if match.group(1)=="grBufferSwap":
                return match.group(0) # already measured by the frame budget
            return match.group(0)+f"\n    let _scorched_api_guard=crate::scorched_api_budget::enter(crate::scorched_api_budget::Group::{group});"
        path.write_text(exported.sub(add_guard,source),encoding="utf-8")
    replace("api/lfb.rs",
            "    let (w, h) = screen();\n    let img = with(|l| {",
            "    let (w, h) = screen();\n    let _scorched_lfb_capture=crate::scorched_api_budget::lfb_capture(w,h);\n    let img = with(|l| {")
    # Accelerate only the exact unswizzled marker bounds search. The scalar
    # fallback, conversion, alpha, origin, queue and full reset are unchanged.
    replace("lib.rs", "mod scorched_api_budget;",
            "mod scorched_api_budget;\n#[cfg(windows)]\nmod scorched_lfb_scan;")
    (ROOT / "scorched_lfb_scan.rs").write_text(
        (Path(__file__).resolve().parent / "scorched_lfb_scan.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    replace("api/lfb.rs", """    if x0 == usize::MAX {
        return None;
    }
    let alpha = if l.bypass { 0xff } else { l.constant_alpha };""",
            """    if x0 == usize::MAX {
        return None;
    }
    image_from_bounds(l, (x0, y0, x1, y1), px)
}

fn image_scanned(l: &Lfb, w: u32, h: u32, scan: crate::scorched_lfb_scan::Scan,
                 px: impl Fn(usize, usize) -> Option<u32>) -> Option<LfbImage> {
    use crate::scorched_lfb_scan::Scan;
    match scan {
        Scan::Reference => image(l, w, h, px),
        Scan::Fast(None) => None,
        Scan::Fast(Some(bounds)) => image_from_bounds(l, bounds, px),
    }
}

fn image_from_bounds(l: &Lfb, bounds: (usize, usize, usize, usize),
                     px: impl Fn(usize, usize) -> Option<u32>) -> Option<LfbImage> {
    let (x0, y0, x1, y1) = bounds;
    let alpha = if l.bypass { 0xff } else { l.constant_alpha };""")
    replace("api/lfb.rs",
            "image(l, w, h, |x, y| Some(buf[y * STRIDE + x]).filter(|v| v & 0xff_ffff != mark32 & 0xff_ffff))",
            """image_scanned(l, w, h,
                crate::scorched_lfb_scan::scan32(buf, STRIDE, w as usize, h as usize, mark32),
                |x, y| Some(buf[y * STRIDE + x]).filter(|v| v & 0xff_ffff != mark32 & 0xff_ffff))""")
    replace("api/lfb.rs",
            "image(l, w, h, |x, y| Some(buf[y * STRIDE + x] as u32).filter(|v| *v != mark16 as u32))",
            """image_scanned(l, w, h,
                crate::scorched_lfb_scan::scan16(buf, STRIDE, w as usize, h as usize, mark16),
                |x, y| Some(buf[y * STRIDE + x] as u32).filter(|v| *v != mark16 as u32))""")
    apply_lfb_writewatch_patch()
    apply_shadow_trace_patch()
    apply_shadow_origin_visual_patch()
    apply_projected_shadow_patch()
    apply_vsync_patch()

    print("Pinned GameFrame Scorched Planet overrides applied: desktop borderless + native input HWND + one-shot startup foreground + INI-configured FPS + menu telemetry + root-menu version overlay + passive SDL3")
    for file in ["window.rs","win32.rs","api/sst.rs"]:
        text=(ROOT/file).read_text()
        if "ChangeDisplaySettings" in text:
            raise RuntimeError(f"Forbidden display mode switch introduced in {file}")




def apply_lfb_writewatch_patch() -> None:
    # Z: optional exact Windows dirty-page acceleration, retaining the
    # stable native LFB pointer, all pixel conversion and draw ordering.
    replace("lib.rs", "mod scorched_lfb_scan;",
            "mod scorched_lfb_scan;\n#[cfg(windows)]\nmod scorched_lfb_watch;")
    (ROOT / "scorched_lfb_watch.rs").write_text(
        Path(__file__).with_name("scorched_lfb_watch.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    replace("api/lfb.rs", "    write: Vec<u32>,",
            "    write: crate::scorched_lfb_watch::WriteBuffer,")
    replace("api/lfb.rs", "        write: vec![mark32(); STRIDE * 1024],",
            "        write: crate::scorched_lfb_watch::WriteBuffer::new(STRIDE * 1024, mark32()),")
    replace("api/lfb.rs",
            "        let (mark16, mark32) = (mark16(), mark32());\n        let img = if l.swizzle",
            "        let (mark16, mark32) = (mark16(), mark32());\n        let dirty = l.write.dirty_prefix(STRIDE * h as usize, mark32);\n        let img = if l.swizzle")
    replace("api/lfb.rs",
            "crate::scorched_lfb_scan::scan32(buf, STRIDE, w as usize, h as usize, mark32),",
            "crate::scorched_lfb_watch::scan32(buf, STRIDE, w as usize, h as usize, mark32, dirty.as_ref()),")
    replace("api/lfb.rs",
            "crate::scorched_lfb_scan::scan16(buf, STRIDE, w as usize, h as usize, mark16),",
            "crate::scorched_lfb_watch::scan16(buf, STRIDE, w as usize, h as usize, mark16, dirty.as_ref()),")
    replace("api/lfb.rs", "        l.write[..STRIDE * h as usize].fill(mark32);",
            "        l.write.clear_prefix(STRIDE * h as usize, mark32, dirty.as_ref());")


def apply_shadow_trace_patch() -> None:
    # S: only trace game-thread submission, with native shadow output.
    replace("lib.rs", "mod scorched_lfb_scan;",
            "mod scorched_lfb_scan;\n#[cfg(windows)]\nmod scorched_shadow_trace;")
    (ROOT / "scorched_shadow_trace.rs").write_text(
        Path(__file__).with_name("scorched_shadow_trace.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    replace("render/state.rs",
            '        let trial = scorched_shadow_from(\n',
            '        if crate::scorched_shadow_trace::enabled() {\n'
            '            crate::log::log!("SCORCHED_SHADOW_TRACE enabled=1 mode=native sample_swaps=60 provenance=renderware-parent");\n'
            '            return 0;\n        }\n'
            '        let trial = scorched_shadow_from(\n')
    replace("api/sst.rs", "    let frame_started=scorched_frame_enter();",
            "    let frame_started=scorched_frame_enter();\n    crate::scorched_shadow_trace::frame_end();")
    replace("api/draw.rs", "    push(Cmd::Triangle(t.map(|v| prepare(v, s))));",
            "    crate::scorched_shadow_trace::observe(s, &t);\n"
            "    push(Cmd::Triangle(t.map(|v| prepare(v, s))));")
    # x86 stdcall thunks read the genuine return address before any compiler
    # prologue. A copy of the arguments plus the caller goes to the original
    # Rust body; then the thunk pops exactly the original argument byte count.
    # No unwinder or frame-pointer assumptions. Nested Glide calls retain the
    # outer caller. Keep the public names and decorated stdcall ABI unchanged.
    path = ROOT / "api/draw.rs"
    src = path.read_text(encoding="utf-8")
    names = {
        "grDrawTriangle", "grDrawPolygon", "grDrawPolygonVertexList",
        "grDrawPlanarPolygon", "grDrawPlanarPolygonVertexList",
        "grAADrawTriangle", "grAADrawPolygon", "grAADrawPolygonVertexList",
        "guDrawTriangleWithClip", "guAADrawTriangleWithClip",
        "guDrawPolygonVertexListWithClip",
    }
    signature = re.compile(
        r'#\[unsafe\(no_mangle\)\]\s*pub unsafe extern "system" fn (\w+)\(([^()]*)\) \{')
    seen = set()
    def thunk(m):
        name, params = m.groups()
        if name not in names:
            return m.group(0)
        seen.add(name)
        args = [p.strip() for p in params.split(",")]
        arg_names = [p.split(":")[0].strip() for p in args]
        assert all(p.split(":")[1].strip() in {"*const Vertex", "*const i32", "i32", "u32"} for p in args)
        n = len(args)
        body = "scorched_body_" + name
        # Pass both the immediate return address and entry ESP. The
        # diagnostic reads a parent only for a signature-verified RenderWare
        # callsite, while its stack is still live.
        instructions = ['"mov eax, esp"', '"push eax"', '"push dword ptr [eax]"'] + [
            f'"push dword ptr [esp + {4 * (n + 2)}]"'] * n + [
            '"call {body}"', f'"ret {4*n}"', f'body = sym {body}']
        return (
            '#[cfg(target_arch = "x86")]\n#[unsafe(naked)]\n#[unsafe(no_mangle)]\n'
            f'pub unsafe extern "system" fn {name}({params}) {{\n'
            '    core::arch::naked_asm!(\n        ' + ',\n        '.join(instructions) + ',\n    );\n}\n\n'
            '#[cfg(not(target_arch = "x86"))]\n#[unsafe(no_mangle)]\n'
            f'pub unsafe extern "system" fn {name}({params}) {{\n'
            f'    unsafe {{ {body}({", ".join(arg_names)}, 0, 0) }};\n}}\n\n'
            '#[inline(never)]\n#[allow(non_snake_case)]\n'
            f'unsafe extern "system" fn {body}({params}, caller: usize, entry_stack: usize) {{\n'
            f'    let _scorched_caller = crate::scorched_shadow_trace::enter(caller, entry_stack, "{name}");')
    src = signature.sub(thunk, src)
    if seen != names:
        raise RuntimeError(f"Pin mismatch shadow provenance calls: {names-seen}")
    path.write_text(src, encoding="utf-8")

def apply_shadow_origin_visual_patch() -> None:
    # U: transport provenance as a distinct draw command, not mutable global
    # state or fabricated vertex attributes. Only RGB is changed after fog.
    replace("cmd.rs", "    Triangle([Vertex; 3]),",
            "    Triangle([Vertex; 3]),\n    ScorchedOriginTriangle([Vertex; 3], i32),")
    replace("api/draw.rs", "    push(Cmd::Triangle(t.map(|v| prepare(v, s))));",
            """    let marker = crate::scorched_shadow_trace::origin_marker(s);
    let vertices = t.map(|v| prepare(v, s));
    if marker != 0 {
        push(Cmd::ScorchedOriginTriangle(vertices, marker));
    } else {
        push(Cmd::Triangle(vertices));
    }""")
    # Keep old near-distance and expensive mask trials disabled for U.
    replace("render/state.rs", "if crate::scorched_shadow_trace::enabled() {",
            "if crate::scorched_shadow_trace::enabled() || crate::scorched_shadow_trace::visual_enabled() {")
    replace("render/state.rs",
            '            crate::log::log!("SCORCHED_SHADOW_TRACE enabled=1 mode=native sample_swaps=60 provenance=renderware-parent");',
            '''            if crate::scorched_shadow_trace::visual_enabled() {
                crate::log::log!("SCORCHED_SHADOW_ORIGINS enabled=1 mode=rgb-markers");
            } else {
                crate::log::log!("SCORCHED_SHADOW_TRACE enabled=1 mode=native sample_swaps=60 provenance=renderware-parent");
            }''')
    replace("render/shaders.rs",
            "uniform int uScorchedShadowTrial;",
            "uniform int uScorchedOrigin;\nuniform int uScorchedShadowTrial;")
    replace("render/shaders.rs", "    oColor = vec4(c, a);",
            """    if (uScorchedOrigin == 1) c = vec3(1.0, 0.0, 0.0);
    else if (uScorchedOrigin == 2) c = vec3(0.0, 1.0, 1.0);
    else if (uScorchedOrigin == 3) c = vec3(1.0, 1.0, 0.0);
    oColor = vec4(c, a);""")
    replace("render/shaders.rs", '"uScorchedAtmosphere", "uScorchedShadowTrial",',
            '"uScorchedAtmosphere", "uScorchedShadowTrial", "uScorchedOrigin",')
    replace("render/mod.rs", "    prim: u32,\n    failed: bool,",
            "    prim: u32,\n    scorched_origin: i32,\n    failed: bool,")
    replace("render/mod.rs", "        prim: TRIANGLES,\n        failed: false,",
            "        prim: TRIANGLES,\n        scorched_origin: 0,\n        failed: false,")
    # All render-command classification switches must treat the tagged
    # triangle as an ordinary primitive, including frame-clear telemetry.
    path = ROOT / "render/mod.rs"
    src = path.read_text(encoding="utf-8")
    before = "Cmd::Triangle(_) | Cmd::Line(_)"
    if src.count(before) != 2:
        raise RuntimeError("Pin mismatch origin primitive classification")
    src = src.replace(before, "Cmd::Triangle(_) | Cmd::ScorchedOriginTriangle(_, _) | Cmd::Line(_)")
    path.write_text(src, encoding="utf-8")
    replace("render/mod.rs", "matches!(c, Triangle(_) | Line(_) | Point(_))",
            "matches!(c, Triangle(_) | ScorchedOriginTriangle(_, _) | Line(_) | Point(_))")
    replace("render/mod.rs", "            Triangle(v) => unsafe { self.vertices(TRIANGLES, &v) },",
            """            Triangle(v) => unsafe { self.vertices(TRIANGLES, &v, 0) },
            ScorchedOriginTriangle(v, marker) => unsafe { self.vertices(TRIANGLES, &v, marker) },""")
    replace("render/mod.rs", "self.vertices(LINES, &v)", "self.vertices(LINES, &v, 0)")
    replace("render/mod.rs", "self.vertices(POINTS, &[v])", "self.vertices(POINTS, &[v], 0)")
    replace("render/mod.rs", "unsafe fn vertices(&mut self, prim: u32, vs: &[Vertex]) {",
            "unsafe fn vertices(&mut self, prim: u32, vs: &[Vertex], origin: i32) {")
    replace("render/mod.rs", "            if self.prim != prim {\n                self.draw();\n                self.prim = prim;",
            "            if self.prim != prim || self.scorched_origin != origin {\n                self.draw();\n                self.prim = prim;\n                self.scorched_origin = origin;")
    replace("render/mod.rs", "            if !replaced { (gl.DrawArrays)(self.prim, 0, n as i32); }",
            """            if !replaced {
                if crate::scorched_shadow_trace::visual_enabled() {
                    (gl.Uniform1i)(g.programs.scene.loc("uScorchedOrigin"), self.scorched_origin);
                }
                (gl.DrawArrays)(self.prim, 0, n as i32);
            }""")


def apply_projected_shadow_patch() -> None:
    # V uses a separate coverage shader and a single mask per consecutive
    # run of proven projected silhouettes. No distance thresholds/budget
    # switching, nor changes to the game-side physics.
    (ROOT / "render/scorched_projected_shadows.rs").write_text(
        Path(__file__).with_name("scorched_projected_shadows.rs").read_text(encoding="utf-8"),
        encoding="utf-8")
    replace("render/state.rs",
            "if crate::scorched_shadow_trace::enabled() || crate::scorched_shadow_trace::visual_enabled() {",
            "if crate::scorched_shadow_trace::enabled() || crate::scorched_shadow_trace::visual_enabled() || crate::scorched_shadow_trace::soft_enabled() {")
    replace("render/state.rs",
            '            if crate::scorched_shadow_trace::visual_enabled() {',
            '''            if crate::scorched_shadow_trace::soft_enabled() {
                crate::log::log!("SCORCHED_PROJECTED_SHADOWS enabled=1 mode={}",
                    if crate::scorched_shadow_trace::union_enabled() {"origin-union"} else if crate::scorched_shadow_trace::seam_enabled() {"origin-seam"} else if crate::scorched_shadow_trace::fast_enabled() {"origin-fast"} else if crate::scorched_shadow_trace::cap_enabled() {"origin-cap"} else {"origin-soft"});
            } else if crate::scorched_shadow_trace::visual_enabled() {''')
    replace("render/shaders.rs", "const SHADOW_FS: &str", r'''// V: opaque coverage at output resolution, then a soft RGB composite.
const PROJECTED_VS: &str = r#"#version 130
in vec2 aXY;
uniform vec2 uScreen;
void main() {
    gl_Position = vec4(aXY.x / uScreen.x * 2.0 - 1.0,
                       1.0 - aXY.y / uScreen.y * 2.0, 0.0, 1.0);
}
"#;
const PROJECTED_FS: &str = r#"#version 130
out vec4 oColor;
void main() { oColor = vec4(1.0); }
"#;
const PROJECTED_COMPOSITE_FS: &str = r#"#version 130
uniform sampler2D uMask;
uniform sampler2D uScene;
uniform sampler2D uHistory;
uniform vec2 uScreen;
uniform vec2 uOutput;
uniform int uAlphaOnly;
out vec4 oColor;
#ifdef SCORCHED_CLOSE_SEAMS
// A missing outer tap can be a narrow seam OR the real silhouette edge.
// Confirm coverage just beyond it before replacing that tap. No extra
// sample for fully covered taps, or where the opposite side is open.
float seam_tap(vec2 uv, vec2 offset, float tap, float opposite) {
    if (tap >= 0.999 || opposite <= 0.75) return tap;
    float support = min(opposite,texture(uMask,uv+2.0*offset).r);
    return max(tap,support*smoothstep(0.75,1.0,support));
}
#endif
void main() {
    vec2 uv = gl_FragCoord.xy / uOutput;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    if (uAlphaOnly == 3) {
        oColor = texelFetch(uScene, pixel, 0);
        return;
    }
    if (uAlphaOnly == 1) {
        if (texelFetch(uMask, pixel, 0).r < 0.5) discard;
        oColor = vec4(1.0);
        return;
    }
    vec2 stepUV = 1.5 / uScreen;
#ifdef SCORCHED_CLOSE_SEAMS
    // Exact same 9 samples and tent weights as origin-fast/cap. Opposing
    // pairs distinguish narrow interior cracks from an outside edge.
    float nw = texture(uMask,uv+vec2(-1.0,-1.0)*stepUV).r;
    float n  = texture(uMask,uv+vec2( 0.0,-1.0)*stepUV).r;
    float ne = texture(uMask,uv+vec2( 1.0,-1.0)*stepUV).r;
    float w  = texture(uMask,uv+vec2(-1.0, 0.0)*stepUV).r;
    float c  = texture(uMask,uv).r;
    float e  = texture(uMask,uv+vec2( 1.0, 0.0)*stepUV).r;
    float sw = texture(uMask,uv+vec2(-1.0, 1.0)*stepUV).r;
    float s  = texture(uMask,uv+vec2( 0.0, 1.0)*stepUV).r;
    float se = texture(uMask,uv+vec2( 1.0, 1.0)*stepUV).r;
    float cov = nw+ne+sw+se+2.0*(n+w+e+s)+4.0*c;
    float a0 = min(nw,se), a1 = min(n,s), a2 = min(ne,sw), a3 = min(w,e);
    // Second smallest support = at least three enclosed directions.
    float support = min(max(min(a0,a1),min(a2,a3)),
                        min(max(a0,a1),max(a2,a3)));
    // Continuous correction: do not switch on object size or distance.
    // Preserve the outer fade; only strong multi-directional enclosure
    // can lift existing filtered coverage. Native alpha is untouched.
    cov = max(cov, 16.0*support*smoothstep(0.75,1.0,support));
    // At either shoulder of a crack, the centre is covered but a
    // filter tap lies on the gap. Recover the tent contribution only
    // if the sample beyond that missing tap is covered too.
    if (c >= 0.999 && cov < 15.999) {
        float fnw=seam_tap(uv,vec2(-1.0,-1.0)*stepUV,nw,se);
        float fn0=seam_tap(uv,vec2( 0.0,-1.0)*stepUV,n,s);
        float fne=seam_tap(uv,vec2( 1.0,-1.0)*stepUV,ne,sw);
        float fw =seam_tap(uv,vec2(-1.0, 0.0)*stepUV,w,e);
        float fe =seam_tap(uv,vec2( 1.0, 0.0)*stepUV,e,w);
        float fsw=seam_tap(uv,vec2(-1.0, 1.0)*stepUV,sw,ne);
        float fs0=seam_tap(uv,vec2( 0.0, 1.0)*stepUV,s,n);
        float fse=seam_tap(uv,vec2( 1.0, 1.0)*stepUV,se,nw);
        cov = max(cov,fnw+fne+fsw+fse+2.0*(fn0+fw+fe+fs0)+4.0*c);
    }
#else
    float cov = 0.0;
    for (int j=-1; j<=1; ++j) {
        for (int i=-1; i<=1; ++i) {
            float weight = float((i == 0 ? 2 : 1) * (j == 0 ? 2 : 1));
            cov += weight * texture(uMask, uv + vec2(float(i),float(j))*stepUV).r;
        }
    }
#endif
    const vec3 shadow = vec3(6.0/255.0);
    cov /= 16.0;
    if (uAlphaOnly == 2) {
        vec3 current = texelFetch(uScene, pixel, 0).rgb;
        vec4 prior = texelFetch(uHistory, pixel, 0);
        // An intervening native RGB draw invalidates history at that pixel
        // when colour changed. Do not apply a stale opacity to a new surface.
        bool same = all(lessThan(abs(current-prior.rgb), vec3(0.5/255.0)));
        float previous = same ? prior.a : 0.0;
        // Saturate coverage rather than multiplying transmittances. Two
        // half-coverages join at full coverage; opaque overlaps never exceed
        // the selected peak. Quantize to the history texture's exact steps.
        float total = floor(min(1.0, previous+cov)*255.0+0.5)/255.0;
        float delta = 0.72 * max(total-previous,0.0) / (1.0-0.72*previous);
        oColor = vec4(mix(current,shadow,delta), total);
        return;
    }
    // V remains the original per-run blend for the A/B comparison.
    oColor = vec4(shadow, 0.72 * cov);
}
"#;


// Y: GL 4.5 single-pass cap. Each fragment reads only its own texel
// from the two attached textures, once, after glTextureBarrier.
const PROJECTED_FAST_VS: &str = r#"#version 450
void main() {
    vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = vec4(c * 2.0 - 1.0, 0.0, 1.0);
}
"#;
const PROJECTED_FAST_FS: &str = r#"#version 450
uniform sampler2D uMask;
uniform sampler2D uScene;
uniform sampler2D uHistory;
uniform vec2 uScreen;
uniform vec2 uOutput;
uniform int uAlphaWrite;
layout(location=0) out vec4 oScene;
layout(location=1) out vec4 oHistory;
#ifdef SCORCHED_CLOSE_SEAMS
// A missing outer tap can be a narrow seam OR the real silhouette edge.
// Confirm coverage just beyond it before replacing that tap. No extra
// sample for fully covered taps, or where the opposite side is open.
float seam_tap(vec2 uv, vec2 offset, float tap, float opposite) {
    if (tap >= 0.999 || opposite <= 0.75) return tap;
    float support = min(opposite,texture(uMask,uv+2.0*offset).r);
    return max(tap,support*smoothstep(0.75,1.0,support));
}
#endif
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 uv = gl_FragCoord.xy / uOutput;
    vec2 stepUV = 1.5 / uScreen;
#ifdef SCORCHED_CLOSE_SEAMS
    // Exact same 9 samples and tent weights as origin-fast/cap. Opposing
    // pairs distinguish narrow interior cracks from an outside edge.
    float nw = texture(uMask,uv+vec2(-1.0,-1.0)*stepUV).r;
    float n  = texture(uMask,uv+vec2( 0.0,-1.0)*stepUV).r;
    float ne = texture(uMask,uv+vec2( 1.0,-1.0)*stepUV).r;
    float w  = texture(uMask,uv+vec2(-1.0, 0.0)*stepUV).r;
    float c  = texture(uMask,uv).r;
    float e  = texture(uMask,uv+vec2( 1.0, 0.0)*stepUV).r;
    float sw = texture(uMask,uv+vec2(-1.0, 1.0)*stepUV).r;
    float s  = texture(uMask,uv+vec2( 0.0, 1.0)*stepUV).r;
    float se = texture(uMask,uv+vec2( 1.0, 1.0)*stepUV).r;
    float cov = nw+ne+sw+se+2.0*(n+w+e+s)+4.0*c;
    float a0 = min(nw,se), a1 = min(n,s), a2 = min(ne,sw), a3 = min(w,e);
    // Second smallest support = at least three enclosed directions.
    float support = min(max(min(a0,a1),min(a2,a3)),
                        min(max(a0,a1),max(a2,a3)));
    // Continuous correction: do not switch on object size or distance.
    // Preserve the outer fade; only strong multi-directional enclosure
    // can lift existing filtered coverage. Native alpha is untouched.
    cov = max(cov, 16.0*support*smoothstep(0.75,1.0,support));
    // At either shoulder of a crack, the centre is covered but a
    // filter tap lies on the gap. Recover the tent contribution only
    // if the sample beyond that missing tap is covered too.
    if (c >= 0.999 && cov < 15.999) {
        float fnw=seam_tap(uv,vec2(-1.0,-1.0)*stepUV,nw,se);
        float fn0=seam_tap(uv,vec2( 0.0,-1.0)*stepUV,n,s);
        float fne=seam_tap(uv,vec2( 1.0,-1.0)*stepUV,ne,sw);
        float fw =seam_tap(uv,vec2(-1.0, 0.0)*stepUV,w,e);
        float fe =seam_tap(uv,vec2( 1.0, 0.0)*stepUV,e,w);
        float fsw=seam_tap(uv,vec2(-1.0, 1.0)*stepUV,sw,ne);
        float fs0=seam_tap(uv,vec2( 0.0, 1.0)*stepUV,s,n);
        float fse=seam_tap(uv,vec2( 1.0, 1.0)*stepUV,se,nw);
        cov = max(cov,fnw+fne+fsw+fse+2.0*(fn0+fw+fe+fs0)+4.0*c);
    }
#else
    float cov = 0.0;
    for (int j=-1; j<=1; ++j) {
        for (int i=-1; i<=1; ++i) {
            float weight = float((i == 0 ? 2 : 1) * (j == 0 ? 2 : 1));
            cov += weight * texture(uMask, uv + vec2(float(i),float(j))*stepUV).r;
        }
    }
#endif
    vec4 current = texelFetch(uScene, pixel, 0);
    vec4 prior = texelFetch(uHistory, pixel, 0);
    bool same = all(lessThan(abs(current.rgb-prior.rgb), vec3(0.5/255.0)));
    float previous = same ? prior.a : 0.0;
    float total = floor(min(1.0, previous+cov/16.0)*255.0+0.5)/255.0;
    float delta = 0.72 * max(total-previous,0.0) / (1.0-0.72*previous);
    // Both targets store the same RGBA8 colour. Preserve native alpha
    // except for the exact unblurred mask write.
    vec3 rgb = mix(current.rgb,vec3(6.0/255.0),delta);
    float a = current.a;
    if (uAlphaWrite != 0 && texelFetch(uMask,pixel,0).r >= 0.5) a = 1.0;
    oScene = vec4(rgb,a);
    oHistory = vec4(rgb,total);
}
"#;

// AC: a single final resolve of fully covered union interiors. The
// previous per-run compositor and native draw order are unchanged.
// A changed RGB or unshadowed pixel is never touched. Only the mask
// alpha (not attached to the destination FBO) is read at neighbours.
const PROJECTED_UNION_FS: &str = r#"#version 450
uniform sampler2D uMask;
uniform sampler2D uScene;
uniform sampler2D uHistory;
uniform vec2 uScreen;
uniform vec2 uOutput;
layout(location=0) out vec4 oScene;
layout(location=1) out vec4 oHistory;
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 prior = texelFetch(uHistory,pixel,0);
    if (prior.a <= 0.0 || prior.a >= 1.0) discard;
    vec4 current = texelFetch(uScene,pixel,0);
    if (any(greaterThanEqual(abs(current.rgb-prior.rgb),vec3(0.5/255.0)))) discard;
    if (texelFetch(uMask,pixel,0).a < 0.999) discard;
    vec2 uv = gl_FragCoord.xy / uOutput;
    vec2 stepUV = 1.5 / uScreen;
    // Do not change any silhouette edge or its existing penumbra:
    // every tap of the original tent must lie in the raw union.
    for (int j=-1; j<=1; ++j) {
        for (int i=-1; i<=1; ++i) {
            if (i==0 && j==0) continue;
            if (texture(uMask,uv+vec2(float(i),float(j))*stepUV).a < 0.999) discard;
        }
    }
    float delta = 0.72*(1.0-prior.a)/(1.0-0.72*prior.a);
    vec3 rgb = mix(current.rgb,vec3(6.0/255.0),delta);
    oScene = vec4(rgb,current.a);
    oHistory = vec4(rgb,1.0);
}
"#;

fn projected_seam_source(src: &str) -> std::borrow::Cow<'_, str> {
    if !crate::scorched_shadow_trace::seam_enabled() {
        return std::borrow::Cow::Borrowed(src);
    }
    let (version, body) = src.split_once('\n').expect("projected GLSL version");
    std::borrow::Cow::Owned(format!("{version}\n#define SCORCHED_CLOSE_SEAMS 1\n{body}"))
}

const SHADOW_FS: &str''')
    replace("render/shaders.rs", "    pub shadow: Option<Program>,",
            "    pub shadow: Option<Program>,\n    pub projected: Option<(Program, Program)>,\n    pub projected_fast: Option<Program>,\n    pub projected_union: Option<Program>,")
    replace("render/shaders.rs", "        Ok(Programs {\n            shadow,",
            '''        let projected = if crate::scorched_shadow_trace::soft_enabled() {
            match (program(gl, PROJECTED_VS, PROJECTED_FS, &[c"aXY"]),
                program(gl, QUAD_VS, &projected_seam_source(PROJECTED_COMPOSITE_FS), &[])) {
                (Ok(mask), Ok(composite)) => Some((
                    with_uniforms(gl, mask, &["uScreen"]),
                    with_uniforms(gl, composite, &["uRect","uScreen","uOutput","uMask","uAlphaOnly","uScene","uHistory"]))),
                _ => {
                    crate::log::log!("SCORCHED_PROJECTED_SHADOWS unavailable=shader fallback=native");
                    None
                }
            }
        } else { None };
        let projected_fast = if crate::scorched_shadow_trace::fast_enabled() &&
            super::scorched_projected_shadows::fast_api(gl).is_some() {
            match program(gl, PROJECTED_FAST_VS, &projected_seam_source(PROJECTED_FAST_FS), &[]) {
                Ok(id) => Some(with_uniforms(gl,id,&["uScreen","uOutput","uMask","uScene","uHistory","uAlphaWrite"])),
                Err(e) => {
                    crate::log::log!("SCORCHED_PROJECTED_SHADOWS fast-unavailable=shader fallback=origin-cap: {e}");
                    None
                }
            }
        } else { None };
        let projected_union = if crate::scorched_shadow_trace::union_enabled() && projected_fast.is_some() {
            match program(gl, PROJECTED_FAST_VS, PROJECTED_UNION_FS, &[]) {
                Ok(id) => Some(with_uniforms(gl,id,&["uScreen","uOutput","uMask","uScene","uHistory"])),
                Err(e) => {
                    crate::log::log!("SCORCHED_SHADOW_UNION unavailable=shader fallback=origin-fast: {e}");
                    None
                }
            }
        } else { None };
        Ok(Programs {
            shadow,
            projected,
            projected_fast,
            projected_union,''')
    replace("render/frame.rs", "    /// Bind the buffer drawing goes to: the back one, or the front one.",
            """    /// The current drawable's colour texture (sample only from another FBO).
    pub(super) fn scorched_draw_color(&self) -> u32 {
        self.color[self.back ^ self.front as usize]
    }

    /// Bind the buffer drawing goes to: the back one, or the front one.""")
    replace("render/mod.rs", "mod scorched_shadow_mask;",
            "mod scorched_shadow_mask;\nmod scorched_projected_shadows;")
    replace("render/mod.rs", "    shadow_mask: scorched_shadow_mask::ShadowMask,",
            "    shadow_mask: scorched_shadow_mask::ShadowMask,\n    projected: scorched_projected_shadows::ProjectedShadows,")
    replace("render/mod.rs", "shadow_mask: Default::default() });",
            "shadow_mask: Default::default(), projected: Default::default() });")
    replace("render/mod.rs", "    unsafe fn exec(&mut self, c: Cmd) {", '''    unsafe fn flush_projected(&mut self) {
        if let Some(g) = &mut self.gpu {
            if g.projected.pending() {
                if let Some((coverage, composite)) = &g.programs.projected {
                    unsafe {
                        g.projected.flush(&g.gl, &g.frame, g.vbo, coverage, composite, g.programs.projected_fast.as_ref(), g.programs.projected_union.is_some());
                    }
                }
                self.dirty = true;
            }
        }
    }

    unsafe fn projected_triangle(&mut self, v: &[Vertex; 3]) {
        // Finish earlier native geometry before entering the mask run.
        unsafe { self.draw() };
        let valid = v.iter().all(|p| p.x.is_finite() && p.y.is_finite() && p.oow.is_finite());
        let clip = self.state.clip;
        let alpha_write = self.state.color_mask.1;
        if self.gpu.as_ref().is_some_and(|g| !g.projected.compatible(clip, alpha_write)) {
            unsafe { self.flush_projected() };
        }
        if valid {
            if let Some(g) = &mut self.gpu {
                if !g.frame.front && g.programs.projected.is_some() {
                    let ready = unsafe { g.projected.prepare(&g.gl, &g.frame, g.programs.projected_fast.is_some()) };
                    self.dirty = true;
                    if ready {
                        g.projected.add(v, clip, alpha_write);
                        return;
                    }
                }
            }
        }
        // Unavailable/invalid input: preserve original primitive in order.
        unsafe {
            self.flush_projected();
            self.vertices(TRIANGLES, v, 0);
        }
    }

    unsafe fn exec(&mut self, c: Cmd) {''')
    # Preserve the existing clear-trial telemetry, then catch the specific
    # opt-in tagged draw. All framebuffer operations (including save
    # snapshots/readback and future new commands) are barriers by default.
    replace("render/mod.rs",
            "        unsafe { self.scorched_trial_before_command(&c) };\n        use Cmd::*;",
            '''        unsafe { self.scorched_trial_before_command(&c) };
        if let Cmd::ScorchedOriginTriangle(ref v, 4) = c {
            unsafe { self.projected_triangle(v) };
            return;
        }
        if crate::scorched_shadow_trace::soft_enabled() &&
            !scorched_projected_shadows::state_only(&c) {
            unsafe { self.flush_projected() };
            // AC: resolve raw-union interiors only after all native
            // draws. No later readback or game logic is reordered.
            if matches!(&c, Cmd::Swap) && self.gpu.as_ref().is_some_and(|g| g.projected.union_pending()) {
                unsafe { self.draw() };
                if let Some(g) = &mut self.gpu {
                    if let Some(program) = &g.programs.projected_union {
                        unsafe { g.projected.finish_union(&g.gl, &g.frame, program) };
                    }
                }
                self.dirty = true;
            }
            // F12 diagnostics must see the actual last game draw and the
            // cap history BEFORE it is invalidated or the buffers swap.
            if matches!(&c, Cmd::Swap) && scorched_projected_shadows::diagnostic_enabled() {
                unsafe { self.draw() };
                if let Some(g) = &mut self.gpu {
                    if let Some((coverage, _)) = &g.programs.projected {
                        unsafe { g.projected.diagnostic_swap(&g.gl, &g.frame, g.vbo,
                            coverage, g.hwnd, self.frames as u64) };
                    }
                }
                self.dirty = true;
            }
            // Reset the persistent cap only at a surface/frame boundary.
            // Logical changes and intervening native draws keep order;
            // per-pixel RGB comparison detects changed native pixels.
            if crate::scorched_shadow_trace::cap_enabled() {
                if let Some(g) = &mut self.gpu {
                    let reset = match &c {
                        Cmd::Open { .. } | Cmd::Clear { .. } | Cmd::Swap => true,
                        Cmd::RenderBuffer(b) => g.frame.front != (*b == crate::consts::BUFFER_FRONT),
                        _ => false,
                    };
                    if reset {
                        g.projected.reset_history();
                        if !matches!(&c, Cmd::Swap) { g.projected.reset_diagnostic_geometry(); }
                    }
                }
            }
        }
        use Cmd::*;''')

def apply_vsync_patch() -> None:
    # The swap interval belongs to the presentation drawable, not the
    # game-thread limiter. Set it only after the actual WGL context is current,
    # including the handoff from the early startup window to the game HWND.
    replace("window.rs",
            "/// An OpenGL context on the window's device context, made current on this thread.",
            r"""/// Apply the requested swap interval on this render thread's current drawable.
pub fn configure_scorched_vsync() {
    let requested = if std::env::var("SCORCHED_GLIDE_VSYNC").as_deref() == Ok("0") { 0 } else { 1 };
    unsafe {
        // WGL can return null or the sentinel addresses 1, 2, 3, -1
        // when an extension is not supported.
        let setter = wglGetProcAddress(c"wglSwapIntervalEXT".as_ptr().cast());
        if (setter as usize) < 4 || setter as isize == -1 {
            log!("SCORCHED_VSYNC requested={requested} applied=false reason=extension-unavailable");
            return;
        }
        let set: unsafe extern "system" fn(i32) -> i32 = std::mem::transmute(setter);
        let applied = set(requested) != 0;
        let getter = wglGetProcAddress(c"wglGetSwapIntervalEXT".as_ptr().cast());
        let reported = if (getter as usize) < 4 || getter as isize == -1 {
            None
        } else {
            let get: unsafe extern "system" fn() -> i32 = std::mem::transmute(getter);
            Some(get())
        };
        // Failure is non-fatal: retain whatever interval the driver supplies.
        // A successful request is not a guarantee against driver overrides.
        log!("SCORCHED_VSYNC requested={requested} applied={applied} reported={reported:?}");
    }
}

/// An OpenGL context on the window's device context, made current on this thread.""")
    replace("render/mod.rs",
            "                    (g.dc, g.hwnd) = (dc, hwnd);",
            """                    (g.dc, g.hwnd) = (dc, hwnd);
                    crate::window::configure_scorched_vsync();""")
    replace("render/mod.rs",
            "            let dc = crate::window::context(hwnd)?;",
            """            let dc = crate::window::context(hwnd)?;
            crate::window::configure_scorched_vsync();""")


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print(f"ERROR: {error}",file=sys.stderr)
        raise
