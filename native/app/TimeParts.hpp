// O que o piano roll e a Playlist desenham igual em volta da grade: os botões das bordas, a régua, as etiquetas dos
// marcadores, a bandeirinha de onde a música está, a miniatura, a barra de rolagem e o que o mouse está fazendo.
#pragma once
#include "Look.hpp"
#include "Project.hpp"

namespace timeline {
using juce::Colour;

using theme::plus;

inline const Colour kEdge(0xff1d262b), kFace(0xff50595e), kRim(0xff636c71), kSign(0xff182126), kTrack(0xff353e43);

/** Um botão das bordas: moldura clara, fundo cinza. */
inline void drawSmall(juce::Graphics& g, juce::Rectangle<int> r, bool hot) {
    g.setColour(hot ? kFace.brighter(0.12f) : kFace);
    g.fillRect(r);
    g.setColour(kRim);
    g.drawRect(r);
}
/** A setinha aberta de um botão; (dx, dy) diz para onde ela aponta. */
inline void drawChevron(juce::Graphics& g, juce::Rectangle<int> r, int dx, int dy) {
    const auto c = r.toFloat().getCentre();
    const auto x = static_cast<float>(dx), y = static_cast<float>(dy);
    juce::Path p;
    p.startNewSubPath(c.x - 2.2f * x - 4 * y, c.y - 2.2f * y - 4 * x);
    p.lineTo(c.x + 2.2f * x, c.y + 2.2f * y);
    p.lineTo(c.x - 2.2f * x + 4 * y, c.y - 2.2f * y + 4 * x);
    g.setColour(Colour(0xff212a2f));
    g.strokePath(p, juce::PathStrokeType(1.5f));
}
/** O botão de um tamanho: o sinal dele cresce com o que ele muda. */
inline void drawSizer(juce::Graphics& g, juce::Rectangle<int> r, bool hot, int sign) {
    drawSmall(g, r, hot);
    const int wide = r.getWidth() % 2 == 0 ? 2 : 3, tall = juce::jlimit(3, 13, sign) + (sign + r.getHeight()) % 2;
    const juce::Rectangle<int> shape(r.getCentreX() - wide / 2, r.getY() + (r.getHeight() - tall) / 2, wide, tall);
    g.setColour(kSign.withAlpha(0.4f));
    g.fillRect(shape);
    g.setColour(kSign);
    g.fillRect(shape.reduced(0, 1));
}

// ---------------- a grade ----------------

/** Uma linha da grade: 0 a do encaixe, 1 a do tempo, 2 a do compasso (com o número dele). */
struct Cut {
    float step = 0;
    int rank = 0, bar = 0;
};
/**
 * As linhas dos compassos que tocam o trecho. `sectionAt(passo)` diz a fórmula que vale ali; `unit` é a distância entre
 * as linhas finas (0: nenhuma), e com `beats` há também uma em cada tempo.
 */
template <typename SectionAt> std::vector<Cut> cutsOf(SectionAt&& sectionAt, float from, float to, float unit, bool beats) {
    std::vector<Cut> cuts;
    for (double at = juce::jmax(0.0f, from); at < to;) {
        const zest::MeterSection s = sectionAt(at + 0.001);
        const double bar = s.meter.barSteps(), stop = juce::jmin(static_cast<double>(to), s.end);
        const auto beat = static_cast<float>(s.meter.beatSteps());
        for (int n = juce::jmax(0, static_cast<int>(std::floor((at - s.start) / bar + 0.0001))); s.start + n * bar < stop - 0.001; ++n) {
            const auto start = static_cast<float>(s.start + n * bar), end = static_cast<float>(juce::jmin(s.start + (n + 1) * bar, s.end));
            cuts.push_back({start, 2, s.firstBar + n + 1});
            if (beats)
                for (float b = start + beat; b < end - 0.01f; b += beat) cuts.push_back({b, 1});
            for (int i = 1; unit > 0 && start + static_cast<float>(i) * unit < end - 0.01f; ++i) {
                const float u = static_cast<float>(i) * unit, turn = u / beat;
                if (!beats || std::abs(turn - std::round(turn)) > 0.01f) cuts.push_back({start + u, 0});
            }
        }
        at = s.end;
    }
    return cuts;
}
/** Quanto uma linha escurece a grade com o contraste baixo, médio ou alto; na grade não invertida ela clareia. */
inline int shadeOf(int rank, int contrast, bool invert) {
    static constexpr int kThin[] = {5, 10, 20}, kBeat[] = {9, 18, 36}, kBar[] = {18, 36, 72};
    const auto c = static_cast<size_t>(juce::jlimit(0, 2, contrast));
    const int amount = rank == 0 ? kThin[c] : rank == 1 ? kBeat[c] : kBar[c];
    return invert ? -amount : juce::roundToInt(static_cast<float>(amount) * 1.2f);
}

// ---------------- a régua ----------------

/** O fundo da régua; `chosen` é o tempo escolhido, em pixels. */
inline void paintRuler(juce::Graphics& g, juce::Rectangle<int> area, juce::Range<int> chosen) {
    const int top = area.getY(), bottom = area.getBottom();
    g.setGradientFill({Colour(0xff212d33), 0, static_cast<float>(top), Colour(0xff1b282f), 0, static_cast<float>(bottom), false});
    g.fillRect(area);
    if (!chosen.isEmpty()) {
        g.setColour(Colour(0xffa35c5c));
        g.fillRect(juce::Rectangle<int>::leftTopRightBottom(chosen.getStart(), top + 1, chosen.getEnd(), bottom - 3));
    }
    g.setColour(Colour(0xff364249));
    g.fillRect(area.withHeight(1));
    g.setColour(Colour(0xff222e35));
    g.fillRect(area.withTop(bottom - 3).withHeight(1));
    g.setColour(Colour(0xff2d3940));
    g.fillRect(area.withTop(bottom - 2).withHeight(1));
    g.setColour(Colour(0xff1b272e));
    g.fillRect(area.withTop(bottom - 1).withHeight(1));
}
/** Os números dos compassos. De longe só alguns aparecem, e o primeiro de cada quatro (ou dezesseis…) é maior. `wide` é a
 *  largura de um compasso; o número que está em `hidden`, atrás do risco da posição, fica mais fraco. */
template <typename XFor>
void paintNumbers(juce::Graphics& g, juce::Rectangle<int> area, const std::vector<Cut>& cuts, XFor&& xFor, float wide, Colour ink, float hidden = -1) {
    int every = 1;
    while (wide * static_cast<float>(every) < 34 && every < 4096) every *= 2;
    const int big = juce::jmax(4, every * 4);
    for (const auto& cut : cuts) {
        const float x = std::round(xFor(cut.step));
        if ((cut.bar - 1) % every != 0 || x < static_cast<float>(area.getX()) - 40) continue;
        const bool large = (cut.bar - 1) % big == 0;
        const auto face = large ? theme::narrow(11.2f, true).withHorizontalScale(1.12f) : theme::narrow(9.8f).withHorizontalScale(1.045f);
        g.setColour(ink.withMultipliedAlpha(std::abs(x - hidden) < 1 ? 0.7f : 1.0f));
        theme::Lines::get(face, juce::String(cut.bar), theme::Line::kLoose).draw(g, x + 0.7f, static_cast<float>(area.getY()) + 15);
    }
}
/** O que a posição mostra: o pattern (amarelo) ou a música (verde), tocando ou parado; `away`: parada, e não é este conteúdo que vai tocar. */
struct Position {
    bool song = false, playing = false, away = false;
};
/** A bandeirinha da posição. `x`, `y`: o alto dela, embaixo da linha de cima da régua. */
inline void paintPosition(juce::Graphics& g, int x, int y, Position p) {
    if (p.away) {
        g.setColour(Colour(0xff364249));
        for (int i = -2; i < 5; ++i) g.fillRect(x - 5 + i, y + i, 11 - 2 * i, 1);
        return;
    }
    const int tall = p.playing ? 10 : 9;
    const auto rows = [&](int more) { // três linhas inteiras e depois a ponta, um pixel a menos de cada lado
        for (int i = -more; i < tall + more; ++i) {
            const int half = juce::jlimit(0, 7, tall - juce::jmax(2, i)) + more;
            g.fillRect(x - half, y + i, 2 * half + 1, 1);
        }
    };
    g.setColour(Colour(0xff10171b).withAlpha(0.8f));
    rows(1);
    const auto from = Colour(p.song ? (p.playing ? 0xffa0d74e : 0xff9fc567) : p.playing ? 0xffd9be4f : 0xffc9b66a);
    const auto to = Colour(p.song ? (p.playing ? 0xffbdfe5d : 0xffb9e578) : p.playing ? 0xfffede5d : 0xffe9d37b);
    g.setGradientFill({from, 0, static_cast<float>(y) + 1, to, 0, static_cast<float>(y) + 8, false});
    rows(0);
    g.setColour(Colour(p.song ? (p.playing ? 0xffe9ff89 : 0xffe6ffa4) : p.playing ? 0xffffff88 : 0xffffffa7));
    g.fillRect(x - 7, y, 15, 1);
}

/** Quanto o desenho do tipo de marcador empurra o nome. */
inline int signWidth(int kind) {
    switch (kind) {
        case Marker::Length: return 9;
        case Marker::Signature: return 13;
        case Marker::StartRecording:
        case Marker::StopRecording: return 12;
        case Marker::MarkerPause: return 10;
        case Marker::Start:
        case Marker::Loop:
        case Marker::MarkerLoop:
        case Marker::MarkerSkip: return 8;
        case Marker::Key: return 17;
        default: return 0;
    }
}
inline void drawSign(juce::Graphics& g, int kind, juce::Rectangle<int> tag, Colour ink) {
    const auto r = tag.toFloat();
    const float y = r.getCentreY();
    const auto icon = [&](const char* name, float x, float size) { theme::drawIcon(g, name, juce::Rectangle<float>(12, 12).withCentre({r.getX() + x, y}), ink, size); };
    switch (kind) {
        case Marker::Length: {
            juce::Path p;
            p.startNewSubPath(r.getX() + 3, y - 5);
            p.quadraticTo(r.getX() + 8, y, r.getX() + 3, y + 5);
            g.setColour(ink);
            g.strokePath(p, juce::PathStrokeType(1.4f));
            break;
        }
        case Marker::Signature: icon("clock", 7, 10); break;
        case Marker::StartRecording:
        case Marker::StopRecording: {
            g.setColour(Colour(0xffff5d54));
            g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre({r.getX() + 6, y + 1}));
            break;
        }
        case Marker::Key: icon("note", 8, 11); break;
        case Marker::Start: {
            juce::Path p;
            p.startNewSubPath(r.getX() + 5.2f, y - 5);
            p.quadraticTo(r.getX() + 0.4f, y + 0.5f, r.getX() + 5.2f, y + 6);
            g.setColour(ink);
            g.strokePath(p, juce::PathStrokeType(1.3f));
            break;
        }
        case Marker::Loop: { // desce do canto e aponta para o ponto em que a música volta
            const float x = r.getX() + 0.5f;
            g.setColour(ink);
            g.fillRect(x - 1, y - 4, 2.5f, 7.0f);
            g.fillRect(x - 1, y - 4, 5.0f, 2.0f);
            juce::Path p;
            p.addTriangle(x - 3.6f, y + 1.5f, x + 4.2f, y + 1.5f, x + 0.3f, y + 6);
            g.fillPath(p);
            break;
        }
        case Marker::MarkerLoop: icon("undo", 1.5f, 10); break;
        case Marker::MarkerSkip: {
            juce::Path p;
            p.addTriangle(r.getX() + 1, y - 3.5f, r.getX() + 1, y + 4.5f, r.getX() + 6, y + 0.5f);
            g.setColour(ink);
            g.fillPath(p);
            break;
        }
        case Marker::MarkerPause:
            g.setColour(ink);
            g.fillRect(r.getX() + 2, y - 3, 1.5f, 7.0f);
            g.fillRect(r.getX() + 5, y - 3, 1.5f, 7.0f);
            break;
        default: break;
    }
}

/** O nome que um marcador ganha sozinho pelo que ele faz; `alone`: só há um desse tipo, e o nome vai sem número. */
struct OwnName {
    const char* text;
    bool alone;
};
inline std::optional<OwnName> ownName(int kind, bool pad = false) {
    switch (kind) {
        case Marker::Name: return OwnName{pad ? "Pad" : "Marcador", false};
        case Marker::Start: return OwnName{"Início", true};
        case Marker::Loop: return OwnName{"Loop", true};
        case Marker::MarkerLoop: return OwnName{"Loop", false};
        case Marker::MarkerSkip: return OwnName{"Pular", false};
        case Marker::MarkerPause: return OwnName{"Pausa¦marcador", false};
        case Marker::StartRecording: return OwnName{"Gravar¦marcador", false};
        case Marker::StopRecording: return OwnName{"Parar¦marcador", false};
        default: return std::nullopt;
    }
}
/** O nome veio do próprio tipo do marcador, e não de quem usa. */
inline bool isOwnName(const juce::String& name) {
    if (name.isEmpty()) return true;
    const auto base = name.upToLastOccurrenceOf(" #", false, false);
    const bool numbered = base != name && name.substring(base.length() + 2).containsOnly("0123456789");
    for (const int kind : {static_cast<int>(Marker::Name), static_cast<int>(Marker::Start), static_cast<int>(Marker::Loop), static_cast<int>(Marker::MarkerLoop), static_cast<int>(Marker::MarkerSkip), static_cast<int>(Marker::MarkerPause), static_cast<int>(Marker::StartRecording), static_cast<int>(Marker::StopRecording)})
        for (const bool pad : {false, true})
            if (const auto own = ownName(kind, pad); own->alone != numbered && (own->alone ? name : base) == i18n::tr(theme::utf8(own->text))) return true;
    return false;
}
/** Muda o que um dos marcadores faz. O nome que ele tinha ganhado sozinho muda junto; o que alguém escreveu fica. */
inline void setKind(std::vector<Marker>& list, size_t index, int kind, bool pad = false) {
    auto& marker = list[index];
    if (isOwnName(marker.name)) {
        marker.name = {};
        if (const auto own = ownName(kind, pad)) {
            const auto text = i18n::tr(theme::utf8(own->text));
            const auto taken = [&](const juce::String& name) { return std::any_of(list.begin(), list.end(), [&](const Marker& m) { return m.name == name; }); };
            int number = 1;
            while (!own->alone && taken(text + " #" + juce::String(number))) ++number;
            marker.name = own->alone ? text : text + " #" + juce::String(number);
        }
    }
    marker.kind = kind;
    marker.a = marker.b = 0;
}

inline theme::Line tagLine(const juce::String& text) { return theme::Lines::get(theme::names(true).withHorizontalScale(0.85f), text, theme::Line::kLoose); }
/** O tamanho da etiqueta de um marcador, com o nome já escrito. */
inline int tagWidth(int kind, const juce::String& text) { return juce::jmax(14, juce::roundToInt(tagLine(text).width() + 10.6f) + signWidth(kind)); }
/** O nome na etiqueta, depois do desenho dela. */
inline void paintTagText(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text) {
    tagLine(text).draw(g, static_cast<float>(r.getX()) + 0.25f, static_cast<float>(r.getY() + 12));
}
/** A etiqueta, com a ponta da direita inclinada; `chosen`: está no tempo escolhido, em que a régua é vermelha. */
inline void paintTag(juce::Graphics& g, juce::Rectangle<int> r, bool hot, bool chosen) {
    const float l = static_cast<float>(r.getX()), t = static_cast<float>(r.getY()), right = static_cast<float>(r.getRight()), b = static_cast<float>(r.getBottom());
    juce::Path p;
    p.startNewSubPath(l, t);
    p.lineTo(right - 12, t);
    p.quadraticTo(right - 9.4f, t, right - 8.4f, t + 3);
    p.lineTo(right, b);
    p.lineTo(l, b);
    p.closeSubPath();
    g.setColour(Colour(chosen ? 0xffb97676 : hot ? 0xff4b585f : 0xff3c484f));
    g.fillPath(p);
    g.setColour(Colour(chosen ? 0xffc58585 : 0xff47535a));
    g.fillRect(l, b - 1, right - l, 1.0f);
}
inline void paintMarker(juce::Graphics& g, juce::Rectangle<int> r, int kind, const juce::String& text, bool hot, bool chosen) {
    const Colour ink(hot || chosen ? 0xffffffff : 0xffc5d1d8);
    paintTag(g, r, hot, chosen);
    drawSign(g, kind, r, ink);
    g.setColour(ink);
    paintTagText(g, r.withTrimmedLeft(signWidth(kind)), text);
}

// ---------------- a miniatura e as bordas ----------------

/** O triângulo de um marcador no alto da miniatura. */
inline void paintMapMarker(juce::Graphics& g, int x, int kind) {
    const auto colour = [kind] {
        switch (kind) {
            case Marker::Key:
            case Marker::StartRecording:
            case Marker::StopRecording: return Colour(0xffffffff);
            case Marker::Length: return Colour(0xffa0e6ff);
            case Marker::Start: return Colour(0xffff0000);
            case Marker::MarkerLoop: return Colour(0xffa9ffff);
            case Marker::MarkerPause: return Colour(0xffffa9ff);
            default: return Colour(0xffffffa9);
        }
    }();
    g.setColour(colour);
    for (int i = 0; i < 4; ++i) g.fillRect(x, 1 + i, 4 - i, 1);
    g.setColour(colour.withAlpha(0.6f)); // a ponta some no fundo
    for (int i = 0; i < 5; ++i) g.fillRect(x + 4 - i, 1 + i, 1, 1);
}
/** O trilho da barra de rolagem: um xadrez fino de dois cinzas. */
/** Um xadrez de pontos em duas cores, para encher uma área. */
inline juce::Image checks(juce::uint32 even, juce::uint32 odd) {
    juce::Image image(juce::Image::RGB, 2, 2, false);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) image.setPixelAt(x, y, Colour((x + y) % 2 == 0 ? even : odd));
    return image;
}
inline void paintTrack(juce::Graphics& g, juce::Rectangle<int> r) {
    static const juce::Image tile = checks(0xff323a3f, 0xff384146);
    if (r.isEmpty() || !g.clipRegionIntersects(r)) return;
    g.setTiledImageFill(tile, 0, 0, 1);
    g.fillRect(r);
    g.setColour(Colour(0xff2f383d));
    g.fillRect(r.withWidth(1));
    g.fillRect(r.withLeft(r.getRight() - 1));
}
inline void paintThumb(juce::Graphics& g, juce::Rectangle<int> r, bool hot) {
    g.setColour(Colour(0xff272f34));
    g.fillRect(r.expanded(0, 1));
    drawSmall(g, r, hot);
}
/** "Cursor mais visível" das configurações. */
inline bool& bright() {
    static bool on = prefs::flag("tela.visivel", false);
    return on;
}
/** Tocando, uma linha com um rastro que se apaga à esquerda; parada, um risco claro. */
inline void paintLine(juce::Graphics& g, juce::Rectangle<int> r, int x, Position p) {
    if (!p.playing) {
        g.setColour(juce::Colours::white.withAlpha(bright() ? 0.3f : 0.065f));
        g.fillRect(x - 1, r.getY(), 3, r.getHeight());
        g.setColour(juce::Colours::white.withAlpha(bright() ? 0.8f : 0.235f));
        g.fillRect(x, r.getY(), 1, r.getHeight());
        return;
    }
    for (int i = 1; i < 15; ++i) {
        const auto n = static_cast<float>(i);
        g.setColour(Colour(p.song ? 0xff8cff12 : 0xffefcd12).withAlpha(0.0142f + 0.0099f * n + 0.00178f * n * n));
        g.fillRect(x - 15 + i, r.getY(), 1, r.getHeight());
    }
    g.setColour(Colour(p.song ? 0xffbeff5d : 0xffffdf5d));
    g.fillRect(x - (bright() ? 1 : 0), r.getY(), bright() ? 3 : 1, r.getHeight());
}
/** A mesma linha na miniatura; parada, não aparece. */
inline void paintMapLine(juce::Graphics& g, juce::Rectangle<int> r, int x, Position p) {
    if (!p.playing) return;
    static constexpr float kTrail[] = {0.09f, 0.2f, 0.36f, 0.56f};
    for (int i = 0; i < 4; ++i) {
        g.setColour(Colour(p.song ? 0xff8cff12 : 0xffefcd12).withAlpha(kTrail[i]));
        g.fillRect(x - 4 + i, r.getY(), 1, r.getHeight());
    }
    g.setColour(Colour(0xffffff8b));
    g.fillRect(x, r.getY(), 1, r.getHeight());
}
/** Sem o "Indicador de tempo preciso", a posição acende a coluna da grade em que ela está. */
inline juce::Range<float> columnAt(const std::vector<Cut>& cuts, float at) {
    juce::Range<float> found(0, 0);
    for (const auto& c : cuts)
        if (c.step <= at + 0.001f && c.step >= found.getStart()) found = juce::Range<float>(c.step, c.step);
    float end = 1.0e9f;
    for (const auto& c : cuts)
        if (c.step > at + 0.001f) end = juce::jmin(end, c.step);
    return found.withEnd(end);
}
inline void paintColumn(juce::Graphics& g, juce::Rectangle<int> r, bool playing) {
    g.setColour(juce::Colours::white.withAlpha(playing ? 0.08f : 0.05f));
    g.fillRect(r);
}

// ---------------- o que o mouse está fazendo ----------------

inline const Colour kPicking(0xffffa84a), kZooming(0xff55aef0);

inline void paintBox(juce::Graphics& g, juce::Rectangle<int> area, Colour colour) {
    const auto r = area.toFloat();
    g.setColour(colour.withAlpha(0.1f));
    g.fillRoundedRectangle(r, 5);
    g.setColour(colour);
    g.drawRoundedRectangle(r, 5, 2.2f);
}
/** A linha da faca, com as pontas abertas em Y. */
inline void paintKnife(juce::Graphics& g, juce::Line<float> line) {
    g.setColour(kZooming);
    g.drawLine(line, 2);
    const auto along = line.getLength() > 1 ? (line.getEnd() - line.getStart()) / line.getLength() : juce::Point<float>(0, 1);
    const juce::Point<float> across(-along.y, along.x);
    for (const float side : {-1.0f, 1.0f}) {
        g.drawLine({line.getStart(), line.getStart() - along * 6 + across * (4 * side)}, 2);
        g.drawLine({line.getEnd(), line.getEnd() + along * 6 + across * (4 * side)}, 2);
    }
}
} // namespace timeline
