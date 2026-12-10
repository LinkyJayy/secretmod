#include "Popups.hpp"

namespace rl {

SuggestionsPopup* SuggestionsPopup::create() {
    auto ret = new SuggestionsPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SuggestionsPopup::init() {
    if (!Popup::init(400.f, 280.f)) return false;
    auto const w = m_size.width;
    auto const h = m_size.height;
    this->setTitle("Community Votes");

    auto bg = CCLayerColor::create({0, 0, 0, 80}, w - 40.f, h - 95.f);
    bg->setPosition({20.f, 45.f});
    m_mainLayer->addChild(bg);

    m_scroll = ScrollLayer::create(CCRect(0.f, 0.f, w - 40.f, h - 95.f));
    m_scroll->setPosition({20.f, 45.f});
    m_mainLayer->addChild(m_scroll);

    m_status = makeLabel("Loading...", "goldFont.fnt", .5f);
    m_status->setPosition({w / 2, h / 2});
    m_mainLayer->addChild(m_status, 5);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);
    auto all = makeTextButton("View All", this, menu_selector(SuggestionsPopup::onViewAll), 0, .6f);
    all->setPosition({w / 2, 22.f});
    menu->addChild(all);

    this->load();
    return true;
}

void SuggestionsPopup::load() {
    authed("GET", "/suggestions", std::nullopt, [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (!popup) return;
        if (res.isErr()) {
            popup->m_status->setString("Failed to load");
            showError("Community Votes", res.unwrapErr());
            return;
        }
        auto json = res.unwrap();
        popup->m_ids.clear();
        std::vector<CCNode*> rows;
        float width = popup->m_scroll->getContentSize().width;
        if (json.contains("suggestions") && json["suggestions"].isArray()) {
            for (auto const& entry : json["suggestions"]) {
                int id = jInt(entry, "levelID");
                popup->m_ids.push_back(id);

                auto row = CCNode::create();
                row->setContentSize({width, 34.f});

                auto name = makeLabel(fmt::format("{} by {}", jStr(entry, "levelName", "Unknown"), jStr(entry, "creatorName", "?")), "bigFont.fnt", .35f);
                name->limitLabelWidth(width - 110.f, .35f, .1f);
                name->setAnchorPoint({0.f, .5f});
                name->setPosition({8.f, 23.f});
                row->addChild(name);

                double avg = 0;
                if (entry.contains("avgStars")) avg = entry["avgStars"].asDouble().unwrapOr(0.0);
                int votes = jInt(entry, "votes");
                auto info = makeLabel(fmt::format("{} vote{} - avg {:.1f} {}", votes, votes == 1 ? "" : "s", avg,
                    jBool(entry, "platformer") ? "Planets" : "Sparks"), "chatFont.fnt", .6f);
                info->setAnchorPoint({0.f, .5f});
                info->setPosition({8.f, 9.f});
                row->addChild(info);

                auto menu = CCMenu::create();
                menu->setPosition({0.f, 0.f});
                row->addChild(menu);

                auto view = makeTextButton("View", popup.data(), menu_selector(SuggestionsPopup::onView), id, .45f);
                view->setPosition({width - 70.f, 17.f});
                menu->addChild(view);
                auto dismiss = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
                dismiss->setScale(.6f);
                auto dismissBtn = makeButton(dismiss, popup.data(), menu_selector(SuggestionsPopup::onDismiss), id);
                dismissBtn->setPosition({width - 20.f, 17.f});
                menu->addChild(dismissBtn);

                rows.push_back(row);
            }
        }
        popup->m_status->setString(rows.empty() ? "No votes yet" : "");
        fillScroll(popup->m_scroll, rows, 34.f);
        handleTouchPriority(popup.data());
    });
}

void SuggestionsPopup::onView(CCObject* sender) {
    openLevelList({sender->getTag()}, "");
}

void SuggestionsPopup::onViewAll(CCObject*) {
    openLevelList(m_ids, "There are no community votes right now.");
}

void SuggestionsPopup::onDismiss(CCObject* sender) {
    int id = sender->getTag();
    authed("POST", fmt::format("/suggestions/{}/dismiss", id), matjson::Value::object(), [self = WeakRef(this)](JsonResult res) {
        if (res.isErr()) {
            showError("Community Votes", res.unwrapErr());
            return;
        }
        if (auto popup = self.lock()) popup->load();
    });
}

} // namespace rl
