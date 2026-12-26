#!/bin/zsh -f
set -euo pipefail
cd "$(dirname "$0")/.."
# Optional foreground smoke test, separate from the unattended suite.
[[ -e "build/InstallerLab/Library/Application Support/Vela/Bottles/Metal/system.reg" ]] || tools/test-install.sh
x86_64-w64-mingw32-gcc tests/dialogs.c -o "build/InstallerLab/Panel cancel.exe" -municode -mwindows -Os -s -lole32 -luuid -lcomdlg32 -lcomctl32
"build/Vela Lab.app/Contents/MacOS/Vela" --check-panels
"build/Vela Lab.app/Contents/MacOS/Vela" --check-panels --game
