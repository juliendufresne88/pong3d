#!/bin/bash
set -u
SEC=/Users/juliendufresne/Pong3D/contrib/sections-20261130/03-foule
echo "=== 03-FOULE CORRECTIF INT32 $(date) ==="
# conserve l'ancienne version, installe la corrigée (pas de suppression)
if [ ! -f "$SEC/SectionFoule.swift.avant-int32" ]; then
  cp -p "$SEC/SectionFoule.swift" "$SEC/SectionFoule.swift.avant-int32"
fi
cp -p "$SEC/SectionFoule.swift.int32" "$SEC/SectionFoule.swift"
echo "--- régénère patch.diff ---"
GEN="$SEC/gen-patch"
mkdir -p "$GEN/a/macos/Sources/Pong3D" "$GEN/b/macos/Sources/Pong3D"
cp -p /Users/juliendufresne/Pong3D/macos/Sources/Pong3D/PongSections.swift "$GEN/a/macos/Sources/Pong3D/PongSections.swift"
cp -p /Users/juliendufresne/Pong3D/macos/Sources/Pong3D/PongSections.swift "$GEN/b/macos/Sources/Pong3D/PongSections.swift"
cp -p "$SEC/SectionFoule.swift" "$GEN/b/macos/Sources/Pong3D/SectionFoule.swift"
python3 - <<'PY'
from pathlib import Path
p=Path("/Users/juliendufresne/Pong3D/contrib/sections-20261130/03-foule/gen-patch/b/macos/Sources/Pong3D/PongSections.swift")
t=p.read_text()
old="        s.append(contentsOf: [])\n"
new="        s.append(SectionFoule())\n"
if "s.append(SectionFoule())" in t:
    print("registre déjà SectionFoule dans la copie b (on garde)")
elif old in t:
    p.write_text(t.replace(old,new,1))
    print("registre mis à jour dans la copie b/")
else:
    raise SystemExit("motif registre introuvable")
PY
# conserve l'ancien patch
if [ ! -f "$SEC/patch.diff.avant-int32" ]; then
  cp -p "$SEC/patch.diff" "$SEC/patch.diff.avant-int32"
fi
(cd "$GEN" && diff -ruN a b) > "$SEC/patch.diff"
echo PATCH_DIFF_EXIT=$?
echo "--- git apply --check ---"
git apply --check --verbose "$SEC/patch.diff"
echo GIT_APPLY_CHECK=$?
echo "--- patch --dry-run ---"
patch --dry-run -p1 -d /Users/juliendufresne/Pong3D < "$SEC/patch.diff"
echo PATCH_DRY_RUN=$?
echo "--- met à jour la copie isolée (fichier seulement) ---"
cp -p "$SEC/SectionFoule.swift" "$SEC/copie-test/macos/Sources/Pong3D/SectionFoule.swift"
echo "--- SHA ---"
shasum -a 256 "$SEC/SectionFoule.swift" "$SEC/README.md" "$SEC/patch.diff"
echo "=== SWIFT BUILD (copie) ---"
(cd "$SEC/copie-test" && swift build -c release --product Pong3D)
echo SWIFT_EXIT=$?
echo FIX_DONE
