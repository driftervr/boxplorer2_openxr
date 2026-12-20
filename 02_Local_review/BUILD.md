# Boxplorer2 OpenXR V1.06 — runtime release builder

This checkout contains the unpacked v1.06 sources and the Windows build scripts.
The installer copies the current source/ directory and verifies that the copy matches.
This replaces the original nested ZIP and its pinned digest. Engine and shader code are unchanged.
The factory build includes the full local catalog. Do not redistribute it without reviewing THIRD_PARTY_NOTICES.md.
The packager checks fixed catalog counts and defaults. If you remove content, also update the catalog, profiles, code references and packaging checks, then rebuild and retest.
Back up any customized runtime first. A new build uses factory profiles.

1. Extract the archive **outside** `D:\boxplorer2_openxr_v1.06`, for example
   `D:\boxplorer2_release_builder`.
2. Close Boxplorer2.
3. Double-click `BUILD_RELEASE.bat`.
4. After a successful build, run `RUN_VR.bat` or `RUN_DESKTOP.bat` from
   `D:\boxplorer2_openxr_v1.06`.

## Build prerequisites

Use the already tested Windows x64 toolchain: Visual Studio C++ Build Tools
with Windows SDK, CMake 3.21+, Python 3.10+ and Vulkan SDK including glslangValidator.
The compiler uses OpenXR SDK Source 1.1.65 (already-built x64 loader library and
DLL), FidelityFX SDK 1.1.4 (official signed FSR 3.1.4 Vulkan DLL and lib) and
the NGX SDK from Streamline with a compatible official nvngx_dlss.dll. It
tries to recover NGX and DLSS paths from previous build caches, then prompts
if necessary. It uses existing D: and F: SDK paths, or you can explicitly set
BOXPLORER2_OPENXR_SDK and BOXPLORER2_FFX_SDK environment variables in PowerShell.

For a new build environment, download dependencies from their respective
official sites:

- https://visualstudio.microsoft.com/downloads/
- https://www.python.org/downloads/windows/
- https://cmake.org/download/
- https://vulkan.lunarg.com/sdk/home
- https://github.com/KhronosGroup/OpenXR-SDK-Source/releases
- https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases
- https://github.com/NVIDIA-RTX/Streamline/releases

The expected OpenXR loader library is
`build64\src\loader\Release\openxr_loader.lib` within the OpenXR SDK tree.
Build the loader first if it is missing. Dependencies are not fetched or
installed automatically.

## Clean deployment

The build uses a unique temporary workspace on D: and the exact V1.06 source.
After compilation, the packager verifies Windows x64 binary headers and actual
SPIR-V headers, the asset counts, and the original factory settings.
It installs only runtime binaries, assets, configuration, license notices,
and the two launchers. CMake caches, source code, SDKs, debug probe SPIR-V
variants, PNG preview source assets, and build scripts are excluded.

The existing destination, if any, is renamed to a uniquely named sibling
backup outside the runtime directory. The old D:\boxplorer2 developer directory
is not modified. The new distribution starts with the original V1.06 factory
settings; any old user modifications remain in the backup directory. The unique
temporary workspace is removed after successful packaging. On failure it is
retained for diagnosis and no incomplete runtime is installed.

## Distribution and signing

The compiled package requires Windows 10/11 x64, graphics drivers, a
Microsoft Visual C++ x64 Redistributable if needed, and an active OpenXR
runtime for VR. It does not require the SDKs or compiler.

The runtime has not been digitally signed by this builder. Follow the
instructions under licenses/CODE_SIGNING.md in the finished runtime after
obtaining a suitable certificate.

This full edition has not been cleared for public redistribution.
See the LICENSE file, runtime_docs/THIRD_PARTY_NOTICES.md and the shader license
inventory. The original source archive contains the full source and notices.

### Compact previews (V1.04)

Factory thumbnails use 640 × 360 high-quality JPEG images. Windows Imaging Component decodes them on selection; legacy raw custom previews remain readable. The renderer and graphics profiles are unchanged.

### Desktop upscaler persistence (V1.05)

Each shader stores its Desktop upscaler and FSR/DLSS modes in `[graphics.desktop]` in its existing settings.ini. Settings are written on menu changes and read on shader loading, including the first shader at startup. VR settings are unaffected; compatibility checks still apply. New Desktop profiles start in Bilinear.

### Wrap-around parameter navigation (V1.06)

The Parameters grid now wraps in all four directions. Navigation skips unused cells, selecting the nearest available row or column in the requested direction and preferring the closest orthogonal cell. VR and Desktop share the same logic.
