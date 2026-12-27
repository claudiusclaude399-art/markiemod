// Original impact sounds, synthesised at startup and mixed by the plugin itself.
#pragma once
#include "core.h"
#include <vector>

enum class Snd : uint8_t { PunchLight, PunchHeavy, Kick, Block, Parry, Whoosh, WhooshHeavy, Slam, Crack, Blade, Heartbeat, Ring, Rise, UiMove, UiOn, UiOff, Count };

namespace audio {
constexpr int kRate = 48000;
void build();                                         // render every sound bank
const std::vector<float>& sample(Snd s, int variant); // for tests and the mixer
int variants(Snd s);
void play(Snd s, float gain = 1, float pan = 0, float pitch = 1);
void mix(int16_t* stereo, int frames, float master);  // called by the output thread
void setMaster(float v);
float master();
void openDevice();                                    // platform layer
void closeDevice();
}
