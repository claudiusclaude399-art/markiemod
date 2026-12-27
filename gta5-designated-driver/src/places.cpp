// Reads the map: the waypoint, what the mission wants, mission starts and useful places.
#include "app.h"
#include <algorithm>

namespace places {
namespace {
struct Mark { Blip blip; int sprite, colour; Vec3 pos; bool route; };
std::vector<Mark> marks, sweep;   // last complete pass, and the one in progress
int sprite = 0;
bool wpOn = false, wpStale = false, wasMission = false;
Vec3 wpAt;
constexpr int kWaypointSprite = 8, kSprites = 960, kPerFrame = 60;

struct Label { int sprite; const char* name; };
const Label kMissions[] = {
    {66, "Strangers and Freaks"}, {76, "Simeon"}, {77, "Lester"}, {78, "Michael"}, {79, "Trevor"}, {80, "Jewel store job"}, {84, "Rampage"}, {86, "Lamar"}, {88, "Franklin"},
    {96, "Heist"}, {104, "Heist"}, {105, "Heist"}, {106, "FIB"}, {107, "Heist"}, {118, "Heist"}, {112, "Exile"}, {120, "Solomon"}, {123, "Exile"}, {124, "Michael"}, {149, "Nigel"},
    {206, "Epsilon"}, {207, "Devin"}, {208, "Trevor"}, {209, "Trevor"}, {210, "Franklin"}, {211, "Franklin"}, {214, "Franklin"}, {293, "Simeon"}, {352, "Martin Madrazo"},
    {355, "Devin"}, {363, "Heist setup"}, {381, "Barry"}, {382, "Dom"}, {383, "Mary-Ann"}, {384, "Cletus"}, {385, "Josh"}, {386, "Minute"}, {387, "Omega"}, {388, "Tonya"},
    {389, "Paparazzo"}, {400, "Abigail"}, {428, "Heist"}};
const Label kServices[] = {{40, "Safehouse"}, {72, "Los Santos Customs"}, {110, "Ammu-Nation"}, {73, "Clothes shop"}, {71, "Barber"}, {75, "Tattoo parlour"}, {52, "Store"}, {100, "Car wash"}, {357, "Garage"}};

float flatDist(Vec3 a, Vec3 b) { return (a - b).flat().len(); }

// How likely a marker is to be "go here now". Missions use yellow for places, blue for people and vehicles, green for pickups, red for enemies.
int weight(const Mark& m) {
    if (m.sprite == kWaypointSprite) return 0;
    int w = m.route ? 100 : 0;
    if (F.mission && (m.sprite == 1 || m.route)) switch (m.colour) {
        case 5: case 60: case 66: case 70: case 71: case 73: w += 50; break;
        case 3: case 54: case 57: case 67: case 68: case 74: case 77: w += 40; break;
        case 2: case 25: case 69: w += 30; break;
        case 1: case 49: case 59: case 75: case 76: w += 20; break;
        default: break;
    }
    return w;
}
}  // namespace

void reset() { marks.clear(); sweep.clear(); sprite = 0; wpOn = wpStale = wasMission = false; }

void update() {
    if (F.mission && !wasMission) wpStale = wpOn;   // a waypoint left over from before the mission no longer comes first
    wasMission = F.mission;
    bool was = wpOn; Vec3 before = wpAt;
    Blip w = N::IS_WAYPOINT_ACTIVE() ? N::GET_FIRST_BLIP_INFO_ID(kWaypointSprite) : 0;
    wpOn = w && N::DOES_BLIP_EXIST(w);
    if (wpOn) wpAt = N::GET_BLIP_INFO_ID_COORD(w);
    if (!wpOn || !was || flatDist(before, wpAt) > 2) wpStale = wpStale && was && wpOn && flatDist(before, wpAt) <= 2;

    for (int i = 0; i < kPerFrame && sprite < kSprites; ++i, ++sprite) {
        int guard = 0;
        for (Blip b = N::GET_FIRST_BLIP_INFO_ID(sprite); b && N::DOES_BLIP_EXIST(b) && guard < 200; b = N::GET_NEXT_BLIP_INFO_ID(sprite), ++guard) {
            if (N::GET_BLIP_INFO_ID_DISPLAY(b) == 0) continue;
            Entity e = N::GET_BLIP_INFO_ID_ENTITY_INDEX(b);
            if (e && (e == F.me || e == F.veh)) continue;
            sweep.push_back({b, sprite, N::GET_BLIP_COLOUR(b), N::GET_BLIP_COORDS(b), N::DOES_BLIP_HAVE_GPS_ROUTE(b)});
        }
    }
    if (sprite >= kSprites) { marks.swap(sweep); sweep.clear(); sprite = 0; }
}

bool waypoint(Vec3& at) { if (wpOn) at = wpAt; return wpOn; }

bool objective(Goal& g) {
    const Mark* best = nullptr; float bestScore = 0;
    for (const Mark& m : marks) {
        int w = weight(m);
        if (!w || !N::DOES_BLIP_EXIST(m.blip)) continue;
        float score = float(w) + 9.f / (1 + flatDist(m.pos, F.pos) / 200);   // nearest wins between equals
        if (score > bestScore) { bestScore = score; best = &m; }
    }
    if (!best) return false;
    g = {};
    g.kind = Kind::Objective; g.blip = best->blip; g.name = "Mission objective";
    Entity e = N::GET_BLIP_INFO_ID_ENTITY_INDEX(best->blip);
    g.entity = e && N::DOES_ENTITY_EXIST(e) ? e : 0;
    g.pos = N::GET_BLIP_COORDS(best->blip);
    return true;
}

Goal pick() {
    Goal g; Vec3 at;
    bool wp = waypoint(at), ob = objective(g);
    if (ob && (!wp || (F.mission && wpStale))) return g;
    if (wp) { g = {}; g.kind = Kind::Waypoint; g.pos = at; g.name = "Waypoint"; return g; }
    if (!F.mission) for (const Place& p : list()) if (p.mission) return choose(p);   // nearest mission start
    return {};
}

std::vector<Place> list() {
    std::vector<Place> out;
    for (const Label& l : kMissions) for (const Mark& m : marks)
        if (m.sprite == l.sprite && !F.mission) out.push_back({std::string("Mission: ") + l.name, m.pos, m.blip, true, flatDist(m.pos, F.pos)});
    std::sort(out.begin(), out.end(), [](const Place& a, const Place& b) { return a.dist < b.dist; });
    if (out.size() > 8) out.resize(8);
    for (const Label& l : kServices) {
        const Mark* near = nullptr;
        for (const Mark& m : marks) if (m.sprite == l.sprite && (!near || flatDist(m.pos, F.pos) < flatDist(near->pos, F.pos))) near = &m;
        if (near) out.push_back({l.name, near->pos, near->blip, false, flatDist(near->pos, F.pos)});
    }
    return out;
}

Goal choose(const Place& p) {   // set a normal waypoint, so the route shows on the map as if you had picked it yourself
    N::SET_NEW_WAYPOINT(p.pos.x, p.pos.y);
    Goal g; g.kind = Kind::Waypoint; g.pos = p.pos; g.name = p.name;
    return g;
}
}  // namespace places
