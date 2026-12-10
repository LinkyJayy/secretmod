#include "Popups.hpp"

namespace rl {

namespace {
enum StepTag { StarsDown = 1, StarsUp, FeatureDown, FeatureUp, DemonDown, DemonUp };

CCSprite* arrow(bool right) {
    auto spr = CCSprite::createWithSpriteFrameName("navArrowBtn_001.png");
    spr->setScale(.45f);
    spr->setFlipX(!right);
    return spr;
}
}

RatePopup* RatePopup::create(GJGameLevel* level, std::optional<Rating> existing, std::function<void(Rating const&)> onDone) {
    auto ret = new RatePopup();
    if (ret->init(level, std::move(existing), std::move(onDone))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

RatePopup::~RatePopup() {
    CC_SAFE_RELEASE(m_level);
}

bool RatePopup::init(GJGameLevel* level, std::optional<Rating> existing, std::function<void(Rating const&)> onDone) {
    if (!Popup::init(360.f, 320.f)) return false;
    m_level = level;
    m_level->retain();
    m_onDone = std::move(onDone);
    if (existing && existing->rated) {
        m_existing = existing;
        m_stars = existing->stars;
        m_feature = existing->feature;
        m_demonType = existing->demonType;
        m_coinsVerified = existing->coinsVerified;
    } else {
        m_stars = std::clamp(static_cast<int>(level->m_starsRequested), 1, 10);
    }

    bool platformer = level->isPlatformer();
    this->setTitle(m_existing ? "Update Rating" : "Rate Layout");

    auto const w = m_size.width;
    auto const h = m_size.height;

    auto name = makeLabel(std::string(level->m_levelName), "bigFont.fnt", .5f);
    name->limitLabelWidth(w - 40.f, .5f, .1f);
    name->setPosition({w / 2, h - 52.f});
    m_mainLayer->addChild(name);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setContentSize(m_size);
    m_mainLayer->addChild(menu);

    // Difficulty preview
    m_face = GJDifficultySprite::create(0, GJDifficultyName::Long);
    m_face->setPosition({70.f, h - 105.f});
    m_mainLayer->addChild(m_face);

    // Sparks / Planets stepper
    auto typeLabel = makeLabel(platformer ? "Planets" : "Sparks", "goldFont.fnt", .6f);
    typeLabel->setPosition({220.f, h - 80.f});
    m_mainLayer->addChild(typeLabel);

    auto starsDown = makeButton(arrow(false), this, menu_selector(RatePopup::onStep), StarsDown);
    starsDown->setPosition({165.f, h - 108.f});
    menu->addChild(starsDown);
    auto starsUp = makeButton(arrow(true), this, menu_selector(RatePopup::onStep), StarsUp);
    starsUp->setPosition({275.f, h - 108.f});
    menu->addChild(starsUp);

    // Feature stepper
    auto featTitle = makeLabel("Feature", "goldFont.fnt", .5f);
    featTitle->setPosition({w / 2, h - 145.f});
    m_mainLayer->addChild(featTitle);
    m_featureLabel = makeLabel("", "bigFont.fnt", .45f);
    m_featureLabel->setPosition({w / 2, h - 165.f});
    m_mainLayer->addChild(m_featureLabel);
    auto featDown = makeButton(arrow(false), this, menu_selector(RatePopup::onStep), FeatureDown);
    featDown->setPosition({w / 2 - 75.f, h - 165.f});
    menu->addChild(featDown);
    auto featUp = makeButton(arrow(true), this, menu_selector(RatePopup::onStep), FeatureUp);
    featUp->setPosition({w / 2 + 75.f, h - 165.f});
    menu->addChild(featUp);

    // Demon type stepper (only for 10)
    m_demonTitle = makeLabel("Demon", "goldFont.fnt", .5f);
    m_demonTitle->setPosition({w / 2, h - 190.f});
    m_mainLayer->addChild(m_demonTitle);
    m_demonRow = CCMenu::create();
    m_demonRow->setPosition({0.f, 0.f});
    m_mainLayer->addChild(m_demonRow);
    m_demonLabel = makeLabel("", "bigFont.fnt", .45f);
    m_demonLabel->setPosition({w / 2, h - 210.f});
    m_demonRow->addChild(m_demonLabel);
    auto demonDown = makeButton(arrow(false), this, menu_selector(RatePopup::onStep), DemonDown);
    demonDown->setPosition({w / 2 - 75.f, h - 210.f});
    m_demonRow->addChild(demonDown);
    auto demonUp = makeButton(arrow(true), this, menu_selector(RatePopup::onStep), DemonUp);
    demonUp->setPosition({w / 2 + 75.f, h - 210.f});
    m_demonRow->addChild(demonUp);

    // Coins
    if (level->m_coins > 0) {
        auto toggler = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(RatePopup::onToggleCoins), .55f);
        toggler->toggle(m_coinsVerified);
        toggler->setPosition({40.f, 88.f});
        menu->addChild(toggler);
        auto coinIcon = spr("RL_BlueCoinSmall.png");
        coinIcon->setScale(18.f / coinIcon->getContentSize().height);
        coinIcon->setPosition({62.f, 88.f});
        m_mainLayer->addChild(coinIcon);
        auto coinLabel = makeLabel(fmt::format("Verify {} Blue Coin{}", level->m_coins, level->m_coins == 1 ? "" : "s"), "bigFont.fnt", .35f);
        coinLabel->setAnchorPoint({0.f, .5f});
        coinLabel->setPosition({75.f, 88.f});
        m_mainLayer->addChild(coinLabel);
    }

    // Bottom buttons
    auto submit = makeTextButton(m_existing ? "Update" : "Rate", this, menu_selector(RatePopup::onSubmit), 0, .75f);
    menu->addChild(submit);
    if (m_existing) {
        auto unrate = makeTextButton("Unrate", this, menu_selector(RatePopup::onUnrate), 0, .65f, "GJ_button_06.png");
        unrate->setPosition({w / 2 - 70.f, 25.f});
        submit->setPosition({w / 2 + 50.f, 25.f});
        menu->addChild(unrate);

        // Make it the Daily / Weekly / Monthly Layout
        for (int i = 0; i < 3; ++i) {
            auto icon = spr(FEATURED_SLOTS[i].sprite);
            icon->setScale(26.f / icon->getContentSize().height);
            auto btn = makeButton(icon, this, menu_selector(RatePopup::onFeatureSlot), i);
            btn->setPosition({w / 2 - 40.f + i * 40.f, 58.f});
            menu->addChild(btn);
        }
        auto setAs = makeLabel("Set as:", "goldFont.fnt", .45f);
        setAs->setAnchorPoint({1.f, .5f});
        setAs->setPosition({w / 2 - 62.f, 58.f});
        m_mainLayer->addChild(setAs);
    } else {
        submit->setPosition({w / 2, 25.f});
    }

    this->refresh();
    return true;
}

void RatePopup::refresh() {
    bool platformer = m_level->isPlatformer();
    if (m_starsNode) m_starsNode->removeFromParent();
    m_starsNode = iconCount(rewardIcon(platformer, 1), 26.f, std::to_string(m_stars), .7f);
    m_starsNode->setPosition({220.f, m_size.height - 108.f});
    m_mainLayer->addChild(m_starsNode);

    Rating preview;
    preview.stars = m_stars;
    preview.demonType = m_demonType;
    m_face->updateDifficultyFrame(difficultyFrame(preview), GJDifficultyName::Long);
    m_face->updateFeatureState(static_cast<GJFeatureState>(m_feature));

    m_featureLabel->setString(featureName(m_feature));
    m_demonLabel->setString(demonName(m_demonType));
    bool demon = m_stars == 10;
    m_demonRow->setVisible(demon);
    m_demonRow->setEnabled(demon);
    m_demonTitle->setVisible(demon);
}

void RatePopup::onStep(CCObject* sender) {
    switch (sender->getTag()) {
        case StarsDown: m_stars = m_stars <= 1 ? 10 : m_stars - 1; break;
        case StarsUp: m_stars = m_stars >= 10 ? 1 : m_stars + 1; break;
        case FeatureDown: m_feature = m_feature <= 0 ? 4 : m_feature - 1; break;
        case FeatureUp: m_feature = m_feature >= 4 ? 0 : m_feature + 1; break;
        // Ordered easy -> extreme in the UI: 1 easy, 2 medium, 0 hard, 3 insane, 4 extreme
        case DemonDown: {
            static int const prev[] = {2, 4, 1, 0, 3};
            m_demonType = prev[std::clamp(m_demonType, 0, 4)];
            break;
        }
        case DemonUp: {
            static int const next[] = {3, 2, 0, 4, 1};
            m_demonType = next[std::clamp(m_demonType, 0, 4)];
            break;
        }
        default: break;
    }
    this->refresh();
}

void RatePopup::onToggleCoins(CCObject* sender) {
    // The toggler reports its state *before* toggling.
    m_coinsVerified = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
}

void RatePopup::onSubmit(CCObject*) {
    if (m_busy) return;
    m_busy = true;

    auto body = matjson::makeObject({
        {"stars", m_stars},
        {"platformer", m_level->isPlatformer()},
        {"feature", m_feature},
        {"demonType", m_demonType},
        {"coins", static_cast<int>(m_level->m_coins)},
        {"coinsVerified", m_coinsVerified && m_level->m_coins > 0},
        {"creatorAccountID", static_cast<int>(m_level->m_accountID.value())},
        {"creatorName", std::string(m_level->m_creatorName)},
        {"levelName", std::string(m_level->m_levelName)},
    });
    int id = m_level->m_levelID.value();
    authed("POST", fmt::format("/levels/{}/rate", id), body, [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (res.isErr()) {
            showError("Rating Failed", res.unwrapErr());
            if (popup) popup->m_busy = false;
            return;
        }
        auto rating = Rating::fromJson(res.unwrap());
        cacheRating(rating);
        Notification::create(fmt::format("Rated {} {}!", rating.stars, rating.platformer ? "Planets" : "Sparks"), NotificationIcon::Success)->show();
        if (!popup) return;
        if (popup->m_onDone) popup->m_onDone(rating);
        popup->onClose(nullptr);
    });
}

void RatePopup::onUnrate(CCObject*) {
    if (m_busy) return;
    createQuickPopup(
        "Unrate Layout",
        "Remove this layout's rating? Players will lose the rewards they earned from it.",
        "Cancel", "Unrate",
        [self = WeakRef(this)](FLAlertLayer*, bool confirm) {
            auto popup = self.lock();
            if (!confirm || !popup || popup->m_busy) return;
            popup->m_busy = true;
            int id = popup->m_level->m_levelID.value();
            authed("POST", fmt::format("/levels/{}/unrate", id), matjson::Value::object(), [self, id](JsonResult res) {
                auto popup = self.lock();
                if (res.isErr()) {
                    showError("Unrate Failed", res.unwrapErr());
                    if (popup) popup->m_busy = false;
                    return;
                }
                Rating unrated;
                unrated.levelID = id;
                cacheRating(unrated);
                Notification::create("Layout unrated", NotificationIcon::Success)->show();
                if (!popup) return;
                if (popup->m_onDone) popup->m_onDone(unrated);
                popup->onClose(nullptr);
            });
        }
    );
}

void RatePopup::onFeatureSlot(CCObject* sender) {
    if (m_busy) return;
    auto const& slot = FEATURED_SLOTS[std::clamp(sender->getTag(), 0, 2)];
    m_busy = true;
    int id = m_level->m_levelID.value();
    std::string name = slot.name;
    authed("POST", fmt::format("/featured/{}", slot.id), matjson::makeObject({{"levelID", id}}), [self = WeakRef(this), name](JsonResult res) {
        auto popup = self.lock();
        if (popup) popup->m_busy = false;
        if (res.isErr()) {
            showError(name + " Layout", res.unwrapErr());
            return;
        }
        Notification::create(fmt::format("Set as the {} Layout!", name), NotificationIcon::Success)->show();
    });
}

} // namespace rl
