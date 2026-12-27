// Fighting styles and weapon move sets. Pure data: every clip named here ships with the game.
#pragma once
#include "core.h"
#include <initializer_list>

struct Clip {
    const char* dict = nullptr; const char* name = nullptr;
    explicit operator bool() const { return dict != nullptr; }
};

namespace D {
constexpr const char* Core = "melee@unarmed@streamed_core";
constexpr const char* Var = "melee@unarmed@streamed_variations";
constexpr const char* Fps = "melee@unarmed@streamed_core_fps";
constexpr const char* Psycho = "melee@unarmed@streamed_core_psycho";
constexpr const char* Wild = "anim@ingame@melee@unarmed@streamed_core_zombie";
constexpr const char* WildVar = "anim@ingame@melee@unarmed@streamed_variations_zombie";
constexpr const char* Taunt = "melee@unarmed@streamed_taunts";
constexpr const char* Crowd = "melee@unarmed@streamed_background";
constexpr const char* Stealth = "melee@unarmed@streamed_stealth";
constexpr const char* Foot = "move_strafe_melee_unarmed";
constexpr const char* Large = "melee@large_wpn@streamed_core";
constexpr const char* LargeVar = "melee@large_wpn@streamed_variations";
constexpr const char* Small = "melee@small_wpn@streamed_core";
constexpr const char* SmallVar = "melee@small_wpn@streamed_variations";
constexpr const char* Knife = "melee@knife@streamed_core";
constexpr const char* KnifeVar = "melee@knife@streamed_variations";
}

enum class Weight : uint8_t { Light, Medium, Heavy, Launch };
enum MoveFlag : uint8_t { MF_NONE = 0, MF_UNBLOCKABLE = 1, MF_ARMOR = 2, MF_SWEEP = 4, MF_KICK = 8, MF_BLADE = 16, MF_WEAPON = 32 };

struct Move {
    Clip clip;             // attacker
    Clip hit;              // matching victim reaction, optional
    float dmg = 8, poise = 14;
    Weight weight = Weight::Light;
    float rate = 1;        // playback speed before style and rhythm bonuses
    float cancel = 0.62f;  // phase after which the next move can start even on a miss
    uint8_t flags = MF_NONE;
};

struct Takedown { Clip atk, vic; float dist = 1.0f; const char* wound = "MTD_melee_face_jaw"; float rate = 1; };

// One beat of a choreographed finisher: both performers' clips, the gap between them, and the phase to cut on.
struct Beat { Clip atk, vic; float rate = 1, gap = 1, out = 0.5f; Weight weight = Weight::Medium; };
struct Routine { Beat beat[5]; int n = 0; const char* wound = "MTD_melee_face_jaw"; };

template <class T> struct Span {
    const T* p = nullptr; int n = 0;
    constexpr Span() = default;
    template <int N> constexpr Span(const T (&a)[N]) : p(a), n(N) {}
    const T& operator[](int i) const { return p[((i % n) + n) % n]; }
    const T* begin() const { return p; }
    const T* end() const { return p + n; }
};

struct TurnSet { Clip left, right, back; uint8_t flags = MF_NONE; };   // attacks thrown at someone beside or behind you

struct MoveSet {
    Span<Move> chain;      // the light string, in order
    Span<Move> heavy;
    Move gap, runner;      // closing distance, sprinting
    Span<Move> ground;
    Span<Takedown> front, rear;
    TurnSet turn;
    Span<Move> alt;        // a second string that takes turns with the first
    Span<Routine> routines;
    const Span<Move>& string(int which) const { return (which & 1) && alt.n ? alt : chain; }
};

enum StyleId : int { Southside = 0, OldGuard = 1, Badlands = 2, Crossfire = 3 };

struct Style {
    StyleId id;
    const char *name, *tagline;
    uint8_t r, g, b;
    MoveSet set;
    float speed, dmg, poise, taken;     // multipliers
    int parryMs, dodgeMs;               // timing windows
    float dodgeDist;
    float recoil, suppression;          // gunplay multipliers
    Clip intro, victory;
};

const Style& styleOf(int id);

enum class WeaponKind : uint8_t { Fists, Large, Small, Blade, Gun, Other };
const MoveSet* weaponSet(WeaponKind k);          // null for fists
WeaponKind weaponKind(Hash weapon, Hash group);

extern const char* const kPlayerDicts[];         // streamed while the plugin runs
extern const int kPlayerDictCount;
