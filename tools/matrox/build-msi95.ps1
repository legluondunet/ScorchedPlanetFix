# Clean-room Matrox MSI95 v0.36 build for Windows x86.
# No proprietary Matrox driver source or binaries are used.
$ErrorActionPreference = "Stop"
$sourceRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = (Resolve-Path (Join-Path $sourceRoot "../..")).Path
$build = Join-Path $projectRoot "target/matrox-msi95-x86"
New-Item -ItemType Directory -Force -Path $build | Out-Null

# Use the directly reviewable, hash-locked C source committed to the repo.
$source = (Resolve-Path (Join-Path $sourceRoot "msi95_probe.c")).Path
$expectedSourceHash = "229763ac8874cdce94f8bf42e3295f0531c27f5c47e530f9e7a495f1653ccc23"
$sourceHash = (Get-FileHash $source -Algorithm SHA256).Hash.ToLowerInvariant()
if ($sourceHash -cne $expectedSourceHash) { throw "MSI95 source checksum mismatch: $sourceHash" }
$waveHeaderHash = (Get-FileHash (Join-Path $sourceRoot "msi_gpu_batch.h") -Algorithm SHA256).Hash.ToLowerInvariant()
if ($waveHeaderHash -cne "521478141d660739d7f29fba2d8e8c5bb52201d42ef3a2bc56f89d113164f1d9") { throw "GPU wave header checksum mismatch: $waveHeaderHash" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_draw_batch.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "afb6f8a1cadd8e7dee1e73fc93b0f34880e46da1742be9bc2d0c6984aab9513f") { throw "GPU header checksum mismatch: msi_gpu_draw_batch.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_snapshot.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "dfe836e0c13049d8912270868af5eb710164631bba6d16b55648b493dee3e349") { throw "GPU header checksum mismatch: msi_gpu_snapshot.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_pilot_storage.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "7ada05501f5964d3d6c05aa62e56ce13af0f7183ebacc5268cbaa6748b2cb92b") { throw "GPU header checksum mismatch: msi_gpu_pilot_storage.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_texel.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "fec527faed9f85fa60dd8777374b6ef1823654b97d22d306d51575ca6b42c8ee") { throw "GPU header checksum mismatch: msi_gpu_texel.h" }

foreach ($lib in @("kernel32", "user32", "gdi32")) {
    $def = (Resolve-Path (Join-Path $sourceRoot "$lib.def")).Path
    $out = Join-Path $build "$lib.lib"
    & lld-link /lib /MACHINE:X86 "/DEF:$def" "/OUT:$out"
    if ($LASTEXITCODE -ne 0) { throw "lld-link import library failed: $lib" }
}

$obj = Join-Path $build "msi95_probe.obj"
& clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -c $source -o $obj
if ($LASTEXITCODE -ne 0) { throw "MSI95 x86 C compilation failed" }

$vkSource = Join-Path $sourceRoot "vulkan_present.c"
$vkHeader = Join-Path $sourceRoot "vulkan_present.h"
$vkSourceHash = (Get-FileHash $vkSource -Algorithm SHA256).Hash.ToLowerInvariant()
if ($vkSourceHash -cne "cec20da612f9e8ef08e44c9cdce7f8444ce64f2a0045bb157888470634bfb71b") { throw "Vulkan presenter source checksum mismatch: $vkSourceHash" }
$vkHeaderHash = (Get-FileHash $vkHeader -Algorithm SHA256).Hash.ToLowerInvariant()
if ($vkHeaderHash -cne "238d3ee55866edc0ff105c812454fc453196ee468ae9f68f49eafd07f4c3d9fa") { throw "Vulkan presenter header checksum mismatch: $vkHeaderHash" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_vk_batch_replay.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "b886a8f1161feeb45cf8e655ffbb380c7b1b7b74e7ebdad093e8e55a661a51c8") { throw "Shadow source checksum mismatch: msi_vk_batch_replay.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_vk_shadow_session.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "f4f2e06b85a47f2eaf44f5b53c37e6a73f37464c88b7b1ddb4877f1d706fb611") { throw "Shadow source checksum mismatch: msi_vk_shadow_session.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_vk_shadow_bridge.c") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "9427b67637994b75f91695f331bab5145db5e9d4537f829eae16d5a5d531e47d") { throw "Shadow source checksum mismatch: msi_vk_shadow_bridge.c" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_vk_shadow_bridge.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "186e0b1970c356cc6464741afc14a4853e46ffb64309527f31ce096434b91b99") { throw "Shadow source checksum mismatch: msi_vk_shadow_bridge.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_compare.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "202b14bbe97a6a30154113dbf12f83a738e19c8a43fa3b6b79cb843c18eeaf72") { throw "Shadow source checksum mismatch: msi_gpu_compare.h" }
if ((Get-FileHash (Join-Path $sourceRoot "world_spv_embedded.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "cf822014d61d7d25d0d78f13acb0dd7b38ddad9317288f832667a3c2ee46a732") { throw "Shadow source checksum mismatch: world_spv_embedded.h" }
if ((Get-FileHash (Join-Path $sourceRoot "shaders/opaque_world.vert") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "279dd28f45eeab662b6f5ef663b90668b9518085e1dfff711552839a719339c5") { throw "Shadow source checksum mismatch: shaders/opaque_world.vert" }
if ((Get-FileHash (Join-Path $sourceRoot "shaders/opaque_world.frag") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "eca7a42521fcf7ab765a7ecd99a627b18c64a30f6b64412120f695d8a875230e") { throw "Shadow source checksum mismatch: shaders/opaque_world.frag" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_shadow_sampler.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "27b4c493b33f3283466ada32e516f1f5ee5fc808c763fb5666f6cbecc76e4dd9") { throw "Shadow source checksum mismatch: msi_gpu_shadow_sampler.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_publish.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "b0046243701d3a62e661bf785ad619efed429f20457fe340de903ee3ff176fd0") { throw "Shadow source checksum mismatch: msi_gpu_publish.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_coverage.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "ebb7194bd204cb643229e1fe3006c49374e26329f008f6e80481e5febd30f46f") { throw "Shadow source checksum mismatch: msi_gpu_coverage.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_bypass.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "4deacfde21808a1c312ededad17f4bc75a137e84f290e31a99e4aff8f092ea50") { throw "Shadow source checksum mismatch: msi_gpu_bypass.h" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_cpu_replay.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "00ae4ba7a1c076dbc169384176402cb7be54070bb53f160e4a32ba4cb4bf6c66") { throw "CPU replay header checksum mismatch" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_defer_audit.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "840990a8b0cfda4cd1515725aac9f67dcd0b590db607ac1597c35a957acaf43f") { throw "GPU defer audit header checksum mismatch" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_deferred_finish.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "80bf93ee14ac5836d03b523fc3514f37ff3f0dfcb7251087bb1dfcf947e54559") { throw "GPU deferred finish header checksum mismatch" }
if ((Get-FileHash (Join-Path $sourceRoot "msi_gpu_defer_admit.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "20efae3b8c88de99e94c7e42d135bc06971a5cad53b0764d1c92ee72d82d5b18") { throw "GPU defer admission header checksum mismatch" }
$vkRoot = Join-Path $projectRoot "third_party/vulkan-headers"
if (!(Test-Path (Join-Path $vkRoot "include/vulkan/vulkan.h"))) { throw "Pinned Vulkan-Headers checkout required" }
$vkCommit = (& git -C $vkRoot rev-parse HEAD).Trim()
if ($vkCommit -cne "b379292b2ab6df5771ba9870d53cf8b2c9295daf") { throw "Unexpected Vulkan-Headers commit: $vkCommit" }
$vkObj = Join-Path $build "vulkan_present.obj"
# clang locates the installed Windows SDK/MSVC headers, no Vulkan import library.
& clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -DMATROX_VK_FREESTANDING -DMATROX_VK_SHADOW "-I$vkRoot/include" -c $vkSource -o $vkObj
if ($LASTEXITCODE -ne 0) { throw "Vulkan presenter x86 compilation failed" }
$shadowObj = Join-Path $build "msi_vk_shadow_bridge.obj"
& clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector "-I$vkRoot/include" -c (Join-Path $sourceRoot "msi_vk_shadow_bridge.c") -o $shadowObj
if ($LASTEXITCODE -ne 0) { throw "Vulkan shadow x86 compilation failed" }

$inputRoot = Join-Path $projectRoot "tools/input"
if ((Get-FileHash (Join-Path $inputRoot "scorched_sdl3.c") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "a38a3c13d7ee09f1ccf09a0a5340e3a9360191b0b557f0eb97ad388c521e20d0") { throw "SDL3 input source checksum mismatch: scorched_sdl3.c" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_sdl3.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "4c662f651c561f52f517a7484723e77bba58deaaeb3040a35fc5add00bf35a4b") { throw "SDL3 input source checksum mismatch: scorched_sdl3.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_pad.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "5686f60cbc8b8ab3fd27d3017eb0e4724dd97a4df3ed22f05cd78a7ed08bf9e5") { throw "SDL3 input source checksum mismatch: scorched_pad.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_pad_session.c") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "b5c7e803e641c2ef9ce2c43fe850af1fb66c968479510583a98e1a08e095e77a") { throw "SDL3 input source checksum mismatch: scorched_pad_session.c" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_pad_session.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "c01aa64442b87ec7481746e11d29d94a584837d781b20b34a6cad513c0e26944") { throw "SDL3 input source checksum mismatch: scorched_pad_session.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_winmm.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "1fd851cca8236a794eb6acbe634cb6cf2219e3b6a4d34e8cb5fd8330165b9397") { throw "SDL3 WinMM source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_legacy_joy.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "9f7433ae567c6649804024444983ca1b16978bfef3c486d5e72c6793f96a0413") { throw "SDL3 legacy joystick source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_native_winmm.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "6be01c042d5d82a3ce8cfe3b7ed558a21131aed1985b401baeab011962f0341f") { throw "SDL3 native WinMM dispatch source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_winmm_binding.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "40a2f9c83382354d823364fdb89937919814b179b0ec3e8cfdbaf6ad93670da3") { throw "SDL3 WinMM binding source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_layout.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "2cb11c57cf843be27fa528f3832f92bd7b24228fe82166a11ddf4550b82b6e83") { throw "SDL3 active layout source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_pointer.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "bdba2fd219072b107983db0b5df6eb4937218133f08ed1e842beb38a1e9d27ae") { throw "SDL3 pointer viewport source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_save_nav.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "e510c8e793106a85bbf75283bf9bbdfd5123a8c7415c2c49cc7a7ce33d513ff2") { throw "Save carousel navigation source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_menu_version.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "61334839271a1740999197094f28ac902731b9ec9e63bb817815e1538c5c3497") { throw "Menu version source checksum mismatch" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_carousel.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "6bed68ee34b2e1153ca544012ddb291f5fae40e0459733cea76705ad7bf6c6be") { throw "Controls carousel source checksum mismatch: scorched_carousel.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_carousel_runtime.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "6b165f85da38a34994add73c305f8320c58a0c133d92926766d8eb1eeb86b5e1") { throw "Controls carousel source checksum mismatch: scorched_carousel_runtime.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_controls_status.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "72f67946b6875ba86d4b0308eb260628674b873e4a2dfb23cce32ed77342e037") { throw "Controls status source checksum mismatch: scorched_controls_status.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_controller_label.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "724a7be9e62648262f41753928f64feb5bb57ababae9e09d1970890f4057256a") { throw "Controls status source checksum mismatch: scorched_controller_label.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_control_guide.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "ff92196ba886fd4a6be86328ba4d5d1401d0f92ce06ec366d480b251d59d425c") { throw "Controls guide source checksum mismatch: scorched_control_guide.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_guide_sites.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "db3f785fc5d5b3da6e4dd7a5ffa92791a3512209c337352dd5c7fb3e50c1b999") { throw "Controls guide source checksum mismatch: scorched_guide_sites.h" }
if ((Get-FileHash (Join-Path $inputRoot "scorched_keyboard.h") -Algorithm SHA256).Hash.ToLowerInvariant() -cne "2eac928419ff82cabfa312a6bd13389252d7ff320e817ebd9ae41e620242b1ab") { throw "Keyboard editor source checksum mismatch: scorched_keyboard.h" }
$padObj = Join-Path $build "scorched_sdl3.obj"
$padSessionObj = Join-Path $build "scorched_pad_session.obj"
& clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -D_WIN32_WINNT=0x0602 -c (Join-Path $inputRoot "scorched_sdl3.c") -o $padObj
if ($LASTEXITCODE -ne 0) { throw "SDL3 x86 adapter compilation failed" }
& clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -D_WIN32_WINNT=0x0602 -DSCORCHED_NO_PHYSICS_PROBE -c (Join-Path $inputRoot "scorched_pad_session.c") -o $padSessionObj
if ($LASTEXITCODE -ne 0) { throw "SDL3 x86 session compilation failed" }

$def = (Resolve-Path (Join-Path $sourceRoot "msi95_probe.def")).Path
$dll = Join-Path $build "msi95.dll"
$arguments = @(
    "/DLL", "/MACHINE:X86", "/NODEFAULTLIB", "/ENTRY:DllMain@12",
    "/OUT:$dll", "/DEF:$def", $obj, $vkObj, $shadowObj, $padObj, $padSessionObj,
    (Join-Path $build "kernel32.lib"),
    (Join-Path $build "user32.lib"),
    (Join-Path $build "gdi32.lib")
)
$apiAliases = @(
    "CreateFileA@28", "GetTickCount@0", "GetTickCount64@0", "GetEnvironmentVariableW@12", "GetForegroundWindow@0", "PostMessageA@16", "QueryPerformanceCounter@4",
    "QueryPerformanceFrequency@4", "Sleep@4", "GetEnvironmentVariableA@12",
    "GetModuleHandleA@4", "GetProcAddress@8", "LoadLibraryExW@12", "FreeLibrary@4", "GetModuleHandleW@4", "IsWindow@4", "IsIconic@4",
    "WriteFile@20", "CloseHandle@4", "GetModuleFileNameA@12",
    "GetFileAttributesA@4", "GetLastError@0",
    "VirtualAlloc@16", "VirtualFree@12", "AddVectoredExceptionHandler@8",
    "CreateFileMappingA@24", "MapViewOfFile@20", "UnmapViewOfFile@4", "GetCurrentThreadId@0",
    "GetCurrentProcess@0", "FlushInstructionCache@12", "VirtualQuery@12", "VirtualProtect@16", "GetModuleHandleExW@12", "RegisterClassA@4", "CreateWindowExA@48",
    "ShowWindow@8", "UpdateWindow@4", "LoadImageA@24", "SendMessageA@16",
    "PeekMessageA@20",
    "TranslateMessage@4", "DispatchMessageA@4", "DefWindowProcA@16",
    "CallWindowProcA@20", "GetDC@4", "ReleaseDC@8",
    "GetClientRect@8", "GetCursorPos@4", "SetCursorPos@8", "ScreenToClient@8", "ClientToScreen@8", "GetAsyncKeyState@4", "MapVirtualKeyA@8", "AdjustWindowRect@12", "GetSystemMetrics@4",
    "DestroyWindow@4", "BeginPaint@8", "EndPaint@8",
    "StretchDIBits@52", "PatBlt@24", "SetStretchBltMode@8", "SetBrushOrgEx@16"
)
foreach ($alias in $apiAliases) {
    $arguments += "/alternatename:__imp__$alias=__imp__" + $alias.Split("@")[0]
}
& lld-link @arguments
if ($LASTEXITCODE -ne 0) { throw "MSI95 clean-room DLL linking failed" }

$hash = (Get-FileHash $dll -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Host "MATROX_SOURCE_SHA256=$sourceHash"
Write-Host "MATROX_MSI95_DLL_SHA256=$hash"
Write-Host "MATROX_MSI95_DLL=$dll"
