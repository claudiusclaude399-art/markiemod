// Basic types, vector maths and small helpers shared by everything.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

using Ped = int; using Entity = int; using Player = int; using Cam = int; using Hash = uint32_t;

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(Vec3 o) const { return x * o.x + y * o.y + z * o.z; }
    float len() const { return std::sqrt(dot(*this)); }
    Vec3 flat() const { return {x, y, 0}; }
    Vec3 norm() const { float l = len(); return l > 1e-5f ? *this * (1 / l) : Vec3{}; }
};

constexpr float kDeg = 57.2957795f;
template <class T> constexpr T clampv(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// GTA headings: 0 is +Y, counter-clockwise positive.
inline Vec3 headingDir(float deg) { float r = deg / kDeg; return {-std::sin(r), std::cos(r), 0}; }
inline float dirHeading(Vec3 d) { return std::atan2(-d.x, d.y) * kDeg; }
inline float wrapDeg(float a) { a = std::fmod(a + 180.f, 360.f); return (a < 0 ? a + 360.f : a) - 180.f; }
inline Vec3 leftOf(Vec3 d) { return {-d.y, d.x, 0}; }

constexpr Hash joaat(const char* s) {
    Hash h = 0;
    for (; *s; ++s) {
        char c = *s >= 'A' && *s <= 'Z' ? char(*s + 32) : *s;
        h += uint8_t(c); h += h << 10; h ^= h >> 6;
    }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

struct Rng {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return float(next() >> 8) / 16777216.f; }
    float range(float a, float b) { return a + (b - a) * f(); }
    int upto(int n) { return n > 0 ? int(next() % uint32_t(n)) : 0; }
    bool chance(float p) { return f() < p; }
};
extern Rng rng;
