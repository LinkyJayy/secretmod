import { test } from "node:test";
import assert from "node:assert/strict";

process.env.DB_PATH = ":memory:";
process.env.ALLOW_DEV_AUTH = "1";
const { server } = await import("./server.js");
await new Promise((r) => server.listen(0, r));
const base = `http://127.0.0.1:${server.address().port}`;

async function call(method, path, body, session) {
  const res = await fetch(base + path, {
    method,
    headers: { "Content-Type": "application/json", ...(session ? { Authorization: `Bearer ${session}` } : {}) },
    body: body ? JSON.stringify(body) : undefined,
  });
  return { status: res.status, body: await res.json() };
}
const login = async (id, name) => (await call("POST", "/auth/login", { token: `dev:${id}:${name}` })).body;

test("full flow", async () => {
  const owner = await login(1, "Zalith9");
  assert.equal(owner.role, "owner");
  const player = await login(2, "Player");
  assert.equal(player.role, "user");

  // players can't rate
  assert.equal((await call("POST", "/levels/100/rate", { stars: 5 }, player.session)).status, 403);
  // suggestions
  assert.equal((await call("POST", "/levels/100/suggest", { stars: 4, levelName: "L" }, player.session)).body.votes, 1);
  assert.equal((await call("GET", "/suggestions", null, owner.session)).body.suggestions[0].votes, 1);

  // owner rates
  const r = await call("POST", "/levels/100/rate", { stars: 5, feature: 1, coins: 2, coinsVerified: true,
    creatorAccountID: 3, creatorName: "Maker", levelName: "L" }, owner.session);
  assert.equal(r.body.stars, 5);
  assert.equal((await call("GET", "/suggestions", null, owner.session)).body.suggestions.length, 0);
  await call("POST", "/levels/200/rate", { stars: 3, platformer: true }, owner.session);

  // completions
  let c = await call("POST", "/levels/100/complete", { coins: 1 }, player.session);
  assert.deepEqual(c.body.reward, { sparks: 5, planets: 0, rubies: 175, blueCoins: 1, firstCompletion: true });
  c = await call("POST", "/levels/100/complete", { coins: 3 }, player.session);
  assert.equal(c.body.reward.blueCoins, 1);
  assert.equal(c.body.reward.sparks, 0);
  c = await call("POST", "/levels/200/complete", {}, player.session);
  assert.equal(c.body.stats.planets, 3);
  assert.equal(c.body.stats.blueCoins, 2);

  // creator points
  assert.equal((await call("GET", "/users/3")).body.blueprintPoints, 2);
  assert.equal((await call("GET", "/leaderboard/creators")).body.entries[0].username, "Maker");
  assert.equal((await call("GET", "/leaderboard/sparks")).body.entries[0].value, 5);

  // lists, batch, weekly
  assert.equal((await call("GET", "/lists/platformer")).body.levels[0].levelID, 200);
  assert.equal((await call("GET", "/levels?ids=100,200,300")).body.levels.length, 2);
  assert.equal((await call("POST", "/weekly", { levelID: 999 }, owner.session)).status, 400);
  await call("POST", "/weekly", { levelID: 100 }, owner.session);
  assert.equal((await call("GET", "/weekly")).body.levelID, 100);
  await call("POST", "/featured/daily", { levelID: 200 }, owner.session);
  await call("POST", "/featured/monthly", { levelID: 100 }, owner.session);
  let f = (await call("GET", "/featured")).body;
  assert.deepEqual([f.daily.levelID, f.weekly.levelID, f.monthly.levelID], [200, 100, 100]);
  assert.equal((await call("POST", "/featured/yearly", { levelID: 100 }, owner.session)).status, 404);
  assert.equal((await call("POST", "/featured/daily", { levelID: 100 }, player.session)).status, 403);

  // staff management
  assert.equal((await call("POST", "/staff", { username: "player", role: "mod" }, player.session)).status, 403);
  assert.equal((await call("POST", "/staff", { username: "player", role: "mod" }, owner.session)).body.role, "mod");
  assert.equal((await call("POST", "/levels/300/rate", { stars: 2 }, player.session)).status, 200);

  // ban + reset
  await call("POST", "/users/2/ban", { banned: true }, owner.session);
  assert.equal((await call("GET", "/me", null, player.session)).status, 401);
  assert.equal((await call("GET", "/leaderboard/sparks")).body.entries.length, 0);
  assert.equal((await call("POST", "/users/1/ban", { banned: true }, owner.session)).status, 400);
  assert.equal((await call("POST", "/users/2/reset", {}, owner.session)).body.sparks, 0);

  // unrate
  await call("POST", "/levels/100/unrate", {}, owner.session);
  assert.equal((await call("GET", "/levels/100")).body.rated, false);
  assert.equal((await call("GET", "/weekly")).body.levelID, 0);
  f = (await call("GET", "/featured")).body;
  assert.deepEqual([f.daily.levelID, f.monthly.levelID], [200, 0]);
  server.close();
});
