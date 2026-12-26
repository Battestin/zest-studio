// Escalas e acordes usados no piano roll (carimbo, destaque, ajuste) e no teclado do computador.
#pragma once
#include <cstddef>
#include <array>
#include <cstdint>
#include <initializer_list>

namespace scales {

struct Scale {
    const char* name;
    std::uint16_t notes; // bit n ligado: a nota n semitons acima da tônica faz parte
    int group;           // 0 maiores, 1 menores, 2 outras
};

constexpr std::uint16_t set(std::initializer_list<int> steps) {
    unsigned bits = 0;
    for (const int s : steps) bits |= 1u << s;
    return static_cast<std::uint16_t>(bits);
}

/** Na ordem dos menus: maiores, menores e as outras. */
inline constexpr std::array<Scale, 38> kScales = {{
    {"Maior (jônica)", set({0, 2, 4, 5, 7, 9, 11}), 0},
    {"Maior bebop", set({0, 2, 4, 5, 7, 8, 9, 11}), 0},
    {"Maior búlgara", set({0, 2, 5, 6, 8, 9, 11}), 0},
    {"Maior hexatônica", set({0, 2, 4, 5, 7, 9}), 0},
    {"Maior pentatônica", set({0, 2, 4, 7, 9}), 0},
    {"Maior persa", set({0, 1, 4, 5, 6, 8, 11}), 0},
    {"Maior polimodal", set({0, 2, 3, 5, 6, 8, 10, 11}), 0},
    {"Menor harmônica", set({0, 2, 3, 5, 7, 8, 11}), 1},
    {"Menor húngara", set({0, 2, 3, 6, 7, 8, 11}), 1},
    {"Menor melódica", set({0, 2, 3, 5, 7, 9, 11}), 1},
    {"Menor natural (eólia)", set({0, 2, 3, 5, 7, 8, 10}), 1},
    {"Menor napolitana", set({0, 1, 3, 5, 7, 8, 11}), 1},
    {"Menor pentatônica", set({0, 3, 5, 7, 10}), 1},
    {"Menor polimodal", set({0, 1, 2, 4, 5, 7, 8, 10}), 1},
    {"Menor romena", set({0, 2, 3, 6, 7, 9, 10}), 1},
    {"Outra: árabe", set({0, 1, 4, 5, 7, 8, 11}), 2},
    {"Outra: bebop dominante", set({0, 2, 4, 5, 7, 9, 10, 11}), 2},
    {"Outra: blues", set({0, 3, 5, 6, 7, 10}), 2},
    {"Outra: blues de nove notas", set({0, 2, 3, 4, 5, 6, 7, 9, 10}), 2},
    {"Outra: diminuta", set({0, 2, 3, 5, 6, 8, 9, 11}), 2},
    {"Outra: dórica", set({0, 2, 3, 5, 7, 9, 10}), 2},
    {"Outra: oriental", set({0, 2, 3, 5, 7, 8, 10, 11}), 2},
    {"Outra: egípcia", set({0, 2, 5, 7, 10}), 2},
    {"Outra: enigmática", set({0, 1, 4, 6, 8, 10, 11}), 2},
    {"Outra: hirajoshi", set({0, 2, 3, 7, 8}), 2},
    {"Outra: iwato", set({0, 1, 5, 6, 10}), 2},
    {"Outra: japonesa insen", set({0, 1, 5, 7, 10}), 2},
    {"Outra: lócria", set({0, 1, 3, 5, 6, 8, 10}), 2},
    {"Outra: superlócria", set({0, 1, 3, 4, 6, 8, 10}), 2},
    {"Outra: lídia", set({0, 2, 4, 6, 7, 9, 11}), 2},
    {"Outra: mixolídia", set({0, 2, 4, 5, 7, 9, 10}), 2},
    {"Outra: napolitana", set({0, 1, 3, 5, 7, 9, 11}), 2},
    {"Outra: frígia", set({0, 1, 3, 5, 7, 8, 10}), 2},
    {"Outra: frígia dominante", set({0, 1, 4, 5, 7, 8, 10}), 2},
    {"Outra: piongio", set({0, 2, 5, 7, 9, 10}), 2},
    {"Outra: prometeu", set({0, 2, 4, 6, 9, 10}), 2},
    {"Outra: tons inteiros", set({0, 2, 4, 6, 8, 10}), 2},
    {"Cromática", set({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}), 2},
}};
constexpr int kChromatic = 37; // não aparece nos menus: é o mesmo que nenhuma escala
constexpr int kMajor = 0, kMinor = 10;

inline bool contains(int scale, int root, int key) { return (kScales[static_cast<std::size_t>(scale)].notes >> (((key - root) % 12 + 12) % 12)) & 1; }
/** A nota do grau `degree` (0 = tônica; passa de oitava em oitava). */
inline int degree(int scale, int degree) {
    int notes[12], count = 0;
    for (int n = 0; n < 12; ++n)
        if ((kScales[static_cast<std::size_t>(scale)].notes >> n) & 1) notes[count++] = n;
    const int octave = degree >= 0 ? degree / count : (degree - count + 1) / count;
    return octave * 12 + notes[degree - octave * count];
}
/** A nota da escala mais perto da tecla. */
inline int nearest(int scale, int root, int key) {
    for (int d = 0; d < 7; ++d) {
        if (contains(scale, root, key - d)) return key - d;
        if (contains(scale, root, key + d)) return key + d;
    }
    return key;
}

/** Um acorde pronto do carimbo; `notes` em semitons a partir da nota clicada, -1 termina. */
struct Chord {
    const char* name;
    std::array<int, 5> notes;
};
inline constexpr std::array<Chord, 13> kChordStamps = {{
    {"Aumentado", {0, 4, 8, -1, -1}},
    {"Diminuto", {0, 3, 6, -1, -1}},
    {"Quinta", {0, 7, -1, -1, -1}},
    {"Quinta com nona", {0, 7, 14, -1, -1}},
    {"Quinta com oitava", {0, 7, 12, -1, -1}},
    {"Maior", {0, 4, 7, -1, -1}},
    {"Maior com sétima", {0, 4, 7, 11, -1}},
    {"Menor", {0, 3, 7, -1, -1}},
    {"Menor com sétima", {0, 3, 7, 10, -1}},
    {"Menor com nona", {0, 3, 7, 10, 14}},
    {"Oitava", {0, 12, -1, -1, -1}},
    {"Suspenso 2", {0, 2, 7, -1, -1}},
    {"Suspenso 4", {0, 5, 7, -1, -1}},
}};
/** "Avançados": os acordes do arpejador, pelo nome, na ordem do menu. */
inline constexpr const char* kAdvancedChords[] = {
    "6", "6add9", "6sus4", "7", "7♯5", "7♯5♯9", "7♯5♭9", "7♯9", "7♯11", "7add11", "7add13", "7♭5", "7♭5♭9", "7♭9", "7sus4", "9", "9♯5", "9♯11",
    "9♭5", "9♭13", "9sus4", "11", "11♭9", "13", "13♯9", "13♭5♭9", "13♭9", "add9", "aum", "aum sus4", "m6", "m6add9", "m7", "m7add11", "m7add13",
    "m7♭5", "m7♭9", "m9", "m9♭5", "m9-Maj7", "m11", "m13", "madd9", "Maj7", "Maj7♯5", "Maj7♯11", "Maj7add13", "Maj7♭5", "Maj9", "Maj9♯5",
    "Maj9♯11", "Maj9sus4", "Maj11", "Maj13", "Maj♭5", "Maior", "m♭5", "menor", "m-Maj7", "m-Maj7add11", "m-Maj7add13", "m-Maj11", "m-Maj13",
    "sus2", "sus4", "tri"};

} // namespace scales
