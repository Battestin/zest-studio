// Blocos de DSP. C++17 puro: compila em Linux (GCC/Clang) e Windows (MSVC/MinGW).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define ZEST_HAS_SSE 1
#endif

namespace zest {

constexpr float kPi = 3.14159265358979323846f;

/** Zera números denormais (que deixam a CPU muito lenta) enquanto o objeto existir. */
class ScopedFlushDenormals {
public:
#ifdef ZEST_HAS_SSE
    ScopedFlushDenormals() : saved_(_mm_getcsr()) { _mm_setcsr(saved_ | 0x8040); }
    ~ScopedFlushDenormals() { _mm_setcsr(saved_); }
private:
    unsigned int saved_;
#endif
};

/** Suaviza mudanças de parâmetro para não gerar estalos. */
struct Smoothed {
    float current = 0, target = 0, coeff = 0.005f;
    void prepare(float sampleRate) { coeff = 1.0f - std::exp(-1.0f / (0.005f * sampleRate)); }
    void snap(float v) { current = target = v; }
    float next() { return current += (target - current) * coeff; }
};

/** Panorama com potência constante: no meio, os dois lados inteiros. */
inline void panGains(float volume, float pan, float& left, float& right, bool flat = false) {
    if (flat) { // triangular: um lado desce em linha reta e o outro fica como está
        left = volume * std::min(1.0f, 1 - std::clamp(pan, -1.0f, 1.0f));
        right = volume * std::min(1.0f, 1 + std::clamp(pan, -1.0f, 1.0f));
        return;
    }
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1) * kPi / 4;
    left = volume * std::cos(angle) * 1.41421356f;
    right = volume * std::sin(angle) * 1.41421356f;
}

/** Ruído branco determinístico (xorshift). */
struct Noise {
    std::uint32_t state = 0x9E3779B9u;
    float next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state) * (2.0f / 4294967295.0f) - 1.0f;
    }
};

/** Filtro biquad (fórmulas RBJ). */
struct BiquadType {
    enum class Type { LowPass, HighPass, BandPass, LowShelf, Peak, HighShelf, AllPass };
};
template <class Real>
struct BasicBiquad : BiquadType {
    Real b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set(Type type, float sampleRate, float freq, float q, float gainDb = 0) {
        freq = std::clamp(freq, 10.0f, sampleRate * 0.45f);
        const Real w = 2 * static_cast<Real>(kPi) * static_cast<Real>(freq) / static_cast<Real>(sampleRate);
        const Real cs = std::cos(w), alpha = std::sin(w) / (2 * static_cast<Real>(std::max(q, 0.05f)));
        const Real A = std::pow(static_cast<Real>(10), static_cast<Real>(gainDb) / 40);
        const Real beta = 2 * std::sqrt(A) * alpha;
        Real n0 = 1, n1 = 0, n2 = 0, d0 = 1, d1 = 0, d2 = 0;
        switch (type) {
            case Type::LowPass:
                n0 = (1 - cs) / 2; n1 = 1 - cs; n2 = n0;
                d0 = 1 + alpha; d1 = -2 * cs; d2 = 1 - alpha;
                break;
            case Type::HighPass:
                n0 = (1 + cs) / 2; n1 = -(1 + cs); n2 = n0;
                d0 = 1 + alpha; d1 = -2 * cs; d2 = 1 - alpha;
                break;
            case Type::BandPass:
                n0 = alpha; n1 = 0; n2 = -alpha;
                d0 = 1 + alpha; d1 = -2 * cs; d2 = 1 - alpha;
                break;
            case Type::AllPass:
                n0 = 1 - alpha; n1 = -2 * cs; n2 = 1 + alpha;
                d0 = 1 + alpha; d1 = -2 * cs; d2 = 1 - alpha;
                break;
            case Type::Peak:
                n0 = 1 + alpha * A; n1 = -2 * cs; n2 = 1 - alpha * A;
                d0 = 1 + alpha / A; d1 = -2 * cs; d2 = 1 - alpha / A;
                break;
            case Type::LowShelf:
                n0 = A * ((A + 1) - (A - 1) * cs + beta);
                n1 = 2 * A * ((A - 1) - (A + 1) * cs);
                n2 = A * ((A + 1) - (A - 1) * cs - beta);
                d0 = (A + 1) + (A - 1) * cs + beta;
                d1 = -2 * ((A - 1) + (A + 1) * cs);
                d2 = (A + 1) + (A - 1) * cs - beta;
                break;
            case Type::HighShelf:
                n0 = A * ((A + 1) + (A - 1) * cs + beta);
                n1 = -2 * A * ((A - 1) + (A + 1) * cs);
                n2 = A * ((A + 1) + (A - 1) * cs - beta);
                d0 = (A + 1) - (A - 1) * cs + beta;
                d1 = 2 * ((A - 1) - (A + 1) * cs);
                d2 = (A + 1) - (A - 1) * cs - beta;
                break;
        }
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }
    float process(float x) {
        const Real y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return static_cast<float>(y);
    }
    void reset() { z1 = z2 = 0; }
};
using Biquad = BasicBiquad<float>;
using FineBiquad = BasicBiquad<double>; // abaixo de uns 50 Hz as contas do outro já não bastam

/** Correção PolyBLEP: reduz o aliasing de serra e quadrada. */
inline float polyBlep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}

enum class Wave { Saw, Square, Sine, Triangle, Table }; // novos valores só no fim: os arquivos guardam o número

struct Oscillator {
    float phase = 0;
    /** Wavetable: `shape` de 0 a 1 passa por senoide, triangular, serra e quadrada, misturando as vizinhas. */
    float morph(float shape, float dt) {
        static const Wave order[4] = {Wave::Sine, Wave::Triangle, Wave::Saw, Wave::Square};
        const float at = std::clamp(shape, 0.0f, 1.0f) * 3;
        const int low = std::min(2, static_cast<int>(at));
        const float part = at - static_cast<float>(low), start = phase;
        const float a = next(order[low], dt);
        const float end = phase;
        phase = start;
        const float b = next(order[low + 1], dt);
        phase = end;
        return a + (b - a) * part;
    }
    float next(Wave wave, float dt) {
        float out;
        if (wave == Wave::Sine) {
            out = std::sin(2 * kPi * phase);
        } else if (wave == Wave::Triangle) {
            out = 1 - 4 * std::fabs(phase - 0.5f);
        } else if (wave == Wave::Saw) {
            out = 2 * phase - 1 - polyBlep(phase, dt);
        } else {
            out = phase < 0.5f ? 1.0f : -1.0f;
            out += polyBlep(phase, dt);
            out -= polyBlep(std::fmod(phase + 0.5f, 1.0f), dt);
        }
        phase += dt;
        if (phase >= 1) phase -= 1;
        return out;
    }
};

} // namespace zest
