#!/bin/bash
# Compile et lance le test isolé de la section 08 (n'écrit que dans /tmp).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT=/tmp/pong-latannante-x2-test-08
mkdir -p "$OUT"
awk '/TABLES-PURE-BEGIN/{f=1} f{print} /TABLES-PURE-END/{f=0}' "$HERE/../SectionTables.swift" > "$OUT/tables_pure.swift"
sed -i '' '1i\
import simd
' "$OUT/tables_pure.swift"
cp "$HERE/main.swift" "$OUT/main.swift"
swiftc -O -o "$OUT/test08" "$OUT/tables_pure.swift" "$OUT/main.swift"
"$OUT/test08"
