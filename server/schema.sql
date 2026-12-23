-- Classement mondial Pong 3D. Aucune donnée personnelle hors nom choisi et code pays.
CREATE TABLE IF NOT EXISTS players (
  name_key TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  country TEXT NOT NULL,
  wins INTEGER NOT NULL DEFAULT 0,
  losses INTEGER NOT NULL DEFAULT 0,
  played INTEGER NOT NULL DEFAULT 0,
  best_score INTEGER NOT NULL DEFAULT 0,
  sets_won INTEGER NOT NULL DEFAULT 0,
  updated_ms INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_players_best
  ON players (best_score DESC, wins DESC, name_key ASC);

-- Compteurs de débit. La clé est un condensé, pas l'adresse IP en clair.
CREATE TABLE IF NOT EXISTS rate (
  bucket TEXT PRIMARY KEY,
  window_start INTEGER NOT NULL,
  hits INTEGER NOT NULL
);
