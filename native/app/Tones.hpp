// As contas da janela de escolher cor: matiz em graus, saturação e brilho de 0 a 240, as cores "seguras" (nem berrantes,
// nem quase pretas ou brancas) e o nome da cor pronta mais parecida.
#pragma once
#include "I18n.hpp"
#include "Prefs.hpp"
#include <juce_graphics/juce_graphics.h>
#include <array>

namespace tones {

inline constexpr float kTop = 240;
inline constexpr float kSafeLow = 18, kSafeHigh = 120, kDark = 60, kBright = 185; // as pontas da faixa segura
inline constexpr int kHues = 16;
inline constexpr float kHueStep = 360.0f / kHues, kSaturationStep = 40;
inline constexpr juce::uint32 kPlain = 0xff485156; // a cor de tudo que ainda não tem uma

struct Tone {
    float hue = 0, saturation = 0, light = 0;
};

inline Tone toneOf(juce::Colour c) {
    const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
    const float high = juce::jmax(r, g, b), low = juce::jmin(r, g, b), span = high - low, sum = high + low;
    Tone t{0, 0, sum / 2 * kTop};
    if (span <= 0) return t;
    t.saturation = span / (sum <= 1 ? sum : 2 - sum) * kTop;
    const float turn = high <= r ? (g - b) / span : high <= g ? 2 + (b - r) / span : 4 + (r - g) / span;
    t.hue = std::fmod(turn * 60 + 360, 360.0f);
    return t;
}

inline juce::Colour colourOf(const Tone& t) {
    const float light = t.light / kTop, span = t.saturation / kTop * (1 - std::abs(2 * light - 1));
    const auto part = [&](float shift) {
        const float at = std::fmod(t.hue + shift + 720, 360.0f) / 60;
        const float up = juce::jlimit(0.0f, 1.0f, std::abs(at - 3) - 1);
        return static_cast<juce::uint8>(juce::roundToInt(juce::jlimit(0.0f, 1.0f, light + span * (up - 0.5f)) * 255));
    };
    return {part(0), part(240), part(120)};
}

/** A cor pura de um matiz misturada com branco: `strength` 0 é branco, 1 é a cor cheia. */
inline juce::Colour wheel(float hue, float strength) { return juce::Colours::white.interpolatedWith(colourOf({hue, kTop, kTop / 2}), strength); }

/** O cinza de uma cor que a faixa segura não deixa escolher. */
inline juce::Colour faded(juce::Colour c, float by) {
    const auto grey = static_cast<juce::uint8>((0.3f * c.getRed() + 0.59f * c.getGreen() + 0.11f * c.getBlue()) * by);
    return {grey, grey, grey};
}

inline Tone safe(Tone t) {
    t.saturation = juce::jlimit(kSafeLow, kSafeHigh, t.saturation);
    t.light = juce::jlimit(kDark, kBright, t.light);
    return t;
}
/** No matiz e na saturação mais perto dos degraus. */
inline Tone stepped(Tone t) {
    t.hue = std::fmod(std::round(t.hue / kHueStep) * kHueStep, 360.0f);
    t.saturation = std::round(t.saturation / kSaturationStep) * kSaturationStep;
    return t;
}

/** Sorteia uma cor segura, sempre nos degraus. */
inline Tone random() {
    static constexpr std::array<float, 5> kLights = {60, 78.6f, 104, 138, 185};
    auto& dice = juce::Random::getSystemRandom();
    return {static_cast<float>(dice.nextInt(kHues)) * kHueStep, kSaturationStep * static_cast<float>(1 + dice.nextInt(2)), kLights[static_cast<size_t>(dice.nextInt(static_cast<int>(kLights.size())))]};
}

// ---------------- cores prontas ----------------

inline constexpr int kReadyColumns = 21, kReadyRows = 25;
/** Cinco faixas, da mais clara à mais escura; em cada uma, a cor vai sumindo de cima para baixo. */
inline juce::Colour ready(int column, int row) {
    static constexpr std::array<float, 5> kLights = {127, 108.7f, 95.5f, 86, 78.6f}, kSpans = {92, 77, 65, 57, 51}, kFade = {1, 0.79f, 0.59f, 0.39f, 0.19f};
    const auto band = static_cast<size_t>(row / 5);
    const float light = kLights[band], span = kSpans[band] * kFade[static_cast<size_t>(row % 5)] / 255;
    return colourOf({std::fmod(84 + 360.0f * static_cast<float>(column) / kReadyColumns, 360.0f), span / (1 - std::abs(2 * light / kTop - 1)) * kTop, light});
}

// ---------------- as últimas usadas ----------------

inline constexpr int kRecent = 10;
inline std::array<juce::uint32, kRecent> recent() {
    std::array<juce::uint32, kRecent> all = {0xff7c5690, 0xff905686, 0xff569088, 0xff906a56, 0xff3a8850, 0xff568890, 0xff889056, 0xff905656, 0xff567490, 0xff566690};
    const auto saved = juce::StringArray::fromTokens(prefs::text("cor.recentes"), " ", {});
    for (int i = 0; i < juce::jmin(kRecent, saved.size()); ++i) all[static_cast<size_t>(i)] = 0xff000000u | static_cast<juce::uint32>(saved[i].getHexValue32());
    return all;
}
inline void remember(juce::Colour c) {
    const auto old = recent();
    juce::StringArray all{c.toDisplayString(false)};
    for (const auto one : old)
        if (one != c.withAlpha(1.0f).getARGB()) all.add(juce::Colour(one).toDisplayString(false));
    while (all.size() > kRecent) all.remove(kRecent);
    prefs::set("cor.recentes", all.joinIntoString(" "));
}

// ---------------- nomes ----------------

struct Named {
    juce::uint32 rgb;
    const char* name;
};
/** As cores com nome da web (CSS), que qualquer programa conhece. */
inline constexpr Named kNames[] = {
    {0xf0f8ff, "Azul alice¦cor"}, {0xfaebd7, "Branco antigo¦cor"}, {0x7fffd4, "Água-marinha¦cor"}, {0xf0ffff, "Azul celeste¦cor"}, {0xf5f5dc, "Bege¦cor"}, {0xffe4c4, "Biscoito¦cor"},
    {0x000000, "Preto¦cor"}, {0xffebcd, "Amêndoa clara¦cor"}, {0x0000ff, "Azul¦cor"}, {0x8a2be2, "Azul violeta¦cor"}, {0xa52a2a, "Marrom¦cor"}, {0xdeb887, "Madeira clara¦cor"},
    {0x5f9ea0, "Azul cadete¦cor"}, {0x7fff00, "Verde chartreuse¦cor"}, {0xd2691e, "Chocolate¦cor"}, {0xff7f50, "Coral¦cor"}, {0x6495ed, "Azul centáurea¦cor"}, {0xfff8dc, "Milho claro¦cor"},
    {0xdc143c, "Carmesim¦cor"}, {0x00ffff, "Ciano¦cor"}, {0x00008b, "Azul escuro¦cor"}, {0x008b8b, "Ciano escuro¦cor"}, {0xb8860b, "Dourado velho escuro¦cor"}, {0x006400, "Verde escuro¦cor"},
    {0xbdb76b, "Cáqui escuro¦cor"}, {0x8b008b, "Magenta escuro¦cor"}, {0x556b2f, "Verde oliva escuro¦cor"}, {0xff8c00, "Laranja escuro¦cor"}, {0x9932cc, "Orquídea escura¦cor"}, {0x8b0000, "Vermelho escuro¦cor"},
    {0xe9967a, "Salmão escuro¦cor"}, {0x8fbc8f, "Verde mar escuro¦cor"}, {0x483d8b, "Azul ardósia escuro¦cor"}, {0x2f4f4f, "Cinza ardósia escuro¦cor"}, {0x00ced1, "Turquesa escuro¦cor"}, {0x9400d3, "Violeta escuro¦cor"},
    {0xff1493, "Rosa profundo¦cor"}, {0x00bfff, "Azul céu profundo¦cor"}, {0x696969, "Cinza fosco¦cor"}, {0x1e90ff, "Azul furtivo¦cor"}, {0xb22222, "Tijolo refratário¦cor"}, {0xfffaf0, "Branco floral¦cor"},
    {0x228b22, "Verde floresta¦cor"}, {0xdcdcdc, "Cinza claro¦cor"}, {0xf8f8ff, "Branco fantasma¦cor"}, {0xffd700, "Ouro¦cor"}, {0xdaa520, "Dourado velho¦cor"}, {0x808080, "Cinza¦cor"},
    {0x008000, "Verde¦cor"}, {0xadff2f, "Verde amarelado¦cor"}, {0xf0fff0, "Melão claro¦cor"}, {0xff69b4, "Rosa choque¦cor"}, {0xcd5c5c, "Vermelho indiano¦cor"}, {0x4b0082, "Índigo¦cor"},
    {0xfffff0, "Marfim¦cor"}, {0xf0e68c, "Cáqui¦cor"}, {0xe6e6fa, "Lavanda¦cor"}, {0xfff0f5, "Lavanda rosada¦cor"}, {0x7cfc00, "Verde grama¦cor"}, {0xfffacd, "Limão claro¦cor"},
    {0xadd8e6, "Azul claro¦cor"}, {0xf08080, "Coral claro¦cor"}, {0xe0ffff, "Ciano claro¦cor"}, {0x90ee90, "Verde claro¦cor"}, {0xffb6c1, "Rosa claro¦cor"}, {0xffa07a, "Salmão claro¦cor"},
    {0x20b2aa, "Verde mar claro¦cor"}, {0x87cefa, "Azul céu claro¦cor"}, {0x778899, "Cinza ardósia claro¦cor"}, {0xb0c4de, "Azul aço claro¦cor"}, {0xffffe0, "Amarelo claro¦cor"}, {0x00ff00, "Lima¦cor"},
    {0x32cd32, "Verde lima¦cor"}, {0xfaf0e6, "Linho¦cor"}, {0xff00ff, "Magenta¦cor"}, {0x800000, "Bordô¦cor"}, {0x66cdaa, "Água-marinha média¦cor"}, {0x0000cd, "Azul médio¦cor"},
    {0xba55d3, "Orquídea média¦cor"}, {0x9370db, "Roxo médio¦cor"}, {0x3cb371, "Verde mar médio¦cor"}, {0x7b68ee, "Azul ardósia médio¦cor"}, {0x00fa9a, "Verde primavera médio¦cor"}, {0x48d1cc, "Turquesa médio¦cor"},
    {0xc71585, "Vermelho violeta médio¦cor"}, {0x191970, "Azul meia-noite¦cor"}, {0xf5fffa, "Creme de menta¦cor"}, {0xffe4e1, "Rosa névoa¦cor"}, {0xffe4b5, "Mocassim¦cor"}, {0xffdead, "Branco navajo¦cor"},
    {0x000080, "Azul marinho¦cor"}, {0xfdf5e6, "Renda antiga¦cor"}, {0x808000, "Oliva¦cor"}, {0x6b8e23, "Verde oliva¦cor"}, {0xffa500, "Laranja¦cor"}, {0xff4500, "Vermelho alaranjado¦cor"},
    {0xda70d6, "Orquídea¦cor"}, {0xeee8aa, "Dourado pálido¦cor"}, {0x98fb98, "Verde pálido¦cor"}, {0xafeeee, "Turquesa pálido¦cor"}, {0xdb7093, "Vermelho violeta pálido¦cor"}, {0xffefd5, "Mamão claro¦cor"},
    {0xffdab9, "Pêssego¦cor"}, {0xcd853f, "Peru¦cor"}, {0xffc0cb, "Rosa¦cor"}, {0xdda0dd, "Ameixa¦cor"}, {0xb0e0e6, "Azul pólvora¦cor"}, {0x800080, "Roxo¦cor"},
    {0xff0000, "Vermelho¦cor"}, {0xbc8f8f, "Marrom rosado¦cor"}, {0x4169e1, "Azul real¦cor"}, {0x8b4513, "Marrom sela¦cor"}, {0xfa8072, "Salmão¦cor"}, {0xf4a460, "Marrom areia¦cor"},
    {0x2e8b57, "Verde mar¦cor"}, {0xfff5ee, "Concha¦cor"}, {0xa0522d, "Siena¦cor"}, {0xc0c0c0, "Prata¦cor"}, {0x87ceeb, "Azul céu¦cor"}, {0x6a5acd, "Azul ardósia¦cor"},
    {0x708090, "Cinza ardósia¦cor"}, {0xfffafa, "Neve¦cor"}, {0x00ff7f, "Verde primavera¦cor"}, {0x4682b4, "Azul aço¦cor"}, {0xd2b48c, "Bronzeado¦cor"}, {0x008080, "Verde-azulado¦cor"},
    {0xd8bfd8, "Cardo¦cor"}, {0xff6347, "Tomate¦cor"}, {0x40e0d0, "Turquesa¦cor"}, {0xee82ee, "Violeta¦cor"}, {0xf5deb3, "Trigo¦cor"}, {0xffffff, "Branco¦cor"},
    {0xf5f5f5, "Branco fumaça¦cor"}, {0xffff00, "Amarelo¦cor"}, {0x9acd32, "Amarelo esverdeado¦cor"}};

inline juce::String nameOf(juce::Colour c) {
    const Named* best = nullptr;
    int least = std::numeric_limits<int>::max();
    for (const auto& one : kNames) {
        const juce::Colour other(0xff000000u | one.rgb);
        const int r = c.getRed() - other.getRed(), g = c.getGreen() - other.getGreen(), b = c.getBlue() - other.getBlue();
        if (const int far = 3 * r * r + 4 * g * g + 2 * b * b; far < least) least = far, best = &one;
    }
    return i18n::tr(best->name);
}

} // namespace tones
