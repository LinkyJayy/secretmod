#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace rl {

// The GD username that owns and manages Rated Layouts. The server enforces this too.
inline constexpr char const* OWNER_USERNAME = "Zalith9";

// ---------- data ----------

enum class Feature { None = 0, Featured = 1, Epic = 2, Legendary = 3, Mythic = 4 };

struct Rating {
    int levelID = 0;
    bool rated = false;
    int stars = 0;            // Sparks (classic) or Planets (platformer)
    bool platformer = false;
    int feature = 0;          // Feature enum
    int demonType = 0;        // 0 hard, 1 easy, 2 medium, 3 insane, 4 extreme
    int coins = 0;
    bool coinsVerified = false;
    int creatorAccountID = 0;
    std::string creatorName;
    std::string levelName;

    static Rating fromJson(matjson::Value const& json);
};

struct UserStats {
    int accountID = 0;
    std::string username;
    std::string role = "user";
    bool banned = false;
    int sparks = 0;
    int planets = 0;
    int rubies = 0;
    int blueCoins = 0;
    int completed = 0;
    int blueprintPoints = 0;

    static UserStats fromJson(matjson::Value const& json);
};

// Daily / Weekly / Monthly Layouts
struct FeaturedSlot {
    char const* id;     // server slot name
    char const* name;   // display name
    char const* sprite; // button sprite
};
inline constexpr FeaturedSlot FEATURED_SLOTS[] = {
    {"daily", "Daily", "RL_daily01.png"},
    {"weekly", "Weekly", "RL_weekly01.png"},
    {"monthly", "Monthly", "RL_monthly01.png"},
};

// ---------- json helpers ----------

int jInt(matjson::Value const& json, std::string_view key, int def = 0);
bool jBool(matjson::Value const& json, std::string_view key, bool def = false);
std::string jStr(matjson::Value const& json, std::string_view key, std::string def = "");

// ---------- networking ----------

using JsonResult = Result<matjson::Value>;
using JsonCallback = std::function<void(JsonResult)>;

std::string serverUrl();

// Unauthenticated request. `body` is only sent for POST.
void request(std::string method, std::string path, std::optional<matjson::Value> body, JsonCallback cb);
inline void get(std::string path, JsonCallback cb) { request("GET", std::move(path), std::nullopt, std::move(cb)); }

// Authenticated request: logs in with Argon first if needed.
void authed(std::string method, std::string path, std::optional<matjson::Value> body, JsonCallback cb);

// ---------- session / roles ----------

bool hasSession();
void logout();
void ensureSession(std::function<void(Result<>)> cb);
std::string const& role();
bool isOwner();
bool isStaff();     // owner or mod: can rate
void refreshMe(std::function<void(std::optional<UserStats>)> cb = nullptr);
std::optional<UserStats> const& myStats();
void setMyStats(UserStats const& stats);

// ---------- rating cache ----------

std::optional<Rating> cachedRating(int levelID);
void cacheRating(Rating const& rating);
void fetchRating(int levelID, std::function<void(std::optional<Rating>)> cb);
// Batches lookups for many levels (used by level cells).
void fetchRatingBatched(int levelID, std::function<void(Rating const&)> cb);

// Number of the level's user coins collected (GD's own storage). Optionally per coin, in order.
int collectedCoins(GJGameLevel* level, std::vector<bool>* perCoin = nullptr);

// ---------- ui helpers ----------

std::string frame(std::string_view name); // "RL_starBig.png" -> "<mod id>/RL_starBig.png"
CCSprite* spr(std::string_view name);     // never returns nullptr
CCSprite* rewardIcon(bool platformer, int size = 0); // size: 0 small, 1 medium, 2 big
int difficultyFrame(Rating const& r);     // for GJDifficultySprite::updateDifficultyFrame
char const* featureName(int feature);
char const* demonName(int demonType);
std::string formatNum(int n);

// Opens a level browser showing the given level IDs (GD "type 19" search).
void openLevelList(std::vector<int> const& ids, std::string const& emptyMessage);

void showError(std::string const& title, std::string const& message);

} // namespace rl
