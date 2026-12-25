// O desenho das peças da barra de cima: botões, transporte, caixas claras e os ícones deles, tudo encaixado nos pixels.
#pragma once
#include "Theme.hpp"
#include <map>
#include <vector>

namespace theme {

/** Os ícones dos botões da barra. As medidas são os pixels do botão de 30 × 33, a partir do canto de cima. */
struct BarIcon {
    struct Layer {
        float alpha;       // 1 = a tinta inteira
        const char* shape; // caminho no formato SVG
        float line = 0;    // acima de 0, o caminho é um traço com essa espessura
    };
    static const std::vector<Layer>& layers(const juce::String& name) {
        static const std::map<juce::String, std::vector<Layer>> all = {
            {"browser", {{1, "M6 4h4.3l1.3 2H15v6H6z M7 5v6h7V7h-3l-1.3-2z M10 14h1v3h3v1h-3v7h4v1h-5z"},
                         {1, "M17 14.2h1l.5 2h1.7l.9-1h1l1.1 1.4 2.8.9-2.8.9-1.1 1.4h-1l-.9-1h-1.7l-.5 2h-1z M17 22.2h1l.5 2h1.7l.9-1h1l1.1 1.4 2.8.9-2.8.9-1.1 1.4h-1l-.9-1h-1.7l-.5 2h-1z"}}},
            {"rack", {{1, "M7 7h11v5H7z M8 8v3h9V8z M7 14h11v5H7z M8 15v3h9v-3z M7 21h11v5H7z M8 22v3h9v-3z M20 7h3v5h-3z M21 8v3h1V8z M20 14h3v5h-3z M21 15v3h1v-3z M20 21h3v5h-3z M21 22v3h1v-3z"}}},
            {"piano", {{1, "M5 8h8.5v17H5v-3h4.2v-4H5v-3h4.2v-4H5z M5 12h1.4v1H5z M5 19h1.4v1H5z M21 11h4v3h-4z M18 15h4v3h-4z M15 19h4v3h-4z"}}},
            {"playlist", {{1, "M12 5h6v1.3L15.7 9h-1.4L12 6.3z M6 12h18v3H6z M6 25h18v1H6z M8 21h4v2H8z M13 19h4v2h-4z M18 17h4v2h-4z"}, {0.78f, "M6 15h1v10H6z M23 15h1v10h-1z"}}},
            {"mixer", {{1, "M11.1 5h.9v7h-1.5z M18 5h.9l.6 7H18z M10.5 21H12v7h-.9z M18 21h1.5l-.6 7H18z"},
                       {0.92f, "M8 13h6v7H8z M9 14v2h1v1H9v2h4v-2h-1v-1h1v-2z M16 13h6v7h-6z M17 14v2h1v1h-1v2h4v-2h-1v-1h1v-2z"}}},
            {"follow", {{1, "M8.5 14h8V9.8l6.2 6.7-6.2 6.7V19h-8z"}}},
            {"microphone", {{1, "M11.5 8.5C11.5 6.2 13 5 15 5s3.5 1.2 3.5 3.5v7c0 2.3-1.5 3.5-3.5 3.5s-3.5-1.2-3.5-3.5z M12.2 8v1h1.7V8z M16.1 8v1h1.7V8z M12.2 10v1h1.7v-1z M16.1 10v1h1.7v-1z M12.2 12v1h1.7v-1z M16.1 12v1h1.7v-1z M12.2 14v1h1.7v-1z M16.1 14v1h1.7v-1z"},
                            {0.95f, "M9 13h1v7.2c0 1.1.6 1.6 2 1.6h6c1.4 0 2-.5 2-1.6V13h1v8c0 1.9-1.1 2.8-3 2.8h-2v2.4h1.4c.4.4.6 1 .6 1.8h-6c0-.8.2-1.4.6-1.8H14v-2.4h-2c-1.9 0-3-.9-3-2.8z"}}},
            {"keyboard", {{1, "M3.5 10h13v12h-13z M4.5 11v10h10V11z M5.5 12h2v2h-2z M8.5 12h2v2h-2z M11.5 12h2v2h-2z M5.5 15h2v2h-2z M8.5 15h2v2h-2z M11.5 15h2v2h-2z M5.5 18h2v2h-2z M8.5 18h5v2h-5z"},
                          {1, "M16.5 18h3v-8h2v8h3v-8h2v12h-10z"}, {0.35f, "M16.5 10h1.2v1h-1.2z M21.5 10h1.2v1h-1.2z"}}},
            {"precount", {{1, "M5.6 10.5h4.7 M10.9 11.3l-.9 3.6 M5.4 15.5h4 M9.8 16.2l-.9 3.7 M4 20.5h4.6", 1.35f}, {1, "M11.1 20h1.9v1.2h-1.9z M19 20h1.8v1.2H19z M24.2 20.1h1v1h-1z"},
                          {0.95f, "M15.3 12.5h3.7 M19.7 13.2l-.7 2.7 M14.8 16.5h3.5 M14.2 17.2l-.7 2.7 M14 20.5h3.5", 1.25f}, {0.7f, "M23.5 14.2l-.6 2.6 M22.8 17.6l-.5 2.4", 1.2f}}},
            {"looprecord", {{0.95f, "M5 12h1.7v7H9v-7h1.6v7h2v-7h1.8v9H5z"}, {0.95f, "M16.5 19.1A4.9 4.9 0 0 1 20.4 11.6 M25.1 13.9A4.9 4.9 0 0 1 21.2 21.4", 1.7f},
                            {1, "M20.4 8.9l4.6 2.9-4.6 2.9z M21.2 24.1l-4.6-2.9 4.6-2.9z"}}},
            {"metronome", {{0.62f, "M14 9h2v2h-2z M14 17h2v2h-2z"}, {0.5f, "M14 19h2v2h-2z"}, {0.37f, "M14 21h2v2h-2z"}, {0.25f, "M14 23h2v1h-2z"},
                           {0.7f, "M12.2 12h5.6l-.9 4h-3.8z"}, {0.95f, "M11.7 11h6.6l-1.2 5.2c-.1.5-.5.8-1 .8h-2.2c-.5 0-.9-.3-1-.8z M13 12l.8 4h2.4l.8-4z"},
                           {0.95f, "M11 13.7C8.3 14.7 5.5 17 3.8 21.8H4.1C5.4 19.2 7.6 17.2 11 16.1z M19 13.7c2.7 1 5.5 3.3 7.2 8.1h-.3C24.6 19.2 22.4 17.2 19 16.1z"}}},
            {"magnet", {{1, "M0 6C0 2.4 2.6 0 6 0s6 2.4 6 6v2H8V6.4C8 5 7.2 4.2 6 4.2S4 5 4 6.4V8H0z"}, {0.6f, "M0 8h4v5H0z M1 8.6V12h2V8.6z M8 8h4v5H8z M9 8.6V12h2V8.6z"}}},
            {"options", {{1, "M7 9.2v8.6l4.6-4.3z"}}},
            {"plus", {{1, "M5 13h7v1H5z M7.8 10h1.4v3H7.8z M7.8 14h1.4v3H7.8z"}}},
            {"windowmin", {{1, "M6 12h7v2H6z"}}},
            {"maximise", {{1, "M5 6h9v7H5z M6 8v4h7V8z"}}},
            {"close", {{1, "M5 5.8L5.8 5 8.5 7.6h2L13.2 5l.8.8-2.6 2.7v2l2.6 2.7-.8.8-2.7-2.6h-2L5.8 14l-.8-.8 2.6-2.7v-2z"}}},
            {"command", {{1, "M18.6 20.2L23 24.6", 2.2f}, {1, "M8.4 16.4a5.6 5.6 0 1 0 11.2 0a5.6 5.6 0 1 0 -11.2 0", 1.5f}, {1, "M22 5.6l.8 2.1 2.1.8-2.1.8-.8 2.1-.8-2.1-2.1-.8 2.1-.8z M25 11.4l.5 1.3 1.3.5-1.3.5-.5 1.3-.5-1.3-1.3-.5 1.3-.5z"}}},
        };
        static const std::vector<Layer> none;
        const auto found = all.find(name);
        return found == all.end() ? none : found->second;
    }
};
/** Desenha um ícone da barra com o canto do botão em `corner`. Devolve false se ela não tem esse ícone. */
inline bool drawBarIcon(juce::Graphics& g, const juce::String& name, juce::Point<float> corner, juce::Colour ink) {
    static std::map<juce::String, std::vector<std::pair<float, juce::Path>>> ready;
    auto& paths = ready[name];
    if (paths.empty())
        for (const auto& layer : BarIcon::layers(name)) {
            auto path = juce::Drawable::parseSVGPath(layer.shape);
            if (layer.line > 0) {
                juce::Path stroked;
                juce::PathStrokeType(layer.line).createStrokedPath(stroked, path);
                path = stroked;
            } else {
                path.setUsingNonZeroWinding(false);
            }
            paths.push_back({layer.alpha, path});
        }
    for (const auto& [alpha, path] : paths) {
        g.setColour(ink.withMultipliedAlpha(alpha));
        g.fillPath(path, juce::AffineTransform::translation(corner));
    }
    return !paths.empty();
}

/** Uma luz oval: a cor muda do meio para a borda de `area` (distância 1 = a borda dela). */
inline void fillGlow(juce::Graphics& g, const juce::Path& shape, juce::Rectangle<float> area, std::initializer_list<std::pair<float, juce::uint32>> stops) {
    const float reach = (stops.end() - 1)->first;
    juce::ColourGradient light(juce::Colour(stops.begin()->second), 0, 0, juce::Colour((stops.end() - 1)->second), reach, 0, true);
    for (const auto& [at, colour] : stops)
        if (at > 0 && at < reach) light.addColour(at / reach, juce::Colour(colour));
    juce::FillType fill(light);
    fill.transform = juce::AffineTransform::scale(area.getWidth() * 0.5f, area.getHeight() * 0.5f).translated(area.getCentreX(), area.getCentreY());
    g.setFillType(fill);
    g.fillPath(shape);
}

/** Como um botão da barra está: apagado, ou aceso em laranja, azul (minimizar e maximizar) ou vermelho (fechar). */
enum class KeyLight { Off, Orange, Blue, Red };
inline juce::Colour keyInk(KeyLight light) {
    return juce::Colour(light == KeyLight::Orange ? 0xffb03a00 : light == KeyLight::Blue ? 0xff0062aa : light == KeyLight::Red ? 0xffb42200 : 0xffdae2e6);
}
/** O botão: contorno de um pixel, um aro fino por dentro e a luz que vem do meio. */
inline void drawKey(juce::Graphics& g, juce::Rectangle<float> r, KeyLight light = KeyLight::Off) {
    juce::Path all, in, rim;
    all.addRoundedRectangle(r, 1.6f);
    in.addRoundedRectangle(r.reduced(1), 1.6f);
    rim.addRoundedRectangle(r.reduced(1.5f), 1.6f);
    g.setColour(juce::Colour(light == KeyLight::Orange ? 0xffbe5507 : light == KeyLight::Blue ? 0xff117dbd : light == KeyLight::Red ? 0xffc44525 : 0xff2a3338));
    g.fillPath(all);
    switch (light) {
    case KeyLight::Off: fillGlow(g, in, r, {{0, 0xff596267}, {2.28f, 0xff262f34}}); break;
    case KeyLight::Orange: fillGlow(g, in, r, {{0, 0xffffffbb}, {0.17f, 0xfffffeb1}, {0.77f, 0xffffca7c}, {1.1f, 0xffff9e51}, {1.3f, 0xffff8c40}}); break;
    case KeyLight::Blue: fillGlow(g, in, r, {{0, 0xffbaffff}, {0.42f, 0xff99ffff}, {0.63f, 0xff85f1ff}, {0.89f, 0xff67d2ff}, {1.2f, 0xff45b1f1}}); break;
    case KeyLight::Red: fillGlow(g, in, r, {{0, 0xffffecc8}, {0.32f, 0xffffdcbc}, {0.63f, 0xffffbe9f}, {0.89f, 0xffff9f7f}, {1.2f, 0xfff0785a}}); break;
    }
    g.setColour(light == KeyLight::Orange ? juce::Colour(0x4dff7a1a) : light == KeyLight::Blue ? juce::Colour(0x401f8fff) : light == KeyLight::Red ? juce::Colour(0x40ff4a20) : juce::Colours::black.withAlpha(0.19f));
    g.strokePath(rim, juce::PathStrokeType(1));
}

/** O transporte é uma pílula só, de 99 × 33 (mais a sombra): PAT e SONG um em cima do outro, Tocar no meio e Parar na ponta. */
struct Pill {
    static constexpr float kWide = 99, kHigh = 33;
    /** Onde cada pedaço começa dentro dela. */
    static juce::Point<float> corner(const juce::String& part) { return part == "song" ? juce::Point<float>(0, 16) : part == "play" ? juce::Point<float>(33, 0) : part == "stop" ? juce::Point<float>(65, 0) : juce::Point<float>(); }
    /** Cada botão desenha a pílula inteira, deslocada, e o recorte dele deixa só o pedaço certo. */
    static void draw(juce::Graphics& g, const juce::String& part, bool on, bool down, const juce::String& label) {
        const auto o = -corner(part);
        const auto at = [o](float x, float y, float w, float h) { return juce::Rectangle<float>(x, y, w, h) + o; };
        const auto rounded = [](juce::Rectangle<float> r, float radius, bool left, bool right) {
            juce::Path p;
            p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, left, right, left, right);
            return p;
        };
        const auto fade = [&g](juce::uint32 top, juce::uint32 bottom, juce::Rectangle<float> r) { g.setGradientFill({juce::Colour(top), 0, r.getY(), juce::Colour(bottom), 0, r.getBottom(), false}); };
        const auto all = at(0, 0, kWide, kHigh);
        const bool first = part == "pat" || part == "song", last = part == "stop", pressed = !first && (down || (part == "play" && on));
        if (!pressed) { // a sombra, um pixel abaixo
            g.setColour(juce::Colour(0xff172025).withAlpha(0.36f));
            g.fillPath(rounded(all.translated(0, 1), 14, true, true));
        }
        fade(0xff2a3237, 0xff172025, all);
        g.fillPath(rounded(all, 14, true, true));
        fade(0xff30393e, 0xff172025, all); // as emendas entre os segmentos
        g.fillRect(at(34, 0, 1, kHigh)), g.fillRect(at(63, 0, 2, kHigh));
        // os três segmentos, com uma linha clara em cima que some para baixo
        const auto box = first ? at(1, 1, 32, 31) : last ? at(66, 1, 32, 31) : at(35, 1, 29, 31);
        const auto shape = rounded(box, 13, first, last);
        if (pressed) { // afundado: um traço escuro em volta e a sombra por dentro
            const auto well = box.expanded(1);
            fade(0xff192227, 0xff141d22, well);
            g.fillPath(rounded(well, 14, false, last));
            fade(0xff293136, 0xff21292e, box);
            g.fillPath(shape);
            fade(0xff31393e, 0xff283035, box);
            g.fillPath(rounded(box.reduced(1), 12, false, last));
            fade(0xff363e43, 0xff293136, box);
            g.fillPath(rounded(box.reduced(2), 11, false, last));
        } else {
            fade(0xff40484d, 0xff2b3338, box);
            g.fillPath(shape);
            juce::ColourGradient edge(juce::Colours::white.withAlpha(0.075f), 0, box.getY(), juce::Colours::black.withAlpha(0.13f), 0, box.getBottom(), false);
            edge.addColour(0.45, juce::Colours::transparentBlack);
            g.setGradientFill(edge);
            g.strokePath(rounded(box.reduced(0.5f), 12.5f, first, last), juce::PathStrokeType(1));
        }
        if (first) drawModes(g, at, part, on, label);
        else if (last) {
            g.setColour(juce::Colour(0xffc3c9cd));
            g.fillRect(at(77.2f, down ? 14 : 13, 7.1f, 7));
        } else if (on) {
            g.setColour(juce::Colour(0xffbaf45a));
            g.fillRect(at(46, 14, 2.5f, 7));
            g.fillRect(at(50.5f, 14, 2.5f, 7));
        } else {
            juce::Path p;
            const auto c = at(46.3f, down ? 12.0f : 11.0f, 8.6f, 10.4f);
            p.addTriangle(c.getTopLeft(), c.getBottomLeft(), {c.getRight(), c.getCentreY()});
            g.setColour(juce::Colour(0xffc3c9cd));
            g.fillPath(p);
        }
    }
    template <typename At>
    static void drawModes(juce::Graphics& g, const At& at, const juce::String& part, bool on, const juce::String& label) {
        const bool pat = part == "pat";
        g.setColour(juce::Colour(0xff323a3f)); // a divisa entre os dois
        g.fillRect(at(2, 15, 31, 1));
        g.setColour(juce::Colours::white.withAlpha(0.025f));
        g.fillRect(at(2, 16, 31, 1));
        if (on) {
            const auto r = pat ? at(2, 2, 31, 13) : at(2, 17, 30, 15);
            juce::Path shape;
            shape.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 11.5f, 11.5f, pat, false, !pat, false);
            if (pat) fillGlow(g, shape, r, {{0, 0xfffffbad}, {0.35f, 0xfffff1a3}, {0.75f, 0xffffc97b}, {1.0f, 0xffff9d50}, {1.4f, 0xffee8638}});
            else fillGlow(g, shape, r, {{0, 0xffd6ff90}, {0.4f, 0xffcffc89}, {0.75f, 0xffb4e46f}, {1.0f, 0xff95c550}, {1.4f, 0xff7aa83e}});
            juce::Path rim;
            const auto in = r.reduced(0.5f);
            rim.addRoundedRectangle(in.getX(), in.getY(), in.getWidth(), in.getHeight(), 11, 11, pat, false, !pat, false);
            g.setColour(juce::Colour(pat ? 0xc0d9691c : 0xc0588233));
            g.strokePath(rim, juce::PathStrokeType(1));
        }
        g.setColour(on ? juce::Colour(pat ? 0xe0160c04 : 0xd8161f0a) : juce::Colour(0xff596166));
        const auto spot = at(18.4f, pat ? 14 : 29, 0, 0);
        drawWords(g, font(9.8f).withHorizontalScale(0.94f), label, spot.getX(), juce::roundToInt(spot.getY()), juce::Justification::horizontallyCentred);
    }
};

/** Gravar: um disco com a mesma luz dos botões e o ponto vermelho no meio; armado, o disco inteiro acende. */
inline void drawRecordKey(juce::Graphics& g, juce::Rectangle<float> r, bool on, bool down) {
    juce::Path all, in;
    all.addEllipse(r);
    in.addEllipse(r.reduced(on ? 1.0f : 1.4f));
    g.setColour(juce::Colour(on ? 0xffca281c : 0xff2a3338));
    g.fillPath(all);
    if (on) fillGlow(g, in, r, {{0, 0xffffa598}, {0.6f, 0xffff8b7e}, {0.86f, 0xfffc796d}, {1.0f, 0xfffd766a}});
    else fillGlow(g, in, r, {{0, 0xff566065}, {0.75f, 0xff474f54}, {1.0f, 0xff2f383d}});
    g.setColour(on ? juce::Colour(0xffaf0000) : juce::Colour(0xfffa625a));
    g.fillEllipse(juce::Rectangle<float>(9.4f, 9.4f).withCentre(r.getCentre().translated(0, down ? 1.0f : 0.0f)));
}

/** O fundo claro do tempo e do nome do pattern: a luz vem da esquerda; com o mouse em cima, clareia. */
inline void drawPaper(juce::Graphics& g, juce::Rectangle<float> r, float radius, bool hot) {
    juce::Path shape;
    shape.addRoundedRectangle(r, radius);
    const auto light = juce::Rectangle<float>(r.getWidth() * 2.1f, r.getHeight() * 1.45f).withCentre({r.getX() + r.getWidth() * 0.05f, r.getCentreY()});
    if (hot) fillGlow(g, shape, light, {{0, 0xffdbe9ef}, {1.05f, 0xffc6d4db}});
    else fillGlow(g, shape, light, {{0, 0xffc9d8df}, {1.05f, 0xffb9c8cf}});
}
/** As duas setinhas de quem anda de um em um, `gap` pixels para cada lado do meio; com o mouse em cima, viram traços e se afastam. */
inline void drawSpinner(juce::Graphics& g, juce::Point<float> c, bool hot, juce::Colour ink, float gap) {
    juce::Path p;
    g.setColour(ink);
    if (hot) {
        const float far = gap + 6;
        p.startNewSubPath(c.x - 2.2f, c.y - far + 2.1f), p.lineTo(c.x, c.y - far), p.lineTo(c.x + 2.2f, c.y - far + 2.1f);
        p.startNewSubPath(c.x - 2.2f, c.y + far - 2.1f), p.lineTo(c.x, c.y + far), p.lineTo(c.x + 2.2f, c.y + far - 2.1f);
        g.strokePath(p, juce::PathStrokeType(1.2f));
        return;
    }
    p.addTriangle(c.x - 2.8f, c.y - gap, c.x + 2.8f, c.y - gap, c.x, c.y - gap - 3.2f);
    p.addTriangle(c.x - 2.8f, c.y + gap, c.x + 2.8f, c.y + gap, c.x, c.y + gap + 3.2f);
    g.fillPath(p);
}

} // namespace theme
