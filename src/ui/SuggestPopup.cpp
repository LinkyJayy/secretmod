#include "Popups.hpp"

namespace rl {

SuggestPopup* SuggestPopup::create(GJGameLevel* level) {
    auto ret = new SuggestPopup();
    if (ret->init(level)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

SuggestPopup::~SuggestPopup() {
    CC_SAFE_RELEASE(m_level);
}

bool SuggestPopup::init(GJGameLevel* level) {
    if (!Popup::init(320.f, 210.f)) return false;
    m_level = level;
    m_level->retain();
    m_stars = std::clamp(static_cast<int>(level->m_starsRequested), 1, 10);

    this->setTitle("Community Vote");
    auto const w = m_size.width;
    auto const h = m_size.height;

    auto icon = spr("RL_commVote01.png");
    icon->setScale(28.f / icon->getContentSize().height);
    icon->setPosition({30.f, h - 22.f});
    m_mainLayer->addChild(icon);

    auto info = CCLabelBMFont::create(
        fmt::format("Suggest a rating for this layout.\nThe most voted layouts are reviewed by {}!", OWNER_USERNAME).c_str(),
        "chatFont.fnt", w - 40.f, kCCTextAlignmentCenter
    );
    info->setScale(.8f);
    info->setPosition({w / 2, h - 65.f});
    m_mainLayer->addChild(info);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);

    auto left = CCSprite::createWithSpriteFrameName("navArrowBtn_001.png");
    left->setScale(.45f);
    left->setFlipX(true);
    auto down = makeButton(left, this, menu_selector(SuggestPopup::onStep), -1);
    down->setPosition({w / 2 - 60.f, h - 115.f});
    menu->addChild(down);

    auto right = CCSprite::createWithSpriteFrameName("navArrowBtn_001.png");
    right->setScale(.45f);
    auto up = makeButton(right, this, menu_selector(SuggestPopup::onStep), 1);
    up->setPosition({w / 2 + 60.f, h - 115.f});
    menu->addChild(up);

    auto send = makeTextButton("Send Vote", this, menu_selector(SuggestPopup::onSend), 0, .75f);
    send->setPosition({w / 2, 30.f});
    menu->addChild(send);

    this->refresh();
    return true;
}

void SuggestPopup::refresh() {
    if (m_starsNode) m_starsNode->removeFromParent();
    m_starsNode = iconCount(rewardIcon(m_level->isPlatformer(), 1), 26.f, std::to_string(m_stars), .7f);
    m_starsNode->setPosition({m_size.width / 2, m_size.height - 115.f});
    m_mainLayer->addChild(m_starsNode);
}

void SuggestPopup::onStep(CCObject* sender) {
    m_stars += sender->getTag();
    if (m_stars < 1) m_stars = 10;
    if (m_stars > 10) m_stars = 1;
    this->refresh();
}

void SuggestPopup::onSend(CCObject*) {
    if (m_busy) return;
    m_busy = true;
    auto body = matjson::makeObject({
        {"stars", m_stars},
        {"platformer", m_level->isPlatformer()},
        {"levelName", std::string(m_level->m_levelName)},
        {"creatorName", std::string(m_level->m_creatorName)},
    });
    int id = m_level->m_levelID.value();
    authed("POST", fmt::format("/levels/{}/suggest", id), body, [self = WeakRef(this)](JsonResult res) {
        auto popup = self.lock();
        if (res.isErr()) {
            showError("Vote Failed", res.unwrapErr());
            if (popup) popup->m_busy = false;
            return;
        }
        int votes = jInt(res.unwrap(), "votes", 1);
        Notification::create(fmt::format("Vote sent! ({} vote{} total)", votes, votes == 1 ? "" : "s"), NotificationIcon::Success)->show();
        if (popup) popup->onClose(nullptr);
    });
}

} // namespace rl
