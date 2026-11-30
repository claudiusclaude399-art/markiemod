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
            return Err("Unknown replay format (supported: .gdr, .gdr2, .gdr.json, .mhr, .mhr.json)");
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

namespace {
    // Reads the binary helpers the GDR library uses (see maxnut/GDReplayFormat):
    // integers and bools are LEB128 varints, floats/doubles are raw big-endian,
    // strings are a varint length followed by the bytes.
    struct GdrReader {
        std::vector<uint8_t> const& d;
        size_t pos;
        bool ok = true;

        bool empty() const { return pos >= d.size(); }

        uint64_t varint() {
            uint64_t result = 0;
            for (int shift = 0; shift < 64; shift += 7) {
                if (pos >= d.size()) { ok = false; return 0; }
                uint8_t b = d[pos++];
                result |= static_cast<uint64_t>(b & 0x7F) << shift;
                if (!(b & 0x80)) return result;
            }
            ok = false;
            return result;
        }
        template <class T>
        T bigEndian() {
            T v{};
            if (pos + sizeof(T) > d.size()) { ok = false; pos = d.size(); return v; }
            uint8_t buf[sizeof(T)];
            for (size_t i = 0; i < sizeof(T); i++) buf[i] = d[pos + sizeof(T) - 1 - i];
            std::memcpy(&v, buf, sizeof(T));
            pos += sizeof(T);
            return v;
        }
        std::string string() {
            auto len = this->varint();
            if (!ok || pos + len > d.size()) { ok = false; return {}; }
            std::string out(reinterpret_cast<char const*>(d.data() + pos), len);
            pos += len;
            return out;
        }
        void skip(uint64_t n) {
            if (pos + n > d.size()) { ok = false; pos = d.size(); return; }
            pos += n;
        }
    };

    // GDR 2 binary (.gdr / .gdr2): starts with "GDR"
    geode::Result<Replay> parseGdr2(std::vector<uint8_t> const& d) {
        GdrReader r { d, 3 };
        r.varint();                       // format version
        std::string inputTag = r.string(); // non-empty = inputs carry extension data
        r.string();                       // author
        r.string();                       // description
        r.bigEndian<float>();             // duration
        r.varint();                       // game version
        double fps = r.bigEndian<double>();
        r.varint();                       // seed
        r.varint();                       // coins
        r.varint();                       // ldm
        bool platformer = r.varint() != 0;
        r.string();                       // bot name
        r.varint();                       // bot version
        r.varint();                       // level id
        r.string();                       // level name
        r.skip(r.varint());               // replay extension
        uint64_t deaths = r.varint();
        for (uint64_t i = 0; i < deaths && r.ok; i++) r.varint();
        r.varint();                       // total input count
        uint64_t p1Left = r.varint();
        if (!r.ok) return Err("GDR replay header is corrupted");

        Replay out;
        out.format = "GDR (binary)";
        out.fps = fps;

        // All P1 inputs come first, then all P2 inputs; frames are delta-encoded per player
        uint64_t prev = 0;
        while (!r.empty()) {
            uint64_t packed = r.varint();
            if (!r.ok) return Err("GDR replay inputs are corrupted");

            ReplayInput in;
            if (platformer) {
                in.frame = static_cast<double>(prev + (packed >> 3));
                in.button = static_cast<int>((packed >> 1) & 3);
                in.down = packed & 1;
            }
            else {
                in.frame = static_cast<double>(prev + (packed >> 1));
                in.button = 1;
                in.down = packed & 1;
            }
            in.p2 = p1Left == 0;
            if (!inputTag.empty()) r.skip(r.varint()); // per-input extension (e.g. physics data)
            if (!r.ok) return Err("GDR replay inputs are corrupted");

            if (in.button >= 1 && in.button <= 3) out.inputs.push_back(in);
            prev = static_cast<uint64_t>(in.frame);

            if (p1Left > 0 && --p1Left == 0) prev = 0;
        }
        return Ok(std::move(out));
    }

    // Minimal MessagePack reader, for GDR 1 binary files (msgpack of the GDR JSON object)
    struct MsgPack {
        std::vector<uint8_t> const& d;
        size_t pos = 0;
        int depth = 0;

        template <class T>
        bool be(T& out) {
            if (pos + sizeof(T) > d.size()) return false;
            uint8_t buf[sizeof(T)];
            for (size_t i = 0; i < sizeof(T); i++) buf[i] = d[pos + sizeof(T) - 1 - i];
            std::memcpy(&out, buf, sizeof(T));
            pos += sizeof(T);
            return true;
        }
        bool str(size_t len, matjson::Value& out) {
            if (pos + len > d.size()) return false;
            out = std::string(reinterpret_cast<char const*>(d.data() + pos), len);
            pos += len;
            return true;
        }
        bool arr(size_t n, matjson::Value& out) {
            std::vector<matjson::Value> items;
            items.reserve(std::min<size_t>(n, 1 << 16));
            for (size_t i = 0; i < n; i++) {
                matjson::Value v;
                if (!this->read(v)) return false;
                items.push_back(std::move(v));
            }
            out = matjson::Value(std::move(items));
            return true;
        }
        bool map(size_t n, matjson::Value& out) {
            out = matjson::Value::object();
            for (size_t i = 0; i < n; i++) {
                matjson::Value k, v;
                if (!this->read(k) || !this->read(v)) return false;
                auto key = k.asString();
                if (key) out.set(key.unwrap(), std::move(v));
            }
            return true;
        }
        bool read(matjson::Value& out) {
            if (pos >= d.size() || depth > 64) return false;
            uint8_t t = d[pos++];
            depth++;
            bool ok = this->readTagged(t, out);
            depth--;
            return ok;
        }
        bool readTagged(uint8_t t, matjson::Value& out) {
            if (t <= 0x7f) { out = matjson::Value(static_cast<double>(t)); return true; }
            if (t >= 0xe0) { out = matjson::Value(static_cast<double>(static_cast<int8_t>(t))); return true; }
            if ((t & 0xf0) == 0x80) return this->map(t & 0x0f, out);
            if ((t & 0xf0) == 0x90) return this->arr(t & 0x0f, out);
            if ((t & 0xe0) == 0xa0) return this->str(t & 0x1f, out);
            uint8_t u8; uint16_t u16; uint32_t u32; uint64_t u64;
            int8_t i8; int16_t i16; int32_t i32; int64_t i64;
            float f32; double f64;
            switch (t) {
                case 0xc0: out = matjson::Value(nullptr); return true;
                case 0xc2: out = matjson::Value(false); return true;
                case 0xc3: out = matjson::Value(true); return true;
                case 0xca: if (!be(f32)) return false; out = matjson::Value(static_cast<double>(f32)); return true;
                case 0xcb: if (!be(f64)) return false; out = matjson::Value(f64); return true;
                case 0xcc: if (!be(u8)) return false; out = matjson::Value(static_cast<double>(u8)); return true;
                case 0xcd: if (!be(u16)) return false; out = matjson::Value(static_cast<double>(u16)); return true;
                case 0xce: if (!be(u32)) return false; out = matjson::Value(static_cast<double>(u32)); return true;
                case 0xcf: if (!be(u64)) return false; out = matjson::Value(static_cast<double>(u64)); return true;
                case 0xd0: if (!be(i8)) return false; out = matjson::Value(static_cast<double>(i8)); return true;
                case 0xd1: if (!be(i16)) return false; out = matjson::Value(static_cast<double>(i16)); return true;
                case 0xd2: if (!be(i32)) return false; out = matjson::Value(static_cast<double>(i32)); return true;
                case 0xd3: if (!be(i64)) return false; out = matjson::Value(static_cast<double>(i64)); return true;
                case 0xd9: case 0xc4: if (!be(u8)) return false; return this->str(u8, out);
                case 0xda: case 0xc5: if (!be(u16)) return false; return this->str(u16, out);
                case 0xdb: case 0xc6: if (!be(u32)) return false; return this->str(u32, out);
                case 0xdc: if (!be(u16)) return false; return this->arr(u16, out);
                case 0xdd: if (!be(u32)) return false; return this->arr(u32, out);
                case 0xde: if (!be(u16)) return false; return this->map(u16, out);
                case 0xdf: if (!be(u32)) return false; return this->map(u32, out);
                // ext types: skip the payload
                case 0xd4: pos += 2; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xd5: pos += 3; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xd6: pos += 5; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xd7: pos += 9; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xd8: pos += 17; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xc7: if (!be(u8)) return false; pos += 1 + u8; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xc8: if (!be(u16)) return false; pos += 1 + u16; out = matjson::Value(nullptr); return pos <= d.size();
                case 0xc9: if (!be(u32)) return false; pos += 1 + static_cast<size_t>(u32); out = matjson::Value(nullptr); return pos <= d.size();
                default: return false;
            }
        }
    };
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
    else if (data.size() >= 3 && std::memcmp(data.data(), "GDR", 3) == 0) {
        res = parseGdr2(data);
    }
    else if ((data[0] & 0xf0) == 0x80 || data[0] == 0xde || data[0] == 0xdf) {
        // A MessagePack map: GDR 1 binary
        MsgPack mp { data };
        matjson::Value root;
        if (!mp.read(root) || !root.contains("inputs")) return Err("Couldn't read this GDR 1 replay");
        auto gdr1 = parseGdrJson(root);
        if (!gdr1) return gdr1;
        auto rep = std::move(gdr1).unwrap();
        rep.format = "GDR 1 (binary)";
        res = Ok(std::move(rep));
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
