// Ondas prontas para a automação: um LFO desenhado como pontos, que depois podem ser mexidos.
#pragma once
#include "zest/engine.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace lfo {

enum class Shape { Sine, Triangle, Saw, Square, Random };
constexpr size_t kMaxPoints = 4096; // o limite de pontos de uma linha de automação

/** Uma onda entre `low` e `high`, repetida a cada `period` passos até `length`. */
inline std::vector<zest::AutomationPoint> wave(Shape shape, float period, float length, float low, float high) {
    std::vector<zest::AutomationPoint> out;
    if (!(period > 0) || !(length > 0)) return out;
    const auto value = [&](float amount) { return low + (high - low) * std::clamp(amount, 0.0f, 1.0f); };
    unsigned seed = 0x2545F491u; // sorteio repetível
    for (int cycle = 0; static_cast<float>(cycle) * period < length && out.size() + 10 < kMaxPoints; ++cycle) {
        const float start = static_cast<float>(cycle) * period;
        const auto add = [&](float part, float amount) {
            const float step = start + part * period;
            if (step <= length) out.push_back({step, value(amount)});
        };
        switch (shape) {
            case Shape::Sine:
                for (int i = 0; i < 8; ++i)
                    add(static_cast<float>(i) / 8, 0.5f + 0.5f * std::sin(6.2831853f * static_cast<float>(i) / 8));
                break;
            case Shape::Triangle: add(0, 0); add(0.5f, 1); break;
            case Shape::Saw: add(0, 0); add(1, 1); break;
            case Shape::Square: add(0, 1); add(0.5f, 1); add(0.5f, 0); add(1, 0); break;
            case Shape::Random: {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const float amount = static_cast<float>(seed % 1000) / 999.0f;
                add(0, amount);
                add(1, amount);
                break;
            }
        }
    }
    // fecha a onda no fim
    if (!out.empty() && (shape == Shape::Sine || shape == Shape::Triangle)) {
        const float end = std::ceil(length / period) * period;
        if (end <= length) out.push_back({end, value(shape == Shape::Sine ? 0.5f : 0.0f)});
    }
    return out;
}

} // namespace lfo
