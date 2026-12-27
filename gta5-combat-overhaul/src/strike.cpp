#include "game.h"

namespace {
constexpr int kBones[StrikeTracker::kLimbs] = {B::RHand, B::LHand, B::RFoot, B::LFoot, B::Head, B::RElbow, B::LElbow, B::RShin, B::LShin};
struct Zone { int bone; float radius; Region region; };
constexpr Zone kZones[] = {{B::Head, 0.24f, Region::Head}, {B::Chest, 0.30f, Region::Body}, {B::Belly, 0.28f, Region::Body},
                           {B::Pelvis, 0.28f, Region::Body}, {B::LShin, 0.22f, Region::Legs}, {B::RShin, 0.22f, Region::Legs}};
}

void StrikeTracker::begin(Ped a) { *this = {}; atk = a; }

// Reports a blow when a limb actually reaches the body, or when the fastest limb hits full stretch
// with the target inside its reach (which covers frames where the fist passes through between samples).
bool StrikeTracker::update(Ped vic, float phase, float reach, Contact& out) {
    if (!N::DOES_ENTITY_EXIST(atk) || !N::DOES_ENTITY_EXIST(vic) || F.dt <= 0) return false;
    Vec3 a = N::GET_ENTITY_COORDS(atk, true), v = N::GET_ENTITY_COORDS(vic, true);
    Vec3 to = (v - a).flat();
    float dist = to.len();
    to = dist > 0.05f ? to * (1 / dist) : headingDir(N::GET_ENTITY_HEADING(atk));

    Vec3 zone[6];
    for (int i = 0; i < 6; ++i) zone[i] = N::GET_PED_BONE_COORDS(vic, kZones[i].bone, 0, 0, 0);

    int best = -1; float bestScore = 0; bool touch = false; int bestZone = 1;
    Vec3 bestDir; float bestSpeed = 0;
    for (int i = 0; i < kLimbs; ++i) {
        Limb& l = limb[i];
        Vec3 p = N::GET_PED_BONE_COORDS(atk, kBones[i], 0, 0, 0);
        float ext = (p - a).dot(to);
        if (!primed) { l.p = p; l.ext = l.ext0 = l.maxExt = ext; continue; }
        Vec3 vel = (p - l.p) * (1 / F.dt);
        float toward = vel.dot(to), speed = vel.len();
        l.p = p; l.ext = ext;
        l.maxExt = std::fmax(l.maxExt, ext);
        l.maxV = std::fmax(l.maxV, toward);
        if (phase < 0.05f || F.real < quietUntil) continue;

        int z = 0; float zd = 99;
        for (int k = 0; k < 6; ++k) { float d = (zone[k] - p).len() - kZones[k].radius; if (d < zd) { zd = d; z = k; } }
        bool hands = i < 4;
        if (zd < 0.10f && toward > 1.0f && speed > 1.6f) {
            float s = speed + (hands ? 2.f : 0.f) + 100;   // a real touch always beats an estimate
            if (s > bestScore) { best = i; bestScore = s; touch = true; bestZone = z; bestDir = vel.norm(); bestSpeed = speed; }
        } else if (hands && l.maxExt - l.ext0 > 0.20f && l.maxV > 2.2f && ext < l.maxExt - 0.02f && phase > 0.10f && dist < l.maxExt + reach) {
            float facing = std::fabs(wrapDeg(dirHeading(to) - N::GET_ENTITY_HEADING(atk)));
            float s = l.maxV + l.maxExt;
            if (facing < 60 && !touch && s > bestScore) { best = i; bestScore = s; bestZone = z; bestDir = to; bestSpeed = l.maxV; }
        }
    }
    if (!primed) { primed = true; return false; }
    if (best < 0) return false;
    out = {};
    out.bone = kZones[bestZone].bone;
    out.pos = zone[bestZone];
    out.dir = (bestDir * 0.45f + to).norm();
    out.speed = bestSpeed;
    out.region = kZones[bestZone].region;
    out.touch = touch;
    // Which side of the body took it, from the victim's point of view (positive is their left).
    out.side = (a - v).norm().dot(leftOf(headingDir(N::GET_ENTITY_HEADING(vic)))) - bestDir.dot(leftOf(headingDir(N::GET_ENTITY_HEADING(vic)))) * 0.6f;
    quietUntil = F.real + 170;
    for (Limb& l : limb) { l.ext0 = l.maxExt = l.ext; l.maxV = 0; }
    return true;
}
