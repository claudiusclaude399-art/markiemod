#include "app.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

Config cfg;
std::string Config::path = "DesignatedDriver.ini";
Rng rng;

namespace {
struct Field { const char* key; const char* note; int Config::*i; bool Config::*b; int lo, hi; };
const Field kFields[] = {
    {"Speeding", "0 keep to the limit, 1 about 10 mph over, 2 about 25 mph over, 3 flat out", &Config::speeding, nullptr, 0, 3},
    {"CutInLine", "1 weaves through traffic and dives for gaps", nullptr, &Config::cutIn, 0, 1},
    {"BreakTrafficRules", "1 runs red lights and may use the wrong side of the road", nullptr, &Config::breakRules, 0, 1},
    {"KeepGoingInMissions", "1 carries on to the next objective by itself", nullptr, &Config::keepGoing, 0, 1},
    {"UnstickCar", "1 may put a hopelessly stuck car back on the road", nullptr, &Config::unstick, 0, 1},
    {"TurnSignals", nullptr, nullptr, &Config::signals, 0, 1},
    {"Display", nullptr, nullptr, &Config::hud, 0, 1},
    {"CinematicCamera", nullptr, nullptr, &Config::cinematic, 0, 1},
    {"DriveKey", "Windows virtual-key code, 0x4A is J. Tap to start or stop, hold for the menu", &Config::key, nullptr, 1, 254},
    {"IntroDone", nullptr, nullptr, &Config::introDone, 0, 1},
};
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n\xEF\xBB\xBF"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
}  // namespace

void Config::parse(const std::string& text) {
    for (size_t pos = 0; pos < text.size();) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        size_t eq = line.find('=');
        if (line.empty() || line[0] == ';' || line[0] == '[' || eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        char* stop = nullptr;
        long v = std::strtol(val.c_str(), &stop, 0);
        if (stop == val.c_str()) continue;   // not a number: keep the default
        for (const Field& f : kFields)
            if (key == f.key) { if (f.i) this->*f.i = clampv(int(clampv(v, -1000L, 1000L)), f.lo, f.hi); else this->*f.b = v != 0; }
    }
}

std::string Config::serialize() const {
    std::string s = "; Designated Driver settings. All of these can be changed in game: hold the drive key.\n[Settings]\n";
    char buf[64];
    for (const Field& f : kFields) {
        if (f.note) s += std::string("; ") + f.note + "\n";
        std::snprintf(buf, sizeof buf, f.i == &Config::key ? "%s=0x%02X\n" : "%s=%d\n", f.key, f.i ? this->*f.i : int(this->*f.b));
        s += buf;
    }
    return s;
}

void Config::load() {
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        std::string text; char buf[2048];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
        std::fclose(f);
        parse(text);
    } else save();
}

void Config::save() const {
    if (FILE* f = std::fopen(path.c_str(), "wb")) {
        std::string s = serialize();
        std::fwrite(s.data(), 1, s.size(), f);
        std::fclose(f);
    } else logLine("could not write %s; settings will last for this session only", path.c_str());
}

void logLine(const char* fmt, ...) {
    static bool first = true;
    std::string p = Config::path;
    p = p.substr(0, p.find_last_of('.')) + ".log";
    FILE* f = std::fopen(p.c_str(), first ? "wb" : "ab");
    first = false;
    if (!f) return;
    char when[32];
    std::time_t t = std::time(nullptr);
    std::strftime(when, sizeof when, "[%H:%M:%S] ", std::localtime(&t));
    std::fputs(when, f);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputs("\n", f);
    std::fclose(f);
}
