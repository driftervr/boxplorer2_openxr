# Third-party notices and redistribution checklist

## Where to find the notices

See [original notices](source/UPSTREAM_LICENSE.txt), [shader inventory](source/SHADER_LICENSE_INVENTORY.tsv), [credits](source/SHADER_CREDITS.md), [font](source/FONT_LICENSE.txt), [NIS](source/vendor/NIS/LICENSE.txt) and [FSR1](source/vendor/FSR1/LICENSE.txt). Runtime copies are in runtime_docs.

## License scope

The original Boxplorer2 is distributed under the Zlib-style license in its upstream repository (https://github.com/mschilder123/boxplorer2/blob/master/LICENSE). The notices for Jan Kadlec and Marius Schilder are preserved verbatim in substance in source/UPSTREAM_LICENSE.txt and LICENSE. The original OpenXR/Vulkan fork code uses Zlib as well. This does not relicense code or other works belonging to third parties.

The general license of an upstream repository is not proof that every contributed or imported item has been validly licensed by its rightsholder. This document is a technical provenance review, not a legal opinion or a certification of every component.

## Shader and asset collection

- The source notices, author comments, and attribution metadata are retained for 77 built-in scenes. The Vulkan camera interface, GLSL 450 adaptation, stereo, distance probes, warp repair, temporal and foveated variants are modifications of the original shader material where applicable.
- See SHADER_LICENSE_INVENTORY.tsv for every scene, including the hidden scenes, available source links, license evidence, and related texture and preview filenames. SHADER_CREDITS.md supplies historical credits. An attribution or a URL alone is not a license grant.
- A number of shaders explicitly carry **CC BY-NC-SA 3.0 Unported** notices: https://creativecommons.org/licenses/by-nc-sa/3.0/ and https://creativecommons.org/licenses/by-nc-sa/3.0/legalcode. Those terms require appropriate attribution, noncommercial use and share-alike licensing of adaptations. They are not an unrestricted open-source software license. Retain the original title, author, notices, license link and modification indication. Do not combine the entire asset package under Zlib.
- Star Nest contains an MIT-license notice in the supplied shader. Verify the complete original copyright and permission notice before public redistribution.
- Many imported shaders do not include an explicit license. Their catalog attribution is not a substitute for permission; obtain the source license or express permission, or exclude the shader and all derived variants from a public package.
- 17 legacy TGA textures came from the historical shader configuration collection. The separate texture authors and license terms have not been established. Previews may depict third-party shader and texture content and inherit applicable restrictions. Verify their rights, too.
- The factory profile values and starting states are the project owner's curated defaults. They do not change the license of the associated scene.

## Dependencies

| Component | Status in this source archive |
|---|---|
| AMD FSR1 shader includes | Included under the vendor's MIT license: source/vendor/FSR1/LICENSE.txt (in source_payload.zip). Historical implementation, not a public Graphics option. |
| NVIDIA Image Scaling shader includes | Included under the vendor's MIT license: source/vendor/NIS/LICENSE.txt (in source_payload.zip). Historical implementation, not a public Graphics option. |
| DejaVu-derived font data | The original license and copyright notices are included in FONT_LICENSE.txt. |
| OpenXR | Loader and SDK supplied locally by the builder. https://github.com/KhronosGroup/OpenXR-SDK-Source |
| Vulkan and glslang | SDK/toolchain supplied locally by the builder. https://vulkan.lunarg.com/sdk/home |
| FidelityFX SDK 1.1.4 (FSR 3.1.4) | Official SDK, headers, import library and DLL supplied locally; not bundled. Follow the specific SDK release's license and any third-party notices. https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK |
| NVIDIA NGX / DLSS | Official NGX SDK and nvngx_dlss.dll supplied locally; not bundled. Separate NVIDIA RTX SDK terms apply: https://github.com/NVIDIA-RTX/Streamline/blob/main/external/ngx-sdk/license.txt |
| Windows / XInput | Platform SDK supplied locally; not relicensed. |
| CMake and Python | External build tools; not redistributed here. |

The historical FSR 3.1.4 integration intercepts two identified SPIR-V modules in memory to correct a luma format mismatch. The official DLL on disk remains intact. Review the applicable SDK license as well as the technical implications of this modification before distributing a binary or enabling it in a public release. The DLL hash check prevents applying the workaround to a different DLL version.

## Publication gate for the full edition

The complete package is intended for the project owner's local use and review; no public publication has been performed. Before a public release:

1. Verify the upstream and contributor rights to each original or adapted shader; resolve every unverified or incomplete notice. Remove the affected source, all generated shader variants, textures, previews and executable data if permission cannot be established.
2. Preserve the applicable license and attribution for each retained item; do not represent CC BY-NC-SA assets as commercially reusable or Zlib-licensed.
3. Establish independent texture and preview rights, including those for hidden scenes.
4. Review the exact SDK terms (including the FSR luma workaround, NVIDIA runtime distribution and any binary redistribution conditions). If in doubt, publish source without vendor binaries and require users to obtain their official SDKs.
5. Confirm the copyright holders of the original fork additions and any other contributions have authorized the Zlib grant.
6. Build and smoke-test the final public artifact on a clean Windows installation, including VR and Desktop. Check that the README, credits, notices, source code and factory settings in the binary distribution match.
7. Do not publish diagnostics containing user paths or other local information.

A fully unrestricted public edition requires a shader and asset selection whose rights permit that distribution. A separately licensed, noncommercial optional pack is possible once rights for its individual assets are established.
