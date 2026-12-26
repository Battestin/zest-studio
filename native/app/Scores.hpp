// Notas do piano roll guardadas fora do projeto: no formato do Zest (.zscore), com tudo o que cada nota tem, ou em MIDI,
// que qualquer programa lê.
#pragma once
#include "MidiSong.hpp"

namespace scores {
using Notes = std::vector<zest::Note>;

/** Guarda estas notas; a extensão do arquivo decide o formato. */
juce::Result save(const Notes& notes, const juce::File& file, float tempo, zest::Meter meter);
/** Lê as notas de um arquivo e põe todas neste canal. */
juce::Result load(const juce::File& file, int channel, Notes& out);
/** As notas de um MIDI já lido, todas neste canal; a cor diz o canal MIDI, se houver mais de um. */
Notes notesOf(const midi::Song& song, int channel);
/** As mesmas notas como MIDI dentro de um texto, para a área de transferência do sistema. */
juce::String toText(const Notes& notes, float tempo, zest::Meter meter);
/** Falso se o texto não veio de `toText`. */
bool fromText(const juce::String& text, int channel, Notes& out);
} // namespace scores
