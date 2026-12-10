#include "../ui/Popups.hpp"
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/ProfilePage.hpp>

using namespace rl;

// Refresh the player's role / stats once per launch if they've logged in before.
class $modify(RLMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool refreshed = false;
        if (!refreshed && hasSession()) {
            refreshed = true;
            refreshMe();
        }
        return true;
    }
};

// Rated Layouts button in the Create / online menu.
class $modify(RLCreatorLayer, CreatorLayer) {
    bool init() {
        if (!CreatorLayer::init()) return false;
        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto icon = spr("RL_btn01.png");
        icon->setScale(42.f / icon->getContentSize().height);
        auto btn = makeButton(icon, this, menu_selector(RLCreatorLayer::onRatedLayouts));
        btn->setID("rated-layouts-button"_spr);

        auto menu = CCMenu::create();
        menu->setID("rated-layouts-menu"_spr);
        menu->setPosition({winSize.width - 32.f, winSize.height - 88.f});
        menu->addChild(btn);
        this->addChild(menu, 10);
        return true;
    }

    void onRatedLayouts(CCObject*) {
        HubPopup::create()->show();
    }
};

// Rated Layouts stats button on profiles.
class $modify(RLProfilePage, ProfilePage) {
    struct Fields {
        int accountID = 0;
        std::string username;
    };

    void loadPageFromUserInfo(GJUserScore* score) {
        ProfilePage::loadPageFromUserInfo(score);
        if (!score) return;
        m_fields->accountID = score->m_accountID;
        m_fields->username = score->m_userName;
        if (m_mainLayer->getChildByIDRecursive("stats-button"_spr)) return;

        auto icon = spr("RL_btn01.png");
        icon->setScale(30.f / icon->getContentSize().height);
        auto btn = makeButton(icon, this, menu_selector(RLProfilePage::onRLStats));
        btn->setID("stats-button"_spr);

        if (auto menu = m_mainLayer->getChildByID("left-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto own = CCMenu::create();
            own->setID("rated-layouts-menu"_spr);
            own->setPosition({winSize.width / 2 - 185.f, winSize.height / 2 - 95.f});
            own->addChild(btn);
            m_mainLayer->addChild(own, 10);
            handleTouchPriority(this);
        }
    }

    void onRLStats(CCObject*) {
        StatsPopup::create(m_fields->accountID, m_fields->username)->show();
    }
};
