#pragma once

#include "../RL.hpp"

namespace rl {

// Small helpers shared by all popups.
CCMenuItemSpriteExtra* makeButton(CCNode* sprite, CCObject* target, SEL_MenuHandler sel, int tag = 0);
CCMenuItemSpriteExtra* makeTextButton(char const* text, CCObject* target, SEL_MenuHandler sel, int tag = 0, float scale = .7f, char const* bg = "GJ_button_01.png");
CCLabelBMFont* makeLabel(std::string const& text, char const* font, float scale);
// A node holding an icon followed by a number, centered on its position.
CCNode* iconCount(CCSprite* icon, float iconHeight, std::string const& text, float textScale = .5f);
// Fills a ScrollLayer with fixed-height rows (top to bottom).
void fillScroll(ScrollLayer* scroll, std::vector<CCNode*> const& rows, float rowHeight);

// ---- Rate a layout (owner / moderators) ----
class RatePopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    std::optional<Rating> m_existing;
    std::function<void(Rating const&)> m_onDone;
    int m_stars = 1;
    int m_feature = 0;
    int m_demonType = 0;
    bool m_coinsVerified = false;
    bool m_busy = false;

    GJDifficultySprite* m_face = nullptr;
    CCNode* m_starsNode = nullptr;
    CCLabelBMFont* m_featureLabel = nullptr;
    CCLabelBMFont* m_demonLabel = nullptr;
    CCMenu* m_demonRow = nullptr;
    CCNode* m_demonTitle = nullptr;

    bool init(GJGameLevel* level, std::optional<Rating> existing, std::function<void(Rating const&)> onDone);
    void refresh();
    void onStep(CCObject* sender);
    void onToggleCoins(CCObject* sender);
    void onSubmit(CCObject*);
    void onUnrate(CCObject*);
    void onFeatureSlot(CCObject* sender);

public:
    ~RatePopup() override;
    static RatePopup* create(GJGameLevel* level, std::optional<Rating> existing, std::function<void(Rating const&)> onDone);
};

// ---- Community vote: suggest a layout for rating ----
class SuggestPopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    int m_stars = 1;
    bool m_busy = false;
    CCNode* m_starsNode = nullptr;

    bool init(GJGameLevel* level);
    void refresh();
    void onStep(CCObject* sender);
    void onSend(CCObject*);

public:
    ~SuggestPopup() override;
    static SuggestPopup* create(GJGameLevel* level);
};

// ---- Main Rated Layouts menu ----
class HubPopup : public geode::Popup {
protected:
    bool m_busy = false;
    CCLabelBMFont* m_status = nullptr;
    CCNode* m_currencyBar = nullptr;

    bool init();
    void updateCurrencyBar();
    void openList(std::string const& type, std::string const& empty);
    void onClassic(CCObject*);
    void onPlatformer(CCObject*);
    void onDemons(CCObject*);
    void openFeatured(std::string const& slot);
    void onDaily(CCObject*);
    void onWeekly(CCObject*);
    void onMonthly(CCObject*);
    void onRecent(CCObject*);
    void onFeatured(CCObject*);
    void onLeaderboards(CCObject*);
    void onMyStats(CCObject*);
    void onSuggestions(CCObject*);
    void onManage(CCObject*);

public:
    static HubPopup* create();
};

// ---- Leaderboards ----
class LeaderboardPopup : public geode::Popup {
protected:
    ScrollLayer* m_scroll = nullptr;
    CCLabelBMFont* m_status = nullptr;
    std::string m_type;
    std::vector<CCMenuItemSpriteExtra*> m_tabs;

    bool init();
    void load(std::string const& type);
    void onTab(CCObject* sender);

public:
    static LeaderboardPopup* create();
};

// ---- Player stats (+ owner management of that player) ----
class StatsPopup : public geode::Popup {
protected:
    int m_accountID = 0;
    std::string m_username;
    bool m_self = false;
    std::optional<UserStats> m_stats;
    CCNode* m_content = nullptr;
    bool m_busy = false;

    bool init(int accountID, std::string const& username);
    void load();
    void build();
    void onToggleMod(CCObject*);
    void onToggleBan(CCObject*);
    void onReset(CCObject*);
    void onLogout(CCObject*);

public:
    // accountID 0 = yourself
    static StatsPopup* create(int accountID, std::string const& username);
};

// ---- Owner panel ----
class ManagePopup : public geode::Popup {
protected:
    TextInput* m_userInput = nullptr;
    TextInput* m_featuredInput = nullptr;
    CCLabelBMFont* m_staffLabel = nullptr;
    CCLabelBMFont* m_featuredLabel = nullptr;
    CCLabelBMFont* m_slotLabel = nullptr;
    int m_slot = 1; // index into FEATURED_SLOTS
    bool m_busy = false;

    bool init();
    void load();
    void setRole(std::string const& role);
    void setFeatured(int levelID);
    void onSlot(CCObject* sender);
    void onAddMod(CCObject*);
    void onRemoveMod(CCObject*);
    void onSetFeatured(CCObject*);
    void onClearFeatured(CCObject*);
    void onSuggestions(CCObject*);

public:
    static ManagePopup* create();
};

// ---- Suggestion queue (owner / moderators) ----
class SuggestionsPopup : public geode::Popup {
protected:
    ScrollLayer* m_scroll = nullptr;
    CCLabelBMFont* m_status = nullptr;
    std::vector<int> m_ids;

    bool init();
    void load();
    void onView(CCObject* sender);
    void onDismiss(CCObject* sender);
    void onViewAll(CCObject*);

public:
    static SuggestionsPopup* create();
};

} // namespace rl
