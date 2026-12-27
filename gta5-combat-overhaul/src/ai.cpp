// The brain for hand-to-hand opponents: footwork, taking turns, readable wind-ups, nerves.
#include "game.h"

namespace ai {
namespace {
bool mirrored = false;   // whether the sideways loops lead the other way round than their names suggest
int nextTurnAt = 0;      // the crowd shares one clock so attacks arrive in a rhythm you can read

struct Diff { int attackers, gapLo, gapHi, windup; float dmg; };
constexpr Diff kDiff[] = {{1, 1500, 2600, 560, 0.65f}, {1, 1000, 1900, 450, 1.0f}, {2, 700, 1400, 370, 1.3f}, {3, 420, 950, 300, 1.7f}};
const Diff& diff() { return kDiff[cfg.difficulty]; }

constexpr Move kJab[] = {
    {{D::Core, "short_0_punch"}, {}, 6, 0, Weight::Light, 1.08f},
    {{D::Core, "heavy_punch_a"}, {}, 8, 0, Weight::Medium, 1.05f},
    {{D::Core, "heavy_punch_b"}, {}, 8, 0, Weight::Medium, 1.05f},
    {{D::Core, "kick_close_a"}, {}, 9, 0, Weight::Medium, 1.05f, 0.62f, MF_KICK},
    {{D::Var, "heavy_punch_b_var_1"}, {}, 8, 0, Weight::Medium, 1.08f},
};
constexpr Move kFlurry[] = {   // the follow-ups inside a flurry: quick hands only
    {{D::Core, "short_0_punch"}, {}, 6, 0, Weight::Light, 1.15f},
    {{D::Var, "heavy_punch_a_var_1"}, {}, 7, 0, Weight::Medium, 1.15f},
    {{D::Var, "heavy_punch_c_var_1"}, {}, 7, 0, Weight::Medium, 1.15f},
    {{D::Core, "light_finishing_punch"}, {}, 10, 0, Weight::Medium, 1.08f},
};
constexpr Move kReach[] = {
    {{D::Core, "long_0_punch"}, {}, 8, 0, Weight::Medium, 1.05f},
    {{D::Core, "kick_far_a"}, {}, 10, 0, Weight::Medium, 1.05f, 0.62f, MF_KICK},
};
constexpr Move kPower[] = {   // cannot be parried; get out of the way
    {{D::Core, "heavy_finishing_punch"}, {}, 17, 0, Weight::Heavy, 1.0f, 0.62f, MF_UNBLOCKABLE},
    {{D::Core, "running_shove"}, {}, 12, 0, Weight::Launch, 1.0f, 0.62f, MF_UNBLOCKABLE},
};
constexpr Move kArmed[3][2] = {
    {{{D::Large, "short_0_attack"}, {}, 14, 0, Weight::Heavy, 1.0f, 0.62f, MF_WEAPON}, {{D::Large, "long_0_attack"}, {}, 15, 0, Weight::Heavy, 1.0f, 0.62f, MF_WEAPON}},
    {{{D::Small, "small_melee_wpn_short_range_0"}, {}, 11, 0, Weight::Medium, 1.0f, 0.62f, MF_WEAPON}, {{D::Small, "small_melee_wpn_long_range_0"}, {}, 12, 0, Weight::Medium, 1.0f, 0.62f, MF_WEAPON}},
    {{{D::Knife, "knife_short_range_0"}, {}, 15, 0, Weight::Medium, 1.0f, 0.62f, MF_WEAPON | MF_BLADE}, {{D::Knife, "knife_long_range_0"}, {}, 16, 0, Weight::Medium, 1.0f, 0.62f, MF_WEAPON | MF_BLADE}},
};

WeaponKind kindOf(Ped p) {
    Hash w = 0;
    N::GET_CURRENT_PED_WEAPON(p, reinterpret_cast<int*>(&w), true);
    return weaponKind(w, N::GET_WEAPONTYPE_GROUP(w));
}
Vec3 toMe(const Fighter& f) { return F.pos - N::GET_ENTITY_COORDS(f.ped, true); }

void enter(Fighter& f, FS st, int ms) { f.st = st; f.t0 = F.now; f.until = F.now + ms; }

bool eligible(const Fighter& f) {
    if (!cfg.enemyAi || !f.hostile || f.deadSeen || (f.mission && !cfg.aiMissions)) return false;
    if (F.kind == WeaponKind::Gun || F.kind == WeaponKind::Other || !pedUsable(f.ped)) return false;
    if (N::IS_PED_FLEEING(f.ped) || N::IS_PED_CUFFED(f.ped) || N::IS_PED_IN_COVER(f.ped, false)) return false;
    WeaponKind k = kindOf(f.ped);
    return k != WeaponKind::Gun && k != WeaponKind::Other && toMe(f).len() < 17;
}

void takeOver(Fighter& f) {
    f.controlled = f.provoked = true;
    f.angryAt = F.now;
    crowd::drop(f.ped);
    if (f.st == FS::Free && !pedDown(f.ped)) N::CLEAR_PED_TASKS(f.ped);   // drop the game's own combat task, or it fights ours
    N::TASK_LOOK_AT_ENTITY(f.ped, F.me, -1, 2048, 3);
    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(f.ped, true);
    N::SET_PED_CONFIG_FLAG(f.ped, 122, true);   // DisableMelee: the brain throws the punches now
    N::SET_PED_CONFIG_FLAG(f.ped, 188, true);   // DisableHurt: no scripted writhing mid-fight
    N::SET_FACIAL_IDLE_ANIM_OVERRIDE(f.ped, "mood_angry_1", nullptr);
    if (f.st != FS::Broken && f.st != FS::React && f.st != FS::Recover) enter(f, pedDown(f.ped) ? FS::Down : FS::Approach, 400);   // someone reeling keeps reeling
    f.taskAt = 0; f.loop = {};
}

void track(Fighter& f, float degPerSec) {
    float h = N::GET_ENTITY_HEADING(f.ped), d = wrapDeg(dirHeading(toMe(f)) - h), m = degPerSec * F.dt;
    if (std::fabs(d) > 1) N::SET_ENTITY_HEADING(f.ped, h + clampv(d, -m, m));
}

// Boxer's footwork built from the game's own strafing loops. If a loop turns out not to carry the
// character forward by itself, the missing distance is made up in small steps.
void footwork(Fighter& f, const char* loop, Vec3 dir, float speed) {
    if (f.loop.name != loop || !N::IS_ENTITY_PLAYING_ANIM(f.ped, D::Foot, loop, 3)) {
        if (F.now - f.taskAt < 180 || !anim::ready(D::Foot)) return;
        N::TASK_PLAY_ANIM(f.ped, D::Foot, loop, 4, -4, -1, 1, rng.f() * 0.5f, false, false, false);
        f.loop = {D::Foot, loop}; f.taskAt = F.now; f.walkAt = F.now; f.walkFrom = N::GET_ENTITY_COORDS(f.ped, true); f.stepping = false;
        return;
    }
    if (speed <= 0) return;
    Vec3 p = N::GET_ENTITY_COORDS(f.ped, true);
    if (F.now - f.walkAt > 450) {
        float along = (p - f.walkFrom).dot(dir);
        if (!f.stepping && along < -0.18f && std::strstr(loop, "90")) { mirrored = !mirrored; f.loop = {}; return; }
        float span = float(F.now - f.walkAt) / 1000.f, own = (p - f.walkFrom).flat().len() - (f.stepping ? speed * span : 0);
        f.stepping = own < speed * span * 0.35f;
        f.walkAt = F.now; f.walkFrom = p;
    }
    if (!f.stepping) return;
    Vec3 b = p + dir * 0.5f;
    int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(p.x, p.y, p.z, b.x, b.y, b.z, 1 | 2 | 16, f.ped, 7), hit = 0;
    NVec3 e{}, n{}; Entity ent = 0;
    if (N::GET_SHAPE_TEST_RESULT(h, &hit, &e, &n, &ent) == 2 && hit) { f.circle = -f.circle; return; }
    p = p + dir * (speed * F.dt);
    N::SET_ENTITY_COORDS_NO_OFFSET(f.ped, p.x, p.y, p.z, true, true, true);
}

void say(Fighter& f, const char* line) {
    if (F.now < f.chatAt) return;
    f.chatAt = F.now + 4000 + rng.upto(5000);
    N::PLAY_PED_AMBIENT_SPEECH_NATIVE(f.ped, line, "SPEECH_PARAMS_FORCE_SHOUTED", 0);
}

int attackersBusy() {
    int n = 0;
    for (Fighter& f : roster::list) if (f.ped && f.controlled && (f.st == FS::Windup || f.st == FS::Strike)) ++n;
    return n;
}

void beginAttack(Fighter& f, float dist, bool flurry = false) {
    WeaponKind k = kindOf(f.ped);
    bool longer = dist > 1.9f;
    if (!flurry) {
        static const float boxer[] = {0, 0.35f, 0.5f, 0.75f}, others[] = {0, 0.08f, 0.25f, 0.45f};
        f.combo = rng.chance((f.persona == Persona::Boxer ? boxer : others)[cfg.difficulty]) ? 1 + rng.upto(cfg.difficulty >= 2 ? 2 : 1) : 0;
    }
    if (k == WeaponKind::Large || k == WeaponKind::Small || k == WeaponKind::Blade)
        f.mv = kArmed[k == WeaponKind::Large ? 0 : k == WeaponKind::Small ? 1 : 2][longer];
    else if (flurry) f.mv = kFlurry[rng.upto(4)];
    else if (rng.chance(f.persona == Persona::Brute ? 0.40f : 0.12f)) f.mv = kPower[longer ? 1 : 0];
    else if (longer) f.mv = kReach[rng.upto(2)];
    else f.mv = kJab[rng.upto(5)];
    if (!f.run.start(f.ped, f.mv.clip, 0.30f, 8, -4)) { f.nextAttack = F.now + 600; return; }   // held back, so you can see it coming
    f.run.as(Feel::Plain, f.mv.weight);   // held even during the wind-up; the whip comes with the strike
    f.trk.begin(f.ped);
    f.heavyNext = f.mv.flags & MF_UNBLOCKABLE;
    f.loop = {};
    enter(f, FS::Windup, flurry ? 250 : diff().windup + (f.heavyNext ? 160 : 0));
    fx::sound(Snd::Whoosh, N::GET_ENTITY_COORDS(f.ped, true), 0.35f, 0.7f);
    if (f.heavyNext) say(f, "FIGHT");
}

void leave(Fighter& f, bool surrender) {
    release(f, false);
    f.provoked = f.hostile = false;
    crowd::drop(f.ped);
    if (surrender) N::TASK_HANDS_UP(f.ped, 9000, F.me, -1, 0);
    else { N::TASK_SMART_FLEE_PED(f.ped, F.me, 90, -1, false, false); N::SET_PED_KEEP_TASK(f.ped, true); }
    enter(f, FS::Leaving, 9000);
}

void think(Fighter& f) {
    Vec3 to = toMe(f);
    float dist = to.flat().len();
    Vec3 dir = to.flat().norm();

    if (N::IS_PED_RAGDOLL(f.ped) || N::IS_PED_GETTING_UP(f.ped)) {
        if (f.st != FS::Down) { f.run.active = false; f.loop = {}; enter(f, FS::Down, 0); }
        return;
    }
    switch (f.st) {
        case FS::Down:
            f.hits = 0;
            enter(f, FS::Recover, 350 + rng.upto(350));
            // Getting put on the floor makes people reconsider.
            if (f.persona != Persona::Brute && rng.chance(cfg.difficulty >= 3 ? 0.03f : 0.10f)) leave(f, rng.chance(0.4f));
            break;
        case FS::Approach:
        case FS::Free:
            f.st = FS::Approach;
            if (dist < 3.1f) { enter(f, FS::Circle, 0); f.flipAt = F.now + 900 + rng.upto(1600); break; }
            if (F.now - f.taskAt > 1500) {
                N::TASK_GO_TO_ENTITY(f.ped, F.me, -1, 2.2f, dist > 6 ? 2.0f : 1.0f, 1073741824.f, 0);
                f.taskAt = F.now; f.loop = {};
                say(f, rng.chance(0.5f) ? "GENERIC_INSULT_HIGH" : "PROVOKE_GENERIC");
            }
            break;
        case FS::Circle: {
            if (dist > 4.3f) { f.taskAt = 0; f.loop = {}; enter(f, FS::Approach, 0); break; }
            track(f, 300);
            bool ready = F.now > f.nextAttack && F.now > nextTurnAt && !melee::busy() && !pedDown(F.me) && attackersBusy() < diff().attackers;
            if (ready && dist < 3.2f && N::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(f.ped, F.me, 17)) {
                beginAttack(f, dist);
                nextTurnAt = F.now + diff().gapLo + rng.upto(diff().gapHi - diff().gapLo);
                break;
            }
            if (!ready && dist > 2.2f && F.now < f.nextAttack - 1200 && rng.chance(F.dt * 0.07f)) {   // showing off, and wide open for it
                static const char* const n[] = {"taunt_01", "taunt_02", "taunt_04", "taunt_05", "taunt_07"};
                if (f.run.start(f.ped, {D::Taunt, n[rng.upto(5)]}, 1.1f, 5, -5)) { f.loop = {}; enter(f, FS::Recover, 1300); say(f, "GENERIC_INSULT_HIGH"); break; }
            }
            if (F.now > f.flipAt) { f.circle = -f.circle; f.flipAt = F.now + 1200 + rng.upto(2200); }
            float want = F.now > f.nextAttack - 400 ? 1.9f : 2.7f;   // step in when it is nearly your turn
            Vec3 left = leftOf(dir), at = F.pos - to;
            for (Fighter& o : roster::list) {   // spread out instead of queueing in one spot
                if (&o == &f || !o.ped || !o.controlled || o.deadSeen || !N::DOES_ENTITY_EXIST(o.ped)) continue;
                Vec3 gap = at - N::GET_ENTITY_COORDS(o.ped, true);
                if (gap.flat().len() < 1.25f) { f.circle = left.dot(gap) >= 0 ? 1.f : -1.f; f.flipAt = F.now + 900; }
            }
            if (dist > want + 0.45f) footwork(f, "walk_fwd_0_loop", dir, 1.3f);
            else if (dist < want - 0.45f) footwork(f, "walk_bwd_180_loop", dir * -1.f, 1.2f);
            else if ((F.now / 1700 + f.ped) % 3 == 0) footwork(f, "idle", dir, 0);
            else footwork(f, (f.circle > 0) != mirrored ? "walk_fwd_90_loop" : "walk_bwd_-90_loop", left * f.circle, 1.0f);
            if (rng.chance(F.dt * 0.10f)) say(f, "GENERIC_INSULT_HIGH");
            break;
        }
        case FS::Windup:
            track(f, 420);
            if (!f.run.active) { enter(f, FS::Recover, 300); break; }
            if (f.trk.atk && dist < 1.1f && f.run.phase > 0.18f) f.until = std::min(f.until, F.now);
            if (F.now >= f.until || f.run.phase > 0.20f) {
                f.run.base = f.mv.rate; f.run.feel = Feel::Strike; f.lunge = 0;
                enter(f, FS::Strike, 2500);
            }
            break;
        case FS::Strike: {
            if (!f.run.active || F.now > f.until || f.run.phase > 0.72f) {
                if (f.combo > 0 && dist < 2.2f && !pedDown(F.me) && !melee::busy()) { --f.combo; beginAttack(f, dist, true); if (f.st == FS::Windup) break; }
                enter(f, FS::Recover, 380 + rng.upto(300));
                break;
            }
            if (f.run.struck) break;
            if (f.run.phase < 0.30f) track(f, 200);   // commits: sidestepping beats it
            Contact c;
            bool kick = f.mv.flags & MF_KICK, weapon = f.mv.flags & MF_WEAPON;
            // Step into the blow along the line they are facing, so it arrives from outside arm's reach.
            float ideal = weapon ? 1.30f : kick ? 1.10f : 0.95f;
            Vec3 fwd = headingDir(N::GET_ENTITY_HEADING(f.ped));
            if (dist > ideal && f.lunge < 1.6f && f.run.phase < 0.5f && fwd.dot(dir) > 0.75f && F.real > f.run.freezeUntil) {
                float step = std::fmin(dist - ideal, 5.2f * F.dt);
                if (nudge(f.ped, fwd * step)) f.lunge += step; else f.lunge = 9;
            }
            if (f.trk.update(F.me, f.run.phase, weapon ? 0.80f : kick ? 0.42f : 0.36f, c)) {
                HitSpec h; h.atk = f.ped; h.vic = F.me; h.c = c; h.dmg = f.mv.dmg * diff().dmg * (f.persona == Persona::Brute ? 1.2f : 1.f);
                h.weight = f.mv.weight; h.flags = f.mv.flags;
                f.run.struck = true;
                learnContact(f.run.clip.name, f.run.phase);
                HitResult r = applyHit(h);
                if (r == HitResult::Landed) f.run.freeze(60);
                if (r == HitResult::Blocked) {   // like punching a wall
                    f.combo = 0;
                    f.run.start(f.ped, {D::Core, kick ? "recoil_kick" : c.side > 0 ? "recoil_heavy_right" : "recoil_heavy_left"}, 1.0f, 14, -5);
                    enter(f, FS::Recover, 520);
                }
                if (r == HitResult::Dodged) { f.combo = 0; f.nextAttack = F.now + 1200; }
            }
            break;
        }
        case FS::Recover:
        case FS::Dodge:
            if (f.st == FS::Dodge) track(f, 300);
            if (F.now > f.until && (!f.run.active || f.run.phase > 0.7f)) {
                f.nextAttack = F.now + (f.persona == Persona::Boxer ? 300 : 700) + rng.upto(1200);
                f.run.active = false; f.loop = {}; f.taskAt = 0;
                enter(f, FS::Circle, 0);
            }
            break;
        case FS::React:
            if (F.now > f.until && (!f.run.active || f.run.phase > 0.6f)) {
                f.run.active = false; f.loop = {};
                enter(f, FS::Recover, f.persona == Persona::Boxer ? 60 : 180);
                f.nextAttack = std::min(f.nextAttack, F.now + 500);   // stung fighters answer back
            }
            break;
        case FS::Broken:
            if (!f.run.active) f.run.start(f.ped, {D::Taunt, (F.now & 1) ? "damage_01" : "damage_03"}, 0.9f, 4, -4);
            if (F.now > f.until) { f.poise = f.maxPoise * 0.6f; f.run.stop(-4); enter(f, FS::Recover, 200); }
            break;
        case FS::Grabbed:
            if (!f.run.active && !melee::busy()) enter(f, FS::Recover, 500);
            else if (F.now - f.t0 > 6000) enter(f, FS::Recover, 200);
            break;
        case FS::Leaving: break;
    }
}
}  // namespace

void release(Fighter& f, bool resume) {
    if (!f.controlled) return;
    f.controlled = false;
    f.loop = {};
    f.combo = 0;
    f.angryAt = F.now;
    if (!N::DOES_ENTITY_EXIST(f.ped)) return;
    N::SET_PED_CONFIG_FLAG(f.ped, 122, false);
    N::SET_PED_CONFIG_FLAG(f.ped, 188, false);
    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(f.ped, false);
    N::CLEAR_FACIAL_IDLE_ANIM_OVERRIDE(f.ped);
    N::TASK_CLEAR_LOOK_AT(f.ped);
    if (resume && !N::IS_ENTITY_DEAD(f.ped, false)) N::TASK_COMBAT_PED(f.ped, F.me, 0, 16);
}

void provoke(Fighter& f) {
    if (f.hostile || f.mission) return;
    f.chatAt = 0;
    if (f.persona == Persona::Coward) { leave(f, rng.chance(0.25f)); return; }
    f.provoked = f.hostile = true;
    f.angryAt = F.now;
    say(f, "CHALLENGE_ACCEPTED_GENERIC");
}

void onHit(Fighter& f, const HitSpec& h, HitResult r) {
    crowd::drop(h.vic);
    if (r == HitResult::Killed || r == HitResult::None) return;
    if (h.atk == F.me && !f.hostile && !h.paired) provoke(f);
    if (f.st == FS::Leaving) return;
    f.loop = {};
    if (r == HitResult::Broke) {
        f.run.start(f.ped, {D::Core, "hit_heavy_finishing_move"}, 1.0f, 12, -3, f.mission && !f.controlled ? 48 : 0);
        f.run.struck = true; f.run.freeze(90);
        enter(f, FS::Broken, 2600);
        say(f, "GENERIC_CURSE_HIGH");
    } else if (r == HitResult::Blocked) enter(f, FS::Recover, 260);
    else if (N::IS_PED_RAGDOLL(f.ped)) enter(f, FS::Down, 0);
    else if (h.paired) enter(f, FS::Grabbed, 0);
    else if (f.st != FS::Broken) enter(f, FS::React, 240 + 70 * int(h.weight));
}

// A punch is on its way to this person. Good fighters sometimes see it.
void threaten(Ped p, Weight w) {
    Fighter* f = roster::find(p);
    if (!f || !f->controlled || (f->st != FS::Circle && f->st != FS::Recover) || pedDown(p)) return;
    static const float base[] = {0.03f, 0.09f, 0.16f, 0.24f};
    float c = base[cfg.difficulty] * (f->persona == Persona::Boxer ? 2.0f : f->persona == Persona::Brute ? 0.4f : 1.f) * (w >= Weight::Heavy ? 1.7f : 1.f);
    if (!rng.chance(c)) return;
    static const char* const n[] = {"dodge_generic_l", "dodge_generic_r", "dodge_generic_centre"};
    if (!f->run.start(p, {D::Core, n[rng.upto(3)]}, 1.2f, 14, -5)) return;
    f->loop = {};
    enter(*f, FS::Dodge, 420);
    f->guardAt = F.now + 380;
}

void scare(Vec3 at, float radius, int ms, float fleeChance) {
    nextTurnAt = std::max(nextTurnAt, F.now + ms);
    for (Fighter& f : roster::list) {
        if (!f.ped || !f.hostile || f.deadSeen || !f.controlled || f.st == FS::Grabbed || f.st == FS::Down) continue;
        if ((N::GET_ENTITY_COORDS(f.ped, true) - at).len() > radius) continue;
        f.nextAttack = std::max(f.nextAttack, F.now + ms);
        float nerve = f.persona == Persona::Brute ? 0.2f : f.persona == Persona::Coward ? 2.f : 1.f;
        if (rng.chance(fleeChance * nerve)) leave(f, rng.chance(0.35f));
    }
}

void reset() { nextTurnAt = 0; }   // the game clock restarts with every session

void update() {
    for (Fighter& f : roster::list) {
        if (!f.ped || f.deadSeen) continue;
        if (f.st == FS::Leaving) { if (F.now > f.until) f.st = FS::Free; continue; }
        bool own = eligible(f);
        if (own && !f.controlled && f.st != FS::Grabbed) takeOver(f);
        else if (!own && f.controlled) { release(f, f.hostile); f.st = FS::Free; continue; }
        if (f.controlled) think(f);
        else if (f.st == FS::Grabbed && (F.now - f.t0 > 6000 || (!f.run.active && !melee::busy()))) f.st = FS::Free;
        else if ((f.st == FS::React || f.st == FS::Recover || f.st == FS::Down) && F.now - f.t0 > 900) f.st = FS::Free;
        else if (f.st == FS::Broken && F.now > f.until) { f.st = FS::Free; f.poise = f.maxPoise; }
    }
}
}  // namespace ai
