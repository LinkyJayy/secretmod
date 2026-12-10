#include "../ui/Popups.hpp"
#include <Geode/modify/LevelCell.hpp>

using namespace rl;

class $modify(RLLevelCell, LevelCell) {
    void loadFromLevel(GJGameLevel* level) {
        LevelCell::loadFromLevel(level);
        if (!level || !Mod::get()->getSettingValue<bool>("show-cell-badges")) return;
        int id = level->m_levelID.value();
        if (id <= 0) return;

        fetchRatingBatched(id, [self = WeakRef(this), id](Rating const& rating) {
            auto cell = self.lock();
            if (!cell || !cell->m_level || cell->m_level->m_levelID.value() != id) return;
            cell->drawRatingBadge(rating);
        });
    }

    void drawRatingBadge(Rating const& r) {
        if (!r.rated || !m_mainLayer) return;
        if (auto old = m_mainLayer->getChildByID("rating-badge"_spr)) old->removeFromParent();

        auto size = this->getContentSize();
        if (size.width <= 0 || size.height <= 0) size = CCSize(356.f, 90.f);

        auto badge = CCNode::create();
        badge->setID("rating-badge"_spr);

        auto reward = iconCount(rewardIcon(r.platformer, 0), 12.f, std::to_string(r.stars), .35f);
        reward->setAnchorPoint({1.f, .5f});
        badge->addChild(reward);

        float x = -reward->getContentSize().width - 4.f;
        if (r.coins > 0 && r.coinsVerified) {
            for (int i = 0; i < r.coins; ++i) {
                auto coin = spr("RL_BlueCoinSmall.png");
                coin->setScale(10.f / coin->getContentSize().height);
                coin->setPosition({x - 5.f, 0.f});
                badge->addChild(coin);
                x -= 11.f;
            }
        }
        if (r.feature > 0) {
            auto label = makeLabelSafe(featureName(r.feature));
            label->setAnchorPoint({1.f, .5f});
            label->setPosition({x - 3.f, 0.f});
            badge->addChild(label);
        }

        badge->setPosition({size.width - 10.f, size.height - 10.f});
        m_mainLayer->addChild(badge, 10);
    }

    static CCLabelBMFont* makeLabelSafe(char const* text) {
        auto label = CCLabelBMFont::create(text, "goldFont.fnt");
        label->setScale(.35f);
        return label;
    }
};
