#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace theme {
const juce::Colour background(0xff1b1f23), panel(0xff2f363d), panel2(0xff3a434b), line(0xff14171a),
    accent(0xffff9f43), green(0xff7bea7b), text(0xffdce2e7), muted(0xff8f9aa4), selected(0xffff6b6b);
/** `px` como no CSS: o tamanho da letra, não a altura da linha. */
inline juce::Font font(float px, bool bold = false) {
    return juce::Font(juce::FontOptions().withPointHeight(px).withStyle(bold ? "Bold" : "Regular"));
}
/** Letra de largura fixa, para números (tempo, posição, CPU). */
inline juce::Font mono(float px, bool bold = false) {
#if JUCE_WINDOWS
    const char* const family = "Consolas";
    const char* const regular = "Regular";
#else
    const char* const family = "DejaVu Sans Mono";
    const char* const regular = "Book";
#endif
    return juce::Font(juce::FontOptions().withName(family).withPointHeight(px).withStyle(bold ? "Bold" : regular));
}
inline juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }
} // namespace theme
