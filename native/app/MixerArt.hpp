// O desenho das peças do mixer: as cores de cada canal, os botões redondos com arco, o cabo do fader e os medidores.
#pragma once
#include "Icons.hpp"
#include "MixerPlan.hpp"
#include "Theme.hpp"

namespace mixer {

inline const juce::Colour kGreen{0xffa8e44a}, kStrip{0xff374045}, kHead{0xff636c71}, kEmpty{0xff313a3f}, kGlyph{0xffb0b5b7}, kFx{0xffffc540};
inline const juce::Colour kPanLeft{0xffffbc40}, kPanRight{0xffff5a31}, kMerged{0xff8755ff}, kSeparated{0xff77c5f2};

/** As cores de um canal, a partir da que a pessoa deu a ele. */
struct Tone {
    juce::Colour head = kHead, body = kStrip;
    bool chosen = false;
    /** `strength`: quanto da cor passa para o corpo, de 0 (nada) a 3 (muito). */
    static Tone of(juce::uint32 colour, int strength, bool chosen) {
        Tone t;
        t.chosen = chosen;
        if (colour != 0) {
            t.head = juce::Colour(colour).withAlpha(1.0f).withMultipliedBrightness(0.79f);
            const float v = t.head.getBrightness(), s = t.head.getSaturation();
            if (strength == 1) t.body = juce::Colour::fromHSV(t.head.getHue(), juce::jmin(0.278f, s), juce::jmin(0.283f, v * 0.54f), 1.0f);
            if (strength == 2) t.body = juce::Colour::fromHSV(t.head.getHue(), s < 0.05f ? s : 0.488f, juce::jmin(0.322f, v * 0.62f), 1.0f);
            if (strength == 3) t.body = juce::Colour::fromHSV(t.head.getHue(), juce::jmin(0.77f, s * 1.52f), juce::jmin(0.396f, v * 0.62f), 1.0f);
        }
        if (chosen) t.body = t.body.withMultipliedBrightness(1.11f);
        return t;
    }
    juce::Colour by(int v) const { return theme::plus(body, v); }
    juce::Colour ink() const { return head == kHead ? juce::Colour(0xffcdcfd0) : theme::plus(head, 104); }                    // o nome e o ícone
    juce::Colour number() const { return head.withMultipliedBrightness(0.44f); }
};

/** O arco de um valor na faixa do aro. Os ângulos são em voltas, com 0 em cima. */
inline void paintArc(juce::Graphics& g, const Dial& dial, float from, float to, juce::Colour colour) {
    if (std::abs(to - from) < 0.002f) return;
    const float width = dial.ring >= 30 && dial.ring - dial.knob >= 10 ? 3.0f : 2.0f, r = static_cast<float>(dial.ring) / 2 - 1 - width / 2;
    juce::Path arc;
    arc.addCentredArc(dial.at.x, dial.at.y, r, r, 0, juce::MathConstants<float>::twoPi * juce::jmin(from, to), juce::MathConstants<float>::twoPi * juce::jmax(from, to), true);
    g.setColour(colour);
    g.strokePath(arc, juce::PathStrokeType(width));
}
/** O botão com a sombra dele e, em volta, o aro afundado na cor do canal. */
inline void paintDial(juce::Graphics& g, const Dial& dial, const Tone& tone, bool hot, float alpha = 1) {
    const auto disc = [&](float d) { return juce::Rectangle<float>(d, d).withCentre(dial.at); };
    const auto ring = static_cast<float>(dial.ring), knob = static_cast<float>(dial.knob);
    g.setColour(tone.by(-22).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(ring));
    g.setColour(tone.by(-4).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(ring - 2));
    g.setGradientFill({tone.by(-21).withMultipliedAlpha(alpha), 0, dial.at.y, (knob < 16 ? tone.by(-24) : juce::Colour(0xff1a2023)).withMultipliedAlpha(alpha), 0, dial.at.y + knob / 2, false}); // a sombra, embaixo
    g.fillEllipse(disc(knob + 2).withBottom(dial.at.y + knob / 2 + (knob < 16 ? 1.0f : 1.7f)));
    const auto grey = [&](int v) { return juce::Colour(static_cast<juce::uint8>(juce::jmax(0, v - 6)), static_cast<juce::uint8>(v + 1), static_cast<juce::uint8>(v + 7)).brighter(hot ? 0.12f : 0.0f).withMultipliedAlpha(alpha); };
    juce::ColourGradient shade(grey(114), 0, dial.at.y - knob / 2, grey(50), 0, dial.at.y + knob / 2, false);
    shade.addColour(1.5 / dial.knob, grey(100));
    shade.addColour(3.0 / dial.knob, grey(82));
    g.setGradientFill(shade);
    g.fillEllipse(disc(knob));
    if (dial.knob < 16) return;
    juce::ColourGradient rim(juce::Colours::white.withAlpha(0.12f * alpha), 0, dial.at.y - knob / 2, juce::Colours::white.withAlpha(0.05f * alpha), 0, dial.at.y + knob / 2, false);
    g.setGradientFill(rim);
    g.drawEllipse(disc(knob - 1), 1);
}

/** Pan e separação: o arco sai de cima para o lado do valor, de -1 a 1. */
inline void paintBalance(juce::Graphics& g, const Dial& dial, const Tone& tone, float value, juce::Colour left, juce::Colour right, bool hot, float alpha = 1) {
    paintDial(g, dial, tone, hot, alpha);
    paintArc(g, dial, 0, value / 2, (value < 0 ? left : right).withMultipliedAlpha(alpha));
}
/** Um envio: o arco começa embaixo e dá a volta no sentido do relógio. */
inline void paintSend(juce::Graphics& g, const Dial& dial, const Tone& tone, float share, bool hot) {
    paintDial(g, dial, tone, hot);
    if (share < 0.002f) return;
    const float r = static_cast<float>(dial.ring) / 2 - 0.8f;
    juce::Path arc;
    arc.addCentredArc(dial.at.x, dial.at.y, r, r, 0, juce::MathConstants<float>::pi, juce::MathConstants<float>::pi * (1 + 2 * share), true);
    g.setColour(kGreen);
    g.strokePath(arc, juce::PathStrokeType(2));
}

enum class Cap { Grey, Green, Orange };
/** O cabo do fader com a linha preta na altura `line`. */
inline void paintCap(juce::Graphics& g, juce::Point<int> size, float x, float line, Cap ink, float alpha = 1, bool small = false) {
    // o degradê de cada faixa em pé: {altura, claridade}, de -1 (a ponta de cima) a 1 (o pé), com o risco no 0.
    // O topo é um pouco mais estreito que o pé: as beiradas começam claras e escurecem ao descer
    struct Stop { float at, light; };
    using Shades = std::vector<Stop>;
    static const Shades kMiddle{{-1, 178}, {-0.9f, 148}, {-0.35f, 215}, {-0.25f, 178}, {-0.08f, 162}, {-0.02f, 48}, {0.03f, 48}, {0.08f, 112}, {0.2f, 134}, {0.28f, 126}, {0.36f, 72}, {0.5f, 54}, {1, 150}},
        kEdge{{-1, 172}, {-0.8f, 158}, {-0.4f, 210}, {-0.26f, 150}, {-0.08f, 138}, {0, 44}, {0.08f, 95}, {0.2f, 120}, {0.45f, 68}, {0.6f, 74}, {1, 146}},
        kSide{{-1, 135}, {-0.85f, 190}, {-0.6f, 184}, {-0.35f, 112}, {-0.05f, 103}, {0, 78}, {0.08f, 94}, {0.6f, 94}, {0.92f, 137}, {1, 104}},
        kFrame{{-1, 54}, {-0.8f, 85}, {0.8f, 66}, {1, 44}};
    static const Shades kSmallMiddle{{-1, 182}, {-0.88f, 156}, {-0.4f, 220}, {-0.25f, 180}, {0.25f, 132}, {0.36f, 72}, {0.55f, 58}, {1, 155}},
        kSmallEdge{{-1, 180}, {-0.88f, 162}, {-0.45f, 210}, {-0.2f, 148}, {0.3f, 118}, {0.5f, 67}, {1, 154}},
        kSmallSide{{-1, 168}, {-0.75f, 195}, {-0.35f, 114}, {0.5f, 96}, {0.9f, 136}, {1, 134}},
        kSmallFrame{{-1, 86}, {-0.8f, 98}, {1, 80}};
    const auto colour = [&](float v) {
        const auto rgb = [alpha](float r, float gr, float b) { return juce::Colour(juce::Colour(static_cast<juce::uint8>(juce::jlimit(0.0f, 255.0f, r)), static_cast<juce::uint8>(juce::jlimit(0.0f, 255.0f, gr)), static_cast<juce::uint8>(juce::jlimit(0.0f, 255.0f, b)))).withAlpha(alpha); };
        if (ink == Cap::Green) return rgb(1.14f * v - 15, 1.14f * v + 34.5f, 1.14f * v - 92.5f);
        if (ink == Cap::Orange) return rgb(1.14f * v + 74, 1.14f * v + 7.6f, 1.14f * v - 115);
        return rgb(v, v + 3, v + 12);
    };
    const auto w = static_cast<float>(size.x), up = static_cast<float>(size.y / 2), top = line - up - 0.5f, h = static_cast<float>(size.y);
    const juce::Rectangle<float> box(x - w / 2, top, w, h);
    const auto fill = [&](juce::Rectangle<float> r, const Shades& shades, float round = 0) {
        juce::ColourGradient paint(colour(shades.front().light), 0, top, colour(shades.back().light), 0, box.getBottom(), false);
        for (const auto& stop : shades) {
            const float y = stop.at <= 0 ? up + stop.at * up : up + stop.at * (h - 1 - up);
            paint.addColour(juce::jlimit(0.0, 1.0, static_cast<double>((y + 0.5f) / h)), colour(stop.light));
        }
        g.setGradientFill(paint);
        if (round > 0) g.fillRoundedRectangle(r, round);
        else g.fillRect(r);
    };
    g.setColour(juce::Colours::black.withAlpha(0.13f * alpha));
    g.fillRoundedRectangle(box.expanded(2, 1).translated(0, 0.5f), 3.5f);
    g.fillRoundedRectangle(box.expanded(1).translated(0, 2), 3);
    fill(box.expanded(1), small ? kSmallFrame : kFrame, 2.5f);
    fill(box, small ? kSmallSide : kSide, 1.2f);
    fill(box.reduced(1, 0), small ? kSmallEdge : kEdge);
    fill(box.reduced(2, 0), small ? kSmallMiddle : kMiddle);
    if (!small) return;
    g.setColour(colour(89));
    g.fillRect(box.reduced(2, 0).withY(line - 0.5f).withHeight(1));
    g.setColour(colour(19));
    g.fillRect(box.reduced(3, 0).withY(line - 0.5f).withHeight(1));
}

/** A lei do medidor: de 0 (embaixo) a 1 (+6 dB). */
inline float meterPlace(float gain) {
    constexpr float kBend = 4.42f;
    const float top = std::exp(kBend) - 1;
    return juce::jlimit(0.0f, 1.0f, std::log(gain * top / 2 + 1) / kBend);
}
inline float meterGain(float place) { return 2 * (std::exp(4.42f * place) - 1) / (std::exp(4.42f) - 1); }

/** O fundo de um medidor: borda, miolo e dois riscos, em 0 e em −6 dB. */
inline void paintWell(juce::Graphics& g, juce::Rectangle<int> r, const Tone& tone, bool marks) {
    g.setColour(juce::Colour(0xff1d262b));
    g.fillRoundedRectangle(r.toFloat(), 1.5f);
    g.setColour(juce::Colour(0xff2d363b));
    g.fillRect(r.reduced(1));
    const auto inside = r.reduced(2);
    const auto mixed = [&](juce::uint32 base) { return tone.head == kHead ? juce::Colour(base) : juce::Colour(base).interpolatedWith(tone.body.withMultipliedBrightness(juce::Colour(base).getBrightness() / juce::jmax(0.01f, tone.body.getBrightness())), 0.35f); };
    g.setGradientFill({mixed(0xff3f484d), 0, static_cast<float>(inside.getY()), mixed(0xff363d43), 0, static_cast<float>(inside.getBottom()), false});
    g.fillRect(inside);
    if (!marks) return;
    g.setColour(juce::Colour(0xff30393e));
    for (const float gain : {1.0f, 0.5012f}) g.fillRect(inside.getX(), juce::roundToInt(static_cast<float>(inside.getBottom()) - meterPlace(gain) * static_cast<float>(inside.getHeight())), inside.getWidth(), 1);
}
/** As duas barras acesas e a marca do pico. `plain`: em duas cores inteiras, como no canal atual. */
inline void paintLevels(juce::Graphics& g, juce::Rectangle<int> inside, float left, float right, float peak, bool chosen, bool plain) {
    const auto h = static_cast<float>(inside.getHeight()), foot = static_cast<float>(inside.getBottom());
    const auto colour = [&](float p) {
        if (plain) return p < meterPlace(0.5012f) ? juce::Colour(0xffbbfc4f).interpolatedWith(juce::Colour(0xffd4fc5f), p / 0.69f) : juce::Colour(0xffffe35f).interpolatedWith(juce::Colour(0xffffd952), (p - 0.69f) / 0.31f);
        if (chosen) return juce::Colour(0xffceff4f).interpolatedWith(juce::Colour(0xfffff54f), p);
        return juce::Colour(static_cast<juce::uint8>(juce::jmin(255.0f, 183 + 123 * p)), static_cast<juce::uint8>(252 - 44 * p), static_cast<juce::uint8>(79));
    };
    juce::ColourGradient fill(colour(0), 0, foot, colour(1), 0, foot - h, false);
    fill.addColour(0.585, colour(0.585f));
    if (plain) {
        fill.addColour(0.689, colour(0.689f));
        fill.addColour(0.691, colour(0.691f));
    }
    const int wide = inside.getWidth(), half = (wide - 1) / 2;
    const auto bar = [&](int x, int w, float level) {
        const int tall = juce::roundToInt(meterPlace(level) * h);
        if (tall > 0) g.fillRect(x, inside.getBottom() - tall, w, tall);
    };
    g.setGradientFill(fill);
    bar(inside.getX(), half, left);
    bar(inside.getRight() - half, half, right);
    if (peak > 0.003f) {
        g.setColour(juce::Colour(peak > 1 ? 0xffff8a4c : 0xffffa04f));
        g.fillRect(inside.getX(), juce::roundToInt(foot - meterPlace(peak) * h), wide, 1);
    }
}

/** A cabeça de um canal escolhido: riscos na diagonal, de 4 em 4 pixels. */
inline void paintHatch(juce::Graphics& g, juce::Rectangle<int> r) {
    static const juce::Image tile = [] {
        juce::Image image(juce::Image::ARGB, 4, 4, true);
        constexpr float kDark[] = {0, 0.022f, 0.075f, 0.022f};
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) image.setPixelAt(x, y, juce::Colours::black.withAlpha(kDark[(x + y) % 4]));
        return image;
    }();
    g.setTiledImageFill(tile, r.getX(), r.getY(), 1);
    g.fillRect(r);
}

/** Uma seta para cima (dá para mandar som), acesa, ou só o contorno (faria uma volta sem fim). */
inline void paintUp(juce::Graphics& g, juce::Point<float> c, juce::Colour colour, bool filled) {
    juce::Path p;
    p.startNewSubPath(c.x - 5, c.y + 3);
    p.quadraticTo(c.x - 2.6f, c.y - 2.4f, c.x, c.y - 3);
    p.quadraticTo(c.x + 2.6f, c.y - 2.4f, c.x + 5, c.y + 3);
    p.quadraticTo(c.x, c.y + 1.4f, c.x - 5, c.y + 3);
    p.closeSubPath();
    g.setColour(colour);
    if (filled) g.fillPath(p);
    else g.strokePath(p, juce::PathStrokeType(1));
}

/** Trocar os lados: duas setas de costas uma para a outra. */
inline void paintSwap(juce::Graphics& g, juce::Point<float> c, juce::Colour colour) {
    juce::Path p;
    for (const float way : {-1.0f, 1.0f}) {
        p.startNewSubPath(c.x + way, c.y - 5);
        p.lineTo(c.x + way, c.y + 5);
        p.lineTo(c.x + way * 2, c.y + 5);
        p.lineTo(c.x + way * 6, c.y + 1.4f);
        p.lineTo(c.x + way * 6, c.y - 1.4f);
        p.lineTo(c.x + way * 2, c.y - 5);
        p.closeSubPath();
    }
    g.setColour(colour);
    g.fillPath(p);
}
/** O relógio dos atrasos; `size`: o diâmetro. */
inline void paintClock(juce::Graphics& g, juce::Point<float> c, float size, juce::Colour colour) {
    const float w = size > 15 ? 2.0f : 1.5f, r = size / 2;
    g.setColour(colour);
    g.drawEllipse(juce::Rectangle<float>(size, size).withCentre(c).reduced(w / 2), w);
    g.fillRect(juce::Rectangle<float>(w, r * 0.62f).withPosition(c.x - w / 2, c.y - r * 0.55f));
    g.fillRect(juce::Rectangle<float>(r * 0.5f, w).withPosition(c.x - w / 2, c.y - w / 2 + 0.5f));
}
/** A chave dos efeitos: um encaixe em arco com o pino embaixo. */
inline void paintSocket(juce::Graphics& g, juce::Point<float> c, juce::Colour colour) {
    static const auto arch = juce::Drawable::parseSVGPath("M-.8-7.6H.8C1.6-6 4.6-5.4 5.2-3.2C5.2-.8 4.6 2.4 3.6 4L3.1 3.8C3.5 1.6 3.7-.6 3.4-2.6C2.2-3.4 1.4-3.7 0-3.7S-2.2-3.4-3.4-2.6C-3.7-.6-3.5 1.6-3.1 3.8L-3.6 4C-4.6 2.4-5.2-.8-5.2-3.2C-4.6-5.4-1.6-6-.8-7.6z");
    static const auto pin = juce::Drawable::parseSVGPath("M-1.6-.6H1.6V3.2H-1.6z");
    static const auto tip = juce::Drawable::parseSVGPath("M-1 3.2H1V4.6H2.2V6H1V7H-1V6H-2.2V4.6H-1z");
    const auto place = juce::AffineTransform::translation(c.x, c.y);
    g.setColour(colour);
    g.fillPath(arch, place);
    g.fillPath(tip, place);
    g.setColour(colour.withMultipliedAlpha(0.6f));
    g.fillPath(pin, place);
}

} // namespace mixer
