// Os controles de cada instrumento, com nome e faixa: usados pela janela do canal e pela automação.
#pragma once
#include "zest/effects.hpp"
#include "zest/engine.hpp"

struct Param {
    zest::Instrument type;
    const char* label;
    float zest::Channel::*field;
    float low, high;
    zest::Unit unit;
};
// os mesmos controles e faixas da versão web
inline const Param kParams[] = {
    {zest::Instrument::Synth, "Ataque", &zest::Channel::attack, 0.001f, 2, zest::Unit::Millis},
    {zest::Instrument::Synth, "Decay", &zest::Channel::decay, 0.01f, 2, zest::Unit::Millis},
    {zest::Instrument::Synth, "Sustain", &zest::Channel::sustain, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Synth, "Release", &zest::Channel::release, 0.01f, 3, zest::Unit::Millis},
    {zest::Instrument::Synth, "Cutoff", &zest::Channel::cutoff, 60, 16000, zest::Unit::Hertz},
    {zest::Instrument::Synth, "Ressonância", &zest::Channel::resonance, 0.1f, 20, zest::Unit::Number},
    {zest::Instrument::Synth, "Detune", &zest::Channel::detune, 0, 50, zest::Unit::Number},
    {zest::Instrument::Synth, "Uníssono", &zest::Channel::unison, 1, 7, zest::Unit::Number},
    {zest::Instrument::Synth, "Ruído", &zest::Channel::noise, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Synth, "Env no filtro", &zest::Channel::filterEnvelope, -1, 1, zest::Unit::Percent},
    {zest::Instrument::Synth, "LFO rapidez", &zest::Channel::lfoRate, 0.05f, 30, zest::Unit::Hertz},
    {zest::Instrument::Synth, "LFO força", &zest::Channel::lfoDepth, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Synth, "Wavetable", &zest::Channel::shape, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Sampler, "Ataque", &zest::Channel::attack, 0.001f, 2, zest::Unit::Millis},
    {zest::Instrument::Sampler, "Decay", &zest::Channel::decay, 0.01f, 2, zest::Unit::Millis},
    {zest::Instrument::Sampler, "Sustain", &zest::Channel::sustain, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Sampler, "Release", &zest::Channel::release, 0.01f, 3, zest::Unit::Millis},
    {zest::Instrument::Sampler, "Filtro", &zest::Channel::sampleCutoff, 60, zest::kNoFilter, zest::Unit::Hertz},
    {zest::Instrument::Sampler, "Ressonância", &zest::Channel::resonance, 0.1f, 20, zest::Unit::Number},
    {zest::Instrument::Sampler, "Grão", &zest::Channel::grainSize, 0.01f, 0.5f, zest::Unit::Millis},
    {zest::Instrument::Sampler, "Posição", &zest::Channel::grainPosition, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Sampler, "Varredura", &zest::Channel::grainScan, 0, 2, zest::Unit::Percent},
    {zest::Instrument::FM, "Razão", &zest::Channel::ratio, 0.25f, 12, zest::Unit::Number},
    {zest::Instrument::FM, "Intensidade", &zest::Channel::amount, 0, 12, zest::Unit::Number},
    {zest::Instrument::FM, "Decay", &zest::Channel::decay, 0.01f, 2, zest::Unit::Millis},
    {zest::Instrument::FM, "Release", &zest::Channel::release, 0.01f, 3, zest::Unit::Millis},
    {zest::Instrument::Pluck, "Abafamento", &zest::Channel::damping, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Pluck, "Release", &zest::Channel::release, 0.01f, 1, zest::Unit::Millis},
    {zest::Instrument::Bass808, "Duração", &zest::Channel::length, 0.1f, 3, zest::Unit::Seconds},
    {zest::Instrument::Bass808, "Drive", &zest::Channel::drive, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Grand, "Release", &zest::Channel::release, 0.05f, 2, zest::Unit::Millis},
    {zest::Instrument::Organ, "Abafamento", &zest::Channel::damping, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Organ, "Release", &zest::Channel::release, 0.01f, 1, zest::Unit::Millis},
    {zest::Instrument::Organ, "2º harmônico", &zest::Channel::h2, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Organ, "3º harmônico", &zest::Channel::h3, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Organ, "4º harmônico", &zest::Channel::h4, 0, 1, zest::Unit::Percent},
    {zest::Instrument::Organ, "6º harmônico", &zest::Channel::h6, 0, 1, zest::Unit::Percent},
};
