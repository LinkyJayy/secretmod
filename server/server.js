// Rated Layouts backend server.
// Zero dependencies: needs Node.js 22.13+ (uses the built-in node:sqlite module).
//
// Environment variables:
//   PORT              port to listen on (default 8787)
//   DB_PATH           sqlite database file (default ./rated-layouts.db)
//   OWNER_USERNAME    GD username of the mod owner (default Zalith9)
//   OWNER_ACCOUNT_ID  optional: also pin the owner to this GD account ID
//   ARGON_URL         Argon server (default https://argon.globed.dev)
//   ALLOW_DEV_AUTH    set to 1 to accept fake "dev:<accountID>:<username>" tokens (local testing only!)

import http from "node:http";
import crypto from "node:crypto";
import { DatabaseSync } from "node:sqlite";

const PORT = Number(process.env.PORT || 8787);
const DB_PATH = process.env.DB_PATH || "./rated-layouts.db";
const OWNER_USERNAME = (process.env.OWNER_USERNAME || "Zalith9").toLowerCase();
const OWNER_ACCOUNT_ID = Number(process.env.OWNER_ACCOUNT_ID || 0);
const ARGON_URL = (process.env.ARGON_URL || "https://argon.globed.dev").replace(/\/$/, "");
const ALLOW_DEV_AUTH = process.env.ALLOW_DEV_AUTH === "1";
const SESSION_DAYS = 30;
const LIST_LIMIT = 100;

// Rubies (the Rated Layouts equivalent of mana orbs) awarded per rating on first completion.
const RUBIES = [0, 25, 50, 75, 125, 175, 225, 275, 350, 425, 500];

console.log(`Starting Rated Layouts server (Node ${process.version}), opening database ${DB_PATH}`);
const db = new DatabaseSync(DB_PATH);
db.exec(`
PRAGMA journal_mode = WAL;
CREATE TABLE IF NOT EXISTS users (
  account_id INTEGER PRIMARY KEY,
  username   TEXT NOT NULL,
  role       TEXT NOT NULL DEFAULT 'user',   -- 'user' | 'mod'  (owner is derived from OWNER_USERNAME)
  banned     INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS sessions (
  token      TEXT PRIMARY KEY,
  account_id INTEGER NOT NULL,
  created_at INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS ratings (
  level_id           INTEGER PRIMARY KEY,
  stars              INTEGER NOT NULL,          -- Sparks (classic) or Planets (platformer), 1-10
  platformer         INTEGER NOT NULL DEFAULT 0,
  feature            INTEGER NOT NULL DEFAULT 0, -- 0 none, 1 featured, 2 epic, 3 legendary, 4 mythic
  demon_type         INTEGER NOT NULL DEFAULT 0, -- 0 hard, 1 easy, 2 medium, 3 insane, 4 extreme (only when stars = 10)
  coins              INTEGER NOT NULL DEFAULT 0,
  coins_verified     INTEGER NOT NULL DEFAULT 0,
  creator_account_id INTEGER NOT NULL DEFAULT 0,
  creator_name       TEXT NOT NULL DEFAULT '',
  level_name         TEXT NOT NULL DEFAULT '',
  rated_by           INTEGER NOT NULL,
  rated_at           INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS completions (
  account_id   INTEGER NOT NULL,
  level_id     INTEGER NOT NULL,
  coins        INTEGER NOT NULL DEFAULT 0,
  completed_at INTEGER NOT NULL,
  PRIMARY KEY (account_id, level_id)
);
CREATE TABLE IF NOT EXISTS suggestions (
  level_id     INTEGER NOT NULL,
  account_id   INTEGER NOT NULL,
  stars        INTEGER NOT NULL,
  platformer   INTEGER NOT NULL DEFAULT 0,
  level_name   TEXT NOT NULL DEFAULT '',
  creator_name TEXT NOT NULL DEFAULT '',
  created_at   INTEGER NOT NULL,
  PRIMARY KEY (level_id, account_id)
);
CREATE TABLE IF NOT EXISTS kv (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS audit_log (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  actor INTEGER NOT NULL, action TEXT NOT NULL, details TEXT NOT NULL, at INTEGER NOT NULL
);
`);

const now = () => Math.floor(Date.now() / 1000);
const q = (sql) => db.prepare(sql);

// ---------- helpers ----------

class HttpError extends Error {
  constructor(status, message) { super(message); this.status = status; }
}

function int(v, name, min = -Infinity, max = Infinity) {
  const n = Number(v);
  if (!Number.isInteger(n) || n < min || n > max) throw new HttpError(400, `Invalid ${name}`);
  return n;
}

function str(v, max = 64) {
  return String(v ?? "").slice(0, max);
}

function isOwnerAccount(accountID, username) {
  if (OWNER_ACCOUNT_ID && accountID !== OWNER_ACCOUNT_ID) return false;
  return String(username).toLowerCase() === OWNER_USERNAME;
}

function roleOf(user) {
  if (!user) return "user";
  if (isOwnerAccount(user.account_id, user.username)) return "owner";
  return user.role === "mod" ? "mod" : "user";
}

function audit(actor, action, details) {
  q("INSERT INTO audit_log (actor, action, details, at) VALUES (?, ?, ?, ?)")
    .run(actor, action, JSON.stringify(details), now());
}

function ratingJson(r) {
  if (!r) return { rated: false };
  return {
    rated: true,
    levelID: r.level_id,
    stars: r.stars,
    platformer: !!r.platformer,
    feature: r.feature,
    demonType: r.demon_type,
    coins: r.coins,
    coinsVerified: !!r.coins_verified,
    creatorAccountID: r.creator_account_id,
    creatorName: r.creator_name,
    levelName: r.level_name,
    ratedAt: r.rated_at,
  };
}

// Stats are always computed from completions x current ratings, so re-rating or
// un-rating a layout automatically updates everyone's totals.
const STATS_SQL = `
SELECT
  COALESCE(SUM(CASE WHEN r.platformer = 0 THEN r.stars ELSE 0 END), 0) AS sparks,
  COALESCE(SUM(CASE WHEN r.platformer = 1 THEN r.stars ELSE 0 END), 0) AS planets,
  COALESCE(SUM(CASE r.stars ${RUBIES.map((v, i) => `WHEN ${i} THEN ${v}`).join(" ")} ELSE 0 END), 0) AS rubies,
  COALESCE(SUM(CASE WHEN r.coins_verified = 1 THEN MIN(c.coins, r.coins) ELSE 0 END), 0) AS blueCoins,
  COUNT(r.level_id) AS completed
FROM completions c JOIN ratings r ON r.level_id = c.level_id
WHERE c.account_id = ?`;

function blueprintPoints(accountID) {
  return q("SELECT COALESCE(SUM(1 + feature), 0) AS p FROM ratings WHERE creator_account_id = ?")
    .get(accountID).p;
}

function userStats(accountID) {
  const user = q("SELECT * FROM users WHERE account_id = ?").get(accountID);
  const s = q(STATS_SQL).get(accountID);
  const bp = blueprintPoints(accountID);
  const creatorName = user ? null
    : q("SELECT creator_name FROM ratings WHERE creator_account_id = ? LIMIT 1").get(accountID)?.creator_name;
  return {
    accountID,
    username: user?.username ?? creatorName ?? "",
    role: roleOf(user),
    banned: !!user?.banned,
    sparks: s.sparks,
    planets: s.planets,
    rubies: s.rubies,
    blueCoins: s.blueCoins,
    completed: s.completed,
    blueprintPoints: bp,
  };
}

async function validateArgon(token) {
  if (ALLOW_DEV_AUTH && token.startsWith("dev:")) {
    const [, id, name] = token.split(":");
    return { account_id: Number(id), username: name };
  }
  const res = await fetch(`${ARGON_URL}/v2/token/validate`, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ token }),
  });
  if (!res.ok) throw new HttpError(502, `Argon returned HTTP ${res.status}`);
  const data = await res.json();
  if (!data.valid || !data.account_data) throw new HttpError(401, "Invalid Argon token");
  return data.account_data;
}

// ---------- routing ----------

const routes = [];
function route(method, pattern, opts, handler) {
  const keys = [];
  const re = new RegExp("^" + pattern.replace(/:(\w+)/g, (_, k) => { keys.push(k); return "([^/]+)"; }) + "/?$");
  routes.push({ method, re, keys, opts, handler });
}

function requireRole(ctx, ...roles) {
  if (!ctx.user) throw new HttpError(401, "Not logged in");
  if (!roles.includes(ctx.role)) throw new HttpError(403, "You don't have permission to do that");
}

// --- auth ---

route("POST", "/auth/login", {}, async (ctx) => {
  const token = str(ctx.body.token, 512);
  if (!token) throw new HttpError(400, "Missing token");
  const acc = await validateArgon(token);
  const accountID = int(acc.account_id, "account");
  const username = str(acc.username, 32);
  q(`INSERT INTO users (account_id, username, created_at) VALUES (?, ?, ?)
     ON CONFLICT(account_id) DO UPDATE SET username = excluded.username`).run(accountID, username, now());
  const session = crypto.randomBytes(32).toString("hex");
  q("INSERT INTO sessions (token, account_id, created_at) VALUES (?, ?, ?)").run(session, accountID, now());
  const user = q("SELECT * FROM users WHERE account_id = ?").get(accountID);
  return { session, accountID, username, role: roleOf(user) };
});

route("GET", "/me", { auth: true }, (ctx) => userStats(ctx.user.account_id));

// --- levels ---

route("GET", "/levels", {}, (ctx) => {
  const ids = String(ctx.query.get("ids") || "").split(",").filter(Boolean).slice(0, 100).map((v) => int(v, "id", 1));
  if (!ids.length) return { levels: [] };
  const rows = q(`SELECT * FROM ratings WHERE level_id IN (${ids.map(() => "?").join(",")})`).all(...ids);
  return { levels: rows.map(ratingJson) };
});

route("GET", "/levels/:id", {}, (ctx) => {
  const id = int(ctx.params.id, "level ID", 1);
  return ratingJson(q("SELECT * FROM ratings WHERE level_id = ?").get(id));
});

route("POST", "/levels/:id/rate", { auth: true }, (ctx) => {
  requireRole(ctx, "owner", "mod");
  const id = int(ctx.params.id, "level ID", 1);
  const b = ctx.body;
  const stars = int(b.stars, "rating", 1, 10);
  const feature = int(b.feature ?? 0, "feature", 0, 4);
  const demonType = stars === 10 ? int(b.demonType ?? 0, "demon type", 0, 4) : 0;
  const coins = int(b.coins ?? 0, "coins", 0, 3);
  q(`INSERT INTO ratings (level_id, stars, platformer, feature, demon_type, coins, coins_verified,
       creator_account_id, creator_name, level_name, rated_by, rated_at)
     VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
     ON CONFLICT(level_id) DO UPDATE SET stars = excluded.stars, platformer = excluded.platformer,
       feature = excluded.feature, demon_type = excluded.demon_type, coins = excluded.coins,
       coins_verified = excluded.coins_verified, creator_account_id = excluded.creator_account_id,
       creator_name = excluded.creator_name, level_name = excluded.level_name, rated_by = excluded.rated_by`)
    .run(id, stars, b.platformer ? 1 : 0, feature, demonType, coins, b.coinsVerified ? 1 : 0,
      int(b.creatorAccountID ?? 0, "creator"), str(b.creatorName, 32), str(b.levelName, 64),
      ctx.user.account_id, now());
  q("DELETE FROM suggestions WHERE level_id = ?").run(id);
  audit(ctx.user.account_id, "rate", { id, stars, feature });
  return ratingJson(q("SELECT * FROM ratings WHERE level_id = ?").get(id));
});

route("POST", "/levels/:id/unrate", { auth: true }, (ctx) => {
  requireRole(ctx, "owner", "mod");
  const id = int(ctx.params.id, "level ID", 1);
  q("DELETE FROM ratings WHERE level_id = ?").run(id);
  for (const slot of SLOTS) {
    if (Number(q("SELECT value FROM kv WHERE key = ?").get(slot)?.value) === id) q("DELETE FROM kv WHERE key = ?").run(slot);
  }
  audit(ctx.user.account_id, "unrate", { id });
  return { rated: false };
});

route("POST", "/levels/:id/complete", { auth: true }, (ctx) => {
  const id = int(ctx.params.id, "level ID", 1);
  if (ctx.userRow.banned) throw new HttpError(403, "You are banned from Rated Layouts");
  const r = q("SELECT * FROM ratings WHERE level_id = ?").get(id);
  if (!r) throw new HttpError(404, "This layout is not rated");
  const coins = int(ctx.body.coins ?? 0, "coins", 0, 3);
  const prev = q("SELECT * FROM completions WHERE account_id = ? AND level_id = ?").get(ctx.user.account_id, id);
  const usable = (n) => (r.coins_verified ? Math.min(n, r.coins) : 0);
  const reward = { sparks: 0, planets: 0, rubies: 0, blueCoins: 0, firstCompletion: !prev };
  if (!prev) {
    q("INSERT INTO completions (account_id, level_id, coins, completed_at) VALUES (?, ?, ?, ?)")
      .run(ctx.user.account_id, id, coins, now());
    if (r.platformer) reward.planets = r.stars; else reward.sparks = r.stars;
    reward.rubies = RUBIES[r.stars];
    reward.blueCoins = usable(coins);
  } else if (coins > prev.coins) {
    q("UPDATE completions SET coins = ? WHERE account_id = ? AND level_id = ?").run(coins, ctx.user.account_id, id);
    reward.blueCoins = usable(coins) - usable(prev.coins);
  }
  return { reward, stats: userStats(ctx.user.account_id) };
});

// --- lists ---

const LISTS = {
  recent: "1=1",
  classic: "platformer = 0",
  platformer: "platformer = 1",
  featured: "feature >= 1",
  demons: "stars = 10",
};

route("GET", "/lists/:type", {}, (ctx) => {
  const where = LISTS[ctx.params.type];
  if (!where) throw new HttpError(404, "Unknown list");
  const order = ctx.params.type === "demons"
    ? "CASE demon_type WHEN 1 THEN 0 WHEN 2 THEN 1 WHEN 0 THEN 2 WHEN 3 THEN 3 ELSE 4 END DESC, rated_at DESC"
    : "rated_at DESC";
  const rows = q(`SELECT * FROM ratings WHERE ${where} ORDER BY ${order} LIMIT ${LIST_LIMIT}`).all();
  return { levels: rows.map(ratingJson) };
});

// Featured slots: Daily, Weekly and Monthly Layouts (set by the owner / moderators).
const SLOTS = ["daily", "weekly", "monthly"];

function slotJson(slot) {
  const id = Number(q("SELECT value FROM kv WHERE key = ?").get(slot)?.value || 0);
  if (!id) return { slot, levelID: 0 };
  return { slot, levelID: id, rating: ratingJson(q("SELECT * FROM ratings WHERE level_id = ?").get(id)) };
}

function setSlot(ctx, slot) {
  requireRole(ctx, "owner", "mod");
  if (!SLOTS.includes(slot)) throw new HttpError(404, "Unknown slot");
  const id = int(ctx.body.levelID, "level ID", 0);
  if (id && !q("SELECT 1 FROM ratings WHERE level_id = ?").get(id)) {
    throw new HttpError(400, "Only rated layouts can be featured");
  }
  if (id) q("INSERT INTO kv (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").run(slot, String(id));
  else q("DELETE FROM kv WHERE key = ?").run(slot);
  audit(ctx.user.account_id, slot, { id });
  return slotJson(slot);
}

route("GET", "/featured", {}, () => Object.fromEntries(SLOTS.map((s) => [s, slotJson(s)])));
route("GET", "/featured/:slot", {}, (ctx) => {
  if (!SLOTS.includes(ctx.params.slot)) throw new HttpError(404, "Unknown slot");
  return slotJson(ctx.params.slot);
});
route("POST", "/featured/:slot", { auth: true }, (ctx) => setSlot(ctx, ctx.params.slot));
// Older mod versions
route("GET", "/weekly", {}, () => slotJson("weekly"));
route("POST", "/weekly", { auth: true }, (ctx) => setSlot(ctx, "weekly"));

// --- users / leaderboards ---

route("GET", "/users/:id", {}, (ctx) => userStats(int(ctx.params.id, "account ID", 1)));

route("GET", "/leaderboard/:type", {}, (ctx) => {
  const type = ctx.params.type;
  let rows;
  if (type === "creators") {
    rows = q(`SELECT r.creator_account_id AS accountID, MAX(r.creator_name) AS username, SUM(1 + r.feature) AS value
              FROM ratings r LEFT JOIN users u ON u.account_id = r.creator_account_id
              WHERE r.creator_account_id > 0 AND COALESCE(u.banned, 0) = 0
              GROUP BY r.creator_account_id ORDER BY value DESC LIMIT 100`).all();
  } else {
    const expr = {
      sparks: "SUM(CASE WHEN r.platformer = 0 THEN r.stars ELSE 0 END)",
      planets: "SUM(CASE WHEN r.platformer = 1 THEN r.stars ELSE 0 END)",
      rubies: `SUM(CASE r.stars ${RUBIES.map((v, i) => `WHEN ${i} THEN ${v}`).join(" ")} ELSE 0 END)`,
      coins: "SUM(CASE WHEN r.coins_verified = 1 THEN MIN(c.coins, r.coins) ELSE 0 END)",
    }[type];
    if (!expr) throw new HttpError(404, "Unknown leaderboard");
    rows = q(`SELECT u.account_id AS accountID, u.username AS username, ${expr} AS value
              FROM completions c JOIN ratings r ON r.level_id = c.level_id JOIN users u ON u.account_id = c.account_id
              WHERE u.banned = 0 GROUP BY u.account_id HAVING value > 0 ORDER BY value DESC LIMIT 100`).all();
  }
  return { entries: rows };
});

// --- community vote (suggestions) ---

route("POST", "/levels/:id/suggest", { auth: true }, (ctx) => {
  const id = int(ctx.params.id, "level ID", 1);
  if (ctx.userRow.banned) throw new HttpError(403, "You are banned from Rated Layouts");
  if (q("SELECT 1 FROM ratings WHERE level_id = ?").get(id)) throw new HttpError(400, "This layout is already rated");
  const b = ctx.body;
  q(`INSERT INTO suggestions (level_id, account_id, stars, platformer, level_name, creator_name, created_at)
     VALUES (?, ?, ?, ?, ?, ?, ?)
     ON CONFLICT(level_id, account_id) DO UPDATE SET stars = excluded.stars`)
    .run(id, ctx.user.account_id, int(b.stars, "rating", 1, 10), b.platformer ? 1 : 0,
      str(b.levelName, 64), str(b.creatorName, 32), now());
  const votes = q("SELECT COUNT(*) AS n FROM suggestions WHERE level_id = ?").get(id).n;
  return { votes };
});

route("GET", "/suggestions", { auth: true }, (ctx) => {
  requireRole(ctx, "owner", "mod");
  const rows = q(`SELECT level_id AS levelID, MAX(level_name) AS levelName, MAX(creator_name) AS creatorName,
                    COUNT(*) AS votes, ROUND(AVG(stars), 1) AS avgStars, MAX(platformer) AS platformer
                  FROM suggestions GROUP BY level_id ORDER BY votes DESC, MIN(created_at) ASC LIMIT ${LIST_LIMIT}`).all();
  return { suggestions: rows.map((r) => ({ ...r, platformer: !!r.platformer })) };
});

route("POST", "/suggestions/:id/dismiss", { auth: true }, (ctx) => {
  requireRole(ctx, "owner", "mod");
  const id = int(ctx.params.id, "level ID", 1);
  q("DELETE FROM suggestions WHERE level_id = ?").run(id);
  audit(ctx.user.account_id, "dismiss", { id });
  return { ok: true };
});

// --- owner management ---

route("GET", "/staff", {}, () => {
  const mods = q("SELECT account_id AS accountID, username FROM users WHERE role = 'mod' ORDER BY username").all();
  return { owner: process.env.OWNER_USERNAME || "Zalith9", mods };
});

function findUser(b) {
  const user = b.accountID
    ? q("SELECT * FROM users WHERE account_id = ?").get(int(b.accountID, "account ID", 1))
    : q("SELECT * FROM users WHERE lower(username) = lower(?)").get(str(b.username, 32));
  if (!user) throw new HttpError(404, "User not found. They need to log in to Rated Layouts once first.");
  return user;
}

route("POST", "/staff", { auth: true }, (ctx) => {
  requireRole(ctx, "owner");
  const user = findUser(ctx.body);
  const role = ctx.body.role === "mod" ? "mod" : "user";
  q("UPDATE users SET role = ? WHERE account_id = ?").run(role, user.account_id);
  audit(ctx.user.account_id, "role", { target: user.account_id, role });
  return { accountID: user.account_id, username: user.username, role };
});

route("POST", "/users/:id/ban", { auth: true }, (ctx) => {
  requireRole(ctx, "owner");
  const user = findUser({ accountID: ctx.params.id });
  if (roleOf(user) === "owner") throw new HttpError(400, "You can't ban the owner");
  const banned = ctx.body.banned ? 1 : 0;
  q("UPDATE users SET banned = ? WHERE account_id = ?").run(banned, user.account_id);
  if (banned) q("DELETE FROM sessions WHERE account_id = ?").run(user.account_id);
  audit(ctx.user.account_id, "ban", { target: user.account_id, banned });
  return userStats(user.account_id);
});

route("POST", "/users/:id/reset", { auth: true }, (ctx) => {
  requireRole(ctx, "owner");
  const id = int(ctx.params.id, "account ID", 1);
  q("DELETE FROM completions WHERE account_id = ?").run(id);
  audit(ctx.user.account_id, "reset", { target: id });
  return userStats(id);
});

route("GET", "/audit", { auth: true }, (ctx) => {
  requireRole(ctx, "owner");
  return { entries: q("SELECT * FROM audit_log ORDER BY id DESC LIMIT 100").all() };
});

route("GET", "/", {}, () => ({ name: "Rated Layouts server", ok: true }));

// ---------- server ----------

async function readBody(req) {
  let size = 0;
  const chunks = [];
  for await (const c of req) {
    size += c.length;
    if (size > 64 * 1024) throw new HttpError(413, "Body too large");
    chunks.push(c);
  }
  if (!chunks.length) return {};
  try { return JSON.parse(Buffer.concat(chunks).toString("utf8")) || {}; }
  catch { throw new HttpError(400, "Invalid JSON"); }
}

function authenticate(req) {
  const m = /^Bearer (\w+)$/.exec(req.headers.authorization || "");
  if (!m) return null;
  const s = q("SELECT * FROM sessions WHERE token = ?").get(m[1]);
  if (!s || s.created_at < now() - SESSION_DAYS * 86400) return null;
  return q("SELECT * FROM users WHERE account_id = ?").get(s.account_id) || null;
}

export const server = http.createServer(async (req, res) => {
  const send = (status, obj) => {
    res.writeHead(status, { "Content-Type": "application/json" });
    res.end(JSON.stringify(obj));
  };
  try {
    const url = new URL(req.url, "http://x");
    const match = routes.find((r) => r.method === req.method && r.re.test(url.pathname));
    if (!match) throw new HttpError(404, "Not found");
    const values = match.re.exec(url.pathname).slice(1);
    const userRow = authenticate(req);
    if (match.opts.auth && !userRow) throw new HttpError(401, "Not logged in");
    const ctx = {
      params: Object.fromEntries(match.keys.map((k, i) => [k, decodeURIComponent(values[i])])),
      query: url.searchParams,
      body: req.method === "POST" ? await readBody(req) : {},
      user: userRow,
      userRow,
      role: roleOf(userRow),
    };
    send(200, await match.handler(ctx));
  } catch (e) {
    if (!(e instanceof HttpError)) console.error(e);
    send(e.status || 500, { error: e instanceof HttpError ? e.message : "Internal server error" });
  }
});

const HOST = process.env.HOST || "0.0.0.0";
if (process.argv[1] && import.meta.url.endsWith(process.argv[1].split("/").pop())) {
  process.on("uncaughtException", (e) => console.error("Uncaught exception:", e));
  process.on("unhandledRejection", (e) => console.error("Unhandled rejection:", e));
  server.on("error", (e) => { console.error("Server failed to start:", e); process.exit(1); });
  server.listen(PORT, HOST, () =>
    console.log(`Rated Layouts server listening on ${HOST}:${PORT} (owner: ${OWNER_USERNAME}, db: ${DB_PATH})`));
}
