#!/bin/bash
# Test autonome de la section 05-ville : extrait la partie pure (VILLE-GEN) de
# SectionVille.swift, la compile avec TestVille.swift (swiftc -O) et l'exécute.
# N'écrit que dans un dossier temporaire ; ne touche à aucune source du projet.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp -d /tmp/ville-test.XXXXXX)"
sed -n '/^\/\/ >>> VILLE-GEN/,/^\/\/ <<< VILLE-GEN/p' "$here/SectionVille.swift" > "$tmp/VilleGen.swift"
{ printf 'import Foundation\nimport simd\n'; cat "$tmp/VilleGen.swift"; } > "$tmp/VilleGenSimd.swift"
cp "$here/TestVille.swift" "$tmp/main.swift"   # le code de haut niveau doit être dans main.swift
swiftc -O -swift-version 5 -o "$tmp/test-ville" "$tmp/VilleGenSimd.swift" "$tmp/main.swift"
"$tmp/test-ville"
