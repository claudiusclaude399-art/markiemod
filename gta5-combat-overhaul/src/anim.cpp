#include "game.h"

namespace anim {
namespace {
struct Slot { bool asked = false, exists = true, loaded = false; } slots[32];
int indexOf(const char* d) {
    for (int i = 0; i < kPlayerDictCount; ++i) if (kPlayerDicts[i] == d || !std::strcmp(kPlayerDicts[i], d)) return i;
    return -1;
}
}

void reset() { for (Slot& s : slots) s = {}; }

void stream() {
    int pending = 0;
    for (int i = 0; i < kPlayerDictCount && pending < 3; ++i) {
        Slot& s = slots[i];
        if (s.loaded || !s.exists) continue;
        if (!s.asked) {
            s.asked = true;
            s.exists = N::DOES_ANIM_DICT_EXIST(kPlayerDicts[i]);
            if (!s.exists) { logLine("animation set %s is not in this game version, using fallbacks", kPlayerDicts[i]); continue; }
        }
        N::REQUEST_ANIM_DICT(kPlayerDicts[i]);
        s.loaded = N::HAS_ANIM_DICT_LOADED(kPlayerDicts[i]);
        if (!s.loaded) ++pending;
    }
}

bool ready(const char* d) { int i = indexOf(d); return i >= 0 && slots[i].loaded; }

Clip resolve(Clip c) {
    if (!c) return {};
    // First person has its own framing for most moves; an empty duration means it lacks this one.
    if (F.firstPerson && ready(D::Fps) && !std::strncmp(c.dict, "melee@unarmed@", 14) && N::GET_ANIM_DURATION(D::Fps, c.name) > 0.05f)
        return {D::Fps, c.name};
    if (ready(c.dict)) return c;
    // Wild and psycho clips share names with the core set, so core can stand in while they stream.
    if (ready(D::Core) && N::GET_ANIM_DURATION(D::Core, c.name) > 0.05f) return {D::Core, c.name};
    return {};
}

void release() {
    for (int i = 0; i < kPlayerDictCount; ++i) if (slots[i].loaded || slots[i].asked) N::REMOVE_ANIM_DICT(kPlayerDicts[i]);
    reset();
}
}  // namespace anim

namespace {
struct Contacts { const char* clip; float at; } known[96];
int knownCount = 0;
float ease(float u) { u = clampv(u, 0.f, 1.f); return u * u * (3 - 2 * u); }
}

float contactPhase(const char* clip) {
    for (int i = 0; i < knownCount; ++i) if (!std::strcmp(known[i].clip, clip)) return known[i].at;
    return 0.30f;
}

void learnContact(const char* clip, float phase) {
    phase = clampv(phase, 0.10f, 0.65f);
    for (int i = 0; i < knownCount; ++i) if (!std::strcmp(known[i].clip, clip)) { known[i].at = lerpf(known[i].at, phase, 0.35f); return; }
    if (knownCount < int(sizeof known / sizeof *known)) known[knownCount++] = {clip, phase};
}

bool ClipRun::start(Ped p, Clip c, float rate, float blendIn, float blendOut, int flags, float from) {
    c = anim::resolve(c);
    if (!c || !N::DOES_ENTITY_EXIST(p)) return false;
    float d = N::GET_ANIM_DURATION(c.dict, c.name);
    if (d < 0.05f) return false;
    if (active && ped == p && (mode & 32)) N::STOP_ANIM_TASK(p, clip.dict, clip.name, -16);   // or the old gesture keeps playing on top
    N::TASK_PLAY_ANIM(p, c.dict, c.name, blendIn, blendOut, -1, flags, from, false, false, false);
    *this = {};
    ped = p; clip = c; mode = flags; dur = d; base = rate; phase = from; t0 = F.now; active = true;
    hitAt = contactPhase(c.name);
    return true;
}

void ClipRun::update() {
    if (!active) return;
    if (!N::DOES_ENTITY_EXIST(ped)) { active = false; return; }
    if (N::IS_ENTITY_PLAYING_ANIM(ped, clip.dict, clip.name, 3)) {
        seen = true;
        phase = N::GET_ENTITY_ANIM_CURRENT_TIME(ped, clip.dict, clip.name);
    } else if (seen || age() > 350) { active = false; return; }   // finished, interrupted, or refused by the game
    if (age() > int(dur * 1000 / std::fmax(0.2f, base)) + 1500) { stop(); return; }
    if (!seen) return;

    // The original clips are evenly paced. Re-timing them is what makes a blow read as thrown rather than played:
    // weight loads slowly, the limb whips through the last stretch, everything stops on contact, then it drags free.
    static const float coil[] = {0.96f, 0.84f, 0.72f, 0.68f}, whip[] = {1.22f, 1.36f, 1.55f, 1.60f}, drag[] = {0.86f, 0.70f, 0.50f, 0.46f};
    static const float snap[] = {1.15f, 1.28f, 1.42f, 1.50f};
    if (struck && struckAt < 0) struckAt = phase;
    float r = base;
    if (F.real < freezeUntil) r = 0.02f;
    else if (feel == Feel::Strike && !struck)
        r *= phase > hitAt * 1.3f ? 1.08f : lerpf(coil[heft], whip[heft], ease((phase / hitAt - 0.30f) / 0.50f));
    else if (feel == Feel::Strike) r *= lerpf(drag[heft], 1.10f, ease((phase - struckAt) / 0.20f));
    else if (feel == Feel::Reaction) r *= lerpf(snap[heft], 0.90f, ease((phase - struckAt) / 0.40f));
    r = std::fmin(r, 2.3f);
    if (std::fabs(r - applied) > 0.02f) { N::SET_ENTITY_ANIM_SPEED(ped, clip.dict, clip.name, r); applied = r; }
}

void ClipRun::freeze(int ms) { freezeUntil = F.real + ms; }

void ClipRun::stop(float blend) {
    if (active && N::DOES_ENTITY_EXIST(ped)) N::STOP_ANIM_TASK(ped, clip.dict, clip.name, blend);
    active = false;
}
