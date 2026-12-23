import assert from "node:assert/strict";
import test from "node:test";
import { handle } from "../src/handler.js";
import { canonical, hmacHex } from "../src/logic.js";
import { createMemoryStore } from "../src/store.js";

const KEY = "dev-pong3d-build-key";
const NOW = 1_700_000_000_000;

function body(over = {}) {
  return {
    v: 1,
    name: "Joueur",
    country: "QUE",
    score: 152,
    won: 1,
    sets_won: 2,
    sets_lost: 0,
    points_for: 21,
    points_against: 11,
    duration_ms: 90000,
    ts: NOW,
    ...over,
  };
}

async function post(store, payload, signKey = KEY, ip = "203.0.113.9") {
  const raw = typeof payload === "string" ? payload : JSON.stringify(payload);
  const msg = typeof payload === "string" ? payload : canonical(payload);
  const sig = await hmacHex(signKey, msg);
  return handle(new Request("https://classement.test/v1/matches", {
    method: "POST",
    headers: { "content-type": "application/json", "x-pong-sign": sig, "cf-connecting-ip": ip },
    body: raw,
  }), { store, key: KEY, now: () => NOW });
}

test("le vecteur HMAC est celui du cœur C", async () => {
  const msg = canonical(body());
  assert.equal(await hmacHex(KEY, msg), "b65bb98fc03b7dc6c49059daa2f784c93f4a1923862894eb5311b243b1bda622");
});

test("un résultat signé met à jour les stats et le top 10", async () => {
  const store = createMemoryStore();
  const res = await post(store, body());
  assert.equal(res.status, 200);
  const again = await post(store, body({ won: 0, sets_won: 1, sets_lost: 2, score: 40, points_for: 10, points_against: 18, duration_ms: 80000 }));
  assert.equal(again.status, 200);
  const player = await (await handle(new Request("https://classement.test/v1/players/Joueur"), {
    store, key: KEY, now: () => NOW,
  })).json();
  assert.equal(player.wins, 1);
  assert.equal(player.losses, 1);
  assert.equal(player.played, 2);
  assert.equal(player.score, 152);
  assert.equal(player.sets_won, 3);
  assert.equal(player.ratio, 0.5);
  assert.equal(player.country, "QUE");
});

test("le top 10 garde les dix meilleurs scores", async () => {
  const store = createMemoryStore();
  for (let i = 0; i < 12; i++) {
    const name = `P${String(i).padStart(2, "0")}`;
    const score = (i + 1) * 10;
    const res = await post(store, body({
      name, score, points_for: score, points_against: 0, sets_won: 1, sets_lost: 0, duration_ms: 60000,
    }), KEY, `203.0.113.${i + 1}`);
    assert.equal(res.status, 200, name);
  }
  const board = await (await handle(new Request("https://classement.test/v1/leaderboard"), {
    store, key: KEY, now: () => NOW,
  })).json();
  assert.equal(board.entries.length, 10);
  assert.equal(board.entries[0].name, "P11");
  assert.equal(board.entries[0].score, 120);
  assert.equal(board.entries[0].rank, 1);
  assert.equal(board.entries.some((e) => e.name === "P00" || e.name === "P01"), false);
});

test("signature, score, nom, pays et débit sont refusés", async () => {
  const store = createMemoryStore();
  const badSig = await post(store, body(), "autre-cle");
  assert.equal(badSig.status, 401);
  const huge = await post(store, body({ score: 99999, points_for: 21 }));
  assert.equal(huge.status, 400);
  const fast = await post(store, body({ duration_ms: 100, points_for: 21, points_against: 11 }));
  assert.equal(fast.status, 400);
  const swear = await post(store, body({ name: "xxputainyy" }));
  assert.equal(swear.status, 400);
  const tiny = await post(store, body({ name: "A" }));
  assert.equal(tiny.status, 400);
  const country = await post(store, body({ country: "ZZ" }));
  assert.equal(country.status, 400);
  const junk = await handle(new Request("https://classement.test/v1/matches", {
    method: "POST",
    headers: { "content-type": "application/json", "x-pong-sign": "ab" },
    body: "{",
  }), { store, key: KEY, now: () => NOW });
  assert.equal(junk.status, 400);
  const missing = await handle(new Request("https://classement.test/v1/players/Inconnu"), {
    store, key: KEY, now: () => NOW,
  });
  assert.equal(missing.status, 404);
});

test("le débit coupe la onzième soumission du même nom", async () => {
  const store = createMemoryStore();
  let last = 200;
  for (let i = 0; i < 11; i++) {
    const res = await post(store, body({
      won: 1, sets_won: 1, sets_lost: 0,
      score: 10, points_for: 7, points_against: 5, duration_ms: 30000,
    }));
    last = res.status;
  }
  assert.equal(last, 429);
});
