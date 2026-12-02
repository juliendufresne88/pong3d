#!/bin/bash
set -u
echo "=== A4-FOULE-X2 $(date) ==="
SEC=/Users/juliendufresne/Pong3D/contrib/alpha-1.0/A4-foule-x2
SRC=/Users/juliendufresne/Pong3D
chmod 0700 "$SEC"
echo "--- genere patch.diff via copies (originaux intacts) ---"
GEN="$SEC/gen-patch"
mkdir -p "$GEN/a/macos/Sources/Pong3D" "$GEN/b/macos/Sources/Pong3D"
cp -p "$SRC/macos/Sources/Pong3D/SectionFoule.swift" "$GEN/a/macos/Sources/Pong3D/SectionFoule.swift"
cp -p "$SEC/SectionFoule.swift" "$GEN/b/macos/Sources/Pong3D/SectionFoule.swift"
(cd "$GEN" && diff -ruN a b) > "$SEC/patch.diff"
echo PATCH_DIFF_EXIT=$?
wc -l "$SEC/patch.diff"
echo "--- git apply --check (arbre principal, aucune ecriture) ---"
git apply --check --verbose "$SEC/patch.diff"
echo GIT_APPLY_CHECK=$?
echo "--- patch --dry-run -p1 ---"
patch --dry-run -p1 -d "$SRC" < "$SEC/patch.diff"
echo PATCH_DRY_RUN=$?
echo "--- SHA ---"
shasum -a 256 "$SEC/SectionFoule.swift" "$SEC/README.md" "$SEC/patch.diff"
echo "=== RSYNC /tmp/pong-mousse-a4-foule ==="
DEST=/tmp/pong-mousse-a4-foule
mkdir -p "$DEST"
rsync -a \
  --exclude '.build' \
  --exclude '_tmp-mousse' \
  --exclude 'macos/wip' \
  --exclude 'macos/Pong 3D.app' \
  --exclude 'captures' \
  --exclude 'contrib' \
  --exclude '.v2-staging' \
  --exclude '_integration' \
  "$SRC/" "$DEST/"
echo RSYNC_EXIT=$?
echo "--- applique le nouveau SectionFoule sur la copie /tmp seulement ---"
cp -p "$SEC/SectionFoule.swift" "$DEST/macos/Sources/Pong3D/SectionFoule.swift"
echo "=== MAKE TEST (copie /tmp) ---"
make -C "$DEST/core" test
echo MAKE_EXIT=$?
echo "=== SWIFT BUILD (copie /tmp) ---"
(cd "$DEST" && swift build -c release --product Pong3D)
echo SWIFT_EXIT=$?
echo A4_DONE
