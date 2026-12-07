function sortPlayers(rows) {
  return rows.sort((a, b) => {
    if (a.best_score !== b.best_score) return b.best_score - a.best_score;
    if (a.wins !== b.wins) return b.wins - a.wins;
    if (a.sets_won !== b.sets_won) return b.sets_won - a.sets_won;
    return a.name_key < b.name_key ? -1 : a.name_key > b.name_key ? 1 : 0;
  });
}

export function createMemoryStore() {
  const players = new Map();
  const rates = new Map();
  return {
    async getPlayer(key) {
      return players.get(key) || null;
    },
    async putPlayer(row) {
      players.set(row.name_key, { ...row });
    },
    async top(n) {
      return sortPlayers([...players.values()]).slice(0, n);
    },
    async hit(bucket, now, windowMs, limit) {
      const cur = rates.get(bucket);
      if (!cur || now - cur.start >= windowMs) {
        rates.set(bucket, { start: now, n: 1 });
        return true;
      }
      if (cur.n >= limit) return false;
      cur.n += 1;
      return true;
    },
  };
}

export function createD1Store(db) {
  return {
    async getPlayer(key) {
      return db.prepare("SELECT * FROM players WHERE name_key = ?").bind(key).first();
    },
    async putPlayer(row) {
      await db.prepare(
        `INSERT INTO players (name_key, name, country, wins, losses, played, best_score, sets_won, updated_ms)
         VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
         ON CONFLICT(name_key) DO UPDATE SET
           name = excluded.name,
           country = excluded.country,
           wins = excluded.wins,
           losses = excluded.losses,
           played = excluded.played,
           best_score = excluded.best_score,
           sets_won = excluded.sets_won,
           updated_ms = excluded.updated_ms`
      ).bind(row.name_key, row.name, row.country, row.wins, row.losses, row.played,
        row.best_score, row.sets_won, row.updated_ms).run();
    },
    async top(n) {
      const r = await db.prepare(
        "SELECT * FROM players ORDER BY best_score DESC, wins DESC, sets_won DESC, name_key ASC LIMIT ?"
      ).bind(n).all();
      return r.results || [];
    },
    async hit(bucket, now, windowMs, limit) {
      const row = await db.prepare(
        "SELECT window_start, hits FROM rate WHERE bucket = ?"
      ).bind(bucket).first();
      if (!row || now - row.window_start >= windowMs) {
        await db.prepare(
          `INSERT INTO rate (bucket, window_start, hits) VALUES (?, ?, 1)
           ON CONFLICT(bucket) DO UPDATE SET window_start = excluded.window_start, hits = 1`
        ).bind(bucket, now).run();
        return true;
      }
      if (row.hits >= limit) return false;
      await db.prepare("UPDATE rate SET hits = hits + 1 WHERE bucket = ?").bind(bucket).run();
      return true;
    },
  };
}
