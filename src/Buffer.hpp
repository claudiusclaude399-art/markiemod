#pragma once

#include "Replay.hpp"

#include <optional>
#include <string>
#include <vector>

class GJBaseGameLayer;

// Settings, cached so the hot path doesn't hit the settings map every tick.
struct Config {
    bool enabled = true;
    int earlyMs = 100;
    int lateMs = 100;
    bool bufferReleases = true;
    bool blockOutside = false;
    int tps = 240;
    int frameOffset = 0;
    bool showFeedback = true;
    bool showMacroClicks = false;

    static Config& get();
    void reload();
};

// What happened to the last click, for the on-screen feedback.
struct ClickFeedback {
    enum class Kind { Snapped, Late, Exact, Passed, Blocked } kind;
    int deltaMs = 0; // negative = player was early
    bool down = true;
};

class InputBuffer {
public:
    static InputBuffer& get();

    // Replay file
    void loadFromSetting();
    bool hasReplay() const { return !m_inputs.empty(); }
    std::string const& replayName() const { return m_replayName; }
    std::string const& replayFormat() const { return m_replayFormat; }
    std::string const& loadError() const { return m_loadError; }
    size_t clickCount() const;
    double replayFps() const { return m_fps; }

    // Re-converts replay frames to game ticks (after TPS/offset changes)
    void rebuildEvents(GJBaseGameLayer* layer);

    // Level lifecycle
    void onLevelStart(GJBaseGameLayer* layer);
    void onReset(GJBaseGameLayer* layer);

    // Called from the handleButton hook for real player input.
    // Returns true if the input should reach the game right now.
    bool onPlayerInput(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1);

    // Called every physics step before the game processes inputs.
    void onTick(GJBaseGameLayer* layer);

    bool isInjecting() const { return m_injecting; }

    // For the debug readout in the menu
    int currentTick(GJBaseGameLayer* layer) const;
    std::optional<int> nextPressTick(int now) const;
    bool active() const;

    std::optional<ClickFeedback> takeFeedback();

    // What the replay itself is doing at the current tick (for the macro click indicator)
    bool twoPlayer() const { return m_twoPlayer; }
    bool macroHeld(bool p2) const;
    // Goes up by one every time the replay presses; the UI compares it to spot new clicks
    int macroPresses(bool p2) const { return m_macroPresses[p2 ? 1 : 0]; }

private:
    struct Event {
        int tick = 0;
        int button = 1;
        bool down = true;
        bool p2 = false;
        bool used = false;
    };
    struct Pending {
        int tick = 0;
        int button = 1;
        bool down = true;
        bool p2 = false;
    };

    // Replay as loaded (frames in replay fps)
    std::vector<ReplayInput> m_inputs;
    double m_fps = 240.0;
    std::string m_replayName;
    std::string m_replayFormat;
    std::string m_loadError;

    // Replay converted to game ticks for the current level
    std::vector<Event> m_events;
    std::vector<Pending> m_pending;
    bool m_twoPlayer = false;
    bool m_injecting = false;
    std::optional<ClickFeedback> m_feedback;

    // Replay playback cursor, independent of the player's clicks
    bool m_macroHeld[2][4] = {};
    int m_macroPresses[2] = {};
    size_t m_macroCursor = 0;
    int m_macroTick = -1;
    void resetMacro(int now);
    void advanceMacro(int now);

    int msToTicks(int ms) const;
    int ticksToMs(int ticks) const;
    void inject(GJBaseGameLayer* layer, bool down, int button, bool p2);
    bool hasPendingPress(int button, bool p2, int* tickOut) const;
};
