// Os controles de um canal, com nome e faixa: usados pela janela do canal, pela automação e pelos botões MIDI.
#pragma once
#include "zest/effects.hpp"
#include "zest/engine.hpp"
#include <vector>

struct Param {
    const char* label;
    zest::ChannelField field;
    float low, high;
    zest::Unit unit;
    int type = -1;           // o zest::Instrument que tem este controle; -1: todos
    const char* part = "";   // nos que todos têm: de que parte da janela ele é
};

/** Onde está cada controle. */
namespace fields {
using namespace zest;
template <float Channel::*M> float& own(Channel& c) { return c.*M; }
template <int T, float Envelope::*M> float& envelope(Channel& c) { return c.envelopes[T].*M; }
template <int T, float Lfo::*M> float& lfo(Channel& c) { return c.lfos[T].*M; }
template <float Arpeggio::*M> float& arp(Channel& c) { return c.arp.*M; }
template <float Echo::*M> float& echo(Channel& c) { return c.echo.*M; }
template <float Tracking::*M> float& byVelocity(Channel& c) { return c.byVelocity.*M; }
template <float Tracking::*M> float& byKey(Channel& c) { return c.byKey.*M; }

template <int T>
void addTarget(std::vector<Param>& out, const char* name) {
    const auto percent = Unit::Percent;
    out.insert(out.end(), {{"Espera do envelope", envelope<T, &Envelope::delay>, 0, 1, percent, -1, name},
                           {"Ataque do envelope", envelope<T, &Envelope::attack>, 0, 1, percent, -1, name},
                           {"Topo do envelope", envelope<T, &Envelope::hold>, 0, 1, percent, -1, name},
                           {"Queda do envelope", envelope<T, &Envelope::decay>, 0, 1, percent, -1, name},
                           {"Sustentação do envelope", envelope<T, &Envelope::sustain>, 0, 1, percent, -1, name},
                           {"Soltura do envelope", envelope<T, &Envelope::release>, 0, 1, percent, -1, name},
                           {"Curva do ataque", envelope<T, &Envelope::attackTension>, -1, 1, percent, -1, name},
                           {"Curva da queda", envelope<T, &Envelope::decayTension>, -1, 1, percent, -1, name},
                           {"Curva da soltura", envelope<T, &Envelope::releaseTension>, -1, 1, percent, -1, name},
                           {"Quantidade do envelope", envelope<T, &Envelope::amount>, -1, 1, percent, -1, name},
                           {"Espera do LFO", lfo<T, &Lfo::delay>, 0, 1, percent, -1, name},
                           {"Entrada do LFO", lfo<T, &Lfo::attack>, 0, 1, percent, -1, name},
                           {"Quantidade do LFO", lfo<T, &Lfo::amount>, -1, 1, percent, -1, name},
                           {"Velocidade do LFO", lfo<T, &Lfo::speed>, 0, 1, percent, -1, name}});
}
} // namespace fields

/** Os que todo canal tem. A ordem vai nos arquivos: novos só no fim. */
inline const std::vector<Param>& commonParams() {
    using namespace fields;
    static const auto all = [] {
        std::vector<Param> out;
        addTarget<0>(out, "Pan");
        addTarget<1>(out, "Volume");
        addTarget<2>(out, "Mod X");
        addTarget<3>(out, "Mod Y");
        addTarget<4>(out, "Pitch");
        const auto percent = Unit::Percent;
        const char* const levels = "Ajuste de níveis";
        const char* const velocity = "Pela força";
        const char* const key = "Pela tecla";
        const char* const arpeggio = "Arpejador";
        const char* const echoes = "Eco";
        out.insert(out.end(), {{"Pan", own<&Channel::panOffset>, -1, 1, percent, -1, levels},
                               {"Volume", own<&Channel::volumeOffset>, 0, 2, Unit::Volume, -1, levels},
                               {"Mod X", own<&Channel::xOffset>, -1, 1, percent, -1, levels},
                               {"Mod Y", own<&Channel::yOffset>, -1, 1, percent, -1, levels},
                               {"Tempo do portamento", own<&Channel::portaTime>, 0, kLongestNote, Unit::Length},
                               {"Duração máxima da nota", own<&Channel::gate>, 0.125f, kLongestNote, Unit::Limit},
                               {"Atraso das notas", own<&Channel::shift>, 0, 1, Unit::Length},
                               {"Tempo", arp<&Arpeggio::time>, 0.125f, kLongestNote, Unit::Limit, -1, arpeggio},
                               {"Duração", arp<&Arpeggio::gate>, 0, 1, percent, -1, arpeggio},
                               {"Volume das repetições", echo<&Echo::feedback>, 0, 2, percent, -1, echoes},
                               {"Pan", echo<&Echo::pan>, -1, 1, percent, -1, echoes},
                               {"Mod X", echo<&Echo::x>, -1, 1, percent, -1, echoes},
                               {"Mod Y", echo<&Echo::y>, -1, 1, percent, -1, echoes},
                               {"Pitch", echo<&Echo::pitch>, -12, 12, Unit::Cents, -1, echoes},
                               {"Tempo", echo<&Echo::time>, 0, 8, Unit::Length, -1, echoes},
                               {"Meio", byVelocity<&Tracking::middle>, 0, 1, percent, -1, velocity},
                               {"Pan", byVelocity<&Tracking::pan>, -1, 1, percent, -1, velocity},
                               {"Mod X", byVelocity<&Tracking::x>, -1, 1, percent, -1, velocity},
                               {"Mod Y", byVelocity<&Tracking::y>, -1, 1, percent, -1, velocity},
                               {"Meio", byKey<&Tracking::middle>, 0, 120, Unit::Note, -1, key},
                               {"Pan", byKey<&Tracking::pan>, -1, 1, percent, -1, key},
                               {"Mod X", byKey<&Tracking::x>, -1, 1, percent, -1, key},
                               {"Mod Y", byKey<&Tracking::y>, -1, 1, percent, -1, key},
                               {"Afinação fina", own<&Channel::fine>, -1, 1, Unit::Cents},
                               {"Pitch do canal", own<&Channel::tune>, -48, 48, Unit::Cents},
                               {"Início do áudio", own<&Channel::startOffset>, 0, 1, percent},
                               {"Início do loop", own<&Channel::loopStart>, 0, 1, percent},
                               {"Fim do loop", own<&Channel::loopEnd>, 0, 1, percent},
                               {"Filtro", own<&Channel::sampleCutoff>, kLowCutoff, kNoFilter, Unit::Hertz},
                               {"Ressonância", own<&Channel::resonance>, kLowQ, kHighQ, Unit::Number}});
        return out;
    }();
    return all;
}

/** Os próprios de cada instrumento, na ordem da janela dele. */
inline const std::vector<Param>& instrumentParams() {
    using namespace fields;
    static const auto all = [] {
        constexpr auto synth = static_cast<int>(Instrument::Synth), grains = static_cast<int>(Instrument::Sampler), fm = static_cast<int>(Instrument::FM),
                       pluck = static_cast<int>(Instrument::Pluck), bass = static_cast<int>(Instrument::Bass808), grand = static_cast<int>(Instrument::Grand),
                       organ = static_cast<int>(Instrument::Organ);
        return std::vector<Param>{
            {"Ataque", own<&Channel::attack>, 0.001f, 2, Unit::Millis, synth},
            {"Decay", own<&Channel::decay>, 0.01f, 2, Unit::Millis, synth},
            {"Sustain", own<&Channel::sustain>, 0, 1, Unit::Percent, synth},
            {"Release", own<&Channel::release>, 0.01f, 3, Unit::Millis, synth},
            {"Cutoff", own<&Channel::cutoff>, 60, 16000, Unit::Hertz, synth},
            {"Ressonância", own<&Channel::resonance>, 0.1f, 20, Unit::Number, synth},
            {"Detune", own<&Channel::detune>, 0, 50, Unit::Number, synth},
            {"Uníssono", own<&Channel::unison>, 1, 7, Unit::Number, synth},
            {"Ruído", own<&Channel::noise>, 0, 1, Unit::Percent, synth},
            {"Env no filtro", own<&Channel::filterEnvelope>, -1, 1, Unit::Percent, synth},
            {"LFO rapidez", own<&Channel::lfoRate>, 0.05f, 30, Unit::Hertz, synth},
            {"LFO força", own<&Channel::lfoDepth>, 0, 1, Unit::Percent, synth},
            {"Wavetable", own<&Channel::shape>, 0, 1, Unit::Percent, synth},
            // o sampler só tem estes quando toca em grãos
            {"Ataque", own<&Channel::attack>, 0.001f, 2, Unit::Millis, grains},
            {"Decay", own<&Channel::decay>, 0.01f, 2, Unit::Millis, grains},
            {"Sustain", own<&Channel::sustain>, 0, 1, Unit::Percent, grains},
            {"Release", own<&Channel::release>, 0.01f, 3, Unit::Millis, grains},
            {"Grão", own<&Channel::grainSize>, 0.01f, 0.5f, Unit::Millis, grains},
            {"Posição", own<&Channel::grainPosition>, 0, 1, Unit::Percent, grains},
            {"Varredura", own<&Channel::grainScan>, 0, 2, Unit::Percent, grains},
            {"Razão", own<&Channel::ratio>, 0.25f, 12, Unit::Number, fm},
            {"Intensidade", own<&Channel::amount>, 0, 12, Unit::Number, fm},
            {"Decay", own<&Channel::decay>, 0.01f, 2, Unit::Millis, fm},
            {"Release", own<&Channel::release>, 0.01f, 3, Unit::Millis, fm},
            {"Abafamento", own<&Channel::damping>, 0, 1, Unit::Percent, pluck},
            {"Release", own<&Channel::release>, 0.01f, 1, Unit::Millis, pluck},
            {"Duração", own<&Channel::length>, 0.1f, 3, Unit::Seconds, bass},
            {"Drive", own<&Channel::drive>, 0, 1, Unit::Percent, bass},
            {"Release", own<&Channel::release>, 0.05f, 2, Unit::Millis, grand},
            {"Abafamento", own<&Channel::damping>, 0, 1, Unit::Percent, organ},
            {"Release", own<&Channel::release>, 0.01f, 1, Unit::Millis, organ},
            {"2º harmônico", own<&Channel::h2>, 0, 1, Unit::Percent, organ},
            {"3º harmônico", own<&Channel::h3>, 0, 1, Unit::Percent, organ},
            {"4º harmônico", own<&Channel::h4>, 0, 1, Unit::Percent, organ},
            {"6º harmônico", own<&Channel::h6>, 0, 1, Unit::Percent, organ},
        };
    }();
    return all;
}

/** O instrumento deste canal tem o controle? */
inline bool belongs(const Param& p, const zest::Channel& c) {
    return p.type == static_cast<int>(c.type) && (c.type != zest::Instrument::Sampler || c.sampleMode == zest::SampleMode::Granular);
}
inline float valueIn(const zest::Channel& c, zest::ChannelField field) { return field(const_cast<zest::Channel&>(c)); }

/** Número que identifica um controle de canal nos arquivos, ou -1; e o inverso, nulo se não existe. */
int channelParamIndex(zest::ChannelField field);
zest::ChannelField channelParamField(int index);
/** O nome e a faixa do controle naquele canal, ou nulo. */
const Param* paramOf(const zest::Channel& c, zest::ChannelField field);
