#include "Popups.hpp"

namespace rl {

ManagePopup* ManagePopup::create() {
    auto ret = new ManagePopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ManagePopup::init() {
    if (!Popup::init(360.f, 280.f)) return false;
    auto const w = m_size.width;
    auto const h = m_size.height;
    this->setTitle("Manage Rated Layouts");

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);

    // --- Moderators ---
    auto modTitle = iconCount(spr("RL_userHammer.png"), 18.f, "Moderators", .45f);
    modTitle->setPosition({w / 2, h - 52.f});
    m_mainLayer->addChild(modTitle);

    m_staffLabel = makeLabel("Loading...", "chatFont.fnt", .7f);
    m_staffLabel->setPosition({w / 2, h - 74.f});
    m_mainLayer->addChild(m_staffLabel);

    m_userInput = TextInput::create(150.f, "Username");
    m_userInput->setCommonFilter(CommonFilter::Name);
    m_userInput->setMaxCharCount(20);
    m_userInput->setPosition({100.f, h - 105.f});
    m_mainLayer->addChild(m_userInput);

    auto add = makeTextButton("Add", this, menu_selector(ManagePopup::onAddMod), 0, .55f);
    add->setPosition({222.f, h - 105.f});
    menu->addChild(add);
    auto remove = makeTextButton("Remove", this, menu_selector(ManagePopup::onRemoveMod), 0, .55f, "GJ_button_06.png");
    remove->setPosition({295.f, h - 105.f});
    menu->addChild(remove);

    // --- Weekly ---
    auto weeklyTitle = iconCount(spr("RL_weekly01.png"), 18.f, "Weekly Layout", .45f);
    weeklyTitle->setPosition({w / 2, h - 145.f});
    m_mainLayer->addChild(weeklyTitle);

    m_weeklyLabel = makeLabel("", "chatFont.fnt", .7f);
    m_weeklyLabel->setPosition({w / 2, h - 166.f});
    m_mainLayer->addChild(m_weeklyLabel);

    m_weeklyInput = TextInput::create(150.f, "Level ID");
    m_weeklyInput->setCommonFilter(CommonFilter::Uint);
    m_weeklyInput->setMaxCharCount(12);
    m_weeklyInput->setPosition({100.f, h - 195.f});
    m_mainLayer->addChild(m_weeklyInput);

    auto set = makeTextButton("Set", this, menu_selector(ManagePopup::onSetWeekly), 0, .55f);
    set->setPosition({222.f, h - 195.f});
    menu->addChild(set);
    auto clear = makeTextButton("Clear", this, menu_selector(ManagePopup::onClearWeekly), 0, .55f, "GJ_button_06.png");
    clear->setPosition({295.f, h - 195.f});
    menu->addChild(clear);

    // --- Suggestions ---
    auto suggestions = makeTextButton("Community Votes", this, menu_selector(ManagePopup::onSuggestions), 0, .6f, "GJ_button_02.png");
    suggestions->setPosition({w / 2, 28.f});
    menu->addChild(suggestions);

    this->load();
    return true;
}

void ManagePopup::load() {
    get("/staff", [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (!popup) return;
        if (res.isErr()) {
            popup->m_staffLabel->setString("Failed to load staff");
            return;
        }
        auto json = res.unwrap();
        std::string names;
        if (json.contains("mods") && json["mods"].isArray()) {
            for (auto const& mod : json["mods"]) {
                if (!names.empty()) names += ", ";
                names += jStr(mod, "username");
            }
        }
        popup->m_staffLabel->setString(names.empty() ? "No moderators yet" : names.c_str());
        popup->m_staffLabel->limitLabelWidth(popup->m_size.width - 40.f, .7f, .2f);
    });
    get("/weekly", [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (!popup || res.isErr()) return;
        auto json = res.unwrap();
        int id = jInt(json, "levelID");
        std::string name = json.contains("rating") ? jStr(json["rating"], "levelName") : "";
        popup->m_weeklyLabel->setString(id > 0
            ? fmt::format("Current: {} ({})", name.empty() ? "Unknown" : name, id).c_str()
            : "No Weekly Layout set");
    });
}

void ManagePopup::setRole(std::string const& role) {
    auto name = m_userInput->getString();
    if (name.empty() || m_busy) return;
    m_busy = true;
    authed("POST", "/staff", matjson::makeObject({{"username", name}, {"role", role}}), [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (popup) popup->m_busy = false;
        if (res.isErr()) {
            showError("Moderators", res.unwrapErr());
            return;
        }
        auto json = res.unwrap();
        Notification::create(fmt::format("{} is now {}", jStr(json, "username"),
            jStr(json, "role") == "mod" ? "a moderator" : "a regular user"), NotificationIcon::Success)->show();
        if (popup) {
            popup->m_userInput->setString("");
            popup->load();
        }
    });
}

void ManagePopup::onAddMod(CCObject*) { this->setRole("mod"); }
void ManagePopup::onRemoveMod(CCObject*) { this->setRole("user"); }

void ManagePopup::setWeekly(int levelID) {
    if (m_busy) return;
    m_busy = true;
    authed("POST", "/weekly", matjson::makeObject({{"levelID", levelID}}), [self = WeakRef(this), levelID](JsonResult res) {
        auto popup = self.lock();
        if (popup) popup->m_busy = false;
        if (res.isErr()) {
            showError("Weekly Layout", res.unwrapErr());
            return;
        }
        Notification::create(levelID ? "Weekly Layout updated!" : "Weekly Layout cleared", NotificationIcon::Success)->show();
        if (popup) popup->load();
    });
}

void ManagePopup::onSetWeekly(CCObject*) {
    auto text = m_weeklyInput->getString();
    int id = 0;
    try { id = std::stoi(text); } catch (...) { id = 0; }
    if (id <= 0) {
        showError("Weekly Layout", "Enter the ID of a rated layout.");
        return;
    }
    this->setWeekly(id);
}

void ManagePopup::onClearWeekly(CCObject*) {
    this->setWeekly(0);
}

void ManagePopup::onSuggestions(CCObject*) {
    SuggestionsPopup::create()->show();
}

} // namespace rl
