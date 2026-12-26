// O teclado do computador como piano. A disposição, a nota de baixo e a oitava são escolhidas com o
// botão direito no botão do teclado, na barra de cima.
#pragma once
#include "Scales.hpp"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace typing {
enum Shape { Piano = -1, Janko = -2, Pads = -3, Blocks = -4, Slices = -5 }; // os que não seguem uma escala
enum Upper { Notes, Chords, ChordMap }; // o que tocam as fileiras de cima
struct Layout {
    const char* name;
    int scale; // um Shape ou um índice de scales::kScales
    int upper = Notes;
};
inline constexpr std::array<Layout, 31> kLayouts = {{
    {"Disposição Pads (C4)", Pads}, {"Disposição Janko", Janko}, {"Disposição Modo performance", Blocks}, {"Disposição Piano", Piano},
    {"Disposição Fatias (C4)", Slices}, {"Maior", 0}, {"Maior + acordes", 0, Chords}, {"Maior bebop", 1}, {"Maior com mapa de acordes", 0, ChordMap},
    {"Maior pentatônica", 4}, {"Menor harmônica", 7}, {"Menor húngara", 8}, {"Menor melódica", 9}, {"Menor natural (eólia)", 10},
    {"Menor natural + acordes", 10, Chords}, {"Menor natural com mapa de acordes", 10, ChordMap}, {"Menor napolitana", 11}, {"Menor pentatônica", 12},
    {"Outra: árabe", 15}, {"Outra: blues", 17}, {"Outra: diminuta", 19}, {"Outra: bebop dominante", 16}, {"Outra: dórica", 20},
    {"Outra: enigmática", 23}, {"Outra: japonesa insen", 26}, {"Outra: lócria", 27}, {"Outra: lídia", 29}, {"Outra: mixolídia", 30},
    {"Outra: napolitana", 31}, {"Outra: frígia", 32}, {"Outra: tons inteiros", 36}}};
constexpr int kPiano = 3;
inline constexpr const char* kRows[] = {"ZXCVBNM,./", "ASDFGHJKL;'", "QWERTYUIOP[]", "1234567890-="};

/** A tríade daquele grau, com a nota de cima mais perto da mesma altura em toda a fileira. */
inline std::vector<int> mapped(int scale, int row, int at) {
    static constexpr int top[3][7] = {{2, 3, 2, 3, 1, 2, 1}, {4, 5, 4, 5, 4, 5, 3}, {7, 8, 6, 7, 6, 7, 6}};
    std::vector<int> notes;
    const int root = at % 7;
    for (int d = top[row][root]; notes.size() < 3; --d) {
        const int from = ((d - root) % 7 + 7) % 7;
        if (from == 0 || from == 2 || from == 4) notes.insert(notes.begin(), scales::degree(scale, d));
    }
    return notes;
}
} // namespace typing

/** O que está apertado junto com a tecla de um atalho: 1 Ctrl, 2 Shift, 4 Alt, somados. */
inline int modifiersOf(const juce::ModifierKeys& mods) {
    return (mods.isCtrlDown() || mods.isCommandDown() ? 1 : 0) | (mods.isShiftDown() ? 2 : 0) | (mods.isAltDown() ? 4 : 0);
}
/** O número da tecla apertada na fileira de cima, ou -1. No Linux, com Shift, chega o sinal que está em cima dele. */
inline int typedDigit(const juce::KeyPress& key) {
    const int code = key.getKeyCode();
    if (code >= '0' && code <= '9') return code - '0';
    if (!key.getModifiers().isShiftDown()) return -1;
    switch (code) { // os teclados americano, brasileiro e português
        case '!': return 1;
        case '@':
        case '"': return 2;
        case '#':
        case 0xa3: // £
        case 0xa7: return 3; // §
        case '$': return 4;
        case '%': return 5;
        case '^':
        case '&':
        case 0xa8: // ¨
        case 0xfe52:
        case 0xfe57: return 6; // os mesmos acentos, à espera da letra
        case ')':
        case '=': return 0;
        default: return -1;
    }
}

/** As notas MIDI daquela tecla, da mais grave para a mais aguda; vazio quando ela não toca nada. */
inline std::vector<int> typedNotes(const juce::KeyPress& key, int layout = typing::kPiano, int root = 0, int octave = 4) {
    const auto mods = key.getModifiers();
    if (mods.isCtrlDown() || mods.isCommandDown() || mods.isAltDown() || mods.isShiftDown()) return {};
    int code = key.getKeyCode();
    if (code == 0xe7 || code == 0xc7) code = ';'; // o Ç do teclado brasileiro fica no lugar do ponto e vírgula
    if (code <= 0 || code >= 128) return {};
    const auto letter = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code));
    const int base = octave * 12 + root;
    const auto& shape = typing::kLayouts[static_cast<size_t>(layout)];
    const auto within = [](std::vector<int> notes) {
        for (const int n : notes)
            if (n < 0 || n > 127) return std::vector<int>();
        return notes;
    };
    if (shape.scale == typing::Piano) {
        const int low = juce::String("ZSXDCVGBHNJM,L.;/").indexOfChar(letter);
        if (low >= 0) return within({base + low});
        const int high = juce::String("Q2W3ER5T6Y7UI9O0P[=]").indexOfChar(letter);
        return high >= 0 ? within({base + 12 + high}) : std::vector<int>();
    }
    for (int r = 0; r < 4; ++r) {
        const int at = juce::String(typing::kRows[r]).indexOfChar(letter);
        if (at < 0) continue;
        switch (shape.scale) {
        case typing::Janko: return within({base + 12 + at * 2 - r}); // cada fileira anda de tom em tom, um semitom abaixo da outra
        case typing::Pads: {                                        // 4 x 4 à esquerda, na ordem dos pads de bateria, e outros 4 x 4 à direita
            static constexpr int left[4][4] = {{37, 36, 42, 54}, {40, 38, 46, 44}, {48, 47, 45, 43}, {49, 55, 51, 53}};
            return at < 8 ? within({base - 48 + (at < 4 ? left[r][at] : 76 + r * 4 + at - 4)}) : std::vector<int>();
        }
        case typing::Blocks: // cinco patterns por fileira, em duas metades
            return at < 10 ? within({base - 12 * r + (at < 5 ? at - 12 : at + 31)}) : std::vector<int>();
        case typing::Slices: return at < 8 ? within({base + 12 + r * 8 + at}) : std::vector<int>();
        default: break;
        }
        const auto note = [&](int degree) { return base + scales::degree(shape.scale, degree); };
        if (shape.upper == typing::Chords && r == 3) return within({12 + note(at), 12 + note(at + 2), 12 + note(at + 4)});
        if (shape.upper == typing::ChordMap) {
            if (r == 0) return within({note(at) - 12});
            auto notes = typing::mapped(shape.scale, r - 1, at);
            for (auto& n : notes) n += base + 12;
            return within(notes);
        }
        return within({note(at) + 12 * r});
    }
    return {};
}
