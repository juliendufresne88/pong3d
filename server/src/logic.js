import { COUNTRIES } from "./countries.js";

const BAD = ["merde", "putain", "fuck", "shit", "bitch", "connard", "salope", "encul", "nigg", "faggot", "batard", "fdp", "ntm"];

const FOLD = {
  é: "e", è: "e", ê: "e", ë: "e", É: "e", È: "e", Ê: "e", Ë: "e",
  à: "a", â: "a", À: "a", Â: "a",
  ù: "u", û: "u", Ù: "u", Û: "u",
  ô: "o", Ô: "o", î: "i", ï: "i", Î: "i", Ï: "i",
  ç: "c", Ç: "c",
};

export function canonical(b) {
  const won = b.won ? 1 : 0;
  return (
    `v=1\nname=${b.name}\ncountry=${b.country}\nscore=${b.score}\nwon=${won}\n` +
    `sets_won=${b.sets_won}\nsets_lost=${b.sets_lost}\n` +
    `points_for=${b.points_for}\npoints_against=${b.points_against}\n` +
    `duration_ms=${b.duration_ms}\nts=${b.ts}\n`
  );
}

export async function hmacHex(key, msg) {
  const enc = new TextEncoder();
  const cryptoKey = await crypto.subtle.importKey(
    "raw", enc.encode(key), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = await crypto.subtle.sign("HMAC", cryptoKey, enc.encode(msg));
  return [...new Uint8Array(sig)].map((x) => x.toString(16).padStart(2, "0")).join("");
}

export function timingEqual(a, b) {
  if (typeof a !== "string" || typeof b !== "string" || a.length !== b.length) return false;
  let d = 0;
  for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return d === 0;
}

function fold(name) {
  let s = "";
  for (const ch of name) {
    const low = ch.toLowerCase();
    s += FOLD[ch] || FOLD[low] || (/[a-z0-9]/.test(low) ? low : "");
  }
  return s;
}

function allowedChar(ch) {
  if (/^[A-Za-z0-9 '\-]$/.test(ch)) return true;
  return "ÉÈÊËÀÂÙÛÔÎÏÇéèêëàâùûôîïç".includes(ch);
}

export function nameOk(name) {
  if (typeof name !== "string") return false;
  const t = name.trim();
  if (t !== name) return false;
  const cps = [...name];
  if (cps.length < 2 || cps.length > 16) return false;
  if (!cps.every(allowedChar)) return false;
  const flat = fold(name);
  return !BAD.some((w) => flat.includes(w));
}

function intOk(n, lo, hi) {
  return typeof n === "number" && Number.isInteger(n) && n >= lo && n <= hi;
}

/** null si le corps est plausible, sinon un motif de refus. */
export function rejectReason(b, now) {
  if (!b || typeof b !== "object") return "corps";
  if (b.v !== 1) return "version";
  if (!nameOk(b.name)) return "nom";
  if (typeof b.country !== "string" || !COUNTRIES.has(b.country)) return "pays";
  if (!intOk(b.score, 0, 2000)) return "score";
  if (b.won !== 0 && b.won !== 1) return "issue";
  if (!intOk(b.sets_won, 0, 5) || !intOk(b.sets_lost, 0, 5)) return "manches";
  if (b.won === 1 && b.sets_won <= b.sets_lost) return "manches";
  if (b.won === 0 && b.sets_won > b.sets_lost) return "manches";
  if (!intOk(b.points_for, 0, 400) || !intOk(b.points_against, 0, 400)) return "points";
  if (!intOk(b.duration_ms, 0, 4 * 3600 * 1000)) return "duree";
  if (!intOk(b.ts, 0, 9_000_000_000_000)) return "horloge";
  const points = b.points_for + b.points_against;
  if (points > 0 && b.duration_ms < points * 250) return "duree";
  const ceiling = Math.floor((b.points_for * 5) / 2) + b.sets_won * 50;
  if (b.score > ceiling) return "score";
  if (Math.abs(now - b.ts) > 15 * 60 * 1000) return "horloge";
  return null;
}

export function ratio(wins, played) {
  if (!played) return 0;
  return Math.round((wins * 1000) / played) / 1000;
}

export function publicPlayer(row, rank) {
  const out = {
    name: row.name,
    country: row.country,
    score: row.best_score,
    wins: row.wins,
    losses: row.losses,
    played: row.played,
    sets_won: row.sets_won,
    ratio: ratio(row.wins, row.played),
  };
  if (rank) out.rank = rank;
  return out;
}
