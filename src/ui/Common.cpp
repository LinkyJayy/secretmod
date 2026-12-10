#include "Popups.hpp"

namespace rl {

CCMenuItemSpriteExtra* makeButton(CCNode* sprite, CCObject* target, SEL_MenuHandler sel, int tag) {
    auto btn = CCMenuItemSpriteExtra::create(sprite, target, sel);
    btn->setTag(tag);
    return btn;
}

CCMenuItemSpriteExtra* makeTextButton(char const* text, CCObject* target, SEL_MenuHandler sel, int tag, float scale, char const* bg) {
    auto spr = ButtonSprite::create(text, "goldFont.fnt", bg, .8f);
    spr->setScale(scale);
    return makeButton(spr, target, sel, tag);
}

CCLabelBMFont* makeLabel(std::string const& text, char const* font, float scale) {
    auto label = CCLabelBMFont::create(text.c_str(), font);
    label->setScale(scale);
    return label;
}

CCNode* iconCount(CCSprite* icon, float iconHeight, std::string const& text, float textScale) {
    auto node = CCNode::create();
    auto label = makeLabel(text, "bigFont.fnt", textScale);
    float iconScale = icon->getContentSize().height > 0 ? iconHeight / icon->getContentSize().height : 1.f;
    icon->setScale(iconScale);
    float iconW = icon->getContentSize().width * iconScale;
    float labelW = label->getScaledContentSize().width;
    float gap = 3.f;
    float total = iconW + gap + labelW;
    float h = std::max(iconHeight, label->getScaledContentSize().height);

    node->setContentSize({total, h});
    node->setAnchorPoint({.5f, .5f});
    icon->setPosition({iconW / 2, h / 2});
    label->setAnchorPoint({0.f, .5f});
    label->setPosition({iconW + gap, h / 2});
    node->addChild(icon);
    node->addChild(label);
    return node;
}

void fillScroll(ScrollLayer* scroll, std::vector<CCNode*> const& rows, float rowHeight) {
    auto content = scroll->m_contentLayer;
    content->removeAllChildren();
    auto size = scroll->getContentSize();
    float total = std::max(size.height, rowHeight * rows.size());
    content->setContentSize({size.width, total});
    for (size_t i = 0; i < rows.size(); ++i) {
        auto row = rows[i];
        row->setAnchorPoint({0.f, 0.f});
        row->setPosition({0.f, total - rowHeight * (i + 1)});
        content->addChild(row);
    }
    scroll->scrollToTop();
}

} // namespace rl
