// One frame of the plugin, and the rules for when it is allowed to act.
#include "game.h"

Frame F;

namespace {
bool active = false, online = false, started = false;
double lastReal = 0;

bool canRun() {
    return N::IS_PLAYER_PLAYING(F.player) && !N::IS_ENTITY_DEAD(F.me, false) && !N::IS_CUTSCENE_ACTIVE() && !N::IS_PLAYER_SWITCH_IN_PROGRESS()
        && !N::IS_PLAYER_BEING_ARRESTED(F.player, true) && !N::IS_SCREEN_FADED_OUT() && N::IS_PLAYER_CONTROL_ON(F.player) && N::IS_PED_HUMAN(F.me);
}

void snapshot() {
    F.real = wallMs();
    F.rdt = clampv(float(F.real - lastReal) / 1000.f, 0.001f, 0.1f);
    lastReal = F.real;
    F.now = N::GET_GAME_TIMER();
    F.dt = clampv(N::GET_FRAME_TIME(), 0.f, 0.1f);
    F.player = N::PLAYER_ID();
    Ped me = N::PLAYER_PED_ID();
    if (me != F.me) {   // switched character
        if (active) shutdownEffects();
        F.me = me;
        active = false;
    }
    F.pos = N::GET_ENTITY_COORDS(F.me, true);
    F.heading = N::GET_ENTITY_HEADING(F.me);
    F.firstPerson = N::GET_FOLLOW_PED_CAM_VIEW_MODE() == 4;
    F.keyboard = N::IS_USING_KEYBOARD_AND_MOUSE(2);
    Hash w = 0;
    N::GET_CURRENT_PED_WEAPON(F.me, reinterpret_cast<int*>(&w), true);
    F.weapon = w;
    F.kind = weaponKind(w, N::GET_WEAPONTYPE_GROUP(w));
    Hash m = N::GET_ENTITY_MODEL(F.me);
    F.who = m == joaat("player_one") ? 0 : m == joaat("player_zero") ? 1 : m == joaat("player_two") ? 2 : 3;
    F.style = &styleOf(cfg.style[F.who]);
}
}  // namespace

void shutdownEffects() {
    melee::release();
    crowd::release();
    for (Fighter& f : roster::list) if (f.ped) { ai::release(f, f.hostile); if (f.run.active) f.run.stop(); }
    fx::stopAll();
    roster::reset();
    guns::reset();
    active = false;
}

void resetAll() {   // a new session: old handles mean nothing any more
    F = {};
    F.style = &styleOf(0);
    roster::reset(); ai::reset(); crowd::reset(); melee::reset(); guns::reset(); fx::reset(); ui::reset(); anim::reset();
    active = online = false;
    lastReal = wallMs();
}

void tick() {
    if (!started) {
        started = true;
        audio::build();
        audio::setMaster(cfg.volume / 100.f);
        audio::openDevice();
        logLine("Blacktop Combat ready: overhaul %s", cfg.enabled ? "on" : "off");
    }
    snapshot();
    if (N::NETWORK_IS_GAME_IN_PROGRESS()) {   // story mode only
        if (!online) { online = true; if (active) shutdownEffects(); logLine("online session detected, staying out of it"); }
        return;
    }
    online = false;
    ui::pollKeys();
    if (N::IS_PAUSE_MENU_ACTIVE()) { ui::pauseStrip(); return; }
    if (!cfg.enabled) { ui::menu(); return; }
    if (!canRun()) { if (active) shutdownEffects(); return; }
    active = true;
    anim::stream();
    fx::update();
    roster::update();
    if (anim::ready(D::Core)) {
        melee::update();
        ai::update();
        crowd::update();
    }
    guns::update();
    ui::hud();
    ui::menu();
}
