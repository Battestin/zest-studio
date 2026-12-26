// O que os gestos do mouse do piano roll e da Playlist têm em comum: as teclas do lado direito, o cursor com o desenho
// da ferramenta, a roda e a grade que anda sozinha nas bordas.
#pragma once
#include "Prefs.hpp"
#include <cmath>
#include "Icons.hpp"

namespace gestures {
constexpr juce::uint32 kHold = 400; // ms parado para o clique virar outra coisa

inline float distance(juce::Point<int> a, juce::Point<int> b) { return a.toFloat().getDistanceFrom(b.toFloat()); }
/** Os pontos de `a` até `b`, de poucos em poucos pixels: o mouse pula coisas estreitas quando anda depressa. */
template <typename Fn> void along(juce::Point<int> a, juce::Point<int> b, Fn&& visit) {
    const int count = juce::jmax(1, juce::roundToInt(distance(a, b) / 3));
    for (int i = 1; i <= count; ++i) visit((a.toFloat() + (b - a).toFloat() * (static_cast<float>(i) / static_cast<float>(count))).roundToInt());
}
/** O JUCE não separa os dois lados do teclado; o número da tecla da direita muda com o sistema. */
inline bool rightHeld(int windowsKey, int linuxKey) {
#if JUCE_WINDOWS
    juce::ignoreUnused(linuxKey);
    return juce::KeyPress::isKeyCurrentlyDown(0x10000 | windowsKey);
#else
    juce::ignoreUnused(windowsKey);
    return juce::KeyPress::isKeyCurrentlyDown(0x10000000 | linuxKey);
#endif
}
inline bool rightShift() { return rightHeld(0xa1, 0xe2); }
inline bool rightAlt() { return rightHeld(0xa5, 0xea); }

/** Quantas voltas a roda deu, para cima se é positivo; os touchpads mandam pedacinhos e, com Shift, ela pode vir de lado. */
inline float notches(const juce::MouseWheelDetails& wheel) {
    const float turn = (std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? -wheel.deltaX : wheel.deltaY) * (wheel.isReversed ? -1.0f : 1.0f);
    return std::abs(turn) >= 0.1f ? (turn > 0 ? 1.0f : -1.0f) : turn / 0.2f;
}
/** O ajuste da pessoa para a roda: de um quarto a quatro vezes o normal. */
inline float rolling(bool across) {
    const int v = prefs::number(across ? "roda.horizontal" : "roda.vertical", 0);
    return v == 0 ? 1.0f : std::pow(4.0f, static_cast<float>(juce::jlimit(-100, 100, v)) / 100);
}
/** Quantos pixels a grade anda sozinha com o mouse em `at`, fora de `low` a `high`. */
inline float beyond(int at, int low, int high) {
    const int over = at < low ? at - low : at > high ? at - high : 0;
    return static_cast<float>(juce::jlimit(-60, 60, over)) * 0.4f;
}

/** O cursor com o desenho da ferramenta, igual nos dois sistemas; com `tip`, o lugar é a ponta dele. */
inline juce::MouseCursor toolCursor(const char* icon, bool tip) {
    juce::Image image(juce::Image::ARGB, 22, 22, true);
    juce::Graphics g(image);
    for (const auto by : {juce::Point<float>(-1, 0), juce::Point<float>(1, 0), juce::Point<float>(0, -1), juce::Point<float>(0, 1)})
        theme::drawIcon(g, icon, juce::Rectangle<float>(3, 3, 16, 16).translated(by.x, by.y), juce::Colour(0xff14191c), 16);
    theme::drawIcon(g, icon, juce::Rectangle<float>(3, 3, 16, 16), juce::Colours::white, 16);
    return {image, tip ? 4 : 11, tip ? 18 : 11};
}

/** O caminho do mouse cruzou com ele mesmo? Devolve a volta que fechou, vazia se ainda não. */
inline juce::Path ringOf(const std::vector<juce::Point<float>>& trail) {
    juce::Path ring;
    if (trail.size() < 8) return ring;
    const juce::Line<float> newest(trail[trail.size() - 2], trail.back());
    for (size_t i = 0; i + 5 < trail.size(); ++i) {
        juce::Point<float> cross;
        if (!juce::Line<float>(trail[i], trail[i + 1]).intersects(newest, cross)) continue;
        ring.startNewSubPath(cross);
        for (size_t k = i + 1; k + 1 < trail.size(); ++k) ring.lineTo(trail[k]);
        ring.closeSubPath();
        break;
    }
    return ring;
}
} // namespace gestures
