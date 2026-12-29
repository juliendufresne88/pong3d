#!/usr/bin/env python3
"""Intégrité du pack SFX ponctuel et des boucles de bus."""
from __future__ import annotations

import json
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AUDIO = ROOT / "assets" / "audio"
SFX = AUDIO / "sfx"
EXPECTED = [
    "pong3d/frappe_raquette.wav",
    "pong3d/rebond_mur_bande.wav",
    "pong3d/rebond_table.wav",
    "pong3d/filet.wav",
    "pong3d/but_point.wav",
    "pong3d/service.wav",
    "pong3d/foule_ovation.wav",
    "pong3d/victoire_match.wav",
    "pong3d/intro_pong.wav",
    "nibbles3d/pomme_collecte.wav",
    "nibbles3d/collision_mort.wav",
    "nibbles3d/niveau_nibbles.wav",
    "nibbles3d/bonus_apparition.wav",
    "nibbles3d/deplacement_serpent.wav",
    "commun/menu_clic.wav",
    "commun/menu_selection.wav",
    "commun/pause.wav",
    "commun/game_over.wav",
    "commun/record_nouveau.wav",
    "commun/victoire.wav",
    "commun/intro_cinematique_impact.wav",
]
FORBIDDEN_BUS = ["sfx-hit.wav", "crowd-bed.wav", "vocal-bus.wav"]


def fail(msg: str) -> None:
    print("échec :", msg, file=sys.stderr)
    raise SystemExit(1)


def check_wav(path: Path) -> None:
    if not path.is_file():
        fail(f"WAV manquant : {path}")
    with wave.open(str(path), "rb") as w:
        if w.getnchannels() not in (1, 2):
            fail(f"{path.name} : canaux {w.getnchannels()}")
        if w.getsampwidth() != 2:
            fail(f"{path.name} : largeur {w.getsampwidth()} (PCM 16 bits attendu)")
        if w.getframerate() < 8000:
            fail(f"{path.name} : fréquence {w.getframerate()}")
        if w.getnframes() <= 0:
            fail(f"{path.name} : aucune trame")


def main() -> None:
    manifest = (AUDIO / "manifest.txt").read_text(encoding="utf-8")
    if "sfx-hit sfx-hit.wav sfx" not in manifest:
        fail("manifest.txt ne déclare plus la boucle sfx-hit")
    if "crowd-bed crowd-bed.wav crowd" not in manifest:
        fail("manifest.txt ne déclare plus la boucle crowd-bed")
    intro_lines = [ln for ln in manifest.splitlines() if ln.startswith("intro-bed ")]
    if len(intro_lines) != 1 or not intro_lines[0].endswith(" 0"):
        fail("intro-bed doit rester non bouclé (loop = 0)")
    for name in FORBIDDEN_BUS:
        if (AUDIO / name).exists():
            fail(f"{name} ne doit pas exister : ce serait une boucle de bus")
        if (SFX / name).exists():
            fail(f"sfx/{name} interdit")
    wavs = sorted(p.relative_to(SFX).as_posix() for p in SFX.rglob("*.wav"))
    if wavs != sorted(EXPECTED):
        fail(f"inventaire SFX inattendu : {wavs}")
    for rel in EXPECTED:
        check_wav(SFX / rel)
    intro = AUDIO / "intro-bed.wav"
    check_wav(intro)
    src = SFX / "pong3d" / "intro_pong.wav"
    if intro.read_bytes() != src.read_bytes():
        fail("intro-bed.wav doit être la copie non bouclée de pong3d/intro_pong.wav")
    meta = json.loads((SFX / "manifest_sfx.json").read_text(encoding="utf-8"))
    if meta.get("nombre") != 21 or len(meta.get("effets", [])) != 21:
        fail("manifest_sfx.json doit lister exactement 21 effets")
    ids = [e["id"] + ".wav" for e in meta["effets"]]
    if sorted(ids) != sorted(EXPECTED):
        fail("manifest_sfx.json ne correspond pas aux 21 WAV")
    print("intégrité SFX : OK (21 WAV PCM, boucles de bus intactes)")


if __name__ == "__main__":
    main()
