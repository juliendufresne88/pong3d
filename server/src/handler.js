import { canonical, hmacHex, nameOk, publicPlayer, rejectReason, timingEqual } from "./logic.js";

function json(status, body) {
  return new Response(JSON.stringify(body), {
    status,
    headers: {
      "content-type": "application/json; charset=utf-8",
      "cache-control": "no-store",
    },
  });
}

async function bucketId(ip, kind) {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(`${kind}|${ip}`));
  const hex = [...new Uint8Array(digest)].slice(0, 8).map((x) => x.toString(16).padStart(2, "0")).join("");
  return `${kind}:${hex}`;
}

function clientIp(request) {
  return request.headers.get("cf-connecting-ip")
    || request.headers.get("x-forwarded-for")?.split(",")[0].trim()
    || "local";
}

async function allow(store, request, kind, limit, now) {
  const id = await bucketId(clientIp(request), kind);
  return store.hit(id, now, 60_000, limit);
}

export async function applyMatch(store, body, now) {
  const key = body.name.toLowerCase();
  const prev = await store.getPlayer(key);
  const row = {
    name_key: key,
    name: body.name,
    country: body.country,
    wins: (prev?.wins || 0) + (body.won ? 1 : 0),
    losses: (prev?.losses || 0) + (body.won ? 0 : 1),
    played: (prev?.played || 0) + 1,
    best_score: Math.max(prev?.best_score || 0, body.score),
    sets_won: (prev?.sets_won || 0) + body.sets_won,
    updated_ms: now,
  };
  await store.putPlayer(row);
  return row;
}

export async function handle(request, ctx) {
  const url = new URL(request.url);
  const now = ctx.now ? ctx.now() : Date.now();
  const store = ctx.store;
  if (!store) return json(500, { ok: false, error: "magasin absent" });

  if (request.method === "GET" && url.pathname === "/v1/leaderboard") {
    if (!(await allow(store, request, "get", 120, now))) {
      return json(429, { ok: false, error: "Trop de requêtes" });
    }
    const rows = await store.top(10);
    return json(200, {
      ok: true,
      entries: rows.map((row, i) => publicPlayer(row, i + 1)),
    });
  }

  if (request.method === "GET" && url.pathname.startsWith("/v1/players/")) {
    if (!(await allow(store, request, "get", 120, now))) {
      return json(429, { ok: false, error: "Trop de requêtes" });
    }
    const raw = decodeURIComponent(url.pathname.slice("/v1/players/".length));
    if (!nameOk(raw)) return json(400, { ok: false, error: "Nom refusé" });
    const row = await store.getPlayer(raw.toLowerCase());
    if (!row) return json(404, { ok: false, error: "Joueur inconnu" });
    return json(200, { ok: true, ...publicPlayer(row) });
  }

  if (request.method === "POST" && url.pathname === "/v1/matches") {
    if (!ctx.key) return json(503, { ok: false, error: "Clé absente" });
    let body;
    try { body = await request.json(); } catch { return json(400, { ok: false, error: "JSON refusé" }); }
    const why = rejectReason(body, now);
    if (why) return json(400, { ok: false, error: "Résultat refusé", motif: why });
    const nameBucket = `name:${body.name.toLowerCase()}`;
    if (!(await store.hit(nameBucket, now, 60_000, 10))) {
      return json(429, { ok: false, error: "Trop de requêtes" });
    }
    if (!(await allow(store, request, "post", 30, now))) {
      return json(429, { ok: false, error: "Trop de requêtes" });
    }
    const expect = await hmacHex(ctx.key, canonical(body));
    const got = (request.headers.get("x-pong-sign") || "").trim().toLowerCase();
    if (!timingEqual(expect, got)) return json(401, { ok: false, error: "Signature refusée" });
    const row = await applyMatch(store, body, now);
    return json(200, { ok: true, player: publicPlayer(row) });
  }

  return json(404, { ok: false, error: "Introuvable" });
}
