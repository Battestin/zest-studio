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
//   "key"   = botão da barra de cima; o valor diz como ele acende com o mouse em cima: "hot", "blue", "red" ou nada
#pragma once
#include "Skin.hpp"
#include "Theme.hpp"
#include "BarArt.hpp"
#include "Icons.hpp"
#include "I18n.hpp"
#include "MenuKeys.hpp"
#include <algorithm>
#include <optional>
#include <vector>

namespace theme {

/** Cores transparentes que marcam um item de menu como "liga/desliga" ou "escolha única".
    O Look desenha o visto (ou a bolinha) apagado quando o item está desligado; `pickItem` só engrossa a letra do escolhido, e `aimItem` é a bolinha que também engrossa. */
const juce::Colour tickItem(0x00000001), radioItem(0x00000002), pickItem(0x00000003), aimItem(0x00000004);

/** A cor da moldura e do fundo das janelas: a que não está na frente clareia (a janela avisa o conteúdo pela propriedade "front"). */
inline juce::Colour ground(const juce::Component& c) {
    for (const auto* p = &c; p != nullptr; p = p->getParentComponent())
        if (const auto* front = p->getProperties().getVarPointer("front")) return static_cast<bool>(*front) ? bar : juce::Colour(0xff434c51);
    return bar;
}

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

/** A cor do objeto de que o menu aberto fala (um clipe, uma pista, um canal); transparente: o cinza de sempre. */
struct MenuTint {
    juce::Colour colour;
    int turn = 0; // o menu que a pôs é o único que a tira
};
inline MenuTint& menuTint() {
    static MenuTint tint;
    return tint;
}
/** Uma cor dos menus puxada para a do objeto, com a mesma claridade. Um objeto cinza não muda nada. */
inline juce::Colour tinted(juce::Colour base) {
    if (menuTint().colour.isTransparent()) return base;
    constexpr float usual = 0.104f, most = 0.28f; // a saturação do fundo dos menus: normal e no máximo
    float h = 0, s = 0, l = 0, own = 0, light = 0;
    base.getHSL(h, own, light);
    menuTint().colour.getHSL(h, s, l);
    const float target = juce::jmin(most, s * 0.9f);
    if (target < usual) return base;
    return juce::Colour::fromHSL(h, juce::jmin(1.0f, own + (target - usual) * juce::jmin(1.8f, own / usual)), light, 1.0f);
}

/** Onde o próximo menu abre: o canto de cima, à esquerda, na tela. */
inline std::optional<juce::Point<int>>& menuSpot() {
    static std::optional<juce::Point<int>> spot;
    return spot;
}
/**
 * Um menu abre sempre para baixo e para a direita do seu canto (num submenu, o alto do item que o abriu) e, sem
 * espaço, encosta na borda da tela. O JUCE viraria o menu para o outro lado conforme a metade da tela.
 */
inline void placeMenu(juce::Component& window) {
    static std::vector<juce::Component::SafePointer<juce::Component>> open; // os menus na tela, do primeiro ao último submenu
    open.erase(std::remove_if(open.begin(), open.end(), [](const auto& m) { return m == nullptr; }), open.end());
    const auto now = window.getScreenBounds();
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForPoint(menuSpot().value_or(now.getPosition()).toFloat());
    if (display == nullptr) return;
    const auto screen = display->userBounds.toNearestInt();
    const int w = now.getWidth(), h = now.getHeight();
    auto at = now.getPosition();
    if (menuSpot()) {
        at = *menuSpot();
    } else {
        const auto usual = [&](juce::Rectangle<int> item) { // a altura que o JUCE dá ao submenu deste item
            const int y = item.getCentreY() > screen.getCentreY() ? juce::jmax(screen.getY(), item.getBottom() - h) + 2 : item.getY() - 2;
            return juce::jmax(screen.getY() + 1, juce::jmin(screen.getBottom() - (h + 6), y));
        };
        const auto mouse = juce::Desktop::getMousePosition();
        bool found = false;
        for (auto m = open.rbegin(); m != open.rend() && !found; ++m)
            for (auto* child : (*m)->getChildren()) {
                const auto item = child->getScreenBounds();
                if ((item.getRight() != now.getX() && item.getX() != now.getRight()) || std::abs(usual(item) - now.getY()) > 1) continue;
                if (found && !item.contains(mouse)) continue;
                found = true;
                at = {now.getX() + (item.getRight() == now.getX() ? -2 : 2), item.getY() - 2}; // as bordas dos dois menus ficam uma sobre a outra
                if (item.contains(mouse)) break;
            }
    }
    open.emplace_back(&window);
    if (h > screen.getHeight() - 26) return; // alto demais: rola, e o JUCE cuida disso
    window.setTopLeftPosition(juce::jmax(screen.getX(), juce::jmin(at.x, screen.getRight() - 1 - w)),
                              juce::jmax(screen.getY(), juce::jmin(at.y, screen.getBottom() - 16 - h)));
}

/** Texto inclinado: as letras embutidas não têm itálico próprio. */
inline void drawSlanted(juce::Graphics& g, const juce::String& s, juce::Rectangle<float> area, juce::Justification where) {
    juce::Graphics::ScopedSaveState state(g);
    const float base = area.getCentreY();
    g.addTransform(juce::AffineTransform::translation(0, -base).sheared(-0.18f, 0).translated(0, base));
    theme::drawText(g, s, area, where, false);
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
inline void drawWell(juce::Graphics& g, juce::Rectangle<float> r, bool lifted = false) {
    const auto tone = [lifted](juce::uint32 dark) { return plus(juce::Colour(dark), lifted ? 10 : 0); };
    g.setColour(tone(0xff252d33));
    g.fillRoundedRectangle(r, 2.2f);
    const auto rim = r.reduced(1), in = r.reduced(2);
    g.setGradientFill({tone(0xff41464a), 0, rim.getY(), tone(0xff32373b), 0, rim.getBottom(), false});
    g.fillRect(rim);
    g.setGradientFill({tone(0xff2b3034), 0, in.getY(), tone(0xff21262a), 0, in.getBottom(), false});
    g.fillRect(in);
}

/** Knob pequeno: disco escuro com um traço claro perto da borda e a sombra embaixo. `position` vai de 0 a 1 (negativa:
    sem traço). */
inline void drawKnob(juce::Graphics& g, juce::Point<float> c, float d, float position, juce::Colour mark = juce::Colour(0xffbac3c8)) {
    const auto disc = [&](float in) { return juce::Rectangle<float>(d - in, d - in).withCentre(c); };
    const auto down = [&](std::initializer_list<std::pair<float, juce::uint32>> tones) { // de cima até embaixo do disco
        const float top = c.y - d * 0.5f;
        juce::ColourGradient shade(juce::Colour(tones.begin()->second), 0, top, juce::Colour((tones.end() - 1)->second), 0, top + d, false);
        for (const auto& [at, tone] : tones) shade.addColour(at, juce::Colour(tone));
        g.setGradientFill(shade);
    };
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillEllipse(juce::Rectangle<float>(d * 0.7f, d * 0.7f).withCentre({c.x, c.y + d * 0.29f}));
    down({{0.0f, 0xff363f45}, {0.55f, 0xff343c42}, {1.0f, 0xff242b2f}});
    g.fillEllipse(disc(0));
    down({{0.0f, 0xff70777d}, {0.09f, 0xff6c747a}, {0.28f, 0xff5a6167}, {0.45f, 0xff4a5157}, {0.56f, 0xff40474d}, {1.0f, 0xff3e454b}});
    g.fillEllipse(disc(2));
    down({{0.0f, 0xff5e656b}, {1.0f, 0xff2f363c}});
    g.fillEllipse(disc(4.2f));
    if (position < 0) return;
    juce::Path tick;
    tick.addRectangle(c.x - 1, c.y - d * 0.5f + 2.3f, 2, d * 0.5f - 2.85f);
    g.setColour(mark);
    g.fillPath(tick, juce::AffineTransform::rotation(juce::degreesToRadians(-160.0f + position * 320.0f), c.x, c.y));
}

/** Knob das barras de título: um aro largo que acende até o valor, e o disco sem risco. */
inline void drawBarKnob(juce::Graphics& g, juce::Point<float> c, float d, float position, bool hot) {
    const auto arc = [&](float from, float to, float width) {
        juce::Path p;
        const float r = d * 0.5f - 1.5f;
        p.addCentredArc(c.x, c.y, r, r, 0, juce::degreesToRadians(-165.0f + from * 330.0f), juce::degreesToRadians(-165.0f + to * 330.0f), true);
        g.strokePath(p, juce::PathStrokeType(width));
    };
    g.setColour(juce::Colour(0xff374046));
    arc(-0.012f, 1.012f, 5);
    g.setColour(juce::Colour(0xff525b61));
    arc(0, 1, 3);
    if (position > 0.001f) {
        g.setColour(juce::Colour(hot ? 0xffffbc40 : 0xffff8040));
        arc(0, position, 3);
    }
    drawKnob(g, c, d - (hot ? 9.0f : 7.0f), -1); // com o mouse em cima, o botão encolhe um pouco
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

/** A luzinha dos canais e das pistas: 10 px com o centro entre dois pixels, 11 px com o centro num deles. */
inline void drawSmallLamp(juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour colour, float size, float alpha = 1) {
    const auto ink = [&](juce::uint32 c1) { // as cores são as da verde; as outras giram dela
        const juce::Colour green(0xffb6e56c), base(c1);
        return base.withRotatedHue(colour.getHue() - green.getHue()).withMultipliedAlpha(alpha);
    };
    const auto disc = [&](float in) { return juce::Rectangle<float>(size - in, size - in).withCentre(c); };
    g.setColour(juce::Colours::white.withAlpha(0.27f * alpha));
    g.fillEllipse(disc(0));
    g.setColour(on ? ink(0xff122a26) : juce::Colour(0xff14171a).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(2.7f));
    g.setColour(on ? ink(0xff458c09) : juce::Colour(0xff23292c).withMultipliedAlpha(alpha));
    g.fillEllipse(disc(4.3f));
    const auto face = disc(5.9f);
    const auto tone = [&](juce::uint32 lit, juce::uint32 dead) { return on ? ink(lit) : juce::Colour(dead).withMultipliedAlpha(alpha); };
    juce::ColourGradient shade(tone(0xfff9fccf, 0xff868f93), 0, face.getY() + 0.6f, tone(0xffbfec72, 0xff6b7275), 0, face.getBottom(), false);
    shade.addColour(0.24, tone(0xff9bdc3e, 0xff52595c));
    shade.addColour(0.5, tone(0xffaae05a, 0xff5b6265));
    shade.addColour(0.74, tone(0xffbfea7a, 0xff6a7173));
    g.setGradientFill(shade);
    g.fillEllipse(face);
}
/** Uma luz com aro claro: acesa em vermelho-alaranjado, ou em outra cor. Os aros têm sempre a mesma largura; na pequena
    só o miolo encolhe, e o centro dela fica entre dois pixels. A cor é calculada ponto a ponto. */
inline void drawLamp(juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour colour = juce::Colour(0xffec6f48), float alpha = 1, bool small = false) {
    struct Stop {
        float inside; // a distância até a borda de fora
        juce::uint32 lit, dead;
    };
    static constexpr Stop kRings[] = {{0.5f, 0xff757c80, 0xff757c80}, {0.79f, 0xff757175, 0xff6c7175}, {1.18f, 0xff6d5b5e, 0xff595b5e}, {1.5f, 0xff573637, 0xff343637},
                                      {1.84f, 0xff41191a, 0xff17191a}, {2.11f, 0xff5b1a12, 0xff151819}, {2.5f, 0xff972e18, 0xff252a2c}};
    if (small) c = {std::floor(c.x), std::ceil(c.y)};
    const float out = small ? 6.0f : 7.5f, half = small ? 7.0f : 8.5f, size = out - 3.12f, turn = colour.getHue() - juce::Colour(0xffec6f48).getHue();
    const auto ink = [&](juce::uint32 lit, juce::uint32 dead) { return on ? juce::Colour(lit).withRotatedHue(turn) : juce::Colour(dead); };
    const auto ring = [&](float inside) {
        for (size_t i = 1; i < std::size(kRings); ++i)
            if (inside < kRings[i].inside) {
                const auto &from = kRings[i - 1], &to = kRings[i];
                return ink(from.lit, from.dead).interpolatedWith(ink(to.lit, to.dead), juce::jmax(0.0f, inside - from.inside) / (to.inside - from.inside));
            }
        return ink(std::rbegin(kRings)->lit, std::rbegin(kRings)->dead);
    };
    const juce::Colour base = ink(0xffec714b, 0xff4e5558), cream(on ? 0xfffcf5d5 : 0xff838a8d);
    const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::Image art(juce::Image::ARGB, juce::roundToInt(half * 2 * scale), juce::roundToInt(half * 2 * scale), true, juce::SoftwareImageType());
    for (int py = 0; py < art.getHeight(); ++py)
        for (int px = 0; px < art.getWidth(); ++px) {
            const float x = (static_cast<float>(px) + 0.5f) / scale - half, y = (static_cast<float>(py) + 0.5f) / scale - half, away = std::hypot(x, y), inside = out - away;
            // a face: mais clara embaixo e na beira, com uma lua fina de brilho em cima
            const float bow = std::sqrt(juce::jmax(0.0f, 1 - x * x / (size * size)));
            const float light = juce::jlimit(0.0f, 1.0f, (y - 0.8f + size * 0.66f) / (size * 1.527f)), shine = juce::jlimit(0.0f, 1.0f, bow * (0.9f - size) + 0.5f - y);
            const auto face = base.interpolatedWith(cream, light).interpolatedWith(cream, juce::jmax(shine, 0.26f * away * away / (size * size)));
            art.setPixelAt(px, py, ring(inside).interpolatedWith(face, juce::jlimit(0.0f, 1.0f, (inside - 2.57f) * 0.82f + shine * bow * bow * 0.24f)).withAlpha(juce::jlimit(0.0f, 1.0f, inside + 0.48f)));
        }
    g.setOpacity(alpha);
    g.drawImage(art, juce::Rectangle<float>(half * 2, half * 2).withCentre(c));
}

/** A cor dos ícones soltos nas barras das janelas. */
inline const juce::Colour kIconInk{0xffd3d9dd}, kTitleLit{0xffffc13f}, kMagnet{0xff7ff0aa};

/** O contorno de um ícone com o mouse em cima: 21 pixels, de cantos redondos, ou um círculo. */
inline void drawHalo(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, bool round = false) {
    const auto box = area.withSizeKeepingCentre(21, 21).reduced(0.78f);
    g.setColour(colour);
    if (round) g.drawEllipse(box, 1.55f);
    else g.drawRoundedRectangle(box, 4.6f, 1.55f);
}
/** O ▾ de uma lista aberta. */
inline void drawUnfolded(juce::Graphics& g, juce::Point<float> c, juce::Colour colour) {
    juce::Path p;
    p.addTriangle(c.x - 4, c.y - 1.8f, c.x + 4, c.y - 1.8f, c.x, c.y + 2.7f);
    g.setColour(colour);
    g.fillPath(p);
}
/** Um botão com o menu aberto. */
inline void drawOpen(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& icon, juce::Colour colour, float size) {
    drawHalo(g, area, colour);
    if (icon != "options") drawIcon(g, icon, area, colour, size);
    else drawUnfolded(g, area.getCentre(), colour);
}
/** O disco dos knobs das janelas: borda escura, luz em cima, lados um pouco mais escuros e um fio claro embaixo. */
inline void drawFace(juce::Graphics& g, juce::Point<float> c, float face, bool hot, float alpha) {
    const auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    const auto up = [&](juce::uint32 colour) { return juce::Colour(colour).brighter(hot ? 0.14f : 0.0f).withMultipliedAlpha(alpha); };
    g.setGradientFill({juce::Colour(0xff2a3439).withMultipliedAlpha(alpha), c.x, c.y - face, juce::Colour(0xff1b2126).withMultipliedAlpha(alpha), c.x, c.y + face, false});
    g.fillEllipse(disc(face + 1));
    juce::ColourGradient shade(up(0xff5d656c), c.x, c.y - face, up(0xff2a3238), c.x, c.y + face, false);
    shade.addColour(0.5, up(0xff3f474d));
    g.setGradientFill(shade);
    g.fillEllipse(disc(face));
    juce::ColourGradient sides(juce::Colours::transparentBlack, c.x, c.y, juce::Colours::black.withAlpha(0.13f * alpha), c.x + face, c.y, true);
    sides.addColour(0.3, juce::Colours::transparentBlack);
    sides.addColour(0.65, juce::Colours::black.withAlpha(0.05f * alpha));
    g.setGradientFill(sides);
    g.fillEllipse(disc(face));
    juce::ColourGradient rim(juce::Colours::white.withAlpha(0.19f * alpha), c.x, c.y - face, juce::Colours::white.withAlpha(0.075f * alpha), c.x, c.y + face, false);
    rim.addColour(0.45, juce::Colours::white.withAlpha(0.02f * alpha));
    rim.addColour(0.7, juce::Colours::white.withAlpha(0.03f * alpha));
    g.setGradientFill(rim);
    g.drawEllipse(disc(face - 0.9f), 1.6f);
}
/** Knob liso: dois aros finos, o disco com um pontinho e, entre os aros, o arco aceso até o valor. */
inline void drawDial(juce::Graphics& g, juce::Point<float> c, float d, float position, bool middle, juce::Colour colour, bool held, bool hot, float alpha) {
    const bool big = d > 35;
    const float outer = d * 0.5f, face = outer - (big ? 5.0f : 4.0f), angle = juce::MathConstants<float>::twoPi * position - juce::MathConstants<float>::pi;
    const auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    g.setColour(juce::Colours::black.withAlpha(0.035f * alpha));
    g.fillEllipse(disc(outer));
    juce::Path shadow, inside; // a sombra do disco, só dentro do aro
    shadow.addEllipse(disc(face + (big ? 0.6f : 0.8f)).translated(0, big ? 4.4f : 0.9f));
    inside.addEllipse(disc(outer));
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(inside);
        g.setColour(juce::Colours::black.withAlpha((big ? 0.3f : 0.28f) * alpha));
        g.fillPath(shadow);
    }
    g.setColour(juce::Colour(big ? 0xff262f35 : 0xff2a3339).withMultipliedAlpha(alpha));
    g.drawEllipse(disc(outer - 0.5f), 1);
    drawFace(g, c, face, hot || held, alpha);
    const float from = middle ? 0.0f : -juce::MathConstants<float>::pi;
    if (std::abs(angle - from) > 0.02f) {
        const float width = big ? 3.0f : held ? 3.4f : 2.1f, r = outer - (big ? 2.5f : held ? 2.4f : 2.0f);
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

/** Knob com riscos em volta e um traço no disco. Ângulos em graus, com 0 em cima; no valor de fábrica (`home`), o risco dele acende na cor do knob. */
inline void drawTurn(juce::Graphics& g, juce::Point<float> c, float face, float angle, const juce::Array<juce::var>& marks, const juce::var& home, juce::Colour colour, bool hot, float alpha) {
    const bool plain = marks.size() > 9, round = marks.size() > 11; // com muitos riscos não há anel; na volta inteira, os quatro cantos são mais longos
    const auto at = [&](float degrees, float r) {
        const float a = juce::degreesToRadians(degrees);
        return juce::Point<float>(c.x + std::sin(a) * r, c.y - std::cos(a) * r);
    };
    const auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    g.setColour(juce::Colours::black.withAlpha(0.08f * alpha));
    if (!plain) g.drawEllipse(disc(face + 4.5f), 3.6f);
    g.setColour(juce::Colours::black.withAlpha(0.28f * alpha)); // a sombra, embaixo
    g.fillEllipse(disc(face - 0.6f).translated(0, 5.4f));
    const auto line = [&](float degrees, float from, float to, float width, juce::Colour ink) {
        g.setColour(ink.withMultipliedAlpha(alpha));
        g.drawLine({at(degrees, from), at(degrees, to)}, width);
    };
    const bool lit = !home.isVoid() && std::abs(static_cast<float>(home) - angle) < 1;
    for (const auto& m : marks) {
        const auto way = static_cast<float>(m);
        const bool corner = round && std::abs(std::remainder(way, 90.0f)) < 0.1f;
        if (!lit || !home.equals(m)) line(way, face + (corner ? 1 : round ? 4 : 2), face + (corner ? 9 : plain ? 8 : 7), corner ? 2 : plain ? 1.6f : 2, juce::Colour(0xff272f35));
    }
    if (lit) line(angle, face + (round ? 1 : 2.5f), face + (round ? 9 : plain ? 8.5f : 11), 2, colour.withAlpha(0.78f));
    drawFace(g, c, face, hot, alpha);
    line(angle, face - 8, face - 2, 2, hot && colour == theme::lit ? juce::Colour(0xffff7e31) : colour);
}

/** A tampa do fader grande: a face de cima estreita até o vão do meio, onde fica o risco do valor. */
inline void drawCap(juce::Graphics& g, float x, float at) {
    const auto metal = [](int v) { return juce::Colour(static_cast<juce::uint8>(v - 4), static_cast<juce::uint8>(v - 1), static_cast<juce::uint8>(v + 8)); };
    const auto shade = [&](float top, float bottom, std::initializer_list<std::pair<float, int>> stops) { // alturas a partir do risco
        juce::ColourGradient fill(metal(stops.begin()->second), 0, at + top, metal((stops.end() - 1)->second), 0, at + bottom, false);
        for (const auto& [y, v] : stops) fill.addColour(juce::jlimit(0.0, 1.0, static_cast<double>((y - top) / (bottom - top))), metal(v));
        g.setGradientFill(fill);
    };
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillRoundedRectangle(x - 10, at - 17.5f, 20, 40.5f, 3.5f);
    g.fillRoundedRectangle(x - 10, at - 17.5f, 20, 36.5f, 3);
    shade(-17, 18, {{-17, 192}, {-14, 206}, {-10, 190}, {-8, 130}, {-6, 118}, {5, 105}, {10, 102}, {14, 138}, {17, 152}});
    g.fillRoundedRectangle(x - 9, at - 17, 18, 35, 2.5f);
    juce::Path top;
    top.startNewSubPath(x - 7.6f, at - 16.2f);
    top.lineTo(x + 7.6f, at - 16.2f);
    top.cubicTo(x + 7.8f, at - 11, x + 7.4f, at - 8, x + 6.2f, at - 5);
    top.lineTo(x - 6.2f, at - 5);
    top.cubicTo(x - 7.4f, at - 8, x - 7.8f, at - 11, x - 7.6f, at - 16.2f);
    top.closeSubPath();
    shade(-16, -5, {{-16, 160}, {-14, 164}, {-11, 187}, {-8, 212}, {-6.6f, 226}, {-5, 236}});
    g.fillPath(top);
    g.setColour(juce::Colours::white.withAlpha(0.25f)); // o canto que pega luz
    g.fillRect(x - 6.5f, at - 17, 13.0f, 1.0f);
    juce::Path edges;
    edges.startNewSubPath(x - 7.9f, at - 15);
    edges.cubicTo(x - 8, at - 11, x - 7.7f, at - 8, x - 6.6f, at - 5.4f);
    edges.startNewSubPath(x + 7.9f, at - 15);
    edges.cubicTo(x + 8, at - 11, x + 7.7f, at - 8, x + 6.6f, at - 5.4f);
    g.strokePath(edges, juce::PathStrokeType(1));
    const juce::Rectangle<float> dish(x - 6.6f, at - 5, 13.2f, 11);
    shade(-5, 6, {{-5, 198}, {-0.5f, 172}, {1, 118}, {2.2f, 156}, {5.5f, 137}});
    g.fillRect(dish);
    shade(6, 18, {{6, 76}, {7, 59}, {8.5f, 57}, {10, 77}, {17, 162}, {18, 165}});
    g.fillRoundedRectangle(x - 7, at + 6, 14, 11.6f, 1.2f);
    g.setColour(juce::Colour(0xff323336));
    g.fillRect(x - 8, at, 16.0f, 1.0f);
}

/** Fader grande de metal, com riscos dos dois lados. Tudo em pixels: `home` é o valor de fábrica e `zero`, de onde a barra acesa começa. */
inline void drawConsole(juce::Graphics& g, float x, float top, float bottom, float at, float home, float zero, int marks, bool half) {
    const float end = half ? bottom : bottom + 7;
    g.setColour(juce::Colour(0xff394148));
    const auto markAt = [&](int i) { return std::floor(top + (bottom - top) * static_cast<float>(i) / static_cast<float>(marks)); };
    for (int i = 0; i < marks; ++i) // entre um risco e outro, sem encostar neles
        for (const float side : {-14.7f, 4.0f}) g.fillRect(x + side, markAt(i) + 2, 10.7f, markAt(i + 1) - markAt(i) - 3);
    g.setColour(juce::Colour(0xff272f35));
    for (int i = 0; i <= marks; ++i) {
        const float y = markAt(i);
        const float reach = i == 0 || i == marks || (!half && i * 2 == marks) ? 20.0f : 15.0f;
        g.fillRect(x - reach, y, reach - 4, 1.0f);
        g.fillRect(x + 4, y, reach - 4, 1.0f);
    }
    g.fillRoundedRectangle(x - 2, top - 7, 4, end - top + 7, 2);
    g.setColour(juce::Colour(0xff323b41));
    g.fillRect(x - 1, top, 2.0f, end - top - 1);
    g.setColour(lit);
    if (std::abs(zero - at) > 1) g.fillRect(x - 1, juce::jmin(zero, at), 2.0f, std::abs(zero - at));
    if (!half) g.fillRect(x - 20, std::floor(home), 40.0f, 1.0f);
    drawCap(g, x, std::floor(at));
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

/** O botão de vidro preto dos faders deitados, com o brilho em cima e embaixo e um risco no meio. */
inline void drawGlassCap(juce::Graphics& g, float x, float y, juce::Colour colour, bool hot) {
    juce::Path shade; // a sombra desce em ponta
    shade.startNewSubPath(x - 8.5f, y + 1);
    shade.quadraticTo(x - 6, y + 13, x, y + 13);
    shade.quadraticTo(x + 6, y + 13, x + 8.5f, y + 1);
    g.setColour(juce::Colour(0xb0181e22));
    g.fillPath(shade);
    const auto disc = juce::Rectangle<float>(17, 17.4f).withCentre({x, y - 0.3f});
    g.setColour(juce::Colour(0xff1b2226));
    g.fillEllipse(disc);
    juce::ColourGradient glass(juce::Colour(hot ? 0xff6f787d : 0xff4c5458), 0, disc.getY() + 1, juce::Colour(0xff2b3337), 0, disc.getBottom() - 1, false);
    glass.addColour(0.16, juce::Colour(hot ? 0xff6f787d : 0xff5c6468));
    glass.addColour(0.3, juce::Colour(0xff434a4e));
    glass.addColour(0.6, juce::Colour(0xff272e32));
    glass.addColour(0.8, juce::Colour(0xff20272b));
    g.setGradientFill(glass);
    g.fillEllipse(disc.reduced(1.1f));
    juce::Graphics::ScopedSaveState keep(g);
    juce::Path inside;
    inside.addEllipse(disc.reduced(1.1f));
    g.reduceClipRegion(inside);
    const auto shine = [&](float from, float to, float strength) { // o brilho some para os lados
        juce::ColourGradient light(juce::Colours::white.withAlpha(0.0f), x - 6.5f, 0, juce::Colours::white.withAlpha(0.0f), x + 6.5f, 0, false);
        light.addColour(0.5, juce::Colours::white.withAlpha(strength));
        g.setGradientFill(light);
        g.fillRect(x - 6.5f, from, 13.0f, to - from);
    };
    shine(disc.getY(), y - 7, 0.4f);
    shine(y - 7, y - 5, 0.22f);
    shine(y - 5, y - 2, 0.1f);
    shine(y + 3, y + 5, 0.12f);
    shine(y + 5, disc.getBottom(), 0.28f);
    const float line = std::floor(x);
    g.setColour(colour.withMultipliedAlpha(0.65f));
    g.fillRect(line, y - 5, 1.0f, 10.0f);
    g.setColour(colour);
    g.fillRect(line, y - 4, 1.0f, 8.0f);
}

/** Fader deitado: trilho fino, risquinhos embaixo e o botão de vidro. */
inline void drawRound(juce::Graphics& g, juce::Rectangle<float> r, float position, bool middle, juce::Colour colour, int marks) {
    const float y = r.getY() + 9, left = r.getX() + 4, step = std::floor((r.getWidth() - 9) / static_cast<float>(marks - 1)), span = step * static_cast<float>(marks - 1);
    const float x = std::round(left + position * span) + 0.5f;
    const juce::Colour groove(0xff23292d);
    g.setColour(groove);
    g.fillRoundedRectangle(r.getX(), y - 2, r.getWidth(), 4, 2);
    g.setColour(juce::Colour(0xff2e3438));
    g.fillRect(left - 1, y - 1, span + 3, 2.0f);
    const float from = middle ? left + span / 2 + 0.5f : left - 1;
    if (std::abs(x - from) > 1) {
        g.setColour(colour);
        g.fillRect(juce::jmin(x, from), y - 1, std::abs(x - from), 2.0f);
    }
    for (int i = 0; i < marks; ++i) {
        const float at = left + step * static_cast<float>(i);
        const bool end = i == 0 || i == marks - 1;
        g.setColour(groove);
        g.fillRect(at, end ? y + 4 : y + 8, 1.0f, end ? 9.0f : 5.0f);
        if (i == marks - 1) continue;
        g.setColour(juce::Colour(0xff32383c));
        g.fillRect(at + 2, y + 8, step - 3, 5.0f);
    }
    drawGlassCap(g, x, y, colour, false);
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
    /** Tudo o que aparece na tela passa pelo tema escolhido. */
    std::unique_ptr<juce::LowLevelGraphicsContext> createGraphicsContext(const juce::Image& image, juce::Point<int> origin, const juce::RectangleList<int>& clip) override {
        if (skin::mood().plain()) return LookAndFeel_V4::createGraphicsContext(image, origin, clip);
        return std::make_unique<skin::Painter>(image, origin, clip, skin::mood());
    }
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
            {juce::ComboBox::textColourId, juce::Colour(0xffa6b0b5)},
            {juce::ComboBox::outlineColourId, line},
            {juce::PopupMenu::backgroundColourId, menu},
            {juce::PopupMenu::textColourId, menuText},
            {juce::PopupMenu::headerTextColourId, juce::Colour(0xffd2dde4)},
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

    // ---- botões ----
    /** Os botões da barra acendem ligados ou apertados; os que só abrem alguma coisa, já com o mouse em cima. */
    static KeyLight lightOf(const juce::Button& b, bool over, bool down) {
        const auto kind = b.getProperties()["key"].toString();
        if (kind == "blue") return over || down ? KeyLight::Blue : KeyLight::Off;
        if (kind == "red") return over || down ? KeyLight::Red : KeyLight::Off;
        return down || b.getToggleState() || b.getProperties().contains("open") || (over && kind == "hot") ? KeyLight::Orange : KeyLight::Off;
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto& props = b.getProperties();
        if (props.contains("led") || props.contains("tint")) return;
        const auto area = b.getLocalBounds().toFloat();
        if (props.contains("pill")) {
            const auto part = props["pill"].toString();
            if (part == "record") drawRecordKey(g, area, b.getToggleState(), down);
            else Pill::draw(g, part, b.getToggleState(), down, b.getButtonText());
            return;
        }
        if (props.contains("key")) {
            drawKey(g, area, lightOf(b, over, down));
            return;
        }
        if (props.contains("flat")) {
            if (props.contains("open") || (!(over || down) && !b.getToggleState())) return;
            g.setColour(b.getToggleState() ? b.findColour(juce::TextButton::buttonOnColourId) : juce::Colours::white.withAlpha(down ? 0.16f : 0.09f));
            g.fillRoundedRectangle(area, 3.0f);
            return;
        }
        if (props.contains("answer")) { // os botões redondos das perguntas; o mais claro é o do Enter
            const bool first = props["answer"].toString() == "first";
            const auto ring = [&](float in, juce::uint32 top, juce::uint32 foot) {
                g.setGradientFill({juce::Colour(top), 0, in, juce::Colour(foot), 0, area.getBottom() - in, false});
                g.fillRoundedRectangle(area.reduced(in), 12 - in);
            };
            ring(0, first ? 0xff252b2f : 0xff21272b, first ? 0xff252b2f : 0xff21272b);
            ring(1, down ? 0xff323b41 : first ? 0xff5c656b : 0xff3f4549, down ? 0xff2d363c : first ? 0xff40494f : 0xff2c3236);
            ring(2, down ? 0xff414a50 : first ? 0xff4a5359 : 0xff343a3e, first ? 0xff374046 : 0xff262c30);
            return;
        }
        const bool on = b.getToggleState();
        if (props.contains("dark")) {
            const bool light = props["dark"].toString() == "light"; // nas janelas claras: um pouco mais claro e com os cantos cortados
            g.setColour(juce::Colour(light ? 0xff1e282e : 0xff1c2226));
            if (light) g.fillRoundedRectangle(area, 1.5f);
            else g.fillRect(area);
            const auto in = area.reduced(1);
            const float up = down ? -0.25f : over ? 0.1f : 0.0f;
            const auto shade = [up](juce::uint32 c) { return up >= 0 ? juce::Colour(c).brighter(up) : juce::Colour(c).darker(-up); };
            g.setGradientFill({shade(light ? 0xff40464a : 0xff373c40), 0, in.getY(), shade(light ? 0xff2c3236 : 0xff252a2e), 0, in.getBottom(), false});
            g.fillRect(in);
            g.setGradientFill({shade(light ? 0xff33393d : 0xff2c3135), 0, in.getY() + 1, shade(light ? 0xff262c30 : 0xff21262a), 0, in.getBottom() - 1, false});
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
    juce::Font getTextButtonFont(juce::TextButton&, int height) override { return font(height < 18 ? 9.8f : 11.2f); }
    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool over, bool down) override {
        const auto& props = b.getProperties();
        if (props.contains("pill")) return;
        const float alpha = b.isEnabled() ? 1.0f : 0.35f;
        const auto area = b.getLocalBounds().toFloat();
        if (props.contains("answer")) {
            const auto face = font(11.2f);
            const auto name = b.getButtonText();
            const float wide = juce::GlyphArrangement::getStringWidth(face, name), x = area.getCentreX() - wide / 2;
            const int base = b.getHeight() / 2 + (down ? 5 : 4);
            g.setColour(juce::Colour(props["answer"].toString() == "first" ? 0xffcbd4da : 0xffb9bfc3).withMultipliedAlpha(alpha));
            drawWords(g, face, name, x, base);
            if (!props["letter"]) return;
            g.setColour(juce::Colour(props["answer"].toString() == "first" ? 0xffcbd4da : 0xffb9bfc3).withMultipliedAlpha(alpha * 0.75f));
            for (float dot = std::round(x); dot < x + juce::GlyphArrangement::getStringWidth(face, name.substring(0, 1)) - 0.5f; dot += 2) g.fillRect(dot, static_cast<float>(base + 2), 1.0f, 1.0f);
            return;
        }
        if (props.contains("key")) {
            const auto light = lightOf(b, over, down);
            const auto ink = keyInk(light).withMultipliedAlpha(alpha);
            const auto icon = props["icon"].toString();
            if (icon == "options" && light != KeyLight::Off) { // o ▸ vira ▾
                juce::Path p;
                p.addTriangle(area.getCentreX() - 3.4f, 12, area.getCentreX() + 3.4f, 12, area.getCentreX(), 15.9f);
                g.setColour(ink);
                g.fillPath(p);
            } else if (icon.isNotEmpty()) {
                if (!drawBarIcon(g, icon, {}, ink)) drawIcon(g, icon, area, ink, 20);
            } else {
                const auto word = i18n::tr(b.getButtonText()); // Shift, Ctrl, Alt: a palavra curta é um pouco mais larga
                const Line name(narrow(14).withHorizontalScale(1.03f + 0.065f * static_cast<float>(juce::jlimit(0, 2, 5 - word.length()))), word, Line::kLoose);
                g.setColour(ink);
                name.draw(g, area.getCentreX() - name.width() / 2, area.getCentreY() + 5.5f);
            }
            return;
        }
        if (props.contains("led")) {
            drawLed(g, area.getCentre(), b.getToggleState());
            return;
        }
        auto colour = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        if (props.contains("open")) { // o menu dele está aberto: contorno na cor do botão e a setinha para baixo
            const auto shade = props.contains("tint") ? juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(props["tint"]))) : lit;
            drawOpen(g, area, props["icon"].toString(), shade, props.contains("iconsize") ? static_cast<float>(props["iconsize"]) : 13.0f);
            return;
        }
        if (props.contains("tint")) { // ferramenta: a escolhida ganha a cor dela e um contorno
            const juce::Colour tint(static_cast<juce::uint32>(static_cast<juce::int64>(props["tint"])));
            const float size = props.contains("iconsize") ? static_cast<float>(props["iconsize"]) : 14.0f;
            if (props.contains("glow") && (over || down)) { // os da janela (▸ e os três da direita) acendem inteiros
                drawOpen(g, area, props["icon"].toString(), tint, size);
                return;
            }
            if (over || down) drawHalo(g, area, tint);
            colour = b.getToggleState() ? tint : props.contains("dim") ? juce::Colour(0xff646c71) : kIconInk;
            drawIcon(g, props["icon"].toString(), area, colour.withMultipliedAlpha(alpha), size);
            return;
        }
        if (props.contains("icon")) {
            const bool flat = props.contains("flat");
            if (flat && !b.getToggleState()) colour = over || down ? juce::Colours::white : kIconInk;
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
        g.setFont(getTextButtonFont(b, b.getHeight()));
        fitText(g, i18n::tr(b.getButtonText()), b.getLocalBounds().reduced(2, 0).translated(0, props.contains("dark") ? -1 : 0), juce::Justification::centred);
    }
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override {
        const float y = static_cast<float>(b.getHeight()) * 0.5f;
        drawLed(g, {8, y}, b.getToggleState(), juce::Colour(0xffff8a5e));
        g.setColour((over ? juce::Colours::white : text).withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.45f));
        g.setFont(font(11.2f));
        fitText(g, i18n::tr(b.getButtonText()), b.getLocalBounds().withTrimmedLeft(18), juce::Justification::centredLeft);
    }

    // ---- listas ----
    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override {
        const juce::Rectangle<float> r(0, 0, static_cast<float>(width), static_cast<float>(height));
        const bool light = box.getProperties().contains("light");
        const bool hot = box.isMouseOver(true) || box.isPopupActive();
        if (light) {
            g.setColour(juce::Colour(0xff7e8d94));
            g.fillRect(r);
            drawPaper(g, r.reduced(1), 0, hot);
        } else {
            g.setColour(juce::Colour(0xff252e33));
            g.fillRoundedRectangle(r, 1.6f);
            g.setGradientFill({juce::Colour(0xff41464a), 0, 1, juce::Colour(0xff32373b), 0, r.getBottom() - 1, false});
            g.fillRoundedRectangle(r.reduced(1), 1);
            g.setGradientFill({juce::Colour(0xff2b3034), 0, 2, juce::Colour(0xff202529), 0, r.getBottom() - 2, false});
            g.fillRect(r.reduced(2));
        }
        if (box.getProperties().contains("plain")) return;
        const float x = r.getRight() - (light ? 9 : 7), y = r.getCentreY();
        if (light) {
            drawSpinner(g, {r.getRight() - 5.5f, y}, hot, juce::Colour(hot ? 0xff7b888e : 0xffa2b0b6), 2.5f);
            return;
        }
        if (hot && box.isEnabled()) { // com o mouse em cima, a setinha vira para baixo
            drawUnfolded(g, {x, y}, juce::Colour(0xff9aa3a8));
            return;
        }
        juce::Path arrow;
        arrow.addTriangle(x - 2, y - 4, x - 2, y + 4, x + 2.5f, y);
        g.setColour(juce::Colour(0xff5b6266).withAlpha(box.isEnabled() ? 1.0f : 0.3f));
        g.fillPath(arrow);
    }
    juce::Font getComboBoxFont(juce::ComboBox& box) override {
        return box.getProperties().contains("light") ? thin(18.2f, Ink::Dark).withHorizontalScale(0.995f) : medium(11.2f);
    }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        const bool plain = box.getProperties().contains("plain"), light = box.getProperties().contains("light");
        label.setBounds(1, 1, box.getWidth() - (plain || light ? 2 : 16), box.getHeight() - 2);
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
    void preparePopupMenuWindow(juce::Component& window) override {
        placeMenu(window);
        samePainter(window);
        MenuKeys::get().watch(window);
    }
    /** As listas suspensas abrem escuras e sem visto: a escolhida fica acesa. */
    static bool isList(const juce::PopupMenu::Options& o) {
        const auto* target = o.getTargetComponent();
        return target != nullptr && (dynamic_cast<const juce::ComboBox*>(target) != nullptr || target->getProperties().contains("list"));
    }
    /** A lista de nomes prontos: escura e com o lugar dos vistos. */
    static bool isNames(const juce::PopupMenu::Options& o) { return isList(o) && o.getTargetComponent()->getProperties()["list"] == juce::var("names"); }
    juce::Font getPopupMenuFont() override { return menuFont(); }
    /** A letra dos atalhos: um pouco mais larga que a dos itens. */
    static juce::Font keysFont() { return menuFont().withHorizontalScale(0.97f); }
    void drawPopupMenuBackgroundWithOptions(juce::Graphics& g, int width, int height, const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        if (isNames(options)) {
            g.fillAll(juce::Colour(0xff20262a));
            g.setColour(juce::Colours::black);
            return g.drawRect(0, 0, width, height, 2);
        }
        g.fillAll(list ? juce::Colour(0xff1a1f23) : tinted(menu));
        g.setColour(list ? juce::Colour(0xff0d1216) : tinted(menuEdge));
        g.drawRect(0, 0, width, height, 2);
    }
    int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) override { return 2; }
    int getPopupMenuColumnSeparatorWidthWithOptions(const juce::PopupMenu::Options&) override { return 2; }
    void drawPopupMenuColumnSeparatorWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::PopupMenu::Options& options) override {
        g.setColour(isNames(options) ? juce::Colours::black : tinted(menuEdge));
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
        const auto wide = [](const juce::Font& face, const juce::String& s) { return juce::GlyphArrangement::getStringWidth(face, i18n::tr(s)); };
        const float w = cut > 0 ? wide(menuFont(), name.substring(0, cut)) + wide(keysFont(), name.substring(cut + 3)) + 22 : wide(menuFont(), name);
        width = juce::roundToInt(w) + (isList(options) && !isNames(options) ? 14 : 34);
    }
    void getIdealPopupMenuSectionHeaderSizeWithOptions(const juce::String& name, int, int& width, int& height,
                                                       const juce::PopupMenu::Options&) override {
        height = 16;
        width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(9.8f), i18n::tr(name))) + 8;
    }
    void drawPopupMenuSectionHeaderWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name,
                                               const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        g.setColour(list ? juce::Colour(0xff2b3034) : tinted(menuHeader));
        g.fillRect(area);
        g.setColour(list ? juce::Colour(0xff8f979c) : plus(tinted(menuHeader), 65));
        g.setFont(font(9.8f));
        theme::drawText(g, i18n::tr(name), area.withTrimmedLeft(3).withTrimmedBottom(1), juce::Justification::centredLeft, true);
    }
    void drawPopupMenuItemWithOptions(juce::Graphics& g, const juce::Rectangle<int>& whole, bool highlighted,
                                      const juce::PopupMenu::Item& item, const juce::PopupMenu::Options& options) override {
        const bool list = isList(options);
        const auto area = whole.reduced(2, 0); // sem a borda do menu
        if (item.isSeparator) {
            g.setColour(list ? juce::Colour(0xff2d3135) : tinted(menuHeader));
            g.fillRect(area.withSizeKeepingCentre(area.getWidth(), 1));
            return;
        }
        const bool hot = highlighted && item.isEnabled;
        if (isNames(options)) {
            g.setColour(juce::Colour(hot ? 0xffc5cace : 0xff20262a));
            g.fillRect(area);
            g.setColour(juce::Colour(hot ? 0xff20262a : 0xffc5cace));
            g.setFont(menuFont());
            return theme::drawText(g, i18n::tr(item.text), area.withTrimmedLeft(hot ? 17 : 16).translated(0, -1), juce::Justification::centredLeft, true);
        }
        if (hot) {
            g.setColour(list ? juce::Colour(0xff60707a) : tinted(menuHot));
            g.fillRect(area);
            menuHint() = {i18n::tr(item.text), item.shortcutKeyDescription, juce::Time::getMillisecondCounter()};
        }
        if (list) {
            if (!hot && item.isTicked) {
                g.setColour(menuHot.withAlpha(0.45f));
                g.fillRect(area);
            }
            g.setColour(hot || item.isTicked ? juce::Colours::white : juce::Colour(0xffa9b0b4).withMultipliedAlpha(item.isEnabled ? 1.0f : 0.4f));
            g.setFont(font(11.2f));
            theme::drawText(g, i18n::tr(item.text), area.withTrimmedLeft(hot ? 3 : 2), juce::Justification::centredLeft, true);
            if (item.subMenu != nullptr) drawIcon(g, "options", area.toFloat().removeFromRight(14), juce::Colour(0xffa9b0b4), 8);
            return;
        }
        const auto ink = hot ? juce::Colour(0xffe8f6fb) : menuText.withAlpha(item.isEnabled ? 1.0f : 0.45f);
        const float x = static_cast<float>(area.getX()), y = static_cast<float>(area.getCentreY());
        const bool radio = item.colour == radioItem || item.colour == aimItem, tick = item.colour == tickItem, strong = (item.colour == pickItem || item.colour == aimItem) && item.isTicked;
        if (radio) {
            g.setColour(ink.withMultipliedAlpha(0.15f));
            g.drawEllipse(x + 2.5f, y - 3.5f, 8, 8, 1.0f);
            g.setColour(ink);
            if (item.isTicked) g.fillEllipse(x + 4.3f, y - 1.7f, 4.4f, 4.4f);
        } else if (tick || (item.isTicked && !strong)) {
            juce::Path mark;
            mark.startNewSubPath(x + 3.5f, y - 1);
            mark.lineTo(x + 6.4f, y + 3.4f);
            mark.lineTo(x + 11.2f, y - 3.6f);
            g.setColour(ink.withMultipliedAlpha(item.isTicked ? 1.0f : 0.16f));
            g.strokePath(mark, juce::PathStrokeType(1.1f));
        }
        const auto row = area.withTrimmedLeft(hot ? 17 : 16).translated(0, -1); // o nome aceso anda um pouco
        if (item.image != nullptr) item.image->drawWithin(g, area.withWidth(16).reduced(1, 3).toFloat(), juce::RectanglePlacement::centred, item.isEnabled ? 1.0f : 0.4f);
        // cor de verdade (paleta de cores): um quadradinho antes do nome
        if (item.colour.getAlpha() > 0) {
            g.setColour(item.colour);
            g.fillRoundedRectangle(x + 1, y - 5, 10, 10, 2.0f);
        }
        g.setColour(strong && !hot && item.isEnabled ? juce::Colours::black : ink);
        g.setFont(menuFont());
        for (int pass = strong ? 2 : 1; --pass >= 0;) // o escolhido engrossa sem mudar de largura
            theme::drawText(g, i18n::tr(item.text), row.withTrimmedRight(6), juce::Justification::centredLeft, true);
        const auto face = g.getCurrentFont();
        drawMenuLetter(g, face, item.text, static_cast<float>(row.getX()), static_cast<float>(row.getCentreY()) + (face.getAscent() - face.getDescent()) / 2);
        if (item.subMenu != nullptr) {
            juce::Path chevron;
            const float right = static_cast<float>(area.getRight()) - 5.6f;
            chevron.startNewSubPath(right - 3, y - 3.7f);
            chevron.lineTo(right, y + 0.5f);
            chevron.lineTo(right - 3, y + 4.7f);
            g.strokePath(chevron, juce::PathStrokeType(0.9f));
        } else if (item.shortcutKeyDescription.isNotEmpty()) {
            g.setColour(ink.withMultipliedAlpha(hot ? 0.85f : 0.6f));
            g.setFont(keysFont());
            drawSlanted(g, i18n::tr(item.shortcutKeyDescription), row.withTrimmedRight(14).toFloat(), juce::Justification::centredRight);
        }
    }
    juce::Font getMenuBarFont(juce::MenuBarComponent&, int, const juce::String&) override { return narrow(16.8f).withHorizontalScale(0.87f); }
    int getMenuBarItemWidth(juce::MenuBarComponent& bar, int index, const juce::String& name) override {
        const auto shown = i18n::tr(name);
        for (const auto& [text, wide] : std::initializer_list<std::pair<const char*, int>>{{"FILE", 27}, {"EDIT", 27}, {"ADD", 27}, {"PATTERNS", 56}, {"VIEW", 32}, {"OPTIONS", 50}, {"TOOLS", 39}, {"HELP", 30}})
            if (shown == text) return wide; // as larguras da barra original
        return juce::roundToInt(juce::GlyphArrangement::getStringWidth(getMenuBarFont(bar, index, name), shown)) + 6;
    }
    void drawMenuBarBackground(juce::Graphics&, int, int, bool, juce::MenuBarComponent&) override {}
    void drawMenuBarItem(juce::Graphics& g, int width, int height, int index, const juce::String& name, bool, bool open,
                         bool, juce::MenuBarComponent& bar) override {
        if (open) {
            g.setColour(juce::Colour(0xff3a4e4f));
            g.fillRect(0, 0, width, height);
        }
        g.setColour(juce::Colour(0xffeeffff));
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText(getMenuBarFont(bar, index, name), i18n::tr(name), 3.5f, std::floor(static_cast<float>(height) / 2 + 6));
        glyphs.draw(g);
    }

    // ---- knobs e faders ----
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float, float,
                          juce::Slider& slider) override {
        const auto& props = slider.getProperties();
        const float d = props.contains("size") ? static_cast<float>(props["size"]) : static_cast<float>(juce::jmin(width, height, 40));
        const juce::Point<float> c(static_cast<float>(x) + static_cast<float>(width) * 0.5f, static_cast<float>(y) + static_cast<float>(height) * 0.5f);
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
            const float alpha = slider.isEnabled() && !props.contains("faded") ? 1.0f : 0.35f;
            drawDial(g, c, d, position, props.contains("middle"), colourOf("dial"), held, slider.isMouseOver(), alpha);
            if (props.contains("tick")) { // o risco do meio, em cima: aceso quando o knob está nele
                g.setColour(std::abs(position - 0.5f) < 0.002f ? colourOf("dial").withMultipliedAlpha(0.75f * alpha) : juce::Colour(0xff2d363c).withMultipliedAlpha(alpha));
                g.fillRect(c.x - 1, std::round(c.y - d * 0.5f) - 5.3f, 2.0f, 3.3f);
            }
            return;
        }
        if (props.contains("turn")) {
            const float low = static_cast<float>(props["low"]), way = low + (1 - low) * position;
            drawTurn(g, c, d * 0.5f, props.contains("round") ? 360 * way - 180 : 310 * way - 155, *props["marks"].getArray(), props["home"], colourOf("turn"), slider.isMouseOverOrDragging(),
                     slider.isEnabled() ? 1.0f : 0.4f);
            return;
        }
        if (props.contains("metal")) {
            drawMetal(g, c, static_cast<float>(juce::jmin(width, height)), position, colourOf("metal"));
            return;
        }
        if (d < 18) {
            const bool grows = slider.isMouseOverOrDragging() && slider.isEnabled(); // com o mouse em cima ele cresce
            drawKnob(g, c, juce::jmin(d, 14.0f) + (grows ? 2.0f : 0.0f), position);
            return;
        }
        const bool bipolar = slider.getMinimum() < 0 && slider.getMaximum() > 0 && std::abs(slider.getMinimum() + slider.getMaximum()) < 1e-6;
        const auto& tint = slider.getProperties()["tint"];
        drawRingKnob(g, c, d, position, bipolar, tint.isVoid() ? accent : juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(tint))));
    }
    int getSliderThumbRadius(juce::Slider& s) override { return s.getProperties().contains("console") ? 22 : s.isVertical() ? 12 : LookAndFeel_V4::getSliderThumbRadius(s); }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float position, float low, float high,
                          juce::Slider::SliderStyle style, juce::Slider& s) override {
        if (s.getProperties().contains("tempo")) { // caixa clara, com as setinhas à direita
            const auto r = s.getLocalBounds().toFloat().withTrimmedLeft(1);
            g.setColour(juce::Colour(0xff7d8c93));
            g.fillRoundedRectangle(r, 3.4f);
            const bool hot = s.isMouseOverOrDragging(true);
            drawPaper(g, r.reduced(1), 2.4f, hot);
            drawSpinner(g, {r.getRight() - 4.5f, r.getCentreY()}, hot, juce::Colour(hot ? 0xff7b888e : 0xffa2b0b6), 1.5f);
            return;
        }
        if (s.getProperties().contains("round")) {
            const auto at = static_cast<float>(s.valueToProportionOfLength(s.getValue()));
            drawRound(g, s.getLocalBounds().toFloat(), at, s.getProperties().contains("middle"), juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(s.getProperties()["round"]))),
                      static_cast<int>(s.getProperties().getWithDefault("marks", 9)));
            return;
        }
        if (s.getProperties().contains("console")) {
            const auto where = [&](double value) { return static_cast<float>(s.getPositionOfValue(value)); };
            drawConsole(g, static_cast<float>(x) + static_cast<float>(width) * 0.5f, where(s.getMaximum()), where(s.getMinimum()), position, where(s.getProperties()["console"]), where(0),
                        static_cast<int>(s.getProperties()["marks"]), s.getProperties().contains("half"));
            return;
        }
        if (style == juce::Slider::LinearBar) {
            const auto all = s.getLocalBounds().toFloat();
            drawBox(g, all, field);
            g.setColour(s.findColour(juce::Slider::trackColourId));
            g.fillRoundedRectangle(all.withWidth(juce::jmax(0.0f, position - all.getX())).reduced(1.0f), 2.0f);
            return;
        }
        if (style == juce::Slider::LinearHorizontal && s.getProperties().contains("above")) {
            if (!s.isEnabled()) g.beginTransparencyLayer(0.4f);
            drawMarksAbove(g, static_cast<float>(x), static_cast<float>(x + width), static_cast<float>(y) + 17.5f, position, static_cast<int>(s.getProperties()["above"]), s.isMouseOverOrDragging());
            if (!s.isEnabled()) g.endTransparencyLayer();
            return;
        }
        if (style == juce::Slider::LinearHorizontal && s.getProperties().contains("glass")) {
            const auto l = static_cast<float>(x), r = static_cast<float>(x + width);
            return drawGlassSlider(g, l, r, static_cast<float>(y), position, static_cast<int>(s.getProperties()["glass"]), s.isMouseOverOrDragging(), s.getProperties().contains("middle"));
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
    /** O das configurações: trilho com uma linha vermelha, marcas embaixo e um botão de vidro preto. `marks` negativo: parte do meio. */
    static void drawGlassSlider(juce::Graphics& g, float left, float right, float top, float position, int marks, bool hot, bool fromMiddle = false) {
        const float cy = top + 15.5f, centre = (left + right) / 2;
        const bool middle = marks < 0;
        marks = std::abs(marks);
        g.setColour(juce::Colour(0xff272f34));
        g.fillRoundedRectangle(left - 4.5f, cy - 2, right - left + 9, 4, 2);
        g.setColour(juce::Colour(0xff363f45));
        g.fillRect(left - 1, cy - 1, right - left + 2, 2.0f);
        if (!middle) {
            g.setColour(juce::Colour(0xfffb0000));
            if (fromMiddle) g.fillRect(juce::jmin(centre, position), cy - 1, std::abs(position - centre), 2.0f);
            else g.fillRect(left - 0.5f, cy - 1, juce::jmax(0.0f, position - left), 2.0f);
        }
        if (marks == 0) { // só o meio
            g.setColour(juce::Colour(0xff262e33));
            g.fillRect(std::floor(centre), cy + 14, 1.0f, 2.0f);
        } else {
            g.setColour(juce::Colour(0x18101820));
            g.fillRect(left + 1, cy + 8, right - left - 2, 5.0f);
        }
        for (int i = 0; i <= marks && marks > 0; ++i) {
            const bool tall = i == 0 || i == marks || (middle && i % 2 == 0);
            const float x = std::floor(left + (right - left) * static_cast<float>(i) / static_cast<float>(marks));
            g.setColour(juce::Colour(0xff262e33));
            g.fillRect(x, tall ? cy + 4 : cy + 8.5f, 1.0f, tall ? 9.0f : 4.5f);
            if (!middle || i == 0 || i == marks || i % 2 != 0) continue;
            g.setColour(juce::Colour(2 * i == marks ? 0xfffb0000 : 0xff262e33));
            g.fillRect(x, cy + 14, 1.0f, 2.0f);
        }
        drawGlassCap(g, std::floor(position) + 0.5f, cy, juce::Colour(0xfffb0000), hot);
    }
    /** O da janela de exportar: as marcas em cima do trilho, a primeira e a última mais compridas. */
    static void drawMarksAbove(juce::Graphics& g, float left, float right, float cy, float position, int marks, bool hot) {
        g.setColour(juce::Colour(0xff272f34));
        g.fillRoundedRectangle(left - 4.5f, cy - 2, right - left + 9, 4, 2);
        g.setColour(juce::Colour(0xff363f45));
        g.fillRect(left - 1, cy - 1, right - left + 2, 2.0f);
        g.setColour(juce::Colour(0xfffb0000));
        g.fillRect(left - 1.5f, cy - 1, juce::jmax(0.0f, position - left), 2.0f);
        g.setColour(juce::Colour(0xff262e33));
        for (int i = 0; i <= marks; ++i)
            g.fillRect(std::floor(left + (right - left) * static_cast<float>(i) / static_cast<float>(marks)), cy - 17, 1.0f, i == 0 || i == marks ? 12.5f : 6.5f);
        drawGlassCap(g, std::floor(position) + 0.5f, cy, juce::Colour(0xfffb0000), hot);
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

    /** O texto de uma caixa que muda de cara com o mouse em cima: avisa a caixa, porque ele a cobre quase toda. */
    struct BoxText final : juce::Label {
        void mouseEnter(const juce::MouseEvent& e) override {
            juce::Label::mouseEnter(e);
            if (auto* box = getParentComponent()) box->repaint();
        }
        void mouseExit(const juce::MouseEvent& e) override {
            juce::Label::mouseExit(e);
            if (auto* box = getParentComponent()) box->repaint();
        }
    };
    juce::Label* createComboBoxTextBox(juce::ComboBox& box) override {
        box.setRepaintsOnMouseActivity(true);
        return new BoxText();
    }
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        if (s.getProperties().contains("tempo")) { // número escuro numa caixa clara
            auto* label = new BoxText();
            label->setJustificationType(juce::Justification::centred);
            label->setKeyboardType(juce::TextInputTarget::decimalKeyboard);
            const juce::Colour ink(0xff1d272c);
            label->setFont(thin(18.2f, Ink::Dark));
            label->setColour(juce::Label::textColourId, ink);
            label->setColour(juce::Label::textWhenEditingColourId, ink);
            label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
            label->setColour(juce::Label::outlineWhenEditingColourId, accent);
            label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            label->setColour(juce::Label::backgroundWhenEditingColourId, juce::Colour(0xffe4ecf0));
            return label;
        }
        auto* label = LookAndFeel_V4::createSliderTextBox(s);
        label->setFont(font(9.8f));
        return label;
    }
    juce::Font getLabelFont(juce::Label& label) override { return label.getFont(); }
    void drawLabel(juce::Graphics& g, juce::Label& label) override {
        const juce::Colour ink(0xff10191e);
        const auto* parent = label.getParentComponent();
        const bool tempo = dynamic_cast<const juce::Slider*>(parent) != nullptr && parent->getProperties().contains("tempo"),
                   list = dynamic_cast<const juce::ComboBox*>(parent) != nullptr && !parent->getProperties().contains("plain"), name = list && parent->getProperties().contains("light");
        if (label.isBeingEdited() || (!tempo && !list)) {
            const auto inside = getLabelBorderSize(label).subtractedFrom(label.getLocalBounds());
            const float alpha = label.isEnabled() ? 1.0f : 0.5f;
            if (label.isBeingEdited() || static_cast<float>(inside.getHeight()) > label.getFont().getHeight() * 1.9f) {
                LookAndFeel_V4::drawLabel(g, label);
                return;
            }
            g.fillAll(label.findColour(juce::Label::backgroundColourId));
            g.setColour(label.findColour(juce::Label::textColourId).withMultipliedAlpha(alpha));
            g.setFont(label.getFont());
            fitText(g, label.getText(), inside, label.getJustificationType());
            g.setColour(label.findColour(juce::Label::outlineColourId).withMultipliedAlpha(alpha));
            g.drawRect(label.getLocalBounds());
            return;
        }
        const float middle = static_cast<float>(parent->getHeight()) * 0.5f - static_cast<float>(label.getY()), right = static_cast<float>(parent->getWidth() - label.getX()) - 9.5f;
        if (list && !name) {
            g.setColour(label.findColour(juce::Label::textColourId).withMultipliedAlpha(parent->isEnabled() ? 1.0f : 0.4f));
            Lines::start(medium(11.2f), label.getText(), static_cast<float>(label.getWidth()) - 4).draw(g, 2.9f, std::floor(middle + 4));
            return;
        }
        g.setColour(ink);
        if (name) {
            const auto line = Lines::get(getComboBoxFont(*const_cast<juce::ComboBox*>(static_cast<const juce::ComboBox*>(parent))), label.getText(), 0, right - 3);
            line.draw(g, right - line.width() - 0.5f, middle + 5.5f);
            return;
        }
        // 130.000: a parte inteira grande, os milésimos pequenos, apoiados na mesma linha
        const auto text = label.getText();
        float x = right + 0.5f;
        for (const auto& [face, words] : {std::pair<juce::Font, juce::String>{thin(12.6f, Ink::Dark).withHorizontalScale(1.067f), text.fromFirstOccurrenceOf(".", true, false)}, {thin(18.2f, Ink::Dark).withHorizontalScale(1.067f), text.upToFirstOccurrenceOf(".", false, false)}}) {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(face, words, 0, middle + 6.5f);
            x -= juce::GlyphArrangement::getStringWidth(face, words);
            glyphs.draw(g, juce::AffineTransform::translation(x, 0));
        }
    }

    // ---- caixas de diálogo ----
    juce::Font getAlertWindowTitleFont() override { return titles(); }
    juce::Font getAlertWindowMessageFont() override { return font(12.6f); }
    juce::Font getAlertWindowFont() override { return font(11.2f); }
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
