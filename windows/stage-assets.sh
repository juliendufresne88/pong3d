#!/bin/bash
# Copie les assets du paquet Windows a cote de l'exe et refuse un stage
# incomplet. Utilise par windows/package.sh (zip CI) et windows/pack-windows.sh
# (portable + installeur). pg_audio_fs.c cherche {dossier_exe}/assets/audio.
#
# Usage (racine du depot) :
#   bash windows/stage-assets.sh <dossier-stage>
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

STAGE="${1:-}"
if [ -z "$STAGE" ]; then
    echo "Usage : bash windows/stage-assets.sh <dossier-stage>" >&2
    exit 1
fi

need_asset() {
    if [ ! -e "$1" ]; then
        printf 'paquet incomplet : %s\n' "$1" >&2
        exit 1
    fi
}

copy_required_dir() {
    local src="$1"
    local dest="$2"
    if [ ! -d "$src" ]; then
        printf 'paquet incomplet : dossier source absent : %s\n' "$src" >&2
        exit 1
    fi
    mkdir -p "$(dirname "$dest")"
    rm -rf "$dest"
    cp -R "$src" "$dest"
    echo "Assets copies : $src"
}

mkdir -p "$STAGE/assets"

copy_required_dir assets/textures-cc0 "$STAGE/assets/textures-cc0"
copy_required_dir assets/hdri-cc0 "$STAGE/assets/hdri-cc0"
copy_required_dir assets/fonts "$STAGE/assets/fonts"
copy_required_dir assets/planete "$STAGE/assets/planete"
copy_required_dir assets/drinks "$STAGE/assets/drinks"
# Pack ElevenLabs au complet : manifest.txt, intro-bed.wav, sfx/ (21 WAV + manifest_sfx.json).
copy_required_dir assets/audio "$STAGE/assets/audio"

if [ -f assets/LICENCES-textures.txt ]; then
    cp assets/LICENCES-textures.txt "$STAGE/assets/LICENCES-textures.txt"
fi

need_asset "$STAGE/assets/fonts/Audiowide-Regular.ttf"
need_asset "$STAGE/assets/fonts/Exo2.ttf"
need_asset "$STAGE/assets/fonts/OFL-Audiowide.txt"
need_asset "$STAGE/assets/fonts/OFL-Exo2.txt"
need_asset "$STAGE/assets/planete/terre-2048.jpg"
need_asset "$STAGE/assets/planete/terre-3840.jpg"
need_asset "$STAGE/assets/planete/lumieres-nuit-2048.jpg"
need_asset "$STAGE/assets/drinks/label-gatorade.png"
need_asset "$STAGE/assets/drinks/label-sport.png"
need_asset "$STAGE/assets/hdri-cc0/hdri-stade/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-cirque/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-lutte/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-orlando/latlong.jpg"
need_asset "$STAGE/assets/textures-cc0/parquet-gymnase/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/asphalte-piste/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/piste-bleue/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/caoutchouc-gym/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/acier-brosse/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/acier-brosse-argent/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/alu-brosse/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/verre-nuit/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/onyx/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/facade-verre/albedo.jpg"
need_asset "$STAGE/assets/audio/manifest.txt"
need_asset "$STAGE/assets/audio/intro-bed.wav"
need_asset "$STAGE/assets/audio/LISEZMOI.txt"
need_asset "$STAGE/assets/audio/sfx/manifest_sfx.json"
need_asset "$STAGE/assets/audio/sfx/commun/game_over.wav"
need_asset "$STAGE/assets/audio/sfx/commun/intro_cinematique_impact.wav"
need_asset "$STAGE/assets/audio/sfx/commun/menu_clic.wav"
need_asset "$STAGE/assets/audio/sfx/commun/menu_selection.wav"
need_asset "$STAGE/assets/audio/sfx/commun/pause.wav"
need_asset "$STAGE/assets/audio/sfx/commun/record_nouveau.wav"
need_asset "$STAGE/assets/audio/sfx/commun/victoire.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/bonus_apparition.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/collision_mort.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/deplacement_serpent.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/niveau_nibbles.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/pomme_collecte.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/but_point.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/filet.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/foule_ovation.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/frappe_raquette.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/intro_pong.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/rebond_mur_bande.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/rebond_table.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/service.wav"
need_asset "$STAGE/assets/audio/sfx/pong3d/victoire_match.wav"

python3 - "$STAGE/assets/audio" << 'PY'
import os
import sys
from pathlib import Path

src = Path("assets/audio")
dst = Path(sys.argv[1])
if not src.is_dir():
    raise SystemExit("paquet incomplet : assets/audio absent du depot")
if not dst.is_dir():
    raise SystemExit("paquet incomplet : assets/audio absent du stage")

missing = []
for dirpath, _, filenames in os.walk(src):
    rel = Path(dirpath).relative_to(src)
    for name in filenames:
        cand = dst / rel / name
        src_file = src / rel / name
        if not cand.is_file():
            missing.append(str(Path("assets/audio") / rel / name))
        elif cand.stat().st_size != src_file.stat().st_size:
            missing.append(str(Path("assets/audio") / rel / name) + " (taille differente)")
if missing:
    raise SystemExit("audio incomplet dans le paquet : " + ", ".join(missing))

wavs = sorted(p for p in (dst / "sfx").rglob("*.wav") if p.is_file())
if len(wavs) != 21:
    raise SystemExit("paquet incomplet : %d WAV sous assets/audio/sfx, 21 attendus" % len(wavs))

print("Audio complet :", sum(1 for p in dst.rglob("*") if p.is_file()),
      "fichiers sous assets/audio,", len(wavs), "WAV SFX")
PY

# Garde Inno Setup : un #ifnexist par WAV du manifeste SFX, pas une liste figee.
mkdir -p windows/dist
python3 - windows/dist/sfx-guard.iss << 'PY'
import json
import sys
from pathlib import Path

manifest = Path("assets/audio/sfx/manifest_sfx.json")
out = Path(sys.argv[1])
if not manifest.is_file():
    raise SystemExit("paquet incomplet : assets/audio/sfx/manifest_sfx.json absent")
data = json.loads(manifest.read_text(encoding="utf-8"))
effets = data.get("effets") or []
wavs = []
for item in effets:
    wav = (item or {}).get("wav")
    if not wav or not isinstance(wav, str):
        raise SystemExit("manifeste SFX : entree sans champ wav")
    wav = wav.replace("\\", "/").lstrip("/")
    if ".." in Path(wav).parts or not wav.endswith(".wav"):
        raise SystemExit("manifeste SFX : chemin wav invalide : " + wav)
    wavs.append(wav)
if len(wavs) != 21:
    raise SystemExit("manifeste SFX : %d WAV, 21 attendus" % len(wavs))
if len(set(wavs)) != len(wavs):
    raise SystemExit("manifeste SFX : WAV en double")

lines = [
    "; Genere par windows/stage-assets.sh depuis assets/audio/sfx/manifest_sfx.json.",
    "; Ne pas editer. Inclus par windows/installer.iss apres la definition de StageDir.",
    '#ifndef StageDir',
    '  #error sfx-guard.iss : StageDir doit etre defini avant l inclusion',
    '#endif',
]
for wav in wavs:
    win = wav.replace("/", "\\")
    lines.append('#ifnexist StageDir + "\\assets\\audio\\sfx\\%s"' % win)
    lines.append('  #error Stage incomplet : assets\\audio\\sfx\\%s absent (manifeste SFX)' % win)
    lines.append('#endif')
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print("Garde Inno :", out, "(%d WAV du manifeste)" % len(wavs))
PY

cat > "$STAGE/assets/LISEZMOI.txt" << 'EOF'
Cette version Windows dessine l'arene, les raquettes, la balle, le score
et les menus a partir du coeur C partage. Le son de base est synthetise
(XAudio2). Les fichiers WAV et MP3 du manifeste assets/audio sont charges
s'ils sont presents : voix et effets ElevenLabs, memes noms que sur Mac.

Le client charge les 10 materiaux CC0 du pack PBR (parquet-gymnase,
asphalte-piste, piste-bleue, caoutchouc-gym, acier-brosse,
acier-brosse-argent, alu-brosse, verre-nuit, onyx, facade-verre) et les
4 HDRI (hdri-stade, hdri-cirque, hdri-lutte, hdri-orlando) depuis ce
dossier assets, a cote de Pong3D.exe. Si un fichier manque, le rendu
retombe sur les couleurs unies du coeur.

Ce paquet embarque aussi les polices OFL Audiowide et Exo 2, les textures
de la planete (terre et lumieres de nuit) et les deux etiquettes de
boissons de la foule (assets/drinks).

Le pack audio (sfx/ avec 21 WAV et manifest_sfx.json, intro-bed.wav,
manifest.txt) est dans assets/audio, a cote de Pong3D.exe. pg_audio_fs.c
le cherche dans le dossier de l'executable au lancement.
EOF

# Le stage peut déjà contenir l'exe : la DLL SDK ne doit pas y être copiée.
bash "$ROOT/windows/refuse-sdk-dll.sh" "$STAGE" "stage-assets"
