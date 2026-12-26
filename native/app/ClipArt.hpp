// O que aparece dentro de um bloco da Playlist e de um item do seletor: as notas, a onda ou a curva do conteúdo, e as
// cores que saem da cor dele.
#pragma once
#include "TimeParts.hpp"
#include "Waves.hpp"

namespace clipart {
using juce::Colour;
using timeline::plus;

/** As cores de um bloco, de um item do seletor ou do cabeçalho de uma pista. */
struct Shade {
    Colour top, foot, edge, light;
    explicit Shade(Colour source) {
        const auto base = source.withMultipliedBrightness(0.79f);
        top = plus(base, 1);
        foot = plus(base, -7);
        edge = top.withMultipliedBrightness(0.735f);
        light = plus(top, 9);
    }
    Shade(juce::uint32 from, juce::uint32 to, juce::uint32 border, juce::uint32 shine) : top(from), foot(to), edge(border), light(shine) {}
    /** No seletor, áudio e automação aparecem na cor inteira deles. */
    static Shade bright(Colour source) {
        Shade out(source);
        out.top = plus(source, 6);
        out.foot = plus(source, -6);
        out.edge = source.withMultipliedBrightness(0.66f);
        out.light = plus(source, 16);
        return out;
    }
};
/** A letra por cima de uma cor: a mesma cor, bem mais clara. */
inline Colour inkOver(Colour fill, float by) { return fill.withLightness(juce::jmin(0.99f, fill.getLightness() + by)); }
inline const Shade& chosenShade() {
    static const Shade shade(0xff782223, 0xff741d1f, 0xff631515, 0xff842424);
    return shade;
}

/** Um bloco escolhido que faz parte de um grupo. */
inline const Shade& groupShade() {
    static const Shade shade(0xff2a6598, 0xff215d90, 0xff184c79, 0xff2e6ea6);
    return shade;
}

// ---------------- o sinal de cada conteúdo ----------------

/** O sinal pequeno no título dos clipes e nos itens do seletor, em pixels inteiros para ficar nítido. */
inline juce::Point<int> signSize(int kind) { return kind == ClipSource::Pattern ? juce::Point<int>(8, 9) : kind == ClipSource::Audio ? juce::Point<int>(8, 7) : juce::Point<int>(10, 9); }
inline void paintSign(juce::Graphics& g, int kind, int x, int y, Colour ink) {
    g.setColour(ink);
    if (kind == ClipSource::Pattern) { // as linhas de notas e as teclas
        for (const int row : {0, 4, 8}) g.fillRect(x, y + row, 5, 1);
        g.fillRect(x + 5, y, 3, 9);
        g.setColour(ink.withMultipliedAlpha(0.6f));
        for (const int row : {2, 6}) g.fillRect(x, y + row, 2, 1);
    } else if (kind == ClipSource::Audio) { // o começo do som e a onda dele
        g.fillRect(x, y, 1, 7);
        g.fillRect(x + 1, y + 3, 7, 1);
        g.fillRect(x + 1, y + 2, 1, 3);
        g.fillRect(x + 4, y + 2, 2, 3);
        g.setColour(ink.withMultipliedAlpha(0.3f));
        g.fillRect(x + 1, y + 1, 1, 5);
        g.fillRect(x + 4, y + 1, 2, 5);
    } else { // dois pontos e o caminho entre eles
        const auto l = static_cast<float>(x), t = static_cast<float>(y);
        juce::Path p;
        p.addEllipse(l + 0.5f, t + 5.5f, 3, 3);
        p.addEllipse(l + 6.5f, t + 0.5f, 3, 3);
        p.startNewSubPath(l + 3.6f, t + 5.4f);
        p.lineTo(l + 6.4f, t + 3.4f);
        g.strokePath(p, juce::PathStrokeType(1.1f));
    }
}

// ---------------- notas ----------------

struct Notes {
    std::vector<zest::Note> notes; // como tocam
    int low = 127, high = 0;       // as teclas da primeira à última, sem contar os passos
    float length = 16;
};
inline Notes notesOf(const Project& project, int pattern) {
    Notes out;
    if (pattern < 0 || pattern >= static_cast<int>(project.patterns.size())) return out;
    const auto& p = project.patterns[static_cast<size_t>(pattern)];
    out.length = project.lengthOf(p);
    out.notes = project.playedNotes(p);
    for (auto& n : out.notes) {
        n.step = project.isStep(n);
        if (n.step) continue;
        out.low = juce::jmin(out.low, n.key);
        out.high = juce::jmax(out.high, n.key);
    }
    return out;
}
/** `r` começa no passo `skip` do pattern: os passos do rack são batidinhas no pé dele, e as outras notas vão na altura da tecla. */
template <typename Ink> void paintNotes(juce::Graphics& g, const Notes& what, juce::Rectangle<int> r, float skip, float stepWidth, Ink&& inkOf) {
    if (r.isEmpty()) return;
    const auto clip = g.getClipBounds().getIntersection(r);
    if (clip.isEmpty()) return;
    const float left = static_cast<float>(r.getX()), bottom = static_cast<float>(r.getBottom()), room = static_cast<float>(r.getHeight());
    const int keys = juce::jmax(1, what.high - what.low + 1);
    const float row = juce::jmin(6.0f, room / static_cast<float>(juce::jmax(keys, 5))), tall = juce::jmax(1.0f, row - (row > 3 ? 1 : 0));
    const float foot = bottom - (room - row * static_cast<float>(keys)) / 2; // poucas teclas ficam no meio
    const float from = skip + static_cast<float>(clip.getX() - r.getX()) / stepWidth, to = skip + static_cast<float>(clip.getRight() - r.getX()) / stepWidth;
    for (const auto& n : what.notes) {
        if (n.start > to || n.start + n.length < from) continue;
        const float x = left + (n.start - skip) * stepWidth;
        g.setColour(inkOf(n));
        if (n.step) {
            const float width = stepWidth * 0.4f;
            if (x < left - 0.01f) continue;
            if (width < 2) {
                g.fillRect(x, bottom - 3, 1.0f, 3.0f);
                continue;
            }
            juce::Path hit;
            hit.addTriangle(x, bottom - 4, x, bottom, x + width, bottom - 2);
            g.fillPath(hit);
            continue;
        }
        const float start = juce::jmax(left, x), end = juce::jmin(static_cast<float>(r.getRight()), x + n.length * stepWidth);
        if (end > start) g.fillRect(start, foot - static_cast<float>(n.key - what.low + 1) * row, juce::jmax(1.0f, end - start - (end - start > 3 ? 0.5f : 0.0f)), tall);
    }
}

// ---------------- som ----------------

/** `timeAt` diz em que segundo do arquivo cada coluna está. */
template <typename TimeAt> void paintWave(juce::Graphics& g, const Wave& wave, juce::Rectangle<int> r, float gain, Colour colour, TimeAt&& timeAt) {
    const auto clip = g.getClipBounds().getIntersection(r);
    if (clip.isEmpty() || wave.empty()) return;
    const float middle = static_cast<float>(r.getY()) + static_cast<float>(r.getHeight()) / 2, half = static_cast<float>(r.getHeight()) / 2;
    g.setColour(colour);
    juce::RectangleList<float> bars;
    double before = timeAt(clip.getX());
    for (int x = clip.getX(); x < clip.getRight(); ++x) {
        const double after = timeAt(x + 1);
        const float level = juce::jmin(half, wave.peak(before, after) * gain * half);
        bars.addWithoutMerging({static_cast<float>(x), middle - juce::jmax(0.5f, level), 1.0f, juce::jmax(1.0f, 2 * level)});
        before = after;
    }
    g.fillRectList(bars);
}

// ---------------- automação ----------------

/** A curva entre `low` e `high`, a partir do passo `skip` dela; a área embaixo fica um pouco pintada. */
inline void paintCurve(juce::Graphics& g, const std::vector<zest::AutomationPoint>& points, juce::Range<float> range, juce::Rectangle<int> r, float skip, float stepWidth, Colour colour) {
    const auto clip = g.getClipBounds().getIntersection(r);
    if (clip.isEmpty() || points.empty()) return;
    const float top = static_cast<float>(r.getY()) + 1, room = static_cast<float>(r.getHeight()) - 2, bottom = static_cast<float>(r.getBottom());
    const auto yAt = [&](float x) {
        const float value = zest::valueAt(points, skip + (x - static_cast<float>(r.getX())) / stepWidth);
        const float part = range.isEmpty() ? 0.5f : (value - range.getStart()) / range.getLength();
        return top + (1 - juce::jlimit(0.0f, 1.0f, part)) * room;
    };
    juce::Path line;
    for (int x = clip.getX(); x <= clip.getRight(); ++x) {
        const auto at = static_cast<float>(x);
        if (x == clip.getX()) line.startNewSubPath(at, yAt(at));
        else line.lineTo(at, yAt(at));
    }
    auto area = line;
    area.lineTo(static_cast<float>(clip.getRight()), bottom);
    area.lineTo(static_cast<float>(clip.getX()), bottom);
    area.closeSubPath();
    g.setColour(colour.withMultipliedAlpha(0.13f));
    g.fillPath(area);
    g.setColour(colour);
    g.strokePath(line, juce::PathStrokeType(1.6f));
}
} // namespace clipart
