# Boxplorer2 OpenXR V1.06

A real-time fractal explorer with native Vulkan rendering, OpenXR headset support,
and standalone desktop mode.

## Launch

- **RUN_VR.bat**: connect the headset and start its active OpenXR runtime first.
- **RUN_DESKTOP.bat**: launch without a headset, in borderless fullscreen.
  A centered control guide fades away after five seconds.

Windows 10/11 x64, a Vulkan-capable graphics card, current graphics drivers,
the Microsoft Visual C++ x64 Redistributable (if not already installed), and an
OpenXR-compatible headset/runtime for VR are required. NVIDIA DLSS requires
compatible hardware. No CMake, Python, shader compiler or SDK is needed to run
the compiled distribution. Install the graphics driver and headset runtime
separately. The executable is compiled in Release mode.

The portable folder contains the executable, vendor runtime DLLs, compiled
SPIR-V shaders, presets, thumbnails, textures, and editable configuration.
The app can save changed settings and start-state files and create diagnostic logs
during use. Keep the executable beside its asset directories. To uninstall, close
Boxplorer2 and delete this portable folder after backing up any desired settings.

## Graphics

The factory catalog contains 39 visible and 38 hidden shaders. The original
V1.06 factory settings, including Reflectoids with FSR Quality and AER+ ON
in VR, are retained. DLSS and FSR are alternatives. AER+ is VR-only; artifacts
may appear in reflective surfaces. Disable AER+ or use Bilinear if necessary.
FOV reduction applies to the whole VR app. The Graphics menu exposes
compatible options for the current scene. A dashed divider directly below the visible graphics options is followed
by contextual help for the selected option, then Quit, in both desktop and VR.

## Controls

| Action | Keyboard / mouse |
|---|---|
| Move | WASD or ZQSD |
| Look | Hold right mouse button and move mouse |
| Roll | Q/E (A/E on AZERTY) |
| Move faster while held | Shift |
| Movement speed | Mouse wheel during exploration |
| Reset view / recenter | Home |
| Previous / next shader | Page Up / Page Down |
| Iterations | Minus / plus |
| Settings / close menu | Escape |
| Shader Loading | F1 |
| Fractal Parameters | F2 |
| Adjust selected parameter | Z / C (Desktop), W / C (VR), or mouse wheel in Parameters |
| Desktop fullscreen / windowed | F11 or double left-click outside menus |
| Quit | Settings → Quit; Alt+F4 in Desktop |

The Controls tab displays the current keyboard or XInput gamepad layout. Mouse wheel edits the selected parameter in Parameters and scrolls the browsable Settings and Loading menus. The pointer is visible only in menus when mouse control is active. Click a shader row to select; click it again, click its preview or press Enter to load. Select a Settings row and click its left/right half to decrease/increase or toggle the value.

In VR, click the small input-focus window to capture keyboard and mouse. The actual menus and virtual pointer appear in the headset. Alt+Tab releases capture. Physical head tracking remains independent of mouse look. Start+Back exits VR; Settings also offers a centered quit confirmation.

Use the save-state action in Parameters (A on gamepad / Enter on keyboard) to save the current scene state locally. Restore Default removes the local override. Iteration counts are not persisted. Pkleinian-Menger changes iterations by two to preserve the original fold parity; other shaders use steps of one.

## License and credits

The original code and original Vulkan/OpenXR modifications use the Zlib
license. This is an unofficial modified version of the original project.
See LICENSE, licenses/THIRD_PARTY_NOTICES.md, licenses/SHADER_CREDITS.md,
and licenses/SHADER_LICENSE_INVENTORY.tsv for the separate terms and
attribution applicable to shaders and assets. The complete edition has not been
cleared for public redistribution. The included vendor DLLs are supplied from
the builder's local SDKs under their own terms; they are not relicensed.
Keep the separate source/build archive. For signing, see licenses/CODE_SIGNING.md.

### Compact previews (V1.04)

Factory thumbnails use 640 × 360 high-quality JPEG images. Windows Imaging Component decodes them on selection; legacy raw custom previews remain readable. The renderer and graphics profiles are unchanged.

### Desktop upscaler persistence (V1.05)

Each shader stores its Desktop upscaler and FSR/DLSS modes in `[graphics.desktop]` in its existing settings.ini. Settings are written on menu changes and read on shader loading, including the first shader at startup. VR settings are unaffected; compatibility checks still apply. New Desktop profiles start in Bilinear.

### Wrap-around parameter navigation (V1.06)

The Parameters grid now wraps in all four directions. Navigation skips unused cells, selecting the nearest available row or column in the requested direction and preferring the closest orthogonal cell. VR and Desktop share the same logic.
