// Harmonia: escolhe acordes que combinam com uma escala, com as notas que já existem e com o acorde de antes.
// Sem interface, para poder ser testada sozinha.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace harmony {

/** O tom da música; `scale` é uma de scales::kScales. */
struct Key {
    int root = 0, scale = 0;
};
struct Chord {
    int root = -1;          // 0 a 11; -1: nenhum
    std::vector<int> notes; // semitons acima da tônica, do grave ao agudo
    int degree = 0;         // em que grau do tom ele está (0 a 6)
    bool contains(int key) const;
};

/** Quanto um grau costuma vir depois de outro na música tonal; de -1, quanto ele costuma abrir a música. */
float flow(int from, int to);
/** O acorde de três notas em cima de um grau (0 a 6) do tom. */
Chord triad(Key key, int degree);
/** Um acorde para estas teclas (pode não haver nenhuma), que soe bem depois de `before`. Cada vez pode sair outro. */
Chord choose(Key key, const std::vector<int>& melody, const Chord& before, juce::Random& dice);
/** As teclas do acorde, com `top` na ponta aguda. */
std::vector<int> below(const Chord& chord, int top);
/** As teclas do acorde, com a mais grave o mais perto possível de `low`. */
std::vector<int> above(const Chord& chord, int low);
/** As teclas do acorde na inversão mais perto de `before`; sem nada antes, perto de `middle`. */
std::vector<int> nearest(const Chord& chord, const std::vector<int>& before, int middle);

} // namespace harmony
