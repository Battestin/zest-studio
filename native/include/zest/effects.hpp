// Efeitos de insert. Toda a memória é alocada em prepare(), nunca em process() nem em setParam().
#pragma once
#include "dsp.hpp"
#include <array>
#include <memory>

namespace zest {

enum class EffectType {
    Reverb, Delay, Compressor, Limiter, Filter, Distortion, Bitcrusher, Chorus, Flanger, Phaser, Tremolo, AutoPan,
    Gate, PingPong, RingMod, AutoWah, Saturator, Parametric, Utility, // novos só no fim
    VintageComp, Maximizer, DeEsser, Multiband, Transient, GraphicEq, DynamicEq, TapeDelay, Vibrato, Amp, Phase, TestTone,
    Tuner, Convolution, Vocoder, BeatRepeat,
    External             // plugin VST3: criado pelo app, não por makeEffect()
};
constexpr int kEffectTypes = 35;
constexpr int kMaxParams = 8;

/** Como mostrar o valor de um parâmetro. */
enum class Unit { Percent, Decibels, Hertz, Millis, Seconds, Steps, Ratio, Bits, FilterType, Number, Toggle, CompType, ToneType, Key, ScaleType,
                  Length, Limit, Cents, Volume, Note };
/** Parâmetros que só aceitam números inteiros. */
inline bool isChoice(Unit u) {
    return u == Unit::Steps || u == Unit::Bits || u == Unit::FilterType || u == Unit::Toggle || u == Unit::CompType
           || u == Unit::ToneType || u == Unit::Key || u == Unit::ScaleType;
}

struct ParamInfo {
    const char* key;   // mesmo nome usado na versão web e no arquivo do projeto
    const char* label;
    float min, max, def;
    Unit unit;
};

struct EffectInfo {
    const char* key;
    const char* name;
    int count;
    ParamInfo params[kMaxParams];
};

/** A tabela única de efeitos e parâmetros, usada pelo motor, pelo projeto e pela interface. */
const EffectInfo& effectInfo(EffectType type);

class Effect {
public:
    virtual ~Effect() = default;
    /** Chame antes de entregar ao motor. Aloca tudo o que o efeito vai precisar. */
    virtual void prepare(float sampleRate) = 0;
    virtual void process(float* left, float* right, int frames) = 0;
    /** Com sidechain: reage ao som `key` em vez do próprio. O compressor e o gate usam. */
    virtual void processKeyed(float* left, float* right, const float* /*keyLeft*/, const float* /*keyRight*/, int frames) {
        process(left, right, frames);
    }
    /** Atraso que o efeito introduz, em amostras. O mixer compensa nos outros caminhos. */
    virtual int latency() const { return 0; }
    /** Depois de entregue ao motor, só a thread de áudio chama isto. Não aloca. */
    void setParam(int index, float value);
    virtual void setTempo(float) {}
    /** Esquece o som que ainda estava nele. Na thread de áudio: não aloca. */
    virtual void reset() {}

    EffectType type() const { return type_; }
    float param(int index) const { return values_[static_cast<std::size_t>(index)]; }

protected:
    explicit Effect(EffectType type);
    virtual void changed() {}

private:
    const EffectType type_;
    std::array<float, kMaxParams> values_{};
};

/** Cria o efeito com os valores padrão. */
std::unique_ptr<Effect> makeEffect(EffectType type);
/** Reverb por convolução com a resposta de um ambiente (copiada; no máximo 6 s). */
std::unique_ptr<Effect> makeConvolution(const float* left, const float* right, int frames, float rate);

} // namespace zest
