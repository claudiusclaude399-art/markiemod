// Gunplay: recoil with a point of aim to manage, wounds that mean something, and incoming fire you feel.
#include "game.h"

namespace guns {
namespace {
struct Kick { Hash group; float pitch, yaw, shake; };
const Kick kKicks[] = {
    {joaat("GROUP_PISTOL"), 0.55f, 0.22f, 0.10f}, {joaat("GROUP_SMG"), 0.30f, 0.26f, 0.08f}, {joaat("GROUP_RIFLE"), 0.42f, 0.24f, 0.11f},
    {joaat("GROUP_MG"), 0.36f, 0.34f, 0.13f}, {joaat("GROUP_SHOTGUN"), 1.90f, 0.40f, 0.34f}, {joaat("GROUP_SNIPER"), 2.40f, 0.30f, 0.38f},
};
struct State { float pitchDebt = 0, yawDebt = 0, climb = 0, heat = 0; int shots = 0, lastShot = 0, nextBlast = 0; Vec3 lastImpact; int playerHealth = 0; } s;
struct Watch { Ped ped = 0; int health = 0; int woundAt = 0; bool limp = false; } watch[16];

Watch* watchOf(Ped p, bool add) {
    for (Watch& w : watch) if (w.ped == p) return &w;
    if (!add) return nullptr;
    for (Watch& w : watch)
        if (!w.ped || !N::DOES_ENTITY_EXIST(w.ped) || N::IS_ENTITY_DEAD(w.ped, false)) { w = {p, N::GET_ENTITY_HEALTH(p), 0, false}; return &w; }
    return nullptr;
}

Region regionOf(int bone) {
    switch (bone) {
        case B::Head: case B::Neck: return Region::Head;
        case B::LThigh: case B::RThigh: case B::LShin: case B::RShin: case B::LFoot: case B::RFoot: return Region::Legs;
        default: return Region::Body;
    }
}
bool isArm(int b) { return b == B::LHand || b == B::RHand || b == B::LElbow || b == B::RElbow || b == 0xB1C5 || b == 0x9D4D; }

void wound(Watch& w, int lost, Hash group) {
    Ped p = w.ped;
    int bone = 0;
    N::GET_PED_LAST_DAMAGE_BONE(p, &bone);
    Vec3 dir = (N::GET_ENTITY_COORDS(p, true) - F.pos).norm();
    bool shotgun = group == joaat("GROUP_SHOTGUN"), big = shotgun || group == joaat("GROUP_SNIPER");
    bool dead = N::IS_ENTITY_DEAD(p, false);
    if (dead) {   // let the round carry the body, once
        if (N::IS_PED_RAGDOLL(p))
            N::APPLY_FORCE_TO_ENTITY(p, 1, dir.x * (big ? 7 : 2.5f) * cfg.knockback / 100, dir.y * (big ? 7 : 2.5f) * cfg.knockback / 100, big ? 1.4f : 0.3f, 0, 0, 0,
                                     regionOf(bone) == Region::Head ? RC::Head : RC::Chest, false, true, true, false, true);
        return;
    }
    if (F.now - w.woundAt < 350) return;
    w.woundAt = F.now;
    bool scripted = N::IS_ENTITY_A_MISSION_ENTITY(p);
    if (regionOf(bone) == Region::Legs) {
        if (rng.chance(0.65f)) knockdown(p, dir, 2.5f, bone == B::LThigh || bone == B::LShin || bone == B::LFoot ? RC::LShin : RC::RShin, 900, true);
        if (!w.limp && !scripted && N::HAS_CLIP_SET_LOADED("move_m@injured")) { w.limp = true; N::SET_PED_MOVEMENT_CLIPSET(p, "move_m@injured", 0.4f); }
    } else if (isArm(bone)) {
        if (!scripted && rng.chance(0.30f)) N::SET_PED_DROPS_WEAPON(p);
        else if (!scripted) N::SET_PED_ACCURACY(p, 8);
    } else if (shotgun && (N::GET_ENTITY_COORDS(p, true) - F.pos).len() < 9) knockdown(p, dir, 9, RC::Chest, 1500, false);
    else if (lost > 25 && rng.chance(0.5f)) knockdown(p, dir, 3.5f, RC::Chest, 800, true);
    if (rng.chance(0.4f)) N::PLAY_PAIN(p, 6, 0, 0);
}
}  // namespace

void reset() { s = {}; for (Watch& w : watch) w = {}; }

void update() {
    if (!cfg.guns) return;
    Hash group = N::GET_WEAPONTYPE_GROUP(F.weapon);
    const Kick* k = nullptr;
    for (const Kick& c : kKicks) if (c.group == group) k = &c;
    if (!N::HAS_CLIP_SET_LOADED("move_m@injured")) N::REQUEST_CLIP_SET("move_m@injured");

    // Recoil: each shot owes some climb, paid out over a few frames, then partly given back.
    if (k && N::IS_PED_SHOOTING(F.me) && F.now - s.lastShot > 25) {
        s.lastShot = F.now; ++s.shots;
        s.heat = std::fmin(1.f, s.heat + 0.12f);
        bool aim = N::IS_PLAYER_FREE_AIMING(F.player), moving = N::GET_ENTITY_SPEED(F.me) > 1.2f;
        float m = F.style->recoil * (aim ? 1.f : 1.5f) * (moving && F.style->id != Southside ? 1.25f : 1.f) * (N::GET_PED_STEALTH_MOVEMENT(F.me) ? 0.8f : 1.f);
        s.pitchDebt += k->pitch * m * (0.8f + 0.5f * s.heat);
        s.yawDebt += k->yaw * m * rng.range(-1, 1);
        fx::shake(k->shake * (0.8f + 0.6f * s.heat));
    }
    if (std::fabs(s.pitchDebt) > 0.01f || std::fabs(s.yawDebt) > 0.01f) {
        float a = clampv(F.dt * 16.f, 0.f, 1.f), dp = s.pitchDebt * a, dy = s.yawDebt * a;
        N::SET_GAMEPLAY_CAM_RELATIVE_PITCH(N::GET_GAMEPLAY_CAM_RELATIVE_PITCH() + dp, 1.f);
        if (!N::IS_PLAYER_FREE_AIMING(F.player)) N::SET_GAMEPLAY_CAM_RELATIVE_HEADING(N::GET_GAMEPLAY_CAM_RELATIVE_HEADING() + dy);
        s.pitchDebt -= dp; s.yawDebt -= dy;
        s.climb += dp;
    }
    if (F.now - s.lastShot > 140 && s.climb > 0.02f) {   // the shooter settles about half of the climb by themselves
        float back = std::fmin(s.climb, s.climb * F.dt * 5.f + 0.01f);
        N::SET_GAMEPLAY_CAM_RELATIVE_PITCH(N::GET_GAMEPLAY_CAM_RELATIVE_PITCH() - back * 0.5f, 1.f);
        s.climb -= back;
    }
    s.heat = std::fmax(0.f, s.heat - F.dt * 1.1f);

    if (k) {   // heavier impacts where rounds strike
        NVec3 at{};
        if (F.now - s.lastShot < 200 && N::GET_PED_LAST_WEAPON_IMPACT_COORD(F.me, &at)) {
            Vec3 p = toVec(at);
            if ((p - s.lastImpact).len() > 0.05f) {
                s.lastImpact = p;
                bool big = group == joaat("GROUP_SHOTGUN") || group == joaat("GROUP_SNIPER");
                if (big || s.shots % 3 == 0) fx::dust(p, big ? 0.40f : 0.18f);
            }
        }
        // Watch whoever is under the sights and anyone hostile nearby for fresh wounds.
        Entity aimed = 0;
        if (N::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(F.player, &aimed) && aimed && N::IS_ENTITY_A_PED(aimed) && N::IS_PED_HUMAN(aimed)) watchOf(aimed, true);
        for (Fighter& f : roster::list) if (f.ped && f.hostile) watchOf(f.ped, true);
    }
    for (Watch& w : watch) {
        if (!w.ped) continue;
        if (!N::DOES_ENTITY_EXIST(w.ped)) { w = {}; continue; }
        int h = N::GET_ENTITY_HEALTH(w.ped);
        if (h < w.health && k && F.now - s.lastShot < 600 && !N::IS_PED_IN_ANY_VEHICLE(w.ped, false) && N::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(w.ped, F.me, true))
            wound(w, w.health - h, group);
        w.health = h;
        if (N::IS_ENTITY_DEAD(w.ped, false)) w = {};
    }

    // Incoming fire: near misses squeeze the view, hits jolt it, blasts ring in the ears.
    if (N::IS_BULLET_IN_AREA(F.pos.x, F.pos.y, F.pos.z + 0.5f, 2.2f, false)) { fx::suppress(0.16f); fx::shake(0.14f); }
    if (N::HAS_BULLET_IMPACTED_IN_AREA(F.pos.x, F.pos.y, F.pos.z, 2.4f, false, true)) fx::suppress(0.05f);
    if (F.now > s.nextBlast && N::IS_EXPLOSION_IN_SPHERE(-1, F.pos.x, F.pos.y, F.pos.z, 9.f)) {
        s.nextBlast = F.now + 2500;
        fx::ui(Snd::Ring, 0.8f); fx::suppress(0.9f); fx::shake(1.1f); fx::rumble(400, 230);
    }
    int hp = N::GET_ENTITY_HEALTH(F.me);
    if (s.playerHealth - hp > 4 && !melee::engaged()) { fx::shake(0.35f); fx::suppress(0.2f); fx::rumble(120, 160); }
    s.playerHealth = hp;
}
}  // namespace guns
