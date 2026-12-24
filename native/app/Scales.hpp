// Escalas e acordes usados no piano roll (carimbo, destaque, ajuste) e no teclado do computador.
#pragma once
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

inline constexpr std::array<Scale, 35> kScales = {{
    {"Maior (jônica)", set({0, 2, 4, 5, 7, 9, 11}), 0},
    {"Maior bebop", set({0, 2, 4, 5, 7, 8, 9, 11}), 0},
    {"Maior hexatônica", set({0, 2, 4, 5, 7, 9}), 0},
    {"Maior pentatônica", set({0, 2, 4, 7, 9}), 0},
    {"Maior persa", set({0, 1, 4, 5, 6, 8, 11}), 0},
    {"Menor harmônica", set({0, 2, 3, 5, 7, 8, 11}), 1},
    {"Menor húngara", set({0, 2, 3, 6, 7, 8, 11}), 1},
    {"Menor melódica", set({0, 2, 3, 5, 7, 9, 11}), 1},
    {"Menor natural (eólica)", set({0, 2, 3, 5, 7, 8, 10}), 1},
    {"Menor napolitana", set({0, 1, 3, 5, 7, 8, 11}), 1},
    {"Menor pentatônica", set({0, 3, 5, 7, 10}), 1},
    {"Menor romena", set({0, 2, 3, 6, 7, 9, 10}), 1},
    {"Árabe", set({0, 1, 4, 5, 7, 8, 11}), 2},
    {"Bebop dominante", set({0, 2, 4, 5, 7, 9, 10, 11}), 2},
    {"Blues", set({0, 3, 5, 6, 7, 10}), 2},
    {"Blues nonatônica", set({0, 2, 3, 4, 5, 6, 7, 9, 10}), 2},
    {"Diminuta", set({0, 2, 3, 5, 6, 8, 9, 11}), 2},
    {"Dórica", set({0, 2, 3, 5, 7, 9, 10}), 2},
    {"Egípcia", set({0, 2, 5, 7, 10}), 2},
    {"Enigmática", set({0, 1, 4, 6, 8, 10, 11}), 2},
    {"Hirajoshi", set({0, 2, 3, 7, 8}), 2},
    {"Iwato", set({0, 1, 5, 6, 10}), 2},
    {"Japonesa insen", set({0, 1, 5, 7, 10}), 2},
    {"Lócria", set({0, 1, 3, 5, 6, 8, 10}), 2},
    {"Superlócria", set({0, 1, 3, 4, 6, 8, 10}), 2},
    {"Lídia", set({0, 2, 4, 6, 7, 9, 11}), 2},
    {"Mixolídia", set({0, 2, 4, 5, 7, 9, 10}), 2},
    {"Napolitana", set({0, 1, 3, 5, 7, 9, 11}), 2},
    {"Frígia", set({0, 1, 3, 5, 7, 8, 10}), 2},
    {"Frígia dominante", set({0, 1, 4, 5, 7, 8, 10}), 2},
    {"Piongio", set({0, 2, 5, 7, 9, 10}), 2},
    {"Prometeu", set({0, 2, 4, 6, 9, 10}), 2},
    {"Tons inteiros", set({0, 2, 4, 6, 8, 10}), 2},
    {"Cromática", set({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}), 2},
    {"Oriental", set({0, 1, 4, 5, 7, 9, 10}), 2},
}};
constexpr int kMajor = 0, kMinor = 8;

inline bool contains(int scale, int root, int key) { return (kScales[static_cast<size_t>(scale)].notes >> (((key - root) % 12 + 12) % 12)) & 1; }
/** A nota do grau `degree` (0 = tônica; passa de oitava em oitava). */
inline int degree(int scale, int degree) {
    int notes[12], count = 0;
    for (int n = 0; n < 12; ++n)
        if ((kScales[static_cast<size_t>(scale)].notes >> n) & 1) notes[count++] = n;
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

struct Chord {
    const char* name;
    std::array<int, 7> notes; // semitons; -1 termina
    bool advanced;
};
inline constexpr std::array<Chord, 32> kChordStamps = {{
    {"Aumentado", {0, 4, 8, -1, -1, -1, -1}, false},
    {"Diminuto", {0, 3, 6, -1, -1, -1, -1}, false},
    {"Quinta", {0, 7, -1, -1, -1, -1, -1}, false},
    {"Quinta com nona", {0, 7, 14, -1, -1, -1, -1}, false},
    {"Quinta com oitava", {0, 7, 12, -1, -1, -1, -1}, false},
    {"Maior", {0, 4, 7, -1, -1, -1, -1}, false},
    {"Maior com sétima", {0, 4, 7, 11, -1, -1, -1}, false},
    {"Menor", {0, 3, 7, -1, -1, -1, -1}, false},
    {"Menor com sétima", {0, 3, 7, 10, -1, -1, -1}, false},
    {"Menor com nona", {0, 3, 7, 10, 14, -1, -1}, false},
    {"Oitava", {0, 12, -1, -1, -1, -1, -1}, false},
    {"Suspenso 2", {0, 2, 7, -1, -1, -1, -1}, false},
    {"Suspenso 4", {0, 5, 7, -1, -1, -1, -1}, false},
    {"6", {0, 4, 7, 9, -1, -1, -1}, true},
    {"6/9", {0, 4, 7, 9, 14, -1, -1}, true},
    {"7", {0, 4, 7, 10, -1, -1, -1}, true},
    {"7b5", {0, 4, 6, 10, -1, -1, -1}, true},
    {"7#5", {0, 4, 8, 10, -1, -1, -1}, true},
    {"7sus4", {0, 5, 7, 10, -1, -1, -1}, true},
    {"9", {0, 4, 7, 10, 14, -1, -1}, true},
    {"7b9", {0, 4, 7, 10, 13, -1, -1}, true},
    {"7#9", {0, 4, 7, 10, 15, -1, -1}, true},
    {"11", {0, 4, 7, 10, 14, 17, -1}, true},
    {"13", {0, 4, 7, 10, 14, 17, 21}, true},
    {"add9", {0, 4, 7, 14, -1, -1, -1}, true},
    {"maj9", {0, 4, 7, 11, 14, -1, -1}, true},
    {"m6", {0, 3, 7, 9, -1, -1, -1}, true},
    {"m7b5", {0, 3, 6, 10, -1, -1, -1}, true},
    {"m9", {0, 3, 7, 10, 14, -1, -1}, true},
    {"m11", {0, 3, 7, 10, 14, 17, -1}, true},
    {"m(maj7)", {0, 3, 7, 11, -1, -1, -1}, true},
    {"dim7", {0, 3, 6, 9, -1, -1, -1}, true},
}};

} // namespace scales
