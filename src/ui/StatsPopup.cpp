#include "Popups.hpp"

namespace rl {

StatsPopup* StatsPopup::create(int accountID, std::string const& username) {
    auto ret = new StatsPopup();
    if (ret->init(accountID, username)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool StatsPopup::init(int accountID, std::string const& username) {
    if (!Popup::init(330.f, 270.f)) return false;
    int myAccount = GJAccountManager::sharedState()->m_accountID;
    m_self = accountID == 0 || accountID == myAccount;
    m_accountID = m_self ? myAccount : accountID;
    m_username = m_self ? std::string(GJAccountManager::sharedState()->m_username) : username;
    this->setTitle(m_username.empty() ? "Rated Layouts" : m_username);

    m_content = CCNode::create();
    m_mainLayer->addChild(m_content);

    auto loading = makeLabel(m_self && !hasSession() ? "Logging in..." : "Loading...", "goldFont.fnt", .5f);
    loading->setPosition({m_size.width / 2, m_size.height / 2});
    m_content->addChild(loading);

    this->load();
    return true;
}

void StatsPopup::load() {
    auto onResult = [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (!popup) return;
        popup->m_busy = false;
        if (res.isErr()) {
            popup->m_content->removeAllChildren();
            auto err = CCLabelBMFont::create(res.unwrapErr().c_str(), "chatFont.fnt", popup->m_size.width - 40.f, kCCTextAlignmentCenter);
            err->setPosition({popup->m_size.width / 2, popup->m_size.height / 2});
            popup->m_content->addChild(err);
            return;
        }
        popup->m_stats = UserStats::fromJson(res.unwrap());
        if (popup->m_self) setMyStats(*popup->m_stats);
        popup->build();
    };
    if (m_self) {
        authed("GET", "/me", std::nullopt, onResult);
    } else {
        get(fmt::format("/users/{}", m_accountID), onResult);
    }
}

void StatsPopup::build() {
    m_content->removeAllChildren();
    auto const& s = *m_stats;
    auto const w = m_size.width;
    auto const h = m_size.height;

    if (!s.username.empty()) {
        m_username = s.username;
        this->setTitle(m_username);
    }

    // Role badge
    if (s.role == "owner" || s.role == "mod" || s.banned) {
        auto badge = iconCount(
            spr(s.role == "owner" ? "RL_userPanel.png" : "RL_userHammer.png"), 16.f,
            s.banned ? "Banned" : (s.role == "owner" ? "Owner" : "Moderator"), .4f
        );
        badge->setPosition({w / 2, h - 48.f});
        m_content->addChild(badge);
    }

    struct Row { char const* frame; char const* name; int value; ccColor3B color; };
    Row rows[] = {
        {"RL_starMed.png", "Sparks", s.sparks, {120, 220, 255}},
        {"RL_planetMed.png", "Planets", s.planets, {255, 180, 60}},
        {"RL_rubiesIcon.png", "Rubies", s.rubies, {255, 90, 90}},
        {"RL_BlueCoinUI.png", "Blue Coins", s.blueCoins, {80, 160, 255}},
        {"RL_blueprintPoint01.png", "Blueprint Points", s.blueprintPoints, {120, 200, 255}},
    };
    float y = h - 75.f;
    for (auto const& row : rows) {
        auto icon = spr(row.frame);
        icon->setScale(20.f / std::max(icon->getContentSize().width, icon->getContentSize().height));
        icon->setPosition({45.f, y});
        m_content->addChild(icon);

        auto name = makeLabel(row.name, "goldFont.fnt", .5f);
        name->setAnchorPoint({0.f, .5f});
        name->setPosition({65.f, y});
        m_content->addChild(name);

        auto value = makeLabel(formatNum(row.value), "bigFont.fnt", .45f);
        value->setAnchorPoint({1.f, .5f});
        value->setPosition({w - 35.f, y});
        value->setColor(row.color);
        m_content->addChild(value);
        y -= 27.f;
    }

    auto beaten = makeLabel(fmt::format("Rated layouts beaten: {}", s.completed), "chatFont.fnt", .8f);
    beaten->setPosition({w / 2, y + 2.f});
    m_content->addChild(beaten);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu);

    if (m_self) {
        auto logout = makeTextButton("Log Out", this, menu_selector(StatsPopup::onLogout), 0, .5f, "GJ_button_06.png");
        logout->setPosition({w / 2, 22.f});
        menu->addChild(logout);
    } else if (isOwner() && s.role != "owner") {
        auto mod = makeTextButton(s.role == "mod" ? "Remove Mod" : "Make Mod", this, menu_selector(StatsPopup::onToggleMod), 0, .5f, "GJ_button_02.png");
        auto ban = makeTextButton(s.banned ? "Unban" : "Ban", this, menu_selector(StatsPopup::onToggleBan), 0, .5f, "GJ_button_06.png");
        auto reset = makeTextButton("Reset Stats", this, menu_selector(StatsPopup::onReset), 0, .5f, "GJ_button_06.png");
        mod->setPosition({w / 2 - 100.f, 22.f});
        ban->setPosition({w / 2, 22.f});
        reset->setPosition({w / 2 + 100.f, 22.f});
        menu->addChild(mod);
        menu->addChild(ban);
        menu->addChild(reset);
    }
    handleTouchPriority(this);
}

void StatsPopup::onToggleMod(CCObject*) {
    if (m_busy || !m_stats) return;
    m_busy = true;
    auto body = matjson::makeObject({
        {"accountID", m_accountID},
        {"role", m_stats->role == "mod" ? "user" : "mod"},
    });
    authed("POST", "/staff", body, [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (res.isErr()) {
            showError("Moderators", res.unwrapErr());
            if (popup) popup->m_busy = false;
            return;
        }
        Notification::create(fmt::format("{} is now {}", jStr(res.unwrap(), "username"),
            jStr(res.unwrap(), "role") == "mod" ? "a moderator" : "a regular user"), NotificationIcon::Success)->show();
        if (popup) popup->load();
    });
}

void StatsPopup::onToggleBan(CCObject*) {
    if (m_busy || !m_stats) return;
    bool ban = !m_stats->banned;
    createQuickPopup(
        ban ? "Ban Player" : "Unban Player",
        ban ? fmt::format("Ban <cy>{}</c> from Rated Layouts? They will be hidden from leaderboards and can't earn rewards or vote.", m_username)
            : fmt::format("Unban <cy>{}</c>?", m_username),
        "Cancel", ban ? "Ban" : "Unban",
        [self = WeakRef(this), ban](FLAlertLayer*, bool confirm) {
            auto popup = self.lock();
            if (!confirm || !popup) return;
            popup->m_busy = true;
            authed("POST", fmt::format("/users/{}/ban", popup->m_accountID), matjson::makeObject({{"banned", ban}}), [self](JsonResult res) {
                auto popup = self.lock();
                if (res.isErr()) {
                    showError("Ban", res.unwrapErr());
                    if (popup) popup->m_busy = false;
                    return;
                }
                if (!popup) return;
                popup->m_busy = false;
                popup->m_stats = UserStats::fromJson(res.unwrap());
                popup->build();
            });
        }
    );
}

void StatsPopup::onReset(CCObject*) {
    if (m_busy) return;
    createQuickPopup(
        "Reset Stats",
        fmt::format("Reset all Rated Layouts progress of <cy>{}</c>? This can't be undone.", m_username),
        "Cancel", "Reset",
        [self = WeakRef(this)](FLAlertLayer*, bool confirm) {
            auto popup = self.lock();
            if (!confirm || !popup) return;
            popup->m_busy = true;
            authed("POST", fmt::format("/users/{}/reset", popup->m_accountID), matjson::Value::object(), [self](JsonResult res) {
                auto popup = self.lock();
                if (res.isErr()) {
                    showError("Reset Stats", res.unwrapErr());
                    if (popup) popup->m_busy = false;
                    return;
                }
                if (!popup) return;
                popup->m_busy = false;
                popup->m_stats = UserStats::fromJson(res.unwrap());
                popup->build();
            });
        }
    );
}

void StatsPopup::onLogout(CCObject*) {
    logout();
    Notification::create("Logged out of Rated Layouts", NotificationIcon::Info)->show();
    this->onClose(nullptr);
}

} // namespace rl
