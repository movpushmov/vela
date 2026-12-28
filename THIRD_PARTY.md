# Third-party software

Vela's [MIT license](LICENSE) covers the original launcher code, user interface, helpers and artwork by movpushmov. Third-party software keeps its own authorship and license. The Vela source archive contains the launcher, its build recipes, a DXVK patch and notices. The build fetches Wine, Sparkle and the compiler separately. Vela downloads SteamCMD from Valve only when requested.

## Components used by a local build

| Component | Credits and source | Terms and notices |
| --- | --- | --- |
| [Teyra](https://movpushmov.dev/teyra-language/) 0.106.0-preview.7 | Teyra contributors. Compiler, standard library and runtime | [MIT](licenses/Teyra.txt) |
| [Mach9 v0.8.1](https://github.com/athei/mach9/releases/tag/v0.8.1) | Alexander Theißen and contributors. [Build scripts](https://github.com/athei/mach9/tree/59ead2ede92fcf92b343f36fb065128b18b4fccd) | [Mach9 zlib license](licenses/Mach9.txt). Its bundled components have separate licenses. |
| [mtld3d](https://github.com/athei/mach9) | Alexander Theissen. Direct3D 9 to Metal in Mach9. Vela’s [graphics options](docs/TextureLab.md) use an altered Unix driver based on [v0.19.1](https://github.com/athei/mtld3d/tree/v0.19.1) and unmodified matching Windows modules. | [zlib license](licenses/mtld3d.txt) |
| [Wine](https://gitlab.winehq.org/wine/wine) | Wine project authors. The optional [background window driver](assets/winemac-background.patch) is a modified build of winemac.drv. Rebuild it with [window-driver.sh](tools/window-driver.sh). [Mach9 Wine revision](https://github.com/athei/wine/tree/ba2c1c0c41e0c9d615c69dd25456b592c42849b7) | [Wine notice](licenses/Wine.txt), [LGPL 2.1 or later](licenses/LGPL-2.1.txt) |
| [DXMT](https://github.com/3Shain/dxmt) | Feifan He for CodeWeavers and contributors. [Mach9 revision](https://github.com/athei/dxmt/tree/1308b66e9304f9f12aa9b36cd196522b50308b0c) | [DXMT notice](licenses/DXMT.txt), [LGPL 2.1 or later](licenses/LGPL-2.1.txt) |
| [FEX](https://github.com/FEX-Emu/FEX) | Ryan Houdek and FEX contributors | [MIT and third-party notices](https://github.com/FEX-Emu/FEX/blob/main/LICENSE), included in Mach9 |
| [vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) | vkd3d-proton contributors. Direct3D 12 support in Mach9 | [Upstream license](https://github.com/HansKristian-Work/vkd3d-proton/blob/master/LICENSE) and the notices in `share/licenses/vkd3d-proton` |
| [Mesa](https://mesa3d.org/) | The Mesa project and driver contributors. Vulkan support in Mach9 | [Mesa licensing](https://docs.mesa3d.org/license.html) and the component notices in `share/licenses/mesa` |
| [DXVK](https://github.com/doitsujin/dxvk) and [DXVK-macOS](https://github.com/Gcenx/DXVK-macOS/releases/tag/v1.10.3-20230507-repack) | Philip Rebohle, Joshua Ashton, Gcenx and contributors | zlib/libpng. See the DXVK section below. |
| [Sparkle 2.11.1](https://github.com/sparkle-project/Sparkle/releases/tag/2.11.1) | The Sparkle Project and contributors. macOS updater and appcast generator | [License and third-party notices](https://github.com/sparkle-project/Sparkle/blob/2.11.1/LICENSE), included in the app as `Contents/Resources/licenses/Sparkle.txt`. |
| [SteamCMD](https://developer.valvesoftware.com/wiki/SteamCMD) | Valve Corporation. Windows bootstrap from [Valve's CDN](https://steamcdn-a.akamaihd.net/client/installer/steamcmd.zip) | Proprietary Valve software. [Steam terms](https://store.steampowered.com/subscriber_agreement/). No redistribution rights are granted by Vela. |

### DXVK changes

The stock x64 D3D11 and D3D10Core files come from the non-builtin release. Vela applies its synchronization change to the matching source tag and compiles a separate D3D11 DLL. The patch includes upstream context and is provided under the DXVK zlib/libpng license. The original copyright and license are preserved in `DXVK-LICENSE.txt`. The changes are described in `DXVK-NOTICE.txt` and `DXVK-Fence.patch`. These three files are in the source tree's `assets` directory and in the built app's resources.

### Optional graphics drivers

Both the DMG and app ZIP contain the same graphics modules. These are separate
from the unmodified, signed Mach9 bundle. The matching Vela source ZIP includes
[build inputs and pinned revisions](tools/graphics.py), the [mtld3d changes](assets/mtld3d-Texture.patch),
the [Wine changes](assets/winemac-background.patch), and Vela's [Metal source](native/texturelab).
The modified Wine driver remains under LGPL 2.1 or later. See the
[graphics dependency notices](licenses/Graphics.txt) for the Rust crates and
their bundled native libraries. The Apple model is supplied by macOS on request.

### Other components and services

The complete notices supplied with Mach9 remain under `wine/wine.app/Contents/SharedSupport/wine/share/licenses` in the app's resources. Its `SOURCES.md` records source revisions and build references, including Wine, DXMT, vkd3d-proton, GStreamer and FFmpeg. The directory also includes notices for FEX, Mesa, Vulkan, LLVM-MinGW, Homebrew libraries and other components. Vela ships only the arm64 Mach9 runtime. The legacy configuration value `staging` selects its compatibility settings.

Apple's development tools and frameworks, [MinGW-w64](https://www.mingw-w64.org/), [GCC](https://gcc.gnu.org/), [Rust](https://www.rust-lang.org/), [Meson](https://mesonbuild.com/), [Ninja](https://ninja-build.org/), [glslang](https://github.com/KhronosGroup/glslang), [Python](https://www.python.org/) and [curl](https://curl.se/) are separate build tools. Consult their upstream licenses for toolchain and runtime terms.

Steam, Epic Games, GOG and the App Store belong to their respective owners. Vela is independent. The README previews use fictitious games and original illustrations. No store game binaries, player accounts, user profiles or private compatibility catalogs are included.

### Website

The landing page uses [Manrope](https://github.com/googlefonts/manrope) by the Manrope Project Authors. The unmodified Latin and Cyrillic variable subsets come from Google Fonts (v23) and keep their [SIL Open Font License 1.1](site/fonts/OFL.txt). The two fictional illustrations were made with OpenAI image generation. The before and after images illustrate local texture processing on the same view in *Prototype* (Radical Entertainment, Activision). Game imagery belongs to its respective owners and is excluded from Vela’s MIT license. Store and platform marks identify their respective services. Website assets are separate from the macOS app.

### Distribution scope

The app includes Mach9, Sparkle and the DXVK components described above. Valve's bootstrap is excluded from the app and release archives. Before distributing any app bundle separately, review the exact versions and redistribution terms, retain their notices, arrange corresponding sources where required, and resolve permissions for proprietary components. The source packaging command produces only the public Vela sources.
