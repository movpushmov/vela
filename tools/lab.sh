#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h:h}"
[[ -x build/Vela.app/Contents/MacOS/Vela && -x build/Vela.app/Contents/Resources/wine/bin/wine ]] || ./build.sh dev
app="$PWD/build/Vela Lab.app"; c="$app/Contents"; bin="$c/MacOS/Vela"
mkdir -p "$c/MacOS" "$c/Resources" "$c/Frameworks"
python3 tests/lab.py
python3 -B tools/resources.py --lab build
ln -sfn "$PWD/build/Vela.app/Contents/Resources/wine" "$c/Resources/wine"
if [[ -L "$c/Resources/staging" ]]; then unlink "$c/Resources/staging"; fi
x86_64-w64-mingw32-gcc tests/frames.c -o "build/Lab/Vela Frames.exe" -O2 -ld3d11 -ldxgi -ldxguid -ld3dcompiler -lwinmm
x86_64-w64-mingw32-gcc tests/device.c -o build/DeviceLab/VelaDevice.exe -O2 -ld3d11
cp -X build/Vela.app/Contents/MacOS/Vela "$bin"
xcrun clang -Ibuild -DVELA_TEST -O2 -target arm64-apple-macosx27.0 -dynamiclib -fobjc-arc -fblocks -Wno-incompatible-pointer-types -framework AppKit -framework UniformTypeIdentifiers -framework Carbon -framework VideoToolbox -framework Metal -framework MetalFX -framework WebKit -framework ImageIO -install_name @rpath/VelaPlatform.dylib native/Platform.m -o "$c/Frameworks/VelaPlatform.dylib"
codesign --force --sign - --timestamp=none "$c/Frameworks/VelaPlatform.dylib"
codesign --force --sign - --timestamp=none "$app"
"$bin" --audit >/dev/null
