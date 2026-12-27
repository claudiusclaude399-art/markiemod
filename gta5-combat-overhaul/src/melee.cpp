// The player's side of a fight: input, target choice, strings, dodges, reversals, throws, finishers.
#include "game.h"

namespace melee {
namespace {
enum class PS : uint8_t { Idle, Attack, Dodge, Guard, Hurt, Takedown, Down };
enum Buf { BLight, BHeavy, BDodge, BGrab, BSignature, BCount };

struct State {
    PS st = PS::Idle;
    int t0 = 0, until = 0;
    Ped tgt = 0;
    ClipRun run, gesture; StrikeTracker trk; Move mv;
    bool landed = false, paired = false, turning = false, throwing = false, whooshed = false;
    float landedAt = 0, glide = 0;
    int chain = 0, chainAt = 0, stringNo = 0;
    Vec3 push;
    int lookAt = 0, spokeAt = 0, reportAt = 0;
    const Routine* rt = nullptr; int beat = 0, beatAt = 0; bool beatHit = false, lastWasRoutine = false; int lastRoutine = -1;
    double buf[BCount] = {};
    double heavyDown = 0; bool heavyArmed = false;
    Vec3 dodgeDir;
    float adr = 0;
    int rhythm = 0, rhythmAt = 0;
    int iframe = 0, parry = 0, armor = 0, counter = 0, fury = 0, sure = 0, dodgeReady = 0;
    int fightAt = -100000, adrAt = -100000;
    bool engaged = false, announced = false, actionMode = false, lastKick = false, intercepting = false;
    const Takedown* td = nullptr; int lastTd = -1; bool tdRear = false; Vec3 throwDir; int tdHits = 0; bool tdDone = false; float tdDist = 1;
    int victoryAt = 0;
    double pulseAt = 0;
} s;

const MoveSet& moves() { const MoveSet* w = weaponSet(F.kind); return w ? *w : F.style->set; }
bool meleeReady() { return F.kind != WeaponKind::Gun && F.kind != WeaponKind::Other; }
float healthFrac(Ped p) {
    return clampv(float(N::GET_ENTITY_HEALTH(p) - 100) / std::fmax(1.f, float(N::GET_PED_MAX_HEALTH(p) - 100)), 0.f, 1.f);
}
Vec3 posOf(Ped p) { return N::GET_ENTITY_COORDS(p, true); }
bool buffered(Buf b, int ms = 260) { return s.buf[b] > 0 && F.real - s.buf[b] < ms; }
bool take(Buf b, int ms = 260) { bool r = buffered(b, ms); if (r) s.buf[b] = 0; return r; }

Vec3 stick() {
    float x = N::GET_CONTROL_NORMAL(0, C::MoveLR), y = -N::GET_CONTROL_NORMAL(0, C::MoveUD);
    if (x * x + y * y < 0.09f) return {};
    Vec3 fwd = headingDir(N::GET_GAMEPLAY_CAM_ROT(2).z);
    return (fwd * y - leftOf(fwd) * x).norm();
}

void turnTo(Ped p, float want, float degPerSec) {
    float h = N::GET_ENTITY_HEADING(p), d = wrapDeg(want - h), m = degPerSec * F.dt;
    N::SET_ENTITY_HEADING(p, h + clampv(d, -m, m));
}

bool friendly(Ped p) {
    if (N::IS_PED_GROUP_MEMBER(p, N::GET_PLAYER_GROUP(F.player))) return true;
    int r = N::GET_RELATIONSHIP_BETWEEN_PEDS(p, F.me);
    return r == 0 || r == 1;
}

Ped pickTarget(Vec3 want) {
    Entity locked = 0;
    N::GET_PLAYER_TARGET_ENTITY(F.player, &locked);
    bool aimed = want.len() > 0.1f;
    Vec3 cam = headingDir(N::GET_GAMEPLAY_CAM_ROT(2).z), dir = aimed ? want : (cam + headingDir(F.heading) * 0.6f).norm();
    Ped best = 0; float bestScore = 99;
    for (Fighter& f : roster::list) {
        if (!f.ped || f.deadSeen || !pedUsable(f.ped)) continue;
        Vec3 to = posOf(f.ped) - F.pos;
        float dist = to.flat().len();
        if (dist > 6.2f || std::fabs(to.z) > 1.6f) continue;
        if (!f.hostile && f.ped != locked && friendly(f.ped)) continue;
        float ang = std::fabs(wrapDeg(dirHeading(to) - dirHeading(dir)));
        if (!f.hostile && f.ped != locked && (ang > 42 || dist > 2.6f)) continue;
        if (f.hostile && ang > 120 && dist > 2.2f) continue;
        float score = dist + ang / 45 * (aimed ? 1.7f : 1.0f) + (f.hostile ? 0 : 2.f) + (pedDown(f.ped) ? 1.2f : 0)
                    - (f.ped == locked ? 2.f : 0) - (f.st == FS::Broken ? 0.7f : 0) - (f.ped == s.tgt && !aimed ? 0.6f : 0);
        if (score < bestScore) { bestScore = score; best = f.ped; }
    }
    return best;
}

float speedMul() {
    float v = F.style->speed;
    if (F.style->id == Southside) v *= 1 + 0.028f * std::fmin(8.f, float(s.rhythm));
    if (F.now < s.fury) v *= F.style->id == Southside ? 1.32f : 1.14f;
    return clampv(v, 0.8f, 1.65f);
}

void setState(PS st, int ms) { s.st = st; s.t0 = F.now; s.until = F.now + ms; }

void speak(const char* line, int gapMs) {
    if (F.now < s.spokeAt) return;
    s.spokeAt = F.now + gapMs;
    N::PLAY_PED_AMBIENT_SPEECH_NATIVE(F.me, line, "SPEECH_PARAMS_FORCE", 0);
}

void gesture(Clip c, float rate) { s.gesture.start(F.me, c, rate, 4, -5, 48); }   // upper body only, never takes control away

bool begin(const Move& m, Ped tgt, bool paired = false, float extraRate = 1) {
    if (s.gesture.active) s.gesture.stop(-16);
    // Inside a string the lead-in is skipped and blended through, so one blow grows out of the last.
    bool flowing = s.landed && s.run.active && !paired;
    if (!s.run.start(F.me, m.clip, m.rate * speedMul() * extraRate, flowing ? 7.f : 11.f, -5, 0, flowing ? 0.05f : 0.f)) return false;
    s.run.as(Feel::Strike, m.weight);
    s.mv = m; s.tgt = tgt; s.landed = s.turning = s.throwing = s.whooshed = false; s.paired = paired; s.glide = 0;
    s.trk.begin(F.me);
    setState(PS::Attack, 4000);
    s.chainAt = s.fightAt = F.now;
    const char* face = N::IS_PED_MALE(F.me) || F.who < 3 ? "facials@gen_male@base" : "facials@gen_female@base";
    N::PLAY_FACIAL_ANIM(F.me, m.weight >= Weight::Heavy ? "melee_effort_3" : "melee_effort_1", face);
    if (tgt && !paired && F.now >= s.sure) ai::threaten(tgt, m.weight);
    return true;
}

bool canFinish(Ped p) {
    if (!p || !pedUsable(p) || pedDown(p)) return false;
    Fighter* f = roster::find(p);
    if (!f || (f->mission && !f->hostile)) return false;
    if (f->mission && !N::GET_ENTITY_CAN_BE_DAMAGED(p)) return false;
    return (f->st == FS::Broken || healthFrac(p) < 0.30f) && (posOf(p) - F.pos).flat().len() < 2.4f;
}

// Distance the two halves of a takedown were animated at, when the clips carry it.
float authoredGap(const Takedown& t, Clip a, Clip v) {
    Vec3 pa = N::GET_ANIM_INITIAL_OFFSET_POSITION(a.dict, a.name, 0, 0, 0, 0, 0, 0, 0, 2);
    Vec3 pv = N::GET_ANIM_INITIAL_OFFSET_POSITION(v.dict, v.name, 0, 0, 0, 0, 0, 0, 0, 2);
    float d = (pa - pv).flat().len();
    return d > 0.55f && d < 1.9f ? d : t.dist;
}

bool startBeat(Fighter& f) {
    const Beat& b = s.rt->beat[s.beat];
    if (!s.run.start(F.me, b.atk, b.rate, 9, -5, 0, s.beat ? 0.04f : 0.f)) return false;
    s.run.as(Feel::Strike, b.weight);
    f.run.start(s.tgt, b.vic, b.rate, 6, -4);
    f.run.freeze(b.atk.name[0] == 'd' ? 0 : 50);   // the reaction waits for the blow
    s.trk.begin(F.me);
    s.tdDist = b.gap; s.beatAt = F.now; s.beatHit = false; s.whooshed = false;
    if (s.beat + 1 == s.rt->n) fx::cutFinisherCam();
    return true;
}

bool startTakedown(Ped vic) {
    Fighter* f = roster::find(vic);
    if (!f) return false;
    Vec3 to = (posOf(vic) - F.pos).flat().norm();
    bool rear = to.dot(headingDir(N::GET_ENTITY_HEADING(vic))) > 0.35f;
    const Span<Takedown>& set = rear ? moves().rear : moves().front;
    int i = rng.upto(set.n);
    if (set.n > 1 && i == s.lastTd) i = (i + 1) % set.n;
    const Takedown& t = set[i];
    Clip a = anim::resolve(t.atk), v = anim::resolve(t.vic);
    if (!a || !v) return false;
    if (std::fabs(posOf(vic).z - F.pos.z) > 0.7f || !N::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(F.me, vic, 17)) return false;
    ai::release(*f, false);
    f->st = FS::Grabbed; f->t0 = f->angryAt = F.now; f->hostile = f->provoked = true; f->push = {};
    crowd::drop(vic);
    if (s.gesture.active) s.gesture.stop(-16);
    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(vic, true);
    N::SET_ENTITY_HEADING(vic, dirHeading(rear ? to : to * -1.f));
    N::SET_ENTITY_HEADING(F.me, dirHeading(to));
    s.rt = nullptr; s.beat = 0; s.tgt = vic;
    const Span<Routine>& rts = moves().routines;
    if (!rear && rts.n && rng.chance(s.lastWasRoutine ? 0.35f : 0.65f)) { s.lastRoutine = s.lastRoutine < 0 ? rng.upto(rts.n) : (s.lastRoutine + 1 + rng.upto(rts.n - 1)) % rts.n; s.rt = &rts[s.lastRoutine]; if (!startBeat(*f)) s.rt = nullptr; }
    s.lastWasRoutine = s.rt != nullptr;
    if (!s.rt) {
        s.tdDist = authoredGap(t, a, v);
        float rate = t.rate * (F.style->id == Badlands ? 1.08f : 1.0f);
        if (!s.run.start(F.me, t.atk, rate, 9, -4)) return false;
        f->run.start(vic, t.vic, rate, 9, -4);
        s.trk.begin(F.me);
    }
    s.beatAt = F.now;
    s.td = &t; s.lastTd = i; s.tdRear = rear; s.tdHits = 0; s.tdDone = false; s.tgt = vic; s.landed = false; s.whooshed = false;
    setState(PS::Takedown, 9000);
    s.fightAt = F.now;
    fx::finisherCam(F.me, vic);
    return true;
}

void takedownBlow(const Contact& c) {
    ++s.tdHits;
    uint8_t flags = F.kind == WeaponKind::Blade ? MF_BLADE : F.kind != WeaponKind::Fists ? MF_WEAPON : 0;
    fx::impact(s.tgt, c, Weight::Launch, flags, false);
    if (s.tdHits == 1) {
        fx::slowmo(0.28f, 300, 240);
        if (cfg.blood) N::APPLY_PED_DAMAGE_PACK(s.tgt, s.rt ? s.rt->wound : s.td->wound, 0.f, 1.f);
        if (cfg.blood == 2) N::APPLY_PED_DAMAGE_PACK(F.me, "Splashback_Torso_0", 0.f, 1.f);
    }
    crowd::gasp(false);
    s.run.freeze(120);
    if (Fighter* f = roster::find(s.tgt)) f->run.freeze(120);
    s.run.struck = true;
}

void finishTakedown() {
    if (s.tdDone) return;
    s.tdDone = true;
    if (N::DOES_ENTITY_EXIST(s.tgt) && !N::IS_ENTITY_DEAD(s.tgt, false)) {
        knockdown(s.tgt, s.rt ? s.throwDir : headingDir(N::GET_ENTITY_HEADING(F.me)), s.rt ? 9.f : 3.5f, s.rt ? RC::Chest : RC::Head, 3000, false);
        N::APPLY_DAMAGE_TO_PED(s.tgt, N::GET_ENTITY_HEALTH(s.tgt) + 50, false, F.me, 0);
        HitSpec h; h.atk = F.me; h.vic = s.tgt; h.weight = Weight::Heavy;
        onKill(s.tgt, h);
    }
    if (Fighter* f = roster::find(s.tgt)) f->run.active = false;
}

// A routine lands every beat; the last one ends it on the blow itself, so the body leaves with the punch.
void updateRoutine(Fighter& f, Vec3 to) {
    const Beat& b = s.rt->beat[s.beat];
    bool last = s.beat + 1 == s.rt->n, evade = b.atk.name[0] == 'd', kick = std::strstr(b.atk.name, "kick") != nullptr;
    if (!s.whooshed && s.run.phase > 0.08f) { s.whooshed = true; fx::sound(b.weight >= Weight::Heavy ? Snd::WhooshHeavy : Snd::Whoosh, F.pos, 0.6f); }
    Contact c;
    bool hit = !evade && !s.beatHit && s.trk.update(s.tgt, s.run.phase, 0.6f, c);
    if (hit) learnContact(s.run.clip.name, s.run.phase);
    else if (!evade && !s.beatHit && s.run.phase > std::fmin(s.run.hitAt + 0.08f, b.out - 0.04f)) {
        hit = true;
        c = {}; c.bone = kick && !last ? B::LShin : B::Head; c.region = kick && !last ? Region::Legs : Region::Head;
        c.dir = to.norm(); c.pos = N::GET_PED_BONE_COORDS(s.tgt, c.bone, 0, 0, 0);
    }
    if (hit) {
        static const int stop[] = {55, 80, 110, 150};
        s.beatHit = true; ++s.tdHits; s.run.struck = true;
        fx::impact(s.tgt, c, b.weight, kick ? MF_KICK : 0, false);
        s.run.freeze(stop[int(b.weight)]); f.run.freeze(stop[int(b.weight)] - 15);
        f.run.as(Feel::Reaction, b.weight).struck = true;
        N::PLAY_FACIAL_ANIM(s.tgt, s.beat & 1 ? "pain_2" : "pain_5", "facials@gen_male@base");
        if (last) {
            if (cfg.blood) N::APPLY_PED_DAMAGE_PACK(s.tgt, s.rt->wound, 0.f, 1.f);
            fx::slowmo(0.22f, 420, 320);
            crowd::gasp(false);
            s.throwDir = c.dir;
            finishTakedown();
        }
        return;
    }
    if (!last && s.run.phase > b.out && F.real > s.run.freezeUntil) { ++s.beat; if (!startBeat(f)) finishTakedown(); }
}

bool startAttack(bool heavy) {
    Vec3 want = stick();
    Ped t = pickTarget(want);
    if (!t) return false;
    Vec3 to = posOf(t) - F.pos;
    float dist = to.flat().len(), rel = wrapDeg(dirHeading(to) - N::GET_ENTITY_HEADING(F.me));
    const MoveSet& set = moves();
    if (F.now - s.chainAt > 1100) { s.chain = 0; ++s.stringNo; }
    const Span<Move>& chain = set.string(s.stringNo);

    if (N::IS_PED_RAGDOLL(t) || N::IS_PED_PRONE(t)) {
        if (dist > 2.1f) return begin(set.gap, t);
        Move g = set.ground[rng.upto(set.ground.n)];
        g.weight = Weight::Heavy;
        return begin(g, t);
    }
    if (heavy && canFinish(t) && startTakedown(t)) return true;
    if (N::IS_PED_SPRINTING(F.me) && dist > 2.0f) return begin(set.runner, t);
    if (dist > 1.95f) return begin(set.gap, t);
    if (heavy) { s.chain = 0; return begin(set.heavy[rng.upto(set.heavy.n)], t); }
    Move m = chain[s.chain];
    bool turned = false;
    if (set.turn.left && std::fabs(rel) > 62) {   // someone beside or behind: hit them on the turn
        m.clip = std::fabs(rel) > 128 ? set.turn.back : rel > 0 ? set.turn.left : set.turn.right;
        m.hit = {}; m.flags = (m.flags & MF_ARMOR) | set.turn.flags;
        turned = true;
    }
    if (!begin(m, t)) return false;
    s.turning = turned;
    if (++s.chain >= chain.n) { s.chain = 0; ++s.stringNo; }
    return true;
}

void startSignature() {
    Ped t = pickTarget(stick());
    if (!t) return;
    s.adr = 0;
    s.sure = F.now + 1500;   // nobody slips the opening blow of a signature move
    fx::sound(Snd::Rise, F.pos, 0.9f);
    switch (F.style->id) {
        case Southside:   // Flash Flurry: the string plays itself at blistering speed
            s.fury = F.now + 3200; s.chain = 0; s.rhythm = 8; s.rhythmAt = F.now;
            fx::slowmo(0.55f, 260);
            fx::screen("FocusIn", 700);
            startAttack(false);
            break;
        case OldGuard: {   // Cold Open: drop one man instantly and let the others think about it
            Fighter* f = roster::find(t);
            fx::slowmo(0.25f, 520, 300);
            if (f && !pedDown(t) && (posOf(t) - F.pos).flat().len() < 3.2f && startTakedown(t)) {}
            else startAttack(true);
            ai::scare(F.pos, 11, 2800, 0.35f);
            break;
        }
        case Badlands:   // Meltdown: eight seconds of not feeling anything
            s.fury = s.armor = F.now + 8000;
            fx::screen("REDMIST", 7600);
            N::PLAY_PED_AMBIENT_SPEECH_NATIVE(F.me, "GENERIC_CURSE_HIGH", "SPEECH_PARAMS_FORCE_SHOUTED", 0);
            ai::scare(F.pos, 7, 900, 0.10f);
            startAttack(true);
            break;
        case Crossfire: {   // Clean Sweep: take the legs out from under everyone in reach
            s.fury = F.now + 3000;
            fx::slowmo(0.35f, 420, 260);
            Move m{{D::Core, "low_attack_0"}, {}, 14, 60, Weight::Launch, 1.2f, 0.7f, uint8_t(MF_SWEEP | MF_KICK)};
            begin(m, t);
            for (Fighter& f : roster::list) {
                if (!f.ped || f.ped == t || !f.hostile || f.deadSeen || !pedUsable(f.ped) || pedDown(f.ped)) continue;
                Vec3 d = posOf(f.ped) - F.pos;
                if (d.flat().len() > 2.8f) continue;
                HitSpec h; h.atk = F.me; h.vic = f.ped; h.dmg = 14; h.poise = 60; h.weight = Weight::Launch; h.flags = MF_SWEEP | MF_KICK | MF_UNBLOCKABLE;
                h.c.bone = B::LShin; h.c.region = Region::Legs; h.c.dir = d.flat().norm(); h.c.pos = N::GET_PED_BONE_COORDS(f.ped, B::LShin, 0, 0, 0);
                applyHit(h);
            }
            break;
        }
    }
}

void startDodge() {
    if (F.now < s.dodgeReady) return;
    Vec3 want = stick();
    if (want.len() < 0.1f) {   // neutral: read the punch instead of leaving
        if (F.style->id == Badlands) {
            s.armor = std::max(s.armor, F.now + 750);
            s.run.start(F.me, {D::Taunt, "gesture_left"}, 1.5f, 12, -8, 48);
        } else {
            s.parry = F.now + F.style->parryMs;
            s.run.start(F.me, {D::Core, "dodge_generic_centre"}, 1.05f, 14, -6);
        }
        setState(PS::Guard, 430);
        s.dodgeReady = F.now + 560;
        return;
    }
    float side = want.dot(leftOf(headingDir(F.heading)));
    const char* n = side > 0.45f ? "dodge_generic_l" : side < -0.45f ? "dodge_generic_r" : "dodge_generic_centre";
    if (!s.run.start(F.me, {D::Core, n}, 1.18f * F.style->speed, 14, -6)) return;
    s.iframe = F.now + F.style->dodgeMs;
    s.dodgeDir = want; s.glide = 0;
    setState(PS::Dodge, 620);
    s.dodgeReady = F.now + 520;
    fx::sound(Snd::Whoosh, F.pos, 0.6f, 0.8f);
}

void startGrab() {
    Ped t = pickTarget(stick());
    Fighter* f = roster::find(t);
    if (!f || pedDown(t)) return;
    Vec3 to = (posOf(t) - F.pos).flat();
    if (to.len() > 2.0f) return;
    bool rear = to.norm().dot(headingDir(N::GET_ENTITY_HEADING(t))) > 0.35f;
    bool ok = rear || !f->hostile || f->st == FS::Broken || f->hits >= 3 || f->poise < f->maxPoise * 0.55f || f->persona == Persona::Coward
           || F.style->id == OldGuard;
    if (!ok || F.kind != WeaponKind::Fists) {   // too fresh to grab: a hard shove to make room
        begin({{D::Core, "shove"}, {}, 3, 26, Weight::Medium, 1.12f, 0.6f}, t);
        return;
    }
    Move m{{D::Core, rear ? "plyr_failed_takedown_rear_r_facehit" : "plyr_failed_takedown_front_waisthit"}, {}, 14, 30, Weight::Launch, 1.12f, 0.75f};
    ai::release(*f, false);
    f->st = FS::Grabbed; f->t0 = F.now;
    N::SET_ENTITY_HEADING(t, dirHeading(rear ? to : to * -1.f));
    if (!begin(m, t, true)) { f->st = FS::Free; return; }
    f->run.start(t, {D::Core, rear ? "victim_failed_takedown_rear_r_facehit" : "victim_failed_takedown_front_waisthit"}, m.rate * speedMul(), 10, -4);
    s.throwing = true;
}

void startCounter(Fighter& f, float side) {
    bool l = side >= 0;
    s.parry = 0; s.iframe = F.now + 500; s.counter = 0;
    Vec3 to = (posOf(f.ped) - F.pos).flat();
    ai::release(f, false);
    f.st = FS::Grabbed; f.t0 = F.now;
    N::SET_ENTITY_HEADING(f.ped, dirHeading(to * -1.f));
    N::SET_ENTITY_HEADING(F.me, dirHeading(to));
    bool guard = F.style->id == OldGuard;
    Move m{{D::Core, l ? "counter_attack_l" : "counter_attack_r"}, {}, guard ? 24.f : 17.f, guard ? 80.f : 48.f, Weight::Heavy, 1.12f, 0.7f, MF_UNBLOCKABLE};
    if (!begin(m, f.ped, true)) { f.st = FS::Free; return; }
    f.run.start(f.ped, {D::Core, l ? "hit_counter_attack_l" : "hit_counter_attack_r"}, m.rate * speedMul(), 12, -4);
    if (guard && N::IS_PED_ARMED(f.ped, 1)) { N::SET_PED_DROPS_WEAPON(f.ped); }
}

void landAttack(const Contact& c) {
    Fighter* f = roster::get(s.tgt);
    HitSpec h;
    h.atk = F.me; h.vic = s.tgt; h.c = c; h.weight = s.mv.weight; h.flags = s.mv.flags; h.react = s.mv.hit; h.paired = s.paired;
    h.ground = s.mv.poise == 0; h.sure = F.now < s.sure;
    h.dmg = s.mv.dmg * F.style->dmg * (F.weapon == joaat("WEAPON_KNUCKLE") ? 1.35f : 1.f); h.poise = s.mv.poise * F.style->poise;
    bool kick = s.mv.flags & MF_KICK;
    switch (F.style->id) {
        case Southside: h.dmg *= 1 + 0.02f * std::fmin(8.f, float(s.rhythm)); break;
        case Badlands: h.dmg *= 1 + 0.7f * (1 - healthFrac(F.me)); break;
        case Crossfire: if (kick != s.lastKick) { h.dmg *= 1.2f; h.poise *= 1.25f; } s.lastKick = kick; break;
        default: break;
    }
    if (F.now < s.fury) h.dmg *= 1.2f;
    bool countered = F.now < s.counter;
    if (countered) { h.dmg *= F.style->id == Southside ? 1.9f : 1.5f; h.poise *= 1.6f; s.counter = 0; if (h.weight < Weight::Heavy) h.weight = Weight::Heavy; }
    if (s.throwing) {   // send them where the stick points: into a wall, a car, or their friends
        Vec3 want = stick();
        h.c.dir = want.len() > 0.1f ? want : headingDir(N::GET_ENTITY_HEADING(F.me));
        h.c.region = Region::Body; h.weight = Weight::Launch; h.paired = false;
        if (f) f->run.active = false;
    }
    HitResult r = applyHit(h);
    if (r == HitResult::None || r == HitResult::Dodged) return;
    s.landed = true; s.landedAt = s.run.phase; s.run.struck = true;
    if (c.touch || c.speed > 0) learnContact(s.run.clip.name, s.run.phase);
    static const int stop[] = {45, 70, 105, 115};
    s.run.freeze(r == HitResult::Blocked ? 40 : stop[int(h.weight)]);
    if (h.paired && f) f->run.freeze(stop[int(h.weight)]);
    s.fightAt = F.now;
    if (r == HitResult::Blocked) {   // the arm bounces off their guard
        s.rhythm = 0; s.chain = 0;
        s.run.start(F.me, {D::Core, kick ? "recoil_kick" : c.side > 0 ? "recoil_heavy_right" : "recoil_heavy_left"}, 1.3f, 14, -6);
        setState(PS::Hurt, 240);
        return;
    }
    ++s.rhythm; s.rhythmAt = F.now;
    addAdrenaline(h.weight >= Weight::Heavy ? 9.f : 5.5f);
    if (h.weight == Weight::Launch) { crowd::gasp(false); if (r != HitResult::Killed && rng.chance(0.3f)) speak("MELEE_KNOCK_DOWN", 9000); }
    int type = N::GET_PED_TYPE(s.tgt);
    if ((type == 6 || type == 27 || type == 29) && F.now > s.reportAt) { s.reportAt = F.now + 6000; N::REPORT_CRIME(F.player, 12, N::GET_WANTED_LEVEL_THRESHOLD(1)); }
    if (countered || r == HitResult::Broke) fx::slowmo(0.4f, 170, 160);
    if (F.now < s.fury && F.style->id == Badlands)
        N::SET_ENTITY_HEALTH(F.me, std::min(N::GET_PED_MAX_HEALTH(F.me), N::GET_ENTITY_HEALTH(F.me) + 7), 0, 0);
    if ((s.mv.flags & MF_WEAPON) && !(s.mv.flags & MF_BLADE) && h.weight == Weight::Launch) {   // big swings carry through the crowd
        for (Fighter& o : roster::list) {
            if (!o.ped || o.ped == s.tgt || !o.hostile || o.deadSeen || !pedUsable(o.ped) || pedDown(o.ped)) continue;
            Vec3 d = posOf(o.ped) - F.pos;
            if (d.flat().len() > 1.9f || d.norm().dot(headingDir(F.heading)) < 0.2f) continue;
            HitSpec k = h; k.vic = o.ped; k.dmg *= 0.6f; k.c.dir = d.flat().norm(); k.c.pos = N::GET_PED_BONE_COORDS(o.ped, B::Chest, 0, 0, 0);
            applyHit(k);
        }
    }
}

void intercept(bool on) {
    s.intercepting = on;
    if (!on) return;
    for (int c : {C::Attack, C::Attack2, C::Light, C::Heavy, C::Alternate, C::Melee1, C::Melee2}) N::DISABLE_CONTROL_ACTION(0, c, true);
    if (s.engaged || s.st != PS::Idle)
        for (int c : {C::Block, C::Jump, C::Cover, C::Reload, C::Context}) N::DISABLE_CONTROL_ACTION(0, c, true);
    N::SET_PED_RESET_FLAG(F.me, 149, true);   // SuspendInitiatedMeleeActions
}

void readInput() {
    auto hit = [](int c) { return N::IS_DISABLED_CONTROL_JUST_PRESSED(0, c); };
    if (hit(C::Attack) || hit(C::Light) || hit(C::Alternate)) s.buf[BLight] = F.real;
    // On a pad the heavy button is also sprint: only take it in a fight, and never while running for it.
    Vec3 st = stick(), to = N::DOES_ENTITY_EXIST(s.tgt) ? (posOf(s.tgt) - F.pos).flat().norm() : Vec3{};
    bool heavyKey = (s.engaged || s.st != PS::Idle) && !(!F.keyboard && st.len() > 0.4f && st.norm().dot(to) < -0.3f) && hit(C::Heavy);
    if (heavyKey) {
        if (s.adr >= 100) { s.heavyArmed = true; s.heavyDown = F.real; }   // full meter: wait to see whether it is held
        else s.buf[BHeavy] = F.real;
    }
    if (s.heavyArmed) {
        bool held = N::IS_DISABLED_CONTROL_PRESSED(0, C::Heavy);
        if (held && F.real - s.heavyDown > 280) { s.buf[BSignature] = F.real; s.heavyArmed = false; }
        else if (!held) { s.buf[BHeavy] = F.real; s.heavyArmed = false; }
    }
    if (s.engaged || s.st != PS::Idle) {
        if (hit(C::Block) || hit(C::Jump)) s.buf[BDodge] = F.real;
        if (hit(C::Context)) s.buf[BGrab] = F.real;
    }
}

void chooseAction() {
    if (take(BSignature)) { startSignature(); return; }
    if (take(BDodge)) { startDodge(); return; }
    if (take(BGrab)) { startGrab(); return; }
    if (take(BHeavy)) { startAttack(true); return; }
    if (take(BLight)) { startAttack(false); return; }
}

void updateAttack() {
    s.run.update();
    if (!s.run.active) { s.st = PS::Idle; s.trk.atk = 0; return; }
    bool tgtOk = N::DOES_ENTITY_EXIST(s.tgt);
    if (tgtOk && !s.landed) {
        Vec3 to = posOf(s.tgt) - F.pos;
        float dist = to.flat().len(), want = dirHeading(to);
        if (!s.turning || s.run.phase > 0.28f) turnTo(F.me, want, s.turning ? 420.f : 760.f);
        bool kick = s.mv.flags & MF_KICK, weapon = s.mv.flags & MF_WEAPON;
        bool down = pedDown(s.tgt);
        float ideal = s.paired ? 1.0f : down ? 0.75f : weapon ? 1.35f : kick ? 1.15f : 0.98f;
        if (dist > ideal && s.run.phase < 0.55f && s.glide < 1.5f) {
            float step = std::fmin(dist - ideal, 3.6f * F.dt);
            if (nudge(F.me, to.flat().norm() * step)) s.glide += step; else s.glide = 9;
        }
        if (!s.whooshed && s.run.phase > 0.08f) {
            s.whooshed = true;
            fx::sound(s.mv.weight >= Weight::Heavy ? Snd::WhooshHeavy : Snd::Whoosh, F.pos, 0.55f);
        }
        Contact c;
        float reach = weapon ? 0.95f : kick ? 0.55f : 0.50f;
        if (down) reach += 0.35f;
        if (s.trk.update(s.tgt, s.run.phase, reach, c)) landAttack(c);
        else if (s.paired && s.run.phase > 0.50f) {   // a two-person move always connects
            c = {}; c.bone = B::Head; c.region = Region::Head; c.dir = to.flat().norm(); c.pos = N::GET_PED_BONE_COORDS(s.tgt, B::Head, 0, 0, 0);
            landAttack(c);
        }
    }
    if (s.st != PS::Attack) return;   // the blow may have led straight into something else
    bool open = s.landed ? s.run.phase > s.landedAt + 0.11f && F.real > s.run.freezeUntil : s.run.phase > s.mv.cancel;
    if (F.now < s.fury && F.style->id == Southside && open) s.buf[BLight] = F.real;
    if (open) {
        PS before = s.st; int t = s.t0;
        chooseAction();
        if (s.st != before || s.t0 != t) return;
    }
    // Dodging out of a wind-up is always allowed, except for Badlands Rage, which commits.
    if (!s.landed && s.run.phase < 0.22f && F.style->id != Badlands && take(BDodge)) startDodge();
}

void updateTakedown() {
    s.run.update();
    bool ok = N::DOES_ENTITY_EXIST(s.tgt);
    Fighter* f = roster::find(s.tgt);
    if (f && ok) f->t0 = F.now;
    if (ok && !s.tdDone) {
        Vec3 me = posOf(F.me), to = (posOf(s.tgt) - me).flat();
        float dist = to.len();
        if (F.now - s.beatAt < 260 && dist > 0.05f) {   // settle into the distance the move was built for
            float err = dist - s.tdDist, step = clampv(err, -2.6f * F.dt, 3.4f * F.dt);
            nudge(F.me, to * (step / dist));
        }
        Contact c;
        if (s.rt && f) updateRoutine(*f, to);
        else if (s.tdHits < 5 && s.trk.update(s.tgt, s.run.phase, 0.7f, c) && c.region != Region::Legs) takedownBlow(c);
        else if (!s.tdHits && s.run.phase > 0.5f) {
            c = {}; c.bone = B::Head; c.region = Region::Head; c.dir = to.norm(); c.pos = N::GET_PED_BONE_COORDS(s.tgt, B::Head, 0, 0, 0);
            takedownBlow(c);
        }
        bool vicEnd = !f || !f->run.active || f->run.phase > 0.82f;
        if (!s.rt && s.tdHits && (vicEnd || s.run.phase > 0.88f)) finishTakedown();
    }
    if (!ok || !s.run.active || F.now > s.until) {
        if (ok) finishTakedown();
        fx::endFinisherCam();
        s.st = PS::Idle; s.trk.atk = 0; s.chain = 0;
    } else if (s.tdDone && s.run.phase > (s.rt ? 0.75f : 0.90f)) {
        fx::endFinisherCam();
        if (buffered(BLight) || buffered(BHeavy) || buffered(BDodge)) { s.st = PS::Idle; chooseAction(); }
    }
}
}  // namespace

HitResult defend(const HitSpec& in, Fighter* atk) {
    HitSpec h = in;
    s.fightAt = F.now;
    if (s.st == PS::Takedown) return HitResult::Dodged;
    if (F.now < s.iframe) {
        if (s.st == PS::Dodge && F.now >= s.counter) {   // slipped it at the last moment
            fx::slowmo(0.35f, 300, 200);
            fx::sound(Snd::WhooshHeavy, F.pos, 0.9f, 0.7f);
            addAdrenaline(F.style->id == Southside ? 20.f : 14.f);
            s.counter = F.now + (F.style->id == Southside ? 1500 : 1000);
            s.rhythm += 2; s.rhythmAt = F.now;
        }
        return HitResult::Dodged;
    }
    float ang = atk ? std::fabs(wrapDeg(dirHeading(posOf(atk->ped) - F.pos) - N::GET_ENTITY_HEADING(F.me))) : 180;
    if (F.now < s.parry && atk && !(h.flags & MF_UNBLOCKABLE) && ang < 110) {
        fx::parryFlash(N::GET_PED_BONE_COORDS(F.me, B::RHand, 0, 0, 0));
        fx::slowmo(0.3f, 330, 220);
        addAdrenaline(18);
        startCounter(*atk, h.c.side);
        return HitResult::Parried;
    }
    bool armored = F.now < s.armor || (s.st == PS::Attack && (s.mv.flags & MF_ARMOR) && !(h.flags & MF_UNBLOCKABLE));
    h.dmg *= F.style->taken;
    if (F.style->id == OldGuard && healthFrac(F.me) < 0.5f) h.dmg *= 0.65f;
    if (armored) h.dmg *= 0.6f;
    fx::impact(F.me, h.c, h.weight, h.flags, false);
    N::APPLY_DAMAGE_TO_PED(F.me, int(h.dmg + 0.5f), true, h.atk, 0);
    s.rhythm = 0;
    if (N::IS_ENTITY_DEAD(F.me, false)) return HitResult::Killed;
    N::PLAY_FACIAL_ANIM(F.me, "pain_3", "facials@gen_male@base");
    if (rng.chance(0.35f)) N::PLAY_PAIN(F.me, 6, 0, 0);
    if (armored) {
        addAdrenaline(5);
        if (s.st == PS::Guard && F.style->id == Badlands) { s.counter = F.now + 700; s.buf[BHeavy] = F.real; s.until = F.now; }   // ate it on purpose; answer it
        return HitResult::Blocked;
    }
    s.chain = 0; s.fury = s.fury > F.now && F.style->id != Badlands ? F.now : s.fury;
    if (h.weight == Weight::Launch || (h.weight == Weight::Heavy && rng.chance(0.35f))) {
        s.run.active = false;
        knockdown(F.me, h.c.dir, 7, h.c.region == Region::Head ? RC::Head : RC::Chest, 850, true);
        setState(PS::Down, 1200);
    } else {
        const char* n = h.c.region == Region::Legs ? "melee_damage_legs_a" : ang > 120 ? "melee_damage_back" : h.c.side >= 0 ? "melee_damage_left" : "melee_damage_right";
        s.run.start(F.me, {D::Core, n}, 1.15f, 16, -5);
        static const float ground[] = {0.06f, 0.16f, 0.30f, 0.30f};
        s.push = h.c.dir.flat().norm() * ground[int(h.weight)];
        s.run.as(Feel::Reaction, h.weight).struck = true; s.run.freeze(45);
        setState(PS::Hurt, h.weight >= Weight::Heavy ? 480 : 300);
    }
    return HitResult::Landed;
}

void onKill(Ped vic, const HitSpec& h) {
    addAdrenaline(12);
    if (Fighter* f = roster::find(vic)) { f->deadSeen = true; f->t0 = F.now; f->controlled = false; }
    int left = roster::hostileCount(18);
    if (!left) {
        if (h.weight >= Weight::Heavy) fx::slowmo(0.28f, 520, 320);
        s.victoryAt = F.now + 1300;
    } else ai::scare(F.pos, 9, 900, 0.12f);
    int type = N::GET_PED_TYPE(vic);
    if ((type == 4 || type == 5) && roster::witnessed(22)) N::REPORT_CRIME(F.player, 11, N::GET_WANTED_LEVEL_THRESHOLD(1));
    crowd::gasp(true);
}

void addAdrenaline(float v) { s.adrAt = F.now; s.adr = clampv(s.adr + v, 0.f, 100.f); }
float adrenaline() { return s.adr; }
bool engaged() { return s.engaged; }
bool busy() { return s.st == PS::Takedown; }
Ped target() { return s.tgt; }
bool finisherReady() { return s.engaged && s.st != PS::Takedown && canFinish(s.tgt); }
int rhythm() { return s.rhythm; }
void reset() { s = {}; }

void release() {
    if (s.run.active && s.st != PS::Idle) s.run.stop();
    if (s.gesture.active) s.gesture.stop();
    if (s.lookAt) N::TASK_CLEAR_LOOK_AT(F.me);
    if (s.st == PS::Takedown) finishTakedown();
    if (s.actionMode) N::SET_PED_USING_ACTION_MODE(F.me, false, -1, nullptr);
    fx::endFinisherCam();
    float keep = s.adr;
    s = {}; s.adr = keep;
}

void update() {
    if (!cfg.melee || !meleeReady() || N::IS_PED_IN_ANY_VEHICLE(F.me, true) || N::IS_PED_SWIMMING(F.me) || N::IS_PED_CLIMBING(F.me)
        || (!s.engaged && N::IS_PED_RUNNING_MOBILE_PHONE_TASK(F.me)) || N::IS_PED_FALLING(F.me) || N::IS_PED_IN_COVER(F.me, false) || N::IS_PED_CUFFED(F.me)) {
        if (s.st != PS::Idle || s.engaged) release();
        return;
    }
    if (F.now - s.rhythmAt > 3200) s.rhythm = 0;
    if (F.now - std::max(s.fightAt, s.adrAt) > 9000) s.adr = std::fmax(0.f, s.adr - F.dt * 2.0f);

    if (s.st == PS::Idle || s.st == PS::Attack) {
        Ped t = pickTarget(stick());
        if (s.st == PS::Idle) s.tgt = t;
    }
    Fighter* f = roster::find(s.tgt);
    float dist = f && N::DOES_ENTITY_EXIST(f->ped) ? (posOf(f->ped) - F.pos).flat().len() : 99;
    bool aiming = N::IS_CONTROL_PRESSED(0, C::Aim);
    // Running away hands every button straight back, so you can still vault, sprint and climb.
    Vec3 go = stick();
    bool fleeing = f && go.len() > 0.5f && N::GET_ENTITY_SPEED(F.me) > 3.2f && dist < 90 && go.norm().dot((posOf(f->ped) - F.pos).flat().norm()) < -0.25f;
    s.engaged = f && !f->deadSeen && !fleeing && ((f->hostile && dist < 6.2f) || (aiming && dist < 3.5f) || (F.now - s.fightAt < 3500 && dist < 4.5f));
    if (s.engaged && f->hostile && !s.announced) {
        s.announced = true;
        ui::banner(F.style->name, F.style->tagline);
        if (dist > 2.6f && s.st == PS::Idle && F.kind == WeaponKind::Fists && !s.buf[BLight] && !s.buf[BHeavy]) gesture(F.style->intro, 1.1f);
        if (rng.chance(0.5f)) speak("FIGHT", 6000);
    }
    if (!s.engaged && F.now - s.fightAt > 15000) s.announced = false;
    bool wantMode = s.engaged && F.kind == WeaponKind::Fists;
    if (wantMode != s.actionMode) { N::SET_PED_USING_ACTION_MODE(F.me, wantMode, -1, wantMode ? "DEFAULT_ACTION" : nullptr); s.actionMode = wantMode; }

    // With nobody worth hitting in front of you the game keeps its own controls (car windows, doors, props).
    intercept(s.tgt != 0 && (s.engaged || dist < 2.6f || s.st != PS::Idle));
    if (s.intercepting) readInput();

    s.gesture.update();
    if (s.engaged && F.now > s.lookAt) { s.lookAt = F.now + 1500; N::TASK_LOOK_AT_ENTITY(F.me, s.tgt, 1900, 2048, 3); }
    if (s.push.len() > 0.02f && F.real > s.run.freezeUntil) {
        Vec3 step = s.push * clampv(F.dt * 8.f, 0.f, 1.f);
        s.push = pedDown(F.me) || !nudge(F.me, step) ? Vec3{} : s.push - step;
    }

    switch (s.st) {
        case PS::Idle:
            if (pedDown(F.me)) break;
            if (s.intercepting) chooseAction();
            break;
        case PS::Attack: updateAttack(); break;
        case PS::Takedown: updateTakedown(); break;
        case PS::Dodge: {
            s.run.update();
            float t = float(F.now - s.t0) / 270.f;
            if (t < 1 && s.glide < F.style->dodgeDist) {   // quick push off the back foot that eases out
                float step = F.style->dodgeDist * 2.f * (1 - t) * F.dt / 0.27f;
                if (nudge(F.me, s.dodgeDir * step)) s.glide += step; else s.glide = 9;
            }
            if (Fighter* o = roster::find(s.tgt)) turnTo(F.me, dirHeading(posOf(o->ped) - F.pos), 540);
            bool early = F.now - s.t0 > 250 && (buffered(BLight) || buffered(BHeavy) || buffered(BGrab) || buffered(BSignature));
            if (early || !s.run.active || F.now > s.until) { s.st = PS::Idle; chooseAction(); if (s.st == PS::Idle && s.run.active) s.run.stop(-4); }
            break;
        }
        case PS::Guard:
            s.run.update();
            if (Fighter* o = roster::find(s.tgt)) turnTo(F.me, dirHeading(posOf(o->ped) - F.pos), 540);
            if (F.now > s.until) { s.st = PS::Idle; if (s.run.active) s.run.stop(-5); chooseAction(); }
            break;
        case PS::Hurt:
            s.run.update();
            if (F.now - s.t0 > 170 && take(BDodge)) { startDodge(); break; }
            if (F.now > s.until || !s.run.active) s.st = PS::Idle;
            break;
        case PS::Down:
            if (F.now > s.until && !pedDown(F.me)) s.st = PS::Idle;
            break;
    }

    if (s.victoryAt && F.now > s.victoryAt) {
        s.victoryAt = 0;
        if (s.st == PS::Idle && !roster::hostileCount(18) && F.kind == WeaponKind::Fists && stick().len() < 0.1f) {
            gesture(F.style->victory, 1);
            speak(F.style->id == Badlands ? "GENERIC_INSULT_HIGH" : "GENERIC_WHATEVER", 5000);
        }
    }
    float hp = healthFrac(F.me);
    if (s.engaged && hp < 0.25f && F.real > s.pulseAt) { s.pulseAt = F.real + 820; fx::ui(Snd::Heartbeat, 0.8f); }
}
}  // namespace melee
