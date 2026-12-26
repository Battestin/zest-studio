// As medidas de um canal do mixer em cada disposição, nos mesmos pixels do FL Studio. Nada aqui desenha.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace mixer {

/** Como os canais aparecem: as três compactas, as quatro largas e a maior de todas. */
enum class Layout { Compact, Compact2, CompactAlt, Wide, Wide2, Wide3, WideAlt, Large };
inline constexpr int kLayouts = 8;

/** Os pedaços de um canal que respondem ao mouse. */
enum class Part { None, Head, Name, Meter, Lamp, Pan, Phase, Swap, Separation, Fader, Effects, Clock, Arm, Send, Caret, List };

/** Um botão redondo afundado: o aro, com o arco do valor, e o botão no meio. */
struct Dial {
    juce::Point<float> at;
    int ring = 0, knob = 0; // diâmetros
    juce::Rectangle<int> area() const { return juce::Rectangle<int>(ring, ring).withCentre(at.toInt()); }
};

struct PlanOptions {
    bool icons = false; // algum canal tem ícone: a cabeça de todos fica mais alta
    bool extra = true;  // fase, troca de lados e separação
    bool waves = false; // formas de onda no lugar dos medidores
    bool namesOnTop = false;
    float aspect = 0.46f; // quanto da altura livre fica com o medidor; o resto é do fader
};

/** Onde fica cada coisa num canal, a partir do canto dele. O que não aparece fica vazio ou em zero. */
struct Plan {
    int width = 44, height = 465, head = 17;
    int well = 0;                      // até onde vai o fundo escuro, por trás do nome e do medidor
    juce::Rectangle<int> meter, track; // o medidor e o trilho do fader
    juce::Rectangle<int> name;         // onde o nome é escrito
    juce::Rectangle<int> list;         // os efeitos, só na maior
    bool upright = true, nameAtFoot = true; // o nome fica em pé, encostado embaixo?
    Dial pan, separation, send;
    juce::Point<float> lamp, phase, swap, effects, clock, arm, caret, arrow;
    juce::Point<int> cap;              // o tamanho do cabo do fader
    int wing = 4;                      // a largura das marcas de cada lado do trilho
    bool smallLamp = false, dbText = false;

    static constexpr int kRow = 15; // a altura de um efeito na lista
    int rows() const { return list.getHeight() / kRow; }

    /** A linha do cabo com o volume naquela posição (0 a 1,25), e o contrário. */
    float capY(float knob) const { return static_cast<float>(track.getBottom()) - 0.5f - static_cast<float>(track.getHeight() - 1) * knob / 1.25f; }
    float knobAt(float y) const { return juce::jlimit(0.0f, 1.25f, (static_cast<float>(track.getBottom()) - 0.5f - y) * 1.25f / static_cast<float>(track.getHeight() - 1)); }
    bool has(Part part) const { return !area(part).isEmpty(); }
    /** O pedaço da tela que responde por aquela parte. */
    juce::Rectangle<int> area(Part part) const {
        const auto box = [](juce::Point<float> at, int w, int h) { return at.isOrigin() ? juce::Rectangle<int>() : juce::Rectangle<int>(w, h).withCentre(at.toInt()); };
        switch (part) {
            case Part::Head: return {0, 0, width, head};
            case Part::Name: return name;
            case Part::Meter: return meter;
            case Part::Lamp: return box(lamp, 16, 14);
            case Part::Pan: return pan.area();
            case Part::Phase: return box(phase, 18, 17);
            case Part::Swap: return box(swap, 18, 17);
            case Part::Separation: return separation.area();
            case Part::Fader: return track.isEmpty() ? juce::Rectangle<int>() : juce::Rectangle<int>(cap.x + 4, track.getHeight() + 8).withCentre(track.getCentre());
            case Part::Effects: return box(effects, 18, 22);
            case Part::Clock: return box(clock, 18, 18);
            case Part::Arm: return box(arm, 16, 16);
            case Part::Send: return arrow.isOrigin() ? juce::Rectangle<int>() : juce::Rectangle<int>(juce::jmin(width, 30), 26).withCentre(arrow.toInt());
            case Part::Caret: return box(caret, 14, 8);
            case Part::List: return list;
            case Part::None: break;
        }
        return {};
    }
    Part partAt(juce::Point<int> p) const {
        for (const auto part : {Part::Lamp, Part::Phase, Part::Swap, Part::Separation, Part::Effects, Part::Clock, Part::Arm, Part::Caret, Part::Send, Part::Pan,
                                Part::Meter, Part::Fader, Part::List, Part::Name, Part::Head})
            if (area(part).contains(p)) return part;
        return Part::None;
    }
};

/** Os números de uma disposição, com 465 pixels de altura: os de cima contam da cabeça para baixo; os de baixo, do pé para cima. */
struct Measures {
    int width;
    int meterX, meterWidth;
    float lampX, panX;
    int panRing, panKnob, lampToPan, panToTrack;
    int trackX;                    // o meio do trilho
    juce::Point<int> cap;
    int wing;
    juce::Point<float> phase, swap; // y a partir do pé (ou do topo do trilho, quando ficam do lado dele)
    juce::Point<float> separation;
    int separationRing, separationKnob;
    int trackFoot, trackFootBare;  // onde o trilho acaba, com e sem os controles extras
    juce::Point<float> effects, clock, arm, send, caret;
    int sendRing, sendKnob;
};

inline const Measures& measuresOf(Layout layout) {
    static const std::array<Measures, kLayouts> all{{
        // compacta
        {20, 4, 12, 10, 10, 18, 10, 23, 18, 10, {12, 17}, 4, {10, 174}, {10, 157}, {10, 137}, 18, 10, 194, 134, {10, 108.5f}, {10, 87}, {10, 68}, {10, 36}, {10, 49}, 16, 11},
        {22, 5, 12, 11, 11, 20, 12, 24, 19, 11, {12, 17}, 4, {11, 174}, {11, 157}, {11, 137}, 18, 10, 194, 134, {11, 108.5f}, {11, 87}, {11, 68}, {11, 36}, {11, 49}, 16, 11},
        {20, 4, 12, 10, 10, 18, 10, 23, 17, 10, {12, 17}, 4, {10, 270}, {10, 253}, {10, 233}, 18, 10, 289, 230, {10, 204.5f}, {10, 183}, {10, 164}, {10, 36}, {10, 49}, 16, 11},
        // larga
        {44, 25, 14, 22, 22, 30, 20, 31, 27, 32, {12, 23}, 4, {12, 1}, {12, 18}, {12, 38}, 18, 10, 80, 80, {12, 121.5f}, {12, 100}, {12, 81}, {22, 40}, {22, 57}, 24, 18},
        {42, 24, 14, 21, 21, 32, 22, 32, 32, 21, {18, 31}, 10, {31, 156}, {11, 156}, {21, 131}, 26, 18, 184, 128, {21, 98.5f}, {31, 76}, {11, 76}, {21, 40}, {21, 57}, 24, 18},
        {48, 27, 16, 24, 24, 36, 26, 34, 33, 24, {18, 31}, 10, {35, 166}, {13, 166}, {24, 139}, 30, 22, 193, 134, {24, 104.5f}, {35, 81}, {13, 81}, {24, 42}, {24, 61}, 28, 22},
        {44, 15, 14, 22, 22, 30, 20, 31, 27, 32, {12, 23}, 4, {12, 1}, {12, 18}, {12, 38}, 18, 10, 80, 80, {12, 121.5f}, {12, 100}, {12, 81}, {22, 40}, {22, 57}, 24, 18},
        // a maior
        {64, 4, 16, 12, 42, 36, 26, 0, 31, 42, {18, 31}, 10, {12, 278}, {12, 260}, {42, 269}, 32, 24, 303, 263, {32, 82.5f}, {12, 0}, {12, 21}, {32, 43}, {32, 63}, 30, 24},
    }};
    return all[static_cast<size_t>(layout)];
}

namespace plans {
/** Numa janela muito alta, os envios se afastam um pouco do resto. */
inline int foot(int height) { return height <= 617 ? 0 : juce::roundToInt(static_cast<float>(height - 617) * 0.07f); }

} // namespace plans

/** As medidas de um canal comum naquela altura. */
inline Plan planOf(Layout layout, int height, PlanOptions o) {
    o.extra = o.extra && (layout != Layout::CompactAlt || height >= 395); // ali embaixo do fader não cabem mais
    const auto& m = measuresOf(layout);
    Plan p;
    p.width = m.width;
    p.height = height;
    p.cap = m.cap;
    p.wing = m.wing;
    const bool compact = layout == Layout::Compact || layout == Layout::Compact2, large = layout == Layout::Large;
    const bool beside = layout == Layout::Wide || layout == Layout::WideAlt; // fase, troca e separação do lado do fader
    p.head = large ? 44 : layout == Layout::CompactAlt || !o.icons ? 17 : 39;
    p.smallLamp = layout <= Layout::CompactAlt;
    p.dbText = layout == Layout::Wide2 || layout == Layout::Wide3;

    // o que se prende ao pé
    const int foot = plans::foot(height);
    const auto up = [height](juce::Point<float> at) { return juce::Point<float>(at.x, static_cast<float>(height) - at.y); };
    const auto lifted = [&](juce::Point<float> at) { return up(at).translated(0, static_cast<float>(-foot)); };
    p.send = {up(m.send), m.sendRing, m.sendKnob};
    p.arrow = up(m.send).translated(0, -1);
    p.caret = up(m.caret);
    p.effects = lifted(m.effects);
    const int end = height - foot;

    if (large) { // o medidor e o fader ficam lado a lado, acima da lista de efeitos
        const int listFoot = end - 95, listTop = listFoot - juce::jlimit(0, 10, (listFoot - 220) / Plan::kRow) * Plan::kRow; // o fader fica com 70 pixels ou mais
        p.list = {1, listTop, p.width - 2, listFoot - listTop};
        p.pan = {{m.panX, 59}, m.panRing, m.panKnob};
        p.lamp = {m.lampX, 58};
        const int faderFoot = listTop - (o.extra ? 58 : 18);
        p.track = juce::Rectangle<int>::leftTopRightBottom(m.trackX - 2, 91, m.trackX + 2, juce::jmax(120, faderFoot));
        p.meter = {m.meterX, 84, m.meterWidth, juce::jmax(12, p.track.getHeight() - 31)};
        p.clock = {m.clock.x, static_cast<float>(p.meter.getBottom() + 16)};
        p.arm = {m.arm.x, static_cast<float>(p.meter.getBottom() + 37)};
        if (o.extra) {
            const auto fromList = [listTop](float y) { return static_cast<float>(listTop) - y; };
            p.phase = {m.phase.x, fromList(33)};
            p.swap = {m.swap.x, fromList(15)};
            p.separation = {{m.separation.x, fromList(24)}, m.separationRing, m.separationKnob};
        }
        p.name = {5, 17, p.width - 6, 18};
        p.upright = false;
        return p;
    }

    p.clock = lifted(m.clock);
    p.arm = lifted(m.arm);
    const int trackFoot = end - (o.extra ? m.trackFoot : m.trackFootBare), lampGap = 13;
    const int gaps = lampGap + m.lampToPan + (p.smallLamp && !o.extra ? 21 : m.panToTrack);
    int meterTop = p.head + (layout == Layout::CompactAlt ? 4 : 5), meter = 0;
    if (p.smallLamp) { // o nome, nas duas primeiras, fica acima do medidor e divide a altura com ele e com o fader
        const int gap = o.extra ? 4 : 5, room = trackFoot - gaps - (compact ? p.head + gap : meterTop);
        const auto more = static_cast<float>(room - (compact ? 174 : 102)), taller = o.aspect - 0.46f;
        if (compact) {
            const int name = juce::jmax(20, juce::roundToInt(51 + 0.339f * more));
            p.name = {0, p.head, p.width, name};
            meterTop = p.head + name + gap;
            meter = juce::roundToInt(48 + (0.357f + taller * 0.66f) * more);
        } else meter = juce::roundToInt(37 + (0.527f + taller) * more);
        meter = juce::jlimit(12, juce::jmax(12, trackFoot - gaps - meterTop - 30), meter);
    } else {
        const int room = trackFoot - gaps - meterTop, least = beside ? 113 : 27;
        const int base = layout == Layout::Wide2 ? 33 : layout == Layout::Wide3 ? 34 : 32; // o que o medidor tem quando não sobra nada
        meter = juce::jlimit(12, juce::jmax(12, room - least), base + static_cast<int>(static_cast<float>(juce::jmax(0, room - 32 - least)) * o.aspect));
    }
    p.meter = {m.meterX, meterTop, m.meterWidth, meter};
    if (o.waves && layout == Layout::Wide) p.meter = {21, p.meter.getY(), 22, p.meter.getHeight()};
    p.lamp = {m.lampX, static_cast<float>(p.meter.getBottom() + lampGap) + (p.smallLamp ? 0.5f : 1.0f)};
    const auto panY = static_cast<float>(p.meter.getBottom() + lampGap + m.lampToPan);
    p.pan = {{m.panX, panY}, m.panRing, m.panKnob};
    p.well = static_cast<int>(panY);
    const int trackTop = p.meter.getBottom() + gaps;
    p.track = juce::Rectangle<int>::leftTopRightBottom(m.trackX - 2, trackTop, m.trackX + 2, juce::jmax(trackTop + 20, trackFoot));
    if (o.extra) {
        const auto place = [&](juce::Point<float> at) { return beside ? at.translated(0, static_cast<float>(trackTop)) : lifted(at); };
        p.phase = place(m.phase);
        p.swap = place(m.swap);
        p.separation = {place(m.separation), m.separationRing, m.separationKnob};
    }
    switch (layout) {
        case Layout::CompactAlt: p.name = juce::Rectangle<int>::leftTopRightBottom(0, static_cast<int>(p.arm.y) + 10, p.width, height - 55); break;
        case Layout::WideAlt: p.name = juce::Rectangle<int>::leftTopRightBottom(3, static_cast<int>(trackTop) + 48, 21, static_cast<int>(p.effects.y) - 15); break;
        case Layout::Wide: case Layout::Wide2: case Layout::Wide3:
            p.name = juce::Rectangle<int>::leftTopRightBottom(2, p.meter.getY(), p.meter.getX() - 2, p.meter.getBottom());
            p.nameAtFoot = !o.namesOnTop;
            break;
        default: break;
    }
    return p;
}

/** O canal "C" (o atual): um medidor alto com a escala, a chave dos efeitos e o ponto de gravar. */
inline Plan currentPlan(Layout layout, int height, const PlanOptions& o) {
    const auto common = planOf(layout, height, o);
    Plan p;
    p.width = common.width;
    p.height = height;
    p.head = common.head;
    const float middle = static_cast<float>(p.width) * 0.5f;
    p.effects = {middle, common.effects.y};
    if (layout == Layout::Large) {
        const int foot = common.list.getY() - 6;
        p.meter = juce::Rectangle<int>::leftTopRightBottom(p.width / 2 - 13, 49, p.width / 2 + 13, foot);
        p.list = common.list;
        return p;
    }
    p.arm = {middle, common.arm.y};
    const bool compact = layout <= Layout::CompactAlt;
    const int top = p.head + (compact ? 4 : 5), foot = static_cast<int>(common.effects.y) - (layout == Layout::Wide || layout == Layout::WideAlt ? 17 : 16);
    const int half = compact ? 9 : 14;
    p.meter = juce::Rectangle<int>::leftTopRightBottom(p.width / 2 - half, top, p.width / 2 + half, foot);
    return p;
}

} // namespace mixer
