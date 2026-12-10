#include "Popups.hpp"

namespace rl {

HubPopup* HubPopup::create() {
    auto ret = new HubPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

static CCNode* bigButtonSprite(char const* frameName, char const* text) {
    auto node = CCNode::create();
    node->setContentSize({60.f, 70.f});
    auto icon = spr(frameName);
    float scale = 48.f / std::max(icon->getContentSize().width, icon->getContentSize().height);
    icon->setScale(scale);
    icon->setPosition({30.f, 42.f});
    node->addChild(icon);
    auto label = makeLabel(text, "bigFont.fnt", .3f);
    label->limitLabelWidth(60.f, .3f, .1f);
    label->setPosition({30.f, 7.f});
    node->addChild(label);
    return node;
}

bool HubPopup::init() {
    if (!Popup::init(420.f, 290.f, "GJ_square02.png")) return false;
    auto const w = m_size.width;
    auto const h = m_size.height;

    auto title = spr("RL_title.png");
    title->setScale(std::min(1.f, 300.f / title->getContentSize().width));
    title->setPosition({w / 2, h - 28.f});
    m_mainLayer->addChild(title);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);

    struct Big { char const* frame; char const* text; SEL_MenuHandler sel; };
    Big bigs[] = {
        {"RL_starBig.png", "Classic", menu_selector(HubPopup::onClassic)},
        {"RL_planetBig.png", "Platformer", menu_selector(HubPopup::onPlatformer)},
        {"RL_demonList01.png", "Demons", menu_selector(HubPopup::onDemons)},
        {"RL_daily01.png", "Daily", menu_selector(HubPopup::onDaily)},
        {"RL_weekly01.png", "Weekly", menu_selector(HubPopup::onWeekly)},
        {"RL_monthly01.png", "Monthly", menu_selector(HubPopup::onMonthly)},
    };
    for (int i = 0; i < 6; ++i) {
        auto btn = makeButton(bigButtonSprite(bigs[i].frame, bigs[i].text), this, bigs[i].sel);
        btn->setPosition({w / 2 + (i - 2.5f) * 64.f, h - 105.f});
        menu->addChild(btn);
    }

    struct Small { char const* text; SEL_MenuHandler sel; };
    Small smalls[] = {
        {"Recent", menu_selector(HubPopup::onRecent)},
        {"Featured", menu_selector(HubPopup::onFeatured)},
        {"Leaderboards", menu_selector(HubPopup::onLeaderboards)},
        {"My Stats", menu_selector(HubPopup::onMyStats)},
    };
    float xs[] = {-150.f, -62.f, 40.f, 145.f};
    for (int i = 0; i < 4; ++i) {
        auto btn = makeTextButton(smalls[i].text, this, smalls[i].sel, 0, .55f);
        btn->setPosition({w / 2 + xs[i], h - 180.f});
        menu->addChild(btn);
    }

    // Staff tools in the top right corner
    if (isStaff()) {
        auto suggestions = spr("RL_commVote01.png");
        suggestions->setScale(26.f / suggestions->getContentSize().height);
        auto btn = makeButton(suggestions, this, menu_selector(HubPopup::onSuggestions));
        btn->setPosition({w - 30.f, h - 70.f});
        menu->addChild(btn);
    }
    if (isOwner()) {
        auto panel = spr("RL_userPanel.png");
        panel->setScale(26.f / panel->getContentSize().height);
        auto btn = makeButton(panel, this, menu_selector(HubPopup::onManage));
        btn->setPosition({w - 30.f, h - 28.f});
        menu->addChild(btn);
    }

    m_status = makeLabel("", "goldFont.fnt", .45f);
    m_status->setPosition({w / 2, 62.f});
    m_mainLayer->addChild(m_status);

    this->updateCurrencyBar();
    if (hasSession()) {
        refreshMe([self = WeakRef(this)](std::optional<UserStats>) {
            if (auto popup = self.lock()) popup->updateCurrencyBar();
        });
    }
    return true;
}

void HubPopup::updateCurrencyBar() {
    if (m_currencyBar) m_currencyBar->removeFromParent();
    m_currencyBar = CCNode::create();
    m_currencyBar->setPosition({m_size.width / 2, 28.f});
    m_mainLayer->addChild(m_currencyBar);

    auto const& stats = myStats();
    if (!stats) {
        auto label = makeLabel(hasSession() ? "Loading stats..." : "Open My Stats to log in", "bigFont.fnt", .35f);
        m_currencyBar->addChild(label);
        return;
    }
    struct Item { char const* frame; int value; };
    Item items[] = {
        {"RL_starSmall.png", stats->sparks},
        {"RL_planetSmall.png", stats->planets},
        {"RL_currencyRuby.png", stats->rubies},
        {"RL_BlueCoinSmall.png", stats->blueCoins},
        {"RL_blueprintPoint01.png", stats->blueprintPoints},
    };
    float x = -160.f;
    for (auto const& item : items) {
        auto node = iconCount(spr(item.frame), 16.f, formatNum(item.value), .4f);
        node->setAnchorPoint({0.f, .5f});
        node->setPosition({x, 0.f});
        m_currencyBar->addChild(node);
        x += 68.f;
    }
}

void HubPopup::openList(std::string const& type, std::string const& empty) {
    if (m_busy) return;
    m_busy = true;
    m_status->setString("Loading...");
    get("/lists/" + type, [self = WeakRef(this), empty](JsonResult res) {
        auto popup = self.lock();
        if (popup) {
            popup->m_busy = false;
            popup->m_status->setString("");
        }
        if (res.isErr()) {
            showError("Rated Layouts", res.unwrapErr());
            return;
        }
        std::vector<int> ids;
        auto json = res.unwrap();
        if (json.contains("levels") && json["levels"].isArray()) {
            for (auto const& entry : json["levels"]) {
                auto rating = Rating::fromJson(entry);
                cacheRating(rating);
                ids.push_back(rating.levelID);
            }
        }
        openLevelList(ids, empty);
    });
}

void HubPopup::onClassic(CCObject*) { this->openList("classic", "No classic layouts have been rated yet."); }
void HubPopup::onPlatformer(CCObject*) { this->openList("platformer", "No platformer layouts have been rated yet."); }
void HubPopup::onDemons(CCObject*) { this->openList("demons", "No demon layouts have been rated yet."); }
void HubPopup::onRecent(CCObject*) { this->openList("recent", "No layouts have been rated yet."); }
void HubPopup::onFeatured(CCObject*) { this->openList("featured", "No layouts have been featured yet."); }

void HubPopup::openFeatured(std::string const& slot) {
    if (m_busy) return;
    std::string name = "Featured";
    for (auto const& s : FEATURED_SLOTS) {
        if (slot == s.id) name = s.name;
    }
    m_busy = true;
    m_status->setString("Loading...");
    get("/featured/" + slot, [self = WeakRef(this), name](JsonResult res) {
        auto popup = self.lock();
        if (popup) {
            popup->m_busy = false;
            popup->m_status->setString("");
        }
        if (res.isErr()) {
            showError(name + " Layout", res.unwrapErr());
            return;
        }
        auto json = res.unwrap();
        int id = jInt(json, "levelID");
        if (json.contains("rating")) {
            auto rating = Rating::fromJson(json["rating"]);
            if (rating.rated) cacheRating(rating);
        }
        openLevelList(id > 0 ? std::vector<int>{id} : std::vector<int>{},
            fmt::format("There is no {} Layout right now. Check back later!", name));
    });
}

void HubPopup::onDaily(CCObject*) { this->openFeatured("daily"); }
void HubPopup::onWeekly(CCObject*) { this->openFeatured("weekly"); }
void HubPopup::onMonthly(CCObject*) { this->openFeatured("monthly"); }

void HubPopup::onLeaderboards(CCObject*) {
    LeaderboardPopup::create()->show();
}

void HubPopup::onMyStats(CCObject*) {
    StatsPopup::create(0, "")->show();
}

void HubPopup::onSuggestions(CCObject*) {
    SuggestionsPopup::create()->show();
}

void HubPopup::onManage(CCObject*) {
    ManagePopup::create()->show();
}

} // namespace rl
