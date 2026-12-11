// O teclado do computador como piano, nas mesmas posições da versão web.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/** Nota MIDI daquela tecla, ou -1. Z a M: oitava de baixo; Q a P: de cima. */
inline int typedNote(const juce::KeyPress& key) {
    const auto mods = key.getModifiers();
    if (mods.isCtrlDown() || mods.isCommandDown() || mods.isAltDown()) return -1;
    const int code = key.getKeyCode();
    if (code <= 0 || code >= 128) return -1;
    const auto letter = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code));
    const int low = juce::String("ZSXDCVGBHNJM").indexOfChar(letter);
    if (low >= 0) return 48 + low;
    const int high = juce::String("Q2W3ER5T6Y7UI9O0P").indexOfChar(letter);
    return high >= 0 ? 60 + high : -1;
}
