# Classement mondial — Pong 3D

Serveur toujours en ligne du top 10. Le jeu macOS garde une copie locale
(`~/Library/Application Support/Pong3D/classement.json`, version `v: 1`) et s'en
sert si le réseau ne répond pas. Rien n'est déployé tant que Julien n'a pas
créé le compte.

## Brancher l'URL Cloudflare D1 en production

Tant que `PongLeaderboardURL` est vide dans `macos/Info.plist` (valeur actuelle),
le client Mac n'appelle aucun serveur : il lit et écrit uniquement le classement
local, et l'écran indique « Hors ligne — classement de cet appareil ». Une URL
mal formée (sans `http`/`https` ou sans hôte) est traitée de la même façon, sans
crash.

Étapes minimales, une fois le compte Cloudflare créé :

1. Dans `server/` : `npx wrangler login`, puis `npx wrangler d1 create pong3d-classement`.
2. Coller le `database_id` dans `wrangler.toml` à la place de `00000000-0000-0000-0000-000000000000`.
3. `npx wrangler d1 execute pong3d-classement --remote --file=schema.sql`
4. `npx wrangler secret put PONG_BUILD_KEY` — la même clé longue que `PongLeaderboardKey` dans `macos/Info.plist`. Ne pas garder `dev-pong3d-build-key` en production.
5. `npx wrangler deploy`
6. Copier l'URL `https://pong3d-classement.<sous-domaine>.workers.dev` dans `macos/Info.plist`, clé `PongLeaderboardURL` (sans slash final).
7. Reconstruire le client Mac (`bash macos/build.sh`). Une variable d'environnement `PONG_LEADERBOARD_URL` (et `PONG_LEADERBOARD_KEY`) l'emporte sur le plist, utile pour un essai sans rebuild.

Le détail (formule du score, quotas, autres hébergeurs) suit.

## Formule du score

Le cœur et le serveur utilisent la même formule, en division entière :

```
score = (points marqués × multiplicateur) + manches gagnées × 50
```

| Situation | Multiplicateur |
| --- | --- |
| Deux joueurs | × 1 |
| Solo, Facile | × 1 |
| Solo, Normal | × 3/2 |
| Solo, Difficile | × 2 |
| Solo, Expert | × 5/2 |

Le joueur nommé est le camp humain en solo, le joueur 1 (gauche) à deux.
Exemple : 21 points en Expert et 2 manches → `21 × 5 / 2 + 100 = 152`.

Le serveur refuse un score plus haut que `points × 5 / 2 + manches × 50`,
une partie trop courte pour le nombre de points (moins de 250 ms par point),
un nom hors de 2 à 16 caractères, un pays absent de `stories.json`, ou une
signature HMAC incorrecte.

## Ce qui est en place

- `POST /v1/matches` — résultat signé (`X-Pong-Sign`, HMAC-SHA256 de la ligne canonique).
- `GET /v1/leaderboard` — top 10 (rang, nom, score, pays, V/D, ratio).
- `GET /v1/players/:nom` — fiche (victoires, défaites, parties, meilleur score, manches).
- Même nom : on additionne les stats et on garde le meilleur score.
- Débit : 10 envois par minute et par nom, 30 par adresse (condensée, pas stockée en clair), 120 lectures.
- Pas d'autre donnée personnelle que le nom choisi et le code pays (CNO, comme `assets/text/stories.json`, Québec = `QUE`).

La clé de construction est dans le binaire du jeu. Elle écarte les envois anonymes ;
elle ne résiste pas à quelqu'un qui ouvre l'application. La remplacer avant une
ouverture publique (`wrangler secret put` et `PongLeaderboardKey` dans `macos/Info.plist`).

## Choix d'hébergement

Recommandation : **Cloudflare Workers + D1**, 0 $ par mois dans le palier gratuit,
sans mise en veille. Le code de ce dossier est un Worker (`src/index.js`), le
schéma D1 (`schema.sql`) et `wrangler.toml`. Les tests (`node --test`) tournent
sans compte.

| Option | Coût mensuel pour rester allumé | Source |
| --- | --- | --- |
| Cloudflare Workers + D1 (recommandé) | 0 $ dans la limite de 100 000 requêtes par jour et des quotas D1 (5 millions de lignes lues / jour, 100 000 écrites / jour, 5 Go) | [Workers](https://developers.cloudflare.com/workers/platform/pricing/), [D1](https://developers.cloudflare.com/d1/platform/pricing/) |
| Fly.io, `shared-cpu-1x` 256 Mo | 2,19 $ pour une machine allumée 30 jours. Le plan Free crédite 5 $ par mois avec une carte, donc une seule petite machine peut tenir dans ce crédit. Sans carte : 1 $ une fois, pas un hébergement durable | [Fly.io](https://docs.fly.io/about/pricing) |
| Render, service web | 0 $ en gratuit, mais le service s'endort après 15 minutes sans visite. Pour rester allumé : 7 $ (0,5 CPU, 512 Mo) | [Render](https://render.com/pricing) |
| Hetzner CX23 (le CX22 n'est plus au catalogue) | 5,99 € / mois, IPv4 comprise, hors TVA (relevé du 3 décembre 2026) | [Hetzner Cloud](https://www.hetzner.com/cloud), prix publié via l'API tarifaire |

Un classement « toujours en ligne » et gratuit, c'est Workers + D1. Render gratuit
s'endort. Fly et Hetzner restent allumés, mais ce n'est plus 0 $.

## Déployer (compte Cloudflare de Julien)

Depuis `server/` :

```bash
npm install -g wrangler
npx wrangler login
npx wrangler d1 create pong3d-classement
```

Copier le `database_id` affiché dans `wrangler.toml` à la place de
`00000000-0000-0000-0000-000000000000`.

```bash
npx wrangler d1 execute pong3d-classement --remote --file=schema.sql
npx wrangler secret put PONG_BUILD_KEY
```

Choisir une clé longue, la même que `PongLeaderboardKey` dans `macos/Info.plist`.
Ne pas réutiliser `dev-pong3d-build-key` (elle est dans le dépôt, pour les tests).

```bash
npx wrangler deploy
```

L'URL affichée (du genre `https://pong3d-classement.<sous-domaine>.workers.dev`)
va dans `macos/Info.plist`, clé `PongLeaderboardURL`. Une variable d'environnement
`PONG_LEADERBOARD_URL` (et `PONG_LEADERBOARD_KEY`) l'emporte sur le plist.
Reconstruire l'application macOS. Tant que l'URL est vide, le jeu reste sur le
classement local et l'indique à l'écran.

Essai local sans déployer :

```bash
cp .dev.vars.example .dev.vars
node --test
```

`npx wrangler dev` demande un compte : ce n'est pas nécessaire pour les tests.
