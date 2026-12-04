// SPDX-License-Identifier: GPL-3.0-or-later
//! Optional, versioned SDL3 runtime provisioned after verified game audit.
//! Never load the x86 DLL in the x64 launcher. No user files are replaced.
use sha2::{Digest,Sha256};
use std::fs::{self,OpenOptions};
use std::io::{Read,Write};
use std::os::windows::fs::{MetadataExt,OpenOptionsExt};
use std::path::{Path,PathBuf};

#[cfg(sdl3_embedded)]
const DLL:&[u8]=include_bytes!(env!("SCORCHED_SDL3_DLL_PATH"));
#[cfg(not(sdl3_embedded))]
const DLL:&[u8]=&[];
const LICENSE:&[u8]=include_bytes!("../third_party/SDL3-LICENSE.txt");
const VERSION:&str="3.4.18";
const REPARSE:u32=0x400;

fn digest(bytes:&[u8])->String{format!("{:x}",Sha256::digest(bytes))}
fn pe32_dll(bytes:&[u8])->bool{
    if !(512..=16*1024*1024).contains(&bytes.len())||&bytes[..2]!=b"MZ"{return false;}
    let p=u32::from_le_bytes(bytes[0x3c..0x40].try_into().unwrap()) as usize;
    if p<0x40||p.checked_add(26).is_none_or(|end|end>bytes.len())||&bytes[p..p+4]!=b"PE\0\0"{return false;}
    u16::from_le_bytes(bytes[p+4..p+6].try_into().unwrap())==0x14c
        &&u16::from_le_bytes(bytes[p+22..p+24].try_into().unwrap())&0x2000!=0
        &&u16::from_le_bytes(bytes[p+24..p+26].try_into().unwrap())==0x10b
}
fn directory(path:&Path)->Result<(),String>{
    let m=fs::symlink_metadata(path).map_err(|e|format!("Cannot inspect {}: {e}",path.display()))?;
    if !m.is_dir()||m.file_type().is_symlink()||m.file_attributes()&REPARSE!=0{
        return Err(format!("Unsafe SDL3 directory {}",path.display()));
    }
    Ok(())
}
fn ensure_directory(path:&Path)->Result<(),String>{
    match fs::create_dir(path){
        Ok(())=>{},
        Err(e) if e.kind()==std::io::ErrorKind::AlreadyExists=>{},
        Err(e)=>return Err(format!("Cannot create {}: {e}",path.display())),
    }
    directory(path)
}
fn verify_exact(path:&Path,expected:&[u8])->Result<(),String>{
    let m=fs::symlink_metadata(path).map_err(|e|format!("Cannot inspect {}: {e}",path.display()))?;
    if !m.is_file()||m.file_type().is_symlink()||m.file_attributes()&REPARSE!=0||m.len()!=expected.len() as u64{
        return Err(format!("Unsafe or unexpected SDL3 file {}",path.display()));
    }
    // Read only the expected length plus one; compare bytes, not just a label.
    let f=OpenOptions::new().read(true).share_mode(1).open(path).map_err(|e|e.to_string())?;
    let mut bytes=Vec::with_capacity(expected.len());
    f.take(expected.len() as u64+1).read_to_end(&mut bytes).map_err(|e|e.to_string())?;
    if bytes!=expected{return Err(format!("SDL3 file differs from embedded bytes: {}",path.display()));}
    Ok(())
}
fn ensure_exact(path:&Path,bytes:&[u8])->Result<(),String>{
    match fs::symlink_metadata(path){
        Ok(_)=>return verify_exact(path,bytes),
        Err(e) if e.kind()==std::io::ErrorKind::NotFound=>{},
        Err(e)=>return Err(e.to_string()),
    }
    // Exclusive create: never overwrite even after a race. A partial write
    // after interruption is refused on the next launch, not silently trusted.
    let mut file=OpenOptions::new().write(true).create_new(true).share_mode(0).open(path)
        .map_err(|e|format!("Cannot create {}: {e}",path.display()))?;
    file.write_all(bytes).and_then(|_|file.sync_all()).map_err(|e|format!("Cannot write {}: {e}",path.display()))?;
    drop(file);
    verify_exact(path,bytes)
}
fn provision(root:&Path,bytes:&[u8],expected:&str)->Result<PathBuf,String>{
    if !pe32_dll(bytes)||digest(bytes)!=expected{
        return Err("Embedded SDL3 PE32/checksum validation failed".into());
    }
    if !root.is_absolute(){return Err("SDL3 root must be absolute".into());}
    let state=root.join("state");
    directory(&state)?;
    // Content-addressed directory permits future versions to coexist without
    // replacing any existing DLL or relying on current working directory.
    let folder=state.join(format!("sdl3-{VERSION}-{expected}"));
    ensure_directory(&folder)?;
    ensure_exact(&folder.join("SDL3-LICENSE.txt"),LICENSE)?;
    let dll=folder.join("SDL3.dll");
    ensure_exact(&dll,bytes)?;
    Ok(dll)
}
pub fn prepare_optional(root:&Path,mut log:impl FnMut(&str)){
    let result=option_env!("SCORCHED_SDL3_SHA256").ok_or("SDL3 is not embedded".to_string())
        .and_then(|expected|provision(root,DLL,expected));
    match result{
        Ok(path)=>log(&format!("SDL3: bundled {VERSION} x86 verified at {}; input hook not active yet",path.display())),
        Err(e)=>log(&format!("SDL3: optional runtime unavailable; keyboard/mouse unchanged: {e}")),
    }
}

#[cfg(test)]
mod tests{
    use super::*;
    fn fixture()->PathBuf{
        let p=std::env::temp_dir().join(format!("scorched-sdl3-{}-{}",std::process::id(),
            std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
        fs::create_dir(&p).unwrap();fs::create_dir(p.join("state")).unwrap();p
    }
    fn image()->Vec<u8>{
        let mut b=vec![0u8;512];b[..2].copy_from_slice(b"MZ");b[0x3c..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        b[0x80..0x84].copy_from_slice(b"PE\0\0");b[0x84..0x86].copy_from_slice(&0x14cu16.to_le_bytes());
        b[0x96..0x98].copy_from_slice(&0x2000u16.to_le_bytes());b[0x98..0x9a].copy_from_slice(&0x10bu16.to_le_bytes());b
    }
    #[test] fn exact_provision_reuse_and_conflict_preservation(){
        let root=fixture();let bytes=image();let hash=digest(&bytes);
        let path=provision(&root,&bytes,&hash).unwrap();
        assert_eq!(fs::read(&path).unwrap(),bytes);
        assert_eq!(provision(&root,&bytes,&hash).unwrap(),path);
        fs::write(&path,b"unknown existing DLL").unwrap();
        assert!(provision(&root,&bytes,&hash).is_err());
        assert_eq!(fs::read(&path).unwrap(),b"unknown existing DLL");
        fs::remove_dir_all(root).unwrap();
    }
    #[test] fn reject_wrong_arch_digest_and_missing_state(){
        let root=fixture();let mut bytes=image();
        assert!(provision(&root,&bytes,&"0".repeat(64)).is_err());
        bytes[0x84..0x86].copy_from_slice(&0x8664u16.to_le_bytes());
        assert!(provision(&root,&bytes,&digest(&bytes)).is_err());
        assert_eq!(fs::read_dir(root.join("state")).unwrap().count(),0);
        fs::remove_dir(root.join("state")).unwrap();
        let bytes=image();assert!(provision(&root,&bytes,&digest(&bytes)).is_err());
        fs::remove_dir_all(root).unwrap();
    }
    #[test] fn reject_directory_at_dll_path(){
        let root=fixture();let bytes=image();let hash=digest(&bytes);
        let path=root.join("state").join(format!("sdl3-{VERSION}-{hash}"));
        fs::create_dir(&path).unwrap();fs::create_dir(path.join("SDL3.dll")).unwrap();
        assert!(provision(&root,&bytes,&hash).is_err());
        assert!(path.join("SDL3.dll").is_dir());
        fs::remove_dir_all(root).unwrap();
    }
    #[cfg(sdl3_embedded)]
    #[test] fn official_embedded_runtime_provision(){
        let root=fixture();let hash=env!("SCORCHED_SDL3_SHA256");
        let p=provision(&root,DLL,hash).unwrap();
        assert_eq!(digest(&fs::read(&p).unwrap()),hash);
        assert_eq!(fs::read(p.parent().unwrap().join("SDL3-LICENSE.txt")).unwrap(),LICENSE);
        assert_eq!(provision(&root,DLL,hash).unwrap(),p);
        fs::remove_dir_all(root).unwrap();
    }
}
