#include "Replay.hpp"

#include <matjson.hpp>
#include <algorithm>
#include <cstring>
#include <string_view>

using geode::Err;
using geode::Ok;

namespace {
    template <class T>
    T readLE(std::vector<uint8_t> const& d, size_t off) {
        T v{};
        std::memcpy(&v, d.data() + off, sizeof(T)); // all GD platforms are little endian
        return v;
    }

    double num(matjson::Value const& v, double fallback) {
        if (auto r = v.asDouble()) return r.unwrap();
        return fallback;
    }

    bool boolean(matjson::Value const& v, bool fallback) {
        if (auto r = v.asBool()) return r.unwrap();
        if (auto r = v.asInt()) return r.unwrap() != 0;
        return fallback;
    }

    // Mega Hack JSON export (.mhr.json)
    // { "meta": { "fps": 240 }, "events": [ { "frame": 120, "down": true, "p2": true, ... } ] }
    geode::Result<Replay> parseMhrJson(matjson::Value const& root) {
        Replay out;
        out.format = "Mega Hack (JSON)";
        out.fps = num(root["meta"]["fps"], 240.0);

        auto events = root["events"].asArray();
        if (!events) return Err("Replay has no \"events\" array");

        for (auto const& ev : events.unwrap()) {
            // Events without "down" are physics-correction events, not clicks
            if (!ev.contains("down")) continue;
            ReplayInput in;
            in.frame = num(ev["frame"], -1);
            if (in.frame < 0) continue;
            in.down = boolean(ev["down"], true);
            in.p2 = ev.contains("p2") && boolean(ev["p2"], true);
            in.button = ev.contains("btn") ? static_cast<int>(num(ev["btn"], 1)) : 1;
            out.inputs.push_back(in);
        }
        return Ok(std::move(out));
    }

    // GDR JSON (.gdr.json)
    // { "framerate": 240, "inputs": [ { "frame": 120, "btn": 1, "2p": false, "down": true } ] }
    geode::Result<Replay> parseGdrJson(matjson::Value const& root) {
        Replay out;
        out.format = "GDR (JSON)";
        out.fps = num(root["framerate"], 240.0);

        auto inputs = root["inputs"].asArray();
        if (!inputs) return Err("Replay has no \"inputs\" array");

        for (auto const& ev : inputs.unwrap()) {
            ReplayInput in;
            in.frame = num(ev["frame"], -1);
            if (in.frame < 0) continue;
            in.down = boolean(ev["down"], true);
            in.p2 = boolean(ev["2p"], false);
            in.button = static_cast<int>(num(ev["btn"], 1));
            out.inputs.push_back(in);
        }
        return Ok(std::move(out));
    }

    // Mega Hack binary (.mhr)
    // "HACK" magic, u32 fps at 12, u32 action count at 28, then 32-byte actions from 32:
    //   +2 u8 down, +3 u8 player (0 = p1), +4 u32 frame, +8..31 physics data
    geode::Result<Replay> parseMhrBinary(std::vector<uint8_t> const& d) {
        if (d.size() < 32) return Err("File is too small to be a .mhr replay");
        if (std::memcmp(d.data(), "HACK", 4) != 0) {
            return Err("Unknown replay format (not Mega Hack JSON, Mega Hack binary or GDR JSON)");
        }

        Replay out;
        out.format = "Mega Hack (binary)";
        out.fps = static_cast<double>(readLE<uint32_t>(d, 12));
        uint32_t count = readLE<uint32_t>(d, 28);

        size_t off = 32;
        for (uint32_t i = 0; i < count && off + 32 <= d.size(); ++i, off += 32) {
            ReplayInput in;
            in.down = d[off + 2] == 1;
            in.p2 = d[off + 3] != 0;
            in.frame = static_cast<double>(readLE<uint32_t>(d, off + 4));
            in.button = 1;
            out.inputs.push_back(in);
        }
        return Ok(std::move(out));
    }
}

geode::Result<Replay> parseReplay(std::vector<uint8_t> const& data) {
    if (data.empty()) return Err("Replay file is empty");

    geode::Result<Replay> res = Err("Unknown replay format");

    auto firstChar = std::find_if(data.begin(), data.end(), [](uint8_t c) {
        return c != ' ' && c != '\n' && c != '\r' && c != '\t';
    });

    if (firstChar != data.end() && *firstChar == '{') {
        std::string_view text(reinterpret_cast<char const*>(data.data()), data.size());
        auto parsed = matjson::parse(text);
        if (!parsed) return Err("Replay JSON is invalid");
        auto root = parsed.unwrap();

        if (root.contains("events")) res = parseMhrJson(root);
        else if (root.contains("inputs")) res = parseGdrJson(root);
        else return Err("JSON file is not a Mega Hack or GDR replay");
    }
    else {
        res = parseMhrBinary(data);
    }

    if (!res) return res;
    auto replay = std::move(res).unwrap();

    if (replay.fps <= 0) replay.fps = 240.0;
    if (replay.inputs.empty()) return Err("Replay has no clicks in it");

    std::stable_sort(replay.inputs.begin(), replay.inputs.end(), [](auto const& a, auto const& b) {
        return a.frame < b.frame;
    });
    return Ok(std::move(replay));
}
