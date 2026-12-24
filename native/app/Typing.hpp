// O teclado do computador como piano. A disposição, a nota de baixo e a oitava são escolhidas com o
// botão direito no botão do teclado, na barra de cima.
#pragma once
#include "Scales.hpp"
#include <juce_gui_basics/juce_gui_basics.h>

namespace typing {
struct Layout {
    const char* name;
    int scale; // -1 piano, -2 Janko; senão, os graus de scales::kScales
};
inline constexpr std::array<Layout, 34> kLayouts = {{
    {"Disposição Piano", -1}, {"Disposição Janko", -2}, {"Maior (jônica)", 0}, {"Maior bebop", 1}, {"Maior hexatônica", 2},
    {"Maior pentatônica", 3}, {"Maior persa", 4}, {"Menor harmônica", 5}, {"Menor húngara", 6}, {"Menor melódica", 7},
    {"Menor natural (eólica)", 8}, {"Menor napolitana", 9}, {"Menor pentatônica", 10}, {"Menor romena", 11}, {"Árabe", 12},
    {"Bebop dominante", 13}, {"Blues", 14}, {"Diminuta", 16}, {"Dórica", 17}, {"Egípcia", 18}, {"Enigmática", 19}, {"Hirajoshi", 20},
    {"Iwato", 21}, {"Japonesa insen", 22}, {"Lócria", 23}, {"Superlócria", 24}, {"Lídia", 25}, {"Mixolídia", 26},
    {"Napolitana", 27}, {"Frígia", 28}, {"Frígia dominante", 29}, {"Piongio", 30}, {"Prometeu", 31}, {"Tons inteiros", 32}}};
} // namespace typing

/** Nota MIDI daquela tecla, ou -1. No piano: Z a M na oitava de baixo, Q a P na de cima. */
inline int typedNote(const juce::KeyPress& key, int layout = 0, int root = 0, int octave = 4) {
    const auto mods = key.getModifiers();
    if (mods.isCtrlDown() || mods.isCommandDown() || mods.isAltDown()) return -1;
    const int code = key.getKeyCode();
    if (code <= 0 || code >= 128) return -1;
    const auto letter = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code));
    const int base = octave * 12 + root, scale = typing::kLayouts[static_cast<size_t>(layout)].scale;
    const auto within = [](int note) { return note >= 0 && note <= 127 ? note : -1; };
    if (scale == -1) {
        const int low = juce::String("ZSXDCVGBHNJM").indexOfChar(letter);
        if (low >= 0) return within(base + low);
        const int high = juce::String("Q2W3ER5T6Y7UI9O0P").indexOfChar(letter);
        return high >= 0 ? within(base + 12 + high) : -1;
    }
    const char* const rows[] = {"ZXCVBNM,.", "ASDFGHJKL", "QWERTYUIOP", "1234567890"};
    for (int r = 0; r < 4; ++r) {
        const int at = juce::String(rows[r]).indexOfChar(letter);
        if (at < 0) continue;
        if (scale == -2) return within(base + at * 2 + r % 2 + (r / 2) * 12); // Janko: cada fileira anda de tom em tom
        return within(base + 12 * r + scales::degree(scale, at));
    }
    return -1;
}
