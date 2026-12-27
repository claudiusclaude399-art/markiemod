// A small stand-in for the game: a city grid with lanes, traffic lights and traffic, a motorway, a dirt track, and a
// built-in driver that follows roads and lights but takes no notice of cars or people, so any safe stopping has
// to come from the plugin. It checks every native call for a known hash, argument count and live handles.
#include "app.h"
#include "game_tables.gen.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <queue>
#include <set>

// ---- roads. Nodes sit on road centres; traffic keeps right.
struct Node { Vec3 p; int flags; std::vector<int> to; float half = 5.6f; int lanes = 1; };
struct Car { Vec3 pos; float heading = 0, v = 0, yaw = 0; Hash model = 100; bool driver = true, atLight = false; std::vector<Vec3> path; size_t at = 0; float want = 0; bool loop = false; int doorsAt = 0; bool upside = false; float drift = 0; };
struct Person { Vec3 pos, vel; int hp = 200, veh = 0; bool group = false; float sway = 0; };
struct Mark { int sprite, colour; Vec3 pos; bool route; int ent; };

struct World {
    std::vector<Node> nodes; std::map<int, Car> cars; std::map<int, Person> people; std::map<int, Mark> blips;
    int me = 1, veh = 10, last = 10, nextId = 50, nextBlip = 900;
    double t = 100000; float dt = 1.f / 30;
    bool wp = false, mission = false, cutscene = false, online = false, paused = false, control = true, routeOk = true, nodesOk = true, keyboard = true, blocked = false, taskEats = false;
    int gpsSlotShift = 0; bool hop = true, alleys = false, allGreen = false; int steerWorks = 3; float steerSign = 1, steerGain = 1; bool pedalsWork = true;
    std::map<int, float> shown; bool rayHit = false; Vec3 rayAt, rayN{1, 0, 0}; float bias = 0, lagU = 0; std::map<int, float> inject; std::vector<Vec3> posts; float aiLane = 3.2f; int passes = 0, hands = 0, stops = 0; float slowFor = 0; bool rolling = false, showStops = false; std::set<int> aheadOf; bool wasHands = false;
    std::map<int, float> axis; std::set<int> down, prev;
    struct { std::string kind; Vec3 to; float speed = 0, stop = 0; int flags = 0, status = 7; int until = 0, action = 0; std::vector<Vec3> path; size_t at = 0; Hash hash = 0; } task;
    float shift = 0; float haltIn = -1; int leave = -1, retasks = 0, horns = 0, resets = 0, sig = 0, signalled = 0; float ground = 0;
    std::map<std::string, int> calls; std::vector<std::string> errors;
    std::vector<uint64_t> args; uint64_t hash = 0, ret[4] = {};
    std::vector<std::string> texts;
    // measurements
    float minGap = 1e9f, maxOver = 0, maxDecel = 0, decel = 0, overFor = 0; int crashes = 0, hitBy = 0, hitPeople = 0, redRuns = 0; bool inBox = false; std::string crashNote; std::vector<std::string> trail; double inBoxSince = 0, noteAt = 0; std::set<int> touching;
    void err(const std::string& e) { if (errors.size() < 30 && std::find(errors.begin(), errors.end(), e) == errors.end()) errors.push_back(e); }
} W;

// ---- the sky: real runway positions, made-up hills, wind, and a plane that only does roughly as it is told
struct Tree { Vec3 p; float r, top; };
struct Field { const char* name; Vec3 a, b; };
static const Field kFields[] = {{"McKenzie", {1932.5f, 4705.2f, 40.2f}, {2146.2f, 4805.f, 40.2f}}, {"Sandy", {1101.8f, 3081.8f, 39.4f}, {1682.f, 3241.5f, 39.8f}}, {"LSIA", {-1637.8f, -2775.5f, 12.9f}, {-860.8f, -3223.2f, 12.9f}}};
struct Sky {
    bool on = false, obey = true, heights = true, wheelsTold = true, touched = false, ground = false, halted = false; Vec3 v, f{0, 1, 0}, u{0, 0, 1}, w, wantV, wantW; bool setV = false, setW = false; float wind = 1, follow = 1; int gear = 0;
    std::vector<Tree> trees; float downS = 0, downD = 0, downVz = 0, downV = 0, downPitch = 0, downRoll = 0, stopS = 0, minClear = 1e9f, maxBank = 0, maxAgl = 0, passed = 1e9f, topSpeed = 0; int field = -1; bool gearDown = false; std::string crash; Vec3 mark; std::vector<Vec3> track;
} S;
static float sOf(const Field& k, Vec3 p) { return (p - k.a).flat().dot((k.b - k.a).flat().norm()); }
static float dOf(const Field& k, Vec3 p) { return (p - k.a).flat().dot(leftOf((k.b - k.a).flat().norm())); }
static float fromField(const Field& k, Vec3 p) { float L = (k.b - k.a).flat().len(), t = clampv(sOf(k, p), 0.f, L); return (p - (k.a + (k.b - k.a).flat().norm() * t)).flat().len(); }
static float land(float x, float y) {   // lake, sea, desert, and mountains to the north and west
    float z = 42 + 16 * std::sin(x / 310) * std::cos(y / 270) + 9 * std::sin(x / 97 + y / 131);
    if (y > 5050) z += (y - 5050) * 0.55f;
    if (y < 2500 && y > -800) z += 160 + 120 * std::sin(x / 700) * std::sin(y / 600);
    if (x < -900 && y > 1500) z += std::fmin(400.f, (-900 - x) * 0.4f);
    if (y < -2300) z = 8;
    float lx = (x - 900) / 950, ly = (y - 4200) / 420; if (lx * lx + ly * ly < 1) z = 30;
    if (y < -3400 || x < -2000 - (y > 0 ? 2500 : 0) || x > 3600) z = 0;
    for (const Field& k : kFields) { float m = clampv((fromField(k, {x, y, 0}) - 90) / 450, 0.f, 1.f); z = k.a.z + (z - k.a.z) * m; }
    return z;
}
static float halfSpan(Hash m) { return m == 106 ? 19.7f : 5.5f; }
static float legs(Hash m) { return m == 106 ? 1.88f : 1.65f; }
constexpr float kBlock = 120, kLane = 3.2f;
constexpr int kGrid = 6;
static std::vector<Vec3> kLights;
constexpr float kAveY = -700, kAveLen = 1800;
static float halfW(Hash m) { return m == 105 ? 1.3f : 0.95f; }
static float halfL(Hash m) { return m == 105 ? 6.f : 2.3f; }

static int now() { return int(W.t); }
static float flatD(Vec3 a, Vec3 b) { return (a - b).flat().len(); }
static bool green(bool northSouth) { if (W.allGreen) return true; int c = (now() / 1000) % 24; return northSouth ? c < 10 : c >= 12 && c < 22; }   // 2 s all red between

static int addNode(Vec3 p, int f) { W.nodes.push_back({p, f, {}}); return int(W.nodes.size()) - 1; }
static void link(int a, int b, int steps, int f) {   // short segments, as in the game
    int prev = a;
    for (int i = 1; i < steps; ++i) { int n = addNode(W.nodes[size_t(a)].p + (W.nodes[size_t(b)].p - W.nodes[size_t(a)].p) * (float(i) / float(steps)), f); W.nodes[size_t(prev)].to.push_back(n); W.nodes[size_t(n)].to.push_back(prev); prev = n; }
    W.nodes[size_t(prev)].to.push_back(b); W.nodes[size_t(b)].to.push_back(prev);
}
static void buildRoads() {
    static int g[kGrid][kGrid];
    for (int x = 0; x < kGrid; ++x) for (int y = 0; y < kGrid; ++y) g[x][y] = addNode({x * kBlock, y * kBlock, 0}, Road::Junction | Road::Light);
    for (int x = 0; x < kGrid; ++x) for (int y = 0; y < kGrid; ++y) { if (x + 1 < kGrid) link(g[x][y], g[x + 1][y], 6, 0); if (y + 1 < kGrid) link(g[x][y], g[x][y + 1], 6, 0); }
    int ramp = g[kGrid - 1][0], prev = ramp;   // a motorway heading east that curves north, then a dirt track off its end
    for (int i = 1; i <= 60; ++i) { float a = std::fmax(0.f, float(i - 30)) * 2.5f / kDeg; Vec3 p = W.nodes[size_t(prev)].p + Vec3{std::cos(a), std::sin(a), 0} * 30; int n = addNode(p, i < 3 ? 0 : Road::Highway); W.nodes[size_t(prev)].to.push_back(n); W.nodes[size_t(n)].to.push_back(prev); prev = n; }
    for (int x = 0; x < kGrid; ++x) for (int y = 0; y < kGrid; ++y) kLights.push_back({x * kBlock, y * kBlock, 0});
    int av = -1, first = int(W.nodes.size());   // a straight avenue, two lanes each way, crossed by three streets with lights
    for (int i = 0; i <= int(kAveLen / 30); ++i) { bool cross = i && i % 15 == 0 && i * 30 < int(kAveLen); int n = addNode({i * 30.f, kAveY, 0}, cross ? Road::Junction | Road::Light : 0); if (av >= 0) { W.nodes[size_t(av)].to.push_back(n); W.nodes[size_t(n)].to.push_back(av); } av = n; if (cross) { kLights.push_back(W.nodes[size_t(n)].p); for (float side : {-1.f, 1.f}) { int far = addNode({i * 30.f, kAveY + side * 150, 0}, 0); link(n, far, 5, 0); } } }
    for (size_t i = size_t(first); i < W.nodes.size(); ++i) if (std::fabs(W.nodes[i].p.y - kAveY) < 1) { W.nodes[i].half = 11; W.nodes[i].lanes = 2; }
    { Vec3 p{0, -1500, 0}; int last = -1; for (int i = 0; i < 48; ++i) { int n = addNode(p, 0); if (last >= 0) { W.nodes[size_t(last)].to.push_back(n); W.nodes[size_t(n)].to.push_back(last); } last = n; p = p + headingDir(-90 + 50 * std::sin(float(i) * 0.5236f)) * 20; } }   // a road that winds, 44 m bends
    int end = addNode(W.nodes[size_t(prev)].p + Vec3{0, 260, 0}, Road::OffRoad); link(prev, end, 12, Road::OffRoad);
}
static int nearNode(Vec3 p) { int b = 0; float d = 1e9f; for (size_t i = 0; i < W.nodes.size(); ++i) { float q = flatD(W.nodes[i].p, p); if (q < d) { d = q; b = int(i); } } return b; }
static float offRoadBy(Vec3 p) { float best = 1e9f; for (auto& n : W.nodes) if (flatD(n.p, p) < 45) for (int m : n.to) { Vec3 a = W.nodes[size_t(m)].p - n.p; float t = clampv((p - n.p).dot(a) / std::fmax(a.dot(a), 0.01f), 0.f, 1.f); best = std::fmin(best, flatD(n.p + a * t, p) - std::fmin(n.half, W.nodes[size_t(m)].half)); } return best; }
static std::vector<int> route(int a, int b) {
    std::vector<float> d(W.nodes.size(), 1e9f); std::vector<int> from(W.nodes.size(), -1);
    std::priority_queue<std::pair<float, int>> q; d[size_t(a)] = 0; q.push({0, a});
    while (!q.empty()) { auto [c, n] = q.top(); q.pop(); if (n == b) break; if (-c > d[size_t(n)]) continue; for (int m : W.nodes[size_t(n)].to) { float e = -c + flatD(W.nodes[size_t(n)].p, W.nodes[size_t(m)].p); if (e < d[size_t(m)]) { d[size_t(m)] = e; from[size_t(m)] = n; q.push({-e, m}); } } }
    std::vector<int> r; for (int n = b; n >= 0; n = from[size_t(n)]) r.push_back(n);
    std::reverse(r.begin(), r.end()); return r;
}
static std::vector<Vec3> centreLine(Vec3 from, float heading, Vec3 to) {
    int s = nearNode(from); Vec3 f = headingDir(heading);
    if ((W.nodes[size_t(s)].p - from).flat().dot(f) < 0) for (int m : W.nodes[size_t(s)].to) if ((W.nodes[size_t(m)].p - from).flat().norm().dot(f) > 0.7f) { s = m; break; }
    std::vector<Vec3> r{from}; for (int n : route(s, nearNode(to))) r.push_back(W.nodes[size_t(n)].p);
    while (r.size() > 2 && flatD(r[r.size() - 2], to) < flatD(r[r.size() - 2], r.back()) && (to - r.back()).dot(r.back() - r[r.size() - 2]) < 0) r.pop_back();   // do not overshoot
    return r;
}
static std::vector<Vec3> lanes(const std::vector<Vec3>& c, float across = kLane) {   // keep right of the centre line
    std::vector<Vec3> r;
    for (size_t i = 1; i < c.size(); ++i) { Vec3 d = (c[i] - c[i - 1]).flat().norm(), e = i + 1 < c.size() ? (c[i + 1] - c[i]).flat().norm() : d; Vec3 o = (leftOf(d) + leftOf(e)) * -0.5f; r.push_back(c[i] + o * across); }
    return r;
}
static Vec3 along(const std::vector<Vec3>& p, float d, bool* ok) { *ok = true; for (size_t i = 1; i < p.size(); ++i) { float l = flatD(p[i - 1], p[i]); if (d <= l) return p[i - 1] + (p[i] - p[i - 1]) * (l > 0 ? d / l : 0); d -= l; } *ok = false; return p.empty() ? Vec3{} : p.back(); }
static float pathLen(const std::vector<Vec3>& p) { float l = 0; for (size_t i = 1; i < p.size(); ++i) l += flatD(p[i - 1], p[i]); return l; }

static Car& mine() { return W.cars[W.veh]; }
static Vec3 myPos() { return W.people[W.me].veh ? W.cars[W.people[W.me].veh].pos : W.people[W.me].pos; }
static bool heldK(int c) { return W.down.count(c) != 0; }

// red light? distance to the stop line on our approach, or a large number
static float apart(const Car& a, const Car& b) {   // gap between two cars as real rectangles, negative when they overlap
    Vec3 d = (b.pos - a.pos).flat(); float best = -1e9f;
    for (float h : {a.heading, a.heading + 90, b.heading, b.heading + 90}) { Vec3 u = headingDir(h); auto half = [&](const Car& c) { return std::fabs(u.dot(headingDir(c.heading))) * halfL(c.model) + std::fabs(u.dot(leftOf(headingDir(c.heading)))) * halfW(c.model); }; best = std::fmax(best, std::fabs(d.dot(u)) - half(a) - half(b)); }
    return best;
}
static float stopLine(const Car& c, bool* red) {
    Vec3 f = headingDir(c.heading); *red = false; float best = 1e9f;
    for (Vec3 at : kLights) {
        Vec3 d = (at - c.pos).flat(); float ahead = d.dot(f) - (at.y < -100 && std::fabs(f.y) > 0.7f ? 14 : 9), side = std::fabs(d.dot(leftOf(f)));
        if (side > (at.y < -100 ? 12 : 8) || ahead < -1 || ahead > 60 || ahead >= best) continue;
        best = ahead; *red = !green(std::fabs(f.y) > std::fabs(f.x));
    }
    return best;
}
static void steer(Car& c, const std::vector<Vec3>& p, size_t& at, float v, float dt) {
    while (at < p.size() && flatD(p[at], c.pos) < (at + 1 == p.size() ? 1.2f : std::fmax(4.f, c.v * 0.55f))) ++at;
    if (at >= p.size()) return;
    float want = dirHeading(p[at] - c.pos), turn = clampv(wrapDeg(want - c.heading) * 3.f, -std::fmax(12.f, v / 5.f * kDeg), std::fmax(12.f, v / 5.f * kDeg));   // 5 m turning circle
    if (v < 0.3f) turn = 0;
    float grip = 8.f / std::fmax(v, 1.f) * kDeg; turn = clampv(turn, -grip, grip);   // washes wide when too fast
    c.yaw = turn / kDeg; c.heading = wrapDeg(c.heading + turn * dt);
}
static void go(Car& c, float want, float dt) { c.v += clampv((want - c.v) * 2.5f, -6.f, 3.f) * dt; if (c.v < 0.05f && want < 0.1f) c.v = 0; }

static void stepMine(float dt) {
    Car& c = mine(); auto& t = W.task; float before = c.v; c.yaw = 0; c.atLight = false;
    if (W.people[W.me].veh != W.veh) return;
    float want = 0; bool ai = !t.kind.empty() && t.status == 1;
    if (ai && t.kind == "temp") { if (now() > t.until) { t.status = 7; ai = false; } else { c.pos = c.pos - headingDir(c.heading) * (W.blocked ? 0.f : 2.5f * dt); c.heading = wrapDeg(c.heading + (t.action == 13 ? 14.f : t.action == 14 ? -14.f : 0) * dt); c.v = 0; return; } }
    if (ai) {
        want = t.speed;
        bool red, forLight = false; float line = stopLine(c, &red);
        if ((t.flags & Drive::StopAtLights) && red && line > -2.8f && c.v * c.v / 12.f < line + 1) { forLight = c.v * c.v / (2 * std::fmax(0.2f, line - 1)) > 2.2f || line < 1.5f; if (line < 4 && c.v < 0.5f) { c.atLight = true; want = 0; } }
        bool gone = t.at >= t.path.size();
        if (t.kind != "wander" && (flatD(t.to, c.pos) < t.stop || gone)) { want = 0; if (c.v < 0.3f) t.status = 7; }
        if (W.haltIn >= 0) { c.v = std::fmax(0.f, c.v - std::fmax(c.v * c.v / (2 * std::fmax(W.haltIn, 0.05f)), 2.f) * dt); W.haltIn = std::fmax(0.f, W.haltIn - c.v * dt); }
        else if (forLight) c.v = std::fmax(0.f, c.v - clampv(c.v * c.v / (2 * std::fmax(0.2f, line - 1)), 0.8f, 7.f) * dt);
        else go(c, want, dt);
        float shift = 0; Vec3 f = headingDir(c.heading);
        if (t.flags & Drive::ChangeLanes) for (auto& [id, o] : W.cars) if (id != W.veh && o.v < 1 && !o.atLight) { Vec3 d = (o.pos - c.pos).flat(); float y = d.dot(f); if (y > -7 && y < 22 && std::fabs(d.dot(leftOf(f)) + W.shift) < 2.4f && c.pos.y > -600) shift = 3.6f; }
        W.shift += clampv(shift - W.shift, -2.5f * dt, 2.5f * dt) * (c.v > 0.4f ? 1.f : 0.f);
        std::vector<Vec3> p = t.path; if (W.shift > 0.05f && t.at < p.size()) { Vec3 d = t.at ? (p[t.at] - p[t.at - 1]).flat().norm() : f; p[t.at] = p[t.at] + leftOf(d) * W.shift; }
        steer(c, p, t.at, c.v, dt);
    } else {   // the player's own controls, pressed or simulated
        float gas = heldK(C::Gas) ? 1.f : W.pedalsWork ? W.inject[C::Gas] : 0, brk = heldK(C::Brake) ? 1.f : W.pedalsWork ? W.inject[C::Brake] : 0;
        float u = clampv((W.steerWorks & 1 ? W.bias : 0) - (W.steerWorks & 2 ? W.inject[C::Steer] : 0) - W.axis[C::Steer], -1.f, 1.f) * W.steerSign;
        W.lagU += (u - W.lagU) * std::fmin(1.f, dt / 0.12f);
        c.yaw = clampv(W.lagU * W.steerGain / 5.5f / (1 + 0.06f * c.v) * c.v, -9.f / std::fmax(c.v, 1.f), 9.f / std::fmax(c.v, 1.f)); c.heading = wrapDeg(c.heading + c.yaw * kDeg * dt);
        c.v = std::fmax(0.f, c.v + (gas * std::fmax(0.8f, 6 - c.v * 0.1f) - 0.5f - brk * 9.f) * dt);
        if (W.haltIn >= 0) c.v = std::fmax(0.f, c.v - 8 * dt);
    }
    W.bias = 0; W.shown = W.inject; W.inject.clear();   // the game reports simulated input like any other
    if (W.blocked) c.v = 0;
    W.decel += ((before - c.v) / dt - W.decel) * std::fmin(1.f, dt * 5); W.maxDecel = std::fmax(W.maxDecel, W.decel);
    c.pos = c.pos + headingDir(c.heading) * c.v * dt;
}
static Vec3 crossV(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static void stepPlane(float dt) {
    Car& c = mine(); static Rng g; float legsLen = legs(c.model);
    if (S.setV && S.obey) S.v = S.v + (S.wantV - S.v) * S.follow; else { S.v = S.v * (1 - 0.05f * dt); S.v.z -= 1.5f * dt; }
    if (S.setW) S.w = S.w + (S.wantW - S.w) * 0.8f; else S.w = S.w * (1 - 1.5f * dt);
    S.setV = S.setW = false;
    S.v = S.v + Vec3{g.range(-6, 6), g.range(-6, 6), g.range(-7, 5)} * (S.wind * dt * 1.5f);   // gusts, and lift that does not quite balance
    S.w = S.w + Vec3{g.range(-1, 1), g.range(-1, 1), g.range(-1, 1)} * (S.wind * dt * 1.5f);
    if (W.haltIn >= 0 && S.ground) S.v = S.v.flat().norm() * std::fmax(0.f, S.v.flat().len() - 8 * dt);
    S.f = (S.f + crossV(S.w, S.f) * dt).norm(); S.u = (S.u + crossV(S.w, S.u) * dt); S.u = (S.u - S.f * S.u.dot(S.f)).norm();
    c.pos = c.pos + S.v * dt; c.heading = dirHeading(S.f); c.v = S.v.len();
    float gz = land(c.pos.x, c.pos.y), h = c.pos.z - legsLen - gz, roll = std::asin(clampv(crossV(S.f, S.u).z, -1.f, 1.f)) * kDeg, pitch = std::asin(clampv(S.f.z, -1.f, 1.f)) * kDeg;
    int k = 0; for (int i = 1; i < 3; ++i) if (fromField(kFields[i], c.pos) < fromField(kFields[k], c.pos)) k = i;
    const Field& fd = kFields[k]; float off = fromField(fd, c.pos);
    if (h <= 0) {
        if (!S.touched) { S.touched = true; S.field = k; S.downS = sOf(fd, c.pos); S.downD = dOf(fd, c.pos); S.downVz = S.v.z; S.downV = c.v; S.downPitch = pitch; S.downRoll = roll; S.gearDown = S.gear == 0; }
        if (S.v.z < -4.5f) S.crash = "hit the ground hard";
        if (std::fabs(roll) > 12 && c.v > 10) S.crash = "wing tip on the ground";
        if (S.gear != 0) S.crash = "landed on its belly";
        if (off > 9 && c.v > 14) S.crash = "off the runway at speed";
        c.pos.z = gz + legsLen; S.v.z = std::fmax(0.f, S.v.z); S.ground = true; S.f.z *= 1 - std::fmin(1.f, 3 * dt); S.f = S.f.norm(); S.u = {0, 0, 1};
        float side = S.v.flat().dot(leftOf(S.f)); S.v = S.v - leftOf(S.f) * (side * std::fmin(1.f, 4 * dt)); if (W.haltIn < 0) S.v = S.v * (1 - 0.1f * dt);
    } else { if (h > 0.3f) S.ground = false; if (h > 1) { S.maxBank = std::fmax(S.maxBank, std::fabs(roll)); } }
    if (S.ground && !S.halted) { S.stopS = sOf(fd, c.pos); if (c.v < 1.5f) S.halted = true; }
    if (off > 950 && driver::on()) { S.minClear = std::fmin(S.minClear, h); S.maxAgl = std::fmax(S.maxAgl, h); }
    S.passed = std::fmin(S.passed, flatD(c.pos, S.mark)); S.topSpeed = std::fmax(S.topSpeed, c.v);
    Vec3 l = leftOf(S.f.flat().norm());
    for (const Tree& t : S.trees) { Vec3 d = (t.p - c.pos).flat(); float y = std::fabs(d.dot(S.f.flat().norm())), x = std::fabs(d.dot(l)); if (y < 4 + t.r && x < halfSpan(c.model) + t.r && c.pos.z - 1 < t.top && c.v > 1) S.crash = "hit something standing up"; }
    for (auto& [id, o] : W.cars) if (id != W.veh && flatD(o.pos, c.pos) < halfSpan(c.model) + 2 && std::fabs(o.pos.z - c.pos.z) < 5 && c.v > 1) S.crash = "hit a parked plane";
    for (auto& [id, o] : W.cars) if (id != W.veh && o.pos.z > 60) o.pos = o.pos + headingDir(o.heading) * o.v * dt;
    if (int(W.t / 500) != int((W.t - dt * 1000) / 500)) S.track.push_back({c.pos.x, c.pos.y, c.pos.z});
}
static void stepWorld(float dt) {
    if (S.on) { stepPlane(dt); return; }
    stepMine(dt);
    std::vector<int> gone;
    for (auto& [id, c] : W.cars) if (id != W.veh && !c.path.empty()) {
        float want = c.want; bool red; float line = stopLine(c, &red); c.atLight = false;
        if (red && line > -0.5f) { want = std::fmin(want, std::sqrt(7.f * std::fmax(0.f, line - 0.5f))); c.atLight = line < 3 && c.v < 0.5f; }
        for (auto& [o, d] : W.cars) if (o != id) { Vec3 r = (d.pos - c.pos).flat(); float y = r.dot(headingDir(c.heading)), x = std::fabs(r.dot(leftOf(headingDir(c.heading)))); float gap = y - halfL(c.model) - halfL(d.model); if (y > 0 && y < 50 && x < 0.1f + halfW(c.model) + halfW(d.model)) { want = std::fmin(want, std::sqrt(std::fmax(0.f, d.v * d.v + 6 * (gap - 3.4f)))); if (gap < 4.4f && c.v < 0.5f && d.atLight) c.atLight = true; } }
        go(c, want, dt); steer(c, c.path, c.at, c.v, dt); c.pos = c.pos + headingDir(c.heading) * c.v * dt;
        if (c.drift != 0 && c.v > 3) { float m = clampv(c.drift, -1.2f * dt, 1.2f * dt); c.drift -= m; c.pos.y += m; for (Vec3& p : c.path) p.y += m; }
        if (c.at >= c.path.size()) gone.push_back(id);
    }
    for (int id : gone) W.cars.erase(id);
    for (auto& [id, p] : W.people) if (!p.veh) { if (p.sway > 0) p.vel.x = p.sway * std::sin(float(now() % 100000) / 900.f + float(id)); p.pos = p.pos + p.vel * dt; }
    // measure
    if (W.t - W.noteAt > 300) { W.noteAt = W.t; Car& m = mine(); Vec3 mf = headingDir(m.heading); int n = 0; float bd = 1e9f; for (auto& [id, o] : W.cars) if (id != W.veh && flatD(o.pos, m.pos) < bd) { bd = flatD(o.pos, m.pos); n = id; } char b[220]; Vec3 d = n ? (W.cars[n].pos - m.pos).flat() : Vec3{};
        std::snprintf(b, sizeof b, "    t%.1f me %.0f,%.0f h%.0f v%.1f want %.1f halt %.1f | nearest %d fwd %.1f left %.1f v%.1f turned %.0f | %s", W.t / 1000, m.pos.x, m.pos.y, m.heading, m.v, W.task.speed, W.haltIn, n, d.dot(mf), d.dot(leftOf(mf)), n ? W.cars[n].v : 0.f, n ? wrapDeg(W.cars[n].heading - m.heading) : 0.f, driver::status().line.c_str()); W.trail.push_back(b); if (W.trail.size() > 9) W.trail.erase(W.trail.begin()); }
    Car& c = mine(); Vec3 f = headingDir(c.heading), l = leftOf(f);
    if (!W.people[W.me].veh) return;
    for (auto& [id, o] : W.cars) if (id != W.veh) { Vec3 d = (o.pos - c.pos).flat(); float dh = (o.heading - c.heading) / kDeg, hw = std::fabs(std::cos(dh)) * halfW(o.model) + std::fabs(std::sin(dh)) * halfL(o.model), hl = std::fabs(std::cos(dh)) * halfL(o.model) + std::fabs(std::sin(dh)) * halfW(o.model); { float fy = d.dot(f); if (fy > hl + 2.3f && fy < 60 && std::fabs(d.dot(l)) < 9 && std::cos(dh) > 0.7f) W.aheadOf.insert(id); else if (fy < -hl - 2.3f && W.aheadOf.erase(id)) ++W.passes; }
        float y = std::fabs(d.dot(f)) - 2.3f - hl, x = std::fabs(d.dot(l)) - 0.95f - hw; if (x < -0.1f) W.minGap = std::fmin(W.minGap, std::fmax(y, -1.f)); Vec3 u = d.norm(); bool ours = c.v * f.dot(u) > -(headingDir(o.heading) * o.v).dot(u); bool touch = apart(c, o) < -0.05f, first = touch && !W.touching.count(id); if (touch) W.touching.insert(id); else W.touching.erase(id); if (first && !(ours && c.v > 0.5f)) ++W.hitBy; if (first && ours && c.v > 0.5f) { if (!W.crashes) { char b[160]; std::snprintf(b, sizeof b, "car %d at t=%d me %.0f,%.0f h%.0f v%.1f other %.0f,%.0f h%.0f v%.1f", id, now(), c.pos.x, c.pos.y, c.heading, c.v, o.pos.x, o.pos.y, o.heading, o.v); W.crashNote = b; std::printf("  contact: %s\n", b); for (auto& l : W.trail) std::printf("%s\n", l.c_str()); } ++W.crashes; } }
    for (auto& [id, p] : W.people) if (!p.veh && p.hp > 100) { Vec3 d = (p.pos - c.pos).flat(); if (std::fabs(d.dot(f)) < 2.5f && std::fabs(d.dot(l)) < 1.2f && c.v > 0.5f) ++W.hitPeople; }
    for (Vec3 p : W.posts) { Vec3 d = (p - c.pos).flat(); if (std::fabs(d.dot(f)) < 2.5f && std::fabs(d.dot(l)) < 1.15f && c.v > 0.5f && !W.touching.count(-int(p.x))) { W.touching.insert(-int(p.x)); ++W.crashes; W.crashNote = "a post"; std::printf("  contact: post at %.0f,%.0f\n", p.x, p.y); for (auto& q : W.trail) std::printf("%s\n", q.c_str()); } }
    if (weave::on() && !W.wasHands) ++W.hands;
    W.wasHands = weave::on();
    if (driver::on() && driver::status().line != "Pulling up") { if (c.v > 4) { W.slowFor = 0; W.rolling = true; } else if (c.v < 1.5f && W.rolling) { ++W.stops; W.rolling = false; if (W.showStops) for (size_t i = W.trail.size() > 4 ? W.trail.size() - 4 : 0; i < W.trail.size(); ++i) std::printf("  stop:%s\n", W.trail[i].c_str()); } }
    float lim; driver::limitAt(c.pos, &lim);
    if (driver::on()) { if (c.v > lim + 0.7f) W.overFor += dt; W.maxOver = std::fmax(W.maxOver, c.v - lim); }
    bool box = false; for (Vec3 q : kLights) if (std::fabs(c.pos.x - q.x) < 6 && std::fabs(c.pos.y - q.y) < (q.y < -100 ? 11 : 6)) box = true;
    if (box && !W.inBox && driver::on() && !green(std::fabs(f.y) > std::fabs(f.x))) { int k = (now() / 1000) % 12; if (k < 10) { ++W.redRuns; std::printf("  red entered at t%.1f phase %d\n", W.t / 1000, (now() / 1000) % 24); for (auto& l : W.trail) std::printf("%s\n", l.c_str()); } }   // entering during the change-over is not running a red
    W.inBox = box;
}

// ---- natives
static float fa(int i) { float f; std::memcpy(&f, &W.args[size_t(i)], 4); return f; }
static int ia(int i) { return int(W.args[size_t(i)]); }
static std::string sa(int i) { return W.args[size_t(i)] ? reinterpret_cast<const char*>(W.args[size_t(i)]) : ""; }
template <class T> static T* pa(int i) { return reinterpret_cast<T*>(W.args[size_t(i)]); }
static void rf(float f) { std::memset(W.ret, 0, 8); std::memcpy(W.ret, &f, 4); }
static void ri(int v) { W.ret[0] = uint32_t(v); }
static bool isPlane(int m) { return m == 103 || m == 106; }
static NVec3 nv(Vec3 v) { return {v.x, 0, v.y, 0, v.z, 0}; }
static void rv(Vec3 v) { NVec3 n = nv(v); std::memcpy(W.ret, &n, sizeof n); }
static bool alive(int e) { return W.cars.count(e) || W.people.count(e); }
static Vec3 posOf(int e) { return W.cars.count(e) ? W.cars[e].pos : W.people.count(e) ? (W.people[e].veh ? W.cars[W.people[e].veh].pos : W.people[e].pos) : Vec3{}; }
static Vec3 goalOfRoute(int s, bool* ok) {
    *ok = false; int want = (s + 3 - W.gpsSlotShift) % 3;
    if (!W.routeOk) return {};
    if (want == 0 && W.wp) for (auto& [b, m] : W.blips) if (m.sprite == 8) { *ok = true; return m.pos; }
    if (want == 1) for (auto& [b, m] : W.blips) if (m.route && m.sprite != 8) { *ok = true; return m.ent ? posOf(m.ent) : m.pos; }
    return {};
}
static void setTask(const char* k, Hash h, Vec3 to, float sp, int fl, float stop) {
    auto& t = W.task; t = {}; t.kind = k; t.hash = h; t.to = to; t.speed = sp; t.flags = fl; t.stop = stop; t.status = 1; ++W.retasks;
    if (std::isnan(to.x) || std::isnan(sp)) W.err("NaN in a driving task");
    if (sp < 0 || sp > 120) W.err("absurd speed in a driving task");
}

using Fn = std::function<void()>;
static std::map<std::string, Fn>& table() {
    static std::map<std::string, Fn> t; if (!t.empty()) return t;
    for (const char* n : {"DRAW_RECT", "SET_TEXT_FONT", "SET_TEXT_SCALE", "SET_TEXT_COLOUR", "SET_TEXT_DROPSHADOW", "SET_TEXT_CENTRE", "SET_TEXT_RIGHT_JUSTIFY", "SET_TEXT_WRAP", "BEGIN_TEXT_COMMAND_DISPLAY_TEXT", "END_TEXT_COMMAND_DISPLAY_TEXT", "BEGIN_TEXT_COMMAND_DISPLAY_HELP",
         "END_TEXT_COMMAND_DISPLAY_HELP", "PLAY_SOUND_FRONTEND", "DISABLE_CONTROL_ACTION", "SET_DRIVER_ABILITY", "SET_DRIVER_AGGRESSIVENESS", "SET_CINEMATIC_MODE_ACTIVE", "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "CLEAR_PRIMARY_VEHICLE_TASK"}) t[n] = [] {};
    t["ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME"] = [] { if (sa(0).size() > 99) W.err("text over 99 characters is cut off: " + sa(0)); W.texts.push_back(sa(0)); };
    t["IS_WAYPOINT_ACTIVE"] = [] { ri(W.wp); };
    t["GET_FIRST_BLIP_INFO_ID"] = [] { int s = ia(0); W.calls["iter"] = 0; ri(0); for (auto& [b, m] : W.blips) if (m.sprite == s) { ri(b); W.calls["iter"] = b; return; } };
    t["GET_NEXT_BLIP_INFO_ID"] = [] { ri(0); for (auto& [b, m] : W.blips) if (m.sprite == ia(0) && b > W.calls["iter"]) { ri(b); W.calls["iter"] = b; return; } };
    t["DOES_BLIP_EXIST"] = [] { ri(W.blips.count(ia(0)) != 0); };
    t["GET_BLIP_INFO_ID_COORD"] = t["GET_BLIP_COORDS"] = [] { auto it = W.blips.find(ia(0)); if (it == W.blips.end()) { W.err("dead blip used"); return; } rv(it->second.ent ? posOf(it->second.ent) : it->second.pos); };
    t["GET_BLIP_INFO_ID_DISPLAY"] = [] { ri(4); };
    t["GET_BLIP_INFO_ID_ENTITY_INDEX"] = [] { ri(W.blips.count(ia(0)) ? W.blips[ia(0)].ent : 0); };
    t["GET_BLIP_COLOUR"] = [] { ri(W.blips[ia(0)].colour); };
    t["DOES_BLIP_HAVE_GPS_ROUTE"] = [] { ri(W.blips[ia(0)].route); };
    t["SET_NEW_WAYPOINT"] = [] { for (auto it = W.blips.begin(); it != W.blips.end();) it = it->second.sprite == 8 ? W.blips.erase(it) : std::next(it); W.blips[W.nextBlip++] = {8, 84, {fa(0), fa(1), 0}, true, 0}; W.wp = true; };
    t["GET_POS_ALONG_GPS_TYPE_ROUTE"] = [] { bool ok; Vec3 g = goalOfRoute(ia(3), &ok); ri(0); if (!ok) return; static Vec3 cp, cg; static std::vector<Vec3> c; if (flatD(cp, myPos()) > 0.01f || flatD(cg, g) > 0.01f || c.empty()) { c = centreLine(myPos(), mine().heading, g); if (!W.hop && c.size() > 2) { Vec3 u = (c[2] - c[1]).flat().norm(); c[0] = c[1] + u * (c[0] - c[1]).flat().dot(u); } cp = myPos(); cg = g; } Vec3 p = along(c, fa(2), &ok); if (ok) { *pa<NVec3>(0) = nv(p); ri(1); } };
    t["GET_CLOSEST_VEHICLE_NODE"] = [] { if (S.on) { *pa<NVec3>(3) = nv({fa(0), fa(1), land(fa(0), fa(1))}); ri(1); return; } if (!W.nodesOk) { ri(0); return; } *pa<NVec3>(3) = nv(W.nodes[size_t(nearNode({fa(0), fa(1), 0}))].p); ri(1); };
    t["GET_CLOSEST_VEHICLE_NODE_WITH_HEADING"] = [] { int n = nearNode({fa(0), fa(1), 0}); *pa<NVec3>(3) = nv(W.nodes[size_t(n)].p); *pa<float>(4) = W.nodes[size_t(n)].to.empty() ? 0 : dirHeading(W.nodes[size_t(W.nodes[size_t(n)].to[0])].p - W.nodes[size_t(n)].p); ri(1); };
    t["GET_VEHICLE_NODE_PROPERTIES"] = [] { *pa<int>(3) = 5; *pa<int>(4) = W.nodes[size_t(nearNode({fa(0), fa(1), 0}))].flags; if (W.alleys && !(*pa<int>(4) & (Road::Junction | Road::Highway)) && int(std::fabs(fa(0)) + std::fabs(fa(1))) % 60 < 9) *pa<int>(4) = Road::SwitchedOff; ri(1); };
    t["GET_HASH_OF_MAP_AREA_AT_COORDS"] = [] { ri(int(fa(0) < 700 ? joaat("city") : joaat("countryside"))); };
    t["GET_GROUND_Z_FOR_3D_COORD"] = [] { ri(0); if (S.on) { *pa<float>(3) = land(fa(0), fa(1)); ri(flatD({fa(0), fa(1), 0}, myPos()) < 300); return; } if (flatD({fa(0), fa(1), 0}, myPos()) < 300) { *pa<float>(3) = 0.4f; ri(1); } };
    t["CALCULATE_TRAVEL_DISTANCE_BETWEEN_POINTS"] = [] { rf(pathLen(centreLine({fa(0), fa(1), 0}, mine().heading, {fa(3), fa(4), 0}))); };
    t["TASK_VEHICLE_DRIVE_TO_COORD_LONGRANGE"] = [] { setTask("road", 0x21D33957, {fa(2), fa(3), fa(4)}, fa(5), ia(6), fa(7)); auto c = centreLine(mine().pos, mine().heading, W.task.to); W.task.path = lanes(c, W.aiLane); if (!c.empty() && flatD(c.back(), W.task.to) > 2 && flatD(c.back(), W.task.to) < 30) W.task.path.push_back(c.size() > 1 ? W.task.to + leftOf((c.back() - c[c.size() - 2]).flat().norm()) * 0 : W.task.to); };
    t["TASK_VEHICLE_DRIVE_TO_COORD"] = [] { setTask("coord", 0x93A5526E, {fa(2), fa(3), fa(4)}, fa(5), ia(8), fa(9)); W.task.path = {W.task.to}; };
    t["TASK_VEHICLE_GOTO_NAVMESH"] = [] { setTask("nav", 0xFBB43C4A, {fa(2), fa(3), fa(4)}, fa(5), ia(6), fa(7)); W.task.path = {W.task.to}; };
    t["TASK_VEHICLE_DRIVE_WANDER"] = [] { setTask("wander", 0xF09B15B3, {}, fa(2), ia(3), 0); W.task.path = lanes(centreLine(mine().pos, mine().heading, {kBlock * 4, kBlock * 4, 0})); };
    t["TASK_VEHICLE_TEMP_ACTION"] = [] { if (ia(2) > 32 || ia(2) == 16 || ia(2) == 18) W.err("dangerous temp action"); setTask("temp", 0x81B4D53A, {}, 5, 0, 0); W.task.action = ia(2); W.task.until = now() + ia(3); };
    t["TASK_BOAT_MISSION"] = [] { setTask("boat", 1, {fa(4), fa(5), fa(6)}, fa(8), ia(9), fa(10)); W.task.path = {W.task.to}; W.task.flags = 0; };
    t["CONTROL_LANDING_GEAR"] = [] { if (ia(1) != 0 && ia(1) != 1) W.err("odd landing gear state"); S.gear = ia(1) == 0 ? 0 : 4; };
    t["GET_LANDING_GEAR_STATE"] = [] { ri(S.gear); };
    t["SET_ENTITY_VELOCITY"] = [] { S.wantV = {fa(1), fa(2), fa(3)}; S.setV = true; if (std::isnan(fa(1) + fa(2) + fa(3))) W.err("NaN velocity"); if (S.wantV.len() > 115) W.err("absurd velocity"); if ((S.wantV - S.v).len() > 12 && S.obey) W.err("velocity jumps"); };
    t["SET_ENTITY_ANGULAR_VELOCITY"] = [] { S.wantW = {fa(1), fa(2), fa(3)}; S.setW = true; if (std::isnan(fa(1) + fa(2) + fa(3)) || S.wantW.len() > 2) W.err("bad turn rate"); };
    t["GET_ENTITY_MATRIX"] = [] { *pa<NVec3>(1) = nv(S.f); *pa<NVec3>(2) = nv(crossV(S.f, S.u)); *pa<NVec3>(3) = nv(S.u); *pa<NVec3>(4) = nv(mine().pos); };
    t["IS_VEHICLE_ON_ALL_WHEELS"] = [] { ri(S.ground && S.wheelsTold); };
    t["GET_APPROX_HEIGHT_FOR_AREA"] = [] { float best = 0; if (!S.heights) { rf(0); return; } for (int i = 0; i <= 4; ++i) for (int j = 0; j <= 4; ++j) best = std::fmax(best, land(lerpf(fa(0), fa(2), float(i) / 4), lerpf(fa(1), fa(3), float(j) / 4))); rf(best + 6); };
    t["TASK_PLANE_LAND"] = [] { setTask("planeland", 1, {fa(5), fa(6), fa(7)}, 30, 0, 0); };
    t["TASK_HELI_MISSION"] = [] { setTask(ia(7) == 19 ? "land" : "heli", 1, {fa(4), fa(5), fa(6)}, fa(8), 0, ia(7) == 19 ? 1.f : 20.f); W.task.path = {W.task.to}; if (ia(7) == 19 && fa(6) == 0) W.err("asked to land at an unknown height"); };
    t["TASK_PLANE_MISSION"] = [] { setTask("plane", 1, {fa(4), fa(5), fa(6)}, fa(8), 0, 0); W.task.path = {W.task.to}; if (fa(11) < 100) W.err("plane sent dangerously low"); };
    t["SET_DRIVE_TASK_CRUISE_SPEED"] = [] { if (W.task.status == 1) W.task.speed = fa(1); if (fa(1) < 0 || std::isnan(fa(1))) W.err("bad cruise speed"); };
    t["SET_DRIVE_TASK_DRIVING_STYLE"] = [] { W.task.flags = ia(1); };
    t["GET_SCRIPT_TASK_STATUS"] = [] { ri(Hash(W.args[1]) == W.task.hash ? W.task.status : 7); };
    t["BRING_VEHICLE_TO_HALT"] = [] { W.haltIn = fa(1); };
    t["STOP_BRINGING_VEHICLE_TO_HALT"] = [] { W.haltIn = -1; };
    t["CLEAR_PED_TASKS"] = [] { W.task = {}; };
    t["TASK_ENTER_VEHICLE"] = [] { W.cars[ia(1)].doorsAt = now() + 3000; W.task.kind = "enter"; };
    t["TASK_LEAVE_VEHICLE"] = [] { W.leave = ia(2); W.people[W.me].pos = mine().pos + Vec3{2, 0, 0}; W.people[W.me].veh = 0; };
    t["SET_VEHICLE_INDICATOR_LIGHTS"] = [] { if (ia(2)) { W.sig = ia(1) ? 1 : 2; ++W.signalled; } else if (W.sig == (ia(1) ? 1 : 2)) W.sig = 0; };
    t["START_VEHICLE_HORN"] = [] { ++W.horns; };
    t["SET_ENTITY_COORDS"] = [] { ++W.resets; mine().pos = {fa(1), fa(2), 0}; W.blocked = false; };
    t["SET_ENTITY_HEADING"] = [] { mine().heading = fa(1); };
    t["SET_VEHICLE_ON_GROUND_PROPERLY"] = [] { mine().upside = false; ri(1); };
    t["IS_ENTITY_UPSIDEDOWN"] = [] { ri(W.cars[ia(0)].upside); };
    t["GET_ENTITY_HEIGHT_ABOVE_GROUND"] = [] { rf(S.on ? mine().pos.z - land(mine().pos.x, mine().pos.y) : mine().pos.z); };
    t["DOES_ENTITY_EXIST"] = [] { ri(alive(ia(0))); };
    t["IS_ENTITY_DEAD"] = [] { ri(W.people.count(ia(0)) && W.people[ia(0)].hp <= 100); };
    t["GET_ENTITY_MODEL"] = [] { ri(int(W.cars.count(ia(0)) ? W.cars[ia(0)].model : 7)); };
    t["GET_ENTITY_COORDS"] = [] { rv(posOf(ia(0))); };
    t["GET_ENTITY_HEADING"] = [] { float h = W.cars.count(ia(0)) ? W.cars[ia(0)].heading : 0; rf(h < 0 ? h + 360 : h); };
    t["GET_ENTITY_VELOCITY"] = [] { int e = ia(0); if (S.on && e == W.veh) { rv(S.v); return; } if (!W.cars.count(e)) { rv(W.people[e].vel); return; } Car& c = W.cars[e]; rv(headingDir(c.heading) * c.v + Vec3{0, c.drift != 0 && c.v > 3 ? (c.drift > 0 ? 1.2f : -1.2f) : 0, 0}); };
    t["GET_MODEL_DIMENSIONS"] = [] { if (ia(0) == 103) { *pa<NVec3>(1) = nv({-5.5f, -3.7f, -1.65f}); *pa<NVec3>(2) = nv({5.5f, 4.f, 1.58f}); return; } if (ia(0) == 106) { *pa<NVec3>(1) = nv({-19.7f, -18.6f, -1.88f}); *pa<NVec3>(2) = nv({19.7f, 10.7f, 9.5f}); return; } float w = halfW(Hash(W.args[0])), l = halfL(Hash(W.args[0])); *pa<NVec3>(1) = nv({-w, -l, -0.6f}); *pa<NVec3>(2) = nv({w, l, 0.8f}); };
    auto nearList = [](bool cars) { auto* a = pa<int64_t>(1); int max = int(a[0]), n = 0; std::vector<std::pair<float, int>> v; if (cars) { for (auto& [id, c] : W.cars) v.push_back({flatD(c.pos, myPos()), id}); } else for (auto& [id, p] : W.people) if (id != W.me) v.push_back({flatD(posOf(id), myPos()), id}); std::sort(v.begin(), v.end()); for (auto& [d, id] : v) if (d < 200 && n < max) a[++n] = id; ri(n); };
    t["GET_PED_NEARBY_VEHICLES"] = [=] { nearList(true); };
    t["GET_PED_NEARBY_PEDS"] = [=] { nearList(false); };
    t["IS_PED_IN_ANY_VEHICLE"] = [] { ri(W.people.count(ia(0)) && W.people[ia(0)].veh); };
    t["GET_VEHICLE_PED_IS_IN"] = [] { ri(W.people[ia(0)].veh); };
    t["GET_PED_IN_VEHICLE_SEAT"] = [] { if (ia(0) != W.people[W.me].veh) W.err("seat query on another car can create a driver"); ri(W.me); };
    t["IS_VEHICLE_SEAT_FREE"] = [] { ri(ia(0) == W.veh ? !W.people[W.me].veh : !W.cars[ia(0)].driver); };
    t["GET_VEHICLE_NUMBER_OF_PASSENGERS"] = [] { int n = 0; for (auto& [id, p] : W.people) if (id != W.me && p.veh == W.veh) ++n; ri(n); };
    t["GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS"] = [] { ri(3); };
    t["GET_PLAYER_GROUP"] = [] { ri(3); };
    t["IS_PED_GROUP_MEMBER"] = [] { ri(W.people[ia(0)].group); };
    t["GET_PLAYERS_LAST_VEHICLE"] = [] { ri(W.last); };
    t["IS_VEHICLE_DRIVEABLE"] = [] { ri(1); };
    t["GET_VEHICLE_ESTIMATED_MAX_SPEED"] = [] { rf(isPlane(int(W.cars[ia(0)].model)) ? 77.f : 52.f); };
    t["IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS"] = [] { ri(W.cars[ia(0)].atLight); };
    t["GET_VEHICLE_HAS_LANDING_GEAR"] = [] { ri(1); };
    t["IS_THIS_MODEL_A_PLANE"] = [] { ri(isPlane(ia(0))); }; t["IS_THIS_MODEL_A_HELI"] = [] { ri(ia(0) == 102); }; t["IS_THIS_MODEL_A_BOAT"] = [] { ri(ia(0) == 101); };
    t["IS_THIS_MODEL_A_JETSKI"] = [] { ri(0); }; t["IS_THIS_MODEL_A_TRAIN"] = [] { ri(ia(0) == 104); };
    t["PLAYER_ID"] = [] { ri(0); }; t["PLAYER_PED_ID"] = [] { ri(W.me); }; t["IS_PLAYER_PLAYING"] = [] { ri(1); }; t["IS_PLAYER_CONTROL_ON"] = [] { ri(W.control); };
    for (const char* n : {"IS_PLAYER_SWITCH_IN_PROGRESS", "IS_PLAYER_BEING_ARRESTED", "IS_SCREEN_FADED_OUT", "GET_RANDOM_EVENT_FLAG", "SHOULD_USE_METRIC_MEASUREMENTS"}) t[n] = [] { ri(0); };
    t["IS_CUTSCENE_ACTIVE"] = [] { ri(W.cutscene); }; t["GET_MISSION_FLAG"] = [] { ri(W.mission); }; t["NETWORK_IS_GAME_IN_PROGRESS"] = [] { ri(W.online); };
    t["IS_PAUSE_MENU_ACTIVE"] = [] { ri(W.paused); }; t["UPDATE_ONSCREEN_KEYBOARD"] = [] { ri(-1); }; t["IS_USING_KEYBOARD_AND_MOUSE"] = [] { ri(W.keyboard); };
    t["GET_GAME_TIMER"] = [] { ri(now()); }; t["GET_FRAME_TIME"] = [] { rf(W.dt); };
    t["GET_CONTROL_NORMAL"] = [] { int c = ia(1); float v = W.axis.count(c) ? W.axis[c] : 0; if (c == C::MoveLR && W.axis.count(C::Steer)) v = W.axis[C::Steer]; if (W.shown.count(c)) v = std::fabs(W.shown[c]) > std::fabs(v) ? W.shown[c] : v; rf(v); };
    t["SET_CONTROL_VALUE_NEXT_FRAME"] = [] { W.inject[ia(1)] = fa(2); if (std::isnan(fa(2)) || std::fabs(fa(2)) > 1) W.err("control value out of range"); ri(1); };
    t["SET_VEHICLE_STEER_BIAS"] = [] { W.bias = fa(1); if (std::isnan(fa(1)) || std::fabs(fa(1)) > 1) W.err("steer bias out of range"); };
    t["IS_POINT_ON_ROAD"] = [] { Vec3 p{fa(0), fa(1), 0}; ri(W.nodesOk && offRoadBy(p) < 0); };
    t["GET_CLOSEST_ROAD"] = [] { ri(0); if (!W.nodesOk) return; auto& n = W.nodes[size_t(nearNode({fa(0), fa(1), 0}))]; if (n.to.empty()) return; *pa<NVec3>(5) = nv(n.p); *pa<NVec3>(6) = nv(W.nodes[size_t(n.to[0])].p); *pa<int>(7) = *pa<int>(8) = n.lanes; ri(1); };
    t["START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"] = [] { Vec3 a{fa(0), fa(1), fa(2)}, b{fa(3), fa(4), fa(5)}; W.rayN = {1, 0, 0}; if (std::isnan(a.x + b.x + a.z + b.z)) W.err("NaN in a ray");
        if (S.on) { W.rayHit = false; float len = (b - a).len(); for (float s = 0; s < len && !W.rayHit; s += 1) { Vec3 p = a + (b - a) * (s / len); if (p.z < land(p.x, p.y)) { W.rayHit = true; W.rayAt = p; W.rayN = {0, 0, 1}; } for (const Tree& t : S.trees) if (flatD(t.p, p) < t.r + 0.5f && p.z < t.top) { W.rayHit = true; W.rayAt = p; } for (auto& [id, o] : W.cars) if (id != W.veh && (o.pos - p).len() < 3) { W.rayHit = true; W.rayAt = p; } } ri(5); return; } W.rayHit = false; float best = 1e9f, len = flatD(a, b); Vec3 u = (b - a).flat().norm(); for (Vec3 p : W.posts) { Vec3 d = (p - a).flat(); float y = d.dot(u); if (y > 0 && y < len && std::fabs(d.dot(leftOf(u))) < 0.3f && y < best) { best = y; W.rayHit = true; W.rayAt = a + u * y; } } ri(5); };
    t["GET_SHAPE_TEST_RESULT"] = [] { *pa<int>(1) = W.rayHit; *pa<NVec3>(2) = nv(W.rayAt); *pa<NVec3>(3) = nv(W.rayN); *pa<int>(4) = 0; ri(2); };
    t["IS_CONTROL_PRESSED"] = [] { int c = ia(1); ri(W.down.count(c) || (c == C::ThrottleUp && W.down.count(C::Gas)) || (c == C::ThrottleDown && W.down.count(C::Brake)) || (W.shown.count(c) && std::fabs(W.shown[c]) > 0.5f)); }; t["IS_DISABLED_CONTROL_PRESSED"] = [] { ri(0); };
    t["IS_CONTROL_JUST_PRESSED"] = [] { ri(W.down.count(ia(1)) && !W.prev.count(ia(1))); }; t["IS_DISABLED_CONTROL_JUST_PRESSED"] = [] { ri(0); };
    return t;
}
namespace bridge {
void init(uint64_t h) { W.hash = h; W.args.clear(); }
void push(uint64_t v) { W.args.push_back(v); }
uint64_t* call() {
    static std::map<uint64_t, const NativeSig*> sig; if (sig.empty()) for (auto& n : kNatives) sig[n.hash] = &n;
    std::memset(W.ret, 0, sizeof W.ret);
    auto it = sig.find(W.hash);
    if (it == sig.end()) { W.err("unknown native"); return W.ret; }
    const NativeSig& s = *it->second; std::string name = s.name;
    if (W.args.size() != std::strlen(s.args)) W.err("wrong argument count: " + name);
    for (size_t i = 0; s.args[i]; ++i) if (s.args[i] == 'e' && name != "DOES_ENTITY_EXIST" && !(W.args[i] == 0 && name.find("_MISSION") != std::string::npos) && !alive(int(W.args[i]))) W.err("dead entity passed to " + name);
    ++W.calls[name];
    auto f = table().find(name); if (f == table().end()) W.err("not simulated: " + name); else f->second();
    return W.ret;
}
}

// ---- running scenarios
static int checks = 0, fails = 0;
static void check(bool ok, const std::string& what) { ++checks; if (!ok) { ++fails; std::printf("  FAIL  %s\n", what.c_str()); } }
static void step() { tick(); W.prev = W.down; if (!W.paused) { stepWorld(W.dt); if (W.people[W.me].veh == 0 && W.cars.count(W.last) && W.cars[W.last].doorsAt && now() > W.cars[W.last].doorsAt) { W.people[W.me].veh = W.last; W.cars[W.last].doorsAt = 0; W.task = {}; } } W.t += W.dt * 1000; W.texts.clear(); }
template <class F> static bool runUntil(float secs, F f) { for (int i = 0; i < int(secs / W.dt); ++i) { step(); if (f()) return true; } return false; }
static void run(float secs) { runUntil(secs, [] { return false; }); }
static void tapKey() { ui::key(cfg.key, true); run(0.1f); ui::key(cfg.key, false); run(0.1f); }
static std::string lastText; static bool sees(const std::string& s) { W.texts.clear(); tick(); bool r = false; for (auto& t : W.texts) if (t.find(s) != std::string::npos) r = true; W.t += 1; return r; }
static int blip(int sprite, int colour, Vec3 p, bool route, int ent = 0) { int b = W.nextBlip++; W.blips[b] = {sprite, colour, p, route, ent}; return b; }
static void waypoint(Vec3 p) { for (auto it = W.blips.begin(); it != W.blips.end();) it = it->second.sprite == 8 ? W.blips.erase(it) : std::next(it); blip(8, 84, {p.x, p.y, 0}, true); W.wp = true; }
static void fresh(Vec3 at, float heading) {
    auto nodes = W.nodes; auto errs = W.errors; auto calls = W.calls; double t = W.t; W = {}; W.nodes = nodes; W.errors = errs; W.calls = calls; W.t = t + 5000; S = {};
    W.cars[W.veh].pos = at; W.cars[W.veh].heading = heading; W.people[W.me].veh = W.veh;
    int key = cfg.key; cfg = {}; cfg.key = key; cfg.introDone = true; resetAll(); run(1.2f);
}
static void sky(Vec3 at, float heading, float speed, Hash model = 103) {   // start in the air
    fresh(at, heading); mine().model = model; S.on = true; S.f = headingDir(heading); S.v = S.f * speed; mine().v = speed; S.gear = 4; resetAll(); step();
}
static bool landed() { return !driver::on(); }
static Vec3 onStrip(int k, float s, float d = 0) { Vec3 u = (kFields[k].b - kFields[k].a).flat().norm(); return kFields[k].a + u * s + leftOf(u) * d; }
static void goodLanding(const std::string& n, int field, float len) {
    check(S.crash.empty(), n + ": in one piece (" + S.crash + ")"); check(S.touched && S.field == field, n + ": on the right runway");
    check(S.downVz > -2.6f && std::fabs(S.downD) < 2.5f && std::fabs(S.downRoll) < 5 && S.downPitch > -3, n + ": touches down gently on the line"); check(S.gearDown, n + ": wheels down");
    check(S.downS > -5 && S.stopS < len, n + ": stays on the runway");
}
static Vec3 lane(float x, float y, float heading) { return Vec3{x, y, 0} - leftOf(headingDir(heading)) * kLane; }
static int car(Vec3 p, float h, float v, std::vector<Vec3> path = {}, bool driver = true) { int id = W.nextId++; Car c; c.pos = p; c.heading = h; c.v = v; c.want = v; c.path = std::move(path); c.driver = driver; W.cars[id] = c; return id; }
static int person(Vec3 p, Vec3 vel) { int id = W.nextId++; W.people[id] = {p, vel, 200, 0, false}; return id; }
static bool idle() { return !driver::on() && !driver::waiting(); }
static void clean(const char* n) { check(W.crashes == 0, std::string(n) + ": no crash (" + W.crashNote + ")"); check(W.hitPeople == 0, std::string(n) + ": nobody hit"); }

static std::string part; static bool sec(const std::string& n) { if (part != n && part != "all") return false; std::printf("%s\n", n.c_str()); return true; }

int main(int argc, char** argv) {
    part = argc > 1 ? argv[1] : "all";
    if (part == "watch") {   // sim watch <case>: follow one trip second by second
        std::string c = argc > 2 ? argv[2] : ""; Config::path = "build/watch.ini"; buildRoads(); fresh(lane(0, c == "route" ? 30 : 10, 0), 0);
        if (c == "motorway") { fresh(lane(480, 0, -90), -90); cfg.speeding = 2; waypoint({1800, 260, 0}); } else if (c == "route") { W.routeOk = false; waypoint({360, 270, 0}); } else { car(lane(0, 80, 0), 0, 0, {}, false); waypoint({0, 330, 0}); }
        tapKey(); for (int i = 0; i < 90 && !idle(); ++i) { run(1); std::printf("%3d  %.0f,%.0f h%.0f v%.1f want %.1f task %s/%d flags %d halt %.1f shift %.1f  %s | %s\n", i, mine().pos.x, mine().pos.y, mine().heading, mine().v, W.task.speed, W.task.kind.c_str(), W.task.status, W.task.flags, W.haltIn, W.shift, driver::status().title.c_str(), driver::status().line.c_str()); }
        return 0;
    }
    if (part == "coverage") {   // everything the parts called between them
        std::set<std::string> seen; char b[128]; for (int i = 2; i < argc; ++i) if (FILE* f = std::fopen(argv[i], "r")) { while (std::fscanf(f, "%127s", b) == 1) seen.insert(b); std::fclose(f); }
        for (auto& n : kNatives) check(seen.count(n.name) != 0, std::string("never called: ") + n.name);
        std::printf("coverage: %d natives, %d never called\n", checks, fails); return fails != 0;
    }
    static std::string ini = "build/" + part + ".ini"; Config::path = ini; std::remove(ini.c_str()); cfg.load(); buildRoads(); W.t += 1;
    if (part == "all" || part == "accuracy")
    { Config c; c.speeding = 2; c.cutIn = true; c.key = 0x50; Config d; d.parse(c.serialize()); check(d.speeding == 2 && d.cutIn && !d.breakRules && d.key == 0x50, "settings survive saving"); d.parse("Speeding=99\nCutInLine=oops\n"); check(d.speeding == 3 && d.cutIn, "bad settings are contained"); Config z; check(!z.speeding && !z.cutIn && !z.breakRules, "every rule is on by default"); }

    if (sec("accuracy")) { float worst = 0;
    struct Trip { const char* n; Vec3 at; float h; Vec3 to; } trips[] = {{"across town", lane(0, 30, 0), 0, {480, 385, 0}}, {"same street", lane(0, 30, 0), 0, {0, 210, 0}}, {"round the block", lane(130, 0, -90), -90, {360, 290, 0}}, {"kerbside", lane(0, 30, 0), 0, {6, 330, 0}}, {"up the motorway", lane(480, 0, -90), -90, {1800, 260, 0}}};
    for (auto& t : trips) {
        fresh(t.at, t.h); waypoint(t.to); tapKey(); check(driver::on(), std::string(t.n) + ": starts");
        bool done = runUntil(500, idle); float off = flatD(mine().pos, t.to); worst = std::fmax(worst, off);
        std::printf("  %-16s %s, %.1f m from the mark, top over limit %.1f mph, hardest braking %.1f m/s2, %d reds run, signalled %d\n", t.n, done ? "arrived" : "NEVER ARRIVED", off, W.maxOver * 2.237f, W.maxDecel, W.redRuns, W.signalled);
        check(done && off < 9, std::string(t.n) + ": stops at the mark"); check(mine().v < 0.6f, std::string(t.n) + ": standing still"); check(W.overFor < 0.5f, std::string(t.n) + ": keeps to the limit"); check(W.redRuns == 0, std::string(t.n) + ": no red lights run"); check(W.haltIn < 0 && W.task.kind.empty() && W.sig == 0, std::string(t.n) + ": hands everything back"); clean(t.n);
    }

    }
    if (sec("missions")) {
    for (auto to : {Vec3{240, 262, 0}, Vec3{262, 300, 0}, Vec3{395, 180, 0}}) { fresh(lane(0, 30, 0), 0); W.mission = true; blip(1, 5, to, true); run(1); tapKey(); bool w = runUntil(300, [] { return driver::waiting(); }); float off = flatD(mine().pos, to); std::printf("  marker at %.0f,%.0f reached to %.1f m\n", to.x, to.y, off); check(w && off < 3, "drives right into the marker"); clean("marker"); }
    { fresh(lane(0, 30, 0), 0); W.mission = true; int a = blip(1, 5, {120, 180, 0}, true); run(1); tapKey(); runUntil(200, [] { return driver::waiting(); }); check(driver::waiting(), "waits between objectives"); W.blips.erase(a); W.cutscene = true; run(3); W.cutscene = false; blip(1, 5, {360, 300, 0}, true); check(runUntil(8, [] { return driver::on(); }), "carries on to the next objective"); check(runUntil(300, [] { return driver::waiting(); }) && flatD(mine().pos, {360, 300, 0}) < 3, "reaches the next objective"); W.mission = false; run(1); check(idle(), "stands down when the mission ends"); }
    { fresh(lane(0, 30, 0), 0); W.mission = true; blip(1, 5, {120, 180, 0}, true); run(1); tapKey(); runUntil(200, [] { return driver::waiting(); }); run(1); W.down = {C::Gas}; run(0.3f); check(idle(), "driving off yourself ends the wait"); W.down.clear(); W.blips.clear(); blip(1, 5, {360, 300, 0}, true); run(5); check(idle(), "and it stays off"); }
    { fresh(lane(0, 30, 0), 0); waypoint({0, 500, 0}); run(1); W.mission = true; run(1); blip(1, 5, {240, 180, 0}, true); run(1); tapKey(); check(driver::status().title == "Mission objective", "a leftover waypoint does not beat the mission"); driver::stop(nullptr, true); waypoint({0, 380, 0}); run(1); tapKey(); check(driver::status().title == "Waypoint", "a waypoint set during the mission does"); }
    { fresh(lane(0, 30, 0), 0); W.mission = true; int v = car(lane(0, 160, 0), 0, 9, lanes(centreLine(lane(0, 160, 0), 0, {480, 480, 0}))); blip(1, 3, {}, true, v); run(1); tapKey(); float far = 0; run(15); for (int i = 0; i < 1500 && W.cars.count(v); ++i) { step(); if (W.cars.count(v)) far = std::fmax(far, flatD(mine().pos, W.cars[v].pos)); } std::printf("  followed a moving car, never more than %.0f m behind\n", far); check(far < 220, "keeps up with a moving objective"); clean("following"); }

    }
    if (sec("traffic")) {
    { fresh(lane(0, 10, 0), 0); car(lane(0, 95, 0), 0, 0, {}, true); W.cars[50].atLight = true; waypoint({0, 330, 0}); tapKey(); run(14); float gap = W.cars[50].pos.y - mine().pos.y - 4.6f; std::printf("  stopped %.1f m behind a standing car\n", gap); check(mine().v < 0.1f && gap > 1.5f && gap < 6, "stops behind a standing car"); run(25); check(mine().v < 0.1f, "keeps its place in the queue"); check(W.maxDecel < 5, "stops smoothly"); clean("queue"); }
    { fresh(lane(0, 10, 0), 0); car(lane(0, 60, 0), 0, 6, lanes(centreLine(lane(0, 60, 0), 0, {0, 600, 0}))); waypoint({0, 560, 0}); tapKey(); run(40); std::printf("  closest to a slow car: %.1f m\n", W.minGap); check(W.minGap > 2, "keeps its distance"); clean("slow car"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(5); car(mine().pos + Vec3{0, 21, 0}, 0, 0); W.cars[50].atLight = true; run(6); std::printf("  car dropped 16 m ahead at speed: stopped with %.1f m left\n", W.minGap); check(W.minGap > 0.2f && mine().v < 0.1f, "emergency stop"); clean("emergency"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); person({12, 62, 0}, {-1.4f, 0, 0}); tapKey(); check(runUntil(100, idle), "drives on after someone crosses"); clean("crossing"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); int p = person({3, 70, 0}, {}); tapKey(); run(11); check(mine().v < 0.1f, "waits for someone standing in the road"); run(8); check(W.horns > 0 && !W.hitPeople && mine().pos.y < 67.2f, "sounds the horn, but never touches them"); W.people[p].pos = {40, 70, 0}; check(runUntil(60, idle), "and drives on when they leave"); clean("standing person"); }
    { fresh(lane(0, 10, 0), 0); car(lane(0, 80, 0), 0, 0, {}, false); waypoint({0, 330, 0}); tapKey(); bool tried = runUntil(30, [] { return (W.task.flags & Drive::ChangeLanes) != 0; }); check(tried && W.stops == 0, "goes round an abandoned car without stopping"); check(runUntil(90, idle) && W.cars.count(50), "and finishes the trip"); clean("abandoned"); check(W.sig == 0, "signals off afterwards"); }

    }
    if (sec("rules")) {
    auto timeTrip = [&](int sp, bool cut, bool brk) { fresh(lane(0, 30, 0), 0); cfg.speeding = sp; cfg.cutIn = cut; cfg.breakRules = brk; waypoint({480, 385, 0}); tapKey(); double t0 = W.t; bool ok = runUntil(500, idle); check(ok && flatD(mine().pos, {480, 385, 0}) < 9, "still arrives with rules relaxed"); return float(W.t - t0) / 1000; };
    { fresh(lane(480, 0, -90), -90); cfg.speeding = 2; waypoint({1800, 260, 0}); tapKey(); check(runUntil(300, idle), "speeding on the motorway arrives"); std::printf("  motorway, set to 25 mph over: reached %.0f mph over\n", W.maxOver * 2.237f); check(W.maxOver > 9 && W.maxOver < 12, "speeding goes over, by the amount chosen"); }
    { float a = timeTrip(0, false, false); int r0 = W.redRuns; float o0 = W.maxOver, b = timeTrip(2, false, false); int r1 = W.redRuns; float o1 = W.maxOver, c = timeTrip(3, true, true); int r2 = W.redRuns; float o2 = W.maxOver; for (int k = 0; k < 5 && !r2; ++k) { W.t += 5000; timeTrip(3, true, true); r2 = W.redRuns; } std::printf("  by the book %.0f s (%d reds, %.0f mph over), speeding %.0f s (%d reds, %.0f mph over), no rules %.0f s (%d reds, %.0f mph over)\n", a, r0, o0 * 2.237f, b, r1, o1 * 2.237f, c, r2, o2 * 2.237f); check(o0 < 0.7f && o1 > 0.7f, "only speeding goes over the limit"); check(r1 == 0, "speeding alone still stops for red"); check(c < a, "breaking the rules is quicker"); check(r2 > 0, "breaking the rules ignores red"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); int f = W.task.flags; check((f & Drive::StopAtLights) && (f & Drive::StopForCars) && (f & Drive::StopForPeople) && !(f & (Drive::WrongWay | Drive::Swerve | Drive::AroundPeople)), "default driving flags obey the rules"); cfg.cutIn = cfg.breakRules = true; run(0.3f); f = W.task.flags; check((f & Drive::Swerve) && (f & Drive::WrongWay) && !(f & Drive::StopAtLights) && (f & Drive::StopForPeople), "switches change the driving at once, never for people"); }

    }
    auto street = [&](bool busy) {   // a long street with everything beside the road and nothing in it
        fresh(lane(0, 10, 0), 0); W.allGreen = true;
        if (busy) {
            W.alleys = true;
            for (int i = 0; i < 34; ++i) { float y = 25 + 16.f * float(i); if (std::fmod(y + 12, kBlock) < 24) continue; car({6.3f, y, 0}, 0, 0, {}, false); car({-6.3f, y + 7, 0}, 180, 0, {}, false); }
            for (int i = 0; i < 24; ++i) { int p = person({i % 2 ? 8.4f : -8.4f, 30 + 22.f * float(i), 0}, {0, i % 3 ? 1.2f : -1.2f, 0}); W.people[p].sway = 1.1f; }
            for (int i = 0; i < 6; ++i) { Vec3 at = lane(0, 180 + 60.f * float(i), 180); car(at, 180, 11, lanes(centreLine(at, 180, {0, 0, 0}))); }
        }
        waypoint({0, 590, 0}); tapKey(); double t0 = W.t; bool ok = runUntil(200, idle);
        check(ok && flatD(mine().pos, {0, 590, 0}) < 9, "gets to the end of the street");
        return float(W.t - t0) / 1000;
    };
    if (sec("calm")) {
        float windy[2]; for (int busy = 0; busy < 2; ++busy) {
            fresh({5, -1503.2f, 0}, -60); Vec3 to{}; std::vector<Vec3> mid; for (auto& n : W.nodes) if (n.p.y < -1200) { mid.push_back(n.p); to = n.p; }
            W.showStops = true; if (busy) for (size_t i = 2; i + 1 < mid.size(); ++i) { Vec3 u = (mid[i + 1] - mid[i]).flat().norm(); float h = dirHeading(u); Vec3 half = (mid[i] + mid[i + 1]) * 0.5f; car(half - leftOf(u) * 6.7f, h, 0, {}, false); car(half + leftOf(u) * 6.7f, h + 180, 0, {}, false); int p = person(mid[i] - leftOf(u) * 8.6f, {}); W.people[p].sway = 1.0f; if (i % 8 == 7) { std::vector<Vec3> back; for (size_t k = i; k-- > 0;) back.push_back(mid[k] + leftOf((mid[k + 1] - mid[k]).flat().norm()) * 3.2f); car(mid[i] + leftOf(u) * 3.2f, h + 180, 10, back); } }
            waypoint(to); tapKey(); double t0 = W.t; bool ok = runUntil(300, idle); windy[busy] = float(W.t - t0) / 1000; check(ok && flatD(mine().pos, to) < 9, "gets to the end of the winding road"); if (busy) { std::printf("  winding road %.0f s empty, %.0f s busy, %d stops, hardest braking %.1f m/s2\n", windy[0], windy[1], W.stops, W.maxDecel); check(!W.stops, "bends with parked cars don't make it stop"); check(windy[1] < windy[0] * 1.08f, "or slow it down"); clean("winding road"); } }
        float quiet = street(false), busy = street(true); std::printf("  empty street %.0f s, with parked cars, people on the pavement and oncoming traffic %.0f s and %d stops, hardest braking %.1f m/s2\n", quiet, busy, W.stops, W.maxDecel);
        check(W.stops == 0, "nothing beside the road makes it stop"); check(busy < quiet * 1.06f, "or slows it down"); clean("street");
        fresh(lane(480, 0, -90), -90); W.showStops = true; waypoint({1800, 260, 0}); tapKey(); check(runUntil(300, idle), "motorway arrives"); check(W.stops == 0, "no stops in the motorway bend");
        fresh(lane(0, 10, 0), 0); W.allGreen = true; waypoint({240, 330, 0}); tapKey(); double t0 = W.t; float slow = 1e9f; run(6); runUntil(100, [&] { slow = std::fmin(slow, mine().v); return !driver::on() || flatD(mine().pos, {240, 330, 0}) < 70; }); std::printf("  two turns and 560 m in %.0f s, slowest %.0f mph\n", float(W.t - t0) / 1000, slow * 2.237f); check(slow > 4.5f, "rolls through corners"); clean("corners");
    }
    auto ave = [](float x, float d) { return Vec3{x, kAveY + d, 0}; };
    auto drive = [&](float x, float d, float v, Hash m = 100) { int id = car(ave(x, d), d < 0 ? -90.f : 90.f, v, {ave(d < 0 ? 3000.f : -900.f, d)}); W.cars[id].model = m; return id; };
    auto begin = [&](int sp, bool cut, bool brk) { fresh(ave(20, -2.7f), -90); W.aiLane = 2.7f; cfg.speeding = sp; cfg.cutIn = cut; cfg.breakRules = brk; };
    auto finish = [&](float x = 1650) { waypoint(ave(x, 0)); tapKey(); double t0 = W.t; bool ok = runUntil(400, idle); if (!ok || flatD(mine().pos, ave(x, 0)) > 14) { std::printf("  ended %.0f m short: %s\n", flatD(mine().pos, ave(x, 0)), driver::status().line.c_str()); return -1.f; } return float(W.t - t0) / 1000; };
    auto clip = [&] { drive(62, -2.7f, 9); drive(66, -8.1f, 8.5f); drive(100, -8.1f, 8, 105); drive(108, -2.7f, 9); drive(150, -2.7f, 9, 105); drive(158, -8.1f, 9.5f); drive(205, -8.1f, 9); drive(214, -2.7f, 9.5f); for (int i = 0; i < 8; ++i) drive(200 + 70.f * float(i), i % 2 ? 2.7f : 8.1f, 11); };
    if (sec("cut")) {
        begin(0, false, false); clip(); float book = finish(); int bp = W.passes; begin(3, true, true); clip(); float rush = finish(); std::printf("  your clip: by the book %.0f s and %d cars passed, rush %.0f s, %d passed, took the wheel %d times, closest %.1f m\n", book, bp, rush, W.passes, W.hands, W.minGap);
        check(rush > 0 && rush < book * 0.62f, "rush is far quicker through traffic"); check(W.passes >= 8, "gets past everyone"); check(W.hands > 0, "takes the wheel to do it"); clean("clip");
        begin(0, true, false); clip(); float left = -99; waypoint(ave(1650, 0)); tapKey(); double t0 = W.t; bool ok = runUntil(300, [&] { if (weave::on()) left = std::fmax(left, mine().pos.y - kAveY); return idle(); }); std::printf("  cutting in only: %.0f s, %d passed, %d reds, furthest left %.1f m from the middle\n", float(W.t - t0) / 1000, W.passes, W.redRuns, left); check(ok && W.passes >= 4, "cuts in without the other settings"); check(left < 0.2f && W.redRuns == 0 && W.overFor < 0.5f, "and still keeps to its side, the lights and the limit"); clean("cutting in only");
        struct { const char* n; int works; float sign, gain; bool pedals; bool byHand; } cars[] = {{"heavy steering", 3, 1, 0.45f, true, true}, {"twitchy steering", 3, 1, 2.2f, true, true}, {"steering reversed", 1, -1, 1, true, true}, {"only the stick works", 2, 1, 1, true, true}, {"no steering at all", 0, 1, 1, true, false}, {"no pedals", 3, 1, 1, false, false}};
        for (auto& c : cars) { begin(3, true, true); W.steerWorks = c.works; W.steerSign = c.sign; W.steerGain = c.gain; W.pedalsWork = c.pedals; clip(); float t = finish(); std::printf("  %-22s %.0f s, %d passed, %s\n", c.n, t, W.passes, weave::usable() ? "by hand" : "left to the game's driver"); check(t > 0, std::string(c.n) + ": still arrives"); check(weave::usable() == c.byHand, std::string(c.n) + ": noticed"); if (c.byHand) check(W.passes >= 6, std::string(c.n) + ": still cuts through"); clean(c.n); }
        begin(3, true, true); clip(); W.posts = {ave(75, -5.4f), ave(180, -5.4f), ave(320, -2.7f), ave(420, -8.f), ave(700, -5)}; float t = finish(); std::printf("  posts in the road: %.0f s\n", t); check(t > 0, "gets round posts"); clean("posts");
        for (int k = 0; k < 4; ++k) { begin(3, true, true); clip(); waypoint(ave(1650, 0)); tapKey(); check(runUntil(40, [] { return weave::on(); }), "at the wheel"); run(0.4f); check(driver::on(), "its own pedals do not count as yours"); if (k == 3) W.axis[C::Steer] = 0.8f; else W.down = {k == 0 ? C::Gas : k == 1 ? C::Brake : C::Handbrake}; double at = W.t; bool off = runUntil(1, idle); check(off && W.t - at < 200 && W.bias == 0 && W.inject.empty(), "you can take the wheel back at any time"); W.down.clear(); }
        begin(3, true, true); clip(); for (int i = 0; i < 6; ++i) person(ave(300 + 190.f * float(i), -26), {0, 1.4f, 0}); float w = finish(); check(w > 0, "arrives with people crossing"); clean("people crossing");
        begin(3, true, true); clip(); W.routeOk = false; w = finish(); std::printf("  without a GPS route: %.0f s, %d passed\n", w, W.passes); check(w > 0 && W.passes >= 4, "cuts through without a GPS route"); clean("no route");
    }
    for (int q = 1; q <= 4; ++q) if (sec("dense" + std::to_string(q))) {   // random heavy traffic on the avenue
        Rng g; g.s = 4100u + 37u * uint32_t(q); int n = 0, bad = 0, hit = 0, folk = 0, passed = 0; float fast = 0, slow = 0; std::string note;
        for (int k = 0; k < 8; ++k) for (int mode = 0; mode < 2; ++mode) {
            uint32_t seed = g.s; begin(mode ? 3 : 0, mode, mode);
            for (float x = 50; x < 1700; x += g.range(9, 34)) { float d = g.chance(0.5f) ? -2.7f : -8.1f; int id = drive(x, d, g.range(6, 12), g.chance(0.12f) ? 105 : 100); if (W.cars[id].model == 105) x += 8; if (g.chance(0.18f)) W.cars[id].drift = d < -5 ? 5.4f : -5.4f; }
            for (float x = 100; x < 2400; x += g.range(14, 60)) drive(x, g.chance(0.5f) ? 2.7f : 8.1f, g.range(9, 14));
            for (int i = 0; i < 5; ++i) person(ave(g.range(150, 1600), -g.range(13, 40)), {0, 1.3f, 0});
            for (int c = 1; c <= 3; ++c) for (int i = 0; i < 3; ++i) { Vec3 at{450.f * float(c) - 3.2f, kAveY + 40 + 22.f * float(i), 0}; car(at, 180, 9, {{at.x, kAveY - 400, 0}}); }
            float t = finish(1300); if (t < 0) ++bad;
            if (mode) { ++n; fast += t; hit += W.crashes > 0; folk += W.hitPeople > 0; passed += W.passes; if (W.crashes && note.empty()) note = W.crashNote; } else { slow += t; if (k < 7) { (void)seed; } }
        }
        std::printf("  %d rush trips: %.0f s against %.0f s by the book, %.0f cars passed each, %d with a crash, %d with a person hit, %d not finished\n", n, fast / float(n), slow / float(n), float(passed) / float(n), hit, folk, bad); if (!note.empty()) std::printf("  first crash: %s\n", note.c_str());
        check(!bad, "every trip arrives"); check(!folk, "nobody hit"); check(hit == 0, "no crashes"); check(fast < slow * 0.75f, "much quicker than waiting"); check(passed > 6 * n, "passes plenty of cars");
    }
    if (sec("control")) {
    for (int c : {C::Gas, C::Brake, C::Handbrake}) { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(3); W.down = {c}; double t0 = W.t; bool ok = runUntil(1, idle); check(ok && W.t - t0 < 200 && W.task.kind.empty(), "touching a pedal takes over at once"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); W.down = {C::Gas}; tapKey(); run(1); check(driver::on(), "holding the pedal while starting does not cancel"); W.down.clear(); run(0.3f); W.axis[C::Steer] = 0.9f; run(0.2f); check(idle(), "steering takes over"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(4); tapKey(); check(idle(), "the key also stops it"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(4); W.down = {C::Exit}; run(0.1f); check(idle() && W.leave == 4160, "bails out when you press exit at speed"); W.down.clear(); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(3); W.wp = false; W.blips.clear(); run(1); check(idle(), "removing the waypoint stops it"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(3); waypoint({360, 250, 0}); check(runUntil(300, idle) && flatD(mine().pos, {360, 250, 0}) < 9, "moving the waypoint changes the trip"); }
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); runUntil(100, [] { return flatD(mine().pos, {0, 330, 0}) < 60; }); W.wp = false; W.blips.clear(); check(runUntil(60, idle) && flatD(mine().pos, {0, 330, 0}) < 9, "still finishes when the game clears a waypoint early"); }
    { fresh(lane(0, 10, 0), 0); W.people[W.me].veh = 0; W.people[W.me].pos = {10, 10, 0}; waypoint({0, 330, 0}); run(0.5f); tapKey(); check(runUntil(8, [] { return W.people[W.me].veh && driver::on(); }), "walks to the car and gets in"); check(runUntil(60, idle), "and drives"); }
    { fresh(lane(0, 10, 0), 0); W.online = true; waypoint({0, 330, 0}); tapKey(); check(!driver::on(), "never runs online"); }
    { fresh(lane(0, 10, 0), 0); int p = person({5, 5, 0}, {}); W.people[p].group = true; waypoint({0, 330, 0}); tapKey(); run(4); check(mine().v < 0.1f, "waits for the crew"); W.people[p].veh = W.veh; run(4); check(mine().v > 2, "leaves once they are in"); }

    }
    if (sec("trouble")) {
    { fresh(lane(0, 10, 0), 0); waypoint({0, 330, 0}); tapKey(); run(2); W.blocked = true; check(runUntil(60, [] { return W.resets > 0; }), "puts a wedged car back on the road"); check(runUntil(90, idle) && flatD(mine().pos, {0, 330, 0}) < 9, "and carries on"); }
    { fresh(lane(0, 10, 0), 0); cfg.unstick = false; waypoint({0, 330, 0}); tapKey(); run(2); W.blocked = true; check(runUntil(60, idle) && !W.resets, "gives up instead when that is switched off"); }
    for (int k = 0; k < 5; ++k) { fresh(lane(0, 30, 0), 0); if (k == 4) W.hop = false; if (k == 0) W.routeOk = false; if (k == 1) W.gpsSlotShift = 1; if (k == 2) W.nodesOk = false; if (k == 3) W.dt = 1.f / 144; const char* n[] = {"without a GPS route", "with GPS routes numbered differently", "without road data", "at 144 fps", "with the route starting on the road"}; waypoint({360, 270, 0}); tapKey(); bool ok = runUntil(400, idle); std::printf("  %s: %.1f m from the mark\n", n[k], flatD(mine().pos, {360, 270, 0})); check(ok && flatD(mine().pos, {360, 270, 0}) < 9, std::string("works ") + n[k]); check(W.redRuns == 0 && W.overFor < 0.5f, std::string("obeys the rules ") + n[k]); }
    { fresh(lane(0, 30, 0), 0); waypoint({280, 300, 0}); tapKey(); bool ok = runUntil(300, idle); std::printf("  off the road: %.1f m from the mark\n", flatD(mine().pos, {280, 300, 0})); check(ok && flatD(mine().pos, {280, 300, 0}) < 5, "leaves the road for an off-road waypoint"); }

    }
    if (sec("craft")) {
    { fresh({0, -900, 0}, 0); mine().model = 101; W.wp = true; waypoint({200, -500, 0}); tapKey(); check(runUntil(200, idle) && flatD(mine().pos, {200, -500, 0}) < 25, "boat arrives"); }
    { fresh({0, -900, 30}, 0); mine().model = 102; waypoint({200, 100, 0}); tapKey(); check(runUntil(200, [] { return W.task.kind == "land"; }), "helicopter goes in to land"); check(runUntil(60, [] { mine().pos.z = 1.2f; return idle(); }), "helicopter lands"); }
    { fresh({0, 0, 0}, 0); mine().model = 104; waypoint({200, 100, 0}); tapKey(); check(idle(), "trains are left alone"); }

    }
    if (sec("plane")) {
    struct { const char* n; Vec3 at; float h, v; Vec3 to; int field; float len; Hash model; } L[] = {
        {"McKenzie from the lake", {200, 3900, 160}, -60, 55, {2137, 4780, 0}, 0, 155, 103}, {"McKenzie from the wrong side", {3000, 4900, 260}, 90, 60, {2137, 4780, 0}, 0, 155, 103},
        {"McKenzie from high up", {1700, 4500, 900}, -60, 70, {2100, 4770, 0}, 0, 155, 103}, {"McKenzie from low and close", {1500, 4400, 75}, 140, 45, {2137, 4780, 0}, 0, 155, 103},
        {"Sandy Shores", {-500, 1200, 500}, 0, 60, {1700, 3260, 0}, 1, 580, 103}, {"the airport", {500, -500, 500}, 120, 70, {-1000, -2900, 0}, 2, 890, 103},
        {"a big plane goes to a long runway", {0, 4000, 400}, -90, 70, {2137, 4780, 0}, 1, 580, 106}, {"a waypoint in the hills", {0, 3000, 500}, 0, 60, {2600, 5400, 0}, 0, 155, 103}};
    for (auto& l : L) {
        sky(l.at, l.h, l.v, l.model); waypoint(l.to); double t0 = W.t; tapKey(); check(driver::on(), std::string(l.n) + ": starts"); bool ok = runUntil(600, landed);
        std::printf("  %-34s %3.0f s, down %3.0f m in at %2.0f mph, %.1f m/s, %.1f m off the line, stopped at %3.0f m, lowest %2.0f m, bank %2.0f\n", l.n, (W.t - t0) / 1000, S.downS, S.downV * 2.237f, S.downVz, S.downD, S.stopS, S.minClear, S.maxBank);
        check(ok, std::string(l.n) + ": lands"); goodLanding(l.n, l.field, l.len); check(S.minClear > 15, std::string(l.n) + ": keeps clear of the ground"); check(S.maxBank < 48, std::string(l.n) + ": no stunts"); }
    { sky({200, 3900, 200}, -60, 55); waypoint({2093, 4769.5f, 0}); tapKey(); bool ok = runUntil(300, landed); std::printf("  taxis to %.1f m from a waypoint by the runway\n", flatD(mine().pos, {2093, 4769.5f, 0})); check(ok && flatD(mine().pos, {2093, 4769.5f, 0}) < 4 && S.crash.empty(), "taxis to a waypoint beside the runway"); }
    { sky({200, 3900, 200}, -60, 55); for (float d = -24; d < -6; d += 3) S.trees.push_back({onStrip(0, 190, d), 1, 46}); waypoint({2137, 4780, 0}); tapKey(); bool ok = runUntil(300, landed); check(ok && S.crash.empty() && mine().v < 0.7f && sOf(kFields[0], mine().pos) < 180, "hands over when the way to the hangar is blocked"); }
    { sky({200, 3900, 200}, -60, 55); S.trees.push_back({onStrip(0, -170, 0), 4, 40.2f + 20}); waypoint({2137, 4780, 0}); tapKey(); bool ok = runUntil(500, landed); std::printf("  tree on the approach: %.0f m in\n", S.downS); check(ok, "tree on the approach: lands"); goodLanding("tree on the approach", 0, 155); }
    { sky({200, 3900, 200}, -60, 55); int p = car(onStrip(0, 140), 0, 0); W.cars[p].pos.z = 40.2f; waypoint({2137, 4780, 0}); tapKey(); bool ok = runUntil(500, landed); std::printf("  plane parked at the far end: stopped at %.0f m\n", S.stopS); check(ok && S.stopS < 131, "stops short of a parked plane"); goodLanding("parked plane", 0, 155); }
    { sky({200, 3900, 200}, -60, 55); int p = car(onStrip(0, 40), 0, 0); W.cars[p].pos.z = 40.2f; waypoint({2137, 4780, 0}); tapKey(); check(!runUntil(100, [] { return S.touched; }) && driver::on(), "goes round while the runway is blocked"); W.cars.erase(p); bool ok = runUntil(300, landed); check(ok, "lands once it is clear"); goodLanding("after waiting", 0, 155); }
    { sky({200, 3900, 200}, -60, 55); int p = car(onStrip(0, 40), 0, 0); W.cars[p].pos.z = 40.2f; waypoint({2137, 4780, 0}); tapKey(); check(runUntil(900, idle) && !S.touched && mine().pos.z > 80, "gives the plane back up high if it never clears"); }
    for (int k = 0; k < 5; ++k) { const char* n[] = {"at 25 fps", "at 144 fps", "in a gale", "with a sluggish plane", "without wheel contact reports"}; sky({200, 3900, 200}, 100, 55); if (k == 0) W.dt = 1.f / 25; if (k == 1) W.dt = 1.f / 144; if (k == 2) S.wind = 4; if (k == 3) S.follow = 0.35f; if (k == 4) S.wheelsTold = false; waypoint({2137, 4780, 0}); tapKey(); bool ok = runUntil(400, landed); std::printf("  %-30s down %3.0f m in, %.1f m/s, %.1f m off, stopped at %3.0f m\n", n[k], S.downS, S.downVz, S.downD, S.stopS); check(ok, std::string(n[k]) + ": lands"); goodLanding(n[k], 0, 155); }
    { sky({200, 3900, 200}, -60, 55); S.obey = false; waypoint({2137, 4780, 0}); tapKey(); check(runUntil(20, [] { return W.task.kind == "planeland"; }) && flatD(W.task.to, {2073, 4770.8f, 0}) < 1 && S.gear == 0, "falls back on the game's pilot if the plane won't be guided"); W.down = {C::YawL}; run(0.3f); check(idle(), "and still gives it back"); }
    for (int k = 0; k < 4; ++k) { Vec3 a[] = {{1800, 1700, 420}, {-1700, 3600, 420}, {1500, 6600, 1000}, {2700, 2300, 420}}; sky(a[k], k == 2 ? 180.f : 20.f, 55); S.heights = false; waypoint({2137, 4780, 0}); tapKey(); bool ok = runUntil(500, landed); std::printf("  without height data %d: lowest %.0f m\n", k + 1, S.minClear); check(ok && S.crash.empty() && S.minClear > 5 && S.field == 0, "sees hills even without height data"); }
    { sky({200, 3900, 200}, -60, 55); S.obey = false; W.mission = true; blip(1, 5, {-2900, 3300, 0}, true); run(1.3f); tapKey(); check(runUntil(20, [] { return W.task.kind == "plane"; }), "the game's pilot also flies to mission markers"); }
    for (int k = 0; k < 6; ++k) { sky({200, 3900, 200}, -60, 55); waypoint({2137, 4780, 0}); tapKey(); run(5 + 7.f * float(k)); check(driver::on(), "still flying"); W.down = {C::ThrottleUp}; run(0.3f); W.down.clear(); check(idle() && !S.setV, "throttle takes the plane back"); }
    { sky(onStrip(0, 60) + Vec3{0, 0, 1.65f}, 295, 0); S.gear = 0; waypoint({-1000, -2900, 0}); tapKey(); check(idle(), "a parked plane is left alone when the trip is too far"); }
    { sky({200, 3900, 200}, -60, 55); waypoint({2137, 4780, 0}); tapKey(); run(4); waypoint({1700, 3260, 0}); bool ok = runUntil(400, landed); check(ok && S.field == 1 && S.crash.empty(), "moving the waypoint changes the airfield"); }
    }
    if (sec("trevor")) {   // the smuggling flight: follow a plane, pass low over the drop, land, taxi to the hangar
      sky({1500, 3300, 120}, 100, 50); W.mission = true; int ron = car({1300, 3340, 130}, 100, 52); W.cars[ron].pos.z = 130; int b = blip(1, 3, {}, false, ron); run(1.3f); tapKey(); for (auto& t : W.texts) std::printf("  text: %s\n", t.c_str()); std::printf("  start: %s | %s, %.0f m up, %.0f m/s\n", driver::status().title.c_str(), driver::status().line.c_str(), mine().pos.z - land(mine().pos.x, mine().pos.y), S.v.len()); check(driver::on(), "follows the other plane"); float far = 0, low = 1e9f, high = 0; run(12);
      runUntil(45, [&] { far = std::fmax(far, flatD(mine().pos, W.cars[ron].pos)); low = std::fmin(low, mine().pos.z - land(mine().pos.x, mine().pos.y)); high = std::fmax(high, mine().pos.z - land(mine().pos.x, mine().pos.y)); return false; });
      std::printf("  following: never more than %.0f m behind, %.0f to %.0f m up\n", far, low, high); check(far < 260 && low > 18 && S.crash.empty(), "stays with it");
      W.blips.erase(b); W.cars.erase(ron); S.mark = {-2900, 3300, 0}; S.passed = 1e9f; b = blip(1, 5, S.mark, true); bool over = runUntil(200, [] { return S.passed < 25; }); float up = mine().pos.z - land(mine().pos.x, mine().pos.y); std::printf("  over the drop: %.0f m to the side, %.0f m up, driving %d\n", S.passed, up, driver::on()); check(over && up < 90 && S.crash.empty(), "passes low over the drop"); run(60); check(driver::on() && !S.touched && S.crash.empty(), "keeps circling until the mission moves on");
      W.blips.erase(b); b = blip(1, 5, {2110, 4775, 41}, true); bool ok = runUntil(400, [] { return S.touched && mine().v < 0.6f && !driver::on(); }); std::printf("  home: down %.0f m in, stopped at %.0f m, %.1f m from the marker\n", S.downS, S.stopS, flatD(mine().pos, {2110, 4775, 0})); check(ok, "flies home and lands"); goodLanding("home", 0, 190);
      W.blips.erase(b); b = blip(1, 5, {2125, 4762, 41}, true); ok = runUntil(60, [] { return flatD(mine().pos, {2125, 4762, 0}) < 4 && mine().v < 0.6f; }); check(ok && S.crash.empty(), "then taxis to the hangar"); }
    for (int q = 1; q <= 4; ++q) if (sec("land" + std::to_string(q))) { Rng r; r.s = 991u * uint32_t(q) + 3; int good = 0, all = 0; float low = 1e9f, hard = 0, wide = 0, longest = 0; std::map<std::string, int> bad;
      for (int k = 0; k < 30; ++k) { int f = r.upto(3); Vec3 at = kFields[f].a + Vec3{r.range(-3500, 3500), r.range(-3500, 3500), 0}; at.z = land(at.x, at.y) + r.range(30, 700); float h = r.range(-180, 180); bool wall = false; for (float t = 0; t < 8; t += 0.5f) { Vec3 p = at + headingDir(h) * (55 * t); if (land(p.x, p.y) + 25 > at.z + 6 * t) wall = true; } if (wall) { --k; continue; }
        sky(at, h, r.range(35, 75)); S.wind = r.range(0.3f, 2); waypoint(onStrip(f, r.range(0, 400), r.range(-200, 200))); double t0 = W.t; tapKey(); bool ok = runUntil(700, landed); ++all; float len = f == 0 ? 160.f : f == 1 ? 600.f : 890.f;
        std::string why = !ok ? "never landed" : !S.crash.empty() ? S.crash : S.field != f ? "wrong runway" : S.downS < -5 || S.stopS > len + 230 ? "missed the runway" : S.downVz < -2.6f ? "heavy landing" : !S.gearDown ? "wheels up" : S.minClear < 8 ? "scraped the hills" : "";
        if (why.empty()) ++good; else { ++bad[why]; std::printf("  %s: from %.0f,%.0f,%.0f heading %.0f to %s, ended %.0f,%.0f,%.0f\n", why.c_str(), at.x, at.y, at.z, h, kFields[f].name, mine().pos.x, mine().pos.y, mine().pos.z); }
        low = std::fmin(low, S.minClear); hard = std::fmin(hard, S.downVz); wide = std::fmax(wide, std::fabs(S.downD)); longest = std::fmax(longest, float(W.t - t0) / 1000); }
      std::printf("  %d of %d landed well, hardest %.1f m/s, furthest off the line %.1f m, closest to the hills %.0f m, longest %.0f s\n", good, all, hard, wide, low, longest); check(good == all, "every landing is a good one"); }
    if (sec("menu")) {
    { fresh(lane(0, 10, 0), 0); blip(78, 0, {240, 240, 0}, false); blip(88, 0, {480, 480, 0}, false); blip(110, 0, {120, 300, 0}, false); run(1); ui::key(cfg.key, true); run(0.6f); ui::key(cfg.key, false); check(ui::menuOpen(), "holding the key opens the menu"); check(sees("Mission: Michael") && sees("Ammu-Nation") && sees("Driving settings"), "lists places"); W.down = {C::FeAccept}; step(); W.down.clear(); run(0.3f); check(driver::on() && W.wp, "picking a mission drives there"); check(runUntil(200, idle) && flatD(mine().pos, {240, 240, 0}) < 12, "and arrives");
      ui::openMenu(); W.down = {C::FeDown}; step(); W.down.clear(); step(); W.down = {C::FeAccept}; step(); W.down.clear(); step(); check(sees("Break traffic rules") && sees("By the book"), "settings page opens"); W.down = {C::FeRight}; step(); W.down.clear(); step(); check(cfg.speeding == 3 && cfg.cutIn && cfg.breakRules && sees("Rush"), "rush sets all three"); W.down = {C::FeRight}; step(); W.down.clear(); step(); check(!cfg.speeding && !cfg.cutIn && !cfg.breakRules, "and puts them back"); W.down = {C::FeDown}; step(); W.down.clear(); step(); W.down = {C::FeRight}; step(); W.down.clear(); step(); check(cfg.speeding == 1, "changes speeding"); W.down = {C::FeDown}; step(); W.down.clear(); step(); W.down = {C::FeAccept}; step(); W.down.clear(); step(); check(cfg.cutIn, "changes cutting in"); Config s; s.load(); check(s.speeding == 1 && s.cutIn, "and saves both"); }
    { fresh(lane(0, 10, 0), 0); blip(78, 0, {240, 240, 0}, false); blip(88, 0, {120, 120, 0}, false); run(1); tapKey(); check(driver::on() && driver::status().title.find("Franklin") != std::string::npos, "with nothing set it heads for the nearest mission"); }
    { fresh(lane(0, 10, 0), 0); tapKey(); check(!driver::on() && ui::menuOpen(), "with nowhere to go it asks"); }
    { fresh(lane(0, 10, 0), 0); cfg.introDone = false; cfg.cinematic = true; run(0.2f); check(cfg.introDone, "introduces itself once"); Goal g; g.kind = Kind::Cruise; driver::start(g); run(20); check(driver::on() && W.task.kind == "wander" && W.maxOver < 0.7f && W.redRuns == 0, "drives around at the limit"); }
    { fresh(lane(0, 10, 0), 0); W.keyboard = false; waypoint({0, 330, 0}); W.down = {C::FeLB, C::FeRight}; run(0.15f); W.down = {C::FeLB}; run(0.1f); W.down.clear(); check(driver::on(), "works from a pad"); }

    }
    for (int q = 1; q <= 4; ++q) if (sec("busy" + std::to_string(q))) { Rng r; r.s = 77u * uint32_t(q) + 5;  int arrived = 0, trips2 = 0, reds = 0; float over = 0, gap = 1e9f; int crash = 0, hitBy = 0, people = 0; std::string note;
    for (int k = 0; k < 12; ++k) {
        auto rnd = [&] { int a = r.upto(kGrid) * int(kBlock); float b = kBlock * float(r.upto(kGrid - 1)) + r.range(25, 95); return r.chance(0.5f) ? Vec3{float(a), b, 0} : Vec3{b, float(a), 0}; };
        Vec3 a = rnd(), b = rnd(); if (flatD(a, b) < 150) continue; bool ns = std::fmod(a.x, kBlock) < 0.5f; float h = ns ? (r.chance(0.5f) ? 0.f : 180.f) : (r.chance(0.5f) ? 90.f : -90.f);
        fresh(lane(a.x, a.y, h), h);
        for (int i = 0; i < 26; ++i) { Vec3 p = rnd(); bool v = std::fmod(p.x, kBlock) < 0.5f; float ch = v ? (r.chance(0.5f) ? 0.f : 180.f) : (r.chance(0.5f) ? 90.f : -90.f); Vec3 q = lane(p.x, p.y, ch); bool room = true; for (auto& [id, c] : W.cars) if (flatD(c.pos, q) < 14) room = false; if (room) car(q, ch, r.range(6, 13), lanes(centreLine(q, ch, rnd()))); }
        for (int i = 0; i < 8; ++i) { Vec3 p = rnd(); bool v = std::fmod(p.x, kBlock) < 0.5f; person(p + (v ? Vec3{r.range(8, 30), 0, 0} : Vec3{0, r.range(8, 30), 0}), v ? Vec3{-1.3f, 0, 0} : Vec3{0, -1.3f, 0}); }
        waypoint(b); ++trips2; tapKey(); if (runUntil(600, idle) && flatD(mine().pos, b) < 10) ++arrived;
        else std::printf("  trip %d ended %.0f m short (%s)\n", k, flatD(mine().pos, b), driver::status().line.c_str());
        crash += W.crashes > 0; people += W.hitPeople > 0; hitBy += W.hitBy > 0; reds += W.redRuns; over = std::fmax(over, W.overFor); gap = std::fmin(gap, W.minGap); if (W.crashes && note.empty()) note = W.crashNote;
    }
    std::printf("  %d of %d arrived, %d trips where we hit a car, %d where one hit us, %d with a person hit, %d reds run, longest over the limit %.1f s, closest gap %.1f m\n", arrived, trips2, crash, hitBy, people, reds, over, gap); if (!note.empty()) std::printf("  first crash: %s\n", note.c_str());
    check(arrived == trips2, "every trip arrives"); check(crash == 0, "no crashes"); check(people == 0, "nobody hit"); check(reds == 0, "no reds run"); check(over < 0.5f, "never over the limit for long");
    }
    if (FILE* f = std::fopen(("build/" + part + ".cov").c_str(), "w")) { for (auto& [n, c] : W.calls) std::fprintf(f, "%s\n", n.c_str()); std::fclose(f); }
    for (auto& e : W.errors) std::printf("  ENGINE  %s\n", e.c_str());
    check(W.errors.empty(), "no engine complaints");
    std::printf("%s: %d checks, %d failed\n", part.c_str(), checks, fails);
    return fails != 0;
}
