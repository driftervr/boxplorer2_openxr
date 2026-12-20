# Boxplorer2 OpenXR

An unofficial overhaul of [Marius Schilder’s Boxplorer2](https://github.com/mschilder123/boxplorer2), the 3D fractal explorer based on Jan Kadlec’s Boxplorer. Schilder added VR support back in the days of the Oculus Rift DK1 and its glorious 640 × 800 pixels per eye.

## Features

- OpenXR and Vulkan
- Desktop and VR modes
- AMD FSR 3.1.4 and NVIDIA DLSS Super Resolution
- AER+ (alternate-eye rendering)
- Fixed foveated rendering
- **FOV optimizations** with independent horizontal and vertical controls
- Dynamic resolution
- Adaptive ray marching
- Controls optimized for gamepads, with keyboard and mouse support

Some shaders are much more demanding than others, so most graphics settings are saved per shader. VR FOV settings apply to all shaders.

## Future plans

- Asynchronous AER+ and further performance optimizations
- More shaders from [Shadertoy](https://www.shadertoy.com/)
- Cinematic mode
- Live shader editor

## Known issues

AER+ can cause visual artifacts on reflective surfaces, especially in *Reflectoids*.

## A note on developing with AI

This mod took a veteran developer four months to build. Just kidding. That’s roughly how much time I think AI saved me.

I spent about 90% of my time testing, monitoring GPU performance and figuring out which optimizations worked well together. Plenty of ideas went nowhere, but trying them was so quick I didn’t mind.

Remember, LLMs are terrible sycophants. Asking one if your idea is good is like asking your mom if you’re handsome. ;-)

## License

The engine uses the [zlib license](LICENSE). Shaders, assets and third-party components have [separate terms](THIRD_PARTY_NOTICES.md).
