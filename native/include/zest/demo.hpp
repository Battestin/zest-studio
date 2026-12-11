// O mesmo beat de demonstração da versão web.
#pragma once
#include "engine.hpp"
#include <array>

namespace zest {
std::array<Channel, 5> demoChannels();
Sequence demoSequence();
constexpr float kDemoTempo = 128;
constexpr int kDemoReverbInsert = 2;
constexpr float kDemoReverbSize = 1.4f, kDemoReverbMix = 0.25f;
void loadDemo(Engine& engine);
}
