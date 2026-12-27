// The driver. The game's own AI steers and picks the lanes; everything here decides where it goes, how fast it
// may go right now, when it has to stop, and when to give the wheel back.
#include "app.h"
#include <cstdio>
#include <map>

namespace driver {
namespace {
enum class St { Off, Boarding, Driving, Final, Arriving, Reversing, Waiting };
enum class Ride { Road, Boat, Heli, Plane, Other };

St st = St::Off;
Ride ride = Ride::Road;
Goal goal;
Vehicle veh = 0;
int since = 0, taskAt = 0, planAt = 0, roadAt = 0, moveAt = 0, distAt = 0, lostAt = 0, buddyAt = 0;
Hash taskHash = 0; Vec3 taskPos; int flags = 0;
float cap = 0, sent = -1, limit = 0, travel = 0, nearest = 1e9f;
bool halted = false, handsOff = false, landing = false, noted = false;
int touchAt = 0;
Blip doneBlip = 0; Vec3 donePos;
std::string why;

// obstruction bookkeeping
Entity blocker = 0, passing = 0; int blockedAt = 0, passUntil = 0, hornAt = 0, tries = 0;
int signal = 0, stillAt = 0, handAt = 0, quietAt = 0, noteAt = 0; bool boxedIn = false, makeRoom = false;

struct Size { float w, l; };
std::map<Hash, Size> sizes;
Size sizeOf(Entity e) {
    Hash m = N::GET_ENTITY_MODEL(e);
    auto it = sizes.find(m);
    if (it != sizes.end()) return it->second;
    NVec3 lo{}, hi{};
    N::GET_MODEL_DIMENSIONS(m, &lo, &hi);
    Size s{clampv((hi.x - lo.x) / 2, 0.25f, 2.5f), clampv((hi.y - lo.y) / 2, 0.25f, 12.f)};
    if (sizes.size() > 400) sizes.clear();
    return sizes[m] = s;
}

float flat(Vec3 a, Vec3 b) { return (a - b).flat().len(); }
bool held(int c) { return N::IS_CONTROL_PRESSED(0, c) || N::IS_DISABLED_CONTROL_PRESSED(0, c); }
void enter(St s) { st = s; since = F.now; }

int styleFlags() {
    int f = Drive::StopForCars | Drive::StopForPeople | Drive::AroundParked | Drive::AroundObjects | Drive::ShortcutLinks | Drive::ChangeLanes;   // with lights, how the game's own traffic drives
    if (goal.offRoad > 8 || (N::IS_WAYPOINT_ACTIVE() && goal.roadKnown)) f |= Drive::SwitchedOffRoads;   // alleys, car parks and tracks
    if (cfg.cutIn) { f |= Drive::Swerve; f &= ~Drive::StopForCars; }   // planSpeed still brakes for them
    if (cfg.breakRules) f |= Drive::WrongWay | Drive::AroundPeople; else f |= Drive::StopAtLights;
    if (F.now < passUntil) f |= Drive::AroundPeople;
    return f;
}

void unhalt() { if (halted) { N::STOP_BRINGING_VEHICLE_TO_HALT(veh); halted = false; } }
void halt(float within) { N::BRING_VEHICLE_TO_HALT(veh, clampv(within, 0.5f, 20.f), 1, false); halted = true; }

void setSignal(int s) {   // 1 left, 2 right, 0 none
    if (s == signal) return;
    signal = s;
    N::SET_VEHICLE_INDICATOR_LIGHTS(veh, 1, s == 1);
    N::SET_VEHICLE_INDICATOR_LIGHTS(veh, 0, s == 2);
}

void letGo() {   // take our hands off everything
    weave::release();
    if (veh && N::DOES_ENTITY_EXIST(veh)) {
        unhalt(); setSignal(0);
        if (F.veh == veh) { N::CLEAR_PED_TASKS(F.me); N::CLEAR_PRIMARY_VEHICLE_TASK(veh); }
        if (ride == Ride::Boat) N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(F.me, false);
    }
    if (cfg.cinematic) N::SET_CINEMATIC_MODE_ACTIVE(false);
    halted = false; signal = 0; sent = -1; taskHash = 0; passUntil = 0; blocker = passing = 0; makeRoom = false;
}

void takeWheel() {
    taskHash = 0; sent = -1; cap = F.speed; handsOff = false; touchAt = 0; tries = 0; moveAt = stillAt = F.now; boxedIn = false; nearest = 1e9f; landing = false; travel = 0; distAt = 0;
    N::SET_DRIVER_ABILITY(F.me, 1.f);
    N::SET_DRIVER_AGGRESSIVENESS(F.me, cfg.cutIn ? 1.f : 0.3f);
    course::reset(); weave::reset(); handAt = 0;
    if (cfg.cinematic) N::SET_CINEMATIC_MODE_ACTIVE(true);
}

// ---- where we are going
void locateRoad() {
    NVec3 out{};
    bool ok = N::GET_CLOSEST_VEHICLE_NODE(goal.pos.x, goal.pos.y, goal.pos.z, &out, 1, goal.pos.z == 0 ? 0.f : 3.f, 0.f);
    roadAt = F.now;
    if (!ok) return;
    goal.road = toVec(out); goal.roadKnown = true;
    goal.offRoad = flat(goal.road, goal.pos);
    if (goal.offRoad > 2 && N::IS_POINT_ON_ROAD(goal.pos.x, goal.pos.y, goal.road.z, veh)) { goal.road = {goal.pos.x, goal.pos.y, goal.road.z}; goal.offRoad = 0; }   // nodes can be far apart: between two of them is still on the road
    if (goal.pos.z == 0 && flat(goal.pos, F.pos) < 280) {   // the ground is only known once that part of the map is loaded
        float z = 0;
        if (N::GET_GROUND_Z_FOR_3D_COORD(goal.pos.x, goal.pos.y, goal.road.z + 25, &z, false, false) && z != 0) goal.pos.z = z;
    }
}

void drive(Vec3 to, int fl, float stop) {   // along the roads
    N::TASK_VEHICLE_DRIVE_TO_COORD_LONGRANGE(F.me, veh, to.x, to.y, to.z, std::fmax(cap, 3.f), fl, stop);
    taskHash = 0x21D33957; taskAt = F.now; taskPos = to; flags = fl; sent = std::fmax(cap, 3.f);
}
void issue() {
    if (goal.kind == Kind::Cruise) {
        flags = styleFlags(); sent = std::fmax(cap, 3.f);
        N::TASK_VEHICLE_DRIVE_WANDER(F.me, veh, sent, flags);
        taskHash = 0xF09B15B3; taskAt = F.now;
        return;
    }
    if (st == St::Final) {
        sent = std::fmin(std::fmax(cap, 3.f), 7.f); flags = styleFlags();
        if (goal.offRoad > 8) { N::TASK_VEHICLE_GOTO_NAVMESH(F.me, veh, goal.pos.x, goal.pos.y, goal.pos.z, sent, flags, 1.5f); taskHash = 0xFBB43C4A; }
        else { N::TASK_VEHICLE_DRIVE_TO_COORD(F.me, veh, goal.pos.x, goal.pos.y, goal.pos.z, sent, 0, N::GET_ENTITY_MODEL(veh), flags, 1.f, 30.f); taskHash = 0x93A5526E; }
        taskAt = F.now; taskPos = goal.pos;
        return;
    }
    Vec3 to = goal.offRoad > 8 && goal.roadKnown ? goal.road : goal.pos;
    if (to.z == 0) to.z = goal.road.z;
    drive(to, styleFlags(), 1.f);
}

// ---- what is ahead
std::vector<Body> around;   // every car and person near us
void lookAround() {
    around.clear();
    int64_t a[65] = {64};
    int n = N::GET_PED_NEARBY_VEHICLES(F.me, a);
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 1; i <= n && i <= 64; ++i) {
            int e = int(a[i]);
            if (!e || e == veh || e == F.me || !N::DOES_ENTITY_EXIST(e) || (pass && N::IS_PED_IN_ANY_VEHICLE(e, false))) continue;
            Vec3 p = N::GET_ENTITY_COORDS(e, true);
            if (std::fabs(p.z - F.pos.z) > 3.5f + 0.06f * flat(p, F.pos) || flat(p, F.pos) > 180) continue;   // on a bridge above or below
            Size s = pass ? Size{0.35f, 0.35f} : sizeOf(e);
            around.push_back({e, p, N::GET_ENTITY_VELOCITY(e), N::GET_ENTITY_HEADING(e), s.w, s.l, pass == 1});
        }
        if (!pass) { a[0] = 64; n = N::GET_PED_NEARBY_PEDS(F.me, a, -1); }
    }
}

struct Lead { Entity e = 0; float gap = 1e9f, v = 0, off = 0; bool person = false; const char* how = ""; };

// How we keep our distance: brake at `b`, `react` seconds late, and stop `room` metres short.
struct Manners { float b, react, room; };
Manners manners() { return cfg.cutIn ? Manners{5.5f, 0.3f, 2.2f} : Manners{4.f, 0.45f, 2.6f}; }

// The thing that limits us most, judged along the road and in our own lane. People on the pavement, parked cars,
// and traffic going the other way are none of our business until they are really in the way.
Lead lookAhead() {
    Lead best; float bestCap = 1e9f;
    course::On me = course::locate(F.pos); Size mine = sizeOf(veh); Manners m = manners();
    bool lost = !course::firm() || std::fabs(me.d) > 14 || std::fabs(wrapDeg(F.heading - me.h)) > 50;   // not lined up with the road: just look past the bonnet
    Vec3 fwd = headingDir(F.heading);
    float reach = lost ? 25.f : std::fmin(110.f, 20 + F.speed * F.speed / m.b);
    for (const Body& b : around) {
        float y, x, road;
        if (lost) { Vec3 d = b.pos - F.pos; y = d.dot(fwd); x = d.dot(leftOf(fwd)); road = F.heading; }
        else { course::On o = course::locate(b.pos); y = o.s - me.s; x = o.d - me.d; road = o.h; }
        if (y < 0 || y > reach + b.l) continue;
        float turn = wrapDeg(b.heading - road) / kDeg, c = std::fabs(std::cos(turn)), sn = std::fabs(std::sin(turn));
        float hw = c * b.w + sn * b.l, hl = c * b.l + sn * b.w;
        Vec3 u = headingDir(road); float vy = b.vel.dot(u), vx = b.vel.dot(leftOf(u));
        float gap = std::fmax(0.f, y - mine.l - hl), room = mine.w + hw + (b.person ? 0.45f : 0.1f), off = std::fabs(x);
        bool parked = !b.person && b.vel.len() < 0.3f && N::IS_VEHICLE_SEAT_FREE(b.e, -1, false);
        if (parked) room = mine.w + c * b.w + 0.5f * sn * b.l - 0.4f;   // the game's driver steers round one that only sticks out a little
        bool in = off < room; const char* how = "in the way";
        if (in && !b.person && vy < -2 && gap > 12) in = false;   // coming towards us: they keep to their side, we keep to ours
        bool across = b.person ? std::fabs(vx) > 0.5f : std::fabs(vx) > 1.5f && sn > 0.4f;
        if (!in && across && x * vx < 0) {   // crossing: will we be there at the same time?
            float tIn = (off - room) / std::fabs(vx), tOut = (off + room) / std::fabs(vx);
            float meet = std::fmax(0.f, gap + std::fmin(0.f, vy) * tIn);   // where our paths cross, not where they are now
            float v0 = std::fmax(F.speed, 3.f), then = meet / v0, through = (meet + 2 * (mine.l + hl)) / v0;
            if (tIn < (b.person ? 2.2f : 3.f) && tIn < through + 0.2f && tOut > then - 0.2f && (!b.person || N::IS_POINT_ON_ROAD(b.pos.x, b.pos.y, b.pos.z, veh))) { in = true; vy = 0; gap = meet; how = "crossing"; }
        }
        if (!in) continue;
        float lead = std::fmax(0.f, vy), can = plan::follow(gap, lead, m.b, m.react, b.person ? 3.f : m.room);
        if (can < bestCap) { bestCap = can; best = {b.e, gap, lead, x, b.person, how}; }
    }
    return best;
}

bool lightAhead() {   // is there a set of lights just in front of us?
    float s = course::locate(F.pos).s, v;
    for (float d : {4.f, 12.f, 20.f, 26.f}) { Vec3 p = course::at(s + d, 0); if (limitAt(p, &v) & Road::Light) return true; }
    return N::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(veh);
}

bool clearBehind() {
    Vec3 back = headingDir(F.heading) * -1; Size me = sizeOf(veh);
    int64_t a[33] = {32};
    for (int pass = 0; pass < 2; ++pass) {
        a[0] = 32;
        int n = pass ? N::GET_PED_NEARBY_PEDS(F.me, a, -1) : N::GET_PED_NEARBY_VEHICLES(F.me, a);
        for (int i = 1; i <= n && i <= 32; ++i) {
            int e = int(a[i]);
            if (!e || e == veh || !N::DOES_ENTITY_EXIST(e) || (pass && N::IS_PED_IN_ANY_VEHICLE(e, false))) continue;
            Vec3 d = (N::GET_ENTITY_COORDS(e, true) - F.pos).flat();
            float y = d.dot(back), x = std::fabs(d.dot(leftOf(back)));
            if (y > 0 && y < me.l + (pass ? 5.f : 8.f) && x < me.w + 1.6f) return false;
        }
    }
    return true;
}

bool nearLights(float within) {
    float s = course::locate(F.pos).s, v;
    for (float d = 0; d < within; d += 9) if (limitAt(course::at(s + d, 0), &v) & Road::Light) return true;
    return false;
}

float speedingOver() { return cfg.speeding == 1 ? 4.5f : cfg.speeding == 2 ? 11.2f : 0.f; }

// The most the road itself allows: limits, bends, lights and the end of the trip.
float roadSpeed(bool routed) {
    const std::vector<Vec3>& p = course::points();
    float top = std::fmax(8.f, N::GET_VEHICLE_ESTIMATED_MAX_SPEED(veh) * 0.92f);
    auto allowed = [&](float lim) { return std::fmin(top, cfg.speeding == 3 ? 200.f : lim + speedingOver()); };
    float s = course::locate(F.pos).s, end = 0, here;
    for (size_t i = 0; i + 1 < p.size(); ++i) end += flat(p[i], p[i + 1]);
    end -= s;
    limitAt(F.pos, &here);
    // Alleys and car parks sit right beside the road. A low limit only counts when the road ahead agrees with it.
    float lim[16]; int fl[16], n = 0;
    if (routed) for (; n < 16 && float(n) * 10 < end; ++n) fl[n] = limitAt(course::at(s + float(n) * 10, 0), &lim[n]);
    limit = n > 1 ? std::fmax(here, std::fmin(lim[0], lim[1])) : here;
    float can = allowed(limit), late = cfg.speeding == 3 ? 5.f : 3.2f;   // how hard we brake for things we can see coming
    for (int i = 1; i + 1 < n; ++i) {
        float d = 10 * float(i);
        can = std::fmin(can, plan::slowTo(d - 4, allowed(std::fmax(lim[i], lim[i + 1])), late));
        if (!cfg.breakRules && (fl[i] & Road::GiveWay) && !(fl[i] & (Road::Highway | Road::Light))) can = std::fmin(can, plan::slowTo(d - 6, 8.f, late));
    }

    float grip = cfg.speeding == 3 ? 7.f : cfg.speeding == 2 ? 5.5f : cfg.speeding == 1 || cfg.cutIn ? 4.8f : 4.f;
    int turn = 0;
    if (routed) for (float d = 0; d < 150 && d + 14 < end; d += 6) {   // heading change over 24 m, so one kink in a gentle curve is not a hairpin
        auto way = [&](float a) { return dirHeading(course::at(s + a + 3, 0) - course::at(s + a - 3, 0)); };
        float bend = std::fabs(wrapDeg(way(d + 12) - way(d - 12)));
        if (bend > 6) can = std::fmin(can, plan::slowTo(d - 9, std::fmax(5.f, plan::corner(18 / (bend / kDeg), grip)), late));
        float corner = wrapDeg(way(d + 12) - way(d - 12));
        if (!turn && bend > 38 && d < 45) turn = corner > 0 ? 1 : 2;
    }
    float askew = std::fabs(wrapDeg(course::locate(F.pos).h - F.heading));
    if (routed && askew > 25) can = std::fmin(can, askew > 110 ? 5.f : std::fmax(5.f, plan::corner(10, grip)));   // still turning: finish it before putting the foot down
    if (cfg.signals) setSignal(turn);

    if (goal.kind != Kind::Cruise) {
        Vec3 to = st == St::Final || goal.offRoad <= 8 ? goal.pos : goal.road;
        float left = flat(to, F.pos);
        if (routed && left > 25) left = std::fmax(left, end > 150 ? 200.f : end);   // near on the map can still be a long way round
        if (left < 120) can = std::fmin(can, plan::slowTo(left - 4, 2.2f, cfg.speeding == 3 ? 3.6f : 2.6f));
        if (st == St::Final) can = std::fmin(can, 7.f);
    }
    return can;
}

void noteStop(const Lead& l) {   // so the log can tell us what it stopped for
    if (F.now - noteAt < 3000) return;
    noteAt = F.now;
    logLine("%s: %s %s, %.0f m ahead, %.1f m %s, doing %.0f mph (we did %.0f) at %.0f %.0f%s", why.c_str(), l.person ? "person" : "car", l.how, double(l.gap), double(std::fabs(l.off)), l.off > 0 ? "left" : "right",
            double(l.v * 2.237f), double(F.speed * 2.237f), double(F.pos.x), double(F.pos.y), course::firm() ? "" : ", no road line");
}

void takeHands() {   // from the game's driver to ours
    unhalt(); setSignal(0);
    N::CLEAR_PED_TASKS(F.me); N::CLEAR_PRIMARY_VEHICLE_TASK(veh);
    taskHash = 0; sent = -1; quietAt = 0; weave::take();
}
void giveBack(int wait) { weave::release(); handAt = F.now + wait; moveAt = F.now; cap = std::fmax(cap, std::fmin(F.speed, 60.f)); issue(); }

// The most we may do at this moment, as the lowest of every reason to slow down.
void planSpeed() {
    why.clear();
    bool routed = course::update(goal.kind == Kind::Objective ? 1 : 0, goal.kind != Kind::Cruise);
    float can = roadSpeed(routed);
    lookAround();

    // cutting through: worth it when someone holds us up and there is a way past
    if (cfg.cutIn && (st == St::Driving || weave::on()) && weave::usable()) {
        float need = std::fmax(16.f, F.speed * 1.5f), toGo = goal.kind == Kind::Cruise ? 1e9f : flat(goal.offRoad > 8 && goal.roadKnown ? goal.road : goal.pos, F.pos);
        bool lights = !cfg.breakRules && nearLights(F.speed * F.speed / 8 + 12);
        bool open = course::open() > need && toGo > std::fmax(25.f, F.speed * F.speed / 7) && !lights;
        bool closing = false;
        if (!open && weave::on() && course::open() > 10) {   // time to hand over: ease off until there is nobody beside us
            can = std::fmin(can, plan::slowTo(course::open() - 10, 5.f, 5.f));
            closing = true;
        }
        if (open || closing) {
            Size me = sizeOf(veh);
            weave::Choice c = weave::choose(around, me.w, me.l, can, cfg.breakRules);
            if (weave::on()) {
                if (!c.clear) quietAt = F.now;
                if (c.ok || F.speed > 2) {
                    cap = c.speed;
                    if (cap > 1.5f && F.speed < 1 && F.now - moveAt > 2500) giveBack(3000);
                    else if (!c.boxed && std::fabs(c.shift) < 0.7f && (closing || F.now - quietAt > 1100)) giveBack(400);
                    else why = "Cutting through";
                    return;
                }
                giveBack(1500);
            } else if (F.now > handAt && c.ok && c.gain > 4 && F.now > passUntil) { takeHands(); quietAt = F.now; cap = c.speed; why = "Cutting through"; return; }
        } else if (weave::on()) giveBack(300);
    } else if (weave::on()) giveBack(300);

    // other people
    Lead lead = lookAhead(); Manners m = manners();
    bool stopped = F.speed < 0.6f;
    if (lead.e) {
        bool past = (F.now < passUntil && lead.e == passing) || (!lead.person && lead.v < 0.5f && lead.gap > 2.5f && N::IS_VEHICLE_SEAT_FREE(lead.e, -1, false));   // nobody in it: slow down and steer round
        float safe = plan::follow(lead.gap, lead.v, m.b, m.react, lead.person ? 3.f : cfg.cutIn && lead.v < 1 ? 5.f : m.room);   // when cutting in, leave room to swing out
        if (past && lead.gap > 0.6f) safe = std::fmax(safe, lead.gap > 6 ? 6.f : 2.5f);
        if (safe < can) { can = safe; why = lead.person ? "Letting someone cross" : lead.v > 1 ? "Following traffic" : "Waiting for traffic"; }
        float need = (F.speed * F.speed - lead.v * lead.v) / (2 * std::fmax(lead.gap - 0.8f, 0.1f));
        if (need > 8.f && F.speed > lead.v + 1 && !(past && F.speed < 2.6f && lead.gap > 0.6f)) { halt(std::fmax(lead.gap - 1.2f, 0.5f)); can = 0; why = "Braking hard"; }
        if (can < 1.5f && F.speed > 2) noteStop(lead);
    }
    if (!stopped) stillAt = F.now;
    bool light = stopped && !cfg.breakRules && F.now - stillAt < 50000 && lightAhead();   // no light stays red this long: past that, we are stuck
    if (light) why = "Waiting at the lights";

    // someone broken down, parked in the lane or just not moving: wait a bit, sound the horn, then go round
    if (lead.e && stopped && lead.gap < 9 && lead.v < 0.5f && F.now > passUntil) {
        if (lead.e != blocker) { blocker = lead.e; blockedAt = F.now; }
        bool dead = lead.person ? N::IS_ENTITY_DEAD(lead.e, false) : N::IS_VEHICLE_SEAT_FREE(lead.e, -1, false);
        bool queue = light || (!cfg.breakRules && !lead.person && N::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(lead.e));
        int patience = dead ? 1200 : queue ? 60000 : cfg.cutIn && !lead.person ? 1500 : 8000;
        if (!dead && F.now - blockedAt > patience / 2 && F.now - hornAt > 6000 && patience < 60000) { hornAt = F.now; N::START_VEHICLE_HORN(veh, 350, 0, false); }
        if (F.now - blockedAt > patience) { passing = lead.e; passUntil = F.now + 14000; blocker = 0; makeRoom = lead.gap < 7 && clearBehind(); }
        moveAt = F.now;
    } else if (!lead.e || lead.v > 1) blocker = 0;
    if (light) moveAt = F.now;
    boxedIn = lead.e && stopped && !light && F.now - stillAt > 7000;
    cap = can;
}

void apply() {
    int f = styleFlags();
    if (f != flags && taskHash) { flags = f; N::SET_DRIVE_TASK_DRIVING_STYLE(F.me, f); }
    if (cap < 0.4f) {
        if (F.speed < 2.5f && !halted) halt(0.6f);   // hold it still
        if (sent != 0) { sent = 0; N::SET_DRIVE_TASK_CRUISE_SPEED(F.me, 0.f); }
        return;
    }
    if (halted && cap > 1.f) unhalt();
    if (std::fabs(cap - sent) > 0.35f || (sent == 0 && cap > 0)) { sent = cap; N::SET_DRIVE_TASK_CRUISE_SPEED(F.me, cap); }
}

// ---- giving the wheel back
bool takenOver() {
    if (ui::menuOpen()) return false;
    bool in;
    if (ride == Ride::Heli || ride == Ride::Plane) {
        in = held(C::ThrottleUp) || held(C::ThrottleDown) || held(C::YawL) || held(C::YawR);
        if (!F.keyboard) in = in || std::fabs(N::GET_CONTROL_NORMAL(0, C::Roll)) > 0.4f || std::fabs(N::GET_CONTROL_NORMAL(0, C::Pitch)) > 0.4f;   // the mouse also moves these
    } else if (weave::on() || F.now < handAt) {   // we are working the pedals ourselves, so look at controls that share the same keys and triggers
        in = std::fabs(N::GET_CONTROL_NORMAL(0, weave::byStick() ? C::MoveLR : C::Steer)) > 0.35f || held(C::ThrottleUp) || held(C::ThrottleDown) || held(C::Handbrake) || ui::pedalKeys();
    } else in = std::fabs(N::GET_CONTROL_NORMAL(0, C::Steer)) > 0.35f || held(C::Gas) || held(C::Brake) || held(C::Handbrake);
    if (!in) { handsOff = true; touchAt = 0; return false; }
    if (!handsOff) return false;   // still holding on from before we started
    if (!touchAt) touchAt = F.now;
    return F.now - touchAt > 60;
}

void unstick() {
    ++tries; moveAt = F.now;
    logLine("not getting anywhere at %.0f %.0f, try %d", F.pos.x, F.pos.y, tries);
    unhalt();
    if (tries == 1 || (tries <= 4 && !clearBehind())) { stillAt = F.now; issue(); return; }   // ask again before trying anything clever
    if (tries <= 4) {
        N::TASK_VEHICLE_TEMP_ACTION(F.me, veh, tries == 2 ? 3 : tries == 3 ? 13 : 14, 1700);   // back up straight, then turning each way
        taskHash = 0; enter(St::Reversing);
        return;
    }
    NVec3 at{}; float h = 0;
    if (cfg.unstick && tries == 5 && N::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(F.pos.x, F.pos.y, F.pos.z, &at, &h, 1, 3.f, 0.f) && flat(toVec(at), F.pos) < 120) {
        N::SET_ENTITY_COORDS(veh, at.x, at.y, at.z + 0.4f, true, false, false, true);
        N::SET_ENTITY_HEADING(veh, h);
        N::SET_VEHICLE_ON_GROUND_PROPERLY(veh, 5.f);
        issue();
        return;
    }
    stop("Stuck. This one needs you.");
}

void arrive(float within) { halt(within); setSignal(0); enter(St::Arriving); }

bool passengersComing() {   // do not leave the crew on the pavement
    if (F.speed > 1 || N::GET_VEHICLE_NUMBER_OF_PASSENGERS(veh, false, true) >= N::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(veh)) return false;
    int64_t a[17] = {16};
    int n = N::GET_PED_NEARBY_PEDS(F.me, a, -1), group = N::GET_PLAYER_GROUP(F.player);
    for (int i = 1; i <= n && i <= 16; ++i) {
        Ped p = int(a[i]);
        if (p && N::DOES_ENTITY_EXIST(p) && !N::IS_ENTITY_DEAD(p, false) && N::IS_PED_GROUP_MEMBER(p, group) && !N::IS_PED_IN_ANY_VEHICLE(p, false) && flat(N::GET_ENTITY_COORDS(p, true), F.pos) < 25) return true;
    }
    return false;
}

void onRoad() {
    if (buddyAt && F.now - buddyAt < 20000) {
        if (passengersComing()) { why = "Waiting for your passengers"; return; }
        buddyAt = 0;
    }
    if (st == St::Reversing) { if (F.now - since > 1900) { enter(St::Driving); moveAt = F.now; issue(); } return; }
    if (N::IS_ENTITY_UPSIDEDOWN(veh) && F.speed < 1) {
        if (F.now - moveAt > 2500) { if (cfg.unstick) { N::SET_VEHICLE_ON_GROUND_PROPERLY(veh, 5.f); moveAt = F.now; } else stop("The car is on its roof."); }
        return;
    }
    if (goal.kind != Kind::Cruise && F.now - roadAt > (flat(goal.pos, F.pos) < 300 && goal.pos.z == 0 ? 700 : 4000)) locateRoad();

    if (goal.kind != Kind::Cruise) {
        float left = flat(goal.pos, F.pos), toRoad = goal.roadKnown ? flat(goal.road, F.pos) : left;
        bool exact = goal.kind == Kind::Objective || goal.offRoad > 8;   // must be right on the spot, not just alongside it
        if (st == St::Driving && exact && !goal.entity && (left < 30 || (goal.offRoad > 8 && toRoad < 14))) {
            if (goal.offRoad > 450) { stop("As close as the road goes."); return; }
            enter(St::Final); nearest = 1e9f; taskHash = 0; moveAt = F.now;
        }
        nearest = std::fmin(nearest, left);
        float ahead = (goal.pos - F.pos).flat().dot(headingDir(F.heading));
        if (st == St::Final) {
            if (left < 1.6f || (left < 4.5f && ahead < 0.4f)) { arrive(0.6f); return; }
            if (F.now - since > 6000 && F.now - moveAt > 5000 && left < 60) { if (left < 6) arrive(0.6f); else stop("This is as close as the car gets."); return; }
        } else if (goal.offRoad <= 8 && !goal.entity) {   // pull up level with it, staying in lane
            if (left < 14 && (ahead < 1.5f + F.speed * 0.35f || (boxedIn && left < 10))) { arrive(std::fmax(ahead, 0.6f)); return; }   // or right behind someone parked on the spot
        } else if (goal.entity && left < 12) { cap = 0; }
    }

    if (!taskHash && !weave::on()) issue();
    if (F.now - planAt > 80) { planAt = F.now; planSpeed(); }
    if (goal.entity && flat(goal.pos, F.pos) < 12) { cap = 0; why = "Keeping close"; moveAt = F.now; }
    if (weave::on()) {
        if (!weave::steer(cap)) giveBack(0);
        if (F.speed > 1.2f || cap < 1.5f) moveAt = F.now;
        return;
    }
    if (makeRoom) {   // back up a little first, or there is no room to swing out
        makeRoom = false; unhalt();
        N::TASK_VEHICLE_TEMP_ACTION(F.me, veh, 3, 1700);
        taskHash = 0; enter(St::Reversing);
        return;
    }
    apply();

    // keep the task alive and pointed at the right place
    if (F.now - taskAt > 1500) {
        int s = N::GET_SCRIPT_TASK_STATUS(F.me, taskHash);
        bool moved = goal.kind != Kind::Cruise && st == St::Driving && goal.offRoad <= 8 && flat(goal.pos, taskPos) > std::fmax(6.f, flat(goal.pos, F.pos) * 0.05f);
        if (s > 1 || moved) issue();
    }
    if (F.speed > 1.2f || cap < 1.5f) { moveAt = F.now; if (F.speed > 6) tries = 0; }
    else if (F.now - moveAt > 5000) unstick();
}

void afloat() {
    float left = flat(goal.pos, F.pos);
    if (!taskHash) {
        N::TASK_BOAT_MISSION(F.me, veh, 0, 0, goal.pos.x, goal.pos.y, goal.pos.z, 4, N::GET_VEHICLE_ESTIMATED_MAX_SPEED(veh) * (cfg.speeding ? 0.95f : 0.6f), 786469, 8.f, 7);
        N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(F.me, true);
        taskHash = 1; taskAt = F.now; taskPos = goal.pos; moveAt = F.now;
    }
    if (flat(goal.pos, taskPos) > 15 && F.now - taskAt > 1500) { taskHash = 0; return; }
    if (F.speed > 1.5f) moveAt = F.now;
    if (left < 18) { arrive(6); return; }
    if (F.now - moveAt > 7000) stop(left < 150 ? "This is as close as the water gets." : "The boat can't get through here.");
}

void flying() {
    float left = flat(goal.pos, F.pos), up = N::GET_ENTITY_HEIGHT_ABOVE_GROUND(veh);
    if (ride == Ride::Plane) {
        if (goal.pos.z == 0 && F.now - roadAt > 700) locateRoad();
        if (!taskHash) {
            const char* field = flight::begin(veh, goal.pos, goal.entity, goal.kind == Kind::Waypoint);
            taskHash = 1; taskAt = F.now; taskPos = goal.pos;
            if (field) {
                char b[96]; float off = flight::fromStrip(); bool metric = N::SHOULD_USE_METRIC_MEASUREMENTS();
                if (off > 400) std::snprintf(b, sizeof b, "The nearest runway, %.1f %s from there.", double(metric ? off / 1000 : off / 1609.34f), metric ? "km" : "miles"); else std::snprintf(b, sizeof b, "Sit back.");
                ui::say(std::string("LANDING AT ") + field, b);
            }
        }
        flight::retarget(goal.pos, goal.entity);
        flight::Result r = flight::update();
        why = flight::status();
        if (r == flight::Result::Failed) { stop("I can't get in there. Your controls."); return; }
        if (r == flight::Result::Here || r == flight::Result::Landed) {
            bool mission = goal.kind == Kind::Objective && F.mission && cfg.keepGoing, here = r == flight::Result::Here;
            letGo();
            if (mission) { doneBlip = goal.blip; donePos = goal.pos; enter(St::Waiting); } else st = St::Off;
            if (here) ui::say("YOU'RE HERE", goal.name); else ui::say("LANDED", flight::canTaxi(goal.pos) ? "Taxi the last bit yourself." : "This is the nearest runway.");
        }
        if (goal.entity || flight::rolling() || flat(goal.pos, taskPos) < 25) return;
    } else {
        if (goal.pos.z == 0 && F.now - roadAt > 700) locateRoad();
        bool canLand = goal.pos.z != 0 && left < 220;
        if (!taskHash || (canLand && !landing)) {
            landing = canLand;
            float z = landing ? goal.pos.z : std::fmax(F.pos.z, goal.pos.z) + (up < 15 ? 60.f : 0.f);
            N::TASK_HELI_MISSION(F.me, veh, 0, 0, goal.pos.x, goal.pos.y, z, landing ? 19 : 4, landing ? 15.f : 60.f, landing ? 2.f : 60.f, -1.f, -1, landing ? 0 : 50, landing ? -1.f : 250.f, landing ? 32 : 0);
            taskHash = 1; taskAt = F.now; taskPos = goal.pos;
        }
        if (landing) why = "Landing";
        if (landing && up < 3.2f && F.speed < 0.8f && left < 60) { stop("You're here."); return; }
        if (landing && F.now - taskAt > 45000) { stop("No room to land here. Your controls."); return; }
    }
    if (flat(goal.pos, taskPos) > 25 && F.now - taskAt > 1500) { taskHash = 0; landing = false; }
}

void refreshGoal() {
    if (goal.kind == Kind::Waypoint) {
        Vec3 at;
        if (places::waypoint(at)) {
            lostAt = 0;
            if (flat(at, goal.pos) > 6) { goal = places::pick(); locateRoad(); if (st == St::Final) enter(St::Driving); taskHash = 0; nearest = 1e9f; noted = false; }   // you moved it
        } else if (flat(goal.pos, F.pos) > 140) { if (!lostAt) lostAt = F.now; if (F.now - lostAt > 400) stop("Waypoint removed."); }   // close by, the game clears it itself
        return;
    }
    if (goal.kind != Kind::Objective) return;
    Goal g;
    if (places::objective(g)) {
        lostAt = 0;
        if (g.blip != goal.blip) {
            if (N::DOES_BLIP_EXIST(goal.blip) && F.now - taskAt < 1500) return;
            goal = g; locateRoad(); taskHash = 0; nearest = 1e9f; if (st == St::Final) enter(St::Driving);
        } else {
            if (goal.entity && N::DOES_ENTITY_EXIST(goal.entity)) goal.pos = N::GET_ENTITY_COORDS(goal.entity, false);
            else if (flat(g.pos, goal.pos) > 2) { goal.pos = g.pos; goal.entity = g.entity; locateRoad(); }
        }
    } else {
        if (!lostAt) lostAt = F.now;
        if (F.now - lostAt > 1200) { if (cfg.keepGoing && F.mission) { letGo(); enter(St::Waiting); doneBlip = 0; } else stop("Nothing left to drive to."); }
    }
}

void begin() {
    veh = F.veh;
    Hash m = N::GET_ENTITY_MODEL(veh);
    ride = N::IS_THIS_MODEL_A_PLANE(m) ? Ride::Plane : N::IS_THIS_MODEL_A_HELI(m) ? Ride::Heli : N::IS_THIS_MODEL_A_BOAT(m) || N::IS_THIS_MODEL_A_JETSKI(m) ? Ride::Boat : N::IS_THIS_MODEL_A_TRAIN(m) ? Ride::Other : Ride::Road;
    if (ride == Ride::Other) { st = St::Off; ui::say("CAN'T DRIVE THIS", "Try a car, bike, boat or aircraft."); return; }
    if (ride != Ride::Road && goal.kind == Kind::Cruise) { st = St::Off; ui::say("ROADS ONLY", "Driving around only works in a car or on a bike."); return; }
    if (ride == Ride::Plane && flight::onGround(veh) && !flight::canTaxi(goal.pos)) { st = St::Off; ui::say("TAKE OFF FIRST", "Then I can fly you there and land."); return; }
    takeWheel();
    lostAt = 0; noted = false; buddyAt = F.now; doneBlip = 0;
    goal.roadKnown = false; goal.offRoad = 0;
    if (goal.kind != Kind::Cruise) locateRoad();
    enter(St::Driving);
}
}  // namespace

int limitAt(Vec3 p, float* mps) {
    int density = 0, f = 0;
    if (!N::GET_VEHICLE_NODE_PROPERTIES(p.x, p.y, p.z, &density, &f)) { *mps = 15.6f; return 0; }
    bool city = N::GET_HASH_OF_MAP_AREA_AT_COORDS(p.x, p.y, p.z) == 0xEEC15169u;
    *mps = f & Road::Highway ? 29.1f : f & (Road::OffRoad | Road::SwitchedOff) ? 9.f : city ? 15.6f : 22.4f;   // 65, 20, 35 and 50 mph
    return f;
}

void reset() { st = St::Off; goal = {}; veh = 0; halted = false; signal = 0; taskHash = 0; sizes.clear(); course::reset(); flight::reset(); weave::forget(); handAt = 0; blocker = passing = 0; passUntil = 0; doneBlip = 0; hornAt = 0; why.clear(); }
bool on() { return st != St::Off && st != St::Waiting; }
bool waiting() { return st == St::Waiting; }

void start(Goal g) {
    if (g.kind == Kind::None) { ui::openMenu(); return; }
    if (st != St::Off) letGo();
    goal = g;
    if (F.veh) {
        if (!F.driver) { st = St::Off; ui::say("YOU'RE A PASSENGER", "Sit in the driver's seat first."); return; }
        begin();
        return;
    }
    Vehicle v = N::GET_PLAYERS_LAST_VEHICLE();
    if (v && N::DOES_ENTITY_EXIST(v) && N::IS_VEHICLE_DRIVEABLE(v, false) && N::IS_VEHICLE_SEAT_FREE(v, -1, false) && flat(N::GET_ENTITY_COORDS(v, true), F.pos) < 60) {
        veh = v; ride = Ride::Road;
        N::TASK_ENTER_VEHICLE(F.me, v, 20000, -1, 2.f, 1, nullptr);
        handsOff = false; touchAt = 0;
        enter(St::Boarding);
    } else { st = St::Off; ui::say("NO CAR", "Get in something first."); }
}

void toggle() {
    if (st == St::Off || st == St::Waiting) start(places::pick());
    else stop("You're driving.");
}

void stop(const char* reason, bool quiet) {
    if (st == St::Off) return;
    if (st != St::Waiting) letGo();
    st = St::Off;
    if (!quiet) ui::say("AUTOPILOT OFF", reason ? reason : "");
}

void interrupt() {   // a cutscene or similar: let go, but remember we were on a mission run
    if (st == St::Off || st == St::Waiting) return;
    bool resume = goal.kind == Kind::Objective && cfg.keepGoing && F.mission;
    letGo();
    if (resume) { enter(St::Waiting); doneBlip = 0; } else st = St::Off;
}

void settingsChanged() { if (on() && ride == Ride::Road) N::SET_DRIVER_AGGRESSIVENESS(F.me, cfg.cutIn ? 1.f : 0.3f); if (on() && ride != Ride::Road) taskHash = 0; planAt = 0; if (!cfg.signals && on()) setSignal(0); if (on()) N::SET_CINEMATIC_MODE_ACTIVE(cfg.cinematic); }

void update() {
    if (st == St::Off) return;
    if (st == St::Waiting) {   // between objectives: the player has full control until there is somewhere new to go
        if (!F.mission || !cfg.keepGoing) { st = St::Off; return; }
        if (F.veh && (held(C::Gas) || held(C::Brake) || std::fabs(N::GET_CONTROL_NORMAL(0, C::Steer)) > 0.35f) && F.now - since > 700) { st = St::Off; return; }
        Goal g;
        if (F.now - since > 1500 && F.driver && places::objective(g) && (g.blip != doneBlip || flat(g.pos, donePos) > 25) && flat(g.pos, F.pos) > 12) {
            goal = g; ui::say("NEXT OBJECTIVE", "Still driving."); begin();
        }
        return;
    }
    if (st == St::Boarding) {
        bool moving = std::fabs(N::GET_CONTROL_NORMAL(0, C::MoveLR)) + std::fabs(N::GET_CONTROL_NORMAL(0, C::MoveUD)) > 0.5f;
        if (!moving) handsOff = true;
        if (F.driver && F.veh) begin();
        else if (F.now - since > 20000 || (moving && handsOff)) { N::CLEAR_PED_TASKS(F.me); st = St::Off; ui::say("AUTOPILOT OFF", moving ? "" : "Couldn't get to the car."); }
        return;
    }
    if (F.veh != veh || !F.driver) { stop("You left the driver's seat."); return; }
    if (N::IS_CONTROL_JUST_PRESSED(0, C::Exit) || N::IS_DISABLED_CONTROL_JUST_PRESSED(0, C::Exit)) {
        bool fast = F.speed > 7; Vehicle v = veh;
        stop(nullptr, true);
        N::TASK_LEAVE_VEHICLE(F.me, v, fast ? 4160 : 0);
        return;
    }
    if (st != St::Arriving && takenOver()) { stop("You're driving."); return; }
    if (!N::IS_VEHICLE_DRIVEABLE(veh, false) && (ride != Ride::Plane || flight::rolling() || N::IS_ENTITY_DEAD(veh, false))) { stop("The engine's had it."); return; }   // a plane with a dead engine can still be glided in
    if (st == St::Arriving) {
        if (F.speed < 0.35f || F.now - since > 5000) {
            bool mission = goal.kind == Kind::Objective && F.mission && cfg.keepGoing;
            letGo();
            if (mission) { doneBlip = goal.blip; donePos = goal.pos; enter(St::Waiting); }
            else { st = St::Off; ui::say("YOU'RE HERE", goal.name); }
        }
        return;
    }
    refreshGoal();
    if (!on()) return;
    if (goal.kind != Kind::Cruise && F.now - distAt > 1000) {
        distAt = F.now;
        float d = ride == Ride::Road ? N::CALCULATE_TRAVEL_DISTANCE_BETWEEN_POINTS(F.pos.x, F.pos.y, F.pos.z, goal.pos.x, goal.pos.y, goal.pos.z) : 1e6f;
        travel = d > 0 && d < 99000 ? d : flat(goal.pos, F.pos);
    }
    if (ride == Ride::Road) onRoad();
    else { why.clear(); if (ride == Ride::Boat) afloat(); else flying(); }
}

Status status() {
    Status s;
    s.speed = F.speed; s.limit = ride == Ride::Road ? limit : 0;
    if (st == St::Boarding) { s.title = "Getting in"; return s; }
    if (st == St::Waiting) { s.title = "Your turn"; s.line = "I'll drive on when there's a new objective"; return s; }
    s.title = goal.kind == Kind::Cruise ? "Driving around" : goal.name;
    if (st == St::Arriving) s.line = "Pulling up";
    else if (st == St::Reversing) s.line = "Backing up";
    else if (!why.empty()) s.line = why;
    else if (goal.kind != Kind::Cruise) {
        char b[64]; bool metric = N::SHOULD_USE_METRIC_MEASUREMENTS();
        float unit = metric ? travel / 1000 : travel / 1609.34f;
        int secs = int(travel / clampv(F.speed, 9.f, 60.f));
        if (unit < 0.1f) std::snprintf(b, sizeof b, metric ? "%d m" : "%d ft", int(metric ? travel : travel * 3.28f) / 10 * 10);
        else std::snprintf(b, sizeof b, secs >= 60 ? "%.1f %s, about %d min" : "%.1f %s, under a minute", double(unit), metric ? "km" : "mi", (secs + 30) / 60);
        s.line = b;
    }
    s.good = s.limit <= 0 || s.speed < s.limit + 1.5f;
    return s;
}
}  // namespace driver
