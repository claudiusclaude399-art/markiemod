// Bystanders. People stop for a street fight: some film it, some egg it on, and they scatter when it turns deadly.
#include "game.h"

namespace crowd {
namespace {
enum class W : uint8_t { Walk, Turn, Film, Jeer };
struct Watcher { Ped ped = 0; W mode = W::Turn; bool films = false; int t0 = 0, next = 0, leaveAt = 0; float stand = 5; ClipRun run; } list[7];
int scanAt = 0, hotAt = -100000, shoutAt = 0;

void set(Watcher& w, W m) { w.mode = m; w.t0 = F.now; }

void letGo(Watcher& w, bool panic) {
    Ped p = w.ped;
    w = {};
    if (!N::DOES_ENTITY_EXIST(p) || N::IS_ENTITY_DEAD(p, false)) return;
    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, false);
    N::TASK_CLEAR_LOOK_AT(p);
    N::CLEAR_PED_TASKS(p);   // puts the phone away
    if (panic) N::TASK_SMART_FLEE_PED(p, F.me, 80, -1, false, false);
    else N::TASK_WANDER_STANDARD(p, 10, 10);
}

bool wouldWatch(const Fighter& f) {
    if (!f.ped || f.asked || f.hostile || f.provoked || f.controlled || f.mission || f.deadSeen || f.st != FS::Free) return false;
    int t = N::GET_PED_TYPE(f.ped);
    if (t != 4 && t != 5 && !(t >= 22 && t <= 24)) return false;   // ordinary people only
    if (!pedUsable(f.ped) || pedDown(f.ped) || N::IS_PED_FLEEING(f.ped) || N::IS_PED_USING_ANY_SCENARIO(f.ped)) return false;
    float d = (N::GET_ENTITY_COORDS(f.ped, true) - F.pos).len();
    return d > 3.f && d < 16.f && N::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(f.ped, F.me, 17);
}

void invite() {
    for (Fighter& f : roster::list) {
        if (!wouldWatch(f)) continue;
        f.asked = true;
        if (f.persona == Persona::Coward || rng.chance(0.3f)) continue;
        Watcher* w = nullptr;
        for (Watcher& x : list) if (!x.ped) { w = &x; break; }
        if (!w) return;
        *w = {};
        w->ped = f.ped; w->films = rng.chance(0.6f); w->stand = rng.range(4.6f, 7.2f); w->leaveAt = F.now + 25000 + rng.upto(20000);
        N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(f.ped, true);
        N::TASK_LOOK_AT_ENTITY(f.ped, F.me, -1, 2048, 3);
        if ((N::GET_ENTITY_COORDS(f.ped, true) - F.pos).len() > w->stand + 1) {
            N::TASK_GO_TO_ENTITY(f.ped, F.me, 6000, w->stand, 1.f, 1073741824.f, 0);
            set(*w, W::Walk);
        } else { N::TASK_TURN_PED_TO_FACE_ENTITY(f.ped, F.me, 1000); set(*w, W::Turn); }
        return;   // one at a time, so a crowd builds up instead of snapping to attention
    }
}
}  // namespace

void reset() { for (Watcher& w : list) w = {}; scanAt = shoutAt = 0; hotAt = -100000; }
void release() { for (Watcher& w : list) if (w.ped) letGo(w, false); reset(); }

void drop(Ped p) {   // no longer a bystander
    for (Watcher& w : list) {
        if (w.ped != p || !p) continue;
        w = {};
        N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, false);
        N::TASK_CLEAR_LOOK_AT(p);
    }
}

void gasp(bool death) {
    bool shouted = F.now < shoutAt;
    for (Watcher& w : list) {
        if (!w.ped || !N::DOES_ENTITY_EXIST(w.ped)) continue;
        if (!shouted && rng.chance(0.5f)) {
            N::PLAY_PED_AMBIENT_SPEECH_NATIVE(w.ped, death ? "GENERIC_FRIGHTENED_HIGH" : rng.chance(0.5f) ? "GENERIC_SHOCKED_HIGH" : "GENERIC_SHOCKED_MED", "SPEECH_PARAMS_FORCE_SHOUTED", 0);
            shouted = true;
            shoutAt = F.now + 1300;
        }
        if (death && rng.chance(0.5f)) letGo(w, true);
    }
}

void update() {
    if (melee::engaged()) hotAt = F.now;
    bool on = cfg.crowd && F.now - hotAt < 3500, gun = F.kind == WeaponKind::Gun || F.kind == WeaponKind::Other;
    if (on && !gun && F.now > scanAt) { scanAt = F.now + 450; invite(); }
    for (Watcher& w : list) {
        if (!w.ped) continue;
        Ped p = w.ped;
        if (!N::DOES_ENTITY_EXIST(p) || N::IS_ENTITY_DEAD(p, false)) { w = {}; continue; }
        w.run.update();
        Vec3 to = F.pos - N::GET_ENTITY_COORDS(p, true);
        float dist = to.len();
        if (gun || pedDown(p) || dist < 2.4f) { letGo(w, true); continue; }   // too close for comfort
        if (!on || dist > 24 || F.now > w.leaveAt) { letGo(w, false); continue; }
        float off = std::fabs(wrapDeg(dirHeading(to) - N::GET_ENTITY_HEADING(p)));
        int age = F.now - w.t0;
        switch (w.mode) {
            case W::Walk:
                if (dist < w.stand + 0.8f || age > 6000) { N::TASK_TURN_PED_TO_FACE_ENTITY(p, F.me, 1000); set(w, W::Turn); }
                break;
            case W::Turn:
                if (age < 900) break;
                if (w.films) N::TASK_START_SCENARIO_IN_PLACE(p, "WORLD_HUMAN_MOBILE_FILM_SHOCKING", 0, true);
                set(w, w.films ? W::Film : W::Jeer);
                w.next = F.now + rng.upto(1500);
                break;
            case W::Film:
                if (off > 55 && age > 4000) { N::CLEAR_PED_TASKS(p); N::TASK_TURN_PED_TO_FACE_ENTITY(p, F.me, 1000); set(w, W::Turn); }
                break;
            case W::Jeer:
                if (w.run.active || F.now < w.next) break;
                if (off > 40) { N::TASK_TURN_PED_TO_FACE_ENTITY(p, F.me, 1000); set(w, W::Turn); break; }
                static const char* const n[] = {"taunt_01", "taunt_02", "taunt_03", "taunt_04", "taunt_05"};
                w.run.start(p, {D::Crowd, n[rng.upto(5)]}, 1, 4, -4);
                w.next = F.now + 2500 + rng.upto(4500);
                break;
        }
    }
}
}  // namespace crowd
