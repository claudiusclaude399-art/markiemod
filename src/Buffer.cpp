#include "Buffer.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>

using namespace geode::prelude;

// ---------------------------------------------------------------- Config

Config& Config::get() {
    static Config cfg;
    return cfg;
}

void Config::reload() {
    auto mod = Mod::get();
    enabled = mod->getSettingValue<bool>("enabled");
    earlyMs = static_cast<int>(mod->getSettingValue<int64_t>("early-window"));
    lateMs = static_cast<int>(mod->getSettingValue<int64_t>("late-window"));
    bufferReleases = mod->getSettingValue<bool>("buffer-releases");
    blockOutside = mod->getSettingValue<bool>("block-outside");
    tps = std::max(1, static_cast<int>(mod->getSettingValue<int64_t>("tps")));
    frameOffset = static_cast<int>(mod->getSettingValue<int64_t>("frame-offset"));
    showFeedback = mod->getSettingValue<bool>("show-feedback");
    showMacroClicks = mod->getSettingValue<bool>("show-macro-clicks");
}

// ---------------------------------------------------------------- InputBuffer

namespace {
    // Which buttons the game currently thinks are held, indexed [p2][button]
    std::array<std::array<bool, 4>, 2> s_held{};

    void setHeld(int button, bool p2, bool down) {
        if (button >= 0 && button < 4) s_held[p2 ? 1 : 0][button] = down;
    }
    bool isHeld(int button, bool p2) {
        return button >= 0 && button < 4 && s_held[p2 ? 1 : 0][button];
    }

    // Whether the player's current hold started with a press that matched the
    // replay. Releases are only snapped for those, so a hold you played
    // yourself is never stretched to the replay's release.
    std::array<std::array<bool, 4>, 2> s_matchedHold{};

    void setMatchedHold(int button, bool p2, bool matched) {
        if (button >= 0 && button < 4) s_matchedHold[p2 ? 1 : 0][button] = matched;
    }
    bool isMatchedHold(int button, bool p2) {
        return button >= 0 && button < 4 && s_matchedHold[p2 ? 1 : 0][button];
    }

    std::string fileNameOf(std::string const& path) {
        auto pos = path.find_last_of("/\\");
        return pos == std::string::npos ? path : path.substr(pos + 1);
    }
}

InputBuffer& InputBuffer::get() {
    static InputBuffer buf;
    return buf;
}

size_t InputBuffer::clickCount() const {
    return std::count_if(m_inputs.begin(), m_inputs.end(), [](auto const& i) { return i.down; });
}

bool InputBuffer::active() const {
    return Config::get().enabled && !m_events.empty();
}

void InputBuffer::loadFromSetting() {
    m_inputs.clear();
    m_events.clear();
    m_pending.clear();
    m_loadError.clear();
    m_replayName.clear();
    m_replayFormat.clear();

    auto path = Mod::get()->getSettingValue<asp::fs::Path>("replay-file");
    auto pathStr = path.string();
    if (pathStr.empty()) return;

    m_replayName = fileNameOf(pathStr);

    auto data = file::readBinary(path);
    if (!data) {
        m_loadError = "Could not read the replay file";
        log::warn("Failed to read replay {}", pathStr);
        return;
    }

    auto replay = parseReplay(data.unwrap());
    if (!replay) {
        m_loadError = replay.unwrapErr();
        log::warn("Failed to parse replay {}: {}", pathStr, m_loadError);
        return;
    }

    auto r = std::move(replay).unwrap();
    m_inputs = std::move(r.inputs);
    m_fps = r.fps;
    m_replayFormat = r.format;
    log::info("Loaded replay {} ({}, {} inputs @ {} fps)", m_replayName, m_replayFormat, m_inputs.size(), m_fps);

    this->rebuildEvents(PlayLayer::get());
}

void InputBuffer::rebuildEvents(GJBaseGameLayer* layer) {
    auto& cfg = Config::get();
    m_events.clear();
    m_events.reserve(m_inputs.size());

    for (auto const& in : m_inputs) {
        // In a normal (non 2-player) level both players share one input
        if (!m_twoPlayer && in.p2) continue;

        Event ev;
        ev.tick = static_cast<int>(std::llround(in.frame * cfg.tps / m_fps)) + cfg.frameOffset;
        ev.button = in.button;
        ev.down = in.down;
        ev.p2 = in.p2;
        m_events.push_back(ev);
    }
    std::stable_sort(m_events.begin(), m_events.end(), [](auto const& a, auto const& b) {
        return a.tick < b.tick;
    });

    // If we're mid-level, everything already behind us counts as used
    if (layer) {
        int now = this->currentTick(layer);
        for (auto& e : m_events) {
            if (e.tick < now) e.used = true;
        }
        this->resetMacro(now);
    }
    else {
        this->resetMacro(-1);
    }
}

bool InputBuffer::macroHeld(bool p2) const {
    for (bool held : m_macroHeld[p2 ? 1 : 0]) {
        if (held) return true;
    }
    return false;
}

void InputBuffer::resetMacro(int now) {
    // Jump straight to the replay's state at `now` without counting clicks
    for (auto& row : m_macroHeld) for (auto& h : row) h = false;
    m_macroCursor = 0;
    while (m_macroCursor < m_events.size() && m_events[m_macroCursor].tick <= now) {
        auto const& e = m_events[m_macroCursor++];
        if (e.button >= 0 && e.button < 4) m_macroHeld[e.p2 ? 1 : 0][e.button] = e.down;
    }
    m_macroTick = now;
}

void InputBuffer::advanceMacro(int now) {
    if (now < m_macroTick) return this->resetMacro(now);
    while (m_macroCursor < m_events.size() && m_events[m_macroCursor].tick <= now) {
        auto const& e = m_events[m_macroCursor++];
        int p = e.p2 ? 1 : 0;
        if (e.button >= 0 && e.button < 4) m_macroHeld[p][e.button] = e.down;
        if (e.down) m_macroPresses[p]++;
    }
    m_macroTick = now;
}

void InputBuffer::onLevelStart(GJBaseGameLayer* layer) {
    m_twoPlayer = layer->m_levelSettings && layer->m_levelSettings->m_twoPlayerMode;
    m_pending.clear();
    m_feedback.reset();
    s_held = {};
    s_matchedHold = {};
    this->rebuildEvents(nullptr);
}

void InputBuffer::onReset(GJBaseGameLayer* layer) {
    m_pending.clear();
    m_feedback.reset();
    s_held = {};
    s_matchedHold = {};

    // After a restart the tick is 0; after a practice respawn it's the
    // checkpoint's tick. Everything from there on can be clicked again.
    int now = this->currentTick(layer);
    int late = this->msToTicks(Config::get().lateMs);
    for (auto& e : m_events) {
        e.used = e.tick < now - late;
    }
    this->resetMacro(now - 1);
}

int InputBuffer::currentTick(GJBaseGameLayer* layer) const {
    // m_currentProgress counts half-steps on newer GD versions, so it can't be
    // compared to replay frames. Level time works on every version; the +1
    // matches how other 2.2 bots number GDR frames.
    // Truncate (with a little slack for float error) so a half-step never rounds up to the next tick
    return static_cast<int>(std::floor(layer->m_gameState.m_levelTime * Config::get().tps + 1e-4)) + 1;
}

std::optional<int> InputBuffer::nextPressTick(int now) const {
    for (auto const& e : m_events) {
        if (e.down && e.tick >= now) return e.tick;
    }
    return std::nullopt;
}

int InputBuffer::msToTicks(int ms) const {
    return static_cast<int>(std::llround(ms * Config::get().tps / 1000.0));
}

int InputBuffer::ticksToMs(int ticks) const {
    return static_cast<int>(std::llround(ticks * 1000.0 / Config::get().tps));
}

bool InputBuffer::hasPendingPress(int button, bool p2, int* tickOut) const {
    bool found = false;
    for (auto const& p : m_pending) {
        if (p.down && p.button == button && p.p2 == p2) {
            if (!found || p.tick > *tickOut) *tickOut = p.tick;
            found = true;
        }
    }
    return found;
}

void InputBuffer::inject(GJBaseGameLayer* layer, bool down, int button, bool p2) {
    m_injecting = true;
    layer->handleButton(down, button, !p2);
    m_injecting = false;
    setHeld(button, p2, down);
}

std::optional<ClickFeedback> InputBuffer::takeFeedback() {
    auto fb = m_feedback;
    m_feedback.reset();
    return fb;
}

bool InputBuffer::onPlayerInput(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1) {
    // Input reaches the game now: remember that the button is held/released
    auto pass = [&](bool p2) {
        setHeld(button, p2, down);
        return true;
    };

    bool p2 = m_twoPlayer ? !isPlayer1 : false;

    auto& cfg = Config::get();
    int now = this->currentTick(layer);

    auto feedback = [&](ClickFeedback::Kind kind, int deltaTicks) {
        if (down) m_feedback = ClickFeedback { kind, this->ticksToMs(deltaTicks), down };
    };

    // A release while our snapped press hasn't fired yet: release right after it
    auto releaseAfterPendingPress = [&](int minTick) {
        int pressTick = 0;
        if (!down && this->hasPendingPress(button, p2, &pressTick)) {
            m_pending.push_back({ std::max(minTick, pressTick + 1), button, false, p2 });
            return true;
        }
        return false;
    };

    if (!this->active()) {
        // Even when switched off, a release must not overtake a press we're still holding back
        if (releaseAfterPendingPress(now)) return false;
        return pass(p2);
    }

    if (!down && (!cfg.bufferReleases || !isMatchedHold(button, p2))) {
        setMatchedHold(button, p2, false);
        if (releaseAfterPendingPress(now)) return false;
        // In strict mode the press may have been blocked; don't send a lone release
        if (cfg.blockOutside && !isHeld(button, p2)) return false;
        return pass(p2);
    }

    int early = this->msToTicks(cfg.earlyMs);
    int late = this->msToTicks(cfg.lateMs);

    // Find the closest unused replay input of the same kind inside the window
    auto first = std::lower_bound(m_events.begin(), m_events.end(), now - late, [](Event const& e, int t) {
        return e.tick < t;
    });
    Event* best = nullptr;
    int bestDist = INT_MAX;
    for (auto it = first; it != m_events.end() && it->tick <= now + early; ++it) {
        if (it->used || it->button != button || it->down != down || it->p2 != p2) continue;
        int dist = std::abs(it->tick - now);
        if (dist < bestDist) {
            best = &*it;
            bestDist = dist;
        }
    }

    if (down) {
        if (best) log::debug("Press at tick {} matched replay click at tick {}", now, best->tick);
        else log::debug("Press at tick {}: no replay click within -{}/+{} ticks", now, early, late);
    }

    if (down) setMatchedHold(button, p2, best != nullptr);
    else setMatchedHold(button, p2, false);

    if (best) {
        best->used = true;
        int delta = now - best->tick; // < 0: player was early

        if (best->tick > now) {
            // Early: hold the click back and fire it on the replay's frame
            int tick = best->tick;
            int pressTick = 0;
            if (!down && this->hasPendingPress(button, p2, &pressTick)) {
                tick = std::max(tick, pressTick + 1);
            }
            m_pending.push_back({ tick, button, down, p2 });
            feedback(ClickFeedback::Kind::Snapped, delta);
            return false;
        }

        // Late (or exact): it can't go back in time, so it fires now
        feedback(delta == 0 ? ClickFeedback::Kind::Exact : ClickFeedback::Kind::Late, delta);
        if (releaseAfterPendingPress(now)) return false;
        return pass(p2);
    }

    // Not near any replay input
    if (releaseAfterPendingPress(now)) return false;

    if (cfg.blockOutside) {
        // Never block a release the game needs, or the button gets stuck
        if (!down && isHeld(button, p2)) return pass(p2);
        feedback(ClickFeedback::Kind::Blocked, 0);
        return false;
    }

    feedback(ClickFeedback::Kind::Passed, 0);
    return pass(p2);
}

void InputBuffer::onTick(GJBaseGameLayer* layer) {
    int now = this->currentTick(layer);
    this->advanceMacro(now);
    if (m_pending.empty()) return;

    std::stable_sort(m_pending.begin(), m_pending.end(), [](auto const& a, auto const& b) {
        return a.tick < b.tick;
    });

    std::vector<Pending> due;
    auto split = std::find_if(m_pending.begin(), m_pending.end(), [&](auto const& p) { return p.tick > now; });
    due.assign(m_pending.begin(), split);
    m_pending.erase(m_pending.begin(), split);

    for (auto const& p : due) {
        this->inject(layer, p.down, p.button, p.p2);
    }
}
