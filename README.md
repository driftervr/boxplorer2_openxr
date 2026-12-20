# Boxplorer2 OpenXR

Explore 3D fractals in real time, in a VR headset or on a desktop. Fly through a scene, change its geometry as you go.

This is the modern overhaul of [Marius Schilder’s Boxplorer2](https://github.com/mschilder123/boxplorer2), itself an extension of Jan Kadlec’s original Boxplorer.

Back in 2013, Schilder added support for the original Oculus Rift DK1 and its glorious 640 × 800 pixels per eye.

Thirteen years later, I figured it was time for an update.
I rebuilt the renderer around Vulkan and OpenXR so we could go exploring again on modern hardware.

<p align="center">
  <a href="https://www.youtube.com/watch?v=OHOdKecTZoo">
    <img src="https://img.youtube.com/vi/OHOdKecTZoo/maxresdefault.jpg"
         width="600"
         alt="Boxplorer2 OpenXR — Video demonstration">
    <br>
    <strong>▶ Watch the demo on YouTube</strong>
  </a>
</p>

## Features

- **VR and desktop modes**
- **AMD FSR 3.1.4 and NVIDIA DLSS Super Resolution**
- **AER+** for alternate-eye rendering in VR.
- **Fixed foveated rendering**
- **FOV optimizations** for more pixel density
- **Dynamic resolution and adaptive ray marching**
- **Live fractal controls** for adjusting parameters and changing iteration counts
- **Gamepad support** recommanded for VR

Some shaders are much more demanding than others, so most graphics settings are saved per shader. VR FOV settings apply to all shaders.

## Getting started

Download the Windows ZIP from [Releases](https://github.com/driftervr/boxplorer2_openxr/releases), extract the entire folder, then run one of the two launchers.

| Launcher | Mode |
| --- | --- |
| `RUN_DESKTOP.bat` | Fullscreen desktop |
| `RUN_VR.bat` | VR with your active OpenXR runtime |

You'll need 64-bit Windows 10 or 11, a Vulkan-capable GPU and current graphics drivers. For VR, connect your headset and start your OpenXR runtime first. If you use a mouse in VR, click the small input window on your monitor once. The menus appear in the headset.

### Quick controls

| Action | Keyboard and mouse |
| --- | --- |
| Move and look around | WASD, hold the right mouse button to look |
| Change speed | Scroll while exploring |
| Open settings or close a menu | Esc |
| Browse shaders | F1 |
| Edit fractal parameters | F2, then scroll to adjust the selected value, or Z/C |
| Reset the view or recenter in VR | Home |

Open **Settings → Controls** for the gamepad layout.

<p align="center">
  <img src="Docs/gamepad.svg"
       width="600"
       alt="Gamepad controls">
</p>

## Building from source

See [Build instructions](BUILD.md) for SDK versions, paths and Windows build steps. A source build uses the factory profiles. A packaged release may include different starting views and settings.

## Known limitations

- Some scenes lack the depth information needed for certain rendering features. Unavailable options are grayed out.
- FSR and DLSS are alternatives. Fixed foveated rendering is disabled when either temporal upscaler is active.

## Ideas for future releases

- Asynchronous AER+ and further GPU optimizations
- More shaders from [Shadertoy](https://www.shadertoy.com/), with permission from their authors
- A cinematic mode for recording smooth camera moves
- A live shader editor for tweaking values and experimenting with code as you explore

## A note on developing with AI

This mod took a veteran developer four months to build. Just kidding. That’s roughly how much time I think AI saved me.
I spent about 90% of my time testing, monitoring GPU performance and figuring out which optimizations worked well together. 
Plenty of ideas went nowhere, but trying them was so quick I didn’t mind.
Remember, LLMs are terrible sycophants. Asking one if your idea is good is like asking your mom if you’re handsome. ;-)

## Credits and licensing

- **Jan Kadlec (rrrola)** created Boxplorer.
- **Marius Schilder (mschilder123)** developed Boxplorer2 and added support for the original Oculus Rift.
- **driftervr** developed this unofficial OpenXR and Vulkan adaptation.

The original engine and original contributions to this fork use the [zlib license](LICENSE). Third-party shaders, textures, fonts and SDK components retain their own terms. See [Third-party notices](THIRD_PARTY_NOTICES.md) for details.
