# Démo jouable Pong 3D (locale, non publiée)

- App : `Pong 3D Démo.app` (identifiant `com.crackheads.pong3d.demo`).
- Compilation : `bash build-demo.sh` (équivalent de `build-wip.sh`, pointé uniquement vers `../demo-src/`). **Ne pas** lancer `macos/build.sh`. L'app ne remplace ni `macos/Pong 3D.app` (démo v1 de 17 h 12) ni `macos/wip/`.

## Limites joueur (sans variable d'environnement)

- 3 arènes seulement : Yucatán, Québec, Nouvelle-Écosse (plus le choix automatique).
- Matchs simples (séries forcées à 1 manche).
- La touche T (Tournoi des nations) affiche un message d'invitation à la liste de souhaits au lieu d'ouvrir le tournoi complet.
- À la fin d'un match : « Démo terminée — Ajoutez Pong 3D à votre liste de souhaits » (FR et EN).
- Préférences isolées (`pong3d.demo.20261130.prefs`), elles n'écrasent pas celles de la version de travail.
- Commandes de débogage lues dans `../tmp/debug-cmd.txt`, pas dans `~/Pong3D/captures/`.

Pour les captures internes (toutes les arènes, planète, tournoi, feux) : lancer avec `PONG3D_DEMO_UNLOCK=1`.

## Tests

Dans `demo-src/core` : `make test` — 574 720 vérifications, toutes vertes, le 30 novembre 2026. Lancement rapide de l'app ensuite, puis fermeture par identifiant de paquet `com.crackheads.pong3d.demo`.
