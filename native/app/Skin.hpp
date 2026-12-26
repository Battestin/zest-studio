// O tema: as cores da interface são escritas uma vez só, nas dela; na hora de pintar, cada uma passa por aqui e muda conforme
// os ajustes da pessoa. Só os cinzas do fundo mudam: o que tem cor viva (luzes, canais, clipes) fica como está.
#pragma once
#include "Prefs.hpp"
#include <juce_gui_basics/juce_gui_basics.h>

namespace skin {

/** Os ajustes, todos de -1 a 1; zero é o Zest de fábrica. */
struct Mood {
    float hue = 0, saturation = 0, brightness = 0, contrast = 0, text = 0;
    bool light = false;
    bool plain() const { return !light && juce::exactlyEqual(std::abs(hue) + std::abs(saturation) + std::abs(brightness) + std::abs(contrast) + std::abs(text), 0.0f); }
    bool operator==(const Mood& o) const {
        const auto same = [](float a, float b) { return std::abs(a - b) < 0.002f; };
        return same(hue, o.hue) && same(saturation, o.saturation) && same(brightness, o.brightness) && same(contrast, o.contrast) && same(text, o.text) && light == o.light;
    }
};

struct Ready {
    const char* name;
    Mood mood;
};
/** Os temas que vêm prontos. O primeiro é o de fábrica. */
constexpr Ready kReady[] = {
    {"(padrão)", {}},
    {"Claro", {0, 0, 0, 0, 0, true}},
    {"Noite", {0, -0.2f, -0.45f, 0.1f, 0, false}},
    {"Grafite", {0, -1, -0.15f, 0, 0, false}},
    {"Carvão", {0, -1, -0.6f, 0.25f, 0.2f, false}},
    {"Papel", {-0.9f, 0.2f, 0, 0, 0, true}},
    {"Ameixa", {0.42f, 0.9f, -0.1f, 0, 0, false}},
    {"Oceano", {0.04f, 1, -0.1f, 0, 0, false}},
    {"Floresta", {-0.38f, 0.5f, -0.15f, 0, 0, false}},
    {"Café", {-0.95f, 0.6f, -0.25f, 0.05f, 0, false}},
    {"Céu", {0.03f, 1, 0.1f, 0, 0, true}},
    {"Alto contraste", {0, -0.3f, -0.35f, 0.7f, 1, false}},
};

inline Mood& mood() {
    static Mood now;
    return now;
}

/** A cor como ela aparece com esses ajustes. `words`: é tinta de texto. */
inline juce::Colour shown(juce::Colour c, const Mood& m, bool words = false) {
    if (m.plain() || c.isTransparent()) return c;
    const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
    const float high = juce::jmax(r, g, b), low = juce::jmin(r, g, b), vivid = high - low;
    const float grey = juce::jlimit(0.0f, 1.0f, (0.22f - vivid) / 0.08f); // 1: um cinza do fundo; 0: uma cor de verdade
    if (grey <= 0) return c;
    float hue = 0, saturation = 0, light = 0;
    c.getHSL(hue, saturation, light);
    const float before = light;
    if (m.light) light = 0.09f + 0.88f * (1 - light); // o escuro vira claro e o claro vira escuro
    light = juce::jlimit(0.0f, 1.0f, 0.3f + (light - 0.3f) * (1 + (m.light ? 0.3f : 0.8f) * m.contrast));
    light *= m.brightness > 0 ? 1 + (1 - light) * 0.8f * m.brightness : 1 + 0.75f * m.brightness * (words ? 0.3f : 1);
    if (words) light += (before > 0.45f) == m.light ? -light * 0.6f * m.text : (1 - light) * 0.8f * m.text;
    hue += 0.5f * m.hue;
    saturation *= m.saturation > 0 ? 1 + 2.5f * m.saturation : 1 + m.saturation;
    const auto made = juce::Colour::fromHSL(hue - std::floor(hue), juce::jlimit(0.0f, 1.0f, saturation), juce::jlimit(0.0f, 1.0f, light), c.getFloatAlpha());
    return grey >= 1 ? made : c.interpolatedWith(made, grey);
}

/** O pintor de sempre, com as cores trocadas na entrada. */
class Painter final : public juce::LowLevelGraphicsSoftwareRenderer {
    using Base = juce::LowLevelGraphicsSoftwareRenderer;

public:
    Painter(const juce::Image& image, juce::Point<int> origin, const juce::RectangleList<int>& clip, const Mood& wanted) : Base(image, origin, clip), mood_(wanted) {}
    void setFill(const juce::FillType& fill) override {
        fills_.back() = fill;
        Base::setFill(turned(fill, false));
    }
    void saveState() override {
        fills_.push_back(fills_.back());
        Base::saveState();
    }
    void restoreState() override {
        if (fills_.size() > 1) fills_.pop_back();
        Base::restoreState();
    }
    void drawGlyphs(juce::Span<const juce::uint16> glyphs, juce::Span<const juce::Point<float>> positions, const juce::AffineTransform& t) override {
        Base::setFill(turned(fills_.back(), true));
        Base::drawGlyphs(glyphs, positions, t);
        Base::setFill(turned(fills_.back(), false));
    }

private:
    juce::FillType turned(const juce::FillType& fill, bool words) const {
        auto out = fill;
        if (fill.isColour()) out.setColour(shown(fill.colour, mood_, words));
        else if (fill.isGradient())
            for (int i = 0; i < out.gradient->getNumColours(); ++i) out.gradient->setColour(i, shown(out.gradient->getColour(i), mood_));
        return out;
    }
    Mood mood_;
    std::vector<juce::FillType> fills_{juce::FillType(juce::Colours::black)};
};

// ---------------- guardar ----------------

inline juce::var written(const Mood& m) {
    auto o = std::make_unique<juce::DynamicObject>();
    o->setProperty("hue", m.hue);
    o->setProperty("saturation", m.saturation);
    o->setProperty("brightness", m.brightness);
    o->setProperty("contrast", m.contrast);
    o->setProperty("text", m.text);
    o->setProperty("light", m.light);
    return juce::var(o.release());
}
inline Mood read(const juce::var& data) {
    const auto part = [&](const char* name) {
        const auto v = static_cast<float>(static_cast<double>(data.getProperty(name, 0)));
        return std::isfinite(v) ? juce::jlimit(-1.0f, 1.0f, v) : 0.0f;
    };
    return {part("hue"), part("saturation"), part("brightness"), part("contrast"), part("text"), static_cast<bool>(data.getProperty("light", false))};
}
inline void restore() { mood() = read(prefs::get("tema.ajustes")); }
/** Troca o tema na hora, em todas as janelas. */
inline void wear(const Mood& m) {
    mood() = m;
    prefs::set("tema.ajustes", m.plain() ? juce::var() : written(m));
    auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i) desktop.getComponent(i)->repaint();
}

} // namespace skin
