#!/bin/bash
set -euo pipefail
export TZ=America/Toronto
DEST="$HOME/Pong3D/contrib/alpha-1.0/A4-foule-x2"
cd "$DEST"
HM=$(date '+%-H h %M')
READY_HM=$(date '+%H:%M')
STAMP=$(date '+%Y-%m-%d %H:%M:%S %Z')

cat > "$DEST/DONE.txt" << EOF
# DONE — A4-foule-x2 (Mousse de nombril)
30 nov. 2026, ${HM}, heure de Toronto (UTC-5)
($STAMP)

## Résumé

Foule « x2 » (détail au moins doublé par rapport à SectionFoule 03-foule),
livrée uniquement dans
~/Pong3D/contrib/alpha-1.0/A4-foule-x2/ (0700).
Les sources principales n'ont pas été modifiées. Jeu non lancé.
~/Pong3D/_tmp-mousse non touché. macos/build.sh non exécuté.
Aucun contenu que procédural (pas d'asset, rien à ajouter aux licences).

Classe inchangée : \`SectionFoule\` (\`id\` = "03-foule", \`replaces\` = ["crowd"]).
16 silhouettes (8 auparavant), 9 coiffures, 5 coiffes, accessoires (casquettes,
foulards, pancartes, drapeaux bicolores, doigt en mousse, pompons, lunettes).
LOD à 3 niveaux selon la distance caméra. Couleurs de camp via crowdSupport
(interface déjà publiée, repli accent/accent2). Instancing conservé, budget
section 7000, plafond commun 16 384, objectif 60 FPS.

Activation : copier SectionFoule.swift par-dessus
macos/Sources/Pong3D/SectionFoule.swift, ou \`patch -p1\` depuis la racine
(voir README.md). Le registre a déjà \`s.append(SectionFoule())\`.

## Fichiers livrables

| Fichier | Taille | SHA-256 |
|---|---|---|
| SectionFoule.swift | 31763 | 7237a9d1685cd14dee0ffaf655d56afaf52b77a773d57a9a9284ce05dd585082 |
| README.md | 5768 | e7ce2eeba87fadc50de07f5a6eabc79ad88161b6a2e7d92aadec87d039ba90ee |
| patch.diff | 39229 | 59ccafd14c10e1f424add6085c3a1bbe5f5aeb0ad7bd21696505ded19cd05fef |

Aussi présents (travail, pas exigés par le contrat sections-20261130 / A3) :
gen-patch/ (copies pour générer le diff), run-all.sh, run.log.
ready.txt est écrit en dernier, juste après ce fichier.

## Patch

Généré via copies sous A4-foule-x2/gen-patch/ (jamais en éditant les originaux).
Un seul fichier : remplace macos/Sources/Pong3D/SectionFoule.swift
(registre inchangé). Base = le SectionFoule.swift actuellement intégré
(454 lignes, SHA 23f9bcbb4a489f5d53a3b93a3c6562a9fb482b32ba8308754a77860fc783e42b),
pas la copie plus ancienne de 03-foule (13 h 33).

- git apply --check patch.diff : OK (exit 0), depuis ~/Pong3D, aucune écriture
- patch --dry-run -p1 : OK (exit 0), fichier SectionFoule.swift
- L'exit 1 de \`diff\` à la génération (PATCH_DIFF_EXIT=1) est normal :
  les deux fichiers diffèrent.

## Tests (copie isolée /tmp/pong-mousse-a4-foule, arbre principal intact)

Copie par rsync en excluant .build, _tmp-mousse, macos/wip, la démo v1
(macos/Pong 3D.app), captures, contrib, .v2-staging, _integration.
Nouveau SectionFoule.swift copié seulement dans cette copie /tmp.

- make -C core test : OK, exit 0, « tous les tests Pong 3D sont verts (574720 verifications) »
- swift build -c release --product Pong3D : OK, exit 0,
  « Build of product 'Pong3D' complete! (49.78s) ».
  Avertissements de dépréciation dans Netplay.swift (pas notre fichier),
  aucune erreur.

L'arbre principal reste à 454 lignes,
SHA 23f9bcbb4a489f5d53a3b93a3c6562a9fb482b32ba8308754a77860fc783e42b
(daté 14:06). Patch non appliqué sur le principal.

## Triangles et LOD (avant / après)

Maillages partagés inchangés : cube = 12 triangles ; sphère 16×24 = 768 triangles.

Avant (03-foule / fichier intégré) — « LOD » par numéro de rangée, tête toujours sphère :
- proche (rangées 0–2) : typ. 7 inst (max 13), 1×768 + 6×12 ≈ 840 tri (max ≈ 912)
- loin (rangées 3–4) : typ. 2–3 inst, 780–792 tri
- ~204 spectateurs, budget 2500, ~1 200–1 500 instances

Après (A4 x2) — LOD par distance caméra (< 13 m → 0, < 22 m → 1, sinon 2) :
- LOD0 près : typ. 16–18 inst (max ~24), 1×768 + 16×12 ≈ 960 tri ;
  +1 sphère (cheveux volume) ≈ 1728 tri
- LOD1 moyen : typ. 8–10 inst, 96–120 tri (tête cube, plus de sphère)
- LOD2 loin : typ. 2–4 inst, 24–48 tri
- ~239 spectateurs, budget section 7000, charge typique estimée 2 500–4 500 instances

Le détail de près est plus que doublé (pièces, silhouettes, accessoires).
De loin, le passage tête-cube abaisse fortement le coût (768 → 12 tri de tête)
pour viser 60 FPS ; documenté dans le README.

## Écarts

- Pas de CONTRAT.md dans contrib/alpha-1.0/ après attente ; conventions
  reprises de sections-20261130 et de A3 (même classe, /tmp, ready.txt en dernier).
- crowdSupport est déjà présent (lu en l'état vers 14 h 10) : PongCrowdSupport,
  pg_crowd_fan_side, PongFlagPalette, discipline via modèle de raquette,
  salles arena_l/r. Hypothèse : l'intégrateur peut encore raffiner le lien
  « pays hôte + discipline » en amont ; cette section consomme l'API publiée,
  sans nouveau champ C. Repli si arena_l/r = −1 : accent / accent2 du thème.
- La sphère (768 tri) domine le compte ; doubler les pièces sans LOD cube
  n'aurait presque pas baissé le coût au fond. Compromis assumé et documenté.
- Une seule arène à la fois via SectionContext pendant le feuilletage.
EOF

chmod 0644 "$DEST/DONE.txt"
chmod 0700 "$DEST"

echo "======= VERIFY SHA (livrables) ======="
shasum -a 256 "$DEST/SectionFoule.swift" "$DEST/README.md" "$DEST/patch.diff" "$DEST/DONE.txt"

echo "======= MAIN TREE (doit rester 454 / 23f9bcbb) ======="
ls -la "$HOME/Pong3D/macos/Sources/Pong3D/SectionFoule.swift"
shasum -a 256 "$HOME/Pong3D/macos/Sources/Pong3D/SectionFoule.swift"
wc -l "$HOME/Pong3D/macos/Sources/Pong3D/SectionFoule.swift"

# ready.txt EN DERNIER
printf 'prêt %s\n' "$READY_HM" > "$DEST/ready.txt"
chmod 0644 "$DEST/ready.txt"

echo "======= ready.txt ======="
cat "$DEST/ready.txt"
echo "======= dossier final ======="
ls -la "$DEST"
echo "WRITE_DONE_OK ${HM} ready=${READY_HM}"
