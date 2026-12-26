#!/bin/zsh -f
# Unpack only the pinned Apple silicon engine into the new application bundle.
set -euo pipefail
cd "${0:A:h:h}"
stage="${1:?need a staging directory}"
r="$stage/Vela.app/Contents/Resources"
[[ -d "$r" && ! -e "$r/wine" ]]
tar -xf packages/mach9.tar.xz -C "$r"
codesign --verify --deep --strict "$r/wine/wine.app"
codesign -dv --verbose=2 "$r/wine/wine.app" 2>&1 | grep -Fx 'TeamIdentifier=WLKUUJD25W'
test -x "$r/wine/bin/wine"
test -x "$r/wine/bin/wineserver"
