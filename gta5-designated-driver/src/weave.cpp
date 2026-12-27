// Cutting through traffic by hand. The game's own driver will not split lanes or dive for a gap, so when something is in
// the way this takes over the steering and pedals: it plays out many paths for the next few seconds against where
// every car will be, picks the one that gets furthest without touching anything, and steers it.
#include "app.h"
#include <algorithm>

namespace weave {
namespace {
constexpr float kDt = 0.12f; constexpr int kSteps = 30;   // how each path is played out: 3.6 s ahead
constexpr float kTurn = 6.5f;                             // tightest circle we count on, in metres
struct Box { float s, d, vs, vd, hl, hw; bool person, fixed; };   // s metres along the road from us, d to the left of its line
struct Spot { Vec3 at; int until; };
Vehicle veh() { return F.veh; }

std::vector<Box> boxes; std::vector<Spot> spots;
float aim = 0, halfW = 1, halfL = 2.3f, lo = -3, hi = 3; bool twoWay = false, hands = false;
int roadAt = 0, probe = 0;

// what we know about how the car answers
enum { ByBias, ByStick, Dead };
int method = ByBias; float sense = 1, scale = 1, lagged = 0, sent = 0, lastHeading = 0; float num = 0, den = 0, seen = 0, slack = 0, fast = 0; bool proven = false;

using course::On; using course::locate; using course::at;

// How far the road reaches to each side, and whether part of it is for oncoming traffic.
void measureRoad(float s0, float d0) {
    float l = -1e9f, h = 1e9f; bool any = false;
    for (float ahead : {5.f, clampv(F.speed * 1.2f, 14.f, 45.f)}) {
        bool on[31]; int start = -1;
        for (int k = 0; k < 31; ++k) {
            float d = float(k - 15) * 0.9f; Vec3 p = at(s0 + ahead, d);
            on[k] = N::IS_POINT_ON_ROAD(p.x, p.y, p.z, veh());
            if (on[k] && (start < 0 || std::fabs(d - d0) < std::fabs(float(start - 15) * 0.9f - d0))) start = k;
        }
        if (start < 0 || std::fabs(float(start - 15) * 0.9f - d0) > 3) continue;
        int a = start, b = start;
        while (a > 0 && on[a - 1]) --a;
        while (b < 30 && on[b + 1]) ++b;
        l = std::fmax(l, float(a - 15) * 0.9f - 0.3f); h = std::fmin(h, float(b - 15) * 0.9f + 0.3f); any = true;
    }
    NVec3 p{}, q{}; int there = 0, back = 0; float median = 0; Vec3 c = at(s0, 0);
    twoWay = !any;
    if (N::GET_CLOSEST_ROAD(c.x, c.y, c.z, 1.f, 1, &p, &q, &there, &back, &median, false) && there + back > 0 && there + back < 16) {
        bool with = (toVec(q) - toVec(p)).flat().dot((at(s0 + 5, 0) - c).flat()) > 0;
        int ours = with ? there : back, theirs = with ? back : there;
        twoWay = theirs > 0;
        if (!any) { float side = 5.4f * float(std::max(ours, 1)); l = twoWay ? -side : -side / 2; h = twoWay ? 5.4f * float(theirs) : side / 2; any = true; }
    }
    if (!any || h - l < 2 * halfW) { l = d0 - 3; h = d0 + 3; }
    lo = l + halfW + 0.25f; hi = h - halfW - 0.25f;
}

// Walls, posts and bins are not in any list, so feel for them with rays and remember what they hit.
void feel(float s0, float d0) {
    float reach = clampv(F.speed * 1.6f, 12.f, 60.f);
    static const float across[] = {-2.6f, 2.6f, -5.2f, 5.2f}, comb[] = {-0.95f, -0.35f, 0.2f, 0.7f, -0.7f, -0.1f, 0.45f, 0.95f};
    for (int k = 0; k < 6; ++k) {   // four across our own path, shifting each time so a thin post cannot hide between them, and two to the sides
        float side = halfW * (k < 4 ? comb[k + probe % 2 * 4] : k == 4 ? -0.6f : 0.6f), to = k < 4 ? aim : clampv(aim + across[probe % 4], lo, hi);
        Vec3 a = at(s0 + halfL, d0 + side), b = at(s0 + reach, to + side);
        a.z = F.pos.z + 0.25f; b.z += 0.75f;
        int h = N::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, 1 | 16, veh(), 7), hit = 0, e = 0; NVec3 end{}, n{};
        if (N::GET_SHAPE_TEST_RESULT(h, &hit, &end, &n, &e) != 2 || !hit || n.z > 0.6f) continue;   // nothing there, or just the road rising
        Vec3 p = toVec(end); bool known = false;
        for (Spot& s : spots) if ((s.at - p).flat().len() < 0.8f) { s.until = F.now + 2500; known = true; }
        if (!known && spots.size() < 24) spots.push_back({p, F.now + 2500});
    }
    ++probe;
}

struct Roll { float score = -1e9f, speed = 0; bool hit = false, held = false; };
float sideways(float v) { return std::fmin(5.f, 0.6f + 0.2f * v); }   // how fast we are willing to move across
float bearing(float off, float v) { return std::asin(clampv(1.5f * off, -sideways(v), sideways(v)) / std::fmax(v, 6.f)); }
float turnRate(float v) { return std::fmin(6.5f / std::fmax(v, 1.f), v / kTurn); }

// Play out one choice: end up `to` metres left of the road's line, going no faster than `cap`.
Roll play(float d, float psi, float v, float to, float cap) {
    Roll r; float s = 0, clear = 9;
    for (int i = 0; i < kSteps; ++i) {
        float t = kDt * float(i), vt = cap, wide = halfW + 0.7f * halfL * std::fabs(std::sin(psi));   // our corners swing out when we are at an angle
        for (const Box& b : boxes) {
            float bs = b.s + b.vs * t, bd = b.d + b.vd * t, gap = std::fabs(bs - s) - halfL - b.hl, side = std::fabs(bd - d) - wide - b.hw;
            if (gap < (b.person ? 0.6f : 0.15f) && side < (b.person ? 0.7f : 0.12f + 0.006f * v)) { r.hit = true; r.score = -1000 + 100 * t; if (!i) r.speed = 0; return r; }
            if (gap < 0.5f) clear = std::fmin(clear, side - (b.person ? 0.6f : 0.f));
            if (bs < s || gap > 100) continue;
            float closing = v - b.vs, tr = closing > 0.1f ? std::fmax(gap, 0.f) / closing : 99.f;
            if (tr > 6) continue;
            float then = b.d + b.vd * (t + tr), need = halfW + b.hw + (b.person ? 1.1f : 0.3f + 0.008f * v);
            float moved = (to > d ? std::fmin(to - d, sideways(v) * std::fmax(0.f, tr - 0.35f)) : std::fmax(to - d, -sideways(v) * std::fmax(0.f, tr - 0.35f)));
            float miss = std::fabs(d + moved - then) - need;
            if (miss < 0) { float f = plan::follow(gap, std::fmax(0.f, b.vs), 6.f, 0.2f, b.person ? 4.f : 1.8f); if (f < vt) { vt = f; r.held = true; } }
            else if (tr < 1.2f && !b.fixed) vt = std::fmin(vt, std::fmax(0.f, b.vs) + 10 + 20 * miss);   // the tighter the gap, the less we rush it
        }
        if (i == 0) r.speed = vt;
        v = std::fmax(0.f, v + clampv((vt - v) * 2.5f, -7.f, std::fmax(1.5f, 5.f - v * 0.08f)) * kDt);
        float rate = turnRate(v); psi += clampv(3.2f * (bearing(to - d, v) - psi), -rate, rate) * kDt;
        d += v * std::sin(psi) * kDt; s += v * std::cos(psi) * kDt;
    }
    r.score = s - (clear < 0.6f ? (0.6f - clear) * 22 : 0);
    return r;
}

float baseGain(float v) { return 1 / (5.5f + 0.55f * v); }   // curve at full lock, before learning
void give(float u) {
    sent = u;
    if (method == ByBias) N::SET_VEHICLE_STEER_BIAS(veh(), clampv(u * sense, -1.f, 1.f));
    else N::SET_CONTROL_VALUE_NEXT_FRAME(0, C::Steer, clampv(-u * sense, -1.f, 1.f));
}
void learn(float yaw) {   // compare what we asked for with what the car did
    float v = F.speed, dt = std::fmax(F.dt, 0.001f);
    lagged += (sent - lagged) * std::fmin(1.f, dt / 0.12f);
    if (v < 5 || std::fabs(lagged) < 0.05f) return;
    float expect = lagged * v * baseGain(v);
    num += yaw * expect * dt; den += expect * expect * dt; seen += dt;
    if (seen < 0.35f || den < 0.002f) return;
    float got = num / den;
    num *= 0.6f; den *= 0.6f; seen *= 0.6f;
    if (got > 0.08f) { scale += (clampv(got, 0.2f, 5.f) - scale) * 0.4f; if (!proven) { proven = true; logLine("cutting in: steering by %s works, %.2f", method == ByBias ? "bias" : "stick", got); } return; }
    if (proven) return;   // pushed about by a kerb or another car
    num = den = seen = 0;
    if (got < -0.15f && sense > 0) { sense = -1; logLine("cutting in: steering was reversed"); return; }
    ++method; sense = 1; scale = 1;
    logLine(method == Dead ? "cutting in: the car does not answer, leaving it to the game's driver" : "cutting in: no answer to bias, trying the stick");
}
}  // namespace

void reset() { boxes.clear(); spots.clear(); hands = false; roadAt = 0; }
void forget() { reset(); method = ByBias; sense = scale = 1; proven = false; num = den = seen = slack = 0; }
bool usable() { return method != Dead; }
bool on() { return hands; }
bool byStick() { return hands && method == ByStick; }

void take() { hands = true; lagged = sent = 0; lastHeading = F.heading; slack = 0; fast = F.speed; }
void release() {
    if (!hands) return;
    hands = false;
    if (method == ByBias && F.veh) N::SET_VEHICLE_STEER_BIAS(F.veh, 0.f);
}

Choice choose(const std::vector<Body>& bodies, float w, float l, float cap, bool wrongSide) {
    Choice c;
    if (!course::firm()) return c;
    halfW = w; halfL = l;
    On me = locate(F.pos);
    float jump = course::shifted();
    aim = hands ? aim + jump : me.d;   // the line may have moved under us: keep aiming at the same spot
    if (std::fabs(me.d) > 16) return c;
    float psi = wrapDeg(F.heading - me.h) / kDeg;
    if (std::fabs(psi) > 0.8f) return c;
    if (F.now - roadAt > 240) { roadAt = F.now; measureRoad(me.s, me.d); }
    feel(me.s, me.d);

    boxes.clear();
    for (const Body& b : bodies) {
        On o = locate(b.pos); float s = o.s - me.s;
        if (s < -25 || s > 170 || std::fabs(o.d) > 40) continue;
        float turn = (b.heading - o.h) / kDeg, cs = std::fabs(std::cos(turn)), sn = std::fabs(std::sin(turn)); Vec3 u = headingDir(o.h);
        Box x{s, o.d, b.vel.dot(u), b.vel.dot(leftOf(u)), cs * b.l + sn * b.w, cs * b.w + sn * b.l, b.person, false};
        if (std::fabs(x.vd) < 0.25f) x.vd = 0;
        if (s < 0 && x.vs > F.speed) x.vs = F.speed;   // people behind us will not drive through us
        boxes.push_back(x);
    }
    spots.erase(std::remove_if(spots.begin(), spots.end(), [](const Spot& s) { return F.now > s.until; }), spots.end());
    for (const Spot& p : spots) { On o = locate(p.at); if (o.s > me.s - 3) boxes.push_back({o.s - me.s, o.d, 0, 0, 0.3f, 0.3f, false, true}); }

    float left = !wrongSide && twoWay ? std::fmin(hi, -(halfW + 0.15f)) : hi, right = lo;
    if (left < right) left = right = (left + right) / 2;
    Roll best, stay; float bestTo = aim, bestScore = -1e9f;
    auto trial = [&](float to, float pace) {
        Roll r = play(me.d, psi, F.speed, to, std::fmin(cap, pace)); if (pace < 1) r.speed = 0;
        float score = r.score - 0.3f * std::fabs(to - me.d) - (hands ? 0.7f * std::fabs(to - aim) : 0) - (twoWay && to > -halfW ? 7 + (to > 0 ? to : 0) : 0);
        if (score > bestScore) { bestScore = score; best = r; bestTo = to; }
        return r;
    };
    stay = play(me.d, psi, F.speed, me.d, cap);
    float free = 0; { float v = F.speed; for (int i = 0; i < kSteps; ++i) { v += clampv((cap - v) * 2.5f, -7.f, std::fmax(1.5f, 5.f - v * 0.08f)) * kDt; free += v * kDt; } }
    int n = clampv(int((left - right) / 0.45f) + 1, 1, 60);
    for (float pace : {200.f, 0.55f * F.speed + 1, 0.f}) {
        for (int i = 0; i <= n; ++i) trial(right + (left - right) * float(i) / float(n), pace);
        if (hands) trial(clampv(aim, right, left), pace);
        if (bestScore > -500) break;   // only ease off when nothing works at full pace
    }
    aim = bestTo;
    c.ok = !best.hit; c.speed = best.hit ? 0 : best.speed;
    c.gain = (best.hit ? -1000 : best.score) - (stay.hit ? 0 : stay.score);
    c.clear = !stay.hit && !stay.held && stay.score > free - 4;
    c.shift = aim - me.d;
    c.boxed = twoWay && me.d > -0.6f * halfW;   // the game's driver swings straight back into its lane, so not from the wrong side or with someone alongside
    for (const Box& b : boxes) {
        float room = halfL + b.hl + 2.5f, rel = F.speed - b.vs, side = std::fabs(b.d - me.d);
        if (!b.fixed && !b.person && b.s > -room - std::fmax(0.f, -rel) * 1.5f && b.s < room + std::fmax(0.f, rel) * 1.8f && side > halfW + b.hw - 0.2f && side < 6.2f && b.vs > -2) c.boxed = true;
    }
    return c;
}

bool steer(float target) {   // every frame while we have the wheel; false when the car is not listening
    On me = locate(F.pos);
    float v = std::fmax(F.speed, 1.f), dt = std::fmax(F.dt, 0.001f), yaw = wrapDeg(F.heading - lastHeading) / kDeg / dt;
    lastHeading = F.heading;
    learn(yaw);
    if (method == Dead) return false;
    float psi = wrapDeg(F.heading - me.h) / kDeg, rate = turnRate(F.speed);
    float want = clampv(3.2f * (bearing(aim - me.d, F.speed) - psi) + me.curve * F.speed, -rate, rate);
    float gain = v * baseGain(v) * scale;
    give(clampv((want + 0.25f * (want - yaw)) / gain, -1.f, 1.f));

    float err = target - F.speed, gas = err > -0.4f ? clampv(0.18f + err * 0.5f, 0.f, 1.f) : 0, brake = err < -1 ? clampv(-err * 0.3f, 0.15f, 1.f) : 0;
    if (F.speed < 0.7f) brake = 0;   // the brake becomes reverse
    N::SET_CONTROL_VALUE_NEXT_FRAME(0, C::Gas, target < 0.4f ? 0.f : gas);
    N::SET_CONTROL_VALUE_NEXT_FRAME(0, C::Brake, brake);
    fast = err > 3 ? fast : F.speed;   // full throttle for a while and still losing speed: the pedals are not getting through
    slack = err > 3 && F.speed < fast + 0.3f ? slack + dt : 0;
    if (slack > 2) { method = Dead; logLine("cutting in: the pedals do not answer, leaving it to the game's driver"); return false; }
    return true;
}
}  // namespace weave
