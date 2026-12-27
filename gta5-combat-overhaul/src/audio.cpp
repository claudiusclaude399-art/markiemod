#include "audio.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>

namespace audio {
namespace {
constexpr float kPi = 3.14159265f;
constexpr int kMaxVar = 4, kVoices = 24;
std::vector<float> bank[int(Snd::Count)][kMaxVar];
int bankCount[int(Snd::Count)];

struct Voice { const std::vector<float>* s = nullptr; float pos = 0, step = 1, l = 0, r = 0; };
Voice voices[kVoices];
std::mutex lock;
std::atomic<float> masterGain{0.8f};

struct Noise { Rng r; float operator()() { return r.f() * 2 - 1; } };
struct LowPass { float z = 0; float operator()(float x, float hz) { float a = 1 - std::exp(-2 * kPi * hz / kRate); return z += a * (x - z); } };
struct HighPass { LowPass lp; float operator()(float x, float hz) { return x - lp(x, hz); } };
struct BandPass {  // state-variable filter
    float lo = 0, bd = 0;
    float operator()(float x, float hz, float q) {
        float f = 2 * std::sin(kPi * hz / kRate);
        lo += f * bd; float hi = x - lo - bd / q; bd += f * hi;
        return bd;
    }
};

float decay(float t, float tau) { return std::exp(-t / tau); }

void finish(std::vector<float>& v, float peak) {
    float m = 1e-6f;
    for (float x : v) m = std::fmax(m, std::fabs(x));
    for (float& x : v) x = std::tanh(x / m * 1.4f) / std::tanh(1.4f) * peak;
    int fade = std::min<int>(int(v.size()), kRate / 100);
    for (int i = 0; i < fade; ++i) v[v.size() - 1 - i] *= float(i) / fade;
}

// A body hit is three layers: a falling low thump, a mid "meat" band, and a short skin slap.
std::vector<float> impact(uint32_t seed, float secs, float hz0, float hz1, float thump, float meat, float slap, float peak) {
    std::vector<float> v(size_t(secs * kRate));
    Noise n; n.r.s = seed * 2654435761u + 77;
    BandPass mid; HighPass hp; LowPass soft;
    float ph = 0, midHz = n.r.range(280, 460), slapHz = n.r.range(1700, 2600);
    for (size_t i = 0; i < v.size(); ++i) {
        float t = float(i) / kRate, w = n();
        ph += 2 * kPi * (hz1 + (hz0 - hz1) * decay(t, 0.028f)) / kRate;
        float body = std::sin(ph) * decay(t, 0.075f) * thump;
        float m = mid(w, midHz * (0.7f + 0.6f * decay(t, 0.03f)), 1.4f) * decay(t, 0.045f) * meat;
        float s = hp(soft(w, 6500), slapHz) * decay(t, 0.009f) * slap;
        v[i] = body + m + s;
    }
    finish(v, peak);
    return v;
}

std::vector<float> whoosh(uint32_t seed, float secs, float hz, float peak) {
    std::vector<float> v(size_t(secs * kRate));
    Noise n; n.r.s = seed * 40503u + 9;
    BandPass a; LowPass b;
    for (size_t i = 0; i < v.size(); ++i) {
        float u = float(i) / v.size(), env = std::pow(std::sin(kPi * std::pow(u, 0.7f)), 2.2f);
        v[i] = b(a(n(), hz * (0.55f + 1.1f * env), 1.1f), 4200) * env;
    }
    finish(v, peak);
    return v;
}

std::vector<float> partials(float secs, std::initializer_list<std::array<float, 3>> ps, float noise, float peak, uint32_t seed) {
    std::vector<float> v(size_t(secs * kRate));
    Noise n; n.r.s = seed + 1234567;
    HighPass hp;
    for (size_t i = 0; i < v.size(); ++i) {
        float t = float(i) / kRate, x = hp(n(), 3000) * decay(t, 0.006f) * noise;
        for (auto& p : ps) x += std::sin(2 * kPi * p[0] * t) * decay(t, p[1]) * p[2];
        v[i] = x * std::fmin(1.f, t * 2000);
    }
    finish(v, peak);
    return v;
}

void put(Snd s, std::vector<float> v) { int& c = bankCount[int(s)]; if (c < kMaxVar) bank[int(s)][c++] = std::move(v); }
}  // namespace

void build() {
    for (int& c : bankCount) c = 0;
    for (uint32_t i = 0; i < 4; ++i) {
        put(Snd::PunchLight, impact(11 + i, 0.20f, 190, 82 + 5.f * i, 0.75f, 1.0f, 0.55f, 0.72f));
        put(Snd::PunchHeavy, impact(31 + i, 0.34f, 165, 52 + 4.f * i, 1.25f, 1.1f, 0.65f, 0.95f));
        put(Snd::Kick, impact(51 + i, 0.32f, 130, 46 + 3.f * i, 1.45f, 0.85f, 0.32f, 0.92f));
        put(Snd::Whoosh, whoosh(71 + i, 0.19f, 820 + 90.f * i, 0.26f));
        put(Snd::WhooshHeavy, whoosh(91 + i, 0.30f, 470 + 60.f * i, 0.36f));
    }
    for (uint32_t i = 0; i < 2; ++i) {
        put(Snd::Block, impact(111 + i, 0.16f, 240, 120, 0.7f, 1.2f, 0.15f, 0.55f));
        put(Snd::Slam, impact(131 + i, 0.60f, 105, 34, 1.7f, 0.8f, 0.4f, 1.0f));
    }
    // bone crack: three clicks a few milliseconds apart over a dull thud
    for (uint32_t k = 0; k < 2; ++k) {
        auto v = impact(151 + k, 0.24f, 150, 70, 0.8f, 0.6f, 0.2f, 0.6f);
        Noise n; n.r.s = 991 + k;
        BandPass bp;
        for (size_t i = 0; i < v.size(); ++i) {
            float t = float(i) / kRate, e = 0;
            for (float at : {0.004f, 0.013f + 0.003f * k, 0.021f}) if (t >= at) e += decay(t - at, 0.0025f);
            v[i] += bp(n(), 2300, 2.5f) * e * 1.3f;
        }
        finish(v, 0.85f);
        put(Snd::Crack, std::move(v));
    }
    put(Snd::Parry, partials(0.42f, {{{523, 0.10f, 0.8f}}, {{1187, 0.07f, 0.5f}}, {{2093, 0.035f, 0.3f}}, {{88, 0.06f, 1.1f}}}, 0.8f, 0.7f, 1));
    put(Snd::Blade, partials(0.30f, {{{2740, 0.045f, 0.4f}}, {{4130, 0.03f, 0.35f}}, {{170, 0.04f, 0.9f}}}, 1.1f, 0.75f, 2));
    put(Snd::Ring, partials(2.4f, {{{3150, 0.85f, 0.7f}}, {{3172, 0.8f, 0.6f}}, {{6240, 0.4f, 0.12f}}}, 0, 0.16f, 3));
    put(Snd::UiMove, partials(0.05f, {{{640, 0.012f, 1}}}, 0.05f, 0.22f, 4));
    put(Snd::UiOn, partials(0.16f, {{{587, 0.05f, 0.8f}}, {{880, 0.07f, 0.8f}}}, 0.1f, 0.34f, 5));
    put(Snd::UiOff, partials(0.16f, {{{392, 0.05f, 0.8f}}, {{262, 0.07f, 0.9f}}}, 0.1f, 0.34f, 6));
    {   // heartbeat: two soft low thumps
        std::vector<float> v(size_t(0.5f * kRate));
        for (size_t i = 0; i < v.size(); ++i) {
            float t = float(i) / kRate, x = 0;
            for (auto [at, g] : {std::pair{0.0f, 1.0f}, std::pair{0.19f, 0.7f}})
                if (t >= at) { float u = t - at; x += std::sin(2 * kPi * (46 + 26 * decay(u, 0.03f)) * u) * decay(u, 0.06f) * g; }
            v[i] = x;
        }
        finish(v, 0.7f);
        put(Snd::Heartbeat, std::move(v));
    }
    {   // rising swell under a signature move
        std::vector<float> v(size_t(0.75f * kRate));
        Noise n; BandPass bp; float ph = 0;
        for (size_t i = 0; i < v.size(); ++i) {
            float u = float(i) / v.size();
            ph += 2 * kPi * (45 + 70 * u * u) / kRate;
            v[i] = (std::sin(ph) * 0.8f + bp(n(), 300 + 1500 * u, 1.5f) * 0.6f) * u * u * (u > 0.93f ? (1 - u) / 0.07f : 1);
        }
        finish(v, 0.5f);
        put(Snd::Rise, std::move(v));
    }
}

const std::vector<float>& sample(Snd s, int v) { return bank[int(s)][v]; }
int variants(Snd s) { return bankCount[int(s)]; }
void setMaster(float v) { masterGain = clampv(v, 0.f, 1.f); }
float master() { return masterGain; }

void play(Snd s, float gain, float pan, float pitch) {
    int n = bankCount[int(s)];
    if (!n || gain <= 0.01f) return;
    static Rng pick;
    const auto* smp = &bank[int(s)][pick.upto(n)];
    float a = (clampv(pan, -1.f, 1.f) + 1) * kPi / 4;
    std::lock_guard<std::mutex> g(lock);
    Voice* v = &voices[0];
    for (Voice& c : voices) {  // take a free voice, else the one closest to its end
        if (!c.s) { v = &c; break; }
        if (float(c.s->size()) - c.pos < float(v->s->size()) - v->pos) v = &c;
    }
    *v = {smp, 0, clampv(pitch * pick.range(0.95f, 1.05f), 0.3f, 3.f), gain * std::cos(a) * 1.2f, gain * std::sin(a) * 1.2f};
}

void mix(int16_t* out, int frames, float vol) {
    static std::vector<float> buf;
    buf.assign(size_t(frames) * 2, 0.f);
    {
        std::lock_guard<std::mutex> g(lock);
        for (Voice& v : voices) {
            if (!v.s) continue;
            const auto& s = *v.s;
            for (int i = 0; i < frames; ++i) {
                size_t k = size_t(v.pos);
                if (k + 1 >= s.size()) { v.s = nullptr; break; }
                float x = lerpf(s[k], s[k + 1], v.pos - float(k));
                buf[i * 2] += x * v.l; buf[i * 2 + 1] += x * v.r;
                v.pos += v.step;
            }
        }
    }
    for (size_t i = 0; i < buf.size(); ++i) out[i] = int16_t(std::tanh(buf[i] * vol) * 32000.f);
}
}  // namespace audio
