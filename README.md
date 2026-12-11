# Blueprints (formerly Rated Layouts)

A Geode mod for Geometry Dash **2.2091** (Windows and Android64, Geode **v6.1.0**) that adds a separate rating system for layouts, plus the small server it talks to.

| Thing | In-game name | Like |
|---|---|---|
| Classic rating | Sparks (`RL_star*` sprites) | Stars |
| Platformer rating | Planets (`RL_planet*` sprites) | Moons |
| Currency | Rubies (`RL_*Ruby*` sprites) | Mana Orbs |
| Coins | Blue Coins (`RL_BlueCoin1-4`, `RL_BlueCoinEmpty1-4` once collected) | User coins |
| Creator points | Blueprint Points (`RL_blueprintPoint01`) | Creator Points |

## What's in the mod

- **Level page**: rated layouts show their Sparks/Planets, Blue Coins and a difficulty face and feature state that match the Blueprints rating.
  - **Zalith9** (and any moderators Zalith9 adds) get a hammer button to rate, re-rate or unrate a layout and make it the Daily, Weekly or Monthly Layout.
  - Everyone else gets a **Community Vote** button to suggest a rating for unrated layouts.
- **Playing**: user coins in rated layouts become spinning Blue Coins (faded `Empty` coins if you already collected them). Beating a rated layout gives Sparks or Planets, Rubies and Blue Coins (Blue Coins only count once the coins are verified).
- **Create tab** → Blueprints button opens the menu: Classic, Platformer, Demons, Daily / Weekly / Monthly Layouts, Recent, Featured, Leaderboards (Sparks, Planets, Rubies, Blue Coins, Creators by Blueprint Points) and My Stats.
- **Profiles**: a Blueprints button shows anyone's stats. For Zalith9 it also has **Make Mod / Ban / Reset Stats**.
- **Owner panel** (Zalith9 only, from the Blueprints menu): add or remove moderators, set or clear the Daily, Weekly and Monthly Layouts, and review Community Votes.
- **Level lists**: rated layouts get a small Sparks/Planets badge in search results.

Logging in uses [Argon](https://github.com/GlobedGD/argon), so the server knows which GD account is really Zalith9. Nobody can rate just by changing their name in the mod.

## Building

Every push builds the mod in GitHub Actions (`.github/workflows/build.yml`) for Windows and Android64. The `.geode` file is in the **Build Output** artifact of the run.

Local build: install the [Geode CLI and SDK](https://docs.geode-sdk.org/getting-started/), then `geode build`.

## Running the server

The mod needs the server in `server/` running somewhere public.

```sh
cd server
node server.js           # Node.js 22.13+ is required, no npm install needed
# or: docker build -t rated-layouts . && docker run -p 8787:8787 -v rl-data:/data rated-layouts
```

Environment variables: `PORT` (default 8787), `DB_PATH` (SQLite file), `OWNER_USERNAME` (default `Zalith9`), `OWNER_ACCOUNT_ID` (optional: pin the owner to one GD account ID, recommended), `ARGON_URL`.

The mod connects to `https://rated-layouts-production.up.railway.app` by default (`server-url` in `mod.json`). Players can change it in the mod settings.

Tests: `cd server && npm test`.
