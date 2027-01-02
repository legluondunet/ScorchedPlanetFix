// SPDX-License-Identifier: GPL-3.0-or-later
//! Launcher-owned ScorchedPlanetFix.ini. The game's native splanet.ini is
//! independent. [Graphics] applies to both renderers; [3DFX], [Matrox] and
//! [Cheats] retain their own feature namespaces. Legacy [scorch] FPSLimit
//! and [Features] Enhanced3DFXAtmosphere are migrated.
use std::fs::{self,OpenOptions};
use std::io::Write;
use std::path::Path;

const MAX_INI_SIZE:usize=256*1024;
const OLD_FPS_HELP: &[u8] = b"; [Graphics] FPSLimit: 0=unlimited, 1..240=maximum FPS for both renderers";
const OLD_FPS_COMMENT: &[u8] = b"; Frame-rate limit for both renderers, 0=unlimited, 1..240=maximum FPS";
const FPS_HELP: &[u8] = b"; [Graphics] FPSLimit = 1..60 FPS for both renderers (default 60)";
const OPTION_HELP_MARKER: &[u8] = b"; ScorchedPlanetFix option descriptions";
const OPTION_HELP: &[u8] = b"; ScorchedPlanetFix option descriptions\r\n\
; [Graphics] FPSLimit = 1..60 FPS for both renderers (default 60)\r\n\
; [3DFX] EnhancedAtmosphere: 0=original (default), 1=selective distant fog and horizon\r\n\
; [3DFX] VSync: 0=off, 1=vertical synchronization (default)\r\n\
; [Matrox] Dither: 0=off, 1=ordered dithering when requested by the game (Matrox only)\r\n\
; [Matrox] Icon01Opaque: 0=unchanged, 1=experimental original icon01 black background (signature-locked)\r\n\
; [Matrox] WorldBilinear: 0=1996 original nearest, 1=optional smooth opaque 3D world textures only\r\n\
; [Cheats] UnlimitedFuel: reserved, not supported yet; default=0\r\n\
; [Cheats] ALIAH: invulnerability code, manual in-game only; default=0\r\n\
; [Cheats] FATAL: all weapons and ammunition, manual in-game only; default=0\r\n\
; [Debug] Log: 0=stop runtime logs after first successful play, 1=log all sessions\r\n\
; The first verified game launch always logs once, even with Log=0\r\n\
; Installer log stays enabled regardless of [Debug] Log\r\n\r\n";
pub const MAX_FPS:u32=60;
pub const DEFAULT_FPS:u32=MAX_FPS;
const LEGACY_MAX_FPS:u32=240;

#[derive(Debug,Clone,Copy,PartialEq,Eq)]
pub enum MatroxRenderer{Software,Auto,Vulkan}
impl MatroxRenderer{
    pub fn as_str(self)->&'static str{match self{Self::Software=>"software",Self::Auto=>"auto",Self::Vulkan=>"vulkan"}}
}
#[derive(Debug,Clone,Copy,PartialEq,Eq)]
pub struct GameSettings{
    pub renderer:MatroxRenderer,
    pub fps_limit:u32,
    pub show_fps:bool,
    pub enhanced_3dfx_atmosphere:bool,
    pub vsync_3dfx:bool,
    pub dynamic_shadows_3dfx:bool,
    pub dither:bool,
    pub rgb888_lighting:bool,
    pub presentation_smooth:bool,
    pub icon01_opaque:bool,
    pub world_bilinear:bool,
    pub unlimited_fuel:bool,
    pub aliah:bool,
    pub fatal:bool,
    pub log:bool,
    pub native_gamepad_probe:bool,
}
impl Default for GameSettings {
    fn default()->Self{Self{fps_limit:DEFAULT_FPS,show_fps:false,enhanced_3dfx_atmosphere:false,vsync_3dfx:true,dynamic_shadows_3dfx:true,dither:false,icon01_opaque:false,world_bilinear:false,rgb888_lighting:false,presentation_smooth:false,renderer:MatroxRenderer::Software,unlimited_fuel:false,aliah:false,fatal:false,log:false,native_gamepad_probe:false}}
}
#[derive(Default)]
struct Presence{
    graphics:bool,matrox:bool,cheats:bool,three_dfx:bool,enhanced_3dfx_atmosphere:bool,vsync_3dfx:bool,dynamic_shadows_3dfx:bool,
    legacy_atmosphere:Option<bool>,
    graphics_fps:Option<u32>,show_fps:bool,dither:bool,icon01_opaque:bool,world_bilinear:bool,rgb888_lighting:bool,presentation_smooth:bool,renderer:bool,unlimited_fuel:bool,
    aliah:bool,fatal:bool,debug:bool,log:bool,
    legacy_value:Option<u32>,
    native_gamepad_probe:bool,
}
fn read_bytes(path:&Path)->Result<Option<Vec<u8>>,String>{
    match fs::symlink_metadata(path){
        Ok(meta)=>{
            if !meta.is_file()||meta.file_type().is_symlink(){
                return Err(format!("Configuration is not a regular file: {}",path.display()));
            }
            if meta.len()>MAX_INI_SIZE as u64{return Err("ScorchedPlanetFix.ini exceeds 256 KiB".into());}
            let data=fs::read(path).map_err(|e|e.to_string())?;
            if data.len()>MAX_INI_SIZE{return Err("ScorchedPlanetFix.ini exceeds 256 KiB".into());}
            Ok(Some(data))
        },
        Err(e) if e.kind()==std::io::ErrorKind::NotFound=>Ok(None),
        Err(e)=>Err(format!("Cannot inspect INI {}: {e}",path.display())),
    }
}
fn key<'a>(line:&'a [u8])->Option<(&'a [u8],&'a [u8])>{
    let pos=line.iter().position(|c|*c==b'=')?;
    Some((line[..pos].trim_ascii(),line[pos+1..].trim_ascii()))
}
// Accept the complete old domain for migration, including the former unlimited mode.
fn requested_fps(value:&[u8])->Result<u32,String>{
    let invalid=|| format!("INI: FPSLimit must be a decimal integer from 1 to {MAX_FPS}");
    if value.is_empty()||!value.iter().all(u8::is_ascii_digit){
        return Err(invalid());
    }
    std::str::from_utf8(value).ok().and_then(|v|v.parse::<u32>().ok())
        .filter(|&x|x<=LEGACY_MAX_FPS).ok_or_else(invalid)
}
fn switch(value:&[u8],name:&str)->Result<bool,String>{
    match value{
        b"0"=>Ok(false),b"1"=>Ok(true),
        _=>Err(format!("INI: {name} must be 0 or 1")),
    }
}
fn section(line:&[u8])->u8{
    if line.eq_ignore_ascii_case(b"[Graphics]"){1}
    else if line.eq_ignore_ascii_case(b"[scorch]"){2}
    else if line.eq_ignore_ascii_case(b"[matrox]"){3}
    else if line.eq_ignore_ascii_case(b"[cheats]"){4}
    else if line.eq_ignore_ascii_case(b"[debug]"){5}
    else if line.eq_ignore_ascii_case(b"[input]"){6}
    else if line.eq_ignore_ascii_case(b"[features]"){7}
    else if line.eq_ignore_ascii_case(b"[3DFX]"){8}
    else {0}
}
fn parse(data:&[u8])->Result<(GameSettings,Presence),String>{
    let mut result=GameSettings::default();
    let mut seen=Presence::default();
    let mut current=0u8;
    for raw in data.split(|c|*c==b'\n'){
        let line=raw.trim_ascii();
        if line.is_empty()||line.starts_with(b";")||line.starts_with(b"#"){continue;}
        if line.starts_with(b"[")&&line.ends_with(b"]"){
            current=section(line);
            match current{1=>seen.graphics=true,3=>seen.matrox=true,4=>seen.cheats=true,5=>seen.debug=true,8=>seen.three_dfx=true,_=>{}}
            continue;
        }
        let Some((name,value))=key(line) else {continue};
        match current{
            1 if name.eq_ignore_ascii_case(b"FPSLimit")=>{
                if seen.graphics_fps.is_some(){return Err("INI: duplicate [Graphics] FPSLimit".into());}
                seen.graphics_fps=Some(requested_fps(value)?);
            },
            1 if name.eq_ignore_ascii_case(b"ShowFPS")=>{
                if seen.show_fps{return Err("INI: duplicate [Graphics] ShowFPS".into());}
                seen.show_fps=true;
                result.show_fps=switch(value,"[Graphics] ShowFPS")?;
            },
            2 if name.eq_ignore_ascii_case(b"FPSLimit")=>{
                if seen.legacy_value.is_some(){return Err("INI: duplicate legacy [scorch] FPSLimit".into());}
                seen.legacy_value=Some(requested_fps(value)?);
            },
            3 if name.eq_ignore_ascii_case(b"Dither")=>{
                if seen.dither{return Err("INI: duplicate [matrox] Dither".into());}
                seen.dither=true;result.dither=switch(value,"[matrox] Dither")?;
            },
            3 if name.eq_ignore_ascii_case(b"RGB888Lighting")=>{
                if seen.rgb888_lighting{return Err("INI: duplicate [Matrox] RGB888Lighting".into());}
                seen.rgb888_lighting=true;result.rgb888_lighting=switch(value,"[Matrox] RGB888Lighting")?;
            },
            3 if name.eq_ignore_ascii_case(b"Renderer")=>{
                if seen.renderer{return Err("INI: duplicate [Matrox] Renderer".into());}
                seen.renderer=true;
                result.renderer=if value.eq_ignore_ascii_case(b"software"){MatroxRenderer::Software}
                    else if value.eq_ignore_ascii_case(b"auto"){MatroxRenderer::Auto}
                    else if value.eq_ignore_ascii_case(b"vulkan"){MatroxRenderer::Vulkan}
                    else{return Err("INI: [Matrox] Renderer must be software, auto or vulkan".into());};
            },
            3 if name.eq_ignore_ascii_case(b"PresentationSmooth")=>{
                if seen.presentation_smooth{return Err("INI: duplicate [Matrox] PresentationSmooth".into());}
                seen.presentation_smooth=true;result.presentation_smooth=switch(value,"[Matrox] PresentationSmooth")?;
            },
            3 if name.eq_ignore_ascii_case(b"Icon01Opaque")=>{
                if seen.icon01_opaque{return Err("INI: duplicate [Matrox] Icon01Opaque".into());}
                seen.icon01_opaque=true;result.icon01_opaque=switch(value,"[Matrox] Icon01Opaque")?;
            },
            3 if name.eq_ignore_ascii_case(b"WorldBilinear")=>{
                if seen.world_bilinear{return Err("INI: duplicate [Matrox] WorldBilinear".into());}
                seen.world_bilinear=true;result.world_bilinear=switch(value,"[Matrox] WorldBilinear")?;
            },
            4 if name.eq_ignore_ascii_case(b"UnlimitedFuel")=>{
                if seen.unlimited_fuel{return Err("INI: duplicate [Cheats] UnlimitedFuel".into());}
                seen.unlimited_fuel=true;
                result.unlimited_fuel=switch(value,"[Cheats] UnlimitedFuel")?;
            },
            4 if name.eq_ignore_ascii_case(b"ALIAH")=>{
                if seen.aliah{return Err("INI: duplicate [Cheats] ALIAH".into());}
                seen.aliah=true;result.aliah=switch(value,"[Cheats] ALIAH")?;
            },
            4 if name.eq_ignore_ascii_case(b"FATAL")=>{
                if seen.fatal{return Err("INI: duplicate [Cheats] FATAL".into());}
                seen.fatal=true;result.fatal=switch(value,"[Cheats] FATAL")?;
            },
            5 if name.eq_ignore_ascii_case(b"Log")=>{
                if seen.log{return Err("INI: duplicate [Debug] Log".into());}
                seen.log=true;result.log=switch(value,"[Debug] Log")?;
            },
            6 if name.eq_ignore_ascii_case(b"NativeGamepadProbe")=>{
                if seen.native_gamepad_probe{return Err("INI: duplicate [Input] NativeGamepadProbe".into());}
                seen.native_gamepad_probe=true;
                result.native_gamepad_probe=switch(value,"[Input] NativeGamepadProbe")?;
            },
            7 if name.eq_ignore_ascii_case(b"Enhanced3DFXAtmosphere")=>{
                if seen.legacy_atmosphere.is_some(){return Err("INI: duplicate legacy [Features] Enhanced3DFXAtmosphere".into());}
                seen.legacy_atmosphere=Some(switch(value,"[Features] Enhanced3DFXAtmosphere")?);
            },
            8 if name.eq_ignore_ascii_case(b"EnhancedAtmosphere")=>{
                if seen.enhanced_3dfx_atmosphere{return Err("INI: duplicate [3DFX] EnhancedAtmosphere".into());}
                seen.enhanced_3dfx_atmosphere=true;
                result.enhanced_3dfx_atmosphere=switch(value,"[3DFX] EnhancedAtmosphere")?;
            },
            8 if name.eq_ignore_ascii_case(b"DynamicShadows")=>{
                if seen.dynamic_shadows_3dfx{return Err("INI: duplicate [3DFX] DynamicShadows".into());}
                seen.dynamic_shadows_3dfx=true;
                result.dynamic_shadows_3dfx=switch(value,"[3DFX] DynamicShadows")?;
            },
            8 if name.eq_ignore_ascii_case(b"VSync")=>{
                if seen.vsync_3dfx{return Err("INI: duplicate [3DFX] VSync".into());}
                seen.vsync_3dfx=true;
                result.vsync_3dfx=switch(value,"[3DFX] VSync")?;
            },
            _=>{},
        }
    }
    result.fps_limit=seen.graphics_fps.or(seen.legacy_value)
        .filter(|fps|(1..=MAX_FPS).contains(fps)).unwrap_or(DEFAULT_FPS);
    if !seen.enhanced_3dfx_atmosphere {
        result.enhanced_3dfx_atmosphere=seen.legacy_atmosphere.unwrap_or(false);
    }
    Ok((result,seen))
}
pub fn read_settings(path:&Path)->Result<GameSettings,String>{
    match read_bytes(path)?{
        Some(bytes)=>Ok(parse(&bytes)?.0),
        None=>Ok(GameSettings::default()),
    }
}
fn append(out:&mut Vec<u8>,line:&[u8]){
    if !out.is_empty()&&!out.ends_with(b"\n"){out.extend_from_slice(b"\r\n");}
    out.extend_from_slice(line);out.extend_from_slice(b"\r\n");
}
// Replace a final token without changing the whitespace or line ending.
fn replace_tail(out:&mut Vec<u8>,line:&[u8],old:&[u8],new:&[u8]){
    let end=line.trim_ascii_end().len();
    out.extend_from_slice(&line[..end-old.len()]);
    out.extend_from_slice(new);
    out.extend_from_slice(&line[end..]);
}
fn append_atmosphere(out:&mut Vec<u8>,enabled:bool){
    append(out,b"; Selective distant fog and horizon enhancement; 0=original, 1=enabled");
    append(out,if enabled{b"EnhancedAtmosphere=1"}else{b"EnhancedAtmosphere=0"});
}
fn append_shadows(out:&mut Vec<u8>){
    append(out,b"; Softer projected shadows on supported 3DFX editions; 0=original, 1=on (default)");
    append(out,b"DynamicShadows=1");
}
fn append_vsync(out:&mut Vec<u8>){
    append(out,b"; Vertical synchronization (3DFX only); 0=off, 1=on (default)");
    append(out,b"VSync=1");
}
/// Create missing defaults and migrate the former [scorch] FPSLimit to
/// [Graphics], preserving supported limits, player comments, unrelated
/// sections, and arbitrary legacy non-UTF8 bytes. Called only in verified
/// normal launch / install. A read-only --verify never calls this function.
pub fn ensure_defaults(path:&Path,matrox:bool)->Result<(),String>{
    let existing=read_bytes(path)?;
    let original=existing.as_deref().unwrap_or(crate::layout::INI_EXAMPLE.as_bytes());
    let (before,seen)=parse(original)?;
    let add_fps=seen.graphics_fps.is_none();
    let normalize_fps=seen.graphics_fps.is_some_and(|fps|fps!=before.fps_limit);
    let add_show_fps=!seen.show_fps;
    let add_atmosphere=!seen.enhanced_3dfx_atmosphere;
    let add_vsync=!seen.vsync_3dfx;
    let add_shadows=!seen.dynamic_shadows_3dfx;
    let add_dither=matrox&&!seen.dither;
    let add_rgb888=matrox&&!seen.rgb888_lighting;
    let add_smooth=matrox&&!seen.presentation_smooth;
    let add_renderer=matrox&&!seen.renderer;
    let add_icon01_opaque=matrox&&!seen.icon01_opaque;
    let add_world_bilinear=matrox&&!seen.world_bilinear;
    let add_fuel=!seen.unlimited_fuel;
    let add_aliah=!seen.aliah;
    let add_fatal=!seen.fatal;
    let add_log=!seen.log;
    let add_descriptions=!original.windows(OPTION_HELP_MARKER.len())
        .any(|slice|slice==OPTION_HELP_MARKER);
    let fpsline=format!("FPSLimit={}",before.fps_limit);
    let mut out=Vec::with_capacity(original.len()+OPTION_HELP.len()+160);
    if add_descriptions {out.extend_from_slice(OPTION_HELP);}
    let mut current=0u8;
    let mut did_fps=false;
    let mut did_show_fps=false;
    let mut did_atmosphere=false;
    let mut did_vsync=false;
    let mut did_shadows=false;
    let mut did_dither=false;
    let mut did_rgb888=false;
    let mut did_smooth=false;
    let mut did_renderer=false;
    let mut did_icon01_opaque=false;
    let mut did_world_bilinear=false;
    let mut did_fuel=false;
    let mut did_aliah=false;
    let mut did_fatal=false;
    let mut did_log=false;
    let mut finish=|old:u8,out:&mut Vec<u8>|{
        if old==1&&add_fps&&!did_fps{append(out,fpsline.as_bytes());did_fps=true;}
        if old==1&&add_show_fps&&!did_show_fps{
            append(out,b"; Display measured FPS in the 4:3 image; 0=off, 1=on");
            append(out,b"ShowFPS=0");did_show_fps=true;
        }
        if old==8&&add_atmosphere&&!did_atmosphere{
            append_atmosphere(out,before.enhanced_3dfx_atmosphere);did_atmosphere=true;
        }
        if old==8&&add_vsync&&!did_vsync{append_vsync(out);did_vsync=true;}
        if old==8&&add_shadows&&!did_shadows{append_shadows(out);did_shadows=true;}
        if old==3&&add_dither&&!did_dither{append(out,b"Dither=0");did_dither=true;}
        if old==3&&add_rgb888&&!did_rgb888{append(out,b"; Experimental RGB888 /256 lighting; 0=legacy, 1=experimental");append(out,b"RGB888Lighting=0");did_rgb888=true;}
        if old==3&&add_renderer&&!did_renderer{append(out,b"; Experimental GPU presentation: software (default), auto, vulkan; GDI fallback");append(out,b"Renderer=software");did_renderer=true;}
        if old==3&&add_smooth&&!did_smooth{append(out,b"; Smooth final image enlargement (GDI HALFTONE); 0=legacy, 1=experimental");append(out,b"PresentationSmooth=0");did_smooth=true;}
        if old==3&&add_icon01_opaque&&!did_icon01_opaque{
            append(out,b"; Original Matrox title atlas icon01 only; experimental, default off");
            append(out,b"Icon01Opaque=0");did_icon01_opaque=true;
        }
        if old==3&&add_world_bilinear&&!did_world_bilinear{
            append(out,b"; Smooth opaque 3D textures only; original Mystique uses nearest (0)");
            append(out,b"WorldBilinear=0");did_world_bilinear=true;
        }
        if old==4&&add_fuel&&!did_fuel{append(out,b"UnlimitedFuel=0");did_fuel=true;}
        if old==4&&add_aliah&&!did_aliah{append(out,b"ALIAH=0");did_aliah=true;}
        if old==4&&add_fatal&&!did_fatal{append(out,b"FATAL=0");did_fatal=true;}
        if old==5&&add_log&&!did_log{
            append(out,b"; 0 = no renderer log (default); 1 = per-session renderer log next to EXE");
            append(out,b"Log=0");did_log=true;
        }
    };
    for line in original.split_inclusive(|b|*b==b'\n'){
        let trimmed=line.trim_ascii();
        if trimmed.starts_with(b"[")&&trimmed.ends_with(b"]"){
            finish(current,&mut out);
            current=section(trimmed);
        }
        // Change just the old generated help and the unsupported numeric value.
        // Keep key spelling, surrounding whitespace, line endings and player notes.
        if trimmed==OLD_FPS_HELP||trimmed==OLD_FPS_COMMENT{
            replace_tail(&mut out,line,trimmed,FPS_HELP);
            continue;
        }
        if current==1&&normalize_fps{
            if let Some((name,value))=key(trimmed){
                if name.eq_ignore_ascii_case(b"FPSLimit"){
                    replace_tail(&mut out,line,value,before.fps_limit.to_string().as_bytes());
                    continue;
                }
            }
        }
        // Remove only the obsolete FPSLimit assignment from [scorch].
        // All other native or historical [scorch] settings remain intact.
        if current==2 && key(trimmed).is_some_and(|(name,_)|name.eq_ignore_ascii_case(b"FPSLimit")){
            continue;
        }
        // Migrate only the former atmosphere assignment and its exact generated
        // help strings, not any unrelated [Features] keys or player comments.
        if current==7 && key(trimmed).is_some_and(|(name,_)|name.eq_ignore_ascii_case(b"Enhanced3DFXAtmosphere")){
            continue;
        }
        if seen.legacy_atmosphere.is_some(){
            if trimmed==b"; [Features] Enhanced3DFXAtmosphere: 0=original (default), 1=softer distant fog and horizon (3DFX only)" {
                append(&mut out,b"; [3DFX] EnhancedAtmosphere: 0=original (default), 1=selective distant fog and horizon");
                continue;
            }
            if current==7 && trimmed==b"; Experimental 3DFX-only distant fog and horizon enhancement; 0=original, 1=enabled" {
                continue;
            }
        }
        out.extend_from_slice(line);
    }
    finish(current,&mut out);
    if !seen.graphics{append(&mut out,b"[Graphics]");}
    if add_fps&&!did_fps{append(&mut out,fpsline.as_bytes());}
    if add_show_fps&&!did_show_fps{
        append(&mut out,b"; Display measured FPS in the 4:3 image; 0=off, 1=on");
        append(&mut out,b"ShowFPS=0");
    }
    if !seen.three_dfx{append(&mut out,b"[3DFX]");}
    if add_atmosphere&&!did_atmosphere{append_atmosphere(&mut out,before.enhanced_3dfx_atmosphere);}
    if add_vsync&&!did_vsync{append_vsync(&mut out);}
    if add_shadows&&!did_shadows{append_shadows(&mut out);}
    if matrox&&!seen.matrox{append(&mut out,b"[matrox]");}
    if add_dither&&!did_dither{append(&mut out,b"Dither=0");}
    if add_rgb888&&!did_rgb888{append(&mut out,b"; Experimental RGB888 /256 lighting; 0=legacy, 1=experimental");append(&mut out,b"RGB888Lighting=0");}
    if add_renderer&&!did_renderer{append(&mut out,b"; Experimental GPU presentation: software (default), auto, vulkan; GDI fallback");append(&mut out,b"Renderer=software");}
    if add_smooth&&!did_smooth{append(&mut out,b"; Smooth final image enlargement (GDI HALFTONE); 0=legacy, 1=experimental");append(&mut out,b"PresentationSmooth=0");}
    if add_icon01_opaque&&!did_icon01_opaque{
        append(&mut out,b"; Original Matrox title atlas icon01 only; experimental, default off");
        append(&mut out,b"Icon01Opaque=0");
    }
    if add_world_bilinear&&!did_world_bilinear{
        append(&mut out,b"; Smooth opaque 3D textures only; original Mystique uses nearest (0)");
        append(&mut out,b"WorldBilinear=0");
    }
    if !seen.cheats{append(&mut out,b"[Cheats]");}
    if add_fuel&&!did_fuel{append(&mut out,b"UnlimitedFuel=0");}
    if add_aliah&&!did_aliah{append(&mut out,b"ALIAH=0");}
    if add_fatal&&!did_fatal{append(&mut out,b"FATAL=0");}
    if !seen.debug{append(&mut out,b"[Debug]");}
    if add_log&&!did_log{
        append(&mut out,b"; 0 = no renderer log (default); 1 = per-session renderer log next to EXE");
        append(&mut out,b"Log=0");
    }
    if existing.as_deref()==Some(out.as_slice()){return Ok(());}
    if out.len()>MAX_INI_SIZE{return Err("INI migration exceeds 256 KiB".into());}
    if parse(&out)?.0!=before{return Err("INI migration unexpectedly changed a user setting".into());}
    let temporary=path.with_file_name(format!(".scorchedplanetfix-ini-{}-{}.tmp",
        std::process::id(),
        std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)
            .map_err(|e|e.to_string())?.as_nanos()));
    let result=(||->Result<(),String>{
        let mut output=OpenOptions::new().write(true).create_new(true).open(&temporary)
            .map_err(|e|format!("Cannot stage new INI: {e}"))?;
        output.write_all(&out).map_err(|e|e.to_string())?;
        output.sync_all().map_err(|e|e.to_string())?;
        if existing.is_some(){
            output.set_permissions(fs::metadata(path).map_err(|e|e.to_string())?.permissions())
                .map_err(|e|e.to_string())?;
        }
        drop(output);
        fs::rename(&temporary,path).map_err(|e|format!("Cannot update root INI: {e}"))
    })();
    if result.is_err(){let _=fs::remove_file(&temporary);}
    result
}
/// Do not fake a working cheat: the existing published game cheats do not
/// establish an unlimited-fuel memory or executable patch. Fail explicitly
/// instead of silently launching with an ineffective option.
pub fn reject_unimplemented_cheats(path:&Path)->Result<(),String>{
    let configured=read_settings(path)?;
    if configured.unlimited_fuel {
        return Err("[Cheats] UnlimitedFuel=1 is not yet supported: no verified fuel consumption patch is available for this game executable. Keep UnlimitedFuel=0 until the cheat is implemented.".into());
    }
    // ALIAH and FATAL are established in-game keyboard codes, but there is
    // no authenticated automated key-injection path for either retail or
    // Matrox yet. Never silently pretend the INI toggle activated the cheat.
    if configured.aliah || configured.fatal {
        let codes=match (configured.aliah,configured.fatal){
            (true,true)=>"ALIAH and FATAL",
            (true,false)=>"ALIAH",
            (false,true)=>"FATAL",
            (false,false)=>unreachable!(),
        };
        return Err(format!(
            "[Cheats] {codes}=1 requests automatic cheat activation, which is not implemented yet. Enter the codes manually during gameplay (invulnerability may require ALLAH instead of ALIAH depending on the game build), or set these INI options back to 0."));
    }
    Ok(())
}
#[cfg(test)]
mod tests{
    use super::*;
    fn fixture()->std::path::PathBuf{
        let p=std::env::temp_dir().join(format!("scorched-settings-{}-{}",
            std::process::id(),
            std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
        fs::create_dir_all(&p).unwrap();p
    }
    #[test]
    fn graphics_fps_and_matrox_dither_and_cheat_are_separate(){
        let data=b"[Graphics]\nFPSLimit=120\n[matrox]\nDither=1\n[Cheats]\nUnlimitedFuel=1\nALIAH=1\nFATAL=1\n";
        assert_eq!(parse(data).unwrap().0,GameSettings{
            fps_limit:60,show_fps:false,enhanced_3dfx_atmosphere:false,vsync_3dfx:true,dynamic_shadows_3dfx:true,dither:true,icon01_opaque:false,world_bilinear:false,rgb888_lighting:false,presentation_smooth:false,renderer:MatroxRenderer::Software,unlimited_fuel:true,aliah:true,fatal:true,log:false,native_gamepad_probe:false});
        assert_eq!(parse(b"[Graphics]\nFPSLimit=0\n").unwrap().0.fps_limit,60);
        assert!(parse(b"[Graphics]\nShowFPS=1\n").unwrap().0.show_fps);
        assert!(!parse(b"[Graphics]\nShowFPS=0\n").unwrap().0.show_fps);
        assert!(parse(b"[Graphics]\nShowFPS=2\n").is_err());
        assert!(parse(b"[Graphics]\nShowFPS=1\nshowfps=0\n").is_err());
        assert!(!parse(b"[3DFX]\nShowFPS=1\n").unwrap().0.show_fps);
        assert!(parse(b"[Graphics]\nFPSLimit=-1").is_err());
        assert!(parse(b"[Graphics]\nFPSLimit=241").is_err());
        assert!(parse(b"[Graphics]\nFPSLimit=60\nfpslimit=30").is_err());
        assert!(parse(b"[Matrox]\nRenderer=invalid").is_err());
        assert!(parse(b"[Matrox]\nRenderer=auto\nrenderer=vulkan").is_err());
        assert_eq!(parse(b"[Matrox]\nRenderer=Vulkan").unwrap().0.renderer,MatroxRenderer::Vulkan);
        assert_eq!(parse(b"[Matrox]\nRenderer=auto").unwrap().0.renderer,MatroxRenderer::Auto);
        assert_eq!(parse(b"").unwrap().0.renderer,MatroxRenderer::Software);
        assert!(parse(b"[Matrox]\nPresentationSmooth=2").is_err());
        assert!(parse(b"[Matrox]\nPresentationSmooth=1\npresentationsmooth=0").is_err());
        assert!(parse(b"[Matrox]\nPresentationSmooth=1").unwrap().0.presentation_smooth);
        assert!(!parse(b"").unwrap().0.presentation_smooth);
        assert!(parse(b"[Matrox]\nRGB888Lighting=2").is_err());
        assert!(parse(b"[Matrox]\nRGB888Lighting=1\nrgb888lighting=0").is_err());
        let experimental=parse(b"[Matrox]\nRGB888Lighting=1\nDither=0").unwrap().0;
        assert!(experimental.rgb888_lighting && !experimental.dither);
        assert!(!parse(b"").unwrap().0.rgb888_lighting);
        assert!(parse(b"[Matrox]\nWorldBilinear=2").is_err());
        assert!(parse(b"[Matrox]\nWorldBilinear=1\nworldbilinear=0").is_err());
        assert!(parse(b"[Matrox]\nWorldBilinear=1").unwrap().0.world_bilinear);
        assert!(!parse(b"[Matrox]\nWorldBilinear=0").unwrap().0.world_bilinear);
        assert!(parse(b"[Matrox]\nIcon01Opaque=2").is_err());
        assert!(parse(b"[Matrox]\nIcon01Opaque=1\nicon01opaque=0").is_err());
        assert!(parse(b"[Matrox]\nIcon01Opaque=1").unwrap().0.icon01_opaque);
        assert!(!parse(b"[Matrox]\nIcon01Opaque=0").unwrap().0.icon01_opaque);
        assert!(parse(b"[Cheats]\nUnlimitedFuel=2").is_err());
        assert!(parse(b"[Cheats]\nUnlimitedFuel=1\nUnlimitedFuel=0").is_err());
        assert!(parse(b"[Cheats]\nALIAH=2").is_err());
        assert!(parse(b"[Cheats]\nFATAL=YES").is_err());
        assert!(parse(b"[Cheats]\naliah=0\nALIAH=1").is_err());
        assert!(parse(b"[Cheats]\nFATAL=0\nfatal=1").is_err());
        assert_eq!(parse(b"[Debug]\nLog=1").unwrap().0.log,true);
        assert!(!parse(b"").unwrap().0.log);
        assert!(parse(b"[Debug]\nLog=2").is_err());
        assert!(parse(b"[Debug]\nLog=0\nlog=1").is_err());
    }
    #[test]
    fn dynamic_shadows_3dfx_defaults_and_migration(){
        assert!(parse(b"").unwrap().0.dynamic_shadows_3dfx);
        assert!(parse(b"[3DFX]\nDynamicShadows=1").unwrap().0.dynamic_shadows_3dfx);
        assert!(!parse(b"[3dfx]\ndynamicshadows=0").unwrap().0.dynamic_shadows_3dfx);
        assert!(parse(b"[Graphics]\nDynamicShadows=0\n[Matrox]\nDynamicShadows=0").unwrap().0.dynamic_shadows_3dfx);
        assert!(parse(b"[3DFX]\nDynamicShadows=2").is_err());
        assert!(parse(b"[3DFX]\nDynamicShadows=1\ndynamicshadows=0").is_err());
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        for matrox in [false,true]{
            for (original,expected) in [
                ("[Graphics]\nFPSLimit=45\n[Other]\nUserKey=preserve\n",true),
                ("[Graphics]\nFPSLimit=45\n[3DFX]\nEnhancedAtmosphere=1\n[Other]\nUserKey=preserve\n",true),
                ("[Graphics]\nFPSLimit=45\n[3DFX]\nDynamicShadows=0\n[Other]\nUserKey=preserve\n",false),
            ]{
                fs::write(&ini,original).unwrap();
                let before=read_settings(&ini).unwrap();
                ensure_defaults(&ini,matrox).unwrap();
                let content=fs::read_to_string(&ini).unwrap();
                assert_eq!(content.lines().filter(|l|l.starts_with("DynamicShadows=")).count(),1);
                assert!(content.contains("UserKey=preserve"));
                assert_eq!(read_settings(&ini).unwrap(),before);
                assert_eq!(before.dynamic_shadows_3dfx,expected);
                ensure_defaults(&ini,matrox).unwrap();
                assert_eq!(fs::read_to_string(&ini).unwrap(),content);
            }
        }
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn vsync_3dfx_defaults_and_migration(){
        assert!(parse(b"").unwrap().0.vsync_3dfx);
        assert!(parse(b"[3DFX]\nVSync=1").unwrap().0.vsync_3dfx);
        assert!(!parse(b"[3dfx]\nvsync=0").unwrap().0.vsync_3dfx);
        assert!(parse(b"[Graphics]\nVSync=0\n[Matrox]\nVSync=0").unwrap().0.vsync_3dfx);
        assert!(parse(b"[3DFX]\nVSync=2").is_err());
        assert!(parse(b"[3DFX]\nVSync=1\nvsync=0").is_err());
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        for matrox in [false,true]{
            for (original,expected) in [
                ("[Graphics]\nFPSLimit=45\n[Other]\nUserKey=preserve\n",true),
                ("[Graphics]\nFPSLimit=45\n[3DFX]\nEnhancedAtmosphere=1\n[Other]\nUserKey=preserve\n",true),
                ("[Graphics]\nFPSLimit=45\n[3DFX]\nVSync=0\n[Other]\nUserKey=preserve\n",false),
            ]{
                fs::write(&ini,original).unwrap();
                let before=read_settings(&ini).unwrap();
                ensure_defaults(&ini,matrox).unwrap();
                let content=fs::read_to_string(&ini).unwrap();
                assert_eq!(content.lines().filter(|l|l.starts_with("VSync=")).count(),1);
                assert!(content.contains("UserKey=preserve"));
                assert_eq!(read_settings(&ini).unwrap(),before);
                assert_eq!(before.vsync_3dfx,expected);
                ensure_defaults(&ini,matrox).unwrap();
                assert_eq!(fs::read_to_string(&ini).unwrap(),content);
            }
        }
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn optional_atmosphere_defaults_and_migration(){
        assert!(!parse(b"").unwrap().0.enhanced_3dfx_atmosphere);
        assert!(parse(b"[3dfx]\nenhancedatmosphere=1").unwrap().0.enhanced_3dfx_atmosphere);
        assert!(parse(b"[features]\nenhanced3dfxatmosphere=1").unwrap().0.enhanced_3dfx_atmosphere);
        assert!(!parse(b"[Matrox]\nEnhancedAtmosphere=1").unwrap().0.enhanced_3dfx_atmosphere);
        assert!(parse(b"[3DFX]\nEnhancedAtmosphere=2").is_err());
        assert!(parse(b"[3DFX]\nEnhancedAtmosphere=1\nEnhancedAtmosphere=0").is_err());
        assert!(!parse(b"[3DFX]\nEnhancedAtmosphere=0\n[Features]\nEnhanced3DFXAtmosphere=1").unwrap().0.enhanced_3dfx_atmosphere);
        assert!(parse(b"[Features]\nEnhanced3DFXAtmosphere=2").is_err());
        assert!(parse(b"[Features]\nEnhanced3DFXAtmosphere=1\nEnhanced3DFXAtmosphere=0").is_err());
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        for matrox in [false,true]{
            for (original,expected) in [
                ("[Graphics]\nFPSLimit=45\n[Features]\nUserKey=preserve\n",false),
                ("[Graphics]\nFPSLimit=45\n[Features]\nUserKey=preserve\nEnhanced3DFXAtmosphere=1\n",true),
                ("[Graphics]\nFPSLimit=45\n[Features]\nUserKey=preserve\nEnhanced3DFXAtmosphere=0\n",false),
                ("[Graphics]\nFPSLimit=45\n[Features]\nUserKey=preserve\nEnhanced3DFXAtmosphere=1\n[3DFX]\nEnhancedAtmosphere=0\n",false),
            ]{
                fs::write(&ini,original).unwrap();
                ensure_defaults(&ini,matrox).unwrap();
                let content=fs::read_to_string(&ini).unwrap();
                assert_eq!(content.lines().filter(|l| l.trim()=="[3DFX]").count(),1);
                assert_eq!(content.lines().filter(|l| l.starts_with("EnhancedAtmosphere=")).count(),1);
                assert!(!content.contains("Enhanced3DFXAtmosphere="));
                assert!(content.contains("UserKey=preserve"));
                assert_eq!(read_settings(&ini).unwrap().enhanced_3dfx_atmosphere,expected);
                assert_eq!(read_settings(&ini).unwrap().fps_limit,45);
                ensure_defaults(&ini,matrox).unwrap();
                assert_eq!(fs::read_to_string(&ini).unwrap(),content);
            }
        }
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn fps_overlay_migration_preserves_enabled_value_and_limit(){
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        for matrox in [false,true]{
            for (original,show) in [
                ("[Graphics]\nFPSLimit=45\n",false),
                ("[Graphics]\nFPSLimit=45\nShowFPS=1\n",true),
            ]{
                fs::write(&ini,original).unwrap();
                ensure_defaults(&ini,matrox).unwrap();
                let content=fs::read_to_string(&ini).unwrap();
                assert_eq!(content.lines().filter(|l|l.starts_with("ShowFPS=")).count(),1);
                let settings=read_settings(&ini).unwrap();
                assert_eq!(settings.show_fps,show);
                assert_eq!(settings.fps_limit,45);
                ensure_defaults(&ini,matrox).unwrap();
                assert_eq!(fs::read_to_string(&ini).unwrap(),content);
            }
        }
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn fps_limits_cover_both_ini_sections_and_all_legacy_values(){
        assert_eq!(parse(b"").unwrap().0.fps_limit,60);
        for section in ["Graphics","scorch"]{
            for requested in 0u32..=240{
                let ini=format!("[{section}]\nFPSLimit={requested}\n");
                let expected=if (1..=60).contains(&requested){requested}else{60};
                assert_eq!(parse(ini.as_bytes()).unwrap().0.fps_limit,expected,"{ini}");
            }
            for bad in ["","-1","12.5","unlimited","241","4294967296","60\nfpslimit=0"]{
                let ini=format!("[{section}]\nFPSLimit={bad}\n");
                assert!(parse(ini.as_bytes()).is_err(),"{ini}");
            }
        }
        let ini=b"[scorch]\nFPSLimit=30\n[Graphics]\nFPSLimit=0\n";
        assert_eq!(parse(ini).unwrap().0.fps_limit,60);
    }
    #[test]
    fn complete_ini_only_upgrades_unsupported_limits_and_old_fps_help(){
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        let help=std::str::from_utf8(FPS_HELP).unwrap();
        let template=crate::layout::INI_EXAMPLE;
        assert!(template.contains(help));
        for matrox in [false,true]{
            for (requested,stored) in [("0","60"),("1","1"),("048","048"),("60","60"),
                                       ("61","60"),("120","60"),("240","60")]{
                let with_limit=|limit:&str|template.replace("FPSLimit=60",
                    &format!("  fpsLimit =  {limit}\t\n; Keep FPSLimit=120 in this comment"));
                let expected=with_limit(stored);
                for comment in [help.as_bytes(),OLD_FPS_HELP,OLD_FPS_COMMENT]{
                    let original=with_limit(requested).replace(help,std::str::from_utf8(comment).unwrap());
                    fs::write(&ini,&original).unwrap();
                    assert_eq!(read_settings(&ini).unwrap().fps_limit,stored.parse::<u32>().unwrap());
                    assert_eq!(fs::read_to_string(&ini).unwrap(),original);
                    ensure_defaults(&ini,matrox).unwrap();
                    assert_eq!(fs::read_to_string(&ini).unwrap(),expected);
                    ensure_defaults(&ini,matrox).unwrap();
                    assert_eq!(fs::read_to_string(&ini).unwrap(),expected);
                }
            }
        }
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn legacy_fps_migrates_without_losing_player_values(){
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        let original=b"[scorch]\r\nlanguage=2\r\nFPSLimit=75\r\n[Other]\r\nnotes=\xff\r\n[Matrox]\r\nDither=1\r\n";
        fs::write(&ini,original).unwrap();
        ensure_defaults(&ini,true).unwrap();
        let out=fs::read(&ini).unwrap();
        assert!(out.windows(b"notes=\xff".len()).any(|v|v==b"notes=\xff"));
        assert!(out.windows(b"[Graphics]".len()).any(|v|v==b"[Graphics]"));
        assert!(out.windows(b"FPSLimit=60".len()).any(|v|v==b"FPSLimit=60"));
        assert!(out.windows(b"UnlimitedFuel=0".len()).any(|v|v==b"UnlimitedFuel=0"));
        assert!(out.windows(b"ALIAH=0".len()).any(|v|v==b"ALIAH=0"));
        assert!(out.windows(b"FATAL=0".len()).any(|v|v==b"FATAL=0"));
        assert!(out.windows(b"Icon01Opaque=0".len()).any(|v|v==b"Icon01Opaque=0"));
        assert!(out.windows(b"WorldBilinear=0".len()).any(|v|v==b"WorldBilinear=0"));
        assert!(out.windows(b"RGB888Lighting=0".len()).any(|v|v==b"RGB888Lighting=0"));
        assert!(out.windows(b"PresentationSmooth=0".len()).any(|v|v==b"PresentationSmooth=0"));
        assert!(out.windows(b"[Debug]".len()).any(|v|v==b"[Debug]"));
        assert!(out.windows(b"Log=0".len()).any(|v|v==b"Log=0"));
        assert_eq!(out.windows(b"FPSLimit=".len()).filter(|s|*s==b"FPSLimit=").count(),1);
        assert_eq!(read_settings(&ini).unwrap(),GameSettings{fps_limit:60,show_fps:false,enhanced_3dfx_atmosphere:false,vsync_3dfx:true,dynamic_shadows_3dfx:true,dither:true,icon01_opaque:false,world_bilinear:false,rgb888_lighting:false,presentation_smooth:false,renderer:MatroxRenderer::Software,unlimited_fuel:false,aliah:false,fatal:false,log:false,native_gamepad_probe:false});
        ensure_defaults(&ini,true).unwrap();
        assert_eq!(fs::read(&ini).unwrap(),out);
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn new_ini_has_graphics_matrox_and_disabled_cheat(){
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        ensure_defaults(&ini,true).unwrap();
        let s=fs::read_to_string(&ini).unwrap();
        assert!(s.contains("[Graphics]\r\n"));
        assert!(s.contains("FPSLimit=60"));
        assert!(s.contains("ShowFPS=0"));
        assert!(s.contains("[3DFX]\r\n"));
        assert!(s.contains("EnhancedAtmosphere=0"));
        assert!(s.contains("VSync=1"));
        assert!(s.contains("DynamicShadows=1"));
        assert!(s.contains("[Matrox]\r\n"));
        assert!(s.contains("Dither=0"));
        assert!(s.contains("RGB888Lighting=0"));
        assert!(s.contains("PresentationSmooth=0"));
        assert!(s.contains("Renderer=software"));
        assert!(s.contains("Icon01Opaque=0"));
        assert!(s.contains("WorldBilinear=0"));
        assert!(s.contains("[Cheats]\r\n"));
        assert!(s.contains("UnlimitedFuel=0"));
        assert!(s.contains("ALIAH=0"));
        assert!(s.contains("FATAL=0"));
        assert!(s.contains("[Debug]\r\n"));
        assert!(s.contains("Log=0"));
        assert!(s.contains("; ScorchedPlanetFix option descriptions"));
        assert!(!s.contains("[scorch]"));
        fs::write(&ini,b"[Graphics]\nFPSLimit=30\n[Cheats]\nUnlimitedFuel=1\n").unwrap();
        assert!(reject_unimplemented_cheats(&ini).unwrap_err().contains("not yet supported"));
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn existing_cheats_and_unrelated_ini_keys_are_preserved() {
        let p=fixture();
        let ini=p.join("ScorchedPlanetFix.ini");
        fs::write(&ini,b"[Graphics]\nFPSLimit=45\n[Cheats]\nALIAH=1\nUserKey=preserve\nFATAL=0\n").unwrap();
        ensure_defaults(&ini,false).unwrap();
        let contents=fs::read_to_string(&ini).unwrap();
        assert!(contents.contains("ALIAH=1"));
        assert!(contents.contains("FATAL=0"));
        assert!(contents.contains("UserKey=preserve"));
        assert!(contents.contains("UnlimitedFuel=0"));
        assert_eq!(contents.matches("ALIAH=").count(),1);
        assert_eq!(contents.matches("FATAL=").count(),1);
        let error=reject_unimplemented_cheats(&ini).unwrap_err();
        assert!(error.contains("ALIAH"));
        fs::write(&ini,b"[Cheats]\nFATAL=1\n").unwrap();
        assert!(reject_unimplemented_cheats(&ini).unwrap_err().contains("FATAL"));
        fs::remove_dir_all(p).unwrap();
    }
    #[test]
    fn user_debug_log_is_preserved_and_missing_debug_defaults_off(){
        let dir=fixture();let ini=dir.join("ScorchedPlanetFix.ini");
        fs::write(&ini,b"[Debug]\r\nLog=1\r\n[Graphics]\r\nFPSLimit=30\r\n").unwrap();
        ensure_defaults(&ini,true).unwrap();
        assert!(read_settings(&ini).unwrap().log);
        assert_eq!(fs::read_to_string(&ini).unwrap().lines()
            .filter(|line|line.trim_start().starts_with("Log=")).count(),1);
        let before=fs::read(&ini).unwrap();
        ensure_defaults(&ini,true).unwrap();
        assert_eq!(fs::read(&ini).unwrap(),before);
        fs::write(&ini,b"[Graphics]\r\nFPSLimit=60\r\n").unwrap();
        ensure_defaults(&ini,false).unwrap();
        assert!(!read_settings(&ini).unwrap().log);
        let description=fs::read_to_string(&ini).unwrap();
        assert!(description.contains("[Debug]\r\n"));
        assert!(description.contains("; ScorchedPlanetFix option descriptions"));
        ensure_defaults(&ini,false).unwrap();
        assert_eq!(fs::read_to_string(&ini).unwrap(),description);
        fs::remove_dir_all(dir).unwrap();
    }
    #[test]
    fn modern_graphics_overrides_and_removes_legacy_value(){
        let p=fixture();let ini=p.join("ScorchedPlanetFix.ini");
        fs::write(&ini,b"[Graphics]\nFPSLimit=30\n[scorch]\nFPSLimit=120\n[Cheats]\nUnlimitedFuel=0\n").unwrap();
        ensure_defaults(&ini,false).unwrap();
        assert_eq!(read_settings(&ini).unwrap().fps_limit,30);
        assert_eq!(fs::read_to_string(&ini).unwrap().matches("FPSLimit=").count(),1);
        fs::remove_dir_all(p).unwrap();
    }
}

#[cfg(test)]
mod native_probe_tests{
    use super::*;
    #[test] fn probe_is_opt_in_and_strict(){
        assert!(!parse(b"").unwrap().0.native_gamepad_probe);
        assert!(parse(b"[Input]\nNativeGamepadProbe=1\n").unwrap().0.native_gamepad_probe);
        assert!(parse(b"[Input]\nNativeGamepadProbe=2\n").is_err());
        assert!(parse(b"[Input]\nNativeGamepadProbe=1\nNativeGamepadProbe=0\n").is_err());
    }
}
