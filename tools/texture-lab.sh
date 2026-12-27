#!/bin/zsh -f
# Package the opt-in host alongside an existing Vela build. The copy of
# Mach9 is verified separately and must keep its original signature.
set -euo pipefail
export MACOSX_DEPLOYMENT_TARGET=27.0 PYTHONDONTWRITEBYTECODE=1
if (( $# < 4 || $# > 5 )); then
    print -u2 "Usage: tools/texture-lab.sh Vela.app mtld3d.so mtld3d.tar.xz Output.app [winemac.so]"
    exit 2
fi
base="$1:A"
driver="$2:A"
archive="$3:A"
destination="$4:a"
windowDriver=""
if (( $# == 5 )); then windowDriver="$5:A"; fi
cd "$0:A:h:h"
[[ -d "$base" && -f "$driver" && -f "$archive" && ! -e "$destination" && ! -L "$destination" && "$destination" == *.app ]]
codesign --verify --deep --strict "$base"
codesign --verify --deep --strict "$base/Contents/Resources/wine/wine.app"
codesign -dv --verbose=2 "$base/Contents/Resources/wine/wine.app" 2>&1 | grep -Fx 'TeamIdentifier=WLKUUJD25W'
[[ "$(shasum -a 256 "$archive" | cut -d' ' -f1)" == 2fba6cc8849ae568341da6a8887352857026cd0608b3468d78cf1e8b51d196f5 ]]
# Compile into scratch space, then publish only the signed application.
stage=$(mktemp -d "$destination:h/.vela-textures.XXXXXXXX")
# A partial Wine copy can occupy nearly a gigabyte. Clean only the
# private directory this invocation created, including on build errors.
stageIdentity=$(stat -f '%d:%i' "$stage")
function retire_lab_stage() {
    if [[ -d "$stage" && ! -L "$stage" && "$stage:h" == "$destination:h" &&
          "$stage:t" == .vela-textures.???????? &&
          "$(stat -f '%d:%i' "$stage")" == "$stageIdentity" ]]; then
        rm -rf -- "$stage"
    fi
}
trap 'retire_lab_stage' EXIT
app="$stage/Vela MetalFX.app"
c="$app/Contents"
r="$c/Resources"
l="$r/TextureLayer"
t="${TEYRA:-$(command -v teyra)}"
"$t" check src/main.te
mkdir -p "$r" "$c/MacOS" "$c/Frameworks" "$l/aarch64-unix" "$l/i386-windows" "$l/native"
cp -cR "$base/Contents/Resources/wine" "$r/"
cp -cR "$base/Contents/Frameworks/Sparkle.framework" "$c/Frameworks/"
python3 -B - "$base" "$stage" "$app" <<'PY'
from pathlib import Path
import plistlib, sys
sys.path.insert(0, "tools")
from resources import bundle
base,stage,app = map(Path,sys.argv[1:])
data=plistlib.loads(Path("Info.plist").read_bytes())
data.update(CFBundleName="Vela MetalFX", CFBundleDisplayName="Vela MetalFX",
            CFBundleIdentifier="local.vela.metalfx", SUEnableAutomaticChecks=False)
for key in ("NSServices","CFBundleDocumentTypes","CFBundleURLTypes","UTImportedTypeDeclarations","UTExportedTypeDeclarations"):
    data.pop(key,None)
(app/"Contents/Info.plist").write_bytes(plistlib.dumps(data))
res=app/"Contents/Resources"
bundle(res,base/"Contents/Resources")
PY
tar -xOf "$archive" native/i386-windows/d3d9.dll > "$l/native/d3d9.dll"
tar -xOf "$archive" wine/i386-windows/mtld3d.dll > "$l/i386-windows/mtld3d.dll"
# Use a separate driver name. WINEDLLPATH alone cannot shadow a
# built-in mac driver and the signed Wine bundle must not be edited.
if [[ -n "$windowDriver" ]]; then
    codesign --verify --strict "$windowDriver"
    builtin="$r/wine/lib/wine"
    diff -u <(nm -gUj "$builtin/aarch64-unix/winemac.so") <(nm -gUj "$windowDriver")
    mkdir -p "$l/aarch64-windows"
    for arch in aarch64-windows i386-windows; do
        cp -X "$builtin/$arch/winemac.drv" "$l/$arch/winevela.drv"
    done
    cp -X "$windowDriver" "$l/aarch64-unix/winevela.so"
    codesign --verify --strict "$l/aarch64-unix/winevela.so"
fi
cp -X "$driver" "$l/aarch64-unix/mtld3d.so"
codesign --force --sign - --timestamp=none "$l/aarch64-unix/mtld3d.so"
python3 -B - "$r" "$stage/VelaDigests.h" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, "tools")
from resources import header
header(Path(sys.argv[1]), Path(sys.argv[2]))
PY
xcrun clang -O2 -target arm64-apple-macosx27.0 -dynamiclib -fobjc-arc -fblocks \
    -Wno-incompatible-pointer-types -I"$stage" -DVELA_TEXTURE_LAB=1 -framework AppKit \
    -framework UniformTypeIdentifiers -framework Carbon -framework WebKit -framework ImageIO \
    -framework VideoToolbox -framework Metal -framework MetalFX -F"$c/Frameworks" -framework Sparkle -Wl,-rpath,@loader_path \
    -install_name @rpath/VelaPlatform.dylib native/Platform.m -o "$c/Frameworks/VelaPlatform.dylib"
python3 -B tools/link.py "$t" "$c/MacOS/Vela"
python3 -B - "$c" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, "tools")
from resources import check_paths
for name in ("Info.plist","MacOS/Vela","Frameworks/VelaPlatform.dylib",
             "Resources/TextureLayer/aarch64-unix/mtld3d.so"):
    check_paths(Path(sys.argv[1]) / name)
window = Path(sys.argv[1]) / "Resources/TextureLayer/aarch64-unix/winevela.so"
if window.exists():
    check_paths(window)
PY
codesign --force --sign - --timestamp=none "$c/Frameworks/VelaPlatform.dylib"
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict "$app"
codesign --verify --deep --strict "$r/wine/wine.app"
"$c/MacOS/Vela" --self-test
[[ ! -e "$destination" && ! -L "$destination" ]]
mv "$app" "$destination"
unlink "$stage/VelaDigests.h"
rmdir "$stage"
trap - EXIT
print "Ready: $destination"
