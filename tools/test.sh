#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h:h}"
./tools/lab.sh
python3 -B tests/texture_profiles.py "build/Vela Lab.app" --require-window
xcrun clang -O2 -Wall -Wextra -Werror -fobjc-arc -fblocks -mmacosx-version-min=27.0 \
  -framework Foundation -framework Metal -framework CoreMedia -framework CoreVideo \
  -framework VideoToolbox -framework AppKit -framework QuartzCore -framework MetalFX \
  tests/texture_lab.m -o build/test-textures
build/test-textures
app="$PWD/build/Vela Lab.app/Contents/MacOS/Vela"
"$app" --self-test
python3 tests/profiles.py
python3 tests/lab.py --reset-panels
"$app" --check-views
python3 tests/results.py
python3 tests/locales.py
if [[ "${1:-}" == --ui ]]; then exit 0; fi
"$app" --self-test --check-upgrade
"$app" --self-test --check-graphics
for route in compatibility metal; do
  if [[ "$route" == metal ]]; then
    python3 tests/lab.py --metal
    bottle=Metal
  else
    python3 tests/lab.py
    bottle=Staging
  fi
  prefix="$PWD/build/DeviceLab/Library/Application Support/Vela/Bottles/$bottle"
  mkdir -p "$prefix"
  if [[ ! -f "$prefix/system.reg" ]]; then
    WINEPREFIX="$prefix" WINEDEBUG=-all MVK_CONFIG_LOG_LEVEL=1 WINEDLLOVERRIDES='winemenubuilder.exe,mscoree,mshtml,winemac.drv=d' "build/Vela.app/Contents/Resources/wine/bin/wine" wineboot -i >"build/boot-$route.log" 2>&1
    for i in {1..200}; do
      [[ -f "$prefix/system.reg" ]] && break
      sleep .15
    done
    [[ -f "$prefix/system.reg" ]]
  fi
  "$app" --check-runtime
  log=build/DeviceLab/Library/Logs/Vela/devicetest/Wine.log
  grep -aq 'VelaDevice HRESULT=00000000' "$log"
  echo "Passed $route device creation"
  if [[ "$route" == compatibility ]]; then
    grep -aq 'dxgi = wined3d' "$log"
    grep -aq 'DeviceLab.*d3d11.dll' "$log"
  else
    grep -aq 'dxgi = dxmt' "$log"
  fi
  [[ ! -e build/DeviceLab/d3d11.dll && ! -e build/DeviceLab/d3d10core.dll ]]
  # A device alone can succeed even when the swap chain fails.
  if [[ "$route" == metal ]]; then
    python3 tests/lab.py --frames --metal
  else
    python3 tests/lab.py --frames
  fi
  : > "$log"
  "$app" --check-runtime
  grep -aq 'Verified pixel on frame 1$' "$log" || grep -aq 'Verified pixel on frame 1[[:space:]]' "$log"
  grep -aq 'Verified pixel on frame 10' "$log"
  grep -aq 'Present status 00000000' "$log"
  [[ ! -e build/DeviceLab/Presentation/d3d11.dll && ! -e build/DeviceLab/Presentation/d3d10core.dll ]]
  echo "Passed $route pixel readback and presentation"
done
python3 tests/lab.py

python3 tests/companions.py
python3 tests/automatic.py
./tools/test-install.sh
python3 tests/dialogs.py
python3 tests/dialogs.py --follow
