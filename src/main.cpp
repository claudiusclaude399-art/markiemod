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
        CCLabelBMFont* status = nullptr;
        CCLabelBMFont* feedback = nullptr;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        InputBuffer::get().onLevelStart(this);

        auto winSize = CCDirector::get()->getWinSize();
        auto fields = m_fields.self();

        fields->status = CCLabelBMFont::create("", "bigFont.fnt");
        fields->status->setScale(0.3f);
        fields->status->setAnchorPoint({ 0.f, 1.f });
        fields->status->setPosition({ 5.f, winSize.height - 5.f });
        fields->status->setOpacity(180);
        fields->status->setID("status-label"_spr);
        this->addChild(fields->status, 1000);

        fields->feedback = CCLabelBMFont::create("", "bigFont.fnt");
        fields->feedback->setScale(0.45f);
        fields->feedback->setPosition({ winSize.width / 2.f, winSize.height - 40.f });
        fields->feedback->setOpacity(0);
        fields->feedback->setID("feedback-label"_spr);
        this->addChild(fields->feedback, 1000);

        this->updateBufferStatus();
        this->schedule(schedule_selector(BufferPlayLayer::updateBufferUI));
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        InputBuffer::get().onReset(this);
    }

    void updateBufferStatus() {
        auto status = m_fields->status;
        if (!status) return;

        auto& cfg = Config::get();
        auto& buf = InputBuffer::get();
        status->setVisible(cfg.showStatus);

        if (!buf.hasReplay()) {
            status->setString(buf.loadError().empty() ? "Input Buffer: no replay loaded" : "Input Buffer: replay failed to load");
            status->setColor({ 180, 180, 180 });
        }
        else if (!cfg.enabled) {
            status->setString("Input Buffer: OFF");
            status->setColor({ 255, 110, 110 });
        }
        else {
            auto text = fmt::format(
                "Input Buffer: ON  (-{} / +{} ms){}",
                cfg.earlyMs, cfg.lateMs, cfg.blockOutside ? "  strict" : ""
            );
            status->setString(text.c_str());
            status->setColor({ 110, 255, 110 });
        }
    }

    void updateBufferUI(float) {
        this->updateBufferStatus();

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
