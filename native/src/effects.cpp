// Os efeitos embutidos. Os 12 primeiros têm os mesmos parâmetros da versão web (js/plugins.js).
#include <complex>
#include "zest/effects.hpp"

namespace zest {
namespace {

const EffectInfo kEffects[kEffectTypes + 1] = {
    {"reverb", "Zest Reverb", 2,
     {{"size", "Tamanho", 0.2f, 6, 2, Unit::Seconds}, {"mix", "Mix", 0, 1, 0.3f, Unit::Percent}}},
    {"delay", "Zest Delay", 3,
     {{"time", "Tempo", 1, 16, 3, Unit::Steps}, {"feedback", "Feedback", 0, 0.9f, 0.35f, Unit::Percent},
      {"mix", "Mix", 0, 1, 0.3f, Unit::Percent}}},
    {"compressor", "Zest Compressor", 5,
     {{"threshold", "Threshold", -60, 0, -24, Unit::Decibels}, {"ratio", "Ratio", 1, 20, 4, Unit::Ratio},
      {"attack", "Ataque", 0.001f, 0.2f, 0.01f, Unit::Millis}, {"release", "Release", 0.02f, 1, 0.2f, Unit::Millis},
      {"gain", "Ganho", 0, 24, 0, Unit::Decibels}}},
    {"limiter", "Zest Limiter", 2,
     {{"gain", "Ganho", 0, 24, 0, Unit::Decibels}, {"ceiling", "Teto", -24, 0, -1, Unit::Decibels}}},
    {"filter", "Zest Filter", 3,
     {{"type", "Tipo", 0, 2, 0, Unit::FilterType}, {"cutoff", "Cutoff", 40, 18000, 2000, Unit::Hertz},
      {"res", "Ressonância", 0.1f, 20, 1, Unit::Number}}},
    {"distortion", "Zest Distortion", 3,
     {{"drive", "Drive", 0, 1, 0.4f, Unit::Percent}, {"tone", "Tom", 500, 18000, 8000, Unit::Hertz},
      {"mix", "Mix", 0, 1, 1, Unit::Percent}}},
    {"bitcrusher", "Zest Crusher", 2,
     {{"bits", "Bits", 1, 12, 4, Unit::Bits}, {"mix", "Mix", 0, 1, 1, Unit::Percent}}},
    {"chorus", "Zest Chorus", 3,
     {{"rate", "Velocidade", 0.05f, 6, 1.2f, Unit::Hertz}, {"depth", "Profundidade", 0, 1, 0.5f, Unit::Percent},
      {"mix", "Mix", 0, 1, 0.5f, Unit::Percent}}},
    {"flanger", "Zest Flanger", 4,
     {{"rate", "Velocidade", 0.05f, 5, 0.3f, Unit::Hertz}, {"depth", "Profundidade", 0, 1, 0.7f, Unit::Percent},
      {"feedback", "Feedback", 0, 0.9f, 0.5f, Unit::Percent}, {"mix", "Mix", 0, 1, 0.5f, Unit::Percent}}},
    {"phaser", "Zest Phaser", 3,
     {{"rate", "Velocidade", 0.05f, 5, 0.5f, Unit::Hertz}, {"depth", "Profundidade", 0, 1, 0.7f, Unit::Percent},
      {"mix", "Mix", 0, 1, 0.7f, Unit::Percent}}},
    {"tremolo", "Zest Tremolo", 2,
     {{"rate", "Velocidade", 0.5f, 20, 6, Unit::Hertz}, {"depth", "Profundidade", 0, 1, 0.6f, Unit::Percent}}},
    {"autopan", "Zest AutoPan", 2,
     {{"rate", "Velocidade", 0.05f, 10, 1, Unit::Hertz}, {"depth", "Largura", 0, 1, 0.8f, Unit::Percent}}},
    {"gate", "Zest Gate", 3,
     {{"threshold", "Threshold", -80, 0, -30, Unit::Decibels}, {"attack", "Ataque", 0.001f, 0.05f, 0.002f, Unit::Millis},
      {"release", "Release", 0.01f, 1, 0.1f, Unit::Millis}}},
    {"pingpong", "Zest Ping Pong", 3,
     {{"time", "Tempo", 1, 16, 3, Unit::Steps}, {"feedback", "Feedback", 0, 0.9f, 0.4f, Unit::Percent},
      {"mix", "Mix", 0, 1, 0.35f, Unit::Percent}}},
    {"ringmod", "Zest Ring Mod", 2,
     {{"freq", "Frequência", 20, 4000, 220, Unit::Hertz}, {"mix", "Mix", 0, 1, 0.5f, Unit::Percent}}},
    {"autowah", "Zest Auto Wah", 4,
     {{"sens", "Sensibilidade", 0, 1, 0.6f, Unit::Percent}, {"base", "Cutoff", 80, 2000, 250, Unit::Hertz},
      {"res", "Ressonância", 0.5f, 12, 4, Unit::Number}, {"mix", "Mix", 0, 1, 1, Unit::Percent}}},
    {"saturator", "Zest Saturator", 2,
     {{"drive", "Drive", 0, 30, 9, Unit::Decibels}, {"output", "Saída", -24, 0, -6, Unit::Decibels}}},
    {"parametric", "Zest Parametric EQ", 3,
     {{"freq", "Frequência", 40, 16000, 120, Unit::Hertz}, {"gain", "Ganho", -18, 18, 6, Unit::Decibels},
      {"q", "Largura (Q)", 0.2f, 10, 1, Unit::Number}}},
    {"utility", "Zest Utility", 3,
     {{"gain", "Ganho", -36, 24, -3, Unit::Decibels}, {"width", "Largura estéreo", 0, 2, 1, Unit::Percent},
      {"mono", "Mono", 0, 1, 0, Unit::Percent}}},
    {"vintage", "Zest Vintage Comp", 3,
     {{"type", "Modelo", 0, 1, 0, Unit::CompType}, {"threshold", "Threshold", -48, 0, -24, Unit::Decibels},
      {"gain", "Ganho", 0, 24, 6, Unit::Decibels}}},
    {"maximizer", "Zest Maximizer", 3,
     {{"gain", "Ganho", 0, 24, 6, Unit::Decibels}, {"ceiling", "Teto", -24, 0, -0.5f, Unit::Decibels},
      {"release", "Release", 0.01f, 1, 0.1f, Unit::Millis}}},
    {"deesser", "Zest De-Esser", 3,
     {{"freq", "A partir de", 2000, 12000, 6000, Unit::Hertz}, {"threshold", "Threshold", -60, 0, -30, Unit::Decibels},
      {"range", "Redução máx.", 0, 24, 9, Unit::Decibels}}},
    {"multiband", "Zest Multiband", 5,
     {{"low", "Graves", -60, 0, -24, Unit::Decibels}, {"mid", "Médios", -60, 0, -24, Unit::Decibels},
      {"high", "Agudos", -60, 0, -24, Unit::Decibels}, {"ratio", "Ratio", 1, 10, 3, Unit::Ratio},
      {"gain", "Ganho", 0, 18, 3, Unit::Decibels}}},
    {"transient", "Zest Transient", 3,
     {{"attack", "Ataque", -1, 1, 0.5f, Unit::Percent}, {"sustain", "Cauda", -1, 1, 0, Unit::Percent},
      {"gain", "Saída", -18, 6, -3, Unit::Decibels}}},
    {"graphiceq", "Zest Graphic EQ", 8,
     {{"b60", "60 Hz", -12, 12, 3, Unit::Decibels}, {"b150", "150 Hz", -12, 12, 0, Unit::Decibels},
      {"b350", "350 Hz", -12, 12, -2, Unit::Decibels}, {"b700", "700 Hz", -12, 12, 0, Unit::Decibels},
      {"b1400", "1,4 kHz", -12, 12, 0, Unit::Decibels}, {"b2800", "2,8 kHz", -12, 12, 0, Unit::Decibels},
      {"b5600", "5,6 kHz", -12, 12, 2, Unit::Decibels}, {"b11000", "11 kHz", -12, 12, 3, Unit::Decibels}}},
    {"dynamiceq", "Zest Dynamic EQ", 4,
     {{"freq", "Frequência", 40, 12000, 200, Unit::Hertz}, {"threshold", "Threshold", -60, 0, -30, Unit::Decibels},
      {"range", "Redução máx.", 0, 18, 9, Unit::Decibels}, {"q", "Largura (Q)", 0.3f, 8, 1.2f, Unit::Number}}},
    {"tape", "Zest Tape Delay", 5,
     {{"time", "Tempo", 1, 16, 3, Unit::Steps}, {"feedback", "Feedback", 0, 0.95f, 0.45f, Unit::Percent},
      {"wobble", "Balanço", 0, 1, 0.4f, Unit::Percent}, {"tone", "Tom", 500, 12000, 3500, Unit::Hertz},
      {"mix", "Mix", 0, 1, 0.35f, Unit::Percent}}},
    {"vibrato", "Zest Vibrato", 2,
     {{"rate", "Velocidade", 0.5f, 12, 5, Unit::Hertz}, {"depth", "Profundidade", 0, 1, 0.35f, Unit::Percent}}},
    {"amp", "Zest Amp", 4,
     {{"drive", "Drive", 0, 36, 18, Unit::Decibels}, {"bass", "Graves", -12, 12, 2, Unit::Decibels},
      {"treble", "Agudos", -12, 12, 0, Unit::Decibels}, {"level", "Saída", -36, 0, -9, Unit::Decibels}}},
    {"phase", "Zest Phase", 3,
     {{"invl", "Inverter esq.", 0, 1, 1, Unit::Toggle}, {"invr", "Inverter dir.", 0, 1, 0, Unit::Toggle},
      {"delay", "Atraso da dir.", -0.02f, 0.02f, 0, Unit::Millis}}},
    {"testtone", "Zest Test Signal", 3,
     {{"type", "Sinal", 0, 3, 0, Unit::ToneType}, {"freq", "Frequência", 20, 18000, 440, Unit::Hertz},
      {"level", "Volume", -60, 0, -18, Unit::Decibels}}},
    {"tuner", "Zest Tuner", 3,
     {{"key", "Tom da música", 0, 11, 0, Unit::Key}, {"scale", "Escala", 0, 2, 0, Unit::ScaleType},
      {"glide", "Suavidade", 0, 1, 0.15f, Unit::Percent}}},
    {"convolution", "Zest Convolver", 3,
     {{"mix", "Mix", 0, 1, 0.35f, Unit::Percent}, {"level", "Volume do reverb", -24, 12, 0, Unit::Decibels},
      {"predelay", "Pré-atraso", 0, 0.2f, 0, Unit::Millis}}},
    {"vocoder", "Zest Vocoder", 4,
     {{"attack", "Ataque", 0.001f, 0.05f, 0.005f, Unit::Seconds}, {"release", "Soltura", 0.005f, 0.3f, 0.04f, Unit::Seconds},
      {"hiss", "Consoantes (chiado)", 0, 1, 0.3f, Unit::Percent}, {"mix", "Mix", 0, 1, 1, Unit::Percent}}},
    {"beatrepeat", "Zest Repeater", 5,
     {{"rate", "Fatias por tempo", 1, 8, 4, Unit::Steps}, {"every", "Repetir a cada (fatias)", 1, 8, 4, Unit::Steps},
      {"hold", "Duração (fatias)", 1, 4, 1, Unit::Steps}, {"reverse", "Ao contrário", 0, 1, 0, Unit::Toggle},
      {"mix", "Mix", 0, 1, 1, Unit::Percent}}},
    {"external", "Plugin VST3", 0, {}},
};

float gainOf(float db) { return std::pow(10.0f, db / 20.0f); }
/** Coeficiente de um seguidor com constante de tempo `seconds`. */
float follow(float seconds, float sampleRate) { return 1.0f - std::exp(-1.0f / (std::max(seconds, 0.0001f) * sampleRate)); }

/** Mistura seco/molhado igual à da versão web, suavizada para o knob não estalar. */
struct DryWet {
    Smoothed mix;
    void prepare(float sr, float value) { mix.prepare(sr); mix.snap(value); }
    float apply(float dry, float wet, float m) const { return dry * (1 - m * 0.5f) + wet * m; }
};

struct Lfo {
    float phase = 0;
    float next(float rate, float sampleRate) {
        const float value = std::sin(2 * kPi * phase);
        phase += rate / sampleRate;
        if (phase >= 1) phase -= 1;
        return value;
    }
};

// Reverb algorítmico no estilo Freeverb: 8 filtros comb em paralelo + 4 all-pass em série.
struct Comb {
    std::vector<float> buffer;
    std::size_t index = 0;
    float store = 0, feedback = 0.8f;
    float process(float x, float damping) {
        const float y = buffer[index];
        store = y * (1 - damping) + store * damping;
        buffer[index] = x + store * feedback;
        if (++index == buffer.size()) index = 0;
        return y;
    }
};
struct AllPass {
    std::vector<float> buffer;
    std::size_t index = 0;
    float process(float x) {
        const float y = buffer[index];
        buffer[index] = x + y * 0.5f;
        if (++index == buffer.size()) index = 0;
        return y - x;
    }
};

class Reverb final : public Effect {
public:
    Reverb() : Effect(EffectType::Reverb) {}
    void prepare(float sr) override {
        static const int combs[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static const int passes[4] = {556, 441, 341, 225};
        sr_ = sr;
        const float scale = sr / 44100.0f;
        for (int c = 0; c < 2; ++c) {
            const int spread = c * 23;
            for (int i = 0; i < 8; ++i)
                comb_[c][i] = {std::vector<float>(static_cast<std::size_t>((combs[i] + spread) * scale) + 1, 0.0f)};
            for (int i = 0; i < 4; ++i)
                pass_[c][i] = {std::vector<float>(static_cast<std::size_t>((passes[i] + spread) * scale) + 1, 0.0f)};
        }
        mix_.prepare(sr, param(1));
        changed();
    }
    void process(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) {
            const float input = (l[i] + r[i]) * 0.015f;
            float wet[2] = {0, 0};
            for (int c = 0; c < 2; ++c) {
                for (auto& comb : comb_[c]) wet[c] += comb.process(input, 0.2f);
                for (auto& pass : pass_[c]) wet[c] = pass.process(wet[c]);
            }
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], wet[0] * 2, m);
            r[i] = mix_.apply(r[i], wet[1] * 2, m);
        }
    }
private:
    void changed() override {
        mix_.mix.target = param(1);
        if (sr_ <= 0) return;
        // cada comb cai 60 dB em `size` segundos
        for (auto& side : comb_)
            for (auto& comb : side)
                comb.feedback = std::min(0.985f, std::pow(10.0f, -3.0f * (static_cast<float>(comb.buffer.size()) / sr_) / param(0)));
    }
    float sr_ = 0;
    DryWet mix_;
    Comb comb_[2][8];
    AllPass pass_[2][4];
};

/** Linha de atraso estéreo com leitura interpolada. */
struct Line {
    std::vector<float> left, right;
    std::size_t write = 0;
    void prepare(std::size_t size) {
        left.assign(size, 0.0f);
        right.assign(size, 0.0f);
        write = 0;
    }
    void read(float delay, float& l, float& r) const {
        const std::size_t size = left.size();
        delay = std::clamp(delay, 1.0f, static_cast<float>(size - 2));
        const auto whole = static_cast<std::size_t>(delay);
        const float part = delay - static_cast<float>(whole);
        const std::size_t a = (write + size - whole) % size, b = (a + size - 1) % size;
        l = left[a] + (left[b] - left[a]) * part;
        r = right[a] + (right[b] - right[a]) * part;
    }
    void push(float l, float r) {
        left[write] = l;
        right[write] = r;
        if (++write == left.size()) write = 0;
    }
};

class Delay final : public Effect {
public:
    Delay() : Effect(EffectType::Delay) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 10) + 4);
        glide_ = follow(0.05f, sr);
        mix_.prepare(sr, param(2));
        started_ = false;
    }
    void setTempo(float bpm) override { bpm_ = bpm; }
    void process(float* l, float* r, int frames) override {
        const float wanted = std::min(10.0f, std::round(param(0)) * 60.0f / bpm_ / 4) * sr_;
        if (!started_) { time_ = wanted; started_ = true; }
        const float feedback = param(1);
        mix_.mix.target = param(2);
        for (int i = 0; i < frames; ++i) {
            time_ += (wanted - time_) * glide_;
            if (std::fabs(wanted - time_) < 0.5f) time_ = wanted;
            float dl, dr;
            line_.read(time_, dl, dr);
            line_.push(l[i] + dl * feedback, r[i] + dr * feedback);
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], dl, m);
            r[i] = mix_.apply(r[i], dr, m);
        }
    }
private:
    float sr_ = 48000, bpm_ = 128, time_ = 1, glide_ = 0.001f;
    bool started_ = false;
    DryWet mix_;
    Line line_;
};

class Compressor final : public Effect {
public:
    Compressor() : Effect(EffectType::Compressor) {}
    void prepare(float sr) override { sr_ = sr; envelope_ = 0; changed(); }
    void process(float* l, float* r, int frames) override { processKeyed(l, r, l, r, frames); }
    void processKeyed(float* l, float* r, const float* keyL, const float* keyR, int frames) override {
        const float threshold = param(0), slope = 1 - 1 / param(1), makeup = param(4);
        for (int i = 0; i < frames; ++i) {
            const float level = std::max(std::fabs(keyL[i]), std::fabs(keyR[i]));
            envelope_ += (level - envelope_) * (level > envelope_ ? attack_ : release_);
            const float over = 20 * std::log10(envelope_ + 1e-6f) - threshold;
            const float gain = gainOf(makeup - std::max(0.0f, over) * slope);
            l[i] *= gain;
            r[i] *= gain;
        }
    }
private:
    void changed() override { attack_ = follow(param(2), sr_); release_ = follow(param(3), sr_); }
    float sr_ = 48000, attack_ = 0.01f, release_ = 0.001f, envelope_ = 0;
};

class Limiter final : public Effect {
public:
    Limiter() : Effect(EffectType::Limiter) {}
    void prepare(float sr) override {
        attack_ = follow(0.001f, sr);
        release_ = follow(0.08f, sr);
        drive_.prepare(sr);
        drive_.snap(gainOf(param(0)));
        gain_ = 1;
    }
    void process(float* l, float* r, int frames) override {
        const float ceiling = gainOf(param(1));
        drive_.target = gainOf(param(0));
        for (int i = 0; i < frames; ++i) {
            const float d = drive_.next(), a = l[i] * d, b = r[i] * d;
            const float level = std::max(std::fabs(a), std::fabs(b));
            const float wanted = level > ceiling ? ceiling / level : 1.0f;
            gain_ += (wanted - gain_) * (wanted < gain_ ? attack_ : release_);
            l[i] = std::clamp(a * gain_, -ceiling, ceiling);
            r[i] = std::clamp(b * gain_, -ceiling, ceiling);
        }
    }
private:
    Smoothed drive_;
    float attack_ = 0.02f, release_ = 0.001f, gain_ = 1;
};

// Os coeficientes são recalculados a cada 32 amostras, contadas por dentro: o motor corta os
// blocos em qualquer ponto, e o som não pode depender disso.
constexpr int kControlRate = 32;

class Filter final : public Effect {
public:
    Filter() : Effect(EffectType::Filter) {}
    void prepare(float sr) override {
        sr_ = sr;
        cutoff_ = param(1);
        res_ = param(2);
        counter_ = 0;
        for (auto& f : f_) f.reset();
    }
    void process(float* l, float* r, int frames) override {
        static const Biquad::Type types[3] = {Biquad::Type::LowPass, Biquad::Type::BandPass, Biquad::Type::HighPass};
        for (int i = 0; i < frames; ++i) {
            if (counter_ == 0) {
                cutoff_ += (param(1) - cutoff_) * 0.25f;
                res_ += (param(2) - res_) * 0.25f;
                const auto type = types[static_cast<int>(std::round(param(0)))];
                for (auto& f : f_) f.set(type, sr_, cutoff_, res_);
            }
            counter_ = (counter_ + 1) % kControlRate;
            l[i] = f_[0].process(l[i]);
            r[i] = f_[1].process(r[i]);
        }
    }
private:
    float sr_ = 48000, cutoff_ = 2000, res_ = 1;
    int counter_ = 0;
    Biquad f_[2];
};

class Distortion final : public Effect {
public:
    Distortion() : Effect(EffectType::Distortion) {}
    void prepare(float sr) override {
        sr_ = sr;
        mix_.prepare(sr, param(2));
        for (auto& f : tone_) f.reset();
        changed();
    }
    void process(float* l, float* r, int frames) override {
        const float a = param(0) * 60;
        mix_.mix.target = param(2);
        auto shape = [a](float x) { return (1 + a) * x / (1 + a * std::fabs(x)); };
        for (int i = 0; i < frames; ++i) {
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], tone_[0].process(shape(l[i])), m);
            r[i] = mix_.apply(r[i], tone_[1].process(shape(r[i])), m);
        }
    }
private:
    void changed() override {
        for (auto& f : tone_) f.set(Biquad::Type::LowPass, sr_, param(1), 0.707f);
    }
    float sr_ = 48000;
    DryWet mix_;
    Biquad tone_[2];
};

class Bitcrusher final : public Effect {
public:
    Bitcrusher() : Effect(EffectType::Bitcrusher) {}
    void prepare(float sr) override { mix_.prepare(sr, param(1)); }
    void process(float* l, float* r, int frames) override {
        const float n = std::pow(2.0f, std::round(param(0)) - 1);
        mix_.mix.target = param(1);
        auto crush = [n](float x) { return std::round(std::clamp(x, -1.0f, 1.0f) * n) / n; };
        for (int i = 0; i < frames; ++i) {
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], crush(l[i]), m);
            r[i] = mix_.apply(r[i], crush(r[i]), m);
        }
    }
private:
    DryWet mix_;
};

/** Chorus e flanger: um atraso curto cujo tempo balança. */
class ModDelay final : public Effect {
public:
    explicit ModDelay(EffectType type) : Effect(type), flanger_(type == EffectType::Flanger) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 0.05f) + 4);
        mix_.prepare(sr, param(flanger_ ? 3 : 2));
        depth_.prepare(sr);
        depth_.snap(param(1));
        lfo_ = {};
    }
    void process(float* l, float* r, int frames) override {
        const float base = flanger_ ? 0.004f : 0.02f, range = flanger_ ? 0.003f : 0.008f;
        const float feedback = flanger_ ? param(2) : 0.0f;
        mix_.mix.target = param(flanger_ ? 3 : 2);
        depth_.target = param(1);
        for (int i = 0; i < frames; ++i) {
            const float delay = (base + range * depth_.next() * lfo_.next(param(0), sr_)) * sr_;
            float dl, dr;
            line_.read(delay, dl, dr);
            line_.push(l[i] + dl * feedback, r[i] + dr * feedback);
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], dl, m);
            r[i] = mix_.apply(r[i], dr, m);
        }
    }
private:
    const bool flanger_;
    float sr_ = 48000;
    DryWet mix_;
    Smoothed depth_;
    Lfo lfo_;
    Line line_;
};

class Phaser final : public Effect {
public:
    Phaser() : Effect(EffectType::Phaser) {}
    void prepare(float sr) override {
        sr_ = sr;
        mix_.prepare(sr, param(2));
        lfo_ = {};
        counter_ = 0;
        for (auto& side : stages_)
            for (auto& s : side) s.reset();
    }
    void process(float* l, float* r, int frames) override {
        mix_.mix.target = param(2);
        for (int i = 0; i < frames; ++i) {
            const float wave = lfo_.next(param(0), sr_);
            if (counter_ == 0)
                for (int s = 0; s < 4; ++s) {
                    const float scale = static_cast<float>(1 << s);
                    const float freq = 350 * scale + param(1) * 250 * scale * wave;
                    for (auto& side : stages_) side[s].set(Biquad::Type::AllPass, sr_, freq, 1);
                }
            counter_ = (counter_ + 1) % kControlRate;
            float a = l[i], b = r[i];
            for (int s = 0; s < 4; ++s) {
                a = stages_[0][s].process(a);
                b = stages_[1][s].process(b);
            }
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], a, m);
            r[i] = mix_.apply(r[i], b, m);
        }
    }
private:
    float sr_ = 48000;
    int counter_ = 0;
    DryWet mix_;
    Lfo lfo_;
    Biquad stages_[2][4];
};

class Tremolo final : public Effect {
public:
    Tremolo() : Effect(EffectType::Tremolo) {}
    void prepare(float sr) override { sr_ = sr; depth_.prepare(sr); depth_.snap(param(1)); lfo_ = {}; }
    void process(float* l, float* r, int frames) override {
        depth_.target = param(1);
        for (int i = 0; i < frames; ++i) {
            const float d = depth_.next();
            const float gain = 1 - d / 2 + d / 2 * lfo_.next(param(0), sr_);
            l[i] *= gain;
            r[i] *= gain;
        }
    }
private:
    float sr_ = 48000;
    Smoothed depth_;
    Lfo lfo_;
};

class AutoPan final : public Effect {
public:
    AutoPan() : Effect(EffectType::AutoPan) {}
    void prepare(float sr) override { sr_ = sr; depth_.prepare(sr); depth_.snap(param(1)); lfo_ = {}; }
    void process(float* l, float* r, int frames) override {
        depth_.target = param(1);
        for (int i = 0; i < frames; ++i) {
            const float pan = depth_.next() * lfo_.next(param(0), sr_);
            // mesma lei do StereoPanner do navegador para entrada estéreo
            const float x = (pan <= 0 ? pan + 1 : pan) * kPi / 2;
            const float a = l[i], b = r[i];
            if (pan <= 0) {
                l[i] = a + b * std::cos(x);
                r[i] = b * std::sin(x);
            } else {
                l[i] = a * std::cos(x);
                r[i] = b + a * std::sin(x);
            }
        }
    }
private:
    float sr_ = 48000;
    Smoothed depth_;
    Lfo lfo_;
};

/** Fecha o som abaixo do threshold: tira ruído entre as notas. */
class Gate final : public Effect {
public:
    Gate() : Effect(EffectType::Gate) {}
    void prepare(float sr) override { sr_ = sr; level_ = 0; gain_ = 0; }
    void process(float* l, float* r, int frames) override { processKeyed(l, r, l, r, frames); }
    void processKeyed(float* l, float* r, const float* keyL, const float* keyR, int frames) override {
        const float threshold = gainOf(param(0));
        const float open = follow(param(1), sr_), close = follow(param(2), sr_), fall = follow(0.01f, sr_);
        for (int i = 0; i < frames; ++i) {
            const float in = std::max(std::fabs(keyL[i]), std::fabs(keyR[i]));
            level_ = in > level_ ? in : level_ + (in - level_) * fall;
            const float wanted = level_ >= threshold ? 1.0f : 0.0f;
            gain_ += (wanted - gain_) * (wanted > gain_ ? open : close);
            l[i] *= gain_;
            r[i] *= gain_;
        }
    }
private:
    float sr_ = 48000, level_ = 0, gain_ = 0;
};

/** Eco que alterna entre os lados. */
class PingPong final : public Effect {
public:
    PingPong() : Effect(EffectType::PingPong) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 10) + 4);
        glide_ = follow(0.05f, sr);
        mix_.prepare(sr, param(2));
        started_ = false;
    }
    void setTempo(float bpm) override { bpm_ = bpm; }
    void process(float* l, float* r, int frames) override {
        const float wanted = std::min(10.0f, std::round(param(0)) * 60.0f / bpm_ / 4) * sr_;
        if (!started_) { time_ = wanted; started_ = true; }
        const float feedback = param(1);
        mix_.mix.target = param(2);
        for (int i = 0; i < frames; ++i) {
            time_ += (wanted - time_) * glide_;
            float dl, dr;
            line_.read(time_, dl, dr);
            line_.push((l[i] + r[i]) * 0.5f + dr * feedback, dl * feedback);
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], dl, m);
            r[i] = mix_.apply(r[i], dr, m);
        }
    }
private:
    float sr_ = 48000, bpm_ = 128, time_ = 1, glide_ = 0.001f;
    bool started_ = false;
    DryWet mix_;
    Line line_;
};

class RingMod final : public Effect {
public:
    RingMod() : Effect(EffectType::RingMod) {}
    void prepare(float sr) override { sr_ = sr; mix_.prepare(sr); mix_.snap(param(1)); lfo_ = {}; }
    void process(float* l, float* r, int frames) override {
        mix_.target = param(1);
        for (int i = 0; i < frames; ++i) {
            const float m = mix_.next(), carrier = lfo_.next(param(0), sr_);
            const float gain = 1 - m + m * carrier;
            l[i] *= gain;
            r[i] *= gain;
        }
    }
private:
    float sr_ = 48000;
    Smoothed mix_;
    Lfo lfo_;
};

/** Um filtro que abre conforme o volume do som. */
class AutoWah final : public Effect {
public:
    AutoWah() : Effect(EffectType::AutoWah) {}
    void prepare(float sr) override {
        sr_ = sr;
        level_ = 0;
        count_ = 0;
        left_ = right_ = {};
        mix_.prepare(sr);
        mix_.snap(param(3));
    }
    void process(float* l, float* r, int frames) override {
        const float up = follow(0.005f, sr_), down = follow(0.12f, sr_);
        mix_.target = param(3);
        for (int i = 0; i < frames; ++i) {
            const float in = std::max(std::fabs(l[i]), std::fabs(r[i]));
            level_ += (in - level_) * (in > level_ ? up : down);
            if (count_-- <= 0) { // recalcular o filtro a cada 16 amostras basta
                count_ = 15;
                const float freq = param(1) * std::pow(2.0f, std::min(1.0f, level_ * 2) * param(0) * 5);
                left_.set(Biquad::Type::BandPass, sr_, freq, param(2));
                right_.set(Biquad::Type::BandPass, sr_, freq, param(2));
            }
            const float m = mix_.next();
            l[i] = l[i] * (1 - m) + left_.process(l[i]) * 2 * m;
            r[i] = r[i] * (1 - m) + right_.process(r[i]) * 2 * m;
        }
    }
private:
    float sr_ = 48000, level_ = 0;
    int count_ = 0;
    Biquad left_, right_;
    Smoothed mix_;
};

/** Saturação suave, no jeito de uma fita ou válvula. */
class Saturator final : public Effect {
public:
    Saturator() : Effect(EffectType::Saturator) {}
    void prepare(float sr) override {
        drive_.prepare(sr);
        drive_.snap(gainOf(param(0)));
        out_.prepare(sr);
        out_.snap(gainOf(param(1)));
    }
    void process(float* l, float* r, int frames) override {
        drive_.target = gainOf(param(0));
        out_.target = gainOf(param(1));
        for (int i = 0; i < frames; ++i) {
            const float d = drive_.next(), o = out_.next();
            l[i] = std::tanh(l[i] * d) * o;
            r[i] = std::tanh(r[i] * d) * o;
        }
    }
private:
    Smoothed drive_, out_;
};

class Parametric final : public Effect {
public:
    Parametric() : Effect(EffectType::Parametric) {}
    void prepare(float sr) override { sr_ = sr; left_ = right_ = {}; update(); }
    void process(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) {
            l[i] = left_.process(l[i]);
            r[i] = right_.process(r[i]);
        }
    }
private:
    void changed() override { update(); }
    void update() {
        left_.set(Biquad::Type::Peak, sr_, param(0), param(2), param(1));
        right_.set(Biquad::Type::Peak, sr_, param(0), param(2), param(1));
    }
    float sr_ = 48000;
    Biquad left_, right_;
};

/** Ganho, largura estéreo e mono. */
class Utility final : public Effect {
public:
    Utility() : Effect(EffectType::Utility) {}
    void prepare(float sr) override {
        gain_.prepare(sr);
        gain_.snap(gainOf(param(0)));
        width_.prepare(sr);
        width_.snap(wanted());
    }
    void process(float* l, float* r, int frames) override {
        gain_.target = gainOf(param(0));
        width_.target = wanted();
        for (int i = 0; i < frames; ++i) {
            const float g = gain_.next(), w = width_.next();
            const float mid = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f * w;
            l[i] = (mid + side) * g;
            r[i] = (mid - side) * g;
        }
    }
private:
    float wanted() const { return param(1) * (1 - param(2)); }
    Smoothed gain_, width_;
};

#include "effects_more.inl"
#include "convolution.inl"

} // namespace

const EffectInfo& effectInfo(EffectType type) { return kEffects[static_cast<int>(type)]; }

Effect::Effect(EffectType type) : type_(type) {
    const auto& info = effectInfo(type);
    for (int i = 0; i < info.count; ++i) values_[static_cast<std::size_t>(i)] = info.params[i].def;
}

void Effect::setParam(int index, float value) {
    const auto& info = effectInfo(type_);
    if (index < 0 || index >= info.count || !std::isfinite(value)) return;
    values_[static_cast<std::size_t>(index)] = std::clamp(value, info.params[index].min, info.params[index].max);
    changed();
}

/**
 * Vocoder de 16 bandas: o timbre do som que chega (a "portadora", ex.: um synth) é modelado pelo
 * envelope de cada faixa do som de comando (a "modulante", vindo do sidechain: a voz). Sem sidechain,
 * usa o próprio som como comando.
 */
class Vocoder final : public Effect {
public:
    static constexpr int kBands = 16;
    Vocoder() : Effect(EffectType::Vocoder) {}
    void prepare(float sr) override {
        sr_ = sr;
        for (int b = 0; b < kBands; ++b) {
            // faixas de 120 Hz a 7,5 kHz, espaçadas em oitavas
            const float f = 120.0f * std::pow(7500.0f / 120.0f, static_cast<float>(b) / (kBands - 1));
            for (auto* set : {&mod_, &car_}) {
                (*set)[static_cast<size_t>(b)][0].set(Biquad::Type::BandPass, sr, f, 5.0f);
                (*set)[static_cast<size_t>(b)][1].set(Biquad::Type::BandPass, sr, f, 5.0f);
            }
        }
        hissHp_.set(Biquad::Type::HighPass, sr, 6000.0f, 0.7f);
        mix_.prepare(sr, param(3));
        env_.fill(0.0f);
    }
    void process(float* l, float* r, int frames) override { processKeyed(l, r, l, r, frames); }
    void processKeyed(float* l, float* r, const float* keyL, const float* keyR, int frames) override {
        const float up = follow(param(0), sr_), down = follow(param(1), sr_);
        mix_.mix.target = param(3);
        const float hiss = param(2);
        for (int i = 0; i < frames; ++i) {
            const float carrier = (l[i] + r[i]) * 0.5f, voice = (keyL[i] + keyR[i]) * 0.5f;
            float sum = 0;
            for (int b = 0; b < kBands; ++b) {
                const auto k = static_cast<size_t>(b);
                const float m = std::fabs(mod_[k][0].process(mod_[k][1].process(voice)));
                env_[k] += (m > env_[k] ? up : down) * (m - env_[k]);
                sum += car_[k][1].process(car_[k][0].process(carrier)) * env_[k];
            }
            // as consoantes (S, T, F) não têm tom: entram como chiado vindo da voz
            const float wet = sum * 14.0f + hissHp_.process(voice) * hiss;
            const float m = mix_.mix.next();
            l[i] = l[i] * (1 - m) + wet * m;
            r[i] = r[i] * (1 - m) + wet * m;
        }
    }
private:
    float sr_ = 48000;
    std::array<std::array<Biquad, 2>, kBands> mod_{}, car_{};
    std::array<float, kBands> env_{};
    Biquad hissHp_;
    DryWet mix_;
};

/** Repete a última fatia do som, no ritmo do andamento: o "stutter" das músicas eletrônicas. */
class BeatRepeat final : public Effect {
public:
    BeatRepeat() : Effect(EffectType::BeatRepeat) {}
    void prepare(float sr) override {
        sr_ = sr;
        history_.assign(static_cast<size_t>(sr * 4), 0.0f);
        captured_.assign(static_cast<size_t>(sr * 4), 0.0f);
        mix_.prepare(sr, param(4));
        clock_ = 0; slice_ = 0; playing_ = false; write_ = 0;
    }
    void setTempo(float bpm) override { bpm_ = std::max(20.0f, bpm); }
    void process(float* l, float* r, int frames) override {
        const int sliceLen = std::max(64, static_cast<int>(sr_ * 60.0f / bpm_ / std::max(1.0f, std::round(param(0)))));
        const int every = std::max(1, static_cast<int>(std::round(param(1))));
        const int hold = std::max(1, static_cast<int>(std::round(param(2))));
        const bool reverse = param(3) > 0.5f;
        mix_.mix.target = param(4);
        const int room = static_cast<int>(history_.size() / 2);
        for (int i = 0; i < frames; ++i) {
            const int n = std::min(room - 1, sliceLen);
            if (clock_ == 0) { // começo de uma fatia
                if (playing_ && --left_ <= 0) playing_ = false;
                if (!playing_ && slice_ > 0 && slice_ % every == 0) { // congela a fatia que acabou de passar
                    for (int k = 0; k < n; ++k) {
                        const auto at = static_cast<size_t>((write_ - n + k + room) % room);
                        captured_[static_cast<size_t>(2 * k)] = history_[2 * at];
                        captured_[static_cast<size_t>(2 * k + 1)] = history_[2 * at + 1];
                    }
                    playing_ = true;
                    left_ = hold;
                    length_ = n;
                }
                ++slice_;
            }
            const float dryL = l[i], dryR = r[i];
            history_[static_cast<size_t>(2 * write_)] = dryL;
            history_[static_cast<size_t>(2 * write_ + 1)] = dryR;
            write_ = (write_ + 1) % room;
            float wetL = dryL, wetR = dryR;
            if (playing_ && length_ > 0) {
                const int k = reverse ? length_ - 1 - clock_ % length_ : clock_ % length_;
                wetL = captured_[static_cast<size_t>(2 * k)];
                wetR = captured_[static_cast<size_t>(2 * k + 1)];
            }
            const float m = playing_ ? mix_.mix.next() : (mix_.mix.next(), 0.0f);
            l[i] = dryL * (1 - m) + wetL * m;
            r[i] = dryR * (1 - m) + wetR * m;
            if (++clock_ >= sliceLen) clock_ = 0;
        }
    }
private:
    float sr_ = 48000, bpm_ = 120;
    std::vector<float> history_, captured_;
    int write_ = 0, clock_ = 0, slice_ = 0, left_ = 0, length_ = 0;
    bool playing_ = false;
    DryWet mix_;
};

std::unique_ptr<Effect> makeEffect(EffectType type) {
    switch (type) {
        case EffectType::Reverb: return std::make_unique<Reverb>();
        case EffectType::Delay: return std::make_unique<Delay>();
        case EffectType::Compressor: return std::make_unique<Compressor>();
        case EffectType::Limiter: return std::make_unique<Limiter>();
        case EffectType::Filter: return std::make_unique<Filter>();
        case EffectType::Distortion: return std::make_unique<Distortion>();
        case EffectType::Bitcrusher: return std::make_unique<Bitcrusher>();
        case EffectType::Chorus:
        case EffectType::Flanger: return std::make_unique<ModDelay>(type);
        case EffectType::Phaser: return std::make_unique<Phaser>();
        case EffectType::Tremolo: return std::make_unique<Tremolo>();
        case EffectType::AutoPan: return std::make_unique<AutoPan>();
        case EffectType::Gate: return std::make_unique<Gate>();
        case EffectType::PingPong: return std::make_unique<PingPong>();
        case EffectType::RingMod: return std::make_unique<RingMod>();
        case EffectType::AutoWah: return std::make_unique<AutoWah>();
        case EffectType::Saturator: return std::make_unique<Saturator>();
        case EffectType::Parametric: return std::make_unique<Parametric>();
        case EffectType::Utility: return std::make_unique<Utility>();
        case EffectType::VintageComp: return std::make_unique<VintageComp>();
        case EffectType::Maximizer: return std::make_unique<Maximizer>();
        case EffectType::DeEsser: return std::make_unique<DeEsser>();
        case EffectType::Multiband: return std::make_unique<Multiband>();
        case EffectType::Transient: return std::make_unique<Transient>();
        case EffectType::GraphicEq: return std::make_unique<GraphicEq>();
        case EffectType::DynamicEq: return std::make_unique<DynamicEq>();
        case EffectType::TapeDelay: return std::make_unique<TapeDelay>();
        case EffectType::Vibrato: return std::make_unique<Vibrato>();
        case EffectType::Amp: return std::make_unique<Amp>();
        case EffectType::Phase: return std::make_unique<Phase>();
        case EffectType::TestTone: return std::make_unique<TestTone>();
        case EffectType::Tuner: return std::make_unique<Tuner>();
        case EffectType::Convolution: return std::make_unique<Convolution>(nullptr, nullptr, 0, 44100.0f);
        case EffectType::Vocoder: return std::make_unique<Vocoder>();
        case EffectType::BeatRepeat: return std::make_unique<BeatRepeat>();
        case EffectType::External: break;
    }
    return nullptr;
}

std::unique_ptr<Effect> makeConvolution(const float* left, const float* right, int frames, float rate) {
    return std::make_unique<Convolution>(left, right, frames, rate);
}

} // namespace zest
