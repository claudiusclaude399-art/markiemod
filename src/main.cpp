#include "Buffer.hpp"
#include "BufferMenu.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

// ---------------------------------------------------------------- input hooks

class $modify(BufferGameLayer, GJBaseGameLayer) {
    // Every click/release (keyboard, mouse, touch) ends up here
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& buf = InputBuffer::get();
        auto pl = PlayLayer::get();

        // Our own snapped clicks, the editor, and anything outside a level go straight through
        if (buf.isInjecting() || !pl || static_cast<GJBaseGameLayer*>(pl) != this) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }

        if (buf.onPlayerInput(this, down, button, isPlayer1)) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
    }

    // Runs every physics step: fire held-back clicks on their exact replay frame
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (auto pl = PlayLayer::get(); pl && static_cast<GJBaseGameLayer*>(pl) == this) {
            InputBuffer::get().onTick(this);
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

// ---------------------------------------------------------------- level UI

class $modify(BufferPlayLayer, PlayLayer) {
    struct Fields {
        CCLabelBMFont* feedback = nullptr;

        // Macro click indicator: one dot per player
        CCNode* macroRoot = nullptr;
        CCDrawNode* macroDot[2] = {};
        int macroDrawn[2] = { -1, -1 }; // -1 = not drawn yet, 0 = released, 1 = held
        int macroPresses[2] = {};
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        InputBuffer::get().onLevelStart(this);

        auto winSize = CCDirector::get()->getWinSize();
        auto fields = m_fields.self();

        fields->feedback = CCLabelBMFont::create("", "bigFont.fnt");
        fields->feedback->setScale(0.45f);
        fields->feedback->setPosition({ winSize.width / 2.f, winSize.height - 40.f });
        fields->feedback->setOpacity(0);
        fields->feedback->setID("feedback-label"_spr);
        this->addChild(fields->feedback, 1000);

        fields->macroRoot = CCNode::create();
        fields->macroRoot->setID("macro-indicator"_spr);
        fields->macroRoot->setPosition({ winSize.width - 28.f, 28.f });
        fields->macroRoot->setVisible(false);
        this->addChild(fields->macroRoot, 1000);

        auto macroLabel = CCLabelBMFont::create("MACRO", "bigFont.fnt");
        macroLabel->setScale(0.25f);
        macroLabel->setOpacity(170);
        macroLabel->setPosition({ 0.f, -17.f });
        fields->macroRoot->addChild(macroLabel);

        for (int p = 0; p < 2; p++) {
            fields->macroDot[p] = CCDrawNode::create();
            fields->macroRoot->addChild(fields->macroDot[p]);
            fields->macroPresses[p] = InputBuffer::get().macroPresses(p == 1);
        }

        this->schedule(schedule_selector(BufferPlayLayer::updateBufferUI));
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        InputBuffer::get().onReset(this);
    }

    void updateMacroIndicator() {
        auto fields = m_fields.self();
        if (!fields->macroRoot) return;

        auto& buf = InputBuffer::get();
        bool show = Config::get().showMacroClicks && buf.hasReplay();
        fields->macroRoot->setVisible(show);
        if (!show) return;

        int players = buf.twoPlayer() ? 2 : 1;
        for (int p = 0; p < 2; p++) {
            auto dot = fields->macroDot[p];
            dot->setVisible(p < players);
            if (p >= players) continue;

            // Side by side in 2-player levels, centered otherwise
            dot->setPosition({ players == 2 ? (p == 0 ? -12.f : 12.f) : 0.f, 0.f });

            int held = buf.macroHeld(p == 1) ? 1 : 0;
            if (held != fields->macroDrawn[p]) {
                fields->macroDrawn[p] = held;
                dot->clear();
                ccColor4F fill = held ? ccColor4F { 0.35f, 1.f, 0.45f, 1.f } : ccColor4F { 0.f, 0.f, 0.f, 0.35f };
                ccColor4F border = held ? ccColor4F { 1.f, 1.f, 1.f, 1.f } : ccColor4F { 1.f, 1.f, 1.f, 0.5f };
                dot->drawCircle({ 0.f, 0.f }, players == 2 ? 7.f : 9.f, fill, 1.5f, border, 32);
            }

            // Pop the dot every time the replay presses
            int presses = buf.macroPresses(p == 1);
            if (presses != fields->macroPresses[p]) {
                fields->macroPresses[p] = presses;
                dot->stopAllActions();
                dot->setScale(1.45f);
                dot->runAction(CCEaseOut::create(CCScaleTo::create(0.12f, 1.f), 2.f));
            }
        }
    }

    void updateBufferUI(float) {
        this->updateMacroIndicator();
        auto fb = InputBuffer::get().takeFeedback();
        auto label = m_fields->feedback;
        if (!fb || !label || !Config::get().showFeedback) return;

        std::string text;
        ccColor3B color;
        switch (fb->kind) {
            case ClickFeedback::Kind::Snapped:
                text = fmt::format("{}ms early - snapped", -fb->deltaMs);
                color = { 110, 200, 255 };
                break;
            case ClickFeedback::Kind::Exact:
                text = "perfect";
                color = { 110, 255, 110 };
                break;
            case ClickFeedback::Kind::Late:
                text = fmt::format("{}ms late", fb->deltaMs);
                color = { 255, 210, 90 };
                break;
            case ClickFeedback::Kind::Passed:
                text = "off-window";
                color = { 255, 140, 140 };
                break;
            case ClickFeedback::Kind::Blocked:
                text = "blocked";
                color = { 255, 80, 80 };
                break;
        }

        label->setString(text.c_str());
        label->setColor(color);
        label->stopAllActions();
        label->setOpacity(255);
        label->runAction(CCSequence::create(CCDelayTime::create(0.4f), CCFadeOut::create(0.3f), nullptr));
    }
};

// ---------------------------------------------------------------- pause menu button

class $modify(BufferPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto menu = CCMenu::create();
        menu->setID("menu"_spr);
        menu->setPosition({ 30.f, 30.f });
        this->addChild(menu, 10);

        auto spr = CircleButtonSprite::createWithSpriteFrameName("GJ_timeIcon_001.png", 1.f, CircleBaseColor::Green, CircleBaseSize::Small);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(BufferPauseLayer::onBufferMenu));
        btn->setID("open-button"_spr);
        menu->addChild(btn);
    }

    void onBufferMenu(CCObject*) {
        BufferMenu::open();
    }
};

// ---------------------------------------------------------------- startup

$on_mod(Loaded) {
    Config::get().reload();
    InputBuffer::get().loadFromSetting();

    listenForAllSettingChanges([](std::string_view key, std::shared_ptr<SettingV3>) {
        Config::get().reload();

        if (key == "replay-file") {
            InputBuffer::get().loadFromSetting();
        }
        else if (key == "tps" || key == "frame-offset") {
            InputBuffer::get().rebuildEvents(PlayLayer::get());
        }

        if (auto menu = BufferMenu::current()) {
            menu->refreshReplayInfo();
            if (key == "enabled") menu->refreshFromSettings();
        }
    });

    // + : toggle the buffer while in a level
    listenForKeybindSettingPresses("toggle-key", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat || !PlayLayer::get()) return false;

        bool on = !Config::get().enabled;
        Mod::get()->setSettingValue<bool>("enabled", on);

        Notification::create(
            on ? "Input Buffer ON" : "Input Buffer OFF",
            on ? NotificationIcon::Success : NotificationIcon::Error,
            0.8f
        )->show();
        return true;
    });

    // - : open the menu
    listenForKeybindSettingPresses("menu-key", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat || BufferMenu::current()) return false;
        BufferMenu::open();
        return true;
    });
}
