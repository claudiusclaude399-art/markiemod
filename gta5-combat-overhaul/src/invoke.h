// Typed calls into the game through ScriptHookV's native bridge.
#pragma once
#include "core.h"
#include <type_traits>

namespace bridge {
void init(uint64_t hash);
void push(uint64_t value);
uint64_t* call();
}

struct NVec3 { float x; uint32_t p0; float y; uint32_t p1; float z; uint32_t p2; };  // the game's padded vector
inline Vec3 toVec(const NVec3& v) { return {v.x, v.y, v.z}; }

template <class T> inline uint64_t encodeArg(T v) {
    static_assert(sizeof(T) <= 8);
    uint64_t r = 0;
    if constexpr (std::is_same_v<T, bool>) r = v ? 1 : 0;
    else std::memcpy(&r, &v, sizeof v);
    return r;
}

template <class R, class... A> inline R invoke(uint64_t hash, A... args) {
    bridge::init(hash);
    (bridge::push(encodeArg(args)), ...);
    uint64_t* r = bridge::call();
    if constexpr (std::is_same_v<R, void>) { (void)r; return; }
    else if constexpr (std::is_same_v<R, bool>) return r && *reinterpret_cast<int*>(r) != 0;
    else if constexpr (std::is_same_v<R, Vec3>) return r ? toVec(*reinterpret_cast<NVec3*>(r)) : Vec3{};
    else { R out{}; if (r) std::memcpy(&out, r, sizeof out); return out; }
}
