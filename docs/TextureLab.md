# Graphics and compatibility in Vela

Vela 2.9 includes the compatibility catalog, MetalFX Spatial, on-device texture
enhancement, frame generation and an optional background mode. Open **Graphics**
above a supported game's title. Settings apply to that game. Vela leaves image
quality, frame generation and window behavior at their defaults until you opt in.

### Scope

The app indexes the bundled [catalog](../assets/Compatibility.json) at startup.

A local override in the library directory takes precedence. Entries match the
executable filename and architecture. Store entries also need the matching
store and product ID. A conflicting known graphics API rejects a match.
The catalog uses three evidence levels.

- **tested** means a local Vela run on a particular setup. It does not certify other
  versions of a game, cutscenes or a complete playthrough.
- **upstream** comes from [mtld3d's compatibility table](https://github.com/athei/mtld3d/blob/v0.19.1/docs/GAMES.md).
- **suggested** is a candidate setting without a local result for that edition.

Only a tested, explicitly opted-in, local 32-bit Direct3D 9 profile with its own
Metal environment can use the texture layer. The initial pilot is Prototype.
Store clients, multiplayer profiles and unrecognized games receive no layer.
A shared executable name alone cannot establish edition or game version.
Newly imported portable games can use the dedicated profile straight away.
An existing library card keeps its original environment until you select
**Use separate environment**. Each environment keeps its own saves. Close the
game and choose **Use library environment** to return to the original saves.
Keep installation paths, user data, game resources and scripts out of the catalog.

### Spatial upscaling

The **Graphics** button also has a per-card render scale for direct local
Direct3D 9 launches through mtld3d on devices that support MetalFX Spatial.
This part uses the renderer's own [scaling option](https://github.com/athei/mtld3d/blob/v0.19.1/mtld3d.conf).
It works independently of the VideoToolbox image model and needs no game
entry or DLL replacement. Automatic setup never selects a reduced scale.
Selecting a value persists it for this game, including under automatic setup.
Changing it takes effect on the **next launch**. The advanced settings reset
restores 100%. Store clients, installers, non-D3D9 backends and companion
launch plans do not receive the setting.

| Mode | Per-axis scale | Input for a 2560 × 1440 game |
| --- | ---: | ---: |
| Original | 100% | 2560 × 1440 |
| Quality | 85% | 2176 × 1224 |
| Balanced | 75% | 1920 × 1080 |
| Speed | 50% | 1280 × 720 |

At 100%, Vela leaves the game's normal settings in effect. The others pass a
validated render scale and mip level adjustment alongside any manual FPS limit.
The driver multiplies the game's back buffer resolution by the selected factor.
The window, display mode, aspect ratio and game configuration stay in place.
Independent render targets can keep their own sizes. Spatial scaling processes
a single frame, including text and HUD. It does not add frames or use temporal
motion vectors. Lowering the input resolution may help a GPU-bound game.
If the CPU or synchronization limits frame rate, it can cost clarity without
improving performance.

On the instrumented Prototype profile, the last recorded frame lists the source
and output dimensions separately from the requested preset. Only a successful
MetalFX encoding inside the corresponding present pass receives the MetalFX
label. Warm-up, same-size, failed and plain filtered passes are distinct.
The route counters describe encoding, not a guarantee of scanout. Other cards
use the unmodified renderer and have no in-app route telemetry.

#### Check the output

Compare at the same display resolution, game settings and camera position.
Keep texture replacement off when testing the render scale. For a texture
comparison, leave the scale fixed and switch textures in the running game.
Wait for uploads to settle. A lower render resolution can also change the
mip level, sharpening and detail in the interface.

Open **Graphics** on an instrumented card to refresh its latest sample.
The badge shows the requested scale. The session row shows the actual route.
For example, **2176 × 1224 → 2560 × 1440** with **MetalFX Spatial** is a
successful 85% pass. A small window can produce a smaller destination than
the render target. The driver then uses ordinary filtering. If the monitor
configuration changes or the game starts in a small window, restore the
target display, relaunch in full screen and verify the session row again.

The [website](https://movpushmov.dev/vela/en/#graphics) compares a matched
pair of in-game captures. Raw capture sets, libraries, timing logs and private
test environments stay out of the source archive.

### Frame generation

Open **Graphics** on an eligible card and choose the frame generation mode.
The first launch with generation enabled needs a game restart. The default is
**Off**. An existing card with generation enabled keeps **Metal ×2**.

- **Adaptive** prioritizes original frames. On a 144 Hz display with a steady
  108 game frames per second, the budget is about 36 additional images per
  second. The presenter uses the display's actual rate and the intervals
  between game presentation packets. It discounts time spent acquiring
  drawables and skips insertion when the queue is busy. If Metal discards
  an original frame, Adaptive bypasses interpolation and its history copy
  for 125 ms after the last loss. It starts a fresh history on resumption
  and after a long pause. It requests at most one extra image
  per pair. It cannot fill a refresh that has already passed.
- **Metal ×2** schedules one intermediate between consecutive game frames.
  On a 144 Hz display each pair occupies two refreshes. The game can
  therefore run at about 72 FPS or below. This can look smoother if the
  game already runs near half the display rate.
- **Off** keeps the ordinary path on the next launch. Use it for games
  where response to input matters most.

After launching with either generation mode, the selector also changes the
running session and saves your preference for the next launch. Press **⌃⇧7**
with the game focused or use **Compare without generation** for a temporary
comparison. Repeat to restore the last enabled mode. Both switches discard
old motion history. The temporary comparison keeps the same render scale,
textures and two-frame queue limit. Starting the game with generation off
leaves the driver's queue setting alone.

Both modes require a 120–240 Hz SDR output and a three-drawable Metal layer.
A lower explicit cap or incompatible display keeps the ordinary presentation
path. The renderer estimates motion from successive finished images after
spatial scaling. It uses color alone. No Apple image model or game integration
is required. A scene cut can repeat an image. Text, newly revealed surfaces
or fast camera motion can show distortion. Irregular insertion can make some
camera pans uneven. Motion history resets on resize or a pause of 50 ms.

The monitor counts original and intermediate images from distinct nonzero
Metal presentation timestamps. Input and simulation still follow the game's
cadence. Both modes need two frames to estimate motion and can add delay.
The report groups uninterrupted samples by mode. **Present to screen**
measures time from the creation of an mtld3d presentation packet to the
display of its original frame, including drawable waits. It excludes the
earlier input and rendering stages. Estimated missed refreshes use the
nominal display rate. A trace event and a displayed image can refer to
different times.

### Switching applications

An optional window driver adds **In the background → Keep running** to the
same card. This takes effect at launch. Use ⌘Tab and ⌘⇧Tab to switch apps.
Leaving the game releases mouse confinement and the keys held in Wine.
The game can continue while inactive, including timers and incoming damage.
A fully covered window can still stop presenting. Use the separate preview
for measurements. Turning this option off restores ordinary focus behavior.

The first opt-in uses two matching copies of the Windows driver under the name
`winevela.drv` in the dedicated game environment. Wine selects the driver through its
Graphics preference with the built-in Mac driver as fallback. Vela refuses a
busy prefix or an existing custom choice. The change is scoped to this prefix.
On the next launch with background mode off, Vela clears its own selection
and preserves any later user choice. No system key bindings, global input filters
or macOS display settings change.

#### Passive testing in a separate build

For an unattended test in an isolated copy, select an eligible game with no
companion programs or extra arguments, quit that copy of the Lab, then run

~~~sh
open -g -n "build/lab/Vela MetalFX.app" --args --preview-lab
~~~

The small preview uses its own Metal drawable at the requested output resolution.
It shows the game's frames without recording the screen, typing, loading a save
or taking over the pointer. It follows desktop changes. Its close button
asks Wine to quit normally. If the preview is covered or stops presenting,
rolling rates clear and comparison reports flag the interruption. A missing
display timestamp alone cannot diagnose a slowdown in the game.
Background measurement is passive. Do not steer the camera with synthesized
mouse input. Windows foreground state in a separate Wine prefix does not
isolate the Mac pointer. The optional window driver checks for an active
Mac application and a key Wine window before moving or confining the cursor.
Explicit previews also reject these requests from helper processes inheriting
the preview environment. The driver build tests pointer ownership using a mock
application without moving or confining the Mac cursor. Use synthetic Metal scenes for reproducible motion.
Preview timings include the window compositor and may differ from a focused
fullscreen run.

### Try AI textures

1. Choose **Graphics** on an eligible game card. If the Apple image model is
   available but missing, use **Download Apple model**. macOS handles the
   download. The image processing runs locally.
2. Choose **Apple AI ×2** and launch the game. A different D3D9 wrapper next
   to the EXE or an unrecognized environment DLL blocks preparation.
3. Hold the same camera position and wait for uploads to settle. Compare with
   **Control + Shift + 6** while the game is in front, or use the card.

Selecting **Original** suspends replacement after the next mode poll. The
running process keeps its driver, allocated textures and cache for quick
comparison. When textures, frame generation and background mode are all off,
the next launch in this environment restores Vela's saved Wine D3D9 module.
An unknown replacement is left alone. The game files stay in place.

### Build

The [normal release build](../README.md#building) includes both drivers.
It checks pinned source revisions and digests, compiles against the Cargo
lockfile and verifies the Windows modules. See the [mtld3d changes](../assets/mtld3d-Texture.patch),
[window driver changes](../assets/winemac-background.patch) and
[license notices](../THIRD_PARTY.md). Mach9 retains its upstream signature.

For isolated testing only, create a second app beside its own **Test Data**
directory. The testing host does not register document types or services,
run the updater or use your normal library. Only this build accepts the
unattended preview option above. From a clean checkout, run

~~~sh
./build.sh release
mkdir -p build/lab
python3 -B tools/deps.py --unpack-compiler build/lab/compiler
layer="build/Vela.app/Contents/Resources/TextureLayer/aarch64-unix"
TEYRA="$PWD/build/lab/compiler/bin/teyra" tools/texture-lab.sh \
  build/Vela.app "$layer/mtld3d.so" packages/mtld3d.tar.xz \
  "build/lab/Vela MetalFX.app" "$layer/winevela.so"
~~~

For that build, import a dedicated copy of your local game from
**Test Data/Library/Application Support/Vela/Games**. Check Windows Documents
links before using a cloned environment. Keep saves and private library data
separate from the distributed sources.

### Pipeline and limits

The layer intercepts full level-zero uploads from shared staging buffers and
tracks whole texture copies. Candidates are static mipmapped BC1, BC2 or BC3
images with power-of-two sides from 64 to 1024 and an aspect ratio up to 4:1.
Transparency, flat masks and likely normal maps are filtered heuristically.
Dynamic updates invalidate a candidate. Classification can miss some material
maps, and generated detail can soften or change a texture.

A utility queue applies Apple's [VideoToolbox super-resolution model](https://developer.apple.com/videos/play/wwdc2025/300/)
to still images at 4× using 256-pixel tiles with 16 pixels of border context.
It resolves the output to 2×, validates color and structure, builds all mip levels
and publishes both linear and sRGB texture views. The game keeps its original
resources. The texture option substitutes only fragment sampling. It leaves the selected
frame scale and the game's graphics settings alone.

- Source staging is capped at 128 MiB. Replacement texture storage is capped
  at 1/64 of physical memory, clamped to 128–768 MiB. These are separate budgets,
  excluding model workspaces, transient allocations and the game itself.
- Derived images are cached by content, format, dimensions and model revision.
  The cache limit is 512 MiB per card. New writes stop below 3 GiB free.
  Exit the game before clearing its **Maps** directory to force a cold run.
- The mode file and session counters live in **TextureLab** in the Vela data directory.
  Generated and cached are counts of completed loads, active counts recently used
  maps, and replaced counts fragment bindings. A map can be bound many times.
  The driver saves no screenshots. A development-only capture harness was used
  for local A/B/A comparisons and is excluded from this build.

### Checks

~~~sh
lab="build/lab/Vela MetalFX.app"
"$lab/Contents/MacOS/Vela" --self-test
python3 -B tests/texture_profiles.py "$lab"
xcrun clang -O2 -Wall -Wextra -Werror -fobjc-arc -fblocks -mmacosx-version-min=27.0 \
  -framework Foundation -framework Metal -framework CoreMedia -framework CoreVideo \
  -framework VideoToolbox -framework AppKit -framework QuartzCore -framework MetalFX \
  tests/texture_lab.m -o build/lab/test-textures
build/lab/test-textures
xcrun clang -O3 -Wall -Wextra -Werror -fobjc-arc -fblocks -mmacosx-version-min=27.0 \
  -framework Foundation -framework Metal -framework QuartzCore \
  tests/interpolation.m -o build/lab/test-interpolation
build/lab/test-interpolation
~~~

On a machine with the model ready, run the additional checks in a new local directory.

~~~sh
python3 -B tests/texture_profiles.py "$lab" --require-model --require-spatial
trial="$(mktemp -d "$PWD/build/lab/fixture.XXXXXXXX")/TextureLab/Fixture"
mkdir -p "$trial"
build/lab/test-textures "$trial" frames
build/lab/test-textures "$trial" cold
build/lab/test-textures "$trial" warm
~~~

The live checks use synthetic images only. They verify model inference, cache
integrity, mipmaps and sRGB, shared surfaces, memory pressure, replacement
switching and invalidation. The warm check deliberately corrupts a test entry.
Use a fresh fixture for the next pair of runs.
