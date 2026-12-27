#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h:h}"
python3 -B tools/deps.py "$@"
exec python3 -B tools/graphics.py --fetch "$@"
