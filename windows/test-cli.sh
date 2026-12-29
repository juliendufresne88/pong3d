#!/bin/bash
# Tests unitaires du parseur d'arguments (Linux, sans Wine).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p windows/build
gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
    -I windows/src \
    -o windows/build/test_cli \
    windows/tests/test_cli.c windows/src/win_cli.c
windows/build/test_cli
