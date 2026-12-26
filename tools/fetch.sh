#!/bin/zsh -f
set -euo pipefail
cd "${0:A:h:h}"
exec python3 -B tools/deps.py "$@"
