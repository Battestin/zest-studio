// O equalizador que todo canal do mixer tem: uma prateleira para o grave, um sino e uma prateleira
// para o agudo. As mesmas contas fazem o som e desenham a curva.
#pragma once
#include "dsp.hpp"
#include <array>

namespace zest {

constexpr int kEqBands = 3;
constexpr float kMaxEqDb = 18, kEqWidth = 0.27f;

struct EqBand {
    float gain = 0;         // em dB, até kMaxEqDb para cima ou para baixo
    float frequency = 1500; // em Hz
    float width = kEqWidth; // 0 a 1: do mais largo ao mais estreito no sino, da rampa suave à íngreme nas pontas
};
using EqCurve = std::array<EqBand, kEqBands>;
inline EqCurve flatEq() { return {{{0, 90}, {0, 1500}, {0, 8000}}}; }

inline bool operator==(const EqBand& a, const EqBand& b) { return a.gain == b.gain && a.frequency == b.frequency && a.width == b.width; }
inline bool operator!=(const EqBand& a, const EqBand& b) { return !(a == b); }

/** O botão de frequência, de 0 a 1, vai de 10 a 16000 Hz com mais espaço para os graves. */
constexpr float kEqTurnBase = 101, kEqTurnScale = 159.9f, kEqLowest = 10;
inline float eqFrequency(float turn) { return kEqLowest + kEqTurnScale * (std::pow(kEqTurnBase, std::clamp(turn, 0.0f, 1.0f)) - 1); }
inline float eqTurn(float frequency) {
    return std::clamp(std::log(std::max(frequency - kEqLowest, 0.0f) / kEqTurnScale + 1) / std::log(kEqTurnBase), 0.0f, 1.0f);
}

/** Prepara o filtro de uma das faixas (0 grave, 1 sino, 2 agudo), sem mexer na memória dele. */
inline void setBand(FineBiquad& filter, int band, const EqBand& to, float sampleRate) {
    if (band == 1) {
        filter.set(Biquad::Type::Peak, sampleRate, to.frequency, 0.097f * std::exp(6.8f * to.width), to.gain);
        return;
    }
    const float slope = 0.12f + 1.87f * to.width, a = std::pow(10.0f, to.gain / 40);
    const float q = 1 / std::sqrt(std::max(0.01f, (a + 1 / a) * (1 / slope - 1) + 2));
    filter.set(band == 0 ? Biquad::Type::LowShelf : Biquad::Type::HighShelf, sampleRate, to.frequency, q, to.gain);
}

/** Quanto a curva inteira sobe ou desce aquela frequência, em dB. */
inline float eqLevel(const EqCurve& eq, float frequency, float sampleRate = 48000) {
    const double w = 2 * 3.14159265358979 * frequency / sampleRate;
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
    double level = 0;
    for (int i = 0; i < kEqBands; ++i) {
        if (eq[static_cast<std::size_t>(i)].gain == 0) continue;
        FineBiquad f;
        setBand(f, i, eq[static_cast<std::size_t>(i)], sampleRate);
        const double upR = f.b0 + f.b1 * c1 + f.b2 * c2, upI = f.b1 * s1 + f.b2 * s2;
        const double downR = 1 + f.a1 * c1 + f.a2 * c2, downI = f.a1 * s1 + f.a2 * s2;
        level += 10 * std::log10((upR * upR + upI * upI) / (downR * downR + downI * downI));
    }
    return static_cast<float>(level);
}

} // namespace zest
