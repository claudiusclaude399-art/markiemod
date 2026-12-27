#include "config.h"
#include "core.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

Config cfg;
std::string Config::path = "BlacktopCombat.ini";
Rng rng;

namespace {
struct Field { const char* key; int Config::*i; bool Config::*b; int lo, hi; };
const Field kFields[] = {
    {"Enabled", nullptr, &Config::enabled, 0, 1},
    {"MeleeOverhaul", nullptr, &Config::melee, 0, 1},
    {"GunplayOverhaul", nullptr, &Config::guns, 0, 1},
    {"EnemyAI", nullptr, &Config::enemyAi, 0, 1},
    {"Onlookers", nullptr, &Config::crowd, 0, 1},
    {"EnemyAIInMissions", nullptr, &Config::aiMissions, 0, 1},
    {"Difficulty", &Config::difficulty, nullptr, 0, 3},
    {"CameraShake", &Config::shake, nullptr, 0, 150},
    {"SoundVolume", &Config::volume, nullptr, 0, 100},
    {"Blood", &Config::blood, nullptr, 0, 2},
    {"SlowMotion", nullptr, &Config::slowmo, 0, 1},
    {"FinisherCamera", nullptr, &Config::finisherCam, 0, 1},
    {"HUD", nullptr, &Config::hud, 0, 1},
    {"AttackCues", nullptr, &Config::cues, 0, 1},
    {"Knockback", &Config::knockback, nullptr, 0, 200},
    {"TutorialDone", nullptr, &Config::tutorialDone, 0, 1},
    {"MenuKey", &Config::keyMenu, nullptr, 1, 254},
    {"ToggleKey", &Config::keyToggle, nullptr, 1, 254},
};
const char* const kStyleKeys[4] = {"StyleFranklin", "StyleMichael", "StyleTrevor", "StyleEveryoneElse"};

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n\xEF\xBB\xBF"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
}  // namespace

void Config::parse(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        size_t eq = line.find('=');
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[' || eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        char* stop = nullptr;
        long v = std::strtol(val.c_str(), &stop, 0);
        if (stop == val.c_str()) {
            if (val == "true" || val == "on") v = 1;
            else if (val == "false" || val == "off") v = 0;
            else continue;  // keep the default when the value is not a number
        }
        for (const Field& f : kFields)
            if (key == f.key) {
                if (f.i) this->*f.i = clampv(int(v), f.lo, f.hi);
                else this->*f.b = v != 0;
            }
        for (int i = 0; i < 4; ++i)
            if (key == kStyleKeys[i]) style[i] = clampv(int(v), 0, 3);
    }
}

std::string Config::serialize() const {
    std::string s =
        "; Blacktop Combat settings. Everything here can also be changed in game (F7).\n"
        "; Keys are Windows virtual-key codes: 0x76 is F7, 0x77 is F8.\n"
        "; Styles: 0 Southside Flow, 1 Old Guard, 2 Badlands Rage, 3 Crossfire\n[Settings]\n";
    char buf[96];
    for (const Field& f : kFields) {
        bool key = std::strstr(f.key, "Key") != nullptr;
        std::snprintf(buf, sizeof buf, key ? "%s=0x%02X\n" : "%s=%d\n", f.key, f.i ? this->*f.i : int(this->*f.b));
        s += buf;
    }
    for (int i = 0; i < 4; ++i) { std::snprintf(buf, sizeof buf, "%s=%d\n", kStyleKeys[i], style[i]); s += buf; }
    return s;
}

void Config::load() {
    std::string text;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        char buf[2048];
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
    size_t dot = p.find_last_of('.');
    p = (dot == std::string::npos ? p : p.substr(0, dot)) + ".log";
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
