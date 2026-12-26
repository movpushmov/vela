#!/bin/zsh -f
# Package the opt-in host alongside an existing Vela build. The copy of
# Mach9 is verified separately and must keep its original signature.
set -euo pipefail
export MACOSX_DEPLOYMENT_TARGET=27.0 PYTHONDONTWRITEBYTECODE=1
if (( $# != 4 )); then
    print -u2 "Usage: tools/texture-lab.sh Vela.app mtld3d.so mtld3d.tar.xz Output.app"
    exit 2
fi
base="$1:A"
driver="$2:A"
archive="$3:A"
destination="$4:a"
cd "$0:A:h:h"
[[ -d "$base" && -f "$driver" && -f "$archive" && ! -e "$destination" && ! -L "$destination" && "$destination" == *.app ]]
codesign --verify --deep --strict "$base"
codesign --verify --deep --strict "$base/Contents/Resources/wine/wine.app"
codesign -dv --verbose=2 "$base/Contents/Resources/wine/wine.app" 2>&1 | grep -Fx 'TeamIdentifier=WLKUUJD25W'
[[ "$(shasum -a 256 "$archive" | cut -d' ' -f1)" == 2fba6cc8849ae568341da6a8887352857026cd0608b3468d78cf1e8b51d196f5 ]]
# Compile into scratch space, then publish only the signed application.
stage=$(mktemp -d "$destination:h/.vela-textures.XXXXXXXX")
app="$stage/Vela Texture Lab.app"
c="$app/Contents"
r="$c/Resources"
l="$r/TextureLayer"
t="$(command -v teyra)"
"$t" check src/main.te
mkdir -p "$r" "$c/MacOS" "$c/Frameworks" "$l/aarch64-unix" "$l/i386-windows" "$l/native"
cp -cR "$base/Contents/Resources/wine" "$r/"
cp -cR "$base/Contents/Frameworks/Sparkle.framework" "$c/Frameworks/"
python3 -B - "$base" "$stage" "$app" <<'PY'
from pathlib import Path
import plistlib, sys
sys.path.insert(0, "tools")
from resources import bundle, header
base,stage,app = map(Path,sys.argv[1:])
data=plistlib.loads(Path("Info.plist").read_bytes())
data.update(CFBundleName="Vela Texture Lab", CFBundleDisplayName="Vela Texture Lab",
            CFBundleIdentifier="local.vela.texturelab", SUEnableAutomaticChecks=False)
for key in ("NSServices","CFBundleDocumentTypes","CFBundleURLTypes","UTImportedTypeDeclarations","UTExportedTypeDeclarations"):
    data.pop(key,None)
(app/"Contents/Info.plist").write_bytes(plistlib.dumps(data))
res=app/"Contents/Resources"
bundle(res,base/"Contents/Resources")
header(res,stage/"VelaDigests.h")
PY
tar -xOf "$archive" native/i386-windows/d3d9.dll > "$l/native/d3d9.dll"
tar -xOf "$archive" wine/i386-windows/mtld3d.dll > "$l/i386-windows/mtld3d.dll"
cp -X "$driver" "$l/aarch64-unix/mtld3d.so"
codesign --force --sign - --timestamp=none "$l/aarch64-unix/mtld3d.so"
xcrun clang -O2 -target arm64-apple-macosx27.0 -dynamiclib -fobjc-arc -fblocks \
    -Wno-incompatible-pointer-types -I"$stage" -DVELA_TEXTURE_LAB=1 -framework AppKit \
    -framework UniformTypeIdentifiers -framework Carbon -framework WebKit -framework ImageIO \
    -framework VideoToolbox -F"$c/Frameworks" -framework Sparkle -Wl,-rpath,@loader_path \
    -install_name @rpath/VelaPlatform.dylib native/Platform.m -o "$c/Frameworks/VelaPlatform.dylib"
"$t" build src/main.te --prod --target arm64-apple-macosx27.0 -o "$stage/Vela"
cp -X "$stage/Vela" "$c/MacOS/Vela"
xcrun strip -S -x "$c/MacOS/Vela"
python3 -B - "$c" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, "tools")
from resources import check_paths
for name in ("Info.plist","MacOS/Vela","Frameworks/VelaPlatform.dylib",
             "Resources/TextureLayer/aarch64-unix/mtld3d.so"):
    check_paths(Path(sys.argv[1]) / name)
PY
codesign --force --sign - --timestamp=none "$c/Frameworks/VelaPlatform.dylib"
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict "$app"
codesign --verify --deep --strict "$r/wine/wine.app"
"$c/MacOS/Vela" --self-test
[[ ! -e "$destination" && ! -L "$destination" ]]
mv "$app" "$destination"
python3 -B - "$stage" <<'PY'
from pathlib import Path
import sys, shutil
stage=Path(sys.argv[1])
for name in ("Vela","VelaDigests.h"):
    (stage / name).unlink(missing_ok=True)
symbols=stage / "Vela.dSYM"
if not symbols.is_symlink() and (symbols / ".teyra-debug-bundle").is_file():
    shutil.rmtree(symbols)
if not any(stage.iterdir()):
    stage.rmdir()
PY
print "Ready: $destination"
