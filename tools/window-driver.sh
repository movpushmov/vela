#!/bin/zsh -f
# Build only the altered Unix window driver. Headers and sources come
# from the Mach9 Wine revision, under LGPL-2.1-or-later.
set -euo pipefail
if (( $# != 3 )); then
    print -u2 "Usage: tools/window-driver.sh Wine-checkout Vela.app empty-work-directory"
    exit 2
fi
upstream="$1:A"
base="$2:A"
work="$3:a"
cd "$0:A:h:h"
repo=$PWD
runtime="$base/Contents/Resources/wine/lib/wine/aarch64-unix"
revision=ba2c1c0c41e0c9d615c69dd25456b592c42849b7
[[ ! -e "$work" && ! -L "$work" ]]
[[ "$(shasum -a 256 "$runtime/winemac.so" | cut -d' ' -f1)" == 42ffb15838e4657eb2d0a7457f12c9bf3f1c958ef7051d2e21c8dc9ab5fea4a9 ]]
codesign --verify --deep --strict "$base/Contents/Resources/wine/wine.app"
mkdir -p "$work/obj" "$work/include"
if [[ "$1" == --cached ]]; then
    python3 -B tools/graphics.py --unpack winemac --output "$work/source"
else
    [[ "$(git -C "$upstream" rev-parse HEAD)" == "$revision" ]]
    mkdir "$work/source"
    git -C "$upstream" archive "$revision" include dlls/winemac.drv COPYING.LIB LICENSE | tar -x -C "$work/source"
fi
(cd "$work/source" && patch --batch -p1 < "$repo/assets/winemac-background.patch")
headers="$work/source/include"
src="$work/source/dlls/winemac.drv"
python3 -B tests/window_pointer.py "$src"
# This Objective-C/C target has no optional Unix configure features.
# The driver includes only Wine IDL, Wine headers and the Apple SDK.
printf '#ifndef __WINE_CONFIG_H\n#define __WINE_CONFIG_H\n#endif\n' > "$work/include/config.h"
for file in comcat docobj exdisp msxml oaidl objectarray objidl objidlbase ocidl oleidl propidl \
            propsys servprov shldisp shobjidl shobjidl_core shtypes structuredquerycondition \
            unknwn urlmon wtypes wtypesbase; do
    x86_64-w64-mingw32-widl -m64 --nostdinc -I"$headers" -D__WINESRC__ \
        -h "$headers/$file.idl" -o "$work/include/$file.h"
done
cd "$work/obj"
# dllmain.c belongs to the original PE driver, which is kept intact.
sources=("$src"/*.m)
for file in "$src"/*.c; do
    if [[ "$file:t" != dllmain.c ]]; then sources+=("$file"); fi
done
xcrun clang -target arm64-apple-macosx27.0 -O3 -fblocks -fvisibility=hidden -fno-strict-aliasing \
    -DNDEBUG -D_REENTRANT -D__WINESRC__ -DWINE_UNIX_LIB -Wno-deprecated-declarations \
    -ffile-prefix-map="$work/source=wine" -ffile-prefix-map="$HOME=builder" \
    -I"$work/include" -I"$headers" -I"$src" -c "$sources[@]"
xcrun clang -target arm64-apple-macosx27.0 -dynamiclib -Wl,-install_name,@rpath/winemac.so \
    -Wl,-rpath,@loader_path/ -o "$work/winemac.so" ./*.o "$runtime/ntdll.so" "$runtime/win32u.so" \
    -framework Accelerate -framework AppKit -framework Carbon -framework Foundation \
    -framework GameController -framework IOKit -framework IOSurface -framework Metal \
    -framework OpenGL -framework QuartzCore -framework Security
xcrun strip -S -x "$work/winemac.so"
diff -u <(nm -gUj "$runtime/winemac.so") <(nm -gUj "$work/winemac.so")
codesign --force --sign - --timestamp=none "$work/winemac.so"
codesign --verify --strict "$work/winemac.so"
python3 -B - "$work/winemac.so" "$repo/tools" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0,sys.argv[2])
from resources import check_paths
check_paths(Path(sys.argv[1]))
PY
print "Ready: $work/winemac.so"
