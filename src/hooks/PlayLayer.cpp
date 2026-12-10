#include "../RL.hpp"
#include <Geode/modify/PlayLayer.hpp>

using namespace rl;

namespace {
constexpr int USER_COIN_ID = 1329;
constexpr float COIN_SCALE = .8f;

struct BlueCoin {
    GameObject* object = nullptr;
    CCSprite* sprite = nullptr;
    bool collectedBefore = false;
    bool wasVisible = true;
    GLubyte opacity = 255;
};

CCAction* coinAnimation(bool empty) {
    auto frames = CCArray::create();
    for (int i = 1; i <= 4; ++i) {
        auto name = frame(fmt::format("RL_BlueCoin{}{}.png", empty ? "Empty" : "", i));
        if (auto f = CCSpriteFrameCache::sharedSpriteFrameCache()->spriteFrameByName(name.c_str())) {
            frames->addObject(f);
        }
    }
    auto anim = CCAnimation::createWithSpriteFrames(frames, .1f);
    return CCRepeatForever::create(CCAnimate::create(anim));
}

CCSprite* coinSprite(bool empty) {
    auto sprite = spr(empty ? "RL_BlueCoinEmpty1.png" : "RL_BlueCoin1.png");
    sprite->runAction(coinAnimation(empty));
    return sprite;
}
}

class $modify(RLPlayLayer, PlayLayer) {
    struct Fields {
        std::optional<Rating> rating;
        std::vector<BlueCoin> coins;
        bool objectsReady = false;
        bool coinsBuilt = false;
        bool submitted = false;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        int id = level->m_levelID.value();
        if (id <= 0) return true;

        m_fields->rating = cachedRating(id);
        fetchRating(id, [self = WeakRef(this)](std::optional<Rating> rating) {
            auto layer = self.lock();
            if (!layer || !rating) return;
            layer->m_fields->rating = rating;
            layer->setupBlueCoins();
        });
        return true;
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        m_fields->objectsReady = true;
        this->setupBlueCoins();
    }

    void setupBlueCoins() {
        auto fields = m_fields.self();
        if (!fields->objectsReady || fields->coinsBuilt) return;
        if (!fields->rating || !fields->rating->rated) return;
        if (!Mod::get()->getSettingValue<bool>("replace-coins")) return;
        if (!m_objects || !m_objectLayer) return;
        fields->coinsBuilt = true;

        std::vector<GameObject*> coins;
        for (unsigned i = 0; i < m_objects->count(); ++i) {
            auto obj = static_cast<GameObject*>(m_objects->objectAtIndex(i));
            if (obj && obj->m_objectID == USER_COIN_ID) coins.push_back(obj);
        }
        // GD numbers user coins from left to right.
        std::sort(coins.begin(), coins.end(), [](GameObject* a, GameObject* b) {
            auto pa = a->getPosition();
            auto pb = b->getPosition();
            return pa.x == pb.x ? pa.y < pb.y : pa.x < pb.x;
        });

        std::vector<bool> collected;
        collectedCoins(m_level, &collected);

        for (size_t i = 0; i < coins.size(); ++i) {
            BlueCoin coin;
            coin.object = coins[i];
            coin.collectedBefore = i < collected.size() && collected[i];
            coin.sprite = coinSprite(coin.collectedBefore);
            coin.sprite->setVisible(false);
            m_objectLayer->addChild(coin.sprite, 1000);
            fields->coins.push_back(coin);
        }
    }

    void spawnPickupEffect(CCPoint const& pos, float scale) {
        auto effect = coinSprite(false);
        effect->setPosition(pos);
        effect->setScale(scale);
        m_objectLayer->addChild(effect, 1001);
        effect->runAction(CCSequence::create(
            CCSpawn::create(
                CCEaseOut::create(CCMoveBy::create(.6f, {0.f, 60.f}), 2.f),
                CCFadeOut::create(.6f),
                nullptr
            ),
            CCRemoveSelf::create(),
            nullptr
        ));
    }

    bool playerNear(CCPoint const& pos) {
        auto near = [&](PlayerObject* p) {
            return p && p->getPosition().getDistance(pos) < 90.f;
        };
        return near(m_player1) || near(m_player2);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        for (auto& coin : m_fields->coins) {
            auto obj = coin.object;
            auto parent = obj->getParent();
            bool visible = parent && obj->isVisible();
            if (!visible) {
                if (coin.wasVisible && parent && !coin.collectedBefore) {
                    auto pos = coin.sprite->getPosition();
                    if (this->playerNear(pos)) this->spawnPickupEffect(pos, coin.sprite->getScaleX());
                }
                coin.sprite->setVisible(false);
                coin.wasVisible = false;
                continue;
            }
            if (!coin.wasVisible) coin.opacity = 255; // reappeared (e.g. after dying)
            coin.wasVisible = true;

            // The game fades coins by changing their opacity; mirror it, then hide the original.
            GLubyte opacity = obj->getOpacity();
            if (opacity > 0) coin.opacity = opacity;
            obj->setOpacity(0);

            auto world = parent->convertToWorldSpace(obj->getPosition());
            coin.sprite->setPosition(m_objectLayer->convertToNodeSpace(world));
            coin.sprite->setRotation(obj->getRotation());
            coin.sprite->setScaleX(obj->getScaleX() * COIN_SCALE);
            coin.sprite->setScaleY(obj->getScaleY() * COIN_SCALE);
            coin.sprite->setOpacity(coin.collectedBefore ? coin.opacity / 2 : coin.opacity);
            coin.sprite->setVisible(true);
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->submitted = false;
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        auto fields = m_fields.self();
        if (m_isPracticeMode || m_isTestMode || fields->submitted) return;
        if (!fields->rating || !fields->rating->rated) return;
        if (!Mod::get()->getSettingValue<bool>("auto-submit")) return;
        fields->submitted = true;

        auto rating = *fields->rating;
        int coins = collectedCoins(m_level);
        authed("POST", fmt::format("/levels/{}/complete", rating.levelID), matjson::makeObject({{"coins", coins}}),
            [rating](JsonResult res) {
                if (res.isErr()) {
                    log::warn("Failed to submit completion: {}", res.unwrapErr());
                    Notification::create(fmt::format("Rated Layouts: {}", res.unwrapErr()), NotificationIcon::Error)->show();
                    return;
                }
                auto json = res.unwrap();
                if (json.contains("stats")) setMyStats(UserStats::fromJson(json["stats"]));
                matjson::Value reward = json.contains("reward") ? json["reward"] : matjson::Value::object();

                std::vector<std::string> parts;
                auto add = [&](char const* key, char const* one, char const* many) {
                    int n = jInt(reward, key);
                    if (n > 0) parts.push_back(fmt::format("+{} {}", n, n == 1 ? one : many));
                };
                add("sparks", "Spark", "Sparks");
                add("planets", "Planet", "Planets");
                add("rubies", "Ruby", "Rubies");
                add("blueCoins", "Blue Coin", "Blue Coins");
                if (parts.empty()) return;

                std::string text;
                for (auto const& p : parts) text += (text.empty() ? "" : "  ") + p;
                auto icon = rewardIcon(rating.platformer, 1);
                icon->setScale(20.f / icon->getContentSize().height);
                Notification::create(text, icon, NOTIFICATION_LONG_TIME)->show();
            });
    }
};
