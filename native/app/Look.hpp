// O visual do app: menus claros e compactos, janelas cinza-azuladas, botões escuros que acendem em laranja.
//
// Alguns controles pedem uma aparência própria por uma propriedade do componente:
//   "icon"  = nome do desenho no lugar do texto ("play", "stop", "close"...)
//   "tint"  = cor (ARGB) do contorno quando a ferramenta está escolhida
//   "led"   = botão redondo que acende
//   "flat"  = botão sem fundo (barras das janelas)
//   "plain" = lista sem a setinha
//   "light" = lista clara, de letra escura (nome do pattern)
//   "bar"   = knob das barras de título, com aro largo e sem risco
//   "dial"  = knob liso das janelas escuras: a cor (ARGB) do pontinho e do aro; com "middle", o aro começa em cima
//   "metal" = o mesmo, de metal escovado e com marcas em volta
//   "round" = fader deitado de botão redondo: a cor do risco dele; com "middle", acende a partir do meio
//   "dark"  = botão escuro, das janelas dos canais
#pragma once
#include "Theme.hpp"
#include "Icons.hpp"
#include "I18n.hpp"

namespace theme {

/** Cores transparentes que marcam um item de menu como "liga/desliga" ou "escolha única".
    O Look desenha o visto (ou a bolinha) apagado quando o item está desligado. */
const juce::Colour tickItem(0x00000001), radioItem(0x00000002);

/** O item de menu aceso, para o painel de dicas mostrar o nome e o atalho dele. */
struct MenuHint {
    juce::String text, shortcut;
    juce::uint32 at = 0;
    /** Só vale enquanto o menu está aberto. */
    bool live() const { return at != 0 && juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0; }
};
inline MenuHint& menuHint() {
    static MenuHint hint;
    return hint;
}

/** Texto inclinado: as letras embutidas não têm itálico próprio. */
inline void drawSlanted(juce::Graphics& g, const juce::String& s, juce::Rectangle<float> area, juce::Justification where) {
    juce::Graphics::ScopedSaveState state(g);
    const float base = area.getCentreY();
    g.addTransform(juce::AffineTransform::translation(0, -base).sheared(-0.18f, 0).translated(0, base));
    g.drawText(s, area, where, false);
}

/** Bolinha verde que brilha quando ligada, dentro de um aro claro. */
inline void drawLed(juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour colour = green) {
    const auto disc = [&](float d) { return juce::Rectangle<float>(d, d).withCentre(c); };
    g.setColour(juce::Colour(0xff8a9195));
    g.fillEllipse(disc(10));
    g.setColour(on ? colour.withMultipliedSaturation(1.3f).darker(1.5f) : juce::Colour(0xff2f383d));
    g.fillEllipse(disc(8));
    if (on) {
        g.setColour(colour.withMultipliedSaturation(1.2f).darker(0.15f));
        g.fillEllipse(disc(5.2f));
        g.setColour(colour.brighter(0.15f));
        g.fillEllipse(disc(3.4f));
    } else {
        g.setColour(juce::Colour(0xff4a555b));
        g.fillEllipse(disc(5));
    }
}

/** O fundo de um botão ou campo: relevo suave e borda escura. */
inline void drawBox(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, float radius = 3.0f) {
    g.setGradientFill({fill.brighter(0.07f), 0, r.getY(), fill.darker(0.12f), 0, r.getBottom(), false});
    g.fillRoundedRectangle(r, radius);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.fillRect(r.getX() + radius, r.getY() + 1, juce::jmax(0.0f, r.getWidth() - 2 * radius), 1.0f);
    g.setColour(line);
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
}

/** Campo escuro e fundo, das listas suspensas. */
inline void drawWell(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(juce::Colour(0xff272d31));
    g.fillRoundedRectangle(r, 1.5f);
    const auto rim = r.reduced(1), in = r.reduced(2);
    g.setGradientFill({juce::Colour(0xff41464a), 0, rim.getY(), juce::Colour(0xff32373b), 0, rim.getBottom(), false});
    g.fillRect(rim);
    g.setGradientFill({juce::Colour(0xff2b3034), 0, in.getY(), juce::Colour(0xff21262a), 0, in.getBottom(), false});
    g.fillRect(in);
}

/** Knob pequeno: disco escuro com um traço claro perto da borda. `position` vai de 0 a 1. */
inline void drawKnob(juce::Graphics& g, juce::Point<float> c, float d, float position, juce::Colour mark = juce::Colour(0xffbac3c8)) {
    const auto disc = juce::Rectangle<float>(d, d).withCentre(c);
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.fillEllipse(disc.translated(0, d * 0.1f));
    g.setGradientFill({juce::Colour(0xff363e45), c.x, disc.getY(), juce::Colour(0xff272d31), c.x, disc.getBottom(), false});
    g.fillEllipse(disc);
    const auto face = disc.reduced(1);
    juce::ColourGradient metal(juce::Colour(0xff6b757b), c.x, face.getY(), juce::Colour(0xff3b4248), c.x, face.getBottom(), false);
    metal.addColour(0.14, juce::Colour(0xff5b646a));
    metal.addColour(0.75, juce::Colour(0xff3a4147));
    g.setGradientFill(metal);
    g.fillEllipse(face);
    if (position < 0) return; // sem risco
    juce::Path tick;
    tick.addRectangle(c.x - juce::jmax(1.0f, d * 0.1f), disc.getY() + 1, juce::jmax(2.0f, d * 0.2f), d * 0.4f);
    g.setColour(mark);
    g.fillPath(tick, juce::AffineTransform::rotation(juce::degreesToRadians(-160.0f + position * 320.0f), c.x, c.y));
}

/** Knob das barras de título: um aro largo que acende até o valor, e o disco sem risco. */
inline void drawBarKnob(juce::Graphics& g, juce::Point<float> c, float d, float position, bool hot) {
    const auto arc = [&](float from, float to, float width) {
        juce::Path p;
        const float r = d * 0.5f - 2.5f;
        p.addCentredArc(c.x, c.y, r, r, 0, juce::degreesToRadians(-150.0f + from * 300.0f), juce::degreesToRadians(-150.0f + to * 300.0f), true);
        g.strokePath(p, juce::PathStrokeType(width));
    };
    g.setColour(juce::Colour(0xff374046));
    arc(-0.012f, 1.012f, 5);
    g.setColour(juce::Colour(0xff525b61));
    arc(0, 1, 3);
    if (position > 0.001f) {
        g.setColour(juce::Colour(hot ? 0xffffbc40 : 0xfff47e42));
        arc(0, position, 3);
    }
    drawKnob(g, c, d - 7, -1);
}

/** Knob com aro em volta: o arco colorido mostra o valor (a partir do meio, nos de dois lados). */
inline void drawRingKnob(juce::Graphics& g, juce::Point<float> c, float d, float position, bool bipolar, juce::Colour colour) {
    const float r = d * 0.5f - d * 0.07f, width = juce::jmax(2.0f, d * 0.12f);
    const float from = juce::degreesToRadians(-135.0f), to = juce::degreesToRadians(135.0f), at = from + position * (to - from);
    juce::Path ring;
    ring.addCentredArc(c.x, c.y, r, r, 0, from, to, true);
    g.setColour(juce::Colour(0xff2b343a));
    g.strokePath(ring, juce::PathStrokeType(width + 1.6f));
    g.setColour(juce::Colour(0xff515c63));
    g.strokePath(ring, juce::PathStrokeType(width));
    const float start = bipolar ? 0.0f : from;
    if (std::abs(at - start) > 0.03f) {
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, r, r, 0, juce::jmin(start, at), juce::jmax(start, at), true);
        g.setColour(colour);
        g.strokePath(arc, juce::PathStrokeType(width));
    }
    drawKnob(g, c, d * 0.66f, position);
}

// as janelas escuras (canal, plugins)
const juce::Colour darkField(0xff21272b), darkBody(0xff31373b), darkBox(0xff363c40), darkEdge(0xff272d31), darkInk(0xffbdc3c7), lit(0xffffa830);

/** Uma luz com aro claro: acesa em vermelho-alaranjado, ou em outra cor. */
inline void drawLamp(juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour colour = juce::Colour(0xffff6b3c), float alpha = 1) {
    const auto disc = [&](float d) { return juce::Rectangle<float>(d, d).withCentre(c); };
    const auto dark = colour.withMultipliedSaturation(1.05f).withMultipliedBrightness(0.6f);
    g.setColour(juce::Colour(0xff6e7275).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(15));
    g.setColour((on ? dark.interpolatedWith(juce::Colour(0xff323435), 0.62f) : juce::Colour(0xff323435)).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(13));
    g.setColour((on ? dark : juce::Colour(0xff202527)).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(11));
    const auto face = disc(9);
    juce::ColourGradient shade(on ? colour : juce::Colour(0xff4d5457), c.x, face.getY(), on ? colour.interpolatedWith(juce::Colour(0xfffff0c8), 0.75f) : juce::Colour(0xff787f82), c.x, face.getBottom(), false);
    shade.addColour(0.35, on ? colour.interpolatedWith(juce::Colour(0xfffff0c8), 0.16f) : juce::Colour(0xff565d60));
    shade.multiplyOpacity(alpha);
    g.setGradientFill(shade);
    g.fillEllipse(face);
    g.setColour((on ? colour.interpolatedWith(juce::Colour(0xfffffad8), 0.8f) : juce::Colour(0xff838a8d)).withMultipliedAlpha(alpha * 0.8f)); // o brilho, em cima
    g.drawLine(c.x - 1.6f, c.y - 4, c.x + 1.6f, c.y - 4, 1.0f);
}

/** Knob liso: dois aros finos, o disco com um pontinho e, entre os aros, o arco aceso até o valor. */
inline void drawDial(juce::Graphics& g, juce::Point<float> c, float d, float position, bool middle, juce::Colour colour, bool held, bool hot, float alpha) {
    const float face = d * 0.5f - 4, angle = juce::MathConstants<float>::twoPi * position - juce::MathConstants<float>::pi;
    const auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    g.setColour(juce::Colour(0xff282e32).withMultipliedAlpha(alpha));
    g.drawEllipse(disc(d * 0.5f - 0.6f), 1);
    g.setColour(juce::Colour(0xff1f2529).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(face + 1.2f));
    juce::ColourGradient shade(juce::Colour(hot || held ? 0xff656d75 : 0xff555c64), c.x, c.y - face, juce::Colour(hot || held ? 0xff3a434a : 0xff2d353b), c.x, c.y + face, false);
    shade.multiplyOpacity(alpha);
    g.setGradientFill(shade);
    g.fillEllipse(disc(face));
    juce::ColourGradient rim(juce::Colours::white.withAlpha(0.3f * alpha), c.x, c.y - face, juce::Colours::transparentWhite, c.x, c.y, false);
    g.setGradientFill(rim);
    g.drawEllipse(disc(face - 0.5f), 1);
    const float from = middle ? 0.0f : -juce::MathConstants<float>::pi;
    if (std::abs(angle - from) > 0.02f) {
        const float width = held ? 3.4f : 2.1f, r = d * 0.5f - (held ? 2.4f : 2.0f);
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, r, r, 0, juce::jmin(from, angle), juce::jmax(from, angle), true);
        g.setColour((held ? colour.darker(0.25f) : colour).withMultipliedAlpha(alpha));
        g.strokePath(arc, juce::PathStrokeType(width));
    }
    if (face < 8) return; // nos pequenos só o arco mostra o valor
    g.setColour(colour.withMultipliedAlpha(0.75f * alpha));
    const float r = face - 3.3f;
    g.fillEllipse(juce::Rectangle<float>(2.4f, 2.4f).withCentre({c.x + std::sin(angle) * r, c.y - std::cos(angle) * r}));
}

/** Knob de metal escovado, com nove marcas em volta. */
inline void drawMetal(juce::Graphics& g, juce::Point<float> c, float d, float position, juce::Colour colour) {
    constexpr float kTurn = 155;
    const auto at = [&](float degrees, float r) {
        const float a = juce::degreesToRadians(degrees);
        return juce::Point<float>(c.x + std::sin(a) * r, c.y - std::cos(a) * r);
    };
    const auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    g.setColour(juce::Colour(0xff22282c));
    for (int i = -4; i <= 4; ++i) g.drawLine({at(kTurn / 4 * static_cast<float>(i), d * 0.5f - 6), at(kTurn / 4 * static_cast<float>(i), d * 0.5f)}, 1);
    const float ring = d * 0.5f - 7, face = ring - 6.6f;
    g.setGradientFill({juce::Colour(0xff626b70), c.x, c.y - ring, juce::Colour(0xff151b1f), c.x, c.y + ring * 0.6f, false});
    g.fillEllipse(disc(ring));
    g.setColour(juce::Colour(0xff12171a));
    g.fillEllipse(disc(face + 1));
    juce::Path wedge;
    for (int a = 0; a < 360; a += 5) { // o brilho muda com o ângulo, como num disco torneado
        const float shine = std::pow(std::abs(std::cos(juce::degreesToRadians(static_cast<float>(a) - 28))), 5.0f);
        wedge.clear();
        wedge.addPieSegment(disc(face), juce::degreesToRadians(static_cast<float>(a) - 0.6f), juce::degreesToRadians(static_cast<float>(a) + 5.6f), 0);
        g.setColour(juce::Colour(0xff3d4245).interpolatedWith(juce::Colour(0xffb2b5b6), shine * 0.85f));
        g.fillPath(wedge);
    }
    g.setColour(juce::Colour(0xff0f1417).withAlpha(0.6f));
    g.drawEllipse(disc(face), 0.8f);
    g.setColour(colour);
    const auto dot = at(-kTurn + position * 2 * kTurn, (ring + face) * 0.5f);
    g.fillEllipse(juce::Rectangle<float>(2.8f, 2.8f).withCentre(dot));
}

/** Fader deitado: trilho fino, risquinhos embaixo e um botão redondo com um risco. */
inline void drawRound(juce::Graphics& g, juce::Rectangle<float> r, float position, bool middle, juce::Colour colour, int marks) {
    const float y = r.getY() + 9, left = r.getX() + 3, span = r.getWidth() - 6, x = left + 7 + position * (span - 14);
    g.setColour(juce::Colour(0xff21272b));
    g.fillRoundedRectangle(r.getX(), y - 1.8f, r.getWidth(), 3.6f, 1.8f);
    for (int i = 0; i < marks; ++i) {
        const float at = left + 1 + (span - 2) * static_cast<float>(i) / static_cast<float>(marks - 1);
        g.fillRect(at, y + 4, 1.0f, i == 0 || i == marks - 1 ? 8.0f : 5.0f);
    }
    g.fillRect(left + 1, y + 11.4f, span - 2, 0.8f);
    const float from = middle ? left + span / 2 : r.getX() + 1.5f;
    if (std::abs(x - from) > 1) {
        g.setColour(colour);
        g.fillRect(juce::jmin(x, from), y - 0.9f, std::abs(x - from), 1.8f);
    }
    const auto thumb = juce::Rectangle<float>(17, 17).withCentre({x, y});
    g.setGradientFill({juce::Colour(0xff626b71), x, thumb.getY(), juce::Colour(0xff171d21), x, thumb.getBottom(), false});
    g.fillEllipse(thumb);
    g.setGradientFill({juce::Colour(0xff363e43), x, thumb.getY(), juce::Colour(0xff20272b), x, thumb.getBottom(), false});
    g.fillEllipse(thumb.reduced(1.4f));
    g.setColour(colour);
    g.fillRect(x - 0.7f, y - 5, 1.4f, 10.0f);
}

/** Setinhas ‹ › deitadas, que dizem "arraste para mudar o número". */
inline void drawSpin(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour) {
    g.setColour(colour);
    juce::Path p;
    const float x = area.getCentreX(), y = area.getCentreY();
    p.addTriangle(x - 2.4f, y - 2.0f, x + 2.4f, y - 2.0f, x, y - 5.2f);
    p.addTriangle(x - 2.4f, y + 2.0f, x + 2.4f, y + 2.0f, x, y + 5.2f);
    g.fillPath(p);
}

class Look final : public juce::LookAndFeel_V4 {
public:
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& f) override {
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return Faces::get(f.isBold() ? Faces::SansBold : Faces::Sans);
        return LookAndFeel_V4::getTypefaceForFont(f);
    }
    Look() : juce::LookAndFeel_V4(getDarkColourScheme()) {
        const std::pair<int, juce::Colour> colours[] = {
            {juce::TextButton::buttonColourId, panel2},
            {juce::TextButton::buttonOnColourId, accent},
            {juce::TextButton::textColourOffId, juce::Colour(0xffdfe6ea)},
            {juce::TextButton::textColourOnId, juce::Colour(0xff3a2412)},
            {juce::ToggleButton::textColourId, text},
            {juce::ToggleButton::tickColourId, accent},
            {juce::ToggleButton::tickDisabledColourId, muted},
            {juce::ComboBox::backgroundColourId, menuDark},
            {juce::ComboBox::textColourId, juce::Colour(0xffd3dce1)},
            {juce::ComboBox::outlineColourId, line},
            {juce::PopupMenu::backgroundColourId, menu},
            {juce::PopupMenu::textColourId, menuText},
            {juce::PopupMenu::headerTextColourId, juce::Colour(0xffe9eef1)},
            {juce::PopupMenu::highlightedBackgroundColourId, menuHot},
            {juce::PopupMenu::highlightedTextColourId, juce::Colours::white},
            {juce::Label::textColourId, text},
            {juce::TextEditor::backgroundColourId, field},
            {juce::TextEditor::textColourId, text},
            {juce::TextEditor::outlineColourId, line},
            {juce::TextEditor::focusedOutlineColourId, accent},
            {juce::TextEditor::highlightColourId, accent.withAlpha(0.4f)},
            {juce::CaretComponent::caretColourId, accent},
            {juce::Slider::textBoxTextColourId, text},
            {juce::Slider::textBoxOutlineColourId, line},
            {juce::Slider::trackColourId, accent.withAlpha(0.35f)},
            {juce::AlertWindow::backgroundColourId, bar},
            {juce::AlertWindow::textColourId, text},
            {juce::AlertWindow::outlineColourId, line},
            {juce::ResizableWindow::backgroundColourId, background},
            {juce::DocumentWindow::textColourId, text},
            {juce::ListBox::backgroundColourId, field},
            {juce::ListBox::textColourId, text},
            {juce::TooltipWindow::backgroundColourId, line},
            {juce::TooltipWindow::textColourId, text},
        };
        for (const auto& [id, colour] : colours) setColour(id, colour);
    }

    /** O transporte é uma pílula só: PAT e SONG em cima um do outro, Tocar no meio, Parar na ponta. */
    static void drawPill(juce::Graphics& g, juce::Button& b, const juce::String& part, bool over, bool down) {
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState(), left = part == "pat" || part == "song", right = part == "stop";
        juce::Path shape;
        shape.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 14, 14, part == "pat", right, part == "song", right);
        g.setColour(juce::Colour(0xff20282d));
        g.fillPath(shape);
        juce::Path face;
        const auto in = r.withTrimmedLeft(left ? 2.0f : 0.5f).withTrimmedRight(right ? 2.0f : 0.5f)
                            .withTrimmedTop(part == "song" ? 0.0f : 2.0f).withTrimmedBottom(part == "pat" ? 0.0f : 2.0f);
        face.addRoundedRectangle(in.getX(), in.getY(), in.getWidth(), in.getHeight(), 12, 12, part == "pat", right, part == "song", right);
        const float up = down ? -0.1f : over ? 0.08f : 0.0f;
        const auto shade = [up](juce::Colour c) { return up >= 0 ? c.brighter(up) : c.darker(-up); };
        if (left && on) {
            g.setGradientFill({shade(juce::Colour(0xffffe3a0)), in.getCentreX(), in.getCentreY(), shade(juce::Colour(0xffff8f3c)), in.getX(), in.getY(), true});
        } else {
            const float top = part == "song" ? -in.getHeight() : in.getY(), bottom = part == "pat" ? in.getHeight() * 2 : in.getBottom();
            g.setGradientFill({shade(juce::Colour(0xff4b545a)), 0, top, shade(juce::Colour(0xff2b3339)), 0, bottom, false});
        }
        g.fillPath(face);
        if (left) {
            g.setColour(on ? juce::Colour(0xff3c2408) : juce::Colour(0xff5d686e));
            g.setFont(font(10));
            g.drawText(b.getButtonText(), b.getLocalBounds().translated(2, part == "pat" ? 1 : -1), juce::Justification::centred, false);
        } else {
            drawIcon(g, b.getProperties()["icon"].toString(), r, on && part == "play" ? juce::Colour(0xffffb866) : juce::Colour(0xffe2e9ec), 11);
        }
    }
    /** Gravar: um disco com o ponto vermelho no meio; armado, o disco inteiro acende. */
    static void drawRecord(juce::Graphics& g, juce::Button& b, bool over, bool down) {
        const auto r = b.getLocalBounds().toFloat().withSizeKeepingCentre(26, 26);
        const bool on = b.getToggleState();
        g.setColour(juce::Colour(0xff20282d));
        g.fillEllipse(r);
        const auto in = r.reduced(1.5f);
        const float up = down ? 0.0f : over ? 0.14f : 0.05f;
        if (on) g.setGradientFill({juce::Colour(0xffffa48a).brighter(up), in.getCentreX(), in.getCentreY(), juce::Colour(0xffe8382e), in.getCentreX(), in.getY(), true});
        else g.setGradientFill({juce::Colour(0xff4b545a).brighter(up), 0, in.getY(), juce::Colour(0xff323b41), 0, in.getBottom(), false});
        g.fillEllipse(in);
        g.setColour(on ? juce::Colours::white : juce::Colour(0xfffa625a));
        g.fillEllipse(r.withSizeKeepingCentre(9, 9));
    }

    // ---- botões ----
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto& props = b.getProperties();
        if (props.contains("led") || props.contains("tint")) return;
        if (props.contains("pill")) {
            const auto part = props["pill"].toString();
            if (part == "record") drawRecord(g, b, over, down);
            else drawPill(g, b, part, over, down);
            return;
        }
        const auto area = b.getLocalBounds().toFloat();
        if (props.contains("flat")) {
            if (!(over || down) && !b.getToggleState()) return;
            g.setColour(b.getToggleState() ? b.findColour(juce::TextButton::buttonOnColourId) : juce::Colours::white.withAlpha(down ? 0.16f : 0.09f));
            g.fillRoundedRectangle(area, 3.0f);
            return;
        }
        const bool on = b.getToggleState();
        if (props.contains("dark")) {
            g.setColour(juce::Colour(0xff1c2226));
            g.fillRect(area);
            const auto in = area.reduced(1);
            const float up = down ? -0.25f : over ? 0.1f : 0.0f;
            const auto shade = [up](juce::uint32 c) { return up >= 0 ? juce::Colour(c).brighter(up) : juce::Colour(c).darker(-up); };
            g.setGradientFill({shade(0xff373c40), 0, in.getY(), shade(0xff252a2e), 0, in.getBottom(), false});
            g.fillRect(in);
            g.setGradientFill({shade(0xff2c3135), 0, in.getY() + 1, shade(0xff21262a), 0, in.getBottom() - 1, false});
            g.fillRect(in.reduced(1));
            return;
        }
        const auto fill = b.findColour(on ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId);
        // aro escuro por fora; ligado, o botão acende por dentro
        g.setColour(on ? fill.darker(0.55f) : juce::Colour(0xff2f383d));
        g.fillRoundedRectangle(area, 3.5f);
        const auto face = area.reduced(1.5f);
        const float lift = down ? -0.12f : over ? 0.12f : 0.0f;
        auto top = on ? fill.brighter(0.35f) : fill, bottom = on ? fill.withMultipliedSaturation(1.15f) : fill.darker(0.16f);
        if (lift > 0) top = top.brighter(lift), bottom = bottom.brighter(lift);
        else if (lift < 0) top = top.darker(-lift), bottom = bottom.darker(-lift);
        if (on) g.setGradientFill({fill.brighter(0.75f), face.getCentreX(), face.getCentreY(), bottom, face.getCentreX(), face.getY() - 2, true});
        else if (props.contains("icon")) g.setGradientFill({top.brighter(0.1f), face.getCentreX(), face.getCentreY(), bottom, face.getX(), face.getY(), true});
        else g.setGradientFill({top, 0, face.getY(), bottom, 0, face.getBottom(), false});
        g.fillRoundedRectangle(face, 2.5f);
        g.setColour(juce::Colours::white.withAlpha(on ? 0.25f : 0.08f));
        g.drawRoundedRectangle(face.reduced(0.5f), 2.5f, 1.0f);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int height) override { return font(height < 18 ? 9.0f : 11.0f); }
    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool over, bool down) override {
        const auto& props = b.getProperties();
        if (props.contains("pill")) return;
        const float alpha = b.isEnabled() ? 1.0f : 0.35f;
        const auto area = b.getLocalBounds().toFloat();
        if (props.contains("led")) {
            drawLed(g, area.getCentre(), b.getToggleState());
            return;
        }
        auto colour = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        if (props.contains("tint")) { // ferramenta: a escolhida ganha a cor dela e um contorno
            const juce::Colour tint(static_cast<juce::uint32>(static_cast<juce::int64>(props["tint"])));
            if (over || down) {
                g.setColour(tint.withAlpha(down ? 0.18f : 0.06f));
                g.fillRoundedRectangle(area.withSizeKeepingCentre(20, 20), 3.5f);
                g.setColour(tint);
                g.drawRoundedRectangle(area.withSizeKeepingCentre(20, 20).reduced(0.6f), 3.5f, 1.2f);
            }
            colour = b.getToggleState() ? tint : juce::Colour(0xffc6d0d6);
            drawIcon(g, props["icon"].toString(), area, colour.withMultipliedAlpha(alpha),
                     props.contains("iconsize") ? static_cast<float>(props["iconsize"]) : 14.0f);
            return;
        }
        if (props.contains("icon")) {
            const bool flat = props.contains("flat");
            if (flat && !b.getToggleState()) colour = over || down ? juce::Colours::white : juce::Colour(0xffc6d0d6);
            const float size = props.contains("iconsize") ? static_cast<float>(props["iconsize"]) : flat ? 13.0f : 20.0f;
            if (props.contains("dark")) { // linhas finas, encaixadas nos pixels
                const auto spot = area.withSizeKeepingCentre(size, size);
                drawIcon(g, props["icon"].toString(), spot.withPosition(std::floor(spot.getX()), std::floor(spot.getY())), (over || down ? juce::Colours::white : juce::Colour(0xffc3c9cd)).withMultipliedAlpha(alpha), size);
                return;
            }
            drawIcon(g, props["icon"].toString(), area, colour.withMultipliedAlpha(alpha), size);
            return;
        }
        g.setColour((props.contains("dark") ? darkInk : colour).withMultipliedAlpha(alpha));
        if (props.contains("narrow")) g.setFont(narrow(15.4f).withHorizontalScale(0.94f));
        else g.setFont(getTextButtonFont(b, b.getHeight()));
        g.drawFittedText(i18n::tr(b.getButtonText()), b.getLocalBounds().reduced(2, 0), juce::Justification::centred, 1, 0.8f);
    }
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override {
        const float y = static_cast<float>(b.getHeight()) * 0.5f;
        drawLed(g, {8, y}, b.getToggleState(), juce::Colour(0xffff8a5e));
        g.setColour((over ? juce::Colours::white : text).withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.45f));
        g.setFont(font(11));
        g.drawFittedText(i18n::tr(b.getButtonText()), b.getLocalBounds().withTrimmedLeft(18), juce::Justification::centredLeft, 1, 0.8f);
    }

    // ---- listas ----
    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override {
        const juce::Rectangle<float> r(0, 0, static_cast<float>(width), static_cast<float>(height));
        const bool light = box.getProperties().contains("light");
        if (light) {
            g.setGradientFill({juce::Colour(0xffcbd8de), 0, 0, juce::Colour(0xffb9cad2), 0, r.getBottom(), false});
            g.fillRect(r);
            g.setColour(line);
            g.drawRect(r, 1.0f);
        } else {
            drawWell(g, r);
        }
        if (box.getProperties().contains("plain")) return;
        const float x = r.getRight() - (light ? 9 : 7), y = r.getCentreY();
        if (light) {
            drawSpin(g, {x - 4, y - 8, 8, 16}, menuText.withAlpha(0.45f));
            return;
        }
        juce::Path arrow;
        arrow.addTriangle(x - 2, y - 4, x - 2, y + 4, x + 2.5f, y);
        g.setColour(juce::Colour(0xff737e84).withAlpha(box.isEnabled() ? 1.0f : 0.3f));
        g.fillPath(arrow);
    }
    juce::Font getComboBoxFont(juce::ComboBox& box) override {
        return box.getProperties().contains("light") ? narrow(17.5f).withHorizontalScale(0.9f) : font(11);
    }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        const bool plain = box.getProperties().contains("plain"), light = box.getProperties().contains("light");
        label.setBounds(1, 1, box.getWidth() - (plain ? 2 : light ? 13 : 16), box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
        label.setColour(juce::Label::textColourId, light ? juce::Colour(0xff1d272c) : box.findColour(juce::ComboBox::textColourId));
        label.setJustificationType(plain ? juce::Justification::centred : light ? juce::Justification::centredRight : juce::Justification::centredLeft);
        label.setBorderSize(juce::BorderSize<int>(0, 3, 0, 2));
        label.setMinimumHorizontalScale(0.7f);
    }
    /** Listas compridas abrem abaixo do campo, como os outros menus. */
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(juce::ComboBox& box, juce::Label& label) override {
        return LookAndFeel_V4::getOptionsForComboBoxPopupMenu(box, label).withStandardItemHeight(19);
    }

    void drawResizableFrame(juce::Graphics&, int, int, const juce::BorderSize<int>&) override {}
    /** O canto das janelas: um triângulo escuro pequeno. */
    void drawCornerResizer(juce::Graphics& g, int w, int h, bool over, bool dragging) override {
        juce::Path p;
        const auto right = static_cast<float>(w), bottom = static_cast<float>(h);
        p.addTriangle(right, bottom - 5, right, bottom, right - 5, bottom);
        g.setColour(over || dragging ? juce::Colour(0xff8a959b) : line);
        g.fillPath(p);
    }

    // ---- menus ----
    /** As listas suspensas abrem escuras e sem visto: a escolhida fica acesa. */
    static bool isList(const juce::PopupMenu::Options& o) {
        const auto* target = o.getTargetComponent();
        return target != nullptr && (dynamic_cast<const juce::ComboBox*>(target) != nullptr || target->getProperties().contains("list"));
    }
    juce::Font getPopupMenuFont() override { return font(11); }
    void drawPopupMenuBackgroundWithOptions(juce::Graphics& g, int width, int height, const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        g.fillAll(list ? juce::Colour(0xff1a1f23) : menu);
        g.setColour(list ? juce::Colour(0xff12171a) : menuEdge);
        g.drawRect(0, 0, width, height, 2);
    }
    int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) override { return 2; }
    int getPopupMenuColumnSeparatorWidthWithOptions(const juce::PopupMenu::Options&) override { return 2; }
    void drawPopupMenuColumnSeparatorWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::PopupMenu::Options&) override {
        g.setColour(menuEdge);
        g.fillRect(area);
    }
    void getIdealPopupMenuItemSizeWithOptions(const juce::String& name, bool separator, int, int& width, int& height,
                                              const juce::PopupMenu::Options& options) override {
        height = separator ? 7 : 19;
        if (separator) {
            width = 40;
            return;
        }
        // o JUCE entrega "texto   atalho" juntos; cada parte é medida já no idioma da tela
        const int cut = name.lastIndexOf("   ");
        const auto wide = [](const juce::String& s) { return juce::GlyphArrangement::getStringWidth(font(11), i18n::tr(s)); };
        const float w = cut > 0 ? wide(name.substring(0, cut)) + wide(name.substring(cut + 3)) + 26 : wide(name);
        width = juce::roundToInt(w) + (isList(options) ? 14 : 16 + 20);
    }
    void getIdealPopupMenuSectionHeaderSizeWithOptions(const juce::String& name, int, int& width, int& height,
                                                       const juce::PopupMenu::Options&) override {
        height = 16;
        width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(10), i18n::tr(name))) + 16;
    }
    void drawPopupMenuSectionHeaderWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name,
                                               const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        g.setColour(list ? juce::Colour(0xff2b3034) : menuHeader);
        g.fillRect(area);
        g.setColour(list ? juce::Colour(0xff8f979c) : findColour(juce::PopupMenu::headerTextColourId));
        g.setFont(font(10));
        g.drawText(i18n::tr(name), area.withTrimmedLeft(4), juce::Justification::centredLeft, true);
    }
    void drawPopupMenuItemWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted,
                                      const juce::PopupMenu::Item& item, const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        if (item.isSeparator) {
            g.setColour(list ? juce::Colour(0xff3a4247) : menuText.withAlpha(0.28f));
            g.fillRect(area.withSizeKeepingCentre(area.getWidth(), 1));
            return;
        }
        const bool hot = highlighted && item.isEnabled;
        if (hot) {
            g.setColour(menuHot);
            g.fillRect(area);
            menuHint() = {i18n::tr(item.text), item.shortcutKeyDescription, juce::Time::getMillisecondCounter()};
        }
        if (list) {
            if (!hot && item.isTicked) {
                g.setColour(menuHot.withAlpha(0.45f));
                g.fillRect(area);
            }
            g.setColour(hot || item.isTicked ? juce::Colours::white : juce::Colour(0xffa9b0b4).withMultipliedAlpha(item.isEnabled ? 1.0f : 0.4f));
            g.setFont(font(11));
            g.drawText(i18n::tr(item.text), area.withTrimmedLeft(4), juce::Justification::centredLeft, true);
            if (item.subMenu != nullptr) drawIcon(g, "options", area.toFloat().removeFromRight(14), juce::Colour(0xffa9b0b4), 8);
            return;
        }
        const auto ink = hot ? juce::Colours::white : menuText.withAlpha(item.isEnabled ? 1.0f : 0.38f);
        const float x = static_cast<float>(area.getX()), y = static_cast<float>(area.getCentreY());
        const bool radio = item.colour == radioItem, tick = item.colour == tickItem;
        if (radio) {
            g.setColour(ink.withMultipliedAlpha(item.isTicked ? 0.45f : 0.2f));
            g.drawEllipse(x + 3.5f, y - 4, 8, 8, 1.0f);
            g.setColour(ink);
            if (item.isTicked) g.fillEllipse(x + 5.5f, y - 2, 4, 4);
        } else if (!radio && (item.isTicked || tick)) {
            juce::Path mark;
            mark.startNewSubPath(x + 3.5f, y + 0.5f);
            mark.lineTo(x + 6.5f, y + 4);
            mark.lineTo(x + 12, y - 4);
            g.setColour(ink.withMultipliedAlpha(item.isTicked ? 1.0f : 0.16f));
            g.strokePath(mark, juce::PathStrokeType(item.isTicked ? 1.6f : 1.2f));
        }
        const auto row = area.withTrimmedLeft(16);
        if (item.image != nullptr) item.image->drawWithin(g, area.withWidth(16).reduced(1, 3).toFloat(), juce::RectanglePlacement::centred, item.isEnabled ? 1.0f : 0.4f);
        // cor de verdade (paleta de cores): um quadradinho antes do nome
        if (item.colour.getAlpha() > 0) {
            g.setColour(item.colour);
            g.fillRoundedRectangle(x + 3, y - 5, 10, 10, 2.0f);
        }
        g.setColour(ink);
        g.setFont(font(11));
        g.drawText(i18n::tr(item.text), row.withTrimmedRight(6), juce::Justification::centredLeft, true);
        if (item.subMenu != nullptr) {
            juce::Path chevron;
            const float right = static_cast<float>(area.getRight()) - 8;
            chevron.startNewSubPath(right - 3, y - 4);
            chevron.lineTo(right + 1, y);
            chevron.lineTo(right - 3, y + 4);
            g.strokePath(chevron, juce::PathStrokeType(1.2f));
        } else if (item.shortcutKeyDescription.isNotEmpty()) {
            g.setColour(ink.withMultipliedAlpha(hot ? 0.85f : 0.55f));
            drawSlanted(g, i18n::tr(item.shortcutKeyDescription), row.withTrimmedRight(14).toFloat(), juce::Justification::centredRight);
        }
    }
    juce::Font getMenuBarFont(juce::MenuBarComponent&, int, const juce::String&) override { return narrow(16.8f).withHorizontalScale(0.82f); }
    int getMenuBarItemWidth(juce::MenuBarComponent& bar, int index, const juce::String& name) override {
        return juce::roundToInt(juce::GlyphArrangement::getStringWidth(getMenuBarFont(bar, index, name), i18n::tr(name))) + 7;
    }
    void drawMenuBarBackground(juce::Graphics&, int, int, bool, juce::MenuBarComponent&) override {}
    void drawMenuBarItem(juce::Graphics& g, int width, int height, int index, const juce::String& name, bool over, bool open,
                         bool, juce::MenuBarComponent& bar) override {
        if (over || open) {
            g.setColour(juce::Colour(0xff3a4e4f).withAlpha(open ? 1.0f : 0.55f));
            g.fillRect(0, 0, width, height);
        }
        g.setColour(lcdText);
        g.setFont(getMenuBarFont(bar, index, name));
        g.drawText(i18n::tr(name), -4, 0, width + 8, height, juce::Justification::centred, false);
    }

    // ---- knobs e faders ----
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float, float,
                          juce::Slider& slider) override {
        const float d = static_cast<float>(juce::jmin(width, height, 40));
        const juce::Point<float> c(static_cast<float>(x) + static_cast<float>(width) * 0.5f, static_cast<float>(y) + static_cast<float>(height) * 0.5f);
        const auto& props = slider.getProperties();
        const auto colourOf = [&props](const char* name) { return juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(props[name]))); };
        if (props.contains("bar")) {
            drawBarKnob(g, c, d, position, slider.isMouseOverOrDragging());
            return;
        }
        if (props.contains("dial")) {
            const bool held = slider.isMouseButtonDown() || props.contains("held");
            if (props.contains("backdrop")) { // encosta numa caixa: um disco da cor do fundo por baixo
                g.setColour(darkField);
                g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
            }
            drawDial(g, c, d, position, props.contains("middle"), colourOf("dial"), held, slider.isMouseOver(), slider.isEnabled() && !props.contains("faded") ? 1.0f : 0.35f);
            return;
        }
        if (props.contains("metal")) {
            drawMetal(g, c, static_cast<float>(juce::jmin(width, height)), position, colourOf("metal"));
            return;
        }
        if (d < 18) {
            drawKnob(g, c, juce::jmin(d, 14.0f), position);
            return;
        }
        const bool bipolar = slider.getMinimum() < 0 && slider.getMaximum() > 0 && std::abs(slider.getMinimum() + slider.getMaximum()) < 1e-6;
        const auto& tint = slider.getProperties()["tint"];
        drawRingKnob(g, c, d, position, bipolar, tint.isVoid() ? accent : juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(tint))));
    }
    int getSliderThumbRadius(juce::Slider& s) override { return s.isVertical() ? 12 : LookAndFeel_V4::getSliderThumbRadius(s); }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float position, float low, float high,
                          juce::Slider::SliderStyle style, juce::Slider& s) override {
        if (s.getProperties().contains("tempo")) { // caixa clara, com as setinhas à direita
            const auto r = s.getLocalBounds().toFloat();
            g.setColour(juce::Colour(0xff8b999f));
            g.fillRoundedRectangle(r, 5.0f);
            g.setGradientFill({juce::Colour(0xffcad7dd), 0, 0, juce::Colour(0xffb8c8cf), 0, r.getBottom(), false});
            g.fillRoundedRectangle(r.reduced(1), 4.0f);
            drawSpin(g, r.withLeft(r.getRight() - 10).withTrimmedRight(1), menuText.withAlpha(0.35f));
            return;
        }
        if (s.getProperties().contains("round")) {
            const auto at = static_cast<float>(s.valueToProportionOfLength(s.getValue()));
            drawRound(g, s.getLocalBounds().toFloat(), at, s.getProperties().contains("middle"), juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(s.getProperties()["round"]))),
                      static_cast<int>(s.getProperties().getWithDefault("marks", 9)));
            return;
        }
        if (style == juce::Slider::LinearBar) {
            const auto all = s.getLocalBounds().toFloat();
            drawBox(g, all, field);
            g.setColour(s.findColour(juce::Slider::trackColourId));
            g.fillRoundedRectangle(all.withWidth(juce::jmax(0.0f, position - all.getX())).reduced(1.0f), 2.0f);
            return;
        }
        if (style == juce::Slider::LinearHorizontal) { // risquinhos em cima, trilho vermelho até o botão
            const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.62f, l = static_cast<float>(x), r = static_cast<float>(x + width);
            const float dim = s.isEnabled() ? 1.0f : 0.35f;
            g.setColour(juce::Colour(0xff2b3439).withMultipliedAlpha(dim));
            const int marks = s.getInterval() > 0 ? juce::jlimit(2, 20, juce::roundToInt((s.getMaximum() - s.getMinimum()) / s.getInterval())) : 10;
            for (int i = 0; i <= marks; ++i)
                g.fillRect(l + (r - l) * static_cast<float>(i) / static_cast<float>(marks) - 0.5f, static_cast<float>(y), 1.0f, i == 0 || i == marks ? 9.0f : 6.0f);
            g.fillRoundedRectangle(l - 2, cy - 2, r - l + 4, 4, 2);
            g.setColour(juce::Colour(0xffb0282c).withMultipliedAlpha(dim));
            g.fillRect(l, cy - 0.75f, juce::jmax(0.0f, position - l), 1.5f);
            const auto disc = juce::Rectangle<float>(15, 15).withCentre({position, cy});
            g.setColour(juce::Colour(0xff20282d).withMultipliedAlpha(dim));
            g.fillEllipse(disc.expanded(1));
            g.setGradientFill({juce::Colour(0xff566068).withMultipliedAlpha(dim), 0, disc.getY(), juce::Colour(0xff353e44).withMultipliedAlpha(dim), 0, disc.getBottom(), false});
            g.fillEllipse(disc);
            g.setColour(juce::Colour(0xffd23a3a).withMultipliedAlpha(dim));
            g.fillRect(position - 0.75f, cy - 5, 1.5f, 10.0f);
            return;
        }
        if (style != juce::Slider::LinearVertical) {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, low, high, style, s);
            return;
        }
        drawFader(g, static_cast<float>(x) + static_cast<float>(width) * 0.5f, static_cast<float>(y), static_cast<float>(height), position,
                  static_cast<bool>(s.getProperties()["selected"]));
    }
    /** Trilho fino e botão claro de 14 x 24, com o risco do meio mostrando a posição. */
    static void drawFader(juce::Graphics& g, float cx, float top, float height, float position, bool selected) {
        g.setColour(juce::Colour(0xff272f34));
        g.fillRoundedRectangle(cx - 2, top - 12, 4, height + 24, 2);
        g.setColour(selected ? juce::Colour(0xff8dbc4a) : juce::Colour(0xff586269));
        g.fillRect(cx - 0.5f, position, 1.0f, juce::jmax(0.0f, top + height + 10 - position));
        const juce::Rectangle<float> thumb(cx - 7, position - 12, 14, 24);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(thumb.translated(0, 2), 2.5f);
        const juce::Colour light = selected ? juce::Colour(0xffc3f575) : juce::Colour(0xffb7bac3);
        const juce::Colour dark = selected ? juce::Colour(0xff447600) : juce::Colour(0xff494c55);
        juce::ColourGradient metal(light, 0, thumb.getY(), light.darker(0.25f), 0, thumb.getBottom(), false);
        metal.addColour(0.46, light.darker(0.12f));
        metal.addColour(0.54, light.brighter(0.15f));
        g.setGradientFill(metal);
        g.fillRoundedRectangle(thumb, 2.5f);
        g.setColour(dark);
        g.fillRect(thumb.getX() + 1, position - 1, thumb.getWidth() - 2, 2.0f);
        for (const float dy : {-7.0f, -4.5f, 4.5f, 7.0f}) g.fillRect(thumb.getX() + 3, position + dy - 0.4f, thumb.getWidth() - 6, 0.8f);
        g.setColour(juce::Colour(0xff20272b));
        g.drawRoundedRectangle(thumb, 2.5f, 1.0f);
    }

    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* label = LookAndFeel_V4::createSliderTextBox(s);
        if (s.getProperties().contains("tempo")) { // número escuro numa caixa clara
            const juce::Colour ink(0xff1d272c);
            label->setFont(narrow(18.2f));
            label->setColour(juce::Label::textColourId, ink);
            label->setColour(juce::Label::textWhenEditingColourId, ink);
            label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
            label->setColour(juce::Label::outlineWhenEditingColourId, accent);
            label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            label->setColour(juce::Label::backgroundWhenEditingColourId, juce::Colour(0xffe4ecf0));
        } else {
            label->setFont(font(10));
        }
        return label;
    }
    juce::Font getLabelFont(juce::Label& label) override { return label.getFont(); }
    void drawLabel(juce::Graphics& g, juce::Label& label) override {
        auto* slider = dynamic_cast<juce::Slider*>(label.getParentComponent());
        if (slider == nullptr || !slider->getProperties().contains("tempo") || label.isBeingEdited()) {
            LookAndFeel_V4::drawLabel(g, label);
            return;
        }
        // 130.000: a parte inteira grande, os milésimos pequenos, apoiados na mesma linha
        const auto text = label.getText();
        const auto whole = text.upToFirstOccurrenceOf(".", false, false), rest = text.fromFirstOccurrenceOf(".", true, false);
        const auto big = narrow(18.2f), small = narrow(12.5f);
        g.setColour(juce::Colour(0xff1d272c));
        const float tail = juce::GlyphArrangement::getStringWidth(small, rest), right = static_cast<float>(label.getWidth()) - 10;
        const int base = label.getHeight() / 2 + 7;
        g.setFont(small);
        g.drawSingleLineText(rest, juce::roundToInt(right - tail), base);
        g.setFont(big);
        g.drawSingleLineText(whole, juce::roundToInt(right - tail - juce::GlyphArrangement::getStringWidth(big, whole)), base);
    }

    // ---- caixas de diálogo ----
    juce::Font getAlertWindowTitleFont() override { return font(13, true); }
    juce::Font getAlertWindowMessageFont() override { return font(12); }
    juce::Font getAlertWindowFont() override { return font(11); }
    int getAlertWindowButtonHeight() override { return 24; }
    void drawAlertBox(juce::Graphics& g, juce::AlertWindow& w, const juce::Rectangle<int>& textArea, juce::TextLayout& layout) override {
        const auto all = w.getLocalBounds().toFloat();
        g.fillAll(line);
        g.setGradientFill({panel2, 0, 0, bar, 0, all.getBottom(), false});
        g.fillRect(all.reduced(1.5f));
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRect(all.reduced(1.5f).withHeight(1));
        layout.draw(g, textArea.toFloat());
    }

    // ---- rolagem ----
    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                       int start, int size, bool over, bool down) override {
        const juce::Rectangle<int> track(x, y, width, height);
        g.setColour(juce::Colour(0xff353f45));
        g.fillRect(track);
        if (size <= 0) return;
        const auto thumb = vertical ? juce::Rectangle<int>(x, start, width, size) : juce::Rectangle<int>(start, y, size, height);
        g.setColour(juce::Colour(0xff65717a).brighter(down ? 0.25f : over ? 0.12f : 0.0f));
        g.fillRoundedRectangle(thumb.toFloat().reduced(1.0f), 2.0f);
    }
    int getDefaultScrollbarWidth() override { return 10; }
};

} // namespace theme
