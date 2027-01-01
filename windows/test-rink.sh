#!/bin/bash
# Vérifie la pose Windows des drapeaux et des bandes contre la référence Mac.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p windows/build
gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
    -I windows/src -I core/include \
    -o windows/build/test_rink \
    windows/tests/test_rink.c -lm
windows/build/test_rink
