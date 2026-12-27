// Shared runtime state and the interfaces between the plugin's parts.
#pragma once
#include "audio.h"
#include "config.h"
#include "natives.gen.h"
#include "styles.h"

// ---- controls (GTA input ids)
namespace C {
enum : int { MoveLR = 30, MoveUD = 31, Sprint = 21, Jump = 22, Attack = 24, Aim = 25, Cover = 44, Reload = 45, Context = 51,
             Light = 140, Heavy = 141, Alternate = 142, Block = 143, Attack2 = 257, Melee1 = 263, Melee2 = 264,
             FeDown = 187, FeUp = 188, FeLeft = 189, FeRight = 190, FeAccept = 201, FeCancel = 202, FeLB = 205, FeRS = 210,
             CursorX = 239, CursorY = 240, CursorAccept = 237 };
}
// ---- bones (skeleton ids) and ragdoll components
namespace B {
enum : int { Head = 0x796E, Neck = 0x9995, Chest = 0x60F2, Belly = 0x5C01, Pelvis = 0x2E28, LHand = 0x49D9, RHand = 0xDEAD,
             LFoot = 0x3779, RFoot = 0xCC4D, LElbow = 0xEEEB, RElbow = 0x6E5C, LShin = 0xF9BB, RShin = 0x9000,
             LThigh = 0xE39F, RThigh = 0xCA72 };
}
namespace RC { enum : int { Pelvis = 0, LShin = 2, RShin = 5, Chest = 10, Head = 20 }; }

// ---- per-frame snapshot
struct Frame {
    Player player = 0;
    Ped me = 0;
    Vec3 pos;
    float heading = 0;
    int now = 0;       // game clock, ms (slows with slow motion)
    double real = 0;   // wall clock, ms
    float dt = 0.016f; // game seconds since last frame
    float rdt = 0.016f;
    bool firstPerson = false, keyboard = true;
    Hash weapon = 0;
    WeaponKind kind = WeaponKind::Fists;
    int who = 3;       // 0 Franklin, 1 Michael, 2 Trevor, 3 anyone else
    const Style* style = nullptr;
};
extern Frame F;

double wallMs();       // platform layer

// ---- animation
namespace anim {
void reset();
void stream();                       // request every dictionary, a few at a time
bool ready(const char* dict);
Clip resolve(Clip c);                // first-person variant or a safe fallback; empty when nothing is loaded
void release();
}

// How a clip is performed. Strikes coil, whip into contact and drag out of it; reactions snap back and settle.
enum class Feel : uint8_t { Plain, Strike, Reaction };
float contactPhase(const char* clip);             // where in the clip the blow lands; learned from real hits
void learnContact(const char* clip, float phase);

struct ClipRun {
    Ped ped = 0;
    Clip clip{};
    float dur = 1, phase = 0, base = 1, applied = -1;
    int t0 = 0, mode = 0;
    bool active = false, seen = false, struck = false;
    double freezeUntil = 0;
    Feel feel = Feel::Plain;
    int heft = 0;                    // 0 light .. 3 launch
    float hitAt = 0.3f, struckAt = -1;
    bool start(Ped p, Clip c, float rate, float blendIn = 8, float blendOut = -4, int flags = 0, float from = 0);
    ClipRun& as(Feel f, Weight w) { feel = f; heft = int(w); return *this; }
    void update();
    void freeze(int realMs);         // hit-stop
    void stop(float blend = -8);
    int age() const { return F.now - t0; }
};

// ---- strikes: contact is found from the attacker's moving bones, not from hand-typed timings
enum class Region : uint8_t { Head, Body, Legs };
struct Contact { int bone = 0; Vec3 pos, dir; float speed = 0; Region region = Region::Body; float side = 0; bool touch = false; };

struct StrikeTracker {
    static constexpr int kLimbs = 9;
    struct Limb { Vec3 p; float ext = 0, ext0 = 0, maxExt = 0, maxV = 0; } limb[kLimbs];
    Ped atk = 0;
    bool primed = false;
    double quietUntil = 0;
    void begin(Ped a);
    bool update(Ped vic, float phase, float reach, Contact& out);
};

// ---- fighters around the player
enum class FS : uint8_t { Free, Approach, Circle, Windup, Strike, Recover, React, Broken, Down, Dodge, Leaving, Grabbed };
enum class Persona : uint8_t { Brawler, Brute, Boxer, Coward };

struct Fighter {
    Ped ped = 0;
    bool controlled = false, hostile = false, provoked = false, mission = false, deadSeen = false, heavyNext = false, stepping = false;
    FS st = FS::Free;
    int t0 = 0, until = 0;
    Persona persona = Persona::Brawler;
    float poise = 60, maxPoise = 60;
    int poiseAt = 0, hits = 0, hitsAt = 0, bruise = 0, nextAttack = 0, flipAt = 0, chatAt = 0, taskAt = 0, guardAt = 0;
    int angryAt = 0;       // hostility outlives the moments when the game itself no longer reports a fight
    int combo = 0;         // blows still to come in this flurry
    bool asked = false;    // already decided whether to stop and watch
    float circle = 1;
    ClipRun run;
    StrikeTracker trk;
    Move mv;
    Clip loop{};
    Vec3 walkFrom; int walkAt = 0; float lunge = 0;
    int bowlUntil = 0;
    Vec3 push;             // ground still to be given after a hit
};

namespace roster {
constexpr int kMax = 24;
extern Fighter list[kMax];
void reset();
void update();
Fighter* find(Ped p);
Fighter* get(Ped p);                 // find or add
int hostileCount(float radius);
bool witnessed(float radius);        // somebody uninvolved is close enough to have seen it
}

// ---- hits
struct HitSpec {
    Ped atk = 0, vic = 0;
    Contact c;
    float dmg = 8, poise = 14;
    Weight weight = Weight::Light;
    uint8_t flags = 0;
    Clip react{};
    bool ground = false;
    bool sure = false;     // cannot be guarded or slipped
    bool paired = false;   // the victim is already playing the matching half of a two-person move
};
enum class HitResult : uint8_t { None, Dodged, Parried, Blocked, Landed, Broke, Killed };
HitResult applyHit(const HitSpec& h);
void knockdown(Ped p, Vec3 dir, float power, int component, int ms, bool stagger);
bool pedUsable(Ped p);               // exists, alive, human, on foot
bool pedDown(Ped p);
bool nudge(Ped p, Vec3 step);          // short collision-checked move; false when something is in the way

// ---- effects
namespace fx {
void reset();
void update();
void stopAll();
void sound(Snd s, Vec3 at, float gain = 1, float pitch = 1);
void ui(Snd s, float gain = 1);
void shake(float amount);
void rumble(int ms, int strength);
void slowmo(float scale, int realMs, int easeMs = 160);
void impact(Ped vic, const Contact& c, Weight w, uint8_t flags, bool blocked);
void dust(Vec3 at, float scale);
void parryFlash(Vec3 at);
void wallSlam(Vec3 at);
void bruise(Fighter& f, Region r);
void screen(const char* name, int ms);
void suppress(float amount);         // incoming fire pressure, 0..1
void finisherCam(Ped a, Ped v);
void endFinisherCam();
void cutFinisherCam();               // hard cut to a low, close angle for the last blow
bool camActive();
}

// ---- parts
namespace melee {
void reset();
void update();
void release();
bool engaged();
bool busy();
float adrenaline();
void addAdrenaline(float v);
Ped target();
HitResult defend(const HitSpec& h, Fighter* attacker);  // an enemy strike reached the player
void onKill(Ped vic, const HitSpec& h);
bool finisherReady();
int rhythm();
}
namespace ai { void reset(); void update(); void release(Fighter& f, bool resume); void onHit(Fighter& f, const HitSpec& h, HitResult r); void provoke(Fighter& f); void threaten(Ped p, Weight w); void scare(Vec3 at, float radius, int ms, float fleeChance); }
namespace crowd { void reset(); void update(); void release(); void drop(Ped p); void gasp(bool death); }
namespace guns { void reset(); void update(); }
namespace ui {
void reset();
void key(int vk);                    // called from the window thread
void pollKeys();
void pauseStrip();
void menu();
bool menuOpen();
void hud();
void banner(const char* title, const char* sub);
void toggle();
}

void tick();                         // one frame of the whole plugin
void resetAll();
void shutdownEffects();              // undo every change made to the game
