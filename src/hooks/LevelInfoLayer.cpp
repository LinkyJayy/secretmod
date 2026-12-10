#include "../ui/Popups.hpp"
#include <Geode/modify/LevelInfoLayer.hpp>

using namespace rl;

class $modify(RLLevelInfoLayer, LevelInfoLayer) {
    struct Fields {
        std::optional<Rating> rating;
        CCNode* badge = nullptr;
        CCMenuItemSpriteExtra* rateBtn = nullptr;
        CCMenuItemSpriteExtra* voteBtn = nullptr;
    };

    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        int id = level->m_levelID.value();
        if (id <= 0) return true;

        this->addButtons();
        if (auto cached = cachedRating(id)) this->applyRating(*cached);

        fetchRating(id, [self = WeakRef(this)](std::optional<Rating> rating) {
            auto layer = self.lock();
            if (!layer || !rating) return;
            layer->applyRating(*rating);
        });
        return true;
    }

    void updateLabelValues() {
        LevelInfoLayer::updateLabelValues();
        // GD resets the difficulty face here (e.g. after downloading), so re-apply ours.
        if (m_fields->rating && m_fields->rating->rated) this->applyFace(*m_fields->rating);
    }

    void addButtons() {
        auto menu = this->getChildByID("left-side-menu");
        if (!menu) {
            auto own = CCMenu::create();
            own->setID("rated-layouts-menu"_spr);
            own->setPosition({30.f, CCDirector::sharedDirector()->getWinSize().height / 2});
            this->addChild(own, 10);
            menu = own;
        }

        auto hammer = CircleButtonSprite::create(spr("RL_userHammer.png"), CircleBaseColor::Blue, CircleBaseSize::Small);
        m_fields->rateBtn = makeButton(hammer, this, menu_selector(RLLevelInfoLayer::onRLRate));
        m_fields->rateBtn->setID("rate-button"_spr);
        m_fields->rateBtn->setVisible(isStaff());
        menu->addChild(m_fields->rateBtn);

        auto vote = CircleButtonSprite::create(spr("RL_commVote01.png"), CircleBaseColor::Green, CircleBaseSize::Small);
        m_fields->voteBtn = makeButton(vote, this, menu_selector(RLLevelInfoLayer::onRLVote));
        m_fields->voteBtn->setID("vote-button"_spr);
        m_fields->voteBtn->setVisible(false); // shown once we know the layout is unrated
        menu->addChild(m_fields->voteBtn);

        menu->updateLayout();
    }

    void applyFace(Rating const& r) {
        // Only override the face if the level isn't rated in the base game.
        if (m_level->m_stars.value() > 0 || !m_difficultySprite) return;
        m_difficultySprite->updateDifficultyFrame(difficultyFrame(r), GJDifficultyName::Long);
        m_difficultySprite->updateFeatureState(static_cast<GJFeatureState>(r.feature));
    }

    void applyRating(Rating const& r) {
        m_fields->rating = r;
        if (m_fields->badge) {
            m_fields->badge->removeFromParent();
            m_fields->badge = nullptr;
        }

        if (m_fields->rateBtn) m_fields->rateBtn->setVisible(isStaff());
        if (m_fields->voteBtn) m_fields->voteBtn->setVisible(!r.rated && !isStaff());
        if (auto menu = this->getChildByID("left-side-menu")) menu->updateLayout();

        if (!r.rated) {
            this->updateLabelValues();
            return;
        }
        this->applyFace(r);
        if (!m_difficultySprite) return;

        auto badge = CCNode::create();
        badge->setID("rating-badge"_spr);

        auto reward = iconCount(rewardIcon(r.platformer, 1), 16.f, std::to_string(r.stars), .45f);
        reward->setPosition({0.f, 0.f});
        badge->addChild(reward);

        if (r.coins > 0) {
            std::vector<bool> collected;
            collectedCoins(m_level, &collected);
            float startX = -(r.coins - 1) * 9.f;
            for (int i = 0; i < r.coins; ++i) {
                auto coin = spr("RL_BlueCoinSmall.png");
                coin->setScale(15.f / coin->getContentSize().height);
                coin->setPosition({startX + i * 18.f, -18.f});
                bool has = i < static_cast<int>(collected.size()) && collected[i];
                if (!r.coinsVerified) {
                    coin->setColor({150, 150, 150});
                    coin->setOpacity(160);
                } else if (!has) {
                    coin->setColor({90, 90, 90});
                }
                badge->addChild(coin);
            }
            // Hide GD's own coin icons; ours replace them.
            for (int i = 1; i <= 3; ++i) {
                if (auto gdCoin = this->getChildByID(fmt::format("coin-icon-{}", i))) gdCoin->setVisible(false);
            }
        }

        auto parent = m_difficultySprite->getParent();
        auto pos = m_difficultySprite->getPosition();
        float offset = m_level->m_stars.value() > 0 ? -62.f : -34.f;
        badge->setPosition(pos + CCPoint(0.f, offset));
        parent->addChild(badge, 5);
        m_fields->badge = badge;
    }

    void onRLRate(CCObject*) {
        RatePopup::create(m_level, m_fields->rating, [self = WeakRef(this)](Rating const& rating) {
            if (auto layer = self.lock()) layer->applyRating(rating);
        })->show();
    }

    void onRLVote(CCObject*) {
        SuggestPopup::create(m_level)->show();
    }
};
