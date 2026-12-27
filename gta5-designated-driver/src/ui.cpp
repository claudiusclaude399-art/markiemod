#include "app.h"
#include <algorithm>
#include <atomic>
#include <cstdio>

namespace ui {
namespace {
std::atomic<bool> keyDown{false}; std::atomic<int> pedals{0}; std::atomic<int> taps{0};
int downAt = 0, padAt = 0, builtAt = 0; bool holdUsed = false, padUsed = false;
bool open = false, settings = false; int row = 0, top = 0;
std::string noteTitle, noteSub; int noteAt = -100000, hintAt = -100000;
float shown = 0;
constexpr int kVisible = 11;

void rect(float x, float y, float w, float h, int r, int g, int b, int a) { N::DRAW_RECT(x + w / 2, y + h / 2, w, h, r, g, b, a, false); }
void text(const std::string& t, float x, float y, float scale, int r, int g, int b, int a, int align = 0, int font = 0, float wrap = 0) {
    N::SET_TEXT_FONT(font);
    N::SET_TEXT_SCALE(1.f, scale);
    N::SET_TEXT_COLOUR(r, g, b, a);
    N::SET_TEXT_DROPSHADOW(1, 0, 0, 0, a / 2);
    if (wrap > 0) N::SET_TEXT_WRAP(x, wrap);
    if (align == 1) N::SET_TEXT_CENTRE(true);
    if (align == 2) { N::SET_TEXT_RIGHT_JUSTIFY(true); N::SET_TEXT_WRAP(0.f, x); }
    N::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
    N::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(t.c_str());
    N::END_TEXT_COMMAND_DISPLAY_TEXT(x, y, 0);
}
void click() { N::PLAY_SOUND_FRONTEND(-1, "NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET", true); }
bool tap(int c) { return N::IS_DISABLED_CONTROL_JUST_PRESSED(2, c) || N::IS_CONTROL_JUST_PRESSED(2, c); }
std::string keyName() {
    int k = cfg.key; char b[16];
    if ((k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z')) return std::string(1, char(k));
    if (k >= 0x70 && k <= 0x87) return "F" + std::to_string(k - 0x6F);
    std::snprintf(b, sizeof b, "key 0x%02X", unsigned(k));
    return b;
}
std::string distance(float m) {
    char b[24];
    if (N::SHOULD_USE_METRIC_MEASUREMENTS()) std::snprintf(b, sizeof b, "%.1f km", double(m / 1000)); else std::snprintf(b, sizeof b, "%.1f mi", double(m / 1609.34f));
    return b;
}

struct Row { std::string label, value, tip; int act; places::Place place; };   // act: 0 place, 1 waypoint, 2 objective, 3 drive around, 4 settings, 5 stop, 10+ setting
std::vector<Row> rows;
const char* const kSpeeding[] = {"Off", "10 mph over", "25 mph over", "Flat out"};
struct Opt { const char* label; const char* tip; bool Config::*flag; };
const Opt kOpts[] = {
    {"Driving style", "Rush drives flat out, cuts through traffic and ignores the rules. It sets the three rows below.", nullptr},
    {"Speeding", "Off keeps to the limit for the road you are on.", nullptr},
    {"Cut in line", "Weaves through traffic and dives for gaps instead of waiting behind people.", &Config::cutIn},
    {"Break traffic rules", "Runs red lights and may use the wrong side of the road.", &Config::breakRules},
    {"Keep going in missions", "Drives on by itself when the mission gives you somewhere new to go.", &Config::keepGoing},
    {"Unstick the car", "If backing up three times doesn't work, puts the car back on the road.", &Config::unstick},
    {"Turn signals", "Signals before turning.", &Config::signals},
    {"Cinematic camera", "Switches to the cinematic camera while it drives.", &Config::cinematic},
    {"Display", "The trip card at the bottom of the screen.", &Config::hud},
};

const char* styleName() { return cfg.speeding == 3 && cfg.cutIn && cfg.breakRules ? "Rush" : !cfg.speeding && !cfg.cutIn && !cfg.breakRules ? "By the book" : "Custom"; }

void build() {
    rows.clear(); builtAt = F.now;
    if (settings) {
        for (int i = 0; i < int(sizeof kOpts / sizeof *kOpts); ++i) rows.push_back({kOpts[i].label, i == 0 ? styleName() : kOpts[i].flag ? (cfg.*kOpts[i].flag ? "On" : "Off") : kSpeeding[cfg.speeding], kOpts[i].tip, 10 + i, {}});
        return;
    }
    if (driver::on() || driver::waiting()) rows.push_back({"Stop driving", "", "Hands the car back to you.", 5, {}});
    Vec3 at; Goal g;
    if (places::waypoint(at)) rows.push_back({"Waypoint", distance((at - F.pos).flat().len()), "The spot you marked on the map.", 1, {}});
    if (places::objective(g)) rows.push_back({"Mission objective", distance((g.pos - F.pos).flat().len()), "Where the mission wants you.", 2, {}});
    size_t second = std::max<size_t>(1, rows.size());   // settings go near the top, but never first
    for (const places::Place& p : places::list()) rows.push_back({p.name, distance(p.dist), p.mission ? "Drives to where this mission starts." : "Drives to the nearest one.", 0, p});
    rows.push_back({"Just drive around", "", "No destination. Good for the scenery.", 3, {}});
    rows.insert(rows.begin() + long(second), {"Driving settings", ">", "Speeding, cutting in, traffic rules and more.", 4, {}});
}

void choose(int dir, bool accept) {
    if (rows.empty()) return;
    Row r = rows[size_t(row)];
    if (r.act >= 10) {
        const Opt& o = kOpts[r.act - 10];
        if (r.act == 10) { bool rush = std::string(styleName()) != "Rush"; cfg.speeding = rush ? 3 : 0; cfg.cutIn = cfg.breakRules = rush; }
        else if (o.flag) cfg.*o.flag = !(cfg.*o.flag); else cfg.speeding = (cfg.speeding + dir + 4) % 4;
        cfg.save(); driver::settingsChanged(); click(); build();
        return;
    }
    if (!accept) return;
    click();
    if (r.act == 4) { settings = true; row = top = 0; build(); return; }
    open = false;
    Goal g;
    switch (r.act) {
        case 0: driver::start(places::choose(r.place)); break;
        case 1: { Vec3 at; if (places::waypoint(at)) { g.kind = Kind::Waypoint; g.pos = at; g.name = "Waypoint"; driver::start(g); } break; }
        case 2: if (places::objective(g)) driver::start(g); break;
        case 3: g.kind = Kind::Cruise; driver::start(g); break;
        default: driver::stop("You're driving."); break;
    }
}

void menu() {
    for (int c : std::initializer_list<int>{C::Phone, C::CharWheel, C::RadioWheel, C::Headlight, 172, 173, 174, 175, 199, 200, 24, 25, 68, 69, 70, 80}) N::DISABLE_CONTROL_ACTION(0, c, true);
    N::DISABLE_CONTROL_ACTION(2, 199, true); N::DISABLE_CONTROL_ACTION(2, 200, true);
    if (F.now - builtAt > 500) build();
    int n = int(rows.size());
    if (tap(C::FeDown)) { row = (row + 1) % n; click(); }
    if (tap(C::FeUp)) { row = (row + n - 1) % n; click(); }
    if (tap(C::FeLeft)) choose(-1, false);
    else if (tap(C::FeAccept)) choose(1, true);
    else if (tap(C::FeRight)) choose(1, false);
    if (!open) return;
    if (tap(C::FeCancel)) { click(); if (settings) { settings = false; row = top = 0; build(); } else { open = false; return; } }
    n = int(rows.size());
    row = clampv(row, 0, n - 1);
    top = clampv(top, std::max(0, row - kVisible + 1), row);

    const float x = 0.018f, w = 0.262f, rh = 0.0325f; float y = 0.045f;
    rect(x, y, w, 0.056f, 15, 18, 22, 240);
    rect(x, y + 0.054f, w, 0.003f, 88, 178, 255, 255);
    text(settings ? "Driving settings" : "Where to?", x + 0.009f, y + 0.009f, 0.56f, 255, 255, 255, 255, 0, 4);
    if (n > kVisible) text(std::to_string(row + 1) + " / " + std::to_string(n), x + w - 0.009f, y + 0.018f, 0.28f, 170, 180, 190, 255, 2);
    y += 0.057f;
    for (int i = top; i < n && i < top + kVisible; ++i, y += rh) {
        bool sel = i == row;
        if (sel) rect(x, y, w, rh, 240, 243, 246, 245); else rect(x, y, w, rh, 15, 18, 22, 205);
        int ink = sel ? 18 : 235;
        text(rows[size_t(i)].label, x + 0.009f, y + 0.0045f, 0.33f, ink, ink, ink, 255);
        const std::string& v = rows[size_t(i)].value;
        text(sel && settings ? "< " + v + " >" : v, x + w - 0.009f, y + 0.0045f, 0.33f, ink, ink, ink, 255, 2);
    }
    rect(x, y, w, 0.050f, 15, 18, 22, 240);
    text(rows[size_t(row)].tip, x + 0.009f, y + 0.005f, 0.27f, 200, 207, 214, 255, 0, 0, x + w - 0.009f);
}

void card() {
    float want = driver::on() || driver::waiting() ? 1.f : 0.f;
    shown += (want - shown) * clampv(F.dt * 8, 0.f, 1.f);
    if (!cfg.hud || shown < 0.03f || want == 0) return;
    driver::Status s = driver::status();
    int a = int(255 * shown);
    const float w = 0.250f, x = 0.5f - w / 2, y = 0.898f, h = 0.058f;
    rect(x, y, w, h, 15, 18, 22, a * 200 / 255);
    rect(x, y, 0.0022f, h, 88, 178, 255, a);
    text(s.title, x + 0.010f, y + 0.005f, 0.36f, 255, 255, 255, a);
    text(s.line, x + 0.010f, y + 0.031f, 0.28f, 205, 212, 220, a);
    if (!driver::waiting()) {
        float unit = N::SHOULD_USE_METRIC_MEASUREMENTS() ? 3.6f : 2.23694f;
        text(std::to_string(int(s.speed * unit + 0.5f)), x + w - 0.008f, y + 0.001f, 0.50f, s.good ? 255 : 255, s.good ? 255 : 176, s.good ? 255 : 64, a, 2, 4);
        if (s.limit > 0) text("limit " + std::to_string(int(s.limit * unit + 0.5f)), x + w - 0.008f, y + 0.034f, 0.25f, 170, 180, 190, a, 2);
    }
    if (F.now - hintAt < 6000) text("Steer, brake or accelerate to take over", 0.5f, y - 0.026f, 0.28f, 255, 255, 255, a, 1);
}
}  // namespace

void reset() { open = settings = false; rows.clear(); row = top = 0; taps = 0; keyDown = false; pedals = 0; downAt = padAt = 0; noteAt = hintAt = -100000; shown = 0; holdUsed = padUsed = false; }
bool menuOpen() { return open; }
void openMenu() { open = true; settings = false; row = top = 0; build(); click(); }
void say(const std::string& title, const std::string& sub) { noteTitle = title; noteSub = sub; noteAt = F.now; }

void key(int vk, bool down) {   // called from the game's window thread
    if (vk == 'W' || vk == 'S') { int bit = vk == 'W' ? 1 : 2; if (down) pedals |= bit; else pedals &= ~bit; }
    if (vk != cfg.key) return;
    if (!down && keyDown) ++taps;
    keyDown = down;
}

bool pedalKeys() { return pedals != 0; }

void press(bool isMenu) {
    if (isMenu) { if (open) open = false; else openMenu(); return; }
    if (open) { open = false; click(); return; }
    bool was = driver::on();
    driver::toggle();
    if (!was && driver::on()) hintAt = F.now;
    click();
}

void poll() {
    // keyboard: tap to start or stop, hold for the menu
    if (keyDown) { if (!downAt) { downAt = F.now; holdUsed = false; } if (!holdUsed && F.now - downAt > 380) { holdUsed = true; press(true); } }
    if (taps.exchange(0)) { if (!holdUsed) press(false); downAt = 0; holdUsed = false; }
    // pad: the same with LB + d-pad right
    if (F.keyboard) { padAt = 0; return; }
    if (N::IS_DISABLED_CONTROL_PRESSED(2, C::FeLB) || N::IS_CONTROL_PRESSED(2, C::FeLB)) {
        N::DISABLE_CONTROL_ACTION(0, C::Headlight, true);
        bool right = N::IS_DISABLED_CONTROL_PRESSED(2, C::FeRight) || N::IS_CONTROL_PRESSED(2, C::FeRight);
        if (right) { if (!padAt) { padAt = F.now; padUsed = false; } if (!padUsed && F.now - padAt > 380) { padUsed = true; press(true); } }
        else if (padAt) { if (!padUsed) press(false); padAt = 0; }
    } else padAt = 0;
}

void draw() {
    if (!cfg.introDone && F.driver) {
        cfg.introDone = true; cfg.save();
        N::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
        std::string t = "Designated Driver: tap " + keyName() + " to be driven to your waypoint or mission. Hold it for more.";
        N::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(t.c_str());
        N::END_TEXT_COMMAND_DISPLAY_HELP(0, false, true, 9000);
    }
    int t = F.now - noteAt;
    if (t >= 0 && t < 2800) {
        int a = int(255 * clampv(std::fmin(float(t) / 150, float(2800 - t) / 400), 0.f, 1.f));
        text(noteTitle, 0.5f, 0.800f, 0.62f, 255, 255, 255, a, 1, 4);
        text(noteSub, 0.5f, 0.842f, 0.33f, 225, 230, 235, a, 1);
    }
    card();
    if (open) menu();
}
}  // namespace ui
