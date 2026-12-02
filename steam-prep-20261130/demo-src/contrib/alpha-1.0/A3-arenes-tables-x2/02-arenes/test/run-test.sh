#!/bin/bash
# Compile et lance le test isolé de la section 02 (n'écrit que dans /tmp).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT=/tmp/pong-latannante-x2-test-02
mkdir -p "$OUT"
awk '/ARENES-PURE-BEGIN/{f=1} f{print} /ARENES-PURE-END/{f=0}' "$HERE/../SectionArenes.swift" > "$OUT/arenes_pure.swift"
sed -i '' '1i\
import simd
' "$OUT/arenes_pure.swift"
cp "$HERE/main.swift" "$OUT/main.swift"
swiftc -O -o "$OUT/test02" "$OUT/arenes_pure.swift" "$OUT/main.swift"
"$OUT/test02"
