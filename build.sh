#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h}"
export MACOSX_DEPLOYMENT_TARGET=27.0
export PYTHONDONTWRITEBYTECODE=1
mode="${1:-release}"
case "$mode" in
  release|dev) ;;
  *) echo "Usage: ./build.sh [release|dev]" >&2; exit 2 ;;
esac
if [[ "$(uname -s)" != Darwin || "$(uname -m)" != arm64 ]]; then
  echo "Use a native arm64 macOS shell." >&2
  exit 1
fi
if (( ${$(sw_vers -productVersion)%%.*} < 27 )); then
  echo "The bundled Mach9 engine requires macOS 27 or later." >&2
  exit 1
fi
for program in python3 xcrun iconutil codesign curl patch meson ninja glslangValidator git cargo rustup x86_64-w64-mingw32-widl \
    i686-w64-mingw32-gcc x86_64-w64-mingw32-{gcc,g++,strip,ar,windres}; do
  if ! command -v "$program" >/dev/null; then
    echo "Missing tool: $program. See the build instructions in README.md." >&2
    exit 1
  fi
done
[[ ! -L build && ! -L build/Vela.app ]] || { echo "Invalid build directory" >&2; exit 1; }
mkdir -p build

# Keep the previous app intact if fetching, compilation or verification fails.
stage=$(mktemp -d "$PWD/build/.stage.XXXXXXXX")
trap '[[ -z "$stage" || "$stage" != "$PWD"/build/.stage.* ]] || rm -rf -- "$stage"' EXIT
# Use the local toolchain and its matching SDK. CI stays on a verified release.
if [[ -z "${TEYRA:-}" && -z "${CI:-}" ]] && (( $+commands[teyra] )); then
  export TEYRA="$commands[teyra]"
fi
tools/fetch.sh
if [[ -n "${TEYRA:-}" ]]; then
  t="$TEYRA"
else
  python3 -B tools/deps.py --unpack-compiler "$stage/compiler"
  t="$stage/compiler/bin/teyra"
fi
"$t" --version
"$t" check src/main.te
app="$stage/Vela.app"
c="$app/Contents"
bin="$c/MacOS/Vela"
mkdir -p "$c/MacOS" "$c/Resources" "$c/Frameworks" "$stage/Vela.iconset"
cp -X Info.plist "$c/"
tools/engines.sh "$stage"
tools/runtime.sh "$stage"
python3 -B tools/graphics.py --assemble "$stage"
mkdir -p "$stage/generated/licenses"
tar -xJf packages/Sparkle-2.11.1.tar.xz -C "$stage" ./Sparkle.framework ./LICENSE
mv "$stage/Sparkle.framework" "$c/Frameworks/"
mv "$stage/LICENSE" "$stage/generated/licenses/Sparkle.txt"
codesign --verify --deep --strict "$c/Frameworks/Sparkle.framework"
xcrun clang -Os -fobjc-arc -framework AppKit tools/icon.m -o "$stage/icon"
"$stage/icon" "$stage/Vela.iconset"
iconutil -c icns "$stage/Vela.iconset" -o "$stage/generated/AppIcon.icns"
python3 -B tools/resources.py "$stage"

xcrun clang -O2 -target arm64-apple-macosx27.0 -dynamiclib -fobjc-arc -fblocks \
    -Wno-incompatible-pointer-types -I"$stage" -framework AppKit -framework UniformTypeIdentifiers \
    -framework VideoToolbox -framework Metal -framework MetalFX \
    -framework Carbon -framework WebKit -framework ImageIO -F"$c/Frameworks" -framework Sparkle \
    -Wl,-rpath,@loader_path -install_name @rpath/VelaPlatform.dylib \
    native/Platform.m -o "$c/Frameworks/VelaPlatform.dylib"
if [[ "$mode" == release ]]; then
  python3 -B tools/link.py "$t" "$bin"
  python3 -B tools/resources.py --check "$app"
else
  "$t" build src/main.te --dev --target arm64-apple-macosx27.0 -o "$stage/Vela"
  cp -X "$stage/Vela" "$bin"
fi
plutil -lint "$c/Info.plist"
codesign --force --sign - --timestamp=none "$c/Frameworks/VelaPlatform.dylib"
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict "$app"
"$bin" --self-test
if [[ -d build/Vela.app ]]; then
  [[ -f build/Vela.app/Contents/MacOS/Vela ]] || { echo "Unexpected existing app" >&2; exit 1; }
  mv build/Vela.app "$stage/previous.app"
fi
if ! mv "$app" build/Vela.app; then
  [[ ! -d "$stage/previous.app" ]] || mv "$stage/previous.app" build/Vela.app
  exit 1
fi
echo "Ready: build/Vela.app"
