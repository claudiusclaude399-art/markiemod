#include "app.h"

Frame F;
namespace {
bool started = false, online = false;

bool canRun() {
    return N::IS_PLAYER_PLAYING(F.player) && !N::IS_ENTITY_DEAD(F.me, false) && !N::IS_CUTSCENE_ACTIVE() && !N::IS_PLAYER_SWITCH_IN_PROGRESS()
        && !N::IS_PLAYER_BEING_ARRESTED(F.player, true) && !N::IS_SCREEN_FADED_OUT() && N::IS_PLAYER_CONTROL_ON(F.player);
}

bool snapshot() {   // false when the player has become someone else
    Ped was = F.me;
    F.now = N::GET_GAME_TIMER();
    F.dt = clampv(N::GET_FRAME_TIME(), 0.f, 0.1f);
    F.player = N::PLAYER_ID();
    F.me = N::PLAYER_PED_ID();
    F.veh = N::IS_PED_IN_ANY_VEHICLE(F.me, false) ? N::GET_VEHICLE_PED_IS_IN(F.me, false) : 0;
    F.driver = F.veh && N::GET_PED_IN_VEHICLE_SEAT(F.veh, -1, false) == F.me;
    Entity e = F.veh ? F.veh : F.me;
    F.pos = N::GET_ENTITY_COORDS(e, true);
    F.vel = N::GET_ENTITY_VELOCITY(e);
    F.speed = F.vel.len();
    F.heading = N::GET_ENTITY_HEADING(e);
    F.keyboard = N::IS_USING_KEYBOARD_AND_MOUSE(2);
    F.mission = N::GET_MISSION_FLAG() || N::GET_RANDOM_EVENT_FLAG();
    return !was || was == F.me;
}
}  // namespace

void resetAll() { F = {}; driver::reset(); places::reset(); ui::reset(); online = false; }

void tick() {
    if (!started) { started = true; logLine("Designated Driver 1.1 ready: speeding %d, cutting in %d, breaking rules %d", cfg.speeding, int(cfg.cutIn), int(cfg.breakRules)); }
    if (N::NETWORK_IS_GAME_IN_PROGRESS()) {   // story mode only
        if (!online) { online = true; driver::stop(nullptr, true); logLine("online session detected, staying out of it"); }
        return;
    }
    online = false;
    if (!snapshot()) { driver::stop(nullptr, true); return; }
    if (N::IS_PAUSE_MENU_ACTIVE()) return;
    if (N::UPDATE_ONSCREEN_KEYBOARD() == 0) return;   // typing somewhere, not talking to us
    if (!canRun()) { driver::interrupt(); return; }
    places::update();
    ui::poll();
    driver::update();
    ui::draw();
}
