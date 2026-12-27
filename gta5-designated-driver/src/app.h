// Designated Driver: shared types and the interfaces between the parts.
#pragma once
#include "natives.gen.h"
#include <string>
#include <vector>

using Vehicle = int; using Blip = int;

// ---- settings (DesignatedDriver.ini). Everything that breaks a rule is off until the player turns it on.
struct Config {
    int  speeding = 0;         // 0 keep to the limit, 1 a little over, 2 a lot over, 3 flat out
    bool cutIn = false;        // cut through gaps in traffic
    bool breakRules = false;   // run red lights, use the wrong side
    bool keepGoing = true;     // carry on to the next mission objective
    bool unstick = true;       // put a hopelessly stuck car back on the road
    bool signals = true;
    bool hud = true;
    bool cinematic = false;
    int  key = 0x4A;           // J
    bool introDone = false;
    static std::string path;
    void load(); void save() const; void parse(const std::string&); std::string serialize() const;
};
extern Config cfg;
void logLine(const char* fmt, ...);

namespace C {   // control ids
enum : int { MoveLR = 30, MoveUD = 31, CharWheel = 19, Phone = 27, Steer = 59, Gas = 71, Brake = 72, Exit = 75, Handbrake = 76, Headlight = 74, RadioWheel = 85,
             ThrottleUp = 87, ThrottleDown = 88, YawL = 89, YawR = 90, Roll = 107, Pitch = 110,
             FeDown = 187, FeUp = 188, FeLeft = 189, FeRight = 190, FeAccept = 201, FeCancel = 202, FeLB = 205 };
}
namespace Road {   // path node properties
enum : int { OffRoad = 1, SwitchedOff = 8, Tunnel = 16, Highway = 64, Junction = 128, Light = 256, GiveWay = 512 };
}
namespace Drive {  // driving flags
enum : int { StopForCars = 1, StopForPeople = 2, Swerve = 4, AroundParked = 8, AroundPeople = 16, AroundObjects = 32, StopAtLights = 128, WrongWay = 512,
             ShortcutLinks = 262144, ChangeLanes = 524288, SwitchedOffRoads = 2097152 };
}

struct Frame {
    Player player = 0; Ped me = 0; Vehicle veh = 0;   // veh only while sitting in it
    Vec3 pos, vel; float speed = 0, heading = 0;      // of the vehicle when there is one
    int now = 0; float dt = 0.016f; bool keyboard = true, driver = false, mission = false;
};
extern Frame F;

enum class Kind { None, Waypoint, Objective, Cruise };
struct Goal {
    Kind kind = Kind::None;
    Vec3 pos;               // z is 0 while unknown
    Blip blip = 0; Entity entity = 0;
    std::string name;
    Vec3 road; float offRoad = 0; bool roadKnown = false;   // nearest drivable point and how far the goal is from it
};

namespace places {          // what is on the map
struct Place { std::string name; Vec3 pos; Blip blip = 0; bool mission = false; float dist = 0; };
void reset(); void update();
bool waypoint(Vec3& at);
bool objective(Goal& g);    // what the current mission points at
Goal pick();                // where the drive key should go
std::vector<Place> list();  // for the menu
Goal choose(const Place& p);
}

namespace driver {
void reset(); void update();
void toggle();                              // the drive key
void start(Goal g);
void stop(const char* why, bool quiet = false);
void interrupt();                           // cutscene, character switch and so on
void settingsChanged();
bool on(); bool waiting();
struct Status { std::string title, line; float speed = 0, limit = 0; bool good = true; };
Status status();
int limitAt(Vec3 p, float* mps);            // the speed limit used for a spot; returns its road flags
}

struct Body { Entity e = 0; Vec3 pos, vel; float heading = 0, w = 1, l = 2; bool person = false; };   // something solid on the road; w and l are half sizes
namespace course {          // the road ahead, as a line to measure against
struct On { float s = 0, d = 0, h = 0, curve = 0; };   // metres along it, metres left of it, its heading and curve there
bool update(int slot, bool routed); void reset();
On locate(Vec3 p); Vec3 at(float s, float d);
const std::vector<Vec3>& points();
bool firm();                // false when all we have is the way we are pointing
float open();               // metres until it turns off
float shifted();            // how far the line has moved sideways under us since last asked
}
namespace weave {           // cutting through traffic with our own hands on the wheel
struct Choice { bool ok = false, clear = false, boxed = false; float speed = 0, gain = 0, shift = 0; };   // gain: metres won over staying put; boxed: no room to be handed back yet
void reset(); void forget();
bool usable(); bool on(); bool byStick();
Choice choose(const std::vector<Body>& bodies, float w, float l, float cap, bool wrongSide);
void take(); void release();
bool steer(float target);
}

namespace flight {          // planes: getting there, landing and taxiing
enum class Result { Busy, Here, Landed, Failed };
constexpr float kTaxi = 230;   // metres we will taxi at most
void reset();
const char* begin(Vehicle v, Vec3 to, Entity chase, bool waypoint);   // the airfield it will land at, or null when it will not
bool onGround(Vehicle v); bool canTaxi(Vec3 to); bool rolling();
float fromStrip();          // how far the goal is from the runway we picked
void retarget(Vec3 to, Entity chase);
Result update();
const std::string& status();
}

namespace ui {
void reset(); void key(int vk, bool down);
void poll(); void draw();
void say(const std::string& title, const std::string& sub);
void openMenu(); bool menuOpen(); bool pedalKeys();
}

// ---- pure maths, kept apart so it can be tested on its own
namespace plan {
// Fastest speed from which we can still stop behind something `gap` metres ahead doing `lead` m/s,
// allowing `react` seconds before the brakes bite and braking at `b` m/s2.
inline float follow(float gap, float lead, float b = 3.0f, float react = 0.7f, float standoff = 3.0f) {
    float g = gap - standoff;
    if (g <= 0) return std::fmax(0.f, lead - 1.f);   // too close: let the gap open again
    return -b * react + std::sqrt(b * b * react * react + lead * lead + 2 * b * g);
}
inline float slowTo(float dist, float v, float b = 2.4f) { return std::sqrt(v * v + 2 * b * std::fmax(0.f, dist)); }
inline float corner(float radius, float grip) { return std::sqrt(grip * radius); }
}

void tick(); void resetAll();
