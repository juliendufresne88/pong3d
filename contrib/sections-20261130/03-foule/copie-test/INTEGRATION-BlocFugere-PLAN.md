# Plan d'intégration de Pong 3D caché dans Bloc Fugère 3D (lecture seule, rien implémenté)

Cible : ~/Bloc Fugère 3D-complet-20261130 (le dossier n'existait pas encore à 13 h 10 ; la lecture a été faite
sur ~/Bloc Fugère 3D-retouches-20261130, dont il est probablement issu — à revérifier sur la vraie copie).
Déclencheur : easter egg = 5 clics consécutifs sur le bouton VOIX du menu.

## Où est le bouton VOIX
- Hud.swift : dessin du bouton `pen.button("voice", …, "VOIX  OUI"/"VOIX  NON")` aux lignes ~300 (menu principal),
  ~793 (titre / autre écran) et ~897 (feuille Options).
- App.swift : `mouseDown` (l. ~648) mémorise `pressed = hitAt(p)` ; `mouseUp` (l. ~668) lit `id = pressed`, puis
  `switch id { … case "voice": settings.voiceOn.toggle(); pushOptions(); if !settings.voiceOn { speech?.stop() }; saveBfOptions() … }`
  (l. ~738). C'est LE point d'accrochage. Le hit-test passe aussi par le code C (BF_HIT_VOICE, App.swift l. ~286/382).

## Compter 5 clics consécutifs (sans casser VOIX)
Dans le `case "voice"` de App.swift, avant le toggle :
```
let now = CACurrentMediaTime()
if now - lastVoiceClick > 0.8 { voiceClicks = 0 }     // fenêtre 0,8 s entre deux clics (remise à zéro sinon)
voiceClicks += 1; lastVoiceClick = now
if voiceClicks >= 5 { voiceClicks = 0; launchEmbeddedPong3D(); return }   // le 5e clic ne bascule pas la voix
settings.voiceOn.toggle() …                           // comportement normal inchangé pour les clics 1 à 4
```
Remise à zéro aussi : dans `mouseUp` si `id != "voice"` (un clic ailleurs casse la série), au changement d'écran/feuille
et à l'ouverture de Options. Les 4 premiers clics basculent la voix 4 fois (état final = état initial après 4 bascules) ;
pour éviter un effet visible/audible, annuler les bascules : au 5e clic, remettre `settings.voiceOn` à sa valeur du
premier clic (la mémoriser dans `voiceBefore`) puis `pushOptions(); saveBfOptions()`. Alternative sans effet de bord :
ne basculer qu'au `mouseUp` retardé de 0,35 s si aucun autre clic n'arrive (coûte une légère latence sur VOIX).
Les vars (`voiceClicks`, `lastVoiceClick`, `voiceBefore`) sont à ajouter à la classe de la vue (GameView) dans App.swift.

## Lancer Pong 3D embarqué — deux options
### Option A (recommandée) : lanceur d'une app embarquée dans le bundle
- Copier `Pong 3D.app` (ou la WIP validée) dans `Bloc Fugère 3D.app/Contents/Resources/Pong3D/Pong 3D.app` à la fin du
  script de build (build-next.sh / build-staging.sh : `cp -R` ; jamais `rm -rf` sur autre chose que le staging).
- `launchEmbeddedPong3D()` : `let url = Bundle.main.resourceURL!.appendingPathComponent("Pong3D/Pong 3D.app")` puis
  `NSWorkspace.shared.openApplication(at: url, configuration: cfg)` (cfg.createsNewApplicationInstance = false), message d'erreur discret si absent.
- Fichiers à toucher : App.swift (compteur + lanceur), build-next.sh et build-staging.sh (copie du bundle), Info.plist
  (rien d'obligatoire ; si signature : re-signer l'app interne puis l'externe avec `codesign --deep`).
- Avantages : zéro conflit de symboles, deux processus indépendants (Pong garde son plein écran, sa manette, ses prefs
  `com.crackheads.pong3d`), mise à jour de Pong sans recompiler Bloc Fugère 3D, risque minimal. Poids : +~0,5 Mo (binaire) + polices/assets.
### Option B : lier le code Pong 3D au binaire Bloc Fugère 3D
- Package.swift : ajouter les cibles `CPong3D` (core/ de Pong) et le code Swift de Pong (App/Renderer/ExtraRender/Rackets/
  ProcTextures/RegionScenery/Netplay) comme second module ; **collisions de noms** : les deux apps ont `App.swift`,
  `Renderer.swift`, `MetalRenderer`, `AppDelegate`, `main`, `mat4()`, `inst()`… ; il faudrait tout renommer/mettre en
  espaces de noms, fusionner les fenêtres/boucles Metal, les prefs, les assets (polices, personnages, briefing), et gérer
  deux cœurs C (`PG_*` vs `BF_*`, fonctions `pg_` distinctes donc OK côté C). Gros travail et risque de régressions.
- Recommandation : option A. L'option B seulement si on exige un seul processus.

## Risques
1. Copie `complet` en cours de compilation par un autre exécutant : ne rien modifier avant la fin ; puis appliquer sur une
   copie de travail et compiler avec le script de staging, jamais sur le .app de référence.
2. Signature/quarantaine : une app embarquée copiée sans signature peut être bloquée par Gatekeeper au premier lancement.
3. Taille du bundle et build-next.sh qui fait `rm -rf "$APP"` : la copie du bundle Pong doit être refaite à chaque build.
4. Faux positifs : la fenêtre de 0,8 s est assez large pour un double-clic humain, assez courte pour ne pas déclencher
   en jouant normalement ; les clics sur VOIX avec la manette/clavier ne comptent pas (seule la souris).
5. Plein écran : lancer Pong depuis Bloc Fugère 3D en plein écran → prévoir de masquer/mettre en arrière Bloc Fugère 3D (`NSApp.hide`).
6. Deux apps ouvrent la manette et l'audio : mettre Bloc Fugère 3D en pause musique pendant que Pong tourne.
7. Pong 3D (WIP) change encore : figer la version à embarquer (copie datée du .app validé).
