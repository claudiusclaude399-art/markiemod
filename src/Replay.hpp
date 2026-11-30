#pragma once

#include <Geode/Result.hpp>
#include <cstdint>
#include <string>
#include <vector>

// One click/release taken from a replay file.
struct ReplayInput {
    double frame = 0; // frame in the replay's own fps
    int button = 1;   // 1 = jump, 2 = left, 3 = right
    bool down = true;
    bool p2 = false;
};

struct Replay {
    double fps = 240.0;
    std::vector<ReplayInput> inputs;
    std::string format; // shown in the menu
};

// Reads .mhr.json (Mega Hack JSON), .mhr (Mega Hack binary) and .gdr.json.
geode::Result<Replay> parseReplay(std::vector<uint8_t> const& data);
