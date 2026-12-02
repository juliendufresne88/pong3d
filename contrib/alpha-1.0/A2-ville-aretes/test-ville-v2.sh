#!/bin/bash
# Test autonome de 05-ville v2 : extrait VILLE-GEN de SectionVille.swift, compile avec
# TestVilleV2.swift (swiftc -O), exécute. Argument facultatif : dossier de l'image PNG.
# N'écrit que dans un dossier temporaire (et l'image dans le dossier donné).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp -d /tmp/ville-v2-test.XXXXXX)"
{ printf 'import Foundation\nimport Metal\nimport simd\n'
  sed -n '/^\/\/ >>> VILLE-GEN/,/^\/\/ <<< VILLE-GEN/p' "$here/SectionVille.swift"; } > "$tmp/VilleGen.swift"
cp "$here/TestVilleV2.swift" "$tmp/main.swift"   # le code de haut niveau doit être dans main.swift
swiftc -O -swift-version 5 -o "$tmp/test-ville-v2" "$tmp/VilleGen.swift" "$tmp/main.swift"
"$tmp/test-ville-v2" "${1:-$tmp}"
