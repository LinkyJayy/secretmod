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
    if (!Popup::init(360.f, 290.f)) return false;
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

    // --- Daily / Weekly / Monthly ---
    auto featTitle = makeLabel("Daily / Weekly / Monthly Layouts", "goldFont.fnt", .5f);
    featTitle->setPosition({w / 2, h - 140.f});
    m_mainLayer->addChild(featTitle);

    m_featuredLabel = CCLabelBMFont::create("", "chatFont.fnt", w - 40.f, kCCTextAlignmentCenter);
    m_featuredLabel->setScale(.65f);
    m_featuredLabel->setPosition({w / 2, h - 162.f});
    m_mainLayer->addChild(m_featuredLabel);

    // Slot picker: < Weekly >
    auto left = CCSprite::createWithSpriteFrameName("navArrowBtn_001.png");
    left->setScale(.35f);
    left->setFlipX(true);
    auto prev = makeButton(left, this, menu_selector(ManagePopup::onSlot), -1);
    prev->setPosition({30.f, h - 207.f});
    menu->addChild(prev);
    m_slotLabel = makeLabel("", "bigFont.fnt", .4f);
    m_slotLabel->setPosition({72.f, h - 207.f});
    m_mainLayer->addChild(m_slotLabel);
    auto right = CCSprite::createWithSpriteFrameName("navArrowBtn_001.png");
    right->setScale(.35f);
    auto next = makeButton(right, this, menu_selector(ManagePopup::onSlot), 1);
    next->setPosition({114.f, h - 207.f});
    menu->addChild(next);

    m_featuredInput = TextInput::create(90.f, "Level ID");
    m_featuredInput->setCommonFilter(CommonFilter::Uint);
    m_featuredInput->setMaxCharCount(12);
    m_featuredInput->setPosition({180.f, h - 207.f});
    m_mainLayer->addChild(m_featuredInput);

    auto set = makeTextButton("Set", this, menu_selector(ManagePopup::onSetFeatured), 0, .5f);
    set->setPosition({255.f, h - 207.f});
    menu->addChild(set);
    auto clear = makeTextButton("Clear", this, menu_selector(ManagePopup::onClearFeatured), 0, .5f, "GJ_button_06.png");
    clear->setPosition({310.f, h - 207.f});
    menu->addChild(clear);
    this->onSlot(nullptr);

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
    get("/featured", [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (!popup) return;
        if (res.isErr()) {
            popup->m_featuredLabel->setString("Failed to load");
            return;
        }
        auto json = res.unwrap();
        std::string text;
        for (auto const& slot : FEATURED_SLOTS) {
            int id = 0;
            std::string name;
            if (json.contains(slot.id)) {
                auto const& entry = json[slot.id];
                id = jInt(entry, "levelID");
                if (entry.contains("rating")) name = jStr(entry["rating"], "levelName");
            }
            if (!text.empty()) text += "\n";
            text += id > 0
                ? fmt::format("{}: {} ({})", slot.name, name.empty() ? "Unknown" : name, id)
                : fmt::format("{}: none", slot.name);
        }
        popup->m_featuredLabel->setString(text.c_str());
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

void ManagePopup::onSlot(CCObject* sender) {
    if (sender) m_slot = (m_slot + sender->getTag() + 3) % 3;
    m_slotLabel->setString(FEATURED_SLOTS[m_slot].name);
}

void ManagePopup::setFeatured(int levelID) {
    if (m_busy) return;
    m_busy = true;
    auto const& slot = FEATURED_SLOTS[m_slot];
    std::string name = slot.name;
    authed("POST", fmt::format("/featured/{}", slot.id), matjson::makeObject({{"levelID", levelID}}),
        [self = WeakRef(this), levelID, name](JsonResult res) {
            auto popup = self.lock();
            if (popup) popup->m_busy = false;
            if (res.isErr()) {
                showError(name + " Layout", res.unwrapErr());
                return;
            }
            Notification::create(name + (levelID ? " Layout updated!" : " Layout cleared"), NotificationIcon::Success)->show();
            if (popup) {
                popup->m_featuredInput->setString("");
                popup->load();
            }
        });
}

void ManagePopup::onSetFeatured(CCObject*) {
    auto text = m_featuredInput->getString();
    int id = 0;
    try { id = std::stoi(text); } catch (...) { id = 0; }
    if (id <= 0) {
        showError("Featured Layouts", "Enter the ID of a rated layout.");
        return;
    }
    this->setFeatured(id);
}

void ManagePopup::onClearFeatured(CCObject*) {
    this->setFeatured(0);
}

void ManagePopup::onSuggestions(CCObject*) {
    SuggestionsPopup::create()->show();
}

} // namespace rl
