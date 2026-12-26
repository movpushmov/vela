#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h:h}"
lab="$PWD/build/InstallerLab"
mkdir -p "$lab"
for i in 1 2 3 4; do
  x86_64-w64-mingw32-gcc tests/installer.c -DMODE=$i -o "$lab/Fixture $i.exe" -Os -s -municode -mwindows
done
prefix="$lab/Library/Application Support/Vela/Bottles/Metal"
if [[ ! -e "$prefix/system.reg" ]]; then
  mkdir -p "$prefix"
  WINEPREFIX="$prefix" WINEDEBUG=-all MVK_CONFIG_LOG_LEVEL=1 WINEDLLOVERRIDES='winemenubuilder.exe,mscoree,mshtml,winemac.drv=d' "build/Vela.app/Contents/Resources/wine/bin/wine" wineboot -i >build/install-boot.log 2>&1
  for i in {1..200}; do
    [[ -f "$prefix/system.reg" ]] && break
    sleep .15
  done
  [[ -f "$prefix/system.reg" ]]
fi
"build/Vela Lab.app/Contents/MacOS/Vela" --check-install
