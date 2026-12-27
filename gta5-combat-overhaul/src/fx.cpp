#include "game.h"

namespace fx {
namespace {
struct { bool on = false; float scale = 1; double start = 0, end = 0; int ease = 160; float applied = 1; } slow;
struct { Cam id = 0; bool on = false; Vec3 from, look, axis; float side = 1, fov = 44; double t0 = 0, until = 0; Ped a = 0, v = 0; } cam;
Vec3 earPos; float earHeading = 0;
float pressure = 0; bool tint = false;
const char* post = nullptr; double postUntil = 0;
double lastShake = 0; float lastShakeAmt = 0;

bool spawn(const char* effect, Vec3 at, Vec3 dir, float scale) {
    if (!N::HAS_NAMED_PTFX_ASSET_LOADED("core")) { N::REQUEST_NAMED_PTFX_ASSET("core"); return false; }
    N::USE_PARTICLE_FX_ASSET("core");
    float pitch = std::asin(clampv(dir.z, -1.f, 1.f)) * kDeg;
    return N::START_PARTICLE_FX_NON_LOOPED_AT_COORD(effect, at.x, at.y, at.z, pitch, 0, dirHeading(dir), scale, false, false, false);
}

bool blockedView(Vec3 a, Vec3 b, Entity skip) {
    int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, 1 | 2 | 16, skip, 7);
    int hit = 0; NVec3 end{}, n{}; Entity e = 0;
    return N::GET_SHAPE_TEST_RESULT(h, &hit, &end, &n, &e) == 2 && hit;
}
}  // namespace

void reset() { slow = {}; cam = {}; pressure = 0; tint = false; post = nullptr; lastShake = 0; }

void sound(Snd s, Vec3 at, float gain, float pitch) {
    Vec3 d = at - earPos;
    float dist = d.len();
    float fall = clampv(1.f - (dist - 5.f) / 32.f, 0.f, 1.f);
    float pan = dist > 0.3f ? -d.norm().dot(leftOf(headingDir(earHeading))) * 0.65f : 0;
    audio::play(s, gain * fall * fall, pan, pitch * (slow.on ? lerpf(0.75f, 1.f, slow.applied) : 1.f));
}
void ui(Snd s, float gain) { audio::play(s, gain, 0, 1); }

void shake(float amount) {
    amount *= cfg.shake / 100.f;
    if (amount < 0.01f || (F.real - lastShake < 90 && amount < lastShakeAmt)) return;
    lastShake = F.real; lastShakeAmt = amount;
    if (cam.on) N::SHAKE_CAM(cam.id, "SMALL_EXPLOSION_SHAKE", amount * 0.55f);
    else N::SHAKE_GAMEPLAY_CAM("SMALL_EXPLOSION_SHAKE", amount * 0.32f);
}

void rumble(int ms, int strength) { N::SET_CONTROL_SHAKE(0, ms, clampv(strength, 10, 255)); }

void slowmo(float scale, int realMs, int easeMs) {
    if (!cfg.slowmo || N::IS_SPECIAL_ABILITY_ACTIVE(F.player, 0)) return;   // never fight Franklin's or Michael's own slow motion
    if (slow.on && slow.scale < scale && slow.end > F.real + realMs) return;
    slow.on = true; slow.scale = scale; slow.start = F.real; slow.end = F.real + realMs; slow.ease = easeMs;
}

void dust(Vec3 at, float scale) { spawn("ent_dst_dust", at, {0, 0, 1}, scale); }

void impact(Ped vic, const Contact& c, Weight w, uint8_t flags, bool blocked) {
    int k = int(w);
    static const int buzz[] = {60, 90, 140, 180};
    static const float jolt[] = {0.16f, 0.26f, 0.46f, 0.62f};
    bool near = vic == F.me || (c.pos - F.pos).len() < 3.5f;
    if (blocked) {
        sound(Snd::Block, c.pos, 0.9f);
        if (near) { shake(jolt[k] * 0.5f); rumble(60, 70); }
        return;
    }
    if (flags & MF_BLADE) sound(Snd::Blade, c.pos, 0.9f);
    else if (flags & MF_KICK) sound(Snd::Kick, c.pos, 0.7f + 0.1f * k, 1.08f - 0.05f * k);
    else sound(k >= 2 || (flags & MF_WEAPON) ? Snd::PunchHeavy : Snd::PunchLight, c.pos, 0.75f + 0.1f * k, 1.06f - 0.05f * k);
    if (k >= 2 && c.region == Region::Head) sound(Snd::Crack, c.pos, 0.55f);
    if (near) { shake(jolt[k]); rumble(70 + 30 * k, buzz[k]); }
    if (cfg.blood) {
        float amt = cfg.blood == 2 ? 1.5f : 1.f;
        if (flags & MF_BLADE) spawn("blood_stab", c.pos, c.dir, amt);
        else if (c.region == Region::Head) spawn(k >= 2 ? "blood_melee_blunt" : "blood_melee_punch", c.pos, c.dir, (0.6f + 0.25f * k) * amt);
        if (k >= 2 && cfg.blood == 2) spawn("blood_mist", c.pos, c.dir, 0.8f);
    }
    if (k >= 1) spawn("ent_sht_dust", c.pos, c.dir, 0.25f + 0.12f * k);   // cloth and sweat haze
}

void parryFlash(Vec3 at) {
    sound(Snd::Parry, at, 0.9f);
    N::DRAW_LIGHT_WITH_RANGE(at.x, at.y, at.z, 255, 236, 200, 2.6f, 9.f);
    spawn("ent_sht_dust", at, {0, 0, 1}, 0.5f);
    shake(0.3f); rumble(120, 180);
}

void wallSlam(Vec3 at) {
    sound(Snd::Slam, at, 1.f);
    spawn("ent_dst_dust", at, {0, 0, 1}, 0.55f);
    spawn("bul_concrete", at, {0, 0, 1}, 0.8f);
    if ((at - F.pos).len() < 8) { shake(0.7f); rumble(200, 220); }
}

void bruise(Fighter& f, Region r) {
    if (!cfg.blood || f.bruise >= 3) return;
    static const char* const face[] = {"MTD_melee_face_jaw", "MTD_melee_face_r", "Splashback_Face_0"};
    if (r == Region::Head && f.hits % 3 == 2) N::APPLY_PED_DAMAGE_PACK(f.ped, face[f.bruise++], 0.f, 1.f);
}

void screen(const char* name, int ms) {
    if (post) N::ANIMPOSTFX_STOP(post);
    N::ANIMPOSTFX_PLAY(name, 0, false);
    post = name; postUntil = F.real + ms;
}

void suppress(float amount) { pressure = clampv(pressure + amount * F.style->suppression, 0.f, 1.f); }

void finisherCam(Ped a, Ped v) {
    if (!cfg.finisherCam || F.firstPerson || cam.on || !N::IS_GAMEPLAY_CAM_RENDERING()) return;
    Vec3 pa = N::GET_ENTITY_COORDS(a, true), pv = N::GET_ENTITY_COORDS(v, true), axis = (pv - pa).flat().norm();
    Vec3 look = (pa + pv) * 0.5f + Vec3{0, 0, 0.42f};
    // Start on whichever side the player is already looking from, so the cut never flips the action.
    Vec3 left = leftOf(axis);
    float side = (N::GET_GAMEPLAY_CAM_COORD() - look).dot(left) >= 0 ? 1.f : -1.f;
    for (int tryNo = 0; tryNo < 2; ++tryNo, side = -side) {
        Vec3 from = look + left * (side * 1.9f) - axis * 0.75f + Vec3{0, 0, 0.12f};
        if (blockedView(look, from + (from - look).norm() * 0.25f, a)) continue;
        cam.id = N::CREATE_CAM_WITH_PARAMS("DEFAULT_SCRIPTED_CAMERA", from.x, from.y, from.z, 0, 0, 0, 44.f, false, 2);
        if (!cam.id) return;
        cam.on = true; cam.from = from; cam.look = look; cam.axis = axis; cam.side = side; cam.t0 = F.real; cam.until = F.real + 4500; cam.a = a; cam.v = v;
        N::POINT_CAM_AT_COORD(cam.id, look.x, look.y, look.z);
        N::SET_CAM_ACTIVE(cam.id, true);
        N::RENDER_SCRIPT_CAMS(true, true, 220, true, false, 0);
        return;
    }
}

void endFinisherCam() {
    if (!cam.on) return;
    N::RENDER_SCRIPT_CAMS(false, true, 420, true, false, 0);
    N::SET_CAM_ACTIVE(cam.id, false);
    N::DESTROY_CAM(cam.id, false);
    cam = {};
}
void cutFinisherCam() {
    if (!cam.on || !N::DOES_ENTITY_EXIST(cam.v)) return;
    Vec3 head = N::GET_PED_BONE_COORDS(cam.v, B::Head, 0, 0, 0);
    for (float side : {cam.side, -cam.side}) {
        Vec3 from = head + leftOf(cam.axis) * (side * 1.05f) + cam.axis * 1.15f - Vec3{0, 0, 0.62f};
        if (blockedView(head, from + (from - head).norm() * 0.2f, cam.v)) continue;
        cam.from = from; cam.look = head - Vec3{0, 0, 0.12f}; cam.side = side; cam.t0 = F.real; cam.until = F.real + 2600; cam.fov = 38;
        N::SET_CAM_COORD(cam.id, from.x, from.y, from.z);
        return;
    }
}
bool camActive() { return cam.on; }

void update() {
    earPos = N::GET_FINAL_RENDERED_CAM_COORD();
    earHeading = N::GET_FINAL_RENDERED_CAM_ROT(2).z;

    if (slow.on) {
        float s = slow.scale;
        if (F.real > slow.end) {
            float u = float((F.real - slow.end) / slow.ease);
            s = u >= 1 ? 1.f : lerpf(slow.scale, 1.f, u * u * (3 - 2 * u));
        }
        if (std::fabs(s - slow.applied) > 0.01f || s == 1.f) { N::SET_TIME_SCALE(s); slow.applied = s; }
        if (s >= 1.f) slow = {};
    }
    if (cam.on) {
        if (F.real > cam.until || !N::DOES_ENTITY_EXIST(cam.a) || !N::DOES_ENTITY_EXIST(cam.v)) endFinisherCam();
        else {   // slow push-in with a little drift, like a handheld operator stepping closer
            float t = float(F.real - cam.t0) / 1000.f;
            Vec3 p = cam.from + (cam.look - cam.from) * clampv(t * 0.09f, 0.f, 0.24f) + cam.axis * (t * 0.10f)
                   + Vec3{0, 0, std::sin(t * 1.7f) * 0.02f};
            Vec3 h = N::GET_PED_BONE_COORDS(cam.v, B::Chest, 0, 0, 0);
            cam.look = cam.look + (h - cam.look) * clampv(F.rdt * 3.5f, 0.f, 1.f);
            N::SET_CAM_COORD(cam.id, p.x, p.y, p.z);
            N::POINT_CAM_AT_COORD(cam.id, cam.look.x, cam.look.y, cam.look.z);
            N::SET_CAM_FOV(cam.id, cam.fov - clampv(t * 3.f, 0.f, 6.f));
        }
    }
    if (post && F.real > postUntil) { N::ANIMPOSTFX_STOP(post); post = nullptr; }

    pressure = clampv(pressure - F.rdt * 0.45f, 0.f, 1.f);
    if (pressure > 0.05f && (tint || N::GET_TIMECYCLE_MODIFIER_INDEX() == -1)) {   // leave any modifier the story is using alone
        if (!tint) { N::SET_TIMECYCLE_MODIFIER("rply_vignette"); tint = true; }
        N::SET_TIMECYCLE_MODIFIER_STRENGTH(pressure * 0.8f);
    } else if (tint) { N::CLEAR_TIMECYCLE_MODIFIER(); tint = false; }
}

void stopAll() {
    if (slow.on || slow.applied != 1.f) N::SET_TIME_SCALE(1.f);
    endFinisherCam();
    if (post) N::ANIMPOSTFX_STOP(post);
    if (tint) N::CLEAR_TIMECYCLE_MODIFIER();
    reset();
}
}  // namespace fx
