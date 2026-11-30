#include "BufferMenu.hpp"
#include "Buffer.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/Button.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <charconv>

using namespace geode::prelude;

namespace {
    BufferMenu* s_current = nullptr;

    constexpr float kWidth = 400.f;
    constexpr float kHeight = 300.f;

    CCLabelBMFont* makeLabel(char const* text, char const* font, float scale, CCPoint anchor = { 0.5f, 0.5f }) {
        auto label = CCLabelBMFont::create(text, font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        return label;
    }

    int64_t getInt(std::string const& key) {
        return Mod::get()->getSettingValue<int64_t>(key);
    }
}

BufferMenu* BufferMenu::create() {
    auto ret = new BufferMenu();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

BufferMenu* BufferMenu::current() {
    return s_current;
}

void BufferMenu::open() {
    if (s_current) return;

    // Opening it mid-run would let the level keep going behind the menu
    if (auto pl = PlayLayer::get()) {
        if (!pl->m_isPaused) pl->pauseGame(false);
    }
    if (auto menu = BufferMenu::create()) menu->show();
}

BufferMenu::~BufferMenu() {
    if (s_current == this) s_current = nullptr;
}

bool BufferMenu::init() {
    if (!Popup::init(kWidth, kHeight)) return false;
    s_current = this;
    this->setTitle("Replay Input Buffer");

    // --- Replay file
    m_replayLabel = makeLabel("", "bigFont.fnt", 0.45f);
    m_mainLayer->addChildAtPosition(m_replayLabel, Anchor::Center, { -45.f, 100.f });

    m_replayInfo = makeLabel("", "chatFont.fnt", 0.7f);
    m_mainLayer->addChildAtPosition(m_replayInfo, Anchor::Center, { -45.f, 82.f });

    auto loadBtn = Button::createWithNode(
        ButtonSprite::create("Load", "goldFont.fnt", "GJ_button_01.png", 0.7f),
        [this](Button*) { this->pickReplay(); }
    );
    m_mainLayer->addChildAtPosition(loadBtn, Anchor::Center, { 145.f, 92.f });

    // --- Toggles
    this->addToggle("enabled", "Enabled", { -180.f, 50.f });
    this->addToggle("buffer-releases", "Buffer Releases", { 10.f, 50.f });
    this->addToggle("block-outside", "Block Off-Window Clicks", { -180.f, 22.f });
    this->addToggle("show-feedback", "Show Click Feedback", { 10.f, 22.f });
    this->addToggle("show-macro-clicks", "Show Macro Clicks", { -180.f, -6.f });

    auto moreBtn = Button::createWithNode(
        ButtonSprite::create("All Settings", "goldFont.fnt", "GJ_button_04.png", 0.55f),
        [](Button*) { geode::openSettingsPopup(Mod::get()); }
    );
    m_mainLayer->addChildAtPosition(moreBtn, Anchor::Center, { 95.f, -6.f });

    // --- Numbers
    this->addNumber("early-window", "Early Window (ms)", 5, 0, 500, { -95.f, -50.f });
    this->addNumber("late-window", "Late Window (ms)", 5, 0, 500, { 95.f, -50.f });
    this->addNumber("tps", "Game TPS", 10, 30, 10000, { -95.f, -100.f });
    this->addNumber("frame-offset", "Frame Offset (ticks)", 1, -30, 30, { 95.f, -100.f });

    // Live timing readout so a mismatch between the game and the replay is visible
    m_debugLabel = makeLabel("", "chatFont.fnt", 0.55f);
    m_debugLabel->setColor({ 150, 220, 255 });
    m_mainLayer->addChildAtPosition(m_debugLabel, Anchor::Bottom, { 0.f, 28.f });
    this->updateDebug(0.f);
    this->schedule(schedule_selector(BufferMenu::updateDebug), 0.1f);

    auto hint = makeLabel("+ toggles the buffer  -  opens this menu  (rebind in All Settings)", "chatFont.fnt", 0.55f);
    hint->setColor({ 200, 200, 200 });
    m_mainLayer->addChildAtPosition(hint, Anchor::Bottom, { 0.f, 12.f });

    this->refreshReplayInfo();
    this->refreshFromSettings();
    return true;
}

void BufferMenu::addToggle(std::string key, char const* name, CCPoint pos) {
    auto toggler = Toggler::createWithStandardSprites([key](Toggler*, bool on) {
        Mod::get()->setSettingValue<bool>(key, on);
    });
    toggler->setScale(0.7f);
    m_mainLayer->addChildAtPosition(toggler, Anchor::Center, pos);

    auto label = makeLabel(name, "bigFont.fnt", 0.4f, { 0.f, 0.5f });
    m_mainLayer->addChildAtPosition(label, Anchor::Center, pos + CCPoint { 18.f, 0.f });

    m_toggles.emplace_back(std::move(key), toggler);
}

void BufferMenu::addNumber(std::string key, char const* name, int step, int min, int max, CCPoint pos) {
    auto label = makeLabel(name, "goldFont.fnt", 0.5f);
    m_mainLayer->addChildAtPosition(label, Anchor::Center, pos + CCPoint { 0.f, 20.f });

    auto input = TextInput::create(70.f, "0");
    input->setCommonFilter(CommonFilter::Int);
    input->setScale(0.8f);
    input->setCallback([key, min, max](std::string const& text) {
        int value = 0;
        auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
        // Only apply complete, in-range numbers so typing "100" doesn't fight the clamp
        if (ec == std::errc() && ptr == text.data() + text.size() && value >= min && value <= max) {
            Mod::get()->setSettingValue<int64_t>(key, value);
        }
    });
    m_mainLayer->addChildAtPosition(input, Anchor::Center, pos);

    auto makeStepButton = [&](char const* text, int delta, float x) {
        auto btn = Button::createWithNode(
            ButtonSprite::create(text, "bigFont.fnt", "GJ_button_04.png", 0.5f),
            [key, delta, min, max, input](Button*) {
                auto value = std::clamp<int64_t>(getInt(key) + delta, min, max);
                Mod::get()->setSettingValue<int64_t>(key, value);
                input->setString(fmt::to_string(value));
            }
        );
        m_mainLayer->addChildAtPosition(btn, Anchor::Center, pos + CCPoint { x, 0.f });
    };
    makeStepButton("-", -step, -52.f);
    makeStepButton("+", step, 52.f);

    m_numberInputs.emplace_back(std::move(key), input);
}

void BufferMenu::refreshFromSettings() {
    for (auto& [key, toggler] : m_toggles) {
        toggler->setToggled(Mod::get()->getSettingValue<bool>(key), false);
    }
    for (auto& [key, input] : m_numberInputs) {
        input->setString(fmt::to_string(getInt(key)), false);
    }
}

void BufferMenu::refreshReplayInfo() {
    auto& buf = InputBuffer::get();

    if (buf.replayName().empty()) {
        m_replayLabel->setString("No replay loaded");
        m_replayLabel->setColor({ 255, 255, 255 });
        m_replayInfo->setString("Load a replay (.gdr / .gdr2 / .gdr.json / .mhr / .mhr.json)");
        m_replayInfo->setColor({ 200, 200, 200 });
    }
    else if (!buf.loadError().empty()) {
        m_replayLabel->setString(buf.replayName().c_str());
        m_replayLabel->setColor({ 255, 120, 120 });
        m_replayInfo->setString(buf.loadError().c_str());
        m_replayInfo->setColor({ 255, 120, 120 });
    }
    else {
        m_replayLabel->setString(buf.replayName().c_str());
        m_replayLabel->setColor({ 120, 255, 120 });
        auto info = fmt::format("{} clicks  -  {:.0f} fps  -  {}", buf.clickCount(), buf.replayFps(), buf.replayFormat());
        m_replayInfo->setString(info.c_str());
        m_replayInfo->setColor({ 200, 255, 200 });
    }

    m_replayLabel->limitLabelWidth(250.f, 0.45f, 0.1f);
    m_replayInfo->limitLabelWidth(250.f, 0.7f, 0.1f);
}

void BufferMenu::updateDebug(float) {
    auto pl = PlayLayer::get();
    auto& buf = InputBuffer::get();
    if (!pl || !buf.hasReplay()) {
        m_debugLabel->setString("");
        return;
    }
    int now = buf.currentTick(pl);
    auto next = buf.nextPressTick(now);
    auto text = next
        ? fmt::format("Level tick {}  -  next replay click at tick {} (in {} ms)", now, *next,
            (*next - now) * 1000 / std::max(1, Config::get().tps))
        : fmt::format("Level tick {}  -  no replay clicks left", now);
    m_debugLabel->setString(text.c_str());
}

void BufferMenu::pickReplay() {
    file::FilePickOptions options;
    options.filters = { file::FilePickOptions::Filter {
        .description = "Replays (GDR / Mega Hack)",
        .files = { "*.gdr", "*.gdr2", "*.gdr.json", "*.mhr", "*.mhr.json", "*.json" },
    } };

    async::spawn(file::pick(file::PickMode::OpenFile, std::move(options)), [](file::PickResult result) {
        if (result.isErr()) {
            FLAlertLayer::create("Unable to Select File", result.unwrapErr(), "OK")->show();
            return;
        }
        auto path = std::move(result).unwrap();
        if (!path) return; // cancelled

        // Setting the value reloads the replay through the settings listener
        Mod::get()->setSettingValue<asp::fs::Path>("replay-file", *path);
        if (auto menu = BufferMenu::current()) menu->refreshReplayInfo();
    });
}
