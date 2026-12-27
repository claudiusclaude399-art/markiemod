// The roster of nearby fighters and the single place where every blow is resolved.
#include "game.h"

bool pedUsable(Ped p) {
    return p && N::DOES_ENTITY_EXIST(p) && !N::IS_ENTITY_DEAD(p, false) && N::IS_PED_HUMAN(p) && !N::IS_PED_IN_ANY_VEHICLE(p, true)
        && !N::IS_PED_SWIMMING(p) && !N::IS_PED_CLIMBING(p);
}
bool pedDown(Ped p) { return N::IS_PED_RAGDOLL(p) || N::IS_PED_GETTING_UP(p) || N::IS_PED_PRONE(p); }

namespace {
// How far a push really carries someone is up to the game's physics. So every one is measured a moment
// later: anything silly is reined in, and the next push is corrected towards the speed that was meant.
struct Shove { Ped ped = 0; Vec3 dir; float want = 0; int due = 0; bool learn = true; } shoves[6];
float gain = 1;

void measureShoves() {
    for (Shove& s : shoves) {
        if (!s.ped || F.now < s.due) continue;
        Shove d = s; s = {};
        if (!N::DOES_ENTITY_EXIST(d.ped) || !N::IS_PED_RAGDOLL(d.ped)) continue;
        Vec3 v = N::GET_ENTITY_VELOCITY(d.ped);
        float got = v.dot(d.dir);
        if (got > d.want * 1.5f) { float k = d.want * 1.2f / got; N::SET_ENTITY_VELOCITY(d.ped, v.x * k, v.y * k, v.z * k); }
        if (d.learn) gain = clampv(gain * clampv(d.want / std::fmax(got, 0.3f), 0.7f, 1.35f), 0.15f, 6.f);
    }
}
}  // namespace

void knockdown(Ped p, Vec3 dir, float power, int component, int ms, bool stagger) {
    if (!N::CAN_PED_RAGDOLL(p)) return;
    N::SET_PED_TO_RAGDOLL(p, ms, ms + 900, stagger ? 1 : 0, true, true, false);
    if (stagger) {   // Euphoria: clear old behaviour, try to keep footing, throw the arms out for balance
        for (int msg : {0, 1151, 372}) { N::CREATE_NM_MESSAGE(true, msg); N::GIVE_PED_NM_MESSAGE(p); }
    }
    power *= cfg.knockback / 100.f;
    if (power < 0.1f) return;
    Vec3 f = dir * (power * gain);
    N::APPLY_FORCE_TO_ENTITY(p, 1, f.x, f.y, f.z + power * gain * 0.18f, 0, 0, 0, component, false, true, true, false, true);
    for (Shove& s : shoves) if (!s.ped || s.ped == p) { s = {p, dir.flat().norm(), power * 0.36f, F.now + 90, true}; break; }
}

// A small, collision-checked step. Used to close the last bit of distance so blows connect cleanly.
bool nudge(Ped p, Vec3 step) {
    float l = step.flat().len();
    if (l < 0.001f) return true;
    Vec3 a = N::GET_ENTITY_COORDS(p, true), d = step.flat() * (1 / l), b = a + d * (l + 0.35f);
    int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, 1 | 2 | 16, p, 7);
    int hit = 0; NVec3 e{}, n{}; Entity ent = 0;
    if (N::GET_SHAPE_TEST_RESULT(h, &hit, &e, &n, &ent) == 2 && hit) return false;
    N::SET_ENTITY_COORDS_NO_OFFSET(p, a.x + step.x, a.y + step.y, a.z, true, true, true);
    return true;
}

namespace {
struct Slam { Ped ped = 0; Vec3 at; double due = 0; bool byPlayer = false; } slams[4];

// If something solid is right behind the victim, they are about to meet it.
void planSlam(Ped vic, Vec3 dir, bool byPlayer) {
    Vec3 a = N::GET_PED_BONE_COORDS(vic, B::Chest, 0, 0, 0), b = a + dir.flat().norm() * 1.7f;
    int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, 1 | 2 | 16, vic, 7);
    int hit = 0; NVec3 end{}, n{}; Entity e = 0;
    if (N::GET_SHAPE_TEST_RESULT(h, &hit, &end, &n, &e) != 2 || !hit) return;
    Vec3 at = toVec(end);
    for (Shove& s : shoves) if (s.ped == vic) s.learn = false;   // the wall will stop them, not the push
    for (Slam& s : slams)
        if (!s.ped) { s = {vic, at, F.real + (at - a).len() / 6.5f * 1000 + 40, byPlayer}; return; }
}

Clip reaction(const HitSpec& h, bool behind) {
    static int alt = 0;
    if (h.c.region == Region::Legs) return {D::Core, (++alt & 1) ? "melee_damage_legs_a" : "melee_damage_legs_b"};
    if (behind) return {D::Core, "melee_damage_back"};
    if (h.react) return h.react;
    return {D::Core, h.c.side >= 0 ? "melee_damage_left" : "melee_damage_right"};
}
int componentFor(Region r, float side) { return r == Region::Head ? RC::Head : r == Region::Body ? RC::Chest : side >= 0 ? RC::LShin : RC::RShin; }

float guardChance(const Fighter& f, const HitSpec& h) {
    static const float base[] = {0.05f, 0.13f, 0.22f, 0.32f};
    static const float who[] = {0.8f, 1.0f, 1.6f, 0.5f};
    if (!f.controlled || (h.flags & (MF_UNBLOCKABLE | MF_SWEEP | MF_BLADE))) return 0;
    if (f.st == FS::Broken || f.st == FS::Windup || f.st == FS::Strike || f.st == FS::Down || f.st == FS::Grabbed) return 0;
    return clampv(base[cfg.difficulty] * who[int(f.persona)] + 0.07f * std::fmax(0.f, float(f.hits - 2)), 0.f, 0.55f);
}
}  // namespace

HitResult applyHit(const HitSpec& in) {
    HitSpec h = in;
    if (!N::DOES_ENTITY_EXIST(h.vic)) return HitResult::None;
    if (h.vic == F.me) return melee::defend(h, roster::find(h.atk));
    if (N::IS_ENTITY_DEAD(h.vic, false)) return HitResult::None;
    bool byPlayer = h.atk == F.me;
    Fighter* f = roster::get(h.vic);
    if (!f) return HitResult::None;
    Vec3 facing = headingDir(N::GET_ENTITY_HEADING(h.vic));
    bool behind = facing.dot(h.c.dir) > 0.45f, down = pedDown(h.vic);

    if (!down && !behind && !h.ground && !h.paired && !h.sure) {
        if (f->st == FS::Dodge && F.now < f->guardAt) return HitResult::Dodged;
        if (rng.chance(guardChance(*f, h))) {
            if (h.weight >= Weight::Heavy) h.poise *= 1.4f;   // a heavy blow crashes through the guard
            else {
                fx::impact(h.vic, h.c, h.weight, h.flags, true);
                f->run.start(h.vic, {D::Core, "dodge_generic_centre"}, 1.25f, 12, -6);
                f->poise -= h.poise * 0.8f; f->poiseAt = F.now;
                N::APPLY_DAMAGE_TO_PED(h.vic, int(h.dmg * 0.15f), false, h.atk, 0);
                ai::onHit(*f, h, HitResult::Blocked);
                return HitResult::Blocked;
            }
        }
    }

    if (F.now - f->hitsAt > 1600) f->hits = 0;
    ++f->hits; f->hitsAt = F.now;
    if (behind) { h.dmg *= 1.2f; h.poise *= 1.25f; }
    if (h.c.region == Region::Head) h.dmg *= 1.1f;
    int hp = N::GET_ENTITY_HEALTH(h.vic), dmg = int(h.dmg + 0.5f);
    bool lethal = hp - dmg <= 100;
    fx::impact(h.vic, h.c, h.weight, h.flags, false);
    fx::bruise(*f, h.c.region);

    f->poise -= h.poise; f->poiseAt = F.now;
    bool broke = f->poise <= 0 && !down && f->st != FS::Broken;
    static const float power[] = {3.f, 5.f, 8.f, 13.f};
    int comp = componentFor(h.c.region, h.c.side);
    HitResult res = HitResult::Landed;

    if (lethal) {   // momentum first, then the damage, so the body goes with the blow
        knockdown(h.vic, h.c.dir, std::fmax(power[int(h.weight)], 7.f), comp, 2500, false);
        res = HitResult::Killed;
    } else if (down) {
        Vec3 d = h.c.dir;
        if (N::IS_PED_RAGDOLL(h.vic))
            N::APPLY_FORCE_TO_ENTITY(h.vic, 1, d.x * 3, d.y * 3, 0.5f, 0, 0, 0, comp, false, true, true, false, true);
    } else if ((h.flags & MF_SWEEP) || h.weight == Weight::Launch) {
        bool sweep = h.flags & MF_SWEEP;
        knockdown(h.vic, h.c.dir, sweep ? 5.f : power[3], sweep ? RC::LShin : comp, sweep ? 1500 : 1900, !sweep && rng.chance(0.55f));
        if (!sweep) { planSlam(h.vic, h.c.dir, byPlayer); f->bowlUntil = F.now + 900; }
        f->run.active = false;
        if (broke) f->poise = f->maxPoise * 0.5f;
        broke = false;
    } else if (!broke && !h.paired) {
        // Mission characters keep their scripted task: they flinch with the upper body only.
        if (f->run.start(h.vic, reaction(h, behind), 1.0f + 0.05f * f->hits, 16, -4, f->mission && !f->controlled ? 48 : 0)) {
            f->run.as(Feel::Reaction, h.weight).struck = true;
            f->run.freeze(35 + 20 * int(h.weight));
        }
    }
    static const float ground[] = {0.10f, 0.24f, 0.42f, 0.30f};
    if (!lethal && !down && !h.paired && !(f->mission && !f->controlled) && !N::IS_PED_RAGDOLL(h.vic)) f->push = h.c.dir.flat().norm() * ground[int(h.weight)];
    if (broke) res = HitResult::Broke;
    N::PLAY_FACIAL_ANIM(h.vic, (f->hits & 1) ? "pain_2" : "pain_4", "facials@gen_male@base");
    if (rng.chance(0.4f) || lethal) N::PLAY_PAIN(h.vic, 6, 0, 0);
    N::APPLY_DAMAGE_TO_PED(h.vic, dmg, false, h.atk, 0);
    ai::onHit(*f, h, res);
    if (res == HitResult::Killed && byPlayer) melee::onKill(h.vic, h);
    return res;
}

namespace roster {
Fighter list[kMax];

void reset() { for (Fighter& f : list) f = {}; for (Slam& s : slams) s = {}; for (Shove& s : shoves) s = {}; }
Fighter* find(Ped p) { if (p) for (Fighter& f : list) if (f.ped == p) return &f; return nullptr; }

Fighter* get(Ped p) {
    if (!p || p == F.me) return nullptr;
    if (Fighter* f = find(p)) return f;
    Fighter* slot = nullptr;
    for (Fighter& f : list) if (!f.ped) { slot = &f; break; }
    if (!slot) return nullptr;
    *slot = {};
    slot->ped = p;
    slot->mission = N::IS_ENTITY_A_MISSION_ENTITY(p);
    slot->circle = rng.chance(0.5f) ? 1.f : -1.f;
    slot->nextAttack = F.now + 500 + rng.upto(900);
    int type = N::GET_PED_TYPE(p);
    float roll = rng.f();
    bool law = type == 6 || type == 27 || type == 29, gang = type >= 7 && type <= 19;
    slot->persona = law ? Persona::Boxer
                  : gang ? (roll < 0.45f ? Persona::Brawler : roll < 0.75f ? Persona::Brute : Persona::Boxer)
                         : (roll < 0.42f ? Persona::Coward : roll < 0.75f ? Persona::Brawler : roll < 0.9f ? Persona::Boxer : Persona::Brute);
    static const float poise[] = {66, 96, 60, 44};
    static const float mul[] = {0.8f, 1.f, 1.2f, 1.4f};
    slot->poise = slot->maxPoise = poise[int(slot->persona)] * mul[cfg.difficulty];
    return slot;
}

int hostileCount(float r) {
    int n = 0;
    for (Fighter& f : list)
        if (f.ped && f.hostile && !f.deadSeen && N::DOES_ENTITY_EXIST(f.ped) && (N::GET_ENTITY_COORDS(f.ped, true) - F.pos).len() < r) ++n;
    return n;
}

bool witnessed(float r) {
    for (Fighter& f : list)
        if (f.ped && !f.hostile && !f.deadSeen && pedUsable(f.ped) && (N::GET_ENTITY_COORDS(f.ped, true) - F.pos).len() < r) return true;
    return false;
}

void update() {
    int64_t near[33] = {32};
    int n = N::GET_PED_NEARBY_PEDS(F.me, near, -1);
    for (int i = 0; i < n && i < 32; ++i) {
        Ped p = int(near[i + 1]);
        if (!p || !N::DOES_ENTITY_EXIST(p)) continue;
        if ((N::GET_ENTITY_COORDS(p, true) - F.pos).len() > 24 || !pedUsable(p)) continue;
        get(p);
    }
    for (Fighter& f : list) {
        if (!f.ped) continue;
        bool gone = !N::DOES_ENTITY_EXIST(f.ped);
        if (!gone && (N::GET_ENTITY_COORDS(f.ped, true) - F.pos).len() > 40) { ai::release(f, f.hostile); gone = true; }
        if (gone) { f = {}; continue; }
        f.run.update();
        if (f.push.len() > 0.02f && F.real > f.run.freezeUntil) {   // driven back over a couple of steps, not teleported
            Vec3 step = f.push * clampv(F.dt * 8.f, 0.f, 1.f);
            f.push = N::IS_PED_RAGDOLL(f.ped) || !nudge(f.ped, step) ? Vec3{} : f.push - step;
        }
        if (N::IS_ENTITY_DEAD(f.ped, false)) {
            if (!f.deadSeen) { f.deadSeen = true; f.t0 = F.now; f.controlled = false; f.st = FS::Free; f.run.active = false; }
            else if (F.now - f.t0 > 4000) f = {};
            continue;
        }
        // Once the plugin directs someone the game stops calling it combat, so remember the grudge ourselves.
        bool native = N::IS_PED_IN_COMBAT(f.ped, F.me);
        if (native || (f.provoked && f.st != FS::Free && f.st != FS::Leaving)) f.angryAt = F.now;
        f.hostile = f.st != FS::Leaving && (f.controlled || native || (f.provoked && F.now - f.angryAt < 4000));
        if (F.now - f.poiseAt > 1800 && f.st != FS::Broken) f.poise = std::fmin(f.maxPoise, f.poise + F.dt * 22);
        if (f.bowlUntil > F.now && N::IS_PED_RAGDOLL(f.ped) && N::GET_ENTITY_SPEED(f.ped) > 2.3f) {   // a flying body takes others down with it
            Vec3 a = N::GET_ENTITY_COORDS(f.ped, true), dir = N::GET_ENTITY_VELOCITY(f.ped).flat().norm();
            for (Fighter& o : list) {
                if (!o.ped || &o == &f || o.deadSeen || !pedUsable(o.ped) || pedDown(o.ped)) continue;
                if ((N::GET_ENTITY_COORDS(o.ped, true) - a).len() > 1.05f || (!o.hostile && o.mission)) continue;
                crowd::drop(o.ped);
                knockdown(o.ped, dir, 6, RC::Pelvis, 1300, true);
                o.run.active = false;
                fx::sound(Snd::Kick, a, 0.8f, 0.85f);
                f.bowlUntil = 0;
                break;
            }
        }
    }
    measureShoves();
    for (Slam& s : slams) {
        if (!s.ped || F.real < s.due) continue;
        Slam done = s; s = {};
        if (!N::DOES_ENTITY_EXIST(done.ped) || (N::GET_ENTITY_COORDS(done.ped, true) - done.at).flat().len() > 1.6f) continue;
        fx::wallSlam(done.at);
        if (N::IS_ENTITY_DEAD(done.ped, false)) continue;
        bool kill = N::GET_ENTITY_HEALTH(done.ped) - 14 <= 100;
        N::APPLY_DAMAGE_TO_PED(done.ped, 14, false, done.byPlayer ? F.me : 0, 0);
        if (done.byPlayer) { melee::addAdrenaline(8); if (kill) { HitSpec h; h.atk = F.me; h.vic = done.ped; h.weight = Weight::Launch; melee::onKill(done.ped, h); } }
    }
}
}  // namespace roster
