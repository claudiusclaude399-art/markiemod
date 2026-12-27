// A tiny stand-in for the game. It implements every native the plugin calls, checks each call the way
// the real engine would (argument count, live handles, loaded animations, real clip and effect names),
// and plays fights through the actual plugin code.
#include "../src/game.h"
#include "game_tables.gen.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

struct SimPed {
    Vec3 pos; float heading = 0; int hp = 200, maxHp = 200; Vec3 vel;
    bool human = true, hostile = false, mission = false, player = false, flag122 = false, flag188 = false, blocked = false, armedMelee = false, dropped = false;
    int type = 26; Hash weapon = joaat("WEAPON_UNARMED"), model = 0;
    int ragdollUntil = 0, getupUntil = 0;
    std::string dict, clip; float phase = 0, speed = 1, dur = 1; bool playing = false, loop = false, upper = false;
    std::string task; int bone = B::Chest; std::string overlay; int overlayAt = 0, overlayUntil = 0; std::string scenario; float goStop = 2.2f;
    bool dead() const { return hp <= 100; }
    // As in the game: someone whose reactions are blocked, or who has been told to leave, is not "in combat", however angry.
    bool fighting() const { return hostile && !blocked && !dead() && task != "flee" && task != "handsup"; }
};

struct World {
    std::map<int, SimPed> peds; int me = 1, nextId = 2;
    double real = 0, game = 100000; float scale = 1, frame = 1.f / 60;
    std::set<int> down, prev, disabled, allDisabled, charKeys;
    std::map<int, float> axis;
    std::set<std::string> loadedDicts; std::map<std::string, int> asked;
    bool ptfx = false, ptfxNow = false, paused = false, onlineGame = false, cutscene = false, clipset = false, shooting = false, aiming = false, special = false, bulletNear = false, blast = false;
    bool camOn = false; int cams = 0; float camHeading = 0, camPitch = 0; int tcm = -1; bool fp = false; float wallY = 1e9f; bool keyboard = true;
    int probeHit = 0; Vec3 probeEnd; bool actionMode = false; std::set<std::string> post;
    std::map<std::string, int> calls; std::map<std::string, int> clips; std::vector<std::string> errors;
    int maxStrikers = 0; float forceFactor = 0.45f; bool control = true, phone = false; std::vector<float> rates; std::vector<std::string> order; int shocked = 0;
    std::vector<uint64_t> args; uint64_t hash = 0; uint64_t ret[4] = {};
    void err(const std::string& e) { if (errors.size() < 40 && std::find(errors.begin(), errors.end(), e) == errors.end()) errors.push_back(e); }
} W;

double wallMs() { return W.real; }
void audio::openDevice() {}
void audio::closeDevice() {}

static std::map<uint64_t, const NativeSig*>& sigs() { static std::map<uint64_t, const NativeSig*> m; if (m.empty()) for (auto& n : kNatives) m[n.hash] = &n; return m; }
static std::set<std::string>& clipNames() { static std::set<std::string> s; if (s.empty()) for (auto& c : kClips) s.insert(std::string(c.dict) + "/" + c.clip); return s; }

static float fa(int i) { float f; std::memcpy(&f, &W.args[i], 4); return f; }
static int ia(int i) { return int(W.args[i]); }
static std::string sa(int i) { return W.args[i] ? reinterpret_cast<const char*>(W.args[i]) : ""; }
template <class T> static T* pa(int i) { return reinterpret_cast<T*>(W.args[i]); }
static void rf(float f) { std::memset(W.ret, 0, 8); std::memcpy(W.ret, &f, 4); }
static void ri(int v) { W.ret[0] = uint32_t(v); }
static void rv(Vec3 v) { NVec3 n{v.x, 0, v.y, 0, v.z, 0}; std::memcpy(W.ret, &n, sizeof n); }
static int now() { return int(W.game); }

static float clipLen(const std::string& c) { return c.find("takedown") != std::string::npos ? 2.4f : c.find("dodge") != std::string::npos ? 0.8f : c.find("damage") == 0 ? 1.6f : c.find("stealth_kill") != std::string::npos ? 4.f : 1.0f; }
static bool striking(const std::string& c) {
    if (c.rfind("recoil", 0) == 0) return false;
    if (c.rfind("hit_", 0) == 0 || c.rfind("victim", 0) == 0 || c.rfind("melee_damage", 0) == 0) return false;
    return c.find("punch") != std::string::npos || c.find("kick") != std::string::npos || c.find("attack") != std::string::npos || c.find("range") != std::string::npos
        || c.find("shove") != std::string::npos || c.rfind("plyr", 0) == 0;
}
static float bonePhase(float p) { return p < 0.18f ? -0.15f * p / 0.18f : p < 0.36f ? -0.15f + 1.0f * (p - 0.18f) / 0.18f : p < 0.8f ? 0.85f - 0.85f * (p - 0.36f) / 0.44f : 0.f; }

static Vec3 bonePos(const SimPed& p, int bone) {
    Vec3 fwd = headingDir(p.heading), left = leftOf(fwd);
    bool prone = p.ragdollUntil > now() || p.dead();
    auto at = [&](float f, float l, float z) { return p.pos + fwd * f + left * l + Vec3{0, 0, prone ? -0.8f + z * 0.1f : z}; };
    bool kick = p.clip.find("kick") != std::string::npos || p.clip.find("low_attack") != std::string::npos || p.clip.find("ground") != std::string::npos;
    float ext = p.playing && striking(p.clip) ? bonePhase(p.phase) : 0;
    switch (bone) {
        case B::RHand: return at(0.25f + (kick ? 0 : ext * 0.72f), -0.2f, 0.45f);
        case B::LHand: return at(0.25f, 0.2f, 0.45f);
        case B::RElbow: return at(0.12f + (kick ? 0 : ext * 0.4f), -0.25f, 0.35f);
        case B::LElbow: return at(0.12f, 0.25f, 0.35f);
        case B::RFoot: return at(kick ? ext * 1.0f : 0, -0.12f, kick ? -0.9f + std::fmax(0.f, ext) * 0.9f : -0.9f);
        case B::LFoot: return at(0, 0.12f, -0.9f);
        case B::RShin: return at(0, -0.12f, -0.5f);
        case B::LShin: return at(0, 0.12f, -0.5f);
        case B::Head: return at(0.05f, 0, 0.68f);
        case B::Chest: return at(0, 0, 0.35f);
        case B::Belly: return at(0, 0, 0.1f);
        default: return at(0, 0, 0);
    }
}

using Fn = std::function<void()>;
static std::map<std::string, Fn>& table() {
    static std::map<std::string, Fn> t;
    if (!t.empty()) return t;
    auto P = [](int i) -> SimPed& { static SimPed none; auto it = W.peds.find(ia(i)); return it == W.peds.end() ? none : it->second; };
    auto nop = [] {};
    for (const char* n : {"PLAY_PAIN", "PLAY_FACIAL_ANIM", "SET_FACIAL_IDLE_ANIM_OVERRIDE", "CLEAR_FACIAL_IDLE_ANIM_OVERRIDE", "PLAY_PED_AMBIENT_SPEECH_NATIVE", "GIVE_PED_NM_MESSAGE", "CREATE_NM_MESSAGE",
                          "SET_CONTROL_SHAKE", "SHAKE_CAM", "SHAKE_GAMEPLAY_CAM", "SET_CAM_COORD", "SET_CAM_FOV", "POINT_CAM_AT_COORD", "SET_CAM_ACTIVE", "DRAW_LIGHT_WITH_RANGE", "DRAW_RECT", "SET_TEXT_FONT",
                          "SET_TEXT_SCALE", "SET_TEXT_COLOUR", "SET_TEXT_DROPSHADOW", "SET_TEXT_CENTRE", "SET_TEXT_RIGHT_JUSTIFY", "SET_TEXT_WRAP", "BEGIN_TEXT_COMMAND_DISPLAY_TEXT", "END_TEXT_COMMAND_DISPLAY_TEXT",
                          "BEGIN_TEXT_COMMAND_DISPLAY_HELP", "END_TEXT_COMMAND_DISPLAY_HELP", "SET_SCRIPT_GFX_DRAW_ORDER", "SET_PED_RESET_FLAG", "SET_PED_KEEP_TASK", "SET_PED_ACCURACY", "SET_TIMECYCLE_MODIFIER_STRENGTH",
                          "REPORT_CRIME", "TASK_LOOK_AT_ENTITY", "TASK_CLEAR_LOOK_AT", "SET_PED_MOVEMENT_CLIPSET", "REMOVE_ANIM_DICT", "REQUEST_CLIP_SET"}) t[n] = nop;
    t["REQUEST_CLIP_SET"] = [] { W.clipset = true; };
    t["HAS_CLIP_SET_LOADED"] = [] { ri(W.clipset); };
    t["DOES_ENTITY_EXIST"] = [] { ri(W.peds.count(ia(0)) != 0); };
    t["IS_ENTITY_DEAD"] = [P] { ri(P(0).dead()); };
    t["IS_ENTITY_A_PED"] = [] { ri(W.peds.count(ia(0)) != 0); };
    t["IS_PED_HUMAN"] = [P] { ri(P(0).human); };
    t["IS_PED_MALE"] = [] { ri(1); };
    for (const char* n : {"IS_PED_IN_ANY_VEHICLE", "IS_PED_SWIMMING", "IS_PED_CLIMBING", "IS_PED_FALLING", "IS_PED_IN_COVER", "IS_PED_CUFFED", "IS_PED_FLEEING", "IS_PED_PRONE", "IS_PED_GROUP_MEMBER", "IS_PLAYER_SWITCH_IN_PROGRESS",
                          "IS_PLAYER_BEING_ARRESTED", "IS_SCREEN_FADED_OUT", "GET_PED_STEALTH_MOVEMENT", "GET_PLAYER_GROUP", "IS_PED_SPRINTING"}) t[n] = [] { ri(0); };
    t["GET_PLAYER_TARGET_ENTITY"] = [] { ri(0); };
    t["IS_PED_RAGDOLL"] = [P] { ri(P(0).ragdollUntil > now()); };
    t["IS_PED_GETTING_UP"] = [P] { ri(P(0).ragdollUntil <= now() && P(0).getupUntil > now()); };
    t["CAN_PED_RAGDOLL"] = [] { ri(1); };
    t["SET_PED_TO_RAGDOLL"] = [P] { auto& p = P(0); p.ragdollUntil = now() + ia(1); p.getupUntil = p.ragdollUntil + 900; p.playing = false; p.task = "ragdoll"; };
    t["APPLY_FORCE_TO_ENTITY"] = [P] { Vec3 f{fa(2), fa(3), 0}; if (f.len() > 90) W.err("force too large"); P(0).vel = f * W.forceFactor; if (ia(8) > 20) W.err("bad ragdoll component"); };
    t["APPLY_DAMAGE_TO_PED"] = [P] { auto& p = P(0); p.hp -= std::max(0, ia(1)); if (!p.player && !p.blocked && ia(3) == W.me && p.type == 8) p.hostile = true; };
    t["GET_ENTITY_HEALTH"] = [P] { ri(P(0).hp); };
    t["SET_ENTITY_HEALTH"] = [P] { P(0).hp = ia(1); };
    t["GET_PED_MAX_HEALTH"] = [P] { ri(P(0).maxHp); };
    t["GET_ENTITY_COORDS"] = [P] { rv(P(0).pos); };
    t["SET_ENTITY_COORDS_NO_OFFSET"] = [P] { auto& p = P(0); Vec3 n{fa(1), fa(2), fa(3)}; if ((n - p.pos).len() > 0.45f) W.err("visible teleport of " + std::to_string((n - p.pos).len()) + " m"); p.pos = n; };
    t["GET_ENTITY_HEADING"] = [P] { rf(wrapDeg(P(0).heading) < 0 ? wrapDeg(P(0).heading) + 360 : wrapDeg(P(0).heading)); };
    t["SET_ENTITY_HEADING"] = [P] { P(0).heading = fa(1); };
    t["GET_ENTITY_SPEED"] = [P] { rf(P(0).vel.len()); };
    t["SET_ENTITY_VELOCITY"] = [P] { P(0).vel = {fa(1), fa(2), fa(3)}; };
    t["CLEAR_PED_TASKS"] = [P] { auto& p = P(0); p.playing = false; p.task = ""; p.scenario = ""; if (p.blocked == false && p.hostile) p.task = ""; };
    t["TASK_TURN_PED_TO_FACE_ENTITY"] = [P] { auto& p = P(0); p.task = "turn"; p.playing = false; p.heading = dirHeading(P(1).pos - p.pos); };
    t["TASK_WANDER_STANDARD"] = [P] { P(0).task = "wander"; };
    t["TASK_START_SCENARIO_IN_PLACE"] = [P] { if (sa(1) != "WORLD_HUMAN_MOBILE_FILM_SHOCKING") W.err("unknown scenario " + sa(1)); P(0).scenario = sa(1); P(0).task = "scenario"; };
    t["IS_PED_USING_ANY_SCENARIO"] = [P] { ri(!P(0).scenario.empty()); };
    t["IS_PLAYER_CONTROL_ON"] = [] { ri(W.control); };
    t["IS_PED_RUNNING_MOBILE_PHONE_TASK"] = [] { ri(W.phone); };
    t["GET_ENTITY_CAN_BE_DAMAGED"] = [] { ri(1); };
    t["GET_ENTITY_VELOCITY"] = [P] { rv(P(0).vel); };
    t["GET_ENTITY_MODEL"] = [P] { ri(int(P(0).model)); };
    t["GET_PED_BONE_COORDS"] = [P] { rv(bonePos(P(0), ia(1))); };
    t["GET_PED_TYPE"] = [P] { ri(P(0).type); };
    t["IS_ENTITY_A_MISSION_ENTITY"] = [P] { ri(P(0).mission); };
    t["IS_PED_IN_COMBAT"] = [P] { ri(P(0).fighting()); };
    t["GET_RELATIONSHIP_BETWEEN_PEDS"] = [P] { ri(P(0).hostile ? 5 : 255); };
    t["GET_PED_NEARBY_PEDS"] = [] { int64_t* a = pa<int64_t>(1); int n = 0; for (auto& [id, p] : W.peds) if (id != W.me && n < a[0]) a[++n] = id; ri(n); };
    t["DOES_ANIM_DICT_EXIST"] = [] { ri(1); };
    t["REQUEST_ANIM_DICT"] = [] { if (++W.asked[sa(0)] > 2) W.loadedDicts.insert(sa(0)); };
    t["HAS_ANIM_DICT_LOADED"] = [] { ri(W.loadedDicts.count(sa(0)) != 0); };
    t["GET_ANIM_DURATION"] = [] { rf(W.loadedDicts.count(sa(0)) && clipNames().count(sa(0) + "/" + sa(1)) ? clipLen(sa(1)) : 0); };
    t["GET_ANIM_INITIAL_OFFSET_POSITION"] = [] { rv({}); };
    t["TASK_PLAY_ANIM"] = [P] {
        std::string key = sa(1) + "/" + sa(2);
        if (!W.loadedDicts.count(sa(1))) W.err("played before loading: " + key);
        if (!clipNames().count(key)) W.err("no such clip: " + key);
        auto& p = P(0);
        if (ia(0) == W.me) ++W.clips[sa(2)];
        if (p.ragdollUntil > now() || p.dead()) return;
        bool upper = ia(6) & 32;
        if (upper) { p.overlay = key; p.overlayAt = now(); p.overlayUntil = now() + int(clipLen(sa(2)) * 1000); return; }
        else if (p.overlayUntil > now() && !p.overlay.empty() && striking(sa(2))) W.err("an upper-body layer (" + p.overlay + ") is still playing over " + key);
        if (ia(0) == W.me && !upper) W.order.push_back(sa(2));
        p.dict = sa(1); p.clip = sa(2); p.phase = fa(7); p.speed = 1; p.dur = clipLen(p.clip); p.playing = true; p.loop = ia(6) & 1; p.upper = upper;
        if (!upper) p.task = "anim";
    };
    t["IS_ENTITY_PLAYING_ANIM"] = [P] { auto& p = P(0); ri((p.overlay == sa(1) + "/" + sa(2) && p.overlayUntil > now()) || (p.playing && p.dict == sa(1) && p.clip == sa(2))); };
    t["GET_ENTITY_ANIM_CURRENT_TIME"] = [P] { auto& p = P(0); rf(p.overlay == sa(1) + "/" + sa(2) ? clampv(float(now() - p.overlayAt) / float(p.overlayUntil - p.overlayAt), 0.f, 1.f) : p.phase); };
    t["SET_ENTITY_ANIM_SPEED"] = [P] { P(0).speed = fa(3); if (fa(3) > 2.5f) W.err("animation far too fast"); if (ia(0) == W.me) W.rates.push_back(fa(3)); };
    t["STOP_ANIM_TASK"] = [P] { auto& p = P(0); if (p.overlay == sa(1) + "/" + sa(2)) p.overlay.clear(); if (p.dict == sa(1) && p.clip == sa(2)) p.playing = false; };
    t["TASK_GO_TO_ENTITY"] = [P] { P(0).goStop = fa(3); P(0).task = "goto"; P(0).playing = false; };
    t["TASK_COMBAT_PED"] = [P] { P(0).task = "combat"; };
    t["TASK_HANDS_UP"] = [P] { P(0).task = "handsup"; P(0).hostile = false; };
    t["TASK_SMART_FLEE_PED"] = [P] { P(0).task = "flee"; P(0).hostile = false; };
    t["SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"] = [P] { P(0).blocked = ia(1); };
    t["SET_PED_CONFIG_FLAG"] = [P] { if (ia(1) == 122) P(0).flag122 = ia(2); if (ia(1) == 188) P(0).flag188 = ia(2); };
    t["GET_CURRENT_PED_WEAPON"] = [P] { *pa<Hash>(1) = P(0).weapon; ri(1); };
    t["GET_WEAPONTYPE_GROUP"] = [] { Hash w = Hash(W.args[0]); ri(int(w == joaat("WEAPON_PISTOL") ? joaat("GROUP_PISTOL") : w == joaat("WEAPON_PUMPSHOTGUN") ? joaat("GROUP_SHOTGUN") : w == joaat("WEAPON_UNARMED") ? joaat("GROUP_UNARMED") : joaat("GROUP_MELEE"))); };
    t["IS_PED_ARMED"] = [P] { ri(P(0).weapon != joaat("WEAPON_UNARMED")); };
    t["SET_PED_DROPS_WEAPON"] = [P] { P(0).weapon = joaat("WEAPON_UNARMED"); P(0).dropped = true; };
    t["APPLY_PED_DAMAGE_PACK"] = nop;
    t["HAS_ENTITY_CLEAR_LOS_TO_ENTITY"] = [] { ri(1); };
    t["HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY"] = [] { ri(1); };
    t["GET_PED_LAST_DAMAGE_BONE"] = [P] { *pa<int>(1) = P(0).bone; ri(1); };
    t["START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"] = [] { float y0 = fa(1), y1 = fa(4); W.probeHit = (y0 < W.wallY) != (y1 < W.wallY); W.probeEnd = {fa(0), W.wallY, fa(2)}; ri(7); };
    t["GET_SHAPE_TEST_RESULT"] = [] { *pa<int>(1) = W.probeHit; *pa<NVec3>(2) = {W.probeEnd.x, 0, W.probeEnd.y, 0, W.probeEnd.z, 0}; ri(2); };
    t["PLAYER_ID"] = [] { ri(0); };
    t["PLAYER_PED_ID"] = [] { ri(W.me); };
    t["IS_PLAYER_PLAYING"] = [] { ri(1); };
    t["IS_PLAYER_FREE_AIMING"] = [] { ri(W.aiming); };
    t["GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"] = [] { *pa<int>(1) = W.nextId - 1; ri(W.aiming && W.peds.count(W.nextId - 1)); };
    t["IS_PED_SHOOTING"] = [] { ri(W.shooting); };
    t["GET_PED_LAST_WEAPON_IMPACT_COORD"] = [] { *pa<NVec3>(1) = {5, 0, 5, 0, 1, 0}; ri(1); };
    t["IS_SPECIAL_ABILITY_ACTIVE"] = [] { ri(W.special); };
    t["GET_WANTED_LEVEL_THRESHOLD"] = [] { ri(100); };
    t["GET_GAME_TIMER"] = [] { ri(now()); };
    t["GET_FRAME_TIME"] = [] { rf(W.paused ? 0 : W.frame * W.scale); };
    t["SET_TIME_SCALE"] = [] { W.scale = fa(0); if (W.scale <= 0.05f || W.scale > 1) W.err("bad time scale"); };
    t["NETWORK_IS_GAME_IN_PROGRESS"] = [] { ri(W.onlineGame); };
    t["IS_PAUSE_MENU_ACTIVE"] = [] { ri(W.paused); };
    t["SET_FRONTEND_ACTIVE"] = [] { W.paused = ia(0); };
    t["IS_CUTSCENE_ACTIVE"] = [] { ri(W.cutscene); };
    t["GET_FOLLOW_PED_CAM_VIEW_MODE"] = [] { ri(W.fp ? 4 : 1); };
    t["IS_USING_KEYBOARD_AND_MOUSE"] = [] { ri(W.keyboard); };
    t["GET_GAMEPLAY_CAM_ROT"] = t["GET_FINAL_RENDERED_CAM_ROT"] = [] { rv({0, 0, W.camHeading}); };
    t["GET_GAMEPLAY_CAM_COORD"] = t["GET_FINAL_RENDERED_CAM_COORD"] = [] { rv(W.peds[W.me].pos - headingDir(W.camHeading) * 3 + Vec3{0, 0, 1}); };
    t["GET_GAMEPLAY_CAM_RELATIVE_PITCH"] = [] { rf(W.camPitch); };
    t["SET_GAMEPLAY_CAM_RELATIVE_PITCH"] = [] { W.camPitch = fa(0); };
    t["GET_GAMEPLAY_CAM_RELATIVE_HEADING"] = [] { rf(0); };
    t["SET_GAMEPLAY_CAM_RELATIVE_HEADING"] = nop;
    t["IS_GAMEPLAY_CAM_RENDERING"] = [] { ri(!W.camOn); };
    t["CREATE_CAM_WITH_PARAMS"] = [] { ++W.cams; ri(500); };
    t["DESTROY_CAM"] = [] { --W.cams; };
    t["RENDER_SCRIPT_CAMS"] = [] { W.camOn = ia(0); };
    t["HAS_NAMED_PTFX_ASSET_LOADED"] = [] { ri(W.ptfx); };
    t["REQUEST_NAMED_PTFX_ASSET"] = [] { W.ptfx = true; };
    t["USE_PARTICLE_FX_ASSET"] = [] { W.ptfxNow = true; };
    t["START_PARTICLE_FX_NON_LOOPED_AT_COORD"] = [] {
        static std::set<std::string> fx(std::begin(kCoreFx), std::end(kCoreFx));
        if (!W.ptfxNow) W.err("particle without an asset selected");
        if (!fx.count(sa(0))) W.err("no such particle: " + sa(0));
        W.ptfxNow = false; ri(1);
    };
    t["ANIMPOSTFX_PLAY"] = [] { W.post.insert(sa(0)); };
    t["ANIMPOSTFX_STOP"] = [] { W.post.erase(sa(0)); };
    t["GET_TIMECYCLE_MODIFIER_INDEX"] = [] { ri(W.tcm); };
    t["SET_TIMECYCLE_MODIFIER"] = [] { W.tcm = 9; };
    t["CLEAR_TIMECYCLE_MODIFIER"] = [] { W.tcm = -1; };
    t["IS_BULLET_IN_AREA"] = [] { ri(W.bulletNear); };
    t["HAS_BULLET_IMPACTED_IN_AREA"] = [] { ri(W.bulletNear); };
    t["IS_EXPLOSION_IN_SPHERE"] = [] { ri(W.blast); };
    t["DISABLE_CONTROL_ACTION"] = [] { if (ia(1) >= 166 && ia(1) <= 169) W.charKeys.insert(ia(1)); else if (ia(0) == 0) W.disabled.insert(ia(1)); };
    t["IS_CONTROL_JUST_PRESSED"] = [] { int c = ia(1); ri(!W.disabled.count(c) && W.down.count(c) && !W.prev.count(c)); };
    t["IS_DISABLED_CONTROL_JUST_PRESSED"] = [] { int c = ia(1); ri((W.disabled.count(c) || ia(0) == 2) && W.down.count(c) && !W.prev.count(c)); };
    t["IS_CONTROL_PRESSED"] = [] { ri(W.down.count(ia(1)) != 0); };
    t["IS_DISABLED_CONTROL_PRESSED"] = t["IS_CONTROL_PRESSED"];
    t["GET_CONTROL_NORMAL"] = [] { auto it = W.axis.find(ia(1)); rf(it == W.axis.end() ? 0.f : it->second); };
    t["SET_PED_USING_ACTION_MODE"] = [] { W.actionMode = ia(1); };
    t["ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME"] = [] { std::string s = sa(0); if (s.size() > 99) W.err("text over 99 characters: " + s); if (std::count(s.begin(), s.end(), '~') % 2) W.err("cut an icon in half: " + s); };
    t["GET_SCREEN_COORD_FROM_WORLD_COORD"] = [] { *pa<float>(3) = 0.5f; *pa<float>(4) = 0.4f; ri(1); };
    return t;
}

namespace bridge {
void init(uint64_t h) { W.hash = h; W.args.clear(); }
void push(uint64_t v) { W.args.push_back(v); }
uint64_t* call() {
    std::memset(W.ret, 0, sizeof W.ret);
    auto it = sigs().find(W.hash);
    if (it == sigs().end()) { W.err("unknown native"); return W.ret; }
    const NativeSig& s = *it->second;
    ++W.calls[s.name];
    std::string n = s.name;
    if (W.args.size() != std::strlen(s.args)) W.err("wrong argument count: " + n);
    for (size_t i = 0; i < W.args.size(); ++i) {
        if (s.args[i] == 'f') { float f = fa(int(i)); if (!std::isfinite(f)) W.err("not a number passed to " + n); }
        if (s.args[i] == 'e' && n != "DOES_ENTITY_EXIST" && n != "IS_ENTITY_A_PED" && !(n == "SET_ENTITY_HEALTH" && i == 2) && !W.peds.count(ia(int(i)))) W.err("dead handle " + std::to_string(ia(int(i))) + " passed to " + n);
        if (s.args[i] == 's' && !W.args[i] && n != "SET_PED_USING_ACTION_MODE" && n != "SET_FACIAL_IDLE_ANIM_OVERRIDE") W.err("null text passed to " + n);
    }
    auto f = table().find(n);
    if (f == table().end()) W.err("simulator has no " + n); else f->second();
    return W.ret;
}
}

// ---- driving the simulation
static void step() {
    W.disabled.clear();
    tick();
    int strikers = 0;
    for (Fighter& f : roster::list) if (f.ped && f.controlled && (f.st == FS::Windup || f.st == FS::Strike)) ++strikers;
    W.maxStrikers = std::max(W.maxStrikers, strikers);
    W.allDisabled.insert(W.disabled.begin(), W.disabled.end());
    W.prev = W.down; W.shooting = false;
    W.real += W.frame * 1000;
    if (W.paused) return;
    float dt = W.frame * W.scale; W.game += dt * 1000;
    for (auto& [id, p] : W.peds) {
        if (p.playing) { p.phase += dt * p.speed / p.dur; if (p.phase >= 1) { if (p.loop) p.phase -= 1; else { p.playing = false; p.phase = 1; if (p.task == "anim") p.task = ""; } } }
        if (p.ragdollUntil > now() || p.dead()) { p.pos = p.pos + p.vel * dt; p.vel = p.vel * (1 - 2.5f * dt); if (p.ragdollUntil <= now()) p.vel = {}; }
        if (p.task == "goto") { Vec3 d = (W.peds[W.me].pos - p.pos).flat(); if (d.len() > p.goStop) { p.pos = p.pos + d.norm() * (3.f * dt); p.heading = dirHeading(d); } }
    }
}
static void run(int ms) { for (double end = W.real + ms; W.real < end;) step(); }
static void tapKey(int c, int ms = 50) { W.down.insert(c); run(ms); W.down.erase(c); step(); }
static int spawn(Vec3 at, bool hostile = true, int type = 26) { int id = W.nextId++; SimPed p; p.pos = at; p.hostile = hostile; p.type = type; p.heading = dirHeading(W.peds[W.me].pos - at); W.peds[id] = p; return id; }

static const char* kModels[] = {"player_one", "player_zero", "player_two", "mp_m_freemode_01"};
static void fresh(int who = 0, int difficulty = 1) {
    auto errs = W.errors; auto calls = W.calls;
    W = World{}; W.errors = errs; W.calls = calls;
    SimPed me; me.player = true; me.model = joaat(kModels[who]); me.maxHp = me.hp = 200; W.peds[1] = me;
    cfg = Config{}; cfg.difficulty = difficulty; cfg.tutorialDone = true;
    resetAll();
    run(700);   // let animations stream in
}

static int fails = 0, checks = 0;
static void check(bool ok, const std::string& what) { ++checks; if (!ok) { ++fails; std::printf("  FAIL  %s\n", what.c_str()); } }
static int hp(int id) { return W.peds.count(id) ? W.peds[id].hp : 0; }
static bool cleanWorld() {
    if (W.scale != 1.f || W.camOn || W.cams || W.tcm != -1 || !W.post.empty() || W.actionMode) return false;
    for (auto& [id, p] : W.peds) if (!p.dead() && (p.flag122 || p.flag188 || p.blocked)) return false;
    return true;
}

int main() {
    Config::path = "build/sim.ini";
    std::remove(Config::path.c_str());

    std::puts("settings");
    { Config a; a.difficulty = 3; a.style[2] = 1; a.enabled = false; a.volume = 35; Config b; b.parse(a.serialize());
      check(b.difficulty == 3 && b.style[2] == 1 && !b.enabled && b.volume == 35 && b.keyMenu == 0x76, "settings survive a round trip");
      Config c; c.parse("Difficulty=99\nEnabled=banana\n=\nCameraShake = 50 ; note\n[x"); check(c.difficulty == 3 && c.enabled && c.shake == 50, "bad settings are clamped or ignored"); }

    std::puts("every move, takedown and routine uses clips the game has");
    { int n = 0; auto has = [&](const Clip& c, const char* who) { ++n; check(!c || clipNames().count(std::string(c.dict) + "/" + c.name), std::string(who) + " uses missing clip " + (c ? c.name : "")); };
      auto set = [&](const MoveSet& m, const char* who) {
          for (auto* sp : {&m.chain, &m.alt, &m.heavy, &m.ground}) for (const Move& x : *sp) { has(x.clip, who); has(x.hit, who); }
          for (const Move* x : {&m.gap, &m.runner}) { has(x->clip, who); has(x->hit, who); }
          for (auto* sp : {&m.front, &m.rear}) for (const Takedown& x : *sp) { has(x.atk, who); has(x.vic, who); }
          for (const Clip& c : {m.turn.left, m.turn.right, m.turn.back}) has(c, who);
          for (const Routine& r : m.routines) { check(r.n >= 3 && r.n <= 5, "routine length"); for (int i = 0; i < r.n; ++i) { has(r.beat[i].atk, who); has(r.beat[i].vic, who); check(r.beat[i].atk.name && r.beat[i].vic.name, "routine beat is complete"); } check(r.beat[r.n - 1].weight == Weight::Launch, "routines end big"); }
      };
      for (int i = 0; i < 4; ++i) { set(styleOf(i).set, styleOf(i).name); has(styleOf(i).intro, "intro"); has(styleOf(i).victory, "victory"); check(styleOf(i).set.routines.n >= 2 && styleOf(i).set.alt.n >= 3, "style has routines and a second string"); }
      for (WeaponKind k : {WeaponKind::Large, WeaponKind::Small, WeaponKind::Blade}) set(*weaponSet(k), "weapon");
      std::printf("  %d clip references\n", n); }

    std::puts("sound");
    audio::build();
    for (int s = 0; s < int(Snd::Count); ++s) {
        check(audio::variants(Snd(s)) > 0, "sound bank present");
        for (int v = 0; v < audio::variants(Snd(s)); ++v) { float m = 0; bool ok = true; for (float x : audio::sample(Snd(s), v)) { ok &= std::isfinite(x); m = std::fmax(m, std::fabs(x)); } check(ok && m > 0.05f && m <= 1.01f, "sound " + std::to_string(s) + " peak " + std::to_string(m)); }
    }

    std::puts("nobody around: the game keeps its controls");
    fresh(); tapKey(C::Attack); check(W.allDisabled.empty() && W.clips.empty(), "input left alone with no target");

    std::puts("each style lands its string and wins");
    std::set<std::string> used[4];
    for (int who = 0; who < 4; ++who) {
        fresh(who, 0);
        int e = spawn({0, 1.6f, 0}); run(300);
        int start = hp(e), presses = 0;
        for (; presses < 60 && !W.peds[e].dead(); ++presses) { tapKey(presses % 5 == 4 ? C::Heavy : C::Attack); run(260); }
        for (auto& c : W.clips) used[who].insert(c.first);
        check(F.who == who, "character recognised"); check(W.peds[e].dead(), styleOf(who).name + std::string(" wins a one on one"));
        check(presses > 3, "fight is not over instantly"); check(start == 200, "enemy starts healthy");
        check(W.clips.size() >= 4, "varied animations");
        std::printf("  %-15s won in %2d presses using %zu clips, %d hp left\n", styleOf(who).name, presses, W.clips.size(), hp(1));
        run(3000); check(cleanWorld() || melee::engaged() == false, "effects settle after a win"); check(W.scale == 1.f && !W.camOn, "time and camera return to normal");
    }
    for (int a = 0; a < 4; ++a) for (int b = a + 1; b < 4; ++b) { std::vector<std::string> own; std::set_difference(used[a].begin(), used[a].end(), used[b].begin(), used[b].end(), std::back_inserter(own)); check(own.size() >= 2, "styles look different"); }

    std::puts("finishers");
    for (int who = 0; who < 4; ++who) {
        std::set<std::string> seen; int routines = 0, done = 0, cams = 0, clean = 0; double longest = 0; const int n = 16;
        for (int k = 0; k < n; ++k) {
            rng.s = 700 + who * 41 + k * 7; fresh(who); int e = spawn({0, 1.2f, 0}); run(300); W.peds[e].hp = 118; W.order.clear();
            bool cam = false, slow = false, started = false;
            for (int i = 0; i < 40 && !started; ++i) { W.peds[1].hp = 200; W.down.insert(C::Heavy); step(); step(); W.down.erase(C::Heavy); for (int q = 0; q < 12 && !started; ++q) { step(); started = melee::busy(); } if (W.peds[e].dead()) break; }
            if (!started) { --routines; continue; }
            double t0 = W.real; while (melee::busy() && W.real - t0 < 12000) { step(); cam |= W.camOn; slow |= W.scale < 0.5f; }
            longest = std::fmax(longest, W.real - t0); seen.insert(W.order.begin(), W.order.end());
            routines += !std::any_of(W.order.begin(), W.order.end(), [](const std::string& c) { return c.find("takedown") != std::string::npos; }); done += W.peds[e].dead(); cams += cam && slow; run(2500); clean += !W.camOn && !W.cams && W.scale == 1.f;
        }
        std::printf("  %-15s %d of %d finished, %d as routines, %zu clips used, longest %.1f s\n", styleOf(who).name, done, n, routines, seen.size(), longest / 1000);
        check(done >= n - 2, "finishers end the fight"); check(cams >= done - 1, "finishers use the camera and slow motion"); check(clean >= done, "finishers clean up"); check(seen.size() >= 8, "finishers vary"); check(longest < 8000, "finishers do not drag");
    }

    std::puts("dodging, reversing, absorbing");
    int dodged = 0, parried = 0, absorbed = 0, taken = 0, tries[4] = {}, reds = 0, redParried = 0, guardBroken = 0, oldGuard = 0;   // stand still, dodge, block, absorb
    for (int who : {0, 1, 2, 3}) for (int round = 0; round < 45; ++round) {
        rng.s = 1000 + who * 77 + round * 13; fresh(who, 1); int e = spawn({0, 1.7f, 0}, true, 8);
        Fighter* f = nullptr;
        for (int i = 0; i < 900; ++i) { step(); f = roster::find(e); if (f && f->st == FS::Strike) break; }
        if (!f || f->st != FS::Strike) continue;
        int act = round % 3 == 2 && who == 2 ? 3 : round % 3, before = hp(e), mine = hp(1);
        bool red = f->mv.flags & MF_UNBLOCKABLE;
        ++tries[act];
        if (act == 1) W.axis[C::MoveLR] = 1;
        if (act) W.down.insert(C::Block);
        step(); W.down.clear(); if (act == 2) { for (int i = 0; i < 90 && hp(e) == before; ++i) step(); if (who == 1 && hp(e) < before && !red) { run(250); guardBroken += roster::find(e)->st == FS::Broken; ++oldGuard; } } else run(900);
        W.axis.clear();
        if (act == 0) taken += hp(1) < mine;
        if (act == 1) dodged += hp(1) == mine;
        if (act == 2) { bool r = hp(e) < before && hp(1) == mine; if (red) { ++reds; redParried += r; --tries[2]; } else parried += r; }
        if (act == 3) absorbed += hp(1) < mine && W.peds[1].ragdollUntil == 0 && hp(e) < before;
    }
    std::printf("  standing still: hit %d of %d.  dodging: clean %d of %d.  blocking: reversed %d of %d amber, %d of %d red.  Trevor absorbs and answers: %d of %d\n",
                taken, tries[0], dodged, tries[1], parried, tries[2], redParried, reds, absorbed, tries[3]);
    check(taken * 10 >= tries[0] * 9 && tries[0] > 50, "standing still gets you hit"); check(dodged * 10 >= tries[1] * 9, "well timed dodges avoid damage");
    check(parried * 10 >= tries[2] * 9 && tries[2] > 20, "blocking on the cue reverses the attack"); check(oldGuard > 0 && guardBroken * 10 >= oldGuard * 6, "Old Guard reversals open up a finisher (" + std::to_string(guardBroken) + "/" + std::to_string(oldGuard) + ")"); check(redParried == 0, "red attacks cannot be reversed"); check(absorbed * 10 >= tries[3] * 8, "Badlands Rage absorbs and answers");

    std::puts("animation feel");
    { fresh(0); W.peds[1].hp = 200; int e = spawn({0, 1.0f, 0}); cfg.enemyAi = false; W.peds[e].hp = W.peds[e].maxHp = 5000; run(300); W.rates.clear(); W.order.clear();
      for (int i = 0; i < 40; ++i) { tapKey(C::Attack); run(120); }
      float lo = 9, hi = 0, stop = 9; for (float r : W.rates) { hi = std::fmax(hi, r); stop = std::fmin(stop, r); if (r > 0.1f) lo = std::fmin(lo, r); }
      std::set<std::string> kinds(W.order.begin(), W.order.end()); int repeats = 0; for (size_t i = 1; i < W.order.size(); ++i) repeats += W.order[i] == W.order[i - 1];
      std::printf("  playback runs from %.2fx (coil and drag) to %.2fx (whip), freezes at %.2fx; %zu different strikes in %zu, %d straight repeats\n", lo, hi, stop, kinds.size(), W.order.size(), repeats);
      check(hi > lo * 1.8f && stop < 0.05f, "blows load, whip and stop on contact"); check(kinds.size() >= 7, "strings vary"); check(repeats <= int(W.order.size()) / 10, "no copy-paste punches"); check(contactPhase("short_0_punch") != 0.30f, "contact timing is learned from real hits"); }
    { fresh(1); int e = spawn({0, 1.0f, 0}); cfg.enemyAi = false; W.peds[e].hp = W.peds[e].maxHp = 5000; run(300); float y = W.peds[e].pos.y; for (int i = 0; i < 6; ++i) { tapKey(C::Attack); run(260); } check(W.peds[e].pos.y > y + 0.3f, "hits drive people back"); }
    for (float phys : {0.10f, 2.5f, 0.45f}) { fresh(1); W.forceFactor = phys; float v = 0; for (int i = 0; i < 14; ++i) { int e = spawn({0, 1.4f, 0}); W.peds[e].ragdollUntil = 0; run(50); knockdown(e, {0, 1, 0}, 13, RC::Chest, 900, false); step(); v = W.peds[e].vel.len(); run(200); W.peds.erase(e); } std::printf("  launch speed settles at %.1f m/s when the engine answers %.2fx\n", v, phys / 0.45f); check(v > 2.5f && v < 7.5f, "knockback tunes itself to the physics"); }

    std::puts("throws and walls");
    fresh(1); W.wallY = 2.5f; { int e = spawn({0, 1.2f, 0}); run(300); int before = W.calls["APPLY_DAMAGE_TO_PED"]; tapKey(C::Context); run(1600);
      check(W.peds[e].hp < 200 && W.calls["APPLY_DAMAGE_TO_PED"] - before >= 2, "throwing someone at a wall hurts twice"); }
    fresh(1); { W.axis[C::MoveLR] = 1; int e = spawn({0, 1.2f, 0}); run(300); W.axis.clear(); tapKey(C::Context, 20); W.axis[C::MoveLR] = 1; run(1500); check(W.peds[e].pos.x > 0.5f, "throws go where the stick points"); }

    std::puts("signature moves");
    for (int who = 0; who < 4; ++who) { int hits = 0, spent = 0, settled = 0; const int n = 20;
        for (int k = 0; k < n; ++k) { rng.s = 300 + who * 50 + k; fresh(who); int e = spawn({0, 1.3f, 0}), g = spawn({1.6f, 0.4f, 0}); run(200); W.peds[1].hp = 200; melee::addAdrenaline(100);
            W.down.insert(C::Heavy); run(330); W.down.clear(); step(); spent += melee::adrenaline() < 100; run(900); while (melee::busy()) step(); hits += hp(e) < 200 || hp(g) < 200; run(11000); settled += W.scale == 1.f && W.post.empty(); }
        std::printf("  %-15s connected %d of %d\n", styleOf(who).name, hits, n);
        check(spent >= n - 1, "meter is spent"); check(hits >= n - 2, std::string(styleOf(who).name) + " signature connects"); check(settled == n, "signature wears off"); }

    std::puts("bystanders and mission characters");
    fresh(0); { int c = spawn({0, 1.4f, 0}, false); W.peds[c].mission = true; run(200); tapKey(C::Attack); run(900); check(!W.peds[c].flag122, "brain never takes over mission characters by default"); }

    std::puts("onlookers");
    { int watched = 0, filmed = 0, fled = 0; bool freed = true;
      for (int k = 0; k < 6; ++k) { rng.s = 40 + k * 17; fresh(k % 4); cfg.difficulty = 0; std::vector<int> c; int e = spawn({0, 1.6f, 0}); W.peds[e].hp = W.peds[e].maxHp = 900; for (int i = 0; i < 8; ++i) c.push_back(spawn(headingDir(i * 45.f) * (6.f + i), false, 4 + (i & 1)));
          for (int i = 0; i < 26; ++i) { W.peds[1].hp = 200; tapKey(C::Attack); run(300); } for (int p : c) { watched += W.peds[p].blocked; filmed += !W.peds[p].scenario.empty(); }
          W.peds[e].hp = 104; for (int i = 0; i < 12 && !W.peds[e].dead(); ++i) { W.peds[1].hp = 200; tapKey(C::Attack); run(300); } run(200); for (int p : c) fled += W.peds[p].task == "flee"; run(9000); for (int p : c) freed &= !W.peds[p].blocked; }
      std::printf("  %d stopped to watch, %d filmed, %d ran when it turned deadly\n", watched, filmed, fled); check(watched >= 8 && filmed >= 3, "a crowd gathers and films"); check(fled >= 2, "people scatter at a death"); check(freed, "everyone goes back to their day"); }
    { fresh(); spawn({0, 1.5f, 0}, false, 4); W.phone = true; run(100); W.allDisabled.clear(); tapKey(C::Attack); check(W.allDisabled.empty(), "phone keeps its buttons"); W.phone = false; W.control = false; run(100); W.allDisabled.clear(); tapKey(C::Attack); check(W.allDisabled.empty(), "hands off while the story has control"); }
    { fresh(); W.keyboard = false; spawn({0, 1.5f, 0}, false, 4); run(100); W.clips.clear(); tapKey(C::Heavy); run(300); check(W.clips.empty(), "sprinting past someone on a pad does not hit them"); }
    { fresh(); int e = spawn({0, 2.5f, 0}); run(600); W.peds[1].vel = {0, -5, 0}; W.axis[C::MoveUD] = 1; W.allDisabled.clear(); run(100); check(!W.allDisabled.count(C::Jump), "running away leaves jump and vault alone"); (void)e; }

    std::puts("switching off mid-fight");
    for (int at = 0; at < 24; ++at) { fresh(at % 4, 2); for (int i = 0; i < 4; ++i) spawn({float(i) - 1.5f, 1.8f, 0}, true, 8); for (int i = 0; i < 4; ++i) spawn({float(i) * 2 - 3, 6, 0}, false, 4); melee::addAdrenaline(100); for (int i = 0; i < at * 3 + 5; ++i) { if (i % 14 == 0) W.down = {i % 3 ? C::Attack : C::Heavy}; if (i % 14 == 9) W.down.clear(); step(); }
        ui::key(cfg.keyToggle); W.down.clear(); step(); check(!cfg.enabled && cleanWorld(), "everything is undone on toggle"); W.allDisabled.clear(); tapKey(C::Attack); check(W.allDisabled.empty(), "original controls are back");
        ui::key(cfg.keyToggle); run(300); check(cfg.enabled, "switches back on"); }

    std::puts("pause screen");
    fresh(); W.paused = true; run(100); W.axis[C::CursorX] = 0.3f; W.axis[C::CursorY] = 0.915f; tapKey(C::CursorAccept); check(!cfg.enabled, "clicking the row switches it off"); run(100); tapKey(C::CursorAccept); check(cfg.enabled, "and on again");
    W.keyboard = false; W.axis.clear(); run(50); tapKey(C::FeRS); check(!cfg.enabled, "right stick works too"); { Config d; d.load(); check(!d.enabled, "choice is saved to disk"); }
    fresh(); ui::key(cfg.keyMenu); step(); check(ui::menuOpen(), "menu opens"); for (int i = 0; i < 40; ++i) { tapKey(C::FeDown); tapKey(i & 1 ? C::FeRight : C::FeLeft); } tapKey(C::FeCancel); check(!ui::menuOpen(), "menu closes"); W.paused = true; ui::key(cfg.keyMenu); step(); check(!W.paused && ui::menuOpen(), "menu key leaves the pause screen and opens the menu");
    fresh(); cfg.tutorialDone = false; spawn({0, 1.6f, 0}); for (int i = 0; i < 32; ++i) { W.peds[1].hp = 200; run(1000); }
    check(cfg.tutorialDone, "tutorial plays once");
    check(W.charKeys == std::set<int>{168, 169}, "F7 and F8 no longer switch character");

    std::puts("online sessions are left alone");
    fresh(); W.onlineGame = true; spawn({0, 1.4f, 0}); run(200); W.allDisabled.clear(); W.clips.clear(); tapKey(C::Attack); run(800); check(W.clips.empty() && W.allDisabled.empty(), "inactive online");

    std::puts("gunplay");
    for (Hash w : {joaat("WEAPON_PISTOL"), joaat("WEAPON_PUMPSHOTGUN")}) { fresh(1); W.peds[1].weapon = w; W.aiming = true; int e = spawn({0, 6, 0}); run(300); for (int b : {B::LThigh, B::Chest, B::LHand, B::Head}) { W.shooting = true; W.peds[e].bone = b; W.peds[e].hp -= 20; step(); run(500); }
        check(W.camPitch > 0.1f, "recoil climbs"); check(W.camPitch < 15, "recoil stays manageable"); W.aiming = false; W.shooting = true; step(); W.bulletNear = true; run(500); check(W.tcm != -1, "suppression shows"); W.bulletNear = false; W.blast = true; run(100); W.blast = false; run(6000); check(W.tcm == -1, "suppression fades"); W.allDisabled.clear(); tapKey(C::Attack); check(!W.allDisabled.count(C::Attack), "shooting is never blocked"); }

    std::puts("long random brawls");
    long frames = 0; int kills = 0, hurt = 0;
    for (int seed = 0; seed < 48; ++seed) {
        rng.s = 5000 + seed * 977; fresh(seed % 4, (seed / 4) % 4);
        Rng bot; bot.s = 99 + seed * 31; W.frame = std::array<float, 4>{1.f / 30, 1.f / 60, 1.f / 144, 1.f / 24}[(seed / 3) % 4]; W.fp = seed % 7 == 6; cfg.aiMissions = seed % 5 == 4; W.wallY = seed % 3 ? 1e9f : 4.f;
        W.peds[1].weapon = std::array<Hash, 6>{joaat("WEAPON_UNARMED"), joaat("WEAPON_UNARMED"), joaat("WEAPON_BAT"), joaat("WEAPON_KNIFE"), joaat("WEAPON_HAMMER"), joaat("WEAPON_UNARMED")}[seed % 6];
        const int keys[] = {C::Attack, C::Attack, C::Attack, C::Heavy, C::Block, C::Context};
        double idleSince = W.real; int lastMine = 200;
        while (W.game < 100000 + 75000) {
            int alive = 0; for (auto& [id, p] : W.peds) alive += id != 1 && !p.dead();
            if (alive < 4 && bot.chance(0.03f)) { int e = spawn(W.peds[1].pos + headingDir(bot.range(0, 360)) * bot.range(1.5f, 9), bot.chance(0.85f), std::array<int, 6>{8, 4, 8, 6, 5, 4}[bot.upto(6)]); if (bot.chance(0.3f)) W.peds[e].weapon = joaat("WEAPON_KNIFE"); W.peds[e].mission = bot.chance(0.15f); }
            if (bot.chance(0.10f)) { W.down = {keys[bot.upto(6)]}; W.axis[C::MoveLR] = bot.range(-1, 1); W.axis[C::MoveUD] = bot.range(-1, 1); } else if (bot.chance(0.2f)) { W.down.clear(); W.axis.clear(); }
            if (bot.chance(0.002f) && W.peds.size() > 2) { auto it = std::next(W.peds.begin(), 1 + bot.upto(int(W.peds.size()) - 1)); W.peds.erase(it); }   // despawns without warning
            if (bot.chance(0.001f)) W.cutscene = !W.cutscene; else if (W.cutscene && bot.chance(0.05f)) W.cutscene = false;
            if (bot.chance(0.0006f)) { ui::key(cfg.keyToggle); }  if (!cfg.enabled && bot.chance(0.05f)) ui::key(cfg.keyToggle);
            if (bot.chance(0.0004f)) { W.peds[1].weapon = joaat("WEAPON_PISTOL"); } else if (W.peds[1].weapon == joaat("WEAPON_PISTOL") && bot.chance(0.02f)) W.peds[1].weapon = joaat("WEAPON_UNARMED");
            step(); ++frames;
            hurt += W.peds[1].hp < lastMine;
            if (W.peds[1].hp < 130) W.peds[1].hp = 200;
            lastMine = W.peds[1].hp;
            for (auto it = W.peds.begin(); it != W.peds.end();) if (it->first != 1 && it->second.dead() && bot.chance(0.004f)) { ++kills; it = W.peds.erase(it); } else ++it;
            if (W.scale == 1.f && !W.camOn) idleSince = W.real; else if (W.real - idleSince > 12000) { check(false, "slow motion or camera stuck, seed " + std::to_string(seed)); idleSince = W.real; }
        }
        static const int cap[] = {1, 1, 2, 3}; check(W.maxStrikers <= cap[(seed / 4) % 4], "opponents take turns (" + std::to_string(W.maxStrikers) + ")");
        cfg.enabled = true; ui::key(cfg.keyToggle); W.cutscene = false; W.down.clear(); step(); check(cleanWorld(), "clean after brawl " + std::to_string(seed));
    }
    std::printf("  %ld frames, %d opponents down, player hit %d times\n", frames, kills, hurt);
    check(kills > 100, "brawls get finished"); check(hurt > 100, "opponents fight back");

    std::set<std::string> never; for (auto& n : kNatives) if (!W.calls.count(n.name)) never.insert(n.name);
    std::printf("natives exercised: %zu of %zu", W.calls.size(), std::size(kNatives)); for (auto& n : never) std::printf("  [%s]", n.c_str()); std::puts("");
    for (auto& e : W.errors) { ++fails; std::printf("  ENGINE  %s\n", e.c_str()); }
    std::printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
