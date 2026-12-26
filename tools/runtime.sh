#!/bin/zsh -f
# $1 is a fresh directory created by build.sh. Archives have already been verified.
set -euo pipefail
cd "${0:A:h:h}"
stage="${1:?need a staging directory}"
out="$stage/generated"
mkdir "$out"
export SOURCE_DATE_EPOCH=946684800
python3 -B tools/deps.py --unpack-helpers "$out"

# VelaRun drives 32-bit processes. The common-dialog host itself runs in 64 bits.
flags=(-municode -s -static -Wl,--no-insert-timestamp)
i686-w64-mingw32-gcc native/run.c -O2 "${flags[@]}" -o "$out/VelaRun.exe"
x86_64-w64-mingw32-gcc native/setup.c -Os "${flags[@]}" -mwindows -o "$out/VelaSetup.exe"

# Build only the D3D11 module. Keep DXGI in Wine and the stock D3D10 module.
scratch="$stage/dxvk"
mkdir -p "$scratch/source"
tar -xzf packages/dxvk-source.tar.gz -C "$scratch/source" --strip-components 1
(
  patchfile="$PWD/assets/DXVK-Fence.patch"
  cd "$scratch/source"
  patch -p1 -F 0 < "$patchfile"
  sysroot=$(x86_64-w64-mingw32-g++ -print-sysroot)
  args=-includecstdint
  if [[ -n "$sysroot" && "$sysroot" != / ]]; then
    args+=" -ffile-prefix-map=${(q)sysroot}=mingw"
  fi
  meson setup ../out --cross-file build-win64.txt --buildtype=release \
    -Dstrip=true -Denable_d3d9=false -Denable_d3d10=false -Denable_dxgi=false \
    "-Dcpp_args=$args" -Dcpp_link_args=-Wl,--no-insert-timestamp
  ninja -C ../out -j "${VELA_JOBS:-4}" src/d3d11/d3d11.dll
)
x86_64-w64-mingw32-strip --strip-unneeded -o "$out/VelaDXVK64.dll" "$scratch/out/src/d3d11/d3d11.dll"
