#include "game.h"
#include <atomic>
#include <cstdio>
#include <string>

namespace ui {
namespace {
std::atomic<uint32_t> pressed{0};   // bit 0 menu, bit 1 toggle
bool open = false;
int row = 0;
struct { const char *title = nullptr, *sub = nullptr; double t0 = 0; uint8_t r = 255, g = 255, b = 255; } note;
int tutPage = -1; double tutAt = 0;
float barShown = 0, hudFade = 0;
double strobe = 0;

void rect(float x, float y, float w, float h, int r, int g, int b, int a) { N::DRAW_RECT(x + w / 2, y + h / 2, w, h, r, g, b, a, false); }

void text(const std::string& t, float x, float y, float scale, int r, int g, int b, int a, int align = 0, int font = 4, float wrapAt = 0) {
    N::SET_TEXT_FONT(font);
    N::SET_TEXT_SCALE(1.f, scale);
    N::SET_TEXT_COLOUR(r, g, b, a);
    N::SET_TEXT_DROPSHADOW(1, 0, 0, 0, a / 2);
    if (wrapAt > 0) N::SET_TEXT_WRAP(x, wrapAt);
    if (align == 1) N::SET_TEXT_CENTRE(true);
    if (align == 2) { N::SET_TEXT_RIGHT_JUSTIFY(true); N::SET_TEXT_WRAP(0.f, x); }
    N::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
    N::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(t.c_str());
    N::END_TEXT_COMMAND_DISPLAY_TEXT(x, y, 0);
}

void help(const std::string& t, int ms) {   // long help text, split into pieces the game accepts without cutting an icon in half
    N::BEGIN_TEXT_COMMAND_DISPLAY_HELP("CELL_EMAIL_BCON");
    for (size_t i = 0; i < t.size();) {
        size_t n = std::min<size_t>(90, t.size() - i);
        if (i + n < t.size()) { size_t sp = t.rfind(' ', i + n); if (sp != std::string::npos && sp > i) n = sp + 1 - i; }
        N::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(t.substr(i, n).c_str());
        i += n;
    }
    N::END_TEXT_COMMAND_DISPLAY_HELP(0, false, true, ms);
}

std::string keyName(int vk) {
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x6F);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    char b[16]; std::snprintf(b, sizeof b, "key 0x%02X", vk);
    return b;
}

const char* const kDifficulty[] = {"Easy", "Normal", "Hard", "Brutal"};
const char* const kBlood[] = {"Off", "Normal", "Heavy"};

struct Item { const char* label; const char* tip; bool* flag; int* num; int lo, hi, step; int kind; };   // kind: 0 plain, 1 percent, 2 difficulty, 3 blood, 4 style
Item kItems[] = {
    {"Combat Overhaul", "Master switch. Off restores the original combat immediately.", &cfg.enabled, nullptr, 0, 1, 1, 0},
    {"Melee overhaul", "Styles, strings, reversals, throws and finishers.", &cfg.melee, nullptr, 0, 1, 1, 0},
    {"Gunplay overhaul", "Recoil, wound reactions and suppression.", &cfg.guns, nullptr, 0, 1, 1, 0},
    {"Smarter fighters", "Opponents circle, take turns, dodge and lose their nerve.", &cfg.enemyAi, nullptr, 0, 1, 1, 0},
    {"Smarter fighters in missions", "Can interfere with scripted fights. Leave off if a mission misbehaves.", &cfg.aiMissions, nullptr, 0, 1, 1, 0},
    {"Onlookers", "People gather to film a fight, and run when it turns deadly.", &cfg.crowd, nullptr, 0, 1, 1, 0},
    {"Difficulty", "How hard opponents hit, and how many come at once.", nullptr, &cfg.difficulty, 0, 3, 1, 2},
    {"Franklin fights with", nullptr, nullptr, &cfg.style[0], 0, 3, 1, 4},
    {"Michael fights with", nullptr, nullptr, &cfg.style[1], 0, 3, 1, 4},
    {"Trevor fights with", nullptr, nullptr, &cfg.style[2], 0, 3, 1, 4},
    {"Everyone else uses", nullptr, nullptr, &cfg.style[3], 0, 3, 1, 4},
    {"Slow motion", "Brief slowdowns on reversals, near misses and final blows.", &cfg.slowmo, nullptr, 0, 1, 1, 0},
    {"Finisher camera", "Cuts to a close angle during takedowns.", &cfg.finisherCam, nullptr, 0, 1, 1, 0},
    {"Attack cues", "Marks incoming blows: amber can be reversed, red must be dodged.", &cfg.cues, nullptr, 0, 1, 1, 0},
    {"Fight display", "Meter and opponent bars.", &cfg.hud, nullptr, 0, 1, 1, 0},
    {"Camera shake", "Strength of impacts on the camera.", nullptr, &cfg.shake, 0, 150, 10, 1},
    {"Knockback", "How far heavy blows send people.", nullptr, &cfg.knockback, 0, 200, 10, 1},
    {"Impact volume", "Volume of the added impact sounds.", nullptr, &cfg.volume, 0, 100, 10, 1},
    {"Blood", "Blood from added effects.", nullptr, &cfg.blood, 0, 2, 1, 3},
};
constexpr int kRows = int(sizeof kItems / sizeof *kItems);

std::string value(const Item& i) {
    if (i.flag) return *i.flag ? "On" : "Off";
    switch (i.kind) {
        case 1: return std::to_string(*i.num) + "%";
        case 2: return kDifficulty[*i.num];
        case 3: return kBlood[*i.num];
        case 4: return styleOf(*i.num).name;
        default: return std::to_string(*i.num);
    }
}

void change(Item& i, int dir) {
    if (i.flag == &cfg.enabled) { toggle(); return; }
    if (i.flag) *i.flag = !*i.flag;
    else if (i.kind == 1) *i.num = clampv(*i.num + dir * i.step, i.lo, i.hi);
    else *i.num = (*i.num + dir - i.lo + (i.hi - i.lo + 1)) % (i.hi - i.lo + 1) + i.lo;
    if (i.flag == &cfg.melee && !cfg.melee) melee::release();
    audio::setMaster(cfg.volume / 100.f);
    fx::ui(Snd::PunchLight, i.num == &cfg.volume ? 0.8f : 0.f);
    fx::ui(Snd::UiMove);
    cfg.save();
}

bool tap(int c) { return N::IS_DISABLED_CONTROL_JUST_PRESSED(2, c) || N::IS_CONTROL_JUST_PRESSED(2, c); }

const char* const kTutorial[] = {
    "~INPUT_ATTACK~ strings punches together. ~INPUT_MELEE_ATTACK_HEAVY~ is a heavy blow. Point ~INPUTGROUP_MOVE~ at someone to switch target mid-string.",
    "~INPUT_MELEE_BLOCK~ with a direction dodges. On its own it reads the punch: time it as an amber cue appears to reverse it. Red cues must be dodged.",
    "~INPUT_CONTEXT~ grabs and throws where you point ~INPUTGROUP_MOVE~. Walls, cars and other people all hurt.",
    "When FINISH appears, press ~INPUT_MELEE_ATTACK_HEAVY~. With a full meter, hold it for your style's signature move.",
};
}  // namespace

void reset() { open = false; note = {}; tutPage = -1; barShown = hudFade = 0; pressed = 0; }
void key(int vk) { if (vk == cfg.keyMenu) pressed |= 1; else if (vk == cfg.keyToggle) pressed |= 2; }
bool menuOpen() { return open; }

void banner(const char* title, const char* sub) {
    note.title = title; note.sub = sub; note.t0 = F.real;
    note.r = F.style->r; note.g = F.style->g; note.b = F.style->b;
    if (!cfg.tutorialDone && tutPage < 0) { tutPage = 0; tutAt = F.real + 1200; }
}

void toggle() {
    cfg.enabled = !cfg.enabled;
    if (!cfg.enabled) { shutdownEffects(); anim::release(); }   // hand the memory back as well
    fx::ui(cfg.enabled ? Snd::UiOn : Snd::UiOff);
    note.title = cfg.enabled ? "COMBAT OVERHAUL ON" : "COMBAT OVERHAUL OFF";
    note.sub = cfg.enabled ? "Every fight just changed." : "Original combat restored.";
    note.t0 = F.real; note.r = note.g = note.b = 255;
    cfg.save();
}

void pollKeys() {
    for (int vk : {cfg.keyMenu, cfg.keyToggle})   // F5 to F8 also switch character in the game: keep ours to ourselves
        if (vk >= 0x74 && vk <= 0x77) N::DISABLE_CONTROL_ACTION(0, 166 + vk - 0x74, true);
    uint32_t k = pressed.exchange(0);
    if (k & 2) toggle();
    bool pad = !F.keyboard && N::IS_DISABLED_CONTROL_PRESSED(2, C::FeLB) && tap(C::FeRS);
    if ((k & 1) || pad) {
        if (N::IS_PAUSE_MENU_ACTIVE()) { N::SET_FRONTEND_ACTIVE(false); open = true; }
        else open = !open;
        fx::ui(Snd::UiMove);
    }
}

// A settings row drawn on the pause screen, so the switch sits with the game's own settings.
void pauseStrip() {
    N::SET_SCRIPT_GFX_DRAW_ORDER(7);
    const float x = 0.1605f, y = 0.900f, w = 0.340f, h = 0.034f;
    float mx = N::GET_CONTROL_NORMAL(2, C::CursorX), my = N::GET_CONTROL_NORMAL(2, C::CursorY);
    bool hover = F.keyboard && mx >= x && mx <= x + w && my >= y && my <= y + h;
    if ((hover && tap(C::CursorAccept)) || (!F.keyboard && tap(C::FeRS))) toggle();
    N::SET_SCRIPT_GFX_DRAW_ORDER(7);
    if (hover) rect(x, y, w, h, 240, 240, 240, 235); else rect(x, y, w, h, 0, 0, 0, 190);
    int ink = hover ? 15 : 240;
    text("Combat Overhaul", x + 0.006f, y + 0.0035f, 0.36f, ink, ink, ink, 255, 0, 0);
    N::SET_SCRIPT_GFX_DRAW_ORDER(7);
    std::string v = std::string("< ") + (cfg.enabled ? "On" : "Off") + " >";
    text(v, x + w - 0.006f, y + 0.0035f, 0.36f, ink, ink, ink, 255, 2, 0);
    N::SET_SCRIPT_GFX_DRAW_ORDER(7);
    std::string tip = F.keyboard ? "Click or press " + keyName(cfg.keyToggle) + " to switch.  " + keyName(cfg.keyMenu) + " opens every option."
                                 : "Press the right stick to switch.  LB + right stick opens every option in game.";
    text(tip, x + 0.006f, y + h + 0.003f, 0.26f, 200, 200, 200, 255, 0, 0);
    N::SET_SCRIPT_GFX_DRAW_ORDER(4);
}

void menu() {
    if (note.title) {
        float t = float(F.real - note.t0) / 1000.f, a = clampv(std::fmin(t * 6, (2.6f - t) * 2.5f), 0.f, 1.f);
        if (t > 2.6f) note.title = nullptr;
        else {
            float slide = (1 - clampv(t * 5, 0.f, 1.f)) * 0.012f;
            text(note.title, 0.5f, 0.775f + slide, 0.92f, note.r, note.g, note.b, int(255 * a), 1, 4);
            text(note.sub, 0.5f, 0.832f + slide, 0.36f, 235, 235, 235, int(220 * a), 1, 0);
        }
    }
    if (tutPage >= 0 && F.real > tutAt) {
        if (tutPage < int(sizeof kTutorial / sizeof *kTutorial)) { help(kTutorial[tutPage++], 7000); tutAt = F.real + 7400; }
        else { tutPage = -1; cfg.tutorialDone = true; cfg.save(); }
    }
    if (!open) return;

    for (int c : std::initializer_list<int>{C::Attack, C::Attack2, C::Light, C::Heavy, C::Alternate, C::Block, C::Aim, C::Jump, C::Cover, C::Context, 27, 172, 173, 174, 175, 199, 200, 19, 37})
        N::DISABLE_CONTROL_ACTION(0, c, true);
    N::DISABLE_CONTROL_ACTION(2, 199, true); N::DISABLE_CONTROL_ACTION(2, 200, true);
    if (tap(C::FeDown)) { row = (row + 1) % kRows; fx::ui(Snd::UiMove); }
    if (tap(C::FeUp)) { row = (row + kRows - 1) % kRows; fx::ui(Snd::UiMove); }
    if (tap(C::FeLeft)) change(kItems[row], -1);
    else if (tap(C::FeRight) || tap(C::FeAccept)) change(kItems[row], 1);
    if (tap(C::FeCancel)) { open = false; fx::ui(Snd::UiMove); return; }

    const float x = 0.018f, y = 0.045f, w = 0.262f, rh = 0.0305f;
    const Style& st = *F.style;
    rect(x, y, w, 0.062f, 14, 15, 18, 235);
    rect(x, y + 0.060f, w, 0.003f, st.r, st.g, st.b, 255);
    text("BLACKTOP COMBAT", x + 0.009f, y + 0.003f, 0.50f, 255, 255, 255, 255);
    text(std::string("Now fighting: ") + st.name, x + 0.009f, y + 0.036f, 0.27f, st.r, st.g, st.b, 255, 0, 0);
    float ry = y + 0.063f;
    for (int i = 0; i < kRows; ++i, ry += rh) {
        bool on = i == row, dim = !cfg.enabled && i;
        if (on) rect(x, ry, w, rh, 240, 240, 240, 240); else rect(x, ry, w, rh, 14, 15, 18, i & 1 ? 205 : 190);
        int ink = on ? 18 : dim ? 130 : 235;
        text(kItems[i].label, x + 0.009f, ry + 0.0035f, 0.33f, ink, ink, ink, 255, 0, 0);
        std::string v = value(kItems[i]);
        text(on ? "< " + v + " >" : v, x + w - 0.009f, ry + 0.0035f, 0.33f, ink, ink, ink, 255, 2, 0);
    }
    const char* tip = kItems[row].kind == 4 ? styleOf(*kItems[row].num).tagline : kItems[row].tip;
    rect(x, ry, w, 0.050f, 14, 15, 18, 235);
    text(tip ? tip : "", x + 0.009f, ry + 0.005f, 0.27f, 205, 205, 205, 255, 0, 0, x + w - 0.008f);
}

void hud() {
    if (!cfg.hud && !cfg.cues) return;
    float want = melee::engaged() ? 1.f : melee::adrenaline() >= 100 ? 0.55f : 0.f;
    hudFade += (want - hudFade) * clampv(F.rdt * 7, 0.f, 1.f);
    barShown += (melee::adrenaline() - barShown) * clampv(F.rdt * 9, 0.f, 1.f);
    strobe += F.rdt * 6;
    const Style& st = *F.style;
    if (cfg.hud && hudFade > 0.03f) {
        int a = int(255 * hudFade);
        bool full = melee::adrenaline() >= 100;
        float pulse = full ? 0.75f + 0.25f * std::sin(float(strobe)) : 1.f;
        const float x = 0.0155f, y = 0.782f, w = 0.1405f;
        rect(x, y, w, 0.0075f, 0, 0, 0, a * 150 / 255);
        rect(x, y, w * barShown / 100, 0.0075f, st.r, st.g, st.b, int(a * pulse));
        text(full ? (F.keyboard ? "HOLD Q: SIGNATURE" : "HOLD A: SIGNATURE") : st.name, x, y - 0.026f, 0.30f, 255, 255, 255, a);
        if (melee::rhythm() > 2) text("x" + std::to_string(melee::rhythm()), x + w, y - 0.029f, 0.34f, st.r, st.g, st.b, a, 2);
    }
    for (Fighter& f : roster::list) {
        if (!f.ped || f.deadSeen || !f.hostile || !N::DOES_ENTITY_EXIST(f.ped)) continue;
        bool isTarget = f.ped == melee::target() && melee::engaged();
        bool cue = cfg.cues && f.controlled && (f.st == FS::Windup || (f.st == FS::Strike && !f.run.struck && f.run.phase < 0.3f));
        if (!isTarget && !cue) continue;
        Vec3 h = N::GET_PED_BONE_COORDS(f.ped, B::Head, 0, 0, 0);
        float sx = 0, sy = 0;
        if (!N::GET_SCREEN_COORD_FROM_WORLD_COORD(h.x, h.y, h.z + 0.34f, &sx, &sy)) continue;
        if (isTarget && cfg.hud && !melee::busy()) {
            float hp = clampv(float(N::GET_ENTITY_HEALTH(f.ped) - 100) / std::fmax(1.f, float(N::GET_PED_MAX_HEALTH(f.ped) - 100)), 0.f, 1.f);
            const float w = 0.046f;
            rect(sx - w / 2, sy, w, 0.0055f, 0, 0, 0, 150);
            rect(sx - w / 2, sy, w * hp, 0.0055f, 235, 235, 235, 230);
            rect(sx - w / 2, sy + 0.0068f, w, 0.003f, 0, 0, 0, 150);
            rect(sx - w / 2, sy + 0.0068f, w * clampv(f.poise / f.maxPoise, 0.f, 1.f), 0.003f, 255, 196, 84, 230);
            if (melee::finisherReady()) text(F.keyboard ? "FINISH  Q" : "FINISH  A", sx, sy - 0.036f, 0.42f, st.r, st.g, st.b, 255, 1);
        }
        if (cue) {   // an exclamation mark that swells as the blow leaves
            float g = f.st == FS::Strike ? 1.35f : 1.f;
            int r = f.heavyNext ? 236 : 255, gr = f.heavyNext ? 52 : 190, b = f.heavyNext ? 44 : 60;
            float cy = sy - (isTarget && melee::finisherReady() ? 0.075f : 0.042f);
            rect(sx - 0.0022f * g, cy, 0.0044f * g, 0.019f * g, r, gr, b, 245);
            rect(sx - 0.0022f * g, cy + 0.0225f * g, 0.0044f * g, 0.0058f * g, r, gr, b, 245);
        }
    }
}
}  // namespace ui
