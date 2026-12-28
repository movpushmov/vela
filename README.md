<p align="center">
  <img src="docs/icon.png" width="88" height="88" alt="">
</p>

<h1 align="center">Vela</h1>

<p align="center">
  Windows games and apps on your <b>Apple silicon Mac</b>.<br>
  Build your library, pick a game and press <b>Play</b>.
</p>

<p align="center">
  <a href="Info.plist"><img src="https://img.shields.io/badge/source-2.9.0-f58250" alt="Vela 2.9.0"></a>
  <img src="https://img.shields.io/badge/macOS-27%2B-f58250" alt="macOS 27+">
  <a href="src"><img src="https://img.shields.io/badge/Teyra-arm64-f58250" alt="Teyra · arm64"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-f58250" alt="MIT"></a>
</p>

<p align="center">
  <a href="https://movpushmov.dev/vela/en/"><b>Website</b></a> ·
  <a href="#getting-started"><b>Get started</b></a> ·
  <a href="#building"><b>Build from source</b></a> ·
  <a href="#hotkeys">Hotkeys</a> ·
  <a href="CONTRIBUTING.md">Contribute</a>
</p>

<p align="center">
  <b>English</b> · <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  <img src="docs/library.en.png" width="900"
       alt="Vela groups games by store on the left. Orbital Dawn is selected on the right, with Play, Graph, Overlay and Configure below its cover.">
</p>

<p align="center">
  <sub>A sample Vela library with fictional games. Each title can have its own cover and icon.</sub>
</p>

Vela brings Windows Steam, Epic Games and standalone executables into one macOS window.
It uses [Mach9](https://github.com/athei/mach9) to run Windows programs and remembers
how to start each one. Use automatic settings across the library
and change them for just the titles that need it.

## Contents

- [Highlights](#highlights)
- [Getting started](#getting-started)
- [Features](#features)
- [Configuration](#configuration) · [Upgrading an environment](#upgrading-an-environment)
- [Hotkeys](#hotkeys)
- [Building](#building) · [Tests](#tests)
- [Project structure](#project-structure)
- [Source releases](#source-releases)
- [License and credits](#license-and-credits)

## Highlights

**Pick up where you left off.** Add an installed EXE or connect a Windows store client.
Vela keeps the program, its Wine environment and its launch options together. Vela leaves
frame rates uncapped by default.

**See where an installer will put your files.** Pick a folder on your Mac and see
the Windows path before opening the wizard. Vela passes it to supported installers.
If the wizard ignores it, copy the path into the destination field.

**Catch a stutter after it happens.** Press <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>3</kbd>
to save up to a minute of recent frame data. Open the report to see when frame times
spiked and how long the pauses lasted. Available measurements depend on the graphics backend.

## Getting started

Use a Mac with Apple silicon running **macOS 27 or later**, as required by
[Mach9 0.8.1](https://github.com/athei/mach9/releases/tag/v0.8.1).
For a new installation, open the **macOS arm64 DMG** from [Releases](https://github.com/movpushmov/vela/releases)
and drag **Vela.app** to **Applications**. Eject the disk image. For an older
release that only has a ZIP, extract the app first. Vela’s built-in updater
downloads the signed ZIP. Both formats include the Windows runtime.
The app is ad hoc signed without Apple notarization. macOS may warn on first launch.

1. Open **Vela** and choose **Add game**, or drag an installed `.exe` into the window.
2. For a setup program, use the **box** beside **Add game** and select the EXE or MSI.
   For a Windows Steam or Epic library, open **Stores** instead.
3. Select a title and press **Play**. Applications show **Launch**. For an available store
   game that is missing locally, choose **Install** and follow the client’s prompts.

You can make Vela the default app for `.exe` files. If you skip the first prompt,
the option stays in the sidebar.

## Features

**Library and stores**

- Search, filter by source, show favorites and group installed and available titles.
- Discover Windows store clients in Wine. Steam can also check your account on a Valve
  page through **Stores → Check account** to find games missing from the local cache. Native Mac store libraries stay separate.
- Pick a cover and an icon independently from Steam, Epic Games, GOG, the App Store
  or a local image. Choosing artwork leaves the launch target and store unchanged.
- Press **⌘L** and paste a `steam://joinlobby/` invitation to send it to Windows Steam.
  The system’s URL handler stays the same.

**Windows programs on macOS**

- Use native Open, Save and folder panels in supported programs. Custom dialogs may still
  use the program’s own UI. Open folders in the default macOS file manager.
- Attach companion EXEs to a program. Start a utility manually, with the main program
  after a delay, or only in a named launch mode. Companions share the program’s Wine environment.
- Check FPS and frame times in the overlay, then review saved reports outside the game.

**Graphics** appears on supported game cards. Vela includes a compatibility
catalog and MetalFX Spatial scaling for local Direct3D 9 games on compatible
Macs. The dedicated local Prototype profile also supports texture enhancement,
adaptive or paired frame generation and background play. Each option starts
off. Reports separate game FPS, added frames and display wait.
[Supported configurations and controls](docs/TextureLab.md)

## Configuration

The gear beside the Vela logo opens **Settings**. **System Default** uses the first
supported language in the macOS list on each launch. English is the fallback.
Select **English** or **Русский** and save to switch the interface immediately.
Games keep their own language settings.

**Updates.** Choose **Vela → Check for Updates…** or use the gear beside the logo.
You can turn off the daily check in Settings. Vela uses the latest stable GitHub
release and checks both the feed and the app archive with Sparkle. Close Windows
programs before confirming installation. Versions through 2.8.0 need one manual upgrade.

**Configure** applies to the selected program. Set arguments, environment, graphics,
frame cap and native dialogs there. Automatic graphics selection considers the program
and its environment. Available paths include mtld3d for Direct3D 9, DXMT and DXVK
for Direct3D 11, WineD3D and vkd3d-proton. Compatibility varies by program.

**Your data.** Vela stores the library, covers, Wine environments and performance
reports locally. Store sync and artwork searches contact their providers. Review logs,
launch arguments and reports before sharing them. Windows programs can access folders
exposed through Wine, so only run software you trust.

### Upgrading an environment

The first time a program needs an older 64-bit Intel Wine environment, Vela shows
the current path and proposed backup location. Close other programs that use the same
environment. Choose **Back Up and Update** or cancel to leave it untouched.

Vela updates an APFS clone and checks it before swapping the two directories.
The upgraded copy takes the original path. The previous environment stays beside it
as **Vela Backup …**. Open it from **Settings → Open latest environment backup**.
Files outside the environment, including linked folders, are outside the backup.

## Hotkeys

| Shortcut | Action |
| --- | --- |
| <kbd>⌘</kbd> <kbd>F</kbd> | Search the library |
| <kbd>⌘</kbd> <kbd>,</kbd> | Open Vela settings |
| <kbd>⌘</kbd> <kbd>L</kbd> | Open a Steam lobby invitation |
| <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>V</kbd> | Toggle the overlay |
| <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>1</kbd> | Show or hide FPS |
| <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>2</kbd> | Toggle detailed metrics |
| <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>3</kbd> | Save the last minute of available data |
| <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>4</kbd> | Start or stop a performance recording, up to 15 minutes |

In-game shortcuts are active while a tracked game is in front. If the overlay shortcut
is taken, Vela tries <kbd>⌃</kbd> <kbd>⇧</kbd> <kbd>5</kbd>.

## Building

Use a native arm64 shell on macOS 27 or later. With [Homebrew](https://brew.sh/),
install the build tools once.

~~~sh
xcode-select --install
brew install python meson ninja glslang mingw-w64 rustup
export PATH="$(brew --prefix rustup)/bin:$PATH"
rustup toolchain install stable --profile minimal
~~~

After the developer tools finish installing, run the following from the project root.

~~~sh
python3 -B tools/source.py --check
./build.sh release
open build/Vela.app
~~~

Allow several GiB of free space for [pinned dependencies](tools/deps.py),
the [graphics sources](tools/graphics.py) and build products. The first build
fetches two exact Git revisions and the dependencies in mtld3d’s Cargo.lock.
It checks SHA-256 digests and Mach9’s signature, compiles the helpers, DXVK
and graphics drivers, verifies arm64 support and signs the app locally.

- `./tools/fetch.sh` fills the local `packages` cache.
- `VELA_OFFLINE=1 ./build.sh release` requires a complete verified cache.
- Local builds use `teyra` from `PATH` with its matching SDK. Set `TEYRA` to choose another executable. CI and machines without a local compiler use the verified Teyra 0.106.0-preview.7 archive.

### Tests

~~~sh
python3 -B tests/source.py
python3 -B tools/locales.py
build/Vela.app/Contents/MacOS/Vela --self-test
./tools/test.sh --ui
~~~

Run `./tools/test.sh` for the full suite, including environment upgrades, graphics,
companions and installers. Vela Lab uses private test folders and synthetic libraries.
Some tests open windows. See [Contributing](CONTRIBUTING.md) for additional checks.

## Project structure

| Path | Purpose |
| --- | --- |
| [`site/`](site) | Bilingual website, texture comparison slider and automatic deployment |
| [`src/`](src) | Teyra application, library, launch plans and interface |
| [`native/`](native) | macOS bridge, Wine sessions, measurements and Windows helpers |
| [`assets/`](assets) | WebKit views, offline report and DXVK patch |
| [`locales/`](locales) | English and Russian messages and macOS descriptions |
| [`tools/`](tools) | Dependencies, icon generation, builds and packaging |
| [`tests/`](tests) | Vela Lab fixtures and integration tests |

## Source releases

~~~sh
python3 -B tools/source.py build/Vela-source.zip
shasum -a 256 build/Vela-source.zip
~~~

The archive includes only [listed files](tools/source.py). It excludes compiled
runtimes, downloaded packages, store data and local settings. Review the
[distribution notes](THIRD_PARTY.md#distribution-scope) before sharing an app bundle.

Maintainers can run [Release Vela](https://github.com/movpushmov/vela/actions/workflows/release.yml)
on demand. The default `test` mode builds, signs and verifies the update without
publishing. Choose `publish` to release it. See the [release guide](CONTRIBUTING.md#publishing).

## License and credits

Vela is by **movpushmov** and released under the [MIT License](LICENSE).
Mach9, Wine, FEX, DXMT, DXVK, Sparkle, SteamCMD and other components retain their own
licenses. See [third-party credits](THIRD_PARTY.md) for authors, sources and terms.
