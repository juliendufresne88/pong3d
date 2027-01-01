#!/bin/bash
# Vérifie la pose Windows des drapeaux et des bandes contre la référence Mac.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p windows/build
gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
    -ffunction-sections -fdata-sections \
    -I windows/src -I core/include -I core/src \
    -o windows/build/test_rink \
    windows/tests/test_rink.c core/src/scene.c \
    -Wl,--gc-sections -lm
windows/build/test_rink
