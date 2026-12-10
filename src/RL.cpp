#include "RL.hpp"

#include <dankmeme.argon/argon.hpp>
#include <unordered_map>

namespace rl {

// ---------- json helpers ----------

int jInt(matjson::Value const& json, std::string_view key, int def) {
    if (!json.isObject() || !json.contains(key)) return def;
    auto const& v = json[key];
    if (v.isBool()) return v.asBool().unwrapOr(false) ? 1 : 0;
    return static_cast<int>(v.asInt().unwrapOr(def));
}

bool jBool(matjson::Value const& json, std::string_view key, bool def) {
    if (!json.isObject() || !json.contains(key)) return def;
    auto const& v = json[key];
    if (v.isNumber()) return v.asInt().unwrapOr(0) != 0;
    return v.asBool().unwrapOr(def);
}

std::string jStr(matjson::Value const& json, std::string_view key, std::string def) {
    if (!json.isObject() || !json.contains(key)) return def;
    return json[key].asString().unwrapOr(def);
}

Rating Rating::fromJson(matjson::Value const& json) {
    Rating r;
    r.rated = jBool(json, "rated");
    r.levelID = jInt(json, "levelID");
    r.stars = jInt(json, "stars");
    r.platformer = jBool(json, "platformer");
    r.feature = jInt(json, "feature");
    r.demonType = jInt(json, "demonType");
    r.coins = jInt(json, "coins");
    r.coinsVerified = jBool(json, "coinsVerified");
    r.creatorAccountID = jInt(json, "creatorAccountID");
    r.creatorName = jStr(json, "creatorName");
    r.levelName = jStr(json, "levelName");
    return r;
}

UserStats UserStats::fromJson(matjson::Value const& json) {
    UserStats s;
    s.accountID = jInt(json, "accountID");
    s.username = jStr(json, "username");
    s.role = jStr(json, "role", "user");
    s.banned = jBool(json, "banned");
    s.sparks = jInt(json, "sparks");
    s.planets = jInt(json, "planets");
    s.rubies = jInt(json, "rubies");
    s.blueCoins = jInt(json, "blueCoins");
    s.completed = jInt(json, "completed");
    s.blueprintPoints = jInt(json, "blueprintPoints");
    return s;
}

// ---------- networking ----------

static constexpr char const* UNAUTHORIZED = "__unauthorized__";

std::string serverUrl() {
    auto url = Mod::get()->getSettingValue<std::string>("server-url");
    while (!url.empty() && url.back() == '/') url.pop_back();
    return url;
}

static std::string s_session;
static int s_sessionAccount = 0;
static std::string s_role = "user";
static std::optional<UserStats> s_myStats;

static void loadSession() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    s_session = Mod::get()->getSavedValue<std::string>("session", "");
    s_sessionAccount = Mod::get()->getSavedValue<int>("session-account", 0);
    s_role = Mod::get()->getSavedValue<std::string>("role", "user");
}

static JsonResult parseResponse(web::WebResponse& res) {
    auto jsonRes = res.json();
    matjson::Value json = jsonRes.isOk() ? std::move(jsonRes).unwrap() : matjson::Value();
    if (!res.ok()) {
        int code = res.code();
        if (code == 401) return Err(std::string(UNAUTHORIZED));
        std::string msg = jStr(json, "error");
        if (msg.empty()) {
            msg = code <= 0
                ? std::string("Could not reach the Rated Layouts server. Check the Server URL in the mod settings.")
                : fmt::format("Server error (HTTP {})", code);
        }
        return Err(msg);
    }
    if (!json.isObject()) return Err(std::string("Invalid response from the Rated Layouts server."));
    return Ok(std::move(json));
}

static void rawRequest(std::string method, std::string path, std::optional<matjson::Value> body, bool auth, JsonCallback cb) {
    web::WebRequest req;
    req.header("Accept", "application/json");
    if (auth && !s_session.empty()) {
        req.header("Authorization", "Bearer " + s_session);
    }
    if (body) {
        req.bodyJSON(*body);
    }
    auto url = serverUrl() + path;
    async::spawn(req.send(std::move(method), std::move(url)), [cb = std::move(cb)](web::WebResponse res) {
        auto result = parseResponse(res);
        queueInMainThread([cb, result]() {
            cb(result);
        });
    });
}

void request(std::string method, std::string path, std::optional<matjson::Value> body, JsonCallback cb) {
    rawRequest(std::move(method), std::move(path), std::move(body), false, std::move(cb));
}

void authed(std::string method, std::string path, std::optional<matjson::Value> body, JsonCallback cb) {
    loadSession();
    ensureSession([method, path, body, cb](Result<> res) {
        if (res.isErr()) {
            cb(Err(res.unwrapErr()));
            return;
        }
        rawRequest(method, path, body, true, [method, path, body, cb](JsonResult result) {
            if (result.isErr() && result.unwrapErr() == UNAUTHORIZED) {
                // Session expired: log in again and retry once.
                logout();
                ensureSession([method, path, body, cb](Result<> res2) {
                    if (res2.isErr()) {
                        cb(Err(res2.unwrapErr()));
                        return;
                    }
                    rawRequest(method, path, body, true, [cb](JsonResult result2) {
                        if (result2.isErr() && result2.unwrapErr() == UNAUTHORIZED) {
                            cb(Err(std::string("Could not log in to Rated Layouts.")));
                            return;
                        }
                        cb(result2);
                    });
                });
                return;
            }
            cb(result);
        });
    });
}

// ---------- session ----------

bool hasSession() {
    loadSession();
    return !s_session.empty() && s_sessionAccount == GJAccountManager::sharedState()->m_accountID;
}

void logout() {
    s_session.clear();
    s_sessionAccount = 0;
    Mod::get()->setSavedValue<std::string>("session", "");
    Mod::get()->setSavedValue<int>("session-account", 0);
}

static std::vector<std::function<void(Result<>)>> s_pendingAuth;
static bool s_authing = false;

static void finishAuth(Result<> result) {
    s_authing = false;
    auto pending = std::move(s_pendingAuth);
    s_pendingAuth.clear();
    for (auto& cb : pending) cb(result);
}

void ensureSession(std::function<void(Result<>)> cb) {
    loadSession();
    int accountID = GJAccountManager::sharedState()->m_accountID;
    if (accountID <= 0) {
        cb(Err(std::string("You need to be logged into a Geometry Dash account to use Rated Layouts online features.")));
        return;
    }
    if (!s_session.empty() && s_sessionAccount == accountID) {
        cb(Ok());
        return;
    }
    s_pendingAuth.push_back(std::move(cb));
    if (s_authing) return;
    s_authing = true;

    Notification::create("Rated Layouts: logging in...", NotificationIcon::Loading)->show();

    async::spawn(argon::startAuth(), [](Result<std::string> res) {
        std::string token;
        std::string error;
        if (res.isOk()) token = std::move(res).unwrap();
        else error = std::move(res).unwrapErr();

        queueInMainThread([token, error]() {
            if (!error.empty()) {
                log::warn("Argon auth failed: {}", error);
                finishAuth(Err(fmt::format("Login failed: {}", error)));
                return;
            }
            rawRequest("POST", "/auth/login", matjson::makeObject({{"token", token}}), false, [](JsonResult result) {
                if (result.isErr()) {
                    auto err = result.unwrapErr();
                    finishAuth(Err(err == UNAUTHORIZED ? std::string("Login was rejected by the server.") : err));
                    return;
                }
                auto json = result.unwrap();
                s_session = jStr(json, "session");
                s_sessionAccount = jInt(json, "accountID");
                s_role = jStr(json, "role", "user");
                Mod::get()->setSavedValue<std::string>("session", s_session);
                Mod::get()->setSavedValue<int>("session-account", s_sessionAccount);
                Mod::get()->setSavedValue<std::string>("role", s_role);
                Notification::create("Rated Layouts: logged in!", NotificationIcon::Success)->show();
                finishAuth(Ok());
            });
        });
    });
}

std::string const& role() {
    loadSession();
    return s_role;
}

bool isOwner() {
    loadSession();
    if (hasSession()) return s_role == "owner";
    // Not logged in yet: guess from the GD account name (the server still checks).
    std::string name = GJAccountManager::sharedState()->m_username;
    return utils::string::toLower(name) == utils::string::toLower(OWNER_USERNAME);
}

bool isStaff() {
    return isOwner() || (hasSession() && s_role == "mod");
}

std::optional<UserStats> const& myStats() {
    return s_myStats;
}

void setMyStats(UserStats const& stats) {
    s_myStats = stats;
    if (!stats.role.empty() && stats.role != s_role) {
        s_role = stats.role;
        Mod::get()->setSavedValue<std::string>("role", s_role);
    }
}

void refreshMe(std::function<void(std::optional<UserStats>)> cb) {
    authed("GET", "/me", std::nullopt, [cb](JsonResult res) {
        if (res.isErr()) {
            log::warn("Failed to fetch Rated Layouts profile: {}", res.unwrapErr());
            if (cb) cb(std::nullopt);
            return;
        }
        auto stats = UserStats::fromJson(res.unwrap());
        setMyStats(stats);
        if (cb) cb(stats);
    });
}

// ---------- rating cache ----------

static std::unordered_map<int, Rating> s_ratings;

std::optional<Rating> cachedRating(int levelID) {
    auto it = s_ratings.find(levelID);
    if (it == s_ratings.end()) return std::nullopt;
    return it->second;
}

void cacheRating(Rating const& rating) {
    if (rating.levelID > 0) s_ratings[rating.levelID] = rating;
}

void fetchRating(int levelID, std::function<void(std::optional<Rating>)> cb) {
    get(fmt::format("/levels/{}", levelID), [levelID, cb](JsonResult res) {
        if (res.isErr()) {
            log::warn("Failed to fetch rating for {}: {}", levelID, res.unwrapErr());
            cb(std::nullopt);
            return;
        }
        auto rating = Rating::fromJson(res.unwrap());
        rating.levelID = levelID;
        cacheRating(rating);
        cb(rating);
    });
}

static std::unordered_map<int, std::vector<std::function<void(Rating const&)>>> s_batch;
static bool s_batchScheduled = false;

static void flushBatch() {
    s_batchScheduled = false;
    auto batch = std::move(s_batch);
    s_batch.clear();

    std::vector<int> ids;
    for (auto& [id, _] : batch) ids.push_back(id);

    for (size_t start = 0; start < ids.size(); start += 100) {
        std::vector<int> chunk(ids.begin() + start, ids.begin() + std::min(ids.size(), start + 100));
        std::string query;
        for (auto id : chunk) {
            if (!query.empty()) query += ",";
            query += std::to_string(id);
        }
        auto callbacks = std::make_shared<std::unordered_map<int, std::vector<std::function<void(Rating const&)>>>>();
        for (auto id : chunk) (*callbacks)[id] = std::move(batch[id]);

        get("/levels?ids=" + query, [chunk, callbacks](JsonResult res) {
            if (res.isErr()) {
                log::warn("Failed to fetch ratings: {}", res.unwrapErr());
                return;
            }
            auto json = res.unwrap();
            for (auto id : chunk) {
                Rating unrated;
                unrated.levelID = id;
                cacheRating(unrated);
            }
            if (json.contains("levels") && json["levels"].isArray()) {
                for (auto const& entry : json["levels"]) {
                    cacheRating(Rating::fromJson(entry));
                }
            }
            for (auto& [id, cbs] : *callbacks) {
                auto rating = cachedRating(id);
                if (!rating) continue;
                for (auto& cb : cbs) cb(*rating);
            }
        });
    }
}

void fetchRatingBatched(int levelID, std::function<void(Rating const&)> cb) {
    if (auto cached = cachedRating(levelID)) {
        cb(*cached);
        return;
    }
    s_batch[levelID].push_back(std::move(cb));
    if (!s_batchScheduled) {
        s_batchScheduled = true;
        queueInMainThread([] { flushBatch(); });
    }
}

// Number of the level's user coins that the player has collected (GD's own coin storage).
int collectedCoins(GJGameLevel* level, std::vector<bool>* perCoin) {
    auto gsm = GameStatsManager::sharedState();
    int count = 0;
    for (int i = 1; i <= level->m_coins; ++i) {
        std::string key = level->getCoinKey(i);
        bool has = gsm->hasUserCoin(key.c_str()) || gsm->hasPendingUserCoin(key.c_str());
        if (has) ++count;
        if (perCoin) perCoin->push_back(has);
    }
    return count;
}

// ---------- ui helpers ----------

std::string frame(std::string_view name) {
    return fmt::format("{}/{}", Mod::get()->getID(), name);
}

CCSprite* spr(std::string_view name) {
    auto full = frame(name);
    if (CCSpriteFrameCache::sharedSpriteFrameCache()->spriteFrameByName(full.c_str())) {
        if (auto s = CCSprite::createWithSpriteFrameName(full.c_str())) return s;
    }
    log::warn("Missing sprite {}", full);
    return CCSprite::create();
}

CCSprite* rewardIcon(bool platformer, int size) {
    static char const* stars[] = {"RL_starSmall.png", "RL_starMed.png", "RL_starBig.png"};
    static char const* planets[] = {"RL_planetSmall.png", "RL_planetMed.png", "RL_planetBig.png"};
    size = std::clamp(size, 0, 2);
    return spr(platformer ? planets[size] : stars[size]);
}

int difficultyFrame(Rating const& r) {
    switch (r.stars) {
        case 1: return -1; // auto
        case 2: return 1;  // easy
        case 3: return 2;  // normal
        case 4: case 5: return 3; // hard
        case 6: case 7: return 4; // harder
        case 8: case 9: return 5; // insane
        case 10:
            switch (r.demonType) {
                case 1: return 7;  // easy demon
                case 2: return 8;  // medium demon
                case 3: return 9;  // insane demon
                case 4: return 10; // extreme demon
                default: return 6; // hard demon
            }
        default: return 0;
    }
}

char const* featureName(int feature) {
    static char const* names[] = {"None", "Featured", "Epic", "Legendary", "Mythic"};
    return names[std::clamp(feature, 0, 4)];
}

char const* demonName(int demonType) {
    static char const* names[] = {"Hard", "Easy", "Medium", "Insane", "Extreme"};
    return names[std::clamp(demonType, 0, 4)];
}

std::string formatNum(int n) {
    auto s = std::to_string(std::abs(n));
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return n < 0 ? "-" + s : s;
}

void openLevelList(std::vector<int> const& ids, std::string const& emptyMessage) {
    if (ids.empty()) {
        FLAlertLayer::create("Rated Layouts", emptyMessage, "OK")->show();
        return;
    }
    std::string query;
    for (auto id : ids) {
        if (!query.empty()) query += ",";
        query += std::to_string(id);
    }
    auto search = GJSearchObject::create(SearchType::Type19, query);
    auto scene = LevelBrowserLayer::scene(search);
    CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(.5f, scene));
}

void showError(std::string const& title, std::string const& message) {
    FLAlertLayer::create(title.c_str(), message, "OK")->show();
}

} // namespace rl
