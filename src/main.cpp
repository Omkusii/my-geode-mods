#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include "InstallerPopup.hpp"

using namespace geode::prelude;

// Adds the Omkusii Mod Installer button to the bottom menu of the main menu.
// Uses the Node IDs "bottom-menu" provided by geode.node-ids and checks for
// an existing button first, so the button is never duplicated and no
// original menu button is replaced.
class $modify(OmkusiiMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto menu = this->getChildByID("bottom-menu");
        if (!menu) {
            log::warn("[Omkusii Mod Installer] bottom-menu not found, button not added");
            return true;
        }
        if (menu->getChildByID("installer-button"_spr)) {
            return true;
        }

        auto sprite = CCSprite::create("installer-button.png"_spr);
        if (!sprite) {
            log::warn("[Omkusii Mod Installer] button sprite failed to load");
            return true;
        }
        // The texture is 128x128 UHD, which is 32 GD units; scale it up a
        // little so it matches the size of the neighbouring bottom buttons.
        sprite->setScale(1.15f);

        auto button = CCMenuItemExt::createSpriteExtra(sprite, [](CCMenuItemSpriteExtra*) {
            if (auto popup = InstallerPopup::create()) {
                popup->show();
            }
        });
        button->setID("installer-button"_spr);
        menu->addChild(button);
        menu->updateLayout();

        return true;
    }
};
