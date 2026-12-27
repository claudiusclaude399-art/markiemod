// Planes. The game's AI pilot has no dependable way to land, so the plane is guided from here: every frame it gets
// the velocity and turn rate that keep it on a planned path. The path is a turn, a straight and a turn on to the
// runway line, then a glide down, a flare, braking, and a taxi if the way is clear.
#include "app.h"
#include <algorithm>

namespace flight {
namespace {
constexpr float kG = 9.81f;

// Centre lines from the game's own road data, in the direction we land. McKenzie stops short of the mast beside its far end.
struct Strip { const char* name; Vec3 a, b; float span, slope, touch; };   // span: widest half wing it suits; touch: metres in where the wheels should meet it
const Strip kStrips[] = {
    {"McKenzie Field", {1932.5f, 4705.2f, 40.2f}, {2073.0f, 4770.8f, 40.2f}, 10, 0.11f, 12},
    {"Sandy Shores Airfield", {1101.8f, 3081.8f, 39.4f}, {1682.0f, 3241.5f, 39.8f}, 22, 0.09f, 60},
    {"Los Santos International", {-1637.8f, -2775.5f, 12.9f}, {-860.8f, -3223.2f, 12.9f}, 60, 0.09f, 80},
    {"Sandy Shores Airfield", {1682.0f, 3241.5f, 39.8f}, {1101.8f, 3081.8f, 39.4f}, 22, 0.09f, 60},   // the same two from the other end
    {"Los Santos International", {-860.8f, -3223.2f, 12.9f}, {-1637.8f, -2775.5f, 12.9f}, 60, 0.09f, 80},
};

enum class Ph { Off, Fly, Approach, Climb, Roll, Taxi, Ai };
Ph ph = Ph::Off;
const Strip* strip = nullptr;
struct Pt { Vec3 p; float left; };          // left: metres to go until the threshold
std::vector<Pt> path; size_t at = 0;
Vec3 vel, goal, was, climbDir;              // the velocity we are asking for, where we are bound, where we were last frame
Entity follow = 0; Vehicle veh = 0;
float vmax = 60, gear = 1.6f, half = 6, nose = 5, stopAt = 0, grip = 0, asked = 0, got = 0, climbTo = 0;
int since = 0, looked = 0, planned = 0, busy = 0, tries = 0, deaf = 0, downAt = 0, still = 0, dirty = 0; bool out = false, gearDown = false, away = false, ignored = false;
std::string line;

float flat(Vec3 a, Vec3 b) { return (a - b).flat().len(); }
void enter(Ph p) { ph = p; since = F.now; if (p == Ph::Climb) climbDir = vel.flat().norm(); if (p == Ph::Climb || p == Ph::Taxi) away = false; }
Vec3 dir(const Strip& s) { return (s.b - s.a).flat().norm(); }
float length(const Strip& s) { return flat(s.a, s.b); }
float along(Vec3 p) { return (p - strip->a).flat().dot(dir(*strip)); }
float across(Vec3 p) { return (p - strip->a).flat().dot(leftOf(dir(*strip))); }
float runwayZ(float s) { return lerpf(strip->a.z, strip->b.z, clampv(s / length(*strip), 0.f, 1.f)); }
float toStrip(const Strip& s, Vec3 p) { Vec3 u = dir(s); float t = clampv((p - s.a).flat().dot(u), 0.f, length(s)); return flat(p, s.a + u * t); }
float groundAt(Vec3 p, float r) { return std::fmax(0.f, N::GET_APPROX_HEIGHT_FOR_AREA(p.x - r, p.y - r, p.x + r, p.y + r)); }   // the tallest thing around there

float slow() { return clampv(vmax * 0.6f, 38.f, 58.f); }      // in the turns
float final() { return clampv(vmax * 0.46f, 33.f, 46.f); }    // coming down
float slope() { return strip->slope + (tries % 2 ? 0.05f : 0.f); }   // second go comes in steeper
struct Flare { float s, h; };         // where to start rounding out so the wheels meet the runway at the right spot
Flare flareAt() { float sink = final() * slope(), t = std::log(std::fmax(sink, 1.05f)) / 0.9f; return {strip->touch - final() * 0.92f * t, std::fmax(0.f, (sink - 1) / 0.9f)}; }
float glide(float s) { Flare f = flareAt(); return f.h + std::fmax(0.f, f.s - s) * slope(); }   // height of the wheels while coming down

// A turn, a straight and a turn between two headings, both turns at radius r; l and e are 1 for a left turn, -1 for a
// right one. Angles here are maths angles in radians.
constexpr float kTau = 6.2831853f, kStep = 20;
void walk(std::vector<Vec3>& out, Vec3& p, float& h, float len, float k) {
    for (float s = 0; s < len - 0.01f;) { float ds = std::fmin(kStep, len - s), m = h + k * ds / 2; p = p + Vec3{std::cos(m), std::sin(m), 0} * ds; h += k * ds; s += ds; out.push_back(p); }
}
bool curve(Vec3 a, float ha, Vec3 b, float hb, float r, int l, int e, std::vector<Vec3>& out) {
    auto mod = [&](float x) { x = std::fmod(x, kTau); if (x < 0) x += kTau; return x > kTau - 0.02f ? 0.f : x; };
    Vec3 ca = a + Vec3{-std::sin(ha), std::cos(ha), 0} * (r * float(l)), cb = b + Vec3{-std::sin(hb), std::cos(hb), 0} * (r * float(e)), d = (cb - ca).flat();
    float D = d.len(), h = std::atan2(d.y, d.x), len = D;
    if (l != e) { if (D < 2 * r) return false; len = std::sqrt(D * D - 4 * r * r); h += float(l) * std::atan2(2 * r, len); }
    Vec3 p = a.flat(); float at = ha;
    out.push_back(p);
    walk(out, p, at, mod(float(l) * (h - ha)) * r, float(l) / r); walk(out, p, at, len, 0); walk(out, p, at, mod(float(e) * (hb - h)) * r, float(e) / r);
    return true;
}

// Height all along the path: over the ground, down no faster than `drop`, and on the glide by the end. False if that cannot be done.
bool heights(const std::vector<Vec3>& pts, float drop, std::vector<Pt>& out) {
    size_t n = pts.size(); float tz = strip->a.z + gear, z = F.pos.z;
    out.assign(n, {});
    out[n - 1] = {pts[n - 1], 0};
    for (size_t i = n - 1; i-- > 0;) out[i] = {pts[i], out[i + 1].left + flat(pts[i], pts[i + 1])};
    for (Pt& q : out) { float down = tz + glide(-q.left); q.p.z = q.left < 900 ? down : std::fmax(groundAt(q.p, 45) + gear + 45, std::fmin(down, tz + 190)); }
    for (size_t i = n - 1; i-- > 0;) out[i].p.z = std::fmax(out[i].p.z, out[i + 1].p.z - 0.2f * (out[i].left - out[i + 1].left));   // start climbing in time
    for (size_t i = 0; i < n; ++i) {
        if (out[i].p.z > F.pos.z + 40 + 0.2f * (out[0].left - out[i].left)) return false;   // a hill we could not climb over in time
        if (i) z -= drop * (out[i - 1].left - out[i].left);
        if (z <= out[i].p.z) z = out[i].p.z;
        else { if (out[i].left < 600 && z > out[i].p.z + 3) return false; out[i].p.z = z; }
    }
    return true;
}

bool planApproach() {   // the shortest way from here to the runway that stays clear of the ground and is low enough at the end
    Vec3 v = F.vel.flat().len() > 5 ? F.vel.flat().norm() : headingDir(F.heading);
    float r = std::fmax(170.f, slow() * slow() / (kG * std::tan(32 / kDeg))), ha = std::atan2(v.y, v.x), best = 1e9f, bg = 0; int bl = 0;
    const Strip* picked = strip; std::vector<Pt> out, keep; std::string name = strip->name;
    for (int round = 0; round < 10 && best > 9e8f; ++round) {   // straight in first, then with ever more laps to lose height, then steeper
        int laps = round % 5; float drop = round < 5 ? 0.15f : 0.21f;
        for (const Strip& k : kStrips) if (name == k.name) for (float gate : {1200.f, 1700.f, 2400.f}) for (int way = 0; way < (laps ? 8 : 4); ++way) {
            strip = &k; Vec3 u = dir(k); float hb = std::atan2(u.y, u.x); std::vector<Vec3> pts;
            Vec3 join = (k.a - u * gate).flat();
            if (!curve(F.pos.flat(), ha, join, hb, r, way & 1 ? 1 : -1, way & 2 ? 1 : -1, pts)) continue;
            Vec3 p = join; float h = hb; walk(pts, p, h, kTau * r * float(laps), (way & 4 ? 1.f : -1.f) / r);
            for (float s = gate - kStep; s > 0; s -= kStep) pts.push_back((k.a - u * s).flat());
            pts.push_back(k.a.flat());
            float len = kStep * float(pts.size());
            if (len < best && heights(pts, drop, out)) { best = len; bg = gate; bl = laps; picked = &k; keep.swap(out); }
        }
    }
    strip = picked;
    if (keep.empty()) return false;
    path.swap(keep); at = 0; stopAt = length(*strip) - nose;
    logLine("landing at %s: %.0f m to fly, joining %.0f m out, %d laps, heading %.0f, try %d", strip->name, path[0].left, bg, bl, dirHeading(dir(*strip)), tries + 1);
    return true;
}

struct Axes { Vec3 f, r, u; };
Axes axes() { NVec3 f{}, r{}, u{}, p{}; N::GET_ENTITY_MATRIX(veh, &f, &r, &u, &p); return {toVec(f), toVec(r), toVec(u)}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// Fly towards `aim` at `speed`, climbing at `vz`. Everything changes gradually, so it looks like flying.
void steer(Vec3 aim, float speed, float vz, float bankMax, float pitchUp) {
    float dt = std::fmax(F.dt, 0.001f), v = std::fmax(15.f, vel.flat().len());
    float now = dirHeading(vel.flat()), err = wrapDeg(dirHeading((aim - F.pos).flat()) - now);
    float most = kG * std::tan(bankMax / kDeg) / v * kDeg;
    float want = clampv(err * 1.1f, -most, most);                        // degrees a second
    grip += clampv(want - grip, -30 * dt, 30 * dt);                 // roll in and out of a turn
    float h = now + grip * dt, s = v + clampv(speed - v, -5 * dt, 4 * dt);
    float z = vel.z + clampv(vz - vel.z, -9 * dt, 9 * dt);
    vel = headingDir(h) * s; vel.z = z;
    N::SET_ENTITY_VELOCITY(veh, vel.x, vel.y, vel.z);

    float bank = clampv(std::atan(v * (grip / kDeg) / kG), -0.8f, 0.8f);   // left turns are positive
    float pitch = clampv(std::atan2(z, s) + pitchUp / kDeg, -0.35f, 0.35f);
    Vec3 fl = headingDir(h), left = leftOf(fl);
    Vec3 f = fl * std::cos(pitch) + Vec3{0, 0, std::sin(pitch)}, up0 = cross(f, left);
    Vec3 up = up0 * std::cos(bank) + left * std::sin(bank);
    Axes a = axes();
    Vec3 w = (cross(a.f, f) + cross(a.u, up) + cross(a.r, cross(f, up))) * 0.5f * 3.5f;   // turn whatever way closes the gap
    w.z += grip / kDeg;
    if (w.len() > 1.4f) w = w.norm() * 1.4f;
    N::SET_ENTITY_ANGULAR_VELOCITY(veh, w.x, w.y, w.z);
}

void obeying() {   // does the plane actually go where we tell it?
    Vec3 moved = F.pos - was; was = F.pos;
    if (ph != Ph::Approach && ph != Ph::Fly && ph != Ph::Climb) return;
    if (moved.len() > 40) return;   // teleported by the game
    asked += vel.len() * F.dt; got += (moved - vel * F.dt).len();
    if (asked < 45) return;
    deaf = got > asked * 0.45f ? deaf + 1 : 0;
    asked = got = 0;
    if (deaf >= 3) { ignored = true; logLine("the game is not letting us guide this plane; using its own pilot"); enter(Ph::Ai); looked = 0; }
}

bool ray(Vec3 a, Vec3 b, bool ground = false) {   // `ground` counts open ground as something in the way too
    int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, 1 | 2 | 4 | 8 | 16 | 256, veh, 7), hit = 0, e = 0; NVec3 end{}, n{};
    if (N::GET_SHAPE_TEST_RESULT(h, &hit, &end, &n, &e) != 2 || !hit) return false;
    return ground || n.z < 0.75f;
}
bool blockedAhead(float secs, bool ground = false) {   // something in the air in front of us: a tree, a wire, a building
    Vec3 f = vel.norm(), l = leftOf(vel.flat().norm());
    for (float o : {0.f, -half, half}) {
        Vec3 a = F.pos + l * o + Vec3{0, 0, 0.3f}, b = a + f * (vel.len() * secs);
        if (!ground && strip && along(b) > -45) { float d = (b - a).flat().len(), k = clampv((-45 - along(a)) / std::fmax(1.f, along(b) - along(a)), 0.f, 1.f); if (d * k < 15) continue; b = a + (b - a) * k; }   // the airfield itself is fine
        if (ray(a, b, ground)) return true;
    }
    return false;
}

float parkedOn() {   // metres along the runway to the first thing standing on it
    int64_t a[33] = {32}; float best = 1e9f;
    int n = N::GET_PED_NEARBY_VEHICLES(F.me, a);
    for (int i = 1; i <= n && i <= 32; ++i) {
        Vehicle v = int(a[i]);
        if (!v || v == veh || !N::DOES_ENTITY_EXIST(v)) continue;
        Vec3 p = N::GET_ENTITY_COORDS(v, false); float s = along(p);
        if (std::fabs(across(p)) > half + 4 || s < -30 || s < along(F.pos) || p.z > runwayZ(s) + 7) continue;
        if (N::GET_ENTITY_VELOCITY(v).dot(dir(*strip)) > 14) continue;   // on its way
        best = std::fmin(best, s);
    }
    return best;
}

void wheels(bool down) {
    if (gearDown == down || !N::GET_VEHICLE_HAS_LANDING_GEAR(veh)) { gearDown = down; return; }
    gearDown = down; N::CONTROL_LANDING_GEAR(veh, down ? 0 : 1);
}

float safeHeight() {   // over whatever is ahead, and on the way back to the field
    float z = strip->a.z + 100; Vec3 u = vel.flat().norm();
    for (float d = 0; d <= 900; d += 150) z = std::fmax(z, groundAt(F.pos + u * d, 90));
    for (int i = 0; i <= 12; ++i) z = std::fmax(z, groundAt(F.pos + (strip->a - F.pos) * (float(i) / 12), 200));
    return z + 60;
}
void goAround(const char* why) {
    ++tries; logLine("going around: %s, %.0f m out, %.0f m high", why, -along(F.pos), F.pos.z - strip->a.z);
    climbTo = safeHeight();
    enter(Ph::Climb);
}

void approach() {
    while (at + 1 < path.size() && (path[at + 1].p - F.pos).flat().dot((path[at + 1].p - path[at].p).flat()) < 0) ++at;
    float v = vel.flat().len(), s = along(F.pos), left = path[at].left - std::fmax(0.f, flat(F.pos, path[at].p));
    bool lined = path[at].left < 1150 && std::fabs(across(F.pos)) < 40;
    if (lined) left = -s;
    if (flat(F.pos, path[at].p) > 260) { if (!planApproach()) goAround("lost the line"); return; }

    size_t j = at; float ahead = std::fmax(28.f, v * (lined ? 1.1f : 1.4f));
    while (j + 1 < path.size() && path[at].left - path[j].left < ahead) ++j;
    Vec3 aim = path[j].p; if (left < ahead) aim = strip->a + dir(*strip) * (s + ahead);
    float k = clampv(path[at].left > path[std::min(at + 1, path.size() - 1)].left ? (path[at].left - left) / (path[at].left - path[std::min(at + 1, path.size() - 1)].left) : 0.f, 0.f, 1.f);
    const Pt& a = path[at]; const Pt& b = path[std::min(at + 1, path.size() - 1)];
    float zWant = lerpf(a.p.z, b.p.z, k), grade = a.left - b.left > 1 ? (b.p.z - a.p.z) / (a.left - b.left) : -slope();

    float turn = std::fabs(wrapDeg(dirHeading(path[j].p - F.pos) - dirHeading(vel)));
    float speed = left > 1500 ? (turn > 12 || left < 2200 ? slow() : vmax * 0.8f) : lerpf(final(), slow(), clampv((left - 700) / 700, 0.f, 1.f));
    float h = F.pos.z - gear - runwayZ(s), vz;
    line = left > 1300 ? std::string("Landing at ") + strip->name : left > 0 ? "On the approach" : "Touching down";
    if (left < 1800) wheels(true); else if (left > 2600) wheels(false);

    if (left > 1000 && F.now - looked > 220) {   // the height data should keep us clear of hills, but look as well
        looked = F.now;
        size_t k = at; while (k + 1 < path.size() && path[at].left - path[k].left < 210) ++k;   // along the way we will really go, not just where the nose points
        Vec3 to = path[k].p, l = leftOf((to - F.pos).flat().norm()) * half; bool hill = false;
        for (float o : {0.f, -1.f, 1.f}) hill = hill || ray(F.pos + l * o, to + l * o, true);
        if (hill) { climbTo = std::fmax(safeHeight(), F.pos.z + 110); logLine("high ground ahead at %.0f %.0f, climbing", F.pos.x, F.pos.y); enter(Ph::Climb); return; }
    }
    if (left < 900) {   // on the way down
        zWant = runwayZ(s) + gear + glide(s); grade = s < 0 || h > 5 ? -slope() : 0;
        if (F.now - looked > 220 && left > 40) {
            looked = F.now;
            if (left < 600 && blockedAhead(3.f)) { goAround("something in the way"); return; }
            float p = parkedOn(); stopAt = length(*strip) - nose;
            if (p < 1e8f) { stopAt = std::fmin(stopAt, p - nose - 12); if (stopAt < strip->touch + 65 && left > 110) { ++busy; goAround("runway in use"); return; } }
        }
        if (left < 230 && left > 90 && (std::fabs(across(F.pos)) > 6 || std::fabs(wrapDeg(dirHeading(vel) - dirHeading(dir(*strip)))) > 8 || std::fabs(F.pos.z - zWant) > 9)) { goAround("not lined up"); return; }
    }
    vz = grade * v + (zWant - F.pos.z) * 0.8f;
    vz = clampv(vz, -0.24f * v, 0.24f * v);
    bool low = left < 140;
    if (low) { Flare f = flareAt(); float ease = -(1.f + 0.9f * std::fmax(0.f, h)); vz = s > f.s ? ease : std::fmax(vz, ease); if (h < 6) speed = final() * 0.9f; }
    steer(aim, speed, vz, left < 250 ? 14.f : 38.f, low ? 3.5f : 2.f);

    float up = N::GET_ENTITY_HEIGHT_ABOVE_GROUND(veh);   // wheels on: the plane stops sinking although we are still asking it to
    if (low && s > -15 && h < 1.6f && (N::IS_VEHICLE_ON_ALL_WHEELS(veh) || F.vel.z > vel.z + 0.55f || up < gear * 0.8f)) { if (++still >= 2) { downAt = F.now; logLine("down %.0f m in, %.1f m off the line, %.0f mph", s, across(F.pos), F.speed * 2.237f); enter(Ph::Roll); } }
    else still = 0;
    if (low && s > length(*strip) * 0.6f && h > 2 && ph == Ph::Approach) goAround("floated too far");
}

Vec3 lowGround() {   // the way to climb out: straight on if we can, otherwise the smallest turn with room below
    Vec3 u = vel.flat().norm(), best = u; float least = 1e9f, h = dirHeading(u);
    for (float o : {0.f, 45.f, -45.f, 90.f, -90.f, 140.f, -140.f}) {
        Vec3 d = headingDir(h + o); float z = std::fmax(groundAt(F.pos + d * 250, 80), groundAt(F.pos + d * 600, 120));
        if (z < F.pos.z - 25) return d;
        if (z < least) { least = z; best = d; }
    }
    return best;
}

void climb() {
    line = "Going around"; float v = vel.flat().len();
    wheels(false);
    bool back = F.now - since > 8000 && F.pos.z > climbTo - 15;    // no way in from here: head back over the field and look again
    if (F.now - looked > 200) {
        looked = F.now; away = away || blockedAhead(4, true);
        if (away) climbTo = std::fmax(climbTo, F.pos.z + 60);
        climbDir = back || away ? (strip->a - F.pos).flat().norm() : lowGround();   // the field itself is always low ground
        if (away && !blockedAhead(4, true)) away = false;
    }
    steer(F.pos + climbDir * 300, slow(), clampv((climbTo - F.pos.z) * 0.7f, 0.f, 0.3f * v), back ? 32 : 28, 3);
    if (F.now - since > 1500 && F.now - planned > 1500 && F.pos.z > climbTo - 12 && tries < 5 && busy < 3) { planned = F.now; if (planApproach()) enter(Ph::Approach); }
    if (F.now - since > 100000) tries = 9;
}

void rollOut() {
    line = "Braking";
    float s = along(F.pos), v = F.vel.flat().len(), room = stopAt - s;
    if (F.now - looked > 150) { looked = F.now; float p = parkedOn(); if (p < 1e8f) stopAt = std::fmin(stopAt, p - nose - 6); }
    float brake = clampv(v * v / (2 * std::fmax(1.f, room - 25)), 4.f, 14.f);   // some in hand, in case it brakes worse than we ask
    float next = std::fmax(0.f, v - brake * F.dt);
    if (v < 1.5f || room < 1) { N::BRING_VEHICLE_TO_HALT(veh, 1.f, 1, false); if (v < 0.6f || F.now - downAt > 25000) { N::STOP_BRINGING_VEHICLE_TO_HALT(veh); enter(Ph::Taxi); dirty = still = 0; } return; }
    Vec3 u = dir(*strip), d = (u - leftOf(u) * clampv(across(F.pos) * 0.03f, -0.08f, 0.08f)).norm() * next;
    N::SET_ENTITY_VELOCITY(veh, d.x, d.y, std::fmin(F.vel.z, 0.f) - 0.2f);
    float off = wrapDeg(dirHeading(d) - F.heading);
    if (F.now - downAt < 2500 && !N::IS_VEHICLE_ON_ALL_WHEELS(veh)) { Axes a = axes(); Vec3 w = a.f * (a.r.z * 3.f); N::SET_ENTITY_ANGULAR_VELOCITY(veh, w.x, w.y, clampv(off / kDeg * 1.5f, -0.6f, 0.6f)); }   // wings level until it settles
    else if (std::fabs(off) > 3) N::SET_ENTITY_ANGULAR_VELOCITY(veh, 0, 0, clampv(off / kDeg * 1.5f, -0.6f, 0.6f));
}

bool clearTo(Vec3 to, float reach) {   // room for the wings all the way
    Vec3 d = (to - F.pos).flat(), u = d.norm(), l = leftOf(u); float len = std::fmin(reach, d.len() + 1);
    for (float o : {0.f, -half - 0.8f, half + 0.8f, -half * 0.5f, half * 0.5f}) if (ray(F.pos + l * o, F.pos + l * o + u * len)) return false;
    return true;
}

Result taxi() {   // the last bit, on the ground
    float d = flat(goal, F.pos), v = F.vel.flat().len();
    auto halt = [&] { N::BRING_VEHICLE_TO_HALT(veh, 1.f, 1, false); };
    line = "Taxiing";
    if (d < 3) { if (v < 0.5f) { N::STOP_BRINGING_VEHICLE_TO_HALT(veh); return Result::Here; } halt(); return Result::Busy; }
    if (d > kTaxi || (!away && !clearTo(goal, 400))) { if (v < 0.5f) return Result::Landed; halt(); return Result::Busy; }
    away = true;
    if (F.now - looked > 200) { looked = F.now; dirty = clearTo(goal, 22) ? 0 : dirty + 1; }
    if (F.speed > 0.8f || !still) still = F.now;
    if (dirty) { halt(); if (dirty > 25) return Result::Landed; return Result::Busy; }   // somebody walked in front: wait a few seconds
    if (F.now - still > 6000) return Result::Landed;   // not getting any further
    float off = wrapDeg(dirHeading((goal - F.pos).flat()) - F.heading), rate = clampv(off * 1.2f, -26.f, 26.f);
    float want = std::fmin(std::fabs(off) > 35 ? 3.5f : 8.f, std::sqrt(2 * 1.2f * std::fmax(0.2f, d - 1.5f))), next = clampv(want, v - 4 * F.dt, v + 2.5f * F.dt);
    Vec3 u = headingDir(F.heading + rate * F.dt) * next;
    N::STOP_BRINGING_VEHICLE_TO_HALT(veh);
    N::SET_ENTITY_VELOCITY(veh, u.x, u.y, std::fmin(F.vel.z, 0.4f));
    N::SET_ENTITY_ANGULAR_VELOCITY(veh, 0, 0, rate / kDeg);
    return Result::Busy;
}

void cruise() {   // no runway wanted: pass low over the spot, or tuck in behind whoever we are meant to follow
    float v = vel.flat().len(), speed = vmax * 0.75f, d = flat(goal, F.pos), z = 0;
    Vec3 aim = goal, u = vel.flat().norm();
    if (follow) {
        Vec3 fv = N::GET_ENTITY_VELOCITY(follow); float fs = fv.flat().len();
        Vec3 back = fs > 5 ? fv.flat().norm() : (goal - F.pos).flat().norm();
        aim = goal - back * 75; float lag = (aim - F.pos).flat().dot(back);
        speed = clampv(fs + lag * 0.25f, 30.f, vmax * 0.95f); z = goal.z + 6; line = "Following";
        if (flat(aim, F.pos) < 120 || lag < 0) aim = aim + back * 160;
    } else {
        if (d < 160) out = true;                  // been over it: carry on, then come round again
        if (d > 1000) out = false;
        if (out) aim = F.pos + u * 200;
        line = d < 1100 ? "Overhead" : "";
    }
    for (float t = 0; t <= 12; t += 0.75f) z = std::fmax(z, groundAt(F.pos + u * (v * t), 40) + gear + 38 - std::fmax(0.f, t - 3) * v * 0.16f);   // low, but over everything
    if (F.now - looked > 200) { looked = F.now; if (blockedAhead(4, true)) climbTo = F.pos.z + 45; else climbTo -= 1.5f; }
    z = std::fmax(z, climbTo);
    wheels(false);
    steer(aim, speed, clampv((z - F.pos.z) * 0.6f, -0.18f * v, 0.28f * v), 38, 2);
}

Result pilot() {   // the plane will not be guided, so ask the game's own pilot and hope for the best
    if (!looked) {
        looked = F.now;
        if (strip) { N::CONTROL_LANDING_GEAR(veh, 0); N::TASK_PLANE_LAND(F.me, veh, strip->a.x, strip->a.y, strip->a.z, strip->b.x, strip->b.y, strip->b.z); }
        else N::TASK_PLANE_MISSION(F.me, veh, 0, 0, goal.x, goal.y, goal.z, 4, 60.f, 0.f, -1.f, std::fmax(F.pos.z, goal.z + 120), 100.f, true);
    }
    line = strip ? std::string("Landing at ") + strip->name : "";
    if (!strip && F.now - looked > 3000 && follow) looked = 0;
    return strip && F.speed < 1 && N::GET_ENTITY_HEIGHT_ABOVE_GROUND(veh) < 6 ? Result::Landed : Result::Busy;
}

const Strip* nearestStrip(Vec3 to) {
    const Strip* best = nullptr;
    for (const Strip& s : kStrips) if (half <= s.span && (!best || toStrip(s, to) < toStrip(*best, to))) best = &s;
    return best;
}
void measure() {
    NVec3 lo{}, hi{}; N::GET_MODEL_DIMENSIONS(N::GET_ENTITY_MODEL(veh), &lo, &hi);
    half = clampv(std::fmax(hi.x, -lo.x), 2.f, 55.f); nose = clampv(hi.y, 2.f, 45.f); gear = clampv(-lo.z, 0.8f, 11.f);
    vmax = clampv(N::GET_VEHICLE_ESTIMATED_MAX_SPEED(veh), 55.f, 110.f);
}
}  // namespace

void reset() { ph = Ph::Off; path.clear(); strip = nullptr; follow = 0; veh = 0; line.clear(); ignored = false; }

bool onGround(Vehicle v) { return N::GET_ENTITY_HEIGHT_ABOVE_GROUND(v) < 12 && F.speed < 24; }

bool canTaxi(Vec3 to) {   // both we and the spot are on the same airfield
    for (const Strip& s : kStrips) if (toStrip(s, to) < 260 && toStrip(s, F.pos) < 260 && flat(to, F.pos) < kTaxi) return true;
    return false;
}

const char* begin(Vehicle v, Vec3 to, Entity chase, bool waypoint) {   // returns the airfield we will land at, if any
    veh = v; goal = to; follow = chase; measure();
    vel = F.vel; if (vel.flat().len() < 20) vel = headingDir(F.heading) * 28;
    was = F.pos; asked = got = 0; deaf = still = dirty = tries = busy = 0; looked = 0; grip = 0; climbTo = -1000; out = away = false; path.clear(); at = 0;
    strip = nullptr; gearDown = N::GET_VEHICLE_HAS_LANDING_GEAR(veh) && N::GET_LANDING_GEAR_STATE(veh) == 0;
    if (onGround(v)) { enter(Ph::Taxi); return nullptr; }
    if (!chase) {
        strip = nearestStrip(to);
        if (strip && !waypoint && (toStrip(*strip, to) > 330 || to.z > strip->a.z + 25)) strip = nullptr;   // a mission marker out in the open: fly over it
    }
    if (ignored) { enter(Ph::Ai); return strip ? strip->name : nullptr; }
    if (!strip) { enter(Ph::Fly); return nullptr; }
    stopAt = length(*strip) - nose;
    if (planApproach()) enter(Ph::Approach);
    else { climbTo = safeHeight(); enter(Ph::Climb); }
    return strip->name;
}

float fromStrip() { return strip ? toStrip(*strip, goal) : 0; }
void retarget(Vec3 to, Entity chase) { goal = to; if (ph == Ph::Fly) follow = chase && N::DOES_ENTITY_EXIST(chase) ? chase : 0; }
const std::string& status() { return line; }

Result update() {
    obeying();
    switch (ph) {
        case Ph::Approach: approach(); break;
        case Ph::Climb: climb(); break;
        case Ph::Fly: cruise(); break;
        case Ph::Roll: rollOut(); break;
        case Ph::Taxi: return taxi();
        case Ph::Ai: return pilot();
        default: return Result::Busy;
    }
    bool enough = tries >= 5 || busy >= 3;   // hand it back high up, never low over the runway
    return enough && ph == Ph::Climb && (F.pos.z > climbTo - 15 || F.now - since > 30000) ? Result::Failed : Result::Busy;
}
bool rolling() { return ph == Ph::Roll || ph == Ph::Taxi; }
}  // namespace flight
