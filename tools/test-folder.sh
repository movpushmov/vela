#!/bin/zsh -f
set -euo pipefail
cd "$(dirname "$0")/.."
# Optional foreground test. Opens one empty directory in the Mac file viewer.
[[ -e "build/InstallerLab/Library/Application Support/Vela/Bottles/Metal/system.reg" ]] || tools/test-install.sh
x86_64-w64-mingw32-gcc tests/folders.c -o "build/InstallerLab/Open folder.exe" -municode -mwindows -Os -s -lole32
"build/Vela Lab.app/Contents/MacOS/Vela" --check-panels --folder
