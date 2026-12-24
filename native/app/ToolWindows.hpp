// As janelas que o piano roll abre: as ferramentas de notas, os scripts, as propriedades de uma nota e a mudança de compasso.
// Enquanto uma está aberta, as notas da tela são a prévia; Aceitar guarda um passo só no desfazer e fechar devolve as de antes.
#pragma once
#include "PianoRoll.hpp"

/** Riff e Chords ainda não têm janela: devolve nullptr. */
std::unique_ptr<Dialog> makeToolWindow(PianoRoll& roll, PianoRoll::Box which);
std::unique_ptr<Dialog> makeNoteWindow(PianoRoll& roll, int note);
std::unique_ptr<Dialog> makeSignatureWindow(zest::Meter now, std::function<void(zest::Meter)> done);

/** Ferramentas menores, todas com o mesmo tipo de janela: campos com número, listas e luzes. */
namespace scripts {
inline constexpr int kCount = 5;
inline constexpr const char* kNames[kCount] = {"Arpejador", "Ritmo euclidiano", "Humanizar", "Repetidor de notas", "Selecionar pela força e mais"};
} // namespace scripts
std::unique_ptr<Dialog> makeScriptWindow(PianoRoll& roll, int which);
