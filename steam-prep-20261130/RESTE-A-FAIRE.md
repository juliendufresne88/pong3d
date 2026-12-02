# Reste à faire — préparation Steam de Pong 3D

30 novembre 2026, heure de Toronto (UTC-5). Rien n'a été publié.

## Étapes qui demandent Julien (personne d'autre)

1. Créer le compte partenaire Steamworks, au nom légal qui figurera sur la banque et les taxes (pas un surnom).
2. Payer les frais Steam Direct de 100 $ US, s'il décide d'aller de l'avant (non remboursables, récupérables après 1 000 $ US de revenu brut ajusté).
3. Fournir les informations fiscales et bancaires (questionnaire type W-8BEN pour un particulier au Québec / au Canada). La vérification peut prendre jusqu'à 30 jours. Ne jamais les faire remplir par un agent.
4. Signer le Steam Distribution Agreement et l'accord de confidentialité.
5. Trancher le nom d'entreprise affiché (« Crackhead Productions » est à revoir pour la boutique).
6. Faire relire les licences à risque (voir CHECKLIST-STEAM.md) : fleurdelisé, drapeaux, traces d'olympisme, ressemblances, portraits, histoires éventuellement aidées par une IA.
7. Autoriser le remplacement, dans le jeu de travail, des mots « olympique », « CNO », « kit olympique » et des commentaires « LNH » — ce n'est pas fait ici, l'intégrateur travaillait sur la version de travail.
8. Décider le prix exact dans la fourchette 9,99 $–14,99 $ CA, et le rabais de lancement 10–15 %.
9. Publier la page Coming Soon, puis plus tard l'accès anticipé — seulement après révision Valve et les délais (21 jours après le paiement, 2 semaines de page publique).
10. Autoriser toute publication (X, Reddit, TikTok, courriels à la presse). Les textes dans wishlist-kit/ sont des brouillons.
11. Si des voix ou une musique ElevenLabs sont ajoutées : confirmer le forfait payant et la licence, sans exposer les clés.

## Limites rencontrées pendant cette préparation

- Un intégrateur modifiait la version de travail en même temps. Tout le travail s'est fait dans ~/Pong3D/steam-prep-20261130/ (copie demo-src/, pas les sources live). L'app WIP déjà ouverte n'a pas été fermée ni modifiée. La démo v1 de 17 h 12 (204232 octets) n'a pas été touchée.
- Les commandes de débogage de la démo écrivent dans steam-prep-20261130/tmp/debug-cmd.txt, pas dans captures/ du dépôt de travail.
- L'écran du Mac (Liquid Retina, environ 1728 × 1117 points) ne permet pas une fenêtre 1920 × 1080 en points. La fenêtre de démo est en 1280 × 720 ; les captures sont prises en pixels Retina puis ramenées à 1920 × 1080.
- Le client Windows n'est qu'une ébauche : la page ne doit pas l'annoncer comme jouable.
- LICENSES.md des textures CC0 était encore un tableau vide, alors que index.json est rempli : à compléter avant vente.
- Origine et licence des portraits de personnages : non documentées.
- L'arène de Moscou et le menu Échap portent encore un vocabulaire olympique dans le jeu de travail.
- Le disque de la machine de l'assistant (/workspace) était plein (0 octet libre). Les aperçus à montrer dans le chat ont été placés ailleurs si la copie vers /workspace/steam-prep/ échouait (voir le rapport).
- L'enregistrement d'écran peut demander une autorisation macOS (Enregistrement de l'écran). Si elle a manqué, le trailer a été monté à partir des captures, sans prise de vue en direct, et c'est noté ici.
- Aucune musique tierce n'a de dossier de licence dans le dépôt. Le son du jeu est original (synthèse). Si l'audio système n'a pas pu être capté, les vidéos sont muettes et c'est dit dans trailer/.
- La bible d'histoires complète de Monsieur Bonheur pouvait encore être en cours : la démo embarque le stories.json présent dans la copie au moment de l'instantané.
- Steamworks, les 100 $ US, les taxes et toute publication restent bloqués, volontairement.

## Déjà en place dans steam-prep-20261130/

- store-page/ : textes FR/EN, tags, config, prix, captures, capsules
- trailer/ et shorts/
- demo/ : app compilée, script build-demo.sh, limites 3 arènes + matchs simples + écran liste de souhaits (sauf PONG3D_DEMO_UNLOCK=1 pour les captures)
- wishlist-kit/
- CHECKLIST-STEAM.md
- Tests du cœur : 574 720 vérifications, tous verts, lancés dans la copie


## Captures, trailer et disque de l'assistant (constat après coup)

- 11 captures 1920×1080 propres sont dans `store-page/captures/` (menu, Québec, Yucatán, Nouvelle-Écosse, planète, voyage, tournoi, tableau, coupe, liste de souhaits). Les prises qui montraient d'autres fenêtres du Mac ont été écartées et n'apparaissent pas dans ce dossier.
- Le trailer (70 s, 1080p) et les 4 shorts verticaux sont des montages à partir de ces captures, **sans son**. Voir `trailer/README.md`.
- Au début du travail, l'app WIP (`macos/wip/Pong 3D WIP.app`) et un aperçu A2 tournaient déjà. On n'a envoyé l'ordre de quitter qu'à `com.crackheads.pong3d.demo`. À la fin, plus aucun processus Pong n'était visible : l'intégrateur ou Julien les ont peut-être fermés, ou ils se sont arrêtés d'eux-mêmes. On ne les a pas relancés.
- Le disque `/workspace` de la machine de l'assistant était plein (0 octet libre). Les aperçus à montrer dans le chat ont été déposés dans `/tmp/steam-prep/` (disque racine, encore de la place), pas dans `/workspace/steam-prep/` si ce chemin était impossible à écrire.
