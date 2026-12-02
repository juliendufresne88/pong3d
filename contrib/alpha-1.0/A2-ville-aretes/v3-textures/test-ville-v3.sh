#!/bin/bash
# Test autonome de 05-ville v3 : extrait VILLE-GEN de SectionVille.swift, compile avec
# TestVilleV3.swift (swiftc -O), exécute. Argument facultatif : dossier de l'image PNG.
# N'écrit que dans un dossier temporaire (et l'image dans le dossier donné).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp -d /tmp/ville-v3-test.XXXXXX)"
{ printf 'import Foundation\nimport Metal\nimport MetalKit\nimport simd\n'
  sed -n '/^\/\/ >>> VILLE-GEN/,/^\/\/ <<< VILLE-GEN/p' "$here/SectionVille.swift"; } > "$tmp/VilleGen.swift"
cp "$here/TestVilleV3.swift" "$tmp/main.swift"   # le code de haut niveau doit être dans main.swift
swiftc -O -swift-version 5 -o "$tmp/test-ville-v3" "$tmp/VilleGen.swift" "$tmp/main.swift"
"$tmp/test-ville-v3" "${1:-$tmp}"
