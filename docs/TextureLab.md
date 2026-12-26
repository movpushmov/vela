# Vela Texture Lab

A local, opt-in experiment for Apple silicon on macOS 27. Build it as a separate app.
Its library, diagnostic logs, test environments and image cache live under the
**Test Data** directory next to the app. Keep the app beside that directory.
Do not publish either the library or the comparison captures. They contain local
paths, saves and game assets. The public sources contain no game data.

### Scope

The standard Vela build ignores the bundled recommendations. Texture Lab additionally
indexes [Compatibility.json](../assets/Compatibility.json) once per session.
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
Keep experiments in disposable copies. Do not add scripts, install locations,
account information, game resources or save data to the catalog.

### Build

Use a working [native Vela build](../README.md#building), Teyra on PATH, a recent
Xcode command-line toolchain, Git and rustup with stable Rust. Set TEYRA to use a
specific compiler executable. Like the release build, the Lab re-links the three
fresh Teyra objects without exporting path-bearing internal symbol names. The driver script
checks the exact upstream revision and license. It builds in a new directory
from the pinned Git tree using the Cargo lockfile and offline mode.

~~~sh
mkdir -p build/lab
git clone --branch v0.19.1 --depth 1 https://github.com/athei/mtld3d.git build/lab/mtld3d
cargo +stable fetch --locked --manifest-path build/lab/mtld3d/unix/Cargo.toml --target aarch64-apple-darwin
curl --fail --location --proto '=https' --proto-redir '=https' \
  https://github.com/athei/mtld3d/releases/download/v0.19.1/mtld3d.tar.xz \
  --output build/lab/mtld3d.tar.xz
tools/texture-driver.sh build/lab/mtld3d build/lab/driver
tools/texture-lab.sh build/Vela.app build/lab/driver/mtld3d.so \
  build/lab/mtld3d.tar.xz "build/lab/Vela Texture Lab.app"
~~~

The host verifies the signed base app and Mach9, checks the archive digest and
bundles the two matching upstream Windows modules. It signs the altered
[Unix layer](../assets/mtld3d-Texture.patch) and the separate app locally.
The embedded Wine app retains its original signature. See [credits](../THIRD_PARTY.md).
This experiment registers no document types or services and does not run the updater.
There is no release or signing workflow for this variant.

### Try it

1. Create a dedicated copy of your legally installed local game below
   **Test Data/Library/Application Support/Vela/Games**. Use the original EXE
   name. Import that copy into the Lab. Never point a Lab environment at
   a live save directory. Check Windows Documents links if cloning a prefix.
2. Use the default profile. In the eligible game card, click the texture badge
   above the title and choose **Original** or **Apple AI ×2**. The selected mode
   persists for this card. If the Apple image model is missing or unsupported,
   this build keeps the original textures. A different existing D3D9 wrapper
   in the game directory or an unrecognized environment DLL blocks preparation.
3. Start the game and stay in a playable scene for a few seconds. Compare the
   same camera position with **Control + Shift + 6** while the game is in front,
   or change modes from the game card. The first pass is asynchronous. Compare
   performance again after pending work has settled.

The only runtime DLL substitution is in the Lab environment. The known Wine
placeholder is backed up beside its registry before the matching native D3D9
module is installed. Selecting Original disables replacement at the next
presentation after polling. It retains the driver, already allocated resources and
the cache so that another switch does not require reloading the level.
Use the regular Vela app and your original library for an unmodified setup.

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
resources. Only fragment sampling is substituted. Render resolution, UI composition
and the game's graphics settings are unchanged. There is no frame reconstruction
or frame generation.

- Source staging is capped at 128 MiB. Replacement texture storage is capped
  at 1/64 of physical memory, clamped to 128–768 MiB. These are separate budgets,
  excluding model workspaces, transient allocations and the game itself.
- Derived images are cached by content, format, dimensions and model revision.
  The cache limit is 512 MiB per card. New writes stop below 3 GiB free.
  Exit the game before clearing its **Maps** directory to force a cold run.
- The mode file and session counters live in **TextureLab** under the Lab library.
  Generated and cached are counts of completed loads, active counts recently used
  maps, and replaced counts fragment bindings. A map can be bound many times.
  The driver saves no screenshots. A development-only capture harness was used
  for local A/B/A comparisons and is excluded from this build.

### Checks

~~~sh
lab="build/lab/Vela Texture Lab.app"
"$lab/Contents/MacOS/Vela" --self-test
python3 -B tests/texture_profiles.py "$lab"
xcrun clang -O2 -Wall -Wextra -Werror -fobjc-arc -fblocks -mmacosx-version-min=27.0 \
  -framework Foundation -framework Metal -framework CoreMedia -framework CoreVideo \
  -framework VideoToolbox tests/texture_lab.m -o build/lab/test-textures
build/lab/test-textures
~~~

On a machine with the model ready, run the additional checks in a new local directory.

~~~sh
python3 -B tests/texture_profiles.py "$lab" --require-model
trial="$(mktemp -d "$PWD/build/lab/fixture.XXXXXXXX")/TextureLab/Fixture"
mkdir -p "$trial"
build/lab/test-textures "$trial" cold
build/lab/test-textures "$trial" warm
~~~

The live checks use synthetic images only. They verify model inference, cache
integrity, mipmaps and sRGB, shared surfaces, memory pressure, replacement
switching and invalidation. The warm check deliberately corrupts a test entry.
Use a fresh fixture for the next pair of runs.
