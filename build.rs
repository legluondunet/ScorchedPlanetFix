use std::process::Command;

fn main() {
    println!("cargo:rerun-if-changed=.git/HEAD");
    // Version 2 uses only the pinned open-source GameFrame backend.
    // The Windows release must never ship an unbundled launcher.
    println!("cargo:rustc-check-cfg=cfg(gameframe_embedded)");
    println!("cargo:rerun-if-env-changed=SCORCHED_GAMEFRAME_DLL_PATH");
    println!("cargo:rerun-if-env-changed=SCORCHED_GAMEFRAME_SHA256");
    if std::env::var("PROFILE").as_deref()==Ok("release")
        && std::env::var_os("SCORCHED_GAMEFRAME_DLL_PATH").is_none() {
        panic!("ScorchedPlanetFix v2 release must embed the audited GameFrame x86 DLL");
    }
    if let Ok(path)=std::env::var("SCORCHED_GAMEFRAME_DLL_PATH"){
        let expected=std::env::var("SCORCHED_GAMEFRAME_SHA256")
            .expect("An embedded GameFrame x86 DLL requires its SHA-256 fingerprint");
        assert!(std::path::Path::new(&path).is_file(),"GameFrame DLL file not found");
        assert!(expected.len()==64 && expected.chars().all(|c| c.is_ascii_hexdigit()),
            "Invalid embedded GameFrame SHA-256");
        println!("cargo:rerun-if-changed={path}");
        println!("cargo:rustc-cfg=gameframe_embedded");
    }
    // Experimental Matrox backend is optional on old 3dfx-only builds.
    // The v2.1 Windows CI explicitly supplies the audited clean-room x86 DLL.
    println!("cargo:rustc-check-cfg=cfg(matrox_embedded)");
    println!("cargo:rerun-if-env-changed=SCORCHED_MSI95_DLL_PATH");
    println!("cargo:rerun-if-env-changed=SCORCHED_MSI95_SHA256");
    if let Ok(path) = std::env::var("SCORCHED_MSI95_DLL_PATH") {
        let expected = std::env::var("SCORCHED_MSI95_SHA256")
            .expect("Embedded MSI95 DLL requires its SHA-256 fingerprint");
        assert!(std::path::Path::new(&path).is_file(), "MSI95 DLL file not found");
        assert!(expected.len() == 64 && expected.chars().all(|c| c.is_ascii_hexdigit()),
            "Invalid embedded MSI95 SHA-256");
        println!("cargo:rerun-if-changed={path}");
        println!("cargo:rustc-cfg=matrox_embedded");
    }

    // SDL3 is staged from the pinned upstream ZIP by CI. A release must
    // embed it, but debug-only source builds can omit the runtime.
    println!("cargo:rustc-check-cfg=cfg(sdl3_embedded)");
    println!("cargo:rerun-if-env-changed=SCORCHED_SDL3_DLL_PATH");
    println!("cargo:rerun-if-env-changed=SCORCHED_SDL3_SHA256");
    if std::env::var("PROFILE").as_deref()==Ok("release")
        && std::env::var_os("SCORCHED_SDL3_DLL_PATH").is_none() {
        panic!("ScorchedPlanetFix gamepad release must embed the audited SDL3 x86 DLL");
    }
    if let Ok(path)=std::env::var("SCORCHED_SDL3_DLL_PATH") {
        let expected=std::env::var("SCORCHED_SDL3_SHA256")
            .expect("Embedded SDL3 DLL requires its SHA-256 fingerprint");
        assert!(std::path::Path::new(&path).is_file(),"SDL3 DLL file not found");
        assert!(expected.len()==64 && expected.bytes().all(|c|c.is_ascii_digit()||(b'a'..=b'f').contains(&c)),
                "Invalid embedded SDL3 SHA-256");
        println!("cargo:rerun-if-changed={path}");
        println!("cargo:rustc-cfg=sdl3_embedded");
    } else {
        assert!(std::env::var_os("SCORCHED_SDL3_SHA256").is_none(),"SDL3 digest without DLL");
    }

    let sha = std::env::var("GITHUB_SHA").ok().filter(|s| !s.is_empty()).or_else(|| {
        let output=Command::new("git").args(["rev-parse", "--short=8", "HEAD"]).output().ok()?;
        output.status.success().then(|| String::from_utf8_lossy(&output.stdout).trim().to_string())
    }).unwrap_or_else(|| "unknown".into());
    let short: String = sha.chars().filter(|c| c.is_ascii_hexdigit()).take(8).collect();
    println!("cargo:rustc-env=SCORCHED_COMMIT={}",if short.is_empty(){"unknown"}else{&short});
}
