# Boxplorer2 OpenXR V1.06 — source

Modified Vulkan/OpenXR continuation of Boxplorer2, with native Desktop mode. Original engine contributions use Zlib; bundled legacy shaders and assets have separate terms. See LICENSE, THIRD_PARTY_NOTICES.md, SHADER_LICENSE_INVENTORY.tsv and SHADER_CREDITS.md. The complete shader collection is not cleared for unrestricted public redistribution. Build and launch instructions are in ../BUILD.md and ../runtime_docs/README.md.

V1.06 retains the V1.0 catalog and defaults, with FSR 3.1, DLSS and conservative AER+ repair restored for Reflectoids. Reflected radiance is approximated by first-hit depth; headset validation remains necessary.

V1.06 adds borderless fullscreen at desktop startup, a five-second centered control guide, and contextual Graphics help in both modes, directly under the visible options and separated by a dashed line. Desktop uses Z/C for parameter adjustments (W remains a legacy alias when it does not conflict with movement).

### Compact previews (V1.04)

Factory thumbnails use 640 × 360 high-quality JPEG images. Windows Imaging Component decodes them on selection; legacy raw custom previews remain readable. The renderer and graphics profiles are unchanged.

### Desktop upscaler persistence (V1.05)

Each shader stores its Desktop upscaler and FSR/DLSS modes in `[graphics.desktop]` in its existing settings.ini. Settings are written on menu changes and read on shader loading, including the first shader at startup. VR settings are unaffected; compatibility checks still apply. New Desktop profiles start in Bilinear.

### Wrap-around parameter navigation (V1.06)

The Parameters grid now wraps in all four directions. Navigation skips unused cells, selecting the nearest available row or column in the requested direction and preferring the closest orthogonal cell. VR and Desktop share the same logic.
