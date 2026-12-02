#!/bin/bash
# Compile seule la partie pure de A3Textures.swift (A3TEX-PURE) avec ce main, dans /tmp, et l'exécute.
set -e
D="$(cd "$(dirname "$0")" && pwd)"
W=/tmp/pong-latannante-x2-test-tex
mkdir -p "$W"
{ echo "import simd"; echo "import Foundation"; sed -n '/A3TEX-PURE-BEGIN/,/A3TEX-PURE-END/p' "$D/../A3Textures.swift"; } > "$W/pure.swift"
swiftc -O "$W/pure.swift" "$D/main.swift" -o "$W/a3tex-test"
"$W/a3tex-test"
