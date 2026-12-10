#include "Popups.hpp"

namespace rl {

namespace {
struct Tab { char const* type; char const* frame; char const* title; };
Tab const TABS[] = {
    {"sparks", "RL_starMed.png", "Top Sparks"},
    {"planets", "RL_planetMed.png", "Top Planets"},
    {"rubies", "RL_rubiesIcon.png", "Top Rubies"},
    {"coins", "RL_BlueCoinUI.png", "Top Blue Coins"},
    {"creators", "RL_blueprintPoint01.png", "Top Creators"},
};
}

LeaderboardPopup* LeaderboardPopup::create() {
    auto ret = new LeaderboardPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool LeaderboardPopup::init() {
    if (!Popup::init(380.f, 290.f)) return false;
    auto const w = m_size.width;
    auto const h = m_size.height;
    this->setTitle("Leaderboards");

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);

    int i = 0;
    for (auto const& tab : TABS) {
        auto icon = spr(tab.frame);
        icon->setScale(24.f / std::max(icon->getContentSize().width, icon->getContentSize().height));
        auto btn = makeButton(icon, this, menu_selector(LeaderboardPopup::onTab), i);
        btn->setPosition({w / 2 + (i - 2) * 50.f, h - 55.f});
        menu->addChild(btn);
        m_tabs.push_back(btn);
        ++i;
    }

    auto bg = CCLayerColor::create({0, 0, 0, 80}, w - 40.f, h - 95.f);
    bg->setPosition({20.f, 15.f});
    m_mainLayer->addChild(bg);

    m_scroll = ScrollLayer::create(CCRect(0.f, 0.f, w - 40.f, h - 95.f));
    m_scroll->setPosition({20.f, 15.f});
    m_mainLayer->addChild(m_scroll);

    m_status = makeLabel("", "goldFont.fnt", .5f);
    m_status->setPosition({w / 2, (h - 80.f) / 2});
    m_mainLayer->addChild(m_status, 5);

    this->load("sparks");
    return true;
}

void LeaderboardPopup::onTab(CCObject* sender) {
    this->load(TABS[std::clamp(sender->getTag(), 0, 4)].type);
}

void LeaderboardPopup::load(std::string const& type) {
    m_type = type;
    int index = 0;
    for (int i = 0; i < 5; ++i) {
        if (type == TABS[i].type) index = i;
    }
    for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
        auto icon = static_cast<CCSprite*>(m_tabs[i]->getNormalImage());
        icon->setColor(i == index ? ccColor3B{255, 255, 255} : ccColor3B{120, 120, 120});
    }
    this->setTitle(TABS[index].title);
    m_status->setString("Loading...");
    fillScroll(m_scroll, {}, 22.f);

    get("/leaderboard/" + type, [self = WeakRef(this), type, index](JsonResult res) {
        auto popup = self.lock();
        if (!popup || popup->m_type != type) return;
        if (res.isErr()) {
            popup->m_status->setString("Failed to load");
            showError("Leaderboards", res.unwrapErr());
            return;
        }
        auto json = res.unwrap();
        std::vector<CCNode*> rows;
        float width = popup->m_scroll->getContentSize().width;
        int myAccount = GJAccountManager::sharedState()->m_accountID;
        int rank = 0;
        if (json.contains("entries") && json["entries"].isArray()) {
            for (auto const& entry : json["entries"]) {
                ++rank;
                auto row = CCNode::create();
                row->setContentSize({width, 22.f});

                if (jInt(entry, "accountID") == myAccount) {
                    auto hl = CCLayerColor::create({255, 255, 255, 30}, width, 22.f);
                    row->addChild(hl);
                }

                auto rankLabel = makeLabel(fmt::format("#{}", rank), "goldFont.fnt", .45f);
                rankLabel->setAnchorPoint({0.f, .5f});
                rankLabel->setPosition({8.f, 11.f});
                row->addChild(rankLabel);

                auto name = makeLabel(jStr(entry, "username", "?"), "bigFont.fnt", .4f);
                name->limitLabelWidth(width - 160.f, .4f, .1f);
                name->setAnchorPoint({0.f, .5f});
                name->setPosition({55.f, 11.f});
                row->addChild(name);

                auto value = iconCount(spr(TABS[index].frame), 15.f, formatNum(jInt(entry, "value")), .38f);
                value->setAnchorPoint({1.f, .5f});
                value->setPosition({width - 8.f, 11.f});
                row->addChild(value);

                rows.push_back(row);
            }
        }
        popup->m_status->setString(rows.empty() ? "Nobody here yet!" : "");
        fillScroll(popup->m_scroll, rows, 22.f);
    });
}

} // namespace rl
