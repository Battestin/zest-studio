// O que há num arquivo MIDI, já em passos, e o que a pessoa escolheu trazer dele.
#pragma once
#include "Project.hpp"
#include <array>
#include <deque>
#include <set>

namespace midi {

/** As escolhas da janela de importar. Assim como estão, são as do FL ao abrir. */
struct Pick {
    int track = -1;                  // -1: todas
    juce::uint32 channels = 0xffff;  // um bit por canal MIDI
    enum Target { Own, Out } target = Own; // instrumentos do Zest ou saída MIDI
    bool fresh = true;       // projeto novo; senão, entra no que está aberto
    bool realign = false;    // tira o silêncio do começo
    bool meters = true;      // as mudanças de compasso também vêm
    bool perTrack = true;    // um canal por pista; senão, um por canal MIDI
    bool mixer = true;       // cada canal novo no próximo canal livre do mixer
    bool zero = false;       // nota com força zero é nota, e não o fim de outra
    bool blend = false;      // piano roll: junta com as notas que já estão lá

    bool takes(int trackIndex, int channel) const { return (track < 0 || track == trackIndex) && ((channels >> (channel - 1)) & 1u) != 0; }
};

struct Song {
    struct Event {
        zest::Note note; // `channel` ainda não diz nada
        int track = 0, channel = 1; // o canal MIDI, de 1 a 16
    };
    std::vector<Event> notes;
    std::vector<zest::MeterChange> meters;
    float tempo = 0; // 0: o arquivo não diz
    juce::StringArray tracks; // o nome de cada pista; vazio: sem nome
    std::array<int, 16> programs{}; // o instrumento de cada canal; -1: não diz
    juce::uint32 used = 0;    // os canais MIDI com notas
    int lost = 0;             // notas que não cabem num pattern

    /** Há o que escolher: mais de uma pista ou de um canal com notas. */
    bool mixed() const;
};

/** Lê tudo o que o arquivo tem; `zero` como em `Pick`. */
juce::Result read(juce::InputStream& stream, bool zero, Song& out);
juce::Result read(const juce::File& file, bool zero, Song& out);
/** Só as notas escolhidas, alinhadas se for o caso; os compassos andam junto. */
Song picked(const Song& song, const Pick& pick);
/** Os compassos como marcadores do pattern, no lugar dos que já estavam nesses pontos. */
void putMeters(std::vector<Marker>& markers, const std::vector<zest::MeterChange>& meters);

} // namespace midi

/** Põe as notas escolhidas no projeto: um pattern com o nome do arquivo e os canais dele num grupo. */
juce::Result importMidi(Project& project, const midi::Song& song, const midi::Pick& pick, const juce::String& name, int* notes = nullptr, int* left = nullptr);
/** O arquivo inteiro, no projeto que está aberto. `notes`: quantas entraram; `left`: quantas não couberam. */
juce::Result importMidi(Project& project, const juce::File& file, int* notes = nullptr, int* left = nullptr);
