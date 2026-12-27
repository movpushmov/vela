#!/bin/zsh -f
# Build the altered Unix side only. The matching PE modules are taken
# from the upstream release. Never modify wine.app.
set -euo pipefail
if (( $# != 2 )); then
    print -u2 "Usage: tools/texture-driver.sh mtld3d-checkout empty-work-directory"
    exit 2
fi
upstream="$1:A"
work="$2:a"
cd "$0:A:h:h"
repo=$PWD
revision=19efe9cec6632602e7e5a94e6f2ac409082988fa
[[ ! -e "$work" && ! -L "$work" ]]
mkdir -p "$work"
if [[ "$1" == --cached ]]; then
    python3 -B tools/graphics.py --unpack mtld3d --output "$work/source"
else
    [[ "$(git -C "$upstream" rev-parse HEAD)" == "$revision" ]]
    mkdir "$work/source"
    git -C "$upstream" archive "$revision" | tar -x -C "$work/source"
fi
cmp licenses/mtld3d.txt "$work/source/LICENSE"
(cd "$work/source" && patch --batch -p1 < "$repo/assets/mtld3d-Texture.patch")
xcrun clang -target arm64-apple-macosx27.0 -fobjc-arc -fblocks -O3 -fvisibility=hidden \
    -Wall -Wextra -Werror -c native/texturelab/TextureLab.m -o "$work/TextureLab.o"
cd "$work/source/unix"
export GIT_CEILING_DIRECTORIES="$work"
export CFLAGS="-DNDEBUG -ffile-prefix-map=$HOME=builder"
export CXXFLAGS="$CFLAGS" MACOSX_DEPLOYMENT_TARGET=27.0
export CARGO_TARGET_DIR="$work/target"
# Keep the checkout and Cargo home out of panic locations in a distributable.
export CARGO_ENCODED_RUSTFLAGS="--remap-path-prefix=$HOME=builder"$'\x1f'"--remap-path-prefix=$work/source=mtld3d"
cargo +stable rustc --locked --offline --profile production --target aarch64-apple-darwin \
    -p mtld3d-unix --crate-type cdylib -- -C link-arg=-Wl,-install_name,@rpath/mtld3d.so \
    -C link-arg="$work/TextureLab.o" \
    -C link-arg=-Wl,-framework,Metal,-framework,VideoToolbox,-framework,Foundation,-framework,CoreVideo,-framework,CoreMedia,-framework,QuartzCore,-framework,AppKit
cp "$CARGO_TARGET_DIR/aarch64-apple-darwin/production/libmtld3d_unix.dylib" "$work/mtld3d.so"
xcrun strip -S -x "$work/mtld3d.so"
codesign --sign - --force --timestamp=none "$work/mtld3d.so"
codesign --verify --strict "$work/mtld3d.so"
python3 -B - "$work/mtld3d.so" "$repo/tools" "$work" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,sys.argv[2])
from resources import check_paths
path=Path(sys.argv[1])
check_paths(path)
if sys.argv[3].encode() in path.read_bytes():
    raise SystemExit("Private build directory in the graphics driver")
PY
print "Ready: $work/mtld3d.so"
