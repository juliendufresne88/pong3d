#!/bin/bash
set -u
echo "=== 03-FOULE COPIE ISOLÉE $(date) ==="
SEC=/Users/juliendufresne/Pong3D/contrib/sections-20261130/03-foule
DEST="$SEC/copie-test"
mkdir -p "$DEST"
echo "--- rsync (exclut .build, _tmp-mousse, wip, démo v1, captures, contrib) ---"
rsync -a \
  --exclude '.build' \
  --exclude '_tmp-mousse' \
  --exclude 'macos/wip' \
  --exclude 'macos/Pong 3D.app' \
  --exclude 'captures' \
  --exclude 'contrib' \
  --exclude '.v2-staging' \
  --exclude '_integration' \
  /Users/juliendufresne/Pong3D/ "$DEST/"
echo RSYNC_EXIT=$?
echo "--- applique patch.diff sur la copie seulement ---"
patch -p1 -d "$DEST" < "$SEC/patch.diff"
echo PATCH_APPLY_COPY=$?
echo "--- makeSectionContext présent? ---"
if grep -R --include='*.swift' -n 'func makeSectionContext' "$DEST/macos"; then
  echo "DEFINITION_TROUVEE"
  echo STUB_ADDED=0
else
  echo "DEFINITION ABSENTE — ajout d un stub local à la copie"
  cat > "$DEST/macos/Sources/Pong3D/FouleMakeContextStub.swift" << 'STUB'
import CPong3D
import Foundation
import Metal
import simd

/// Stub uniquement pour la copie de test de la section 03 (l'intégrateur fournit la vraie fonction).
extension MetalRenderer {
    func makeSectionContext(game: UnsafeMutablePointer<PgGame>, bv: PgView, dt: Float, beat: Float,
                            eye: [Float], tgt: [Float], vp: float4x4, W: Float, H: Float,
                            accent: SIMD3<Float>, accent2: SIMD3<Float>) -> SectionContext {
        var ai = Int(pg_arena_current(game))
        if let cur = arenaBrowseCursor(game, bv) {
            if let ident = arenaId(forCursor: arenaSlideTo, game: game) {
                ai = ident
            } else {
                ai = -1
            }
        } else if ai < 0 || ai >= Int(PG_ARENA_COUNT) {
            ai = -1
        }
        let info = SectionContext.arenaInfo(ai)
        var ox: Float = 0
        var al: Float = 1
        if arenaBrowseCursor(game, bv) != nil, arenaSlide < 0.999 {
            let ease = arenaSlide * arenaSlide * (3 - 2 * arenaSlide)
            let span: Float = 36
            ox = arenaSlideDir * span * (1 - ease)
            al = 0.35 + 0.65 * ease
        }
        return SectionContext(
            game: game, bv: bv, phase: bv.phase, arena: ai,
            arenaName: info.0, region: info.1, country: info.2, flag: info.3,
            style: info.4, condition: info.5, kit: info.6, seed: info.7,
            arenaOffsetX: ox, arenaAlpha: al,
            world: Int(bv.world), time: bv.time_sec, dt: dt, beat: beat,
            eye: SIMD3<Float>(eye[0], eye[1], eye[2]),
            target: SIMD3<Float>(tgt[0], tgt[1], tgt[2]),
            viewProj: vp, screen: SIMD2<Float>(W, H),
            accent: accent, accent2: accent2,
            uniforms: uniforms
        )
    }
}
STUB
  echo STUB_ADDED=1
fi
echo "=== MAKE TEST (copie) ---"
make -C "$DEST/core" test
echo MAKE_EXIT=$?
echo "=== SWIFT BUILD (copie) ---"
(cd "$DEST" && swift build -c release --product Pong3D)
echo SWIFT_EXIT=$?
echo ISOLATED_DONE
