// A janela de importar MIDI: quais pistas e canais, e o que criar com eles.
#pragma once
#include "Dialog.hpp"
#include "MidiSong.hpp"

/** `score`: importando no piano roll, onde não há canais para criar. */
std::unique_ptr<Dialog> makeMidiWindow(const midi::Song& song, midi::Pick start, bool score, std::function<void(midi::Pick)> done);

namespace midi {
/** Quando a janela aparece ao soltar um arquivo; cada opção tem a sua tecla. */
enum Ask { WhenNeeded, Always, Never };
constexpr const char* kAskKeys[] = {"midi.janela.precisa", "midi.janela.sempre", "midi.janela.nunca"};
constexpr int kAskMods[] = {0, 4, 2}; // 0 nenhuma, 2 Shift, 4 Alt
/** Com as teclas apertadas agora, a janela deve aparecer? */
bool asks(const Song& song, juce::ModifierKeys mods);
} // namespace midi
