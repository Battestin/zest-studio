// O que molda cada nota enquanto ela soa: envelopes, LFOs e o filtro do canal. As medidas são
// posições de botão, de 0 a 1; as fórmulas daqui dizem o que cada uma vale.
#pragma once
#include "dsp.hpp"

namespace zest {

/** O que a página de envelopes move. O panorama só tem LFO. */
enum class Target { Pan, Volume, ModX, ModY, Pitch };
constexpr int kTargets = 5;

/** Um botão de tempo em passos: em 0 é na hora, 31% são 4 passos, e cada 10% a mais dobram o tempo. */
inline float knobSteps(float knob) { return 0.52f * (std::pow(2.0f, 9.95f * knob) - 1); }
inline float stepsKnob(float steps) { return std::clamp(std::log2(std::max(0.0f, steps) / 0.52f + 1) / 9.95f, 0.0f, 1.0f); }
/** Sem "Tempo" ligado, um passo vale o de uma música a 120 BPM. */
constexpr float kFreeSteps = 8; // passos por segundo

/** O botão de quantidade da afinação no máximo, em semitons. */
constexpr float kPitchReach = 48;

/** O volume de um botão: 100% não muda nada, 78% são -5,2 dB e 200% são +21,6 dB. */
inline float volumeGain(float knob) { return (std::pow(11.0f, std::max(0.0f, knob)) - 1) / 10; }
inline float volumeKnob(float gain) { return std::log(std::max(0.0f, gain) * 10 + 1) / std::log(11.0f); }

/** O botão MOD X como frequência de corte, e o MOD Y como ressonância. */
constexpr float kLowCutoff = 30, kHighCutoff = 18000, kLowQ = 0.7f, kHighQ = 20;
inline float cutoffAt(float knob) { return kLowCutoff * std::pow(kHighCutoff / kLowCutoff, knob); }
inline float cutoffKnob(float hertz) { return std::clamp(std::log(hertz / kLowCutoff) / std::log(kHighCutoff / kLowCutoff), 0.0f, 1.0f); }
inline float resonanceAt(float knob) { return kLowQ * std::pow(kHighQ / kLowQ, knob); }
inline float resonanceKnob(float q) { return std::clamp(std::log(q / kLowQ) / std::log(kHighQ / kLowQ), 0.0f, 1.0f); }

/** Entorta a reta de 0 a 1: tensão positiva puxa para cima, negativa para baixo. */
inline float bent(float part, float tension) {
    if (std::fabs(tension) < 0.004f) return part;
    const float a = 5.2f * tension;
    return (1 - std::exp(-a * part)) / (1 - std::exp(-a));
}

struct Envelope {
    bool on = false;
    bool tempo = false; // os tempos acompanham o andamento da música
    float delay = 0, attack = 0.305f, hold = 0.305f, decay = 0.458f, sustain = 0.39f, release = 0.305f;
    float attackTension = 0, decayTension = 0, releaseTension = 0; // -1 a 1
    float amount = 0; // -1 a 1; no volume o envelope vale inteiro
};

struct Lfo {
    int shape = 0; // 0 senoide, 1 triangular, 2 quadrada
    bool tempo = false;
    bool global = false; // não recomeça a cada nota
    float delay = 0, attack = 0.305f, amount = 0, speed = 0.5f;
};

/** Um envelope com os tempos já em passos, para não refazer as contas a cada bloco. */
struct EnvelopeSteps {
    float delay = 0, attack = 0, hold = 0, decay = 0, release = 0;
    EnvelopeSteps() = default;
    explicit EnvelopeSteps(const Envelope& e)
        : delay(knobSteps(e.delay)), attack(knobSteps(e.attack)), hold(knobSteps(e.hold)),
          decay(knobSteps(e.decay) * (1 - e.sustain)), release(knobSteps(e.release)) {}
    /** A altura `t` passos depois do começo, com a nota ainda presa. */
    float held(const Envelope& e, float t) const {
        t -= delay;
        if (t < 0) return 0;
        if (t < attack) return bent(t / attack, e.attackTension);
        t -= attack + hold;
        if (t < 0) return 1;
        return t < decay ? e.sustain + (1 - e.sustain) * bent(1 - t / decay, e.decayTension) : e.sustain;
    }
    /** `freed`: quando a nota foi solta (negativo: ainda não). */
    float at(const Envelope& e, float t, float freed) const {
        if (freed < 0 || t < freed) return held(e, t);
        const float part = release > 0 ? (t - freed) / release : 1.0f;
        return part >= 1 ? 0.0f : held(e, freed) * bent(1 - part, e.releaseTension);
    }
};

struct LfoSteps {
    float delay = 0, attack = 0, period = 16;
    LfoSteps() = default;
    explicit LfoSteps(const Lfo& l) : delay(knobSteps(l.delay)), attack(knobSteps(l.attack)), period(std::max(0.05f, knobSteps(l.speed))) {}
    static float wave(int shape, float phase) {
        phase -= std::floor(phase);
        if (shape == 1) return phase < 0.25f ? phase * 4 : phase < 0.75f ? 2 - phase * 4 : phase * 4 - 4;
        if (shape == 2) return phase < 0.5f ? 1.0f : -1.0f;
        return std::sin(2 * kPi * phase);
    }
    /** `clock`: os passos desde sempre, para o LFO global. */
    float at(const Lfo& l, float t, double clock) const {
        if (l.amount == 0 || t < delay) return 0;
        t -= delay;
        const float phase = l.global ? static_cast<float>(clock / period - std::floor(clock / period)) : t / period;
        return wave(l.shape, phase) * l.amount * (t < attack ? t / attack : 1.0f);
    }
};

/** Os filtros, na ordem em que os arquivos guardam o número: novos só no fim. */
enum class FilterKind { LowPass, HighPass, BandPass, BandStop, LowPass2, Svf, Svf2, Fast };
constexpr int kFilterKinds = 8;

/** Um filtro para os dois lados. */
struct VoiceFilter {
    void set(FilterKind kind, float sampleRate, float hertz, float q) {
        kind_ = kind;
        hertz = std::clamp(hertz, 20.0f, sampleRate * 0.45f);
        if (kind == FilterKind::Svf || kind == FilterKind::Svf2) {
            g_ = std::tan(kPi * hertz / sampleRate);
            k_ = 1 / q;
            h_ = 1 / (1 + g_ * (g_ + k_));
            return;
        }
        if (kind == FilterKind::LowPass2) q = std::sqrt(q); // são dois em seguida
        const auto type = kind == FilterKind::HighPass   ? Biquad::Type::HighPass
                          : kind == FilterKind::BandPass ? Biquad::Type::BandPass
                                                         : Biquad::Type::LowPass;
        for (auto& side : stage_) {
            side[0].set(type, sampleRate, hertz, q);
            if (kind == FilterKind::BandStop) { // o que passa mais o que não passa dão o som inteiro
                side[0].set(Biquad::Type::BandPass, sampleRate, hertz, q);
                side[0].b0 = 1 - side[0].b0;
                side[0].b1 = side[0].a1;
                side[0].b2 = side[0].a2 - side[0].b2;
            }
            if (kind == FilterKind::LowPass2) side[1].set(type, sampleRate, hertz, q);
        }
    }
    float process(float x, int side) {
        if (kind_ == FilterKind::Svf) return svf(x, state_[side][0]);
        if (kind_ == FilterKind::Svf2) return svf(svf(x, state_[side][0]), state_[side][1]);
        x = stage_[side][0].process(x);
        return kind_ == FilterKind::LowPass2 ? stage_[side][1].process(x) : x;
    }

private:
    struct Two { float a = 0, b = 0; };
    float svf(float x, Two& s) const {
        const float high = (x - s.a * (g_ + k_) - s.b) * h_, band = high * g_ + s.a, low = band * g_ + s.b;
        s.a = high * g_ + band;
        s.b = band * g_ + low;
        return low;
    }
    FilterKind kind_ = FilterKind::Fast;
    Biquad stage_[2][2];
    Two state_[2][2];
    float g_ = 0, k_ = 1, h_ = 1;
};

} // namespace zest
