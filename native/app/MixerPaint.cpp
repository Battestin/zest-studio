// O desenho do mixer.
#include "Mixer.hpp"
#include "MixerInspector.hpp"

using mixer::Cap;
using mixer::Part;
using mixer::Tone;
using theme::utf8;

namespace {
const juce::Colour kEdge{0xff1d262b}, kBar{0xff2b3439}, kRim{0xff293237}, kMiddleRim{0xff242d32}, kInspectorRim{0xff323b40}, kFrame{0xff3f484d};

/** Uma linha de texto em pé, lida de baixo para cima; `foot`: encostada embaixo, ou no alto. */
void upright(juce::Graphics& g, const juce::Font& face, const juce::String& words, juce::Rectangle<int> r, float baseline, bool foot, int spare = 0) {
    const auto line = theme::Lines::fit(face, words, static_cast<float>(r.getHeight() - spare));
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi).translated(baseline, static_cast<float>(r.getBottom() - (foot ? 2 : 0))));
    line.draw(g, foot ? 0 : static_cast<float>(r.getHeight()) - line.width(), 0);
}
juce::Rectangle<float> around(juce::Point<float> c, float size) { return juce::Rectangle<float>(size, size).withCentre(c); }
} // namespace

Tone Mixer::toneOf(int insert) const {
    // o canal atual fica na cor do escolhido, porque é ele que se ouve ali
    const auto& from = insert == zest::kCurrent && selected() != zest::kCurrent ? insertAt(insert).colour != 0 ? insertAt(insert) : insertAt(selected()) : insertAt(insert);
    return Tone::of(insert == zest::kCurrent ? insertAt(insert).colour : from.colour, o_.colour, insert == selected());
}

void Mixer::paintRim(juce::Graphics& g, juce::Rectangle<int> r) const {
    const auto at = r.getTopLeft() + juce::Point<int>(1, 1); // onde começa o conteúdo
    const auto row = [&](juce::Rectangle<int> area, juce::Colour colour) {
        const auto part = area.expanded(1, 0).translated(at.x, 0).getIntersection({r.getX(), 0, r.getWidth(), 1});
        if (part.isEmpty()) return;
        g.setColour(colour);
        g.fillRect(part.withY(r.getY()));
        g.fillRect(part.withY(r.getBottom() - 1));
    };
    const auto side = [&](int x, juce::Colour colour) {
        g.setColour(colour);
        g.fillRect(x, r.getY(), 1, r.getHeight());
    };
    const auto& a = areas_;
    const bool inside = !a.inspector.isEmpty();
    side(r.getX(), inside && o_.left ? kInspectorRim : a.left.isEmpty() ? kEdge : kRim);
    side(r.getRight() - 1, inside && !o_.left ? kInspectorRim : a.right.isEmpty() ? kEdge : kRim);
    if (!a.left.isEmpty()) row(a.left, kRim);
    if (!a.right.isEmpty()) row(a.right, kRim);
    row(a.middle, kMiddleRim);
    row(a.leftSplit.reduced(1, 0), kEdge);
    row(a.rightSplit.reduced(1, 0), kEdge);
    if (inside) {
        row(a.inspector, kInspectorRim);
        const int gap = o_.left ? a.inspector.getRight() + 1 : a.inspector.getX() - 6;
        g.setColour(kFrame);
        for (const int y : {r.getY(), r.getBottom() - 1}) g.fillRect(at.x + gap, y, 5, 1);
    }
}

void Mixer::paint(juce::Graphics& g) {
    const auto clip = g.getClipBounds();
    const auto& a = areas_;
    const int h = getHeight();
    g.fillAll(mixer::kEmpty);
    for (const auto dock : {Dock::Left, Dock::Middle, Dock::Right}) {
        const auto area = areaOfDock(dock);
        if (area.isEmpty() || !area.expanded(1, 0).intersects(clip)) continue;
        g.setColour(dock == Dock::Middle ? kMiddleRim : kRim);
        g.fillRect(area.getX() - 1, 0, 1, h);
        g.fillRect(area.getRight(), 0, 1, h);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area);
        for (const auto& c : columns_[static_cast<size_t>(dock)]) {
            if (c.divider) paintDivider(g, c.x - kDivider);
            if (stripArea(c).intersects(clip)) paintStrip(g, c);
        }
    }
    paintSplitter(g, a.leftSplit);
    paintSplitter(g, a.rightSplit);
    if (!a.inspector.isEmpty()) {
        const int x = o_.left ? a.inspector.getRight() : a.inspector.getX() - 6;
        g.setColour(kFrame);
        g.fillRect(x, 0, 6, h);
        g.setColour(kInspectorRim);
        g.fillRect(o_.left ? x : x + 5, 0, 1, h);
        if (o_.left) {
            g.setColour(a.left.isEmpty() ? kEdge : kRim);
            g.fillRect(x + 6, 0, 1, h);
        }
    }
    if (!a.plus.isEmpty()) {
        const bool lit = hovered_.place == Spot::Plus, room = project_.strips < zest::kInserts - 1;
        if (lit && room) theme::drawHalo(g, a.plus.toFloat(), juce::Colour(0xffffbc40));
        theme::drawIcon(g, "plus", a.plus.toFloat(), lit && room ? juce::Colour(0xffffbc40) : juce::Colour(0xffb4bcc1).withAlpha(room ? 1.0f : 0.3f), 14);
    }
}

void Mixer::paintOverChildren(juce::Graphics& g) {
    if (o_.cables && selected() != 0 && selected() != zest::kCurrent) paintCables(g);
}

void Mixer::paintSplitter(juce::Graphics& g, juce::Rectangle<int> r) {
    g.setColour(kEdge);
    g.fillRect(r);
    const bool lit = (hovered_.place == Spot::LeftSplit && r == areas_.leftSplit) || (hovered_.place == Spot::RightSplit && r == areas_.rightSplit);
    g.setColour(lit ? kBar.brighter(0.12f) : kBar);
    g.fillRect(r.reduced(1, 0));
    g.setColour(lit ? juce::Colour(0xffffa84a) : kFrame);
    const int middle = juce::roundToInt(plan_.pan.at.y);
    for (const int by : {-4, 0, 4}) g.fillRect(r.getX() + 3, middle + by - 1, 2, 2);
}

void Mixer::paintDivider(juce::Graphics& g, int x) {
    static const juce::Image tile = [] {
        juce::Image image(juce::Image::RGB, 6, 2, true);
        const juce::uint32 colours[] = {0xff293237, 0xff2e363b, 0xff333d42, 0xff2e363b, 0xff333d42, 0xff293237};
        for (int i = 0; i < 6; ++i) {
            image.setPixelAt(i, 0, juce::Colour(colours[i]));
            image.setPixelAt(i, 1, juce::Colour(i == 0 || i == 5 ? colours[i] : colours[5 - i]));
        }
        return image;
    }();
    g.setTiledImageFill(tile, x, 0, 1);
    g.fillRect(x, 0, kDivider, getHeight());
}

void Mixer::paintStrip(juce::Graphics& g, const Column& c) {
    const auto& p = planFor(c.insert);
    const auto tone = toneOf(c.insert);
    juce::Graphics::ScopedSaveState state(g);
    if (!g.reduceClipRegion(stripArea(c))) return;
    g.setOrigin(c.x, 0);
    const int h = getHeight();
    g.setColour(tone.body);
    g.fillRect(0, p.head, p.width, h - p.head);
    if (p.well > 0) {
        juce::Path well;
        const float foot = static_cast<float>(p.well), wide = static_cast<float>(p.width);
        well.addRoundedRectangle(1, static_cast<float>(p.head), wide - 2, foot - static_cast<float>(p.head), 8, 8, false, false, true, true);
        g.setGradientFill({juce::Colours::transparentBlack, 0, static_cast<float>(p.head), juce::Colours::black.withAlpha(0.25f), 0, foot, false});
        g.fillPath(well);
    }
    if (o_.lines) {
        g.setColour(tone.by(-6));
        const int top = p.well > 0 ? p.well - 6 : p.head;
        g.fillRect(0, top, 1, h - top);
        g.fillRect(p.width - 1, top, 1, h - top);
    }
    if (c.insert == selected()) {
        g.setColour(tone.by(5));
        g.fillRect(1, p.head, p.width - 2, 1);
        g.fillRect(1, p.head, 1, h - p.head);
        g.fillRect(p.width - 2, p.head, 1, h - p.head);
    }
    paintHead(g, c, tone);
    paintName(g, c, tone);
    paintMeter(g, c, tone);
    if (g.getClipBounds().getHeight() <= p.meter.getHeight() + 2 && p.meter.expanded(1).contains(g.getClipBounds())) return; // só o medidor mudou
    if (!p.list.isEmpty()) paintList(g, c, tone);
    if (!p.track.isEmpty()) paintFader(g, c, tone);
    paintControls(g, c, tone);
    if (c.insert != zest::kCurrent) paintFoot(g, c, tone);
}

void Mixer::paintHead(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = planFor(c.insert);
    const auto& m = insertAt(c.insert);
    const bool main = c.insert == selected(), quiet = m.muted;
    const auto head = quiet ? tone.head.interpolatedWith(tone.body, 0.55f) : tone.head;
    g.setColour(head);
    g.fillRect(0, 0, p.width, p.head);
    g.setColour(theme::plus(head, 6));
    g.fillRect(0, 0, p.width, 1);
    if (main) mixer::paintHatch(g, {3, 1, p.width - 6, p.head - 1});
    const auto wide = static_cast<float>(p.width);
    const bool large = o_.layout == mixer::Layout::Large;
    const bool wordy = p.width >= 48; // cabem os nomes inteiros
    const auto number = c.insert == 0 ? wordy ? juce::String("Master") : juce::String("M") : c.insert == zest::kCurrent ? wordy ? i18n::tr(utf8("Atual¦canal")) : juce::String("C") : juce::String(c.insert);
    const auto ink = main || o_.alternative ? juce::Colours::white : tone.number();
    const auto face = theme::thin(15.4f);
    if (o_.alternative && main) {
        g.setColour(juce::Colours::white);
        g.drawRoundedRectangle(juce::Rectangle<float>(juce::jmin(wide - 2, theme::Line(theme::thin(15.4f), number).width() + 7), 14).withCentre({large ? 14.0f : wide / 2, 9}), 2, 1);
    }
    g.setColour(ink);
    theme::drawWords(g, wordy && c.insert % zest::kCurrent == 0 ? theme::narrow(12.6f) : face, number, large ? 5 : wide / 2, 15, large ? juce::Justification::left : juce::Justification::centredTop);
    if (m.icon.isNotEmpty() && p.head > 20) theme::drawIcon(g, m.icon, large ? juce::Rectangle<float>(wide - 24, 0, 20, 18) : juce::Rectangle<float>(0, 19, wide, 20), o_.alternative ? juce::Colours::white : tone.ink(), juce::jmin(18.0f, wide - 4));
}

void Mixer::paintName(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = planFor(c.insert);
    if (p.name.isEmpty()) return;
    const bool given = insertAt(c.insert).name.isNotEmpty(), main = c.insert == selected();
    const auto name = project_.insertName(c.insert);
    g.setColour(tone.ink().withAlpha(main ? (given ? 1.0f : 0.92f) : given ? 1.0f : insertAt(c.insert).colour != 0 ? 0.8f : 0.52f));
    if (!p.upright) {
        g.setFont(theme::names(true));
        theme::Lines::fit(theme::names(true), name, static_cast<float>(p.name.getWidth())).draw(g, static_cast<float>(p.name.getX()), 31);
        return;
    }
    upright(g, theme::names(true).withHorizontalScale(0.955f), name, p.name, static_cast<float>(p.name.getCentreX()) + 5, p.nameAtFoot, p.name.getY() == p.head ? 9 : 0); // encostado na cabeça, sobra um respiro
}

void Mixer::paintMeter(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = planFor(c.insert);
    const bool current = c.insert == zest::kCurrent, picked = !current && std::binary_search(chosen_.begin(), chosen_.end(), c.insert);
    const auto& s = shown_[static_cast<size_t>(c.insert)];
    const auto inside = p.meter.reduced(2);
    if (picked) {
        g.setColour(mixer::kGreen);
        g.fillRoundedRectangle(p.meter.expanded(1, 2).toFloat(), 1.5f);
    }
    mixer::paintWell(g, p.meter, tone, !current && !o_.waves);
    if (picked) {
        g.setColour(juce::Colour(0xff2e3f2b));
        g.drawRect(p.meter);
    }
    if (o_.waves && !current) {
        if (const auto found = history_.find(c.insert); found != history_.end()) {
            juce::RectangleList<float> rows;
            const float middle = inside.toFloat().getCentreX();
            int y = inside.getY();
            for (const float v : found->second) {
                if (y >= inside.getBottom()) break;
                const float half = juce::jmin(1.0f, v) * static_cast<float>(inside.getWidth()) / 2;
                if (half > 0.2f) rows.addWithoutMerging({middle - half, static_cast<float>(y), half * 2, 1});
                ++y;
            }
            g.setColour(picked ? mixer::kGreen : tone.ink().withAlpha(0.8f));
            g.fillRectList(rows);
        }
        return;
    }
    if (s.level() > 0 || s.peak > 0.003f) mixer::paintLevels(g, inside, s.left, s.right, s.peak, picked, current);
    if (current) paintScale(g, p.meter);
}

/** As marcas em dB do canal atual: a letra encolhe quando elas se aproximam, até sobrarem só os riscos. */
void Mixer::paintScale(juce::Graphics& g, juce::Rectangle<int> meter) {
    const auto inside = meter.reduced(2);
    const auto yFor = [&](int db) { return static_cast<float>(inside.getBottom()) - mixer::meterPlace(std::pow(10.0f, static_cast<float>(db) / 20)) * static_cast<float>(inside.getHeight() + 2); };
    const float middle = meter.toFloat().getCentreX(), reach = static_cast<float>(juce::jmin(16, meter.getWidth() - 6)) / 2;
    float before = yFor(6);
    for (int db = 3; db > -60; db -= 3) {
        const float y = yFor(db), room = y - before;
        before = y;
        if (y > static_cast<float>(inside.getBottom()) - 4) break;
        g.setColour(juce::Colour(0xff30393e));
        g.fillRect(middle - reach, std::round(y), reach * 2, 1.0f);
        if (room < 10) continue;
        const bool small = room < 18.5f;
        g.setColour(juce::Colour(0xff838b8f));
        theme::drawWords(g, small ? theme::font(8.4f) : theme::narrow(12.0f), juce::String(std::abs(db)), middle, juce::roundToInt(y) - 2, juce::Justification::centredTop);
    }
}

void Mixer::paintControls(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = planFor(c.insert);
    const auto& m = insertAt(c.insert);
    const auto over = [&](Part part) { return hot(c.insert, part); };
    if (!p.lamp.isOrigin()) {
        if (m.locked) theme::drawIcon(g, "lock", around(p.lamp, 12), m.muted ? juce::Colour(0xff8d979c) : juce::Colour(0xff86d51f), 11);
        else theme::drawSmallLamp(g, p.lamp, !m.muted, mixer::kGreen, p.smallLamp ? 10.0f : 12.0f);
        if (over(Part::Lamp)) {
            g.setColour(juce::Colours::white.withAlpha(0.35f));
            g.drawEllipse(around(p.lamp, p.smallLamp ? 11.0f : 13.0f), 1);
        }
    }
    if (p.pan.ring > 0) mixer::paintBalance(g, p.pan, tone, m.pan, mixer::kPanLeft, mixer::kPanRight, over(Part::Pan));
    const auto boxed = [&](juce::Point<float> at, juce::Point<float> size, juce::Colour colour) {
        g.setColour(colour);
        g.drawRoundedRectangle(juce::Rectangle<float>(size.x, size.y).withCentre(at).reduced(0.75f), 3.5f, 1.5f);
    };
    const auto glyph = [&](Part part, juce::Point<float> at, const char* icon, bool on, float size) {
        if (at.isOrigin()) return;
        const auto ink = on ? mixer::kFx : over(part) ? juce::Colours::white : mixer::kGlyph;
        if (over(part)) boxed(at, {18, 18}, juce::Colour(0xff8f989d));
        if (part == Part::Swap) mixer::paintSwap(g, at, ink);
        else theme::drawIcon(g, icon, around(at, 16), ink, size);
    };
    glyph(Part::Phase, p.phase, "invert", m.invert, 14);
    glyph(Part::Swap, p.swap, "swap", m.swap, 14);
    if (p.separation.ring > 0) mixer::paintBalance(g, p.separation, tone, m.separation, mixer::kSeparated, mixer::kMerged, over(Part::Separation));
    if (!p.effects.isOrigin()) {
        const bool any = m.hasEffects(), lit = any && m.effectsOn;
        const auto ink = lit ? mixer::kFx : any ? mixer::kGlyph : tone.by(38);
        if (over(Part::Effects)) boxed(p.effects, {18, 22}, juce::Colour(0xffffa84a));
        mixer::paintSocket(g, p.effects.translated(0, 0.5f), over(Part::Effects) ? ink.brighter(0.3f) : ink);
    }
    if (!p.clock.isOrigin()) {
        const double waits = host.latency ? host.latency(c.insert) : 0;
        const auto ink = std::abs(m.delay) > 1.0e-6 ? juce::Colour(0xff6fb7ff) : waits > 1.0e-6 ? mixer::kFx : over(Part::Clock) ? juce::Colours::white : mixer::kGlyph;
        if (over(Part::Clock)) boxed(p.clock, {18, 18}, juce::Colour(0xff8f989d));
        mixer::paintClock(g, p.clock, 12, ink);
    }
    if (!p.arm.isOrigin()) {
        if (m.armed) {
            g.setColour(juce::Colour(0xffff6240));
            g.drawEllipse(around(p.arm, 7), 2);
        } else {
            g.setColour(over(Part::Arm) ? juce::Colours::white : mixer::kGlyph);
            g.fillEllipse(around(p.arm, 6));
        }
        if (over(Part::Arm)) g.drawEllipse(around(p.arm, 11), 1);
    }
}

void Mixer::paintFader(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = plan_;
    const auto& m = insertAt(c.insert);
    const bool picked = std::binary_search(chosen_.begin(), chosen_.end(), c.insert);
    const auto cap = picked ? Cap::Green : m.armed ? Cap::Orange : Cap::Grey;
    const auto t = p.track;
    const int zero = juce::roundToInt(p.capY(1)), side = p.wing;
    const auto rowOf = [&](float knob) { return static_cast<int>(p.capY(knob * 1.25f)); };
    const int last = rowOf(0.272f);
    g.setColour(tone.by(-4)); // as faixas ao lado, do 0 dB para baixo
    g.fillRect(t.getX() - 2 - side, zero, side, last - zero);
    g.fillRect(t.getRight() + 2, zero, side, last - zero);
    g.setColour(tone.by(-19));
    for (const float at : {0.598f, 0.418f, 0.272f}) {
        g.fillRect(t.getX() - 2 - side, rowOf(at), side, 1);
        g.fillRect(t.getRight() + 2, rowOf(at), side, 1);
    }
    g.fillRect(t.getCentreX() - p.cap.x / 2 - side, zero, p.cap.x + side * 2, 1);
    g.setColour(tone.by(-19));
    g.fillRoundedRectangle(t.toFloat(), 1.5f);
    g.setColour(tone.by(-7));
    g.fillRect(t.reduced(1));
    const float knob = zest::volumeKnob(m.volume), y = p.capY(knob);
    if (cap != Cap::Grey) {
        const auto lit = juce::Rectangle<int>::leftTopRightBottom(t.getX(), juce::roundToInt(y), t.getRight(), t.getBottom());
        g.setColour(juce::Colour(0xff283237));
        g.fillRect(lit);
        g.setColour(juce::Colour(cap == Cap::Green ? 0xff8dbc4a : 0xffb4842a));
        g.fillRect(lit.reduced(1, 0).withTrimmedBottom(1));
    }
    mixer::paintCap(g, p.cap, static_cast<float>(t.getCentreX()), std::round(y) + 0.5f, cap, m.muted ? 0.55f : 1.0f);
    if (p.dbText && std::abs(knob - 1) > 0.002f) {
        g.setColour(tone.ink().withAlpha(0.75f));
        const auto text = m.volume <= 0.00001f ? juce::String("-INF") : juce::String(20 * std::log10(m.volume), 1);
        theme::drawWords(g, theme::medium(8.4f, 1.125f), text, static_cast<float>(p.width) / 2, t.getY() - 8, juce::Justification::centredTop);
    }
}

/** Os dez primeiros efeitos, só na maior das disposições. */
void Mixer::paintList(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = planFor(c.insert);
    const auto& m = insertAt(c.insert);
    for (int i = 0; i < p.rows(); ++i) {
        const juce::Rectangle<int> row(p.list.getX(), p.list.getY() + i * mixer::Plan::kRow, p.list.getWidth(), mixer::Plan::kRow - 1);
        const auto* slot = i < static_cast<int>(m.slots.size()) && !m.slots[static_cast<size_t>(i)].empty() ? &m.slots[static_cast<size_t>(i)] : nullptr;
        g.setColour(tone.by(slot != nullptr ? 8 : -5));
        g.fillRect(row);
        if (slot == nullptr) continue;
        g.setColour(tone.ink().withAlpha(slot->on && m.effectsOn ? 1.0f : 0.45f));
        theme::Lines::fit(theme::names(false), i18n::tr(slotName(*slot)), static_cast<float>(row.getWidth() - 4)).draw(g, static_cast<float>(row.getX() + 2), static_cast<float>(row.getBottom() - 4));
    }
}

/** O pé: a seta do canal escolhido e, nos outros, o que ele manda ou pode mandar para lá. */
void Mixer::paintFoot(juce::Graphics& g, const Column& c, const Tone& tone) {
    const auto& p = plan_;
    const int from = selected();
    if (c.insert == from) {
        if (c.insert == 0) mixer::paintUp(g, p.arrow, mixer::kGlyph.withAlpha(0.35f), false);
        else theme::drawIcon(g, "senddown", around(p.arrow.translated(0, 1.5f), 16), mixer::kGreen, 16);
        return;
    }
    const auto* route = from == zest::kCurrent ? nullptr : insertAt(from).routeTo(c.insert);
    const bool lit = hot(c.insert, Part::Send), up = hot(c.insert, Part::Caret);
    if (route != nullptr) {
        const float share = juce::jlimit(0.0f, 1.0f, zest::volumeKnob(route->level) * 0.8f);
        mixer::paintSend(g, p.send, tone, share, lit);
        juce::Path caret;
        caret.startNewSubPath(p.caret.translated(-4, 2.5f));
        caret.quadraticTo(p.caret.translated(-1.8f, -1.2f), p.caret.translated(0, -1.8f));
        caret.quadraticTo(p.caret.translated(1.8f, -1.2f), p.caret.translated(4, 2.5f));
        caret.quadraticTo(p.caret.translated(0, 0.6f), p.caret.translated(-4, 2.5f));
        g.setColour(mixer::kGreen);
        g.fillPath(caret);
        if (up) {
            const auto ring = p.send.area().toFloat().expanded(2);
            juce::Path house;
            house.addRoundedRectangle(ring.withTop(p.caret.y - 6), 9);
            g.strokePath(house, juce::PathStrokeType(1.5f));
        }
        return;
    }
    const bool can = from != 0 && from != zest::kCurrent && mixer::canReach(project_, from, c.insert);
    if (lit && can) {
        g.setColour(mixer::kGreen);
        g.drawRoundedRectangle(juce::Rectangle<float>(static_cast<float>(juce::jmin(p.width - 2, 30)), 24).withCentre(p.arrow).reduced(0.75f), 4, 1.5f);
    }
    mixer::paintUp(g, p.arrow, lit && can ? mixer::kGreen : can ? juce::Colour(0xffb1b9be) : mixer::kGlyph.withAlpha(0.3f), can);
}

/** Os cabos que saem do canal escolhido: penduram até os vizinhos e somem embaixo quando o outro está longe ou noutro painel. */
void Mixer::paintCables(juce::Graphics& g) {
    const auto* from = columnOf(selected());
    if (from == nullptr) return;
    const auto h = static_cast<float>(getHeight());
    const auto dockOf = [this](int insert) {
        for (size_t d = 0; d < columns_.size(); ++d)
            for (const auto& c : columns_[d])
                if (c.insert == insert) return static_cast<int>(d);
        return -1;
    };
    const int home = dockOf(selected());
    const auto at = [this](const Column& c) { return static_cast<float>(c.x); };
    const juce::Point<float> out(at(*from) + plan_.arrow.x, plan_.arrow.y + 12);
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(getLocalBounds().withTrimmedRight(o_.inspector && !o_.left ? kInspector + 6 : 0).withTrimmedLeft(o_.inspector && o_.left ? kInspector + 6 : 0));
    int order = 0;
    for (const auto& r : insertAt(selected()).routes) {
        const auto* to = columnOf(r.to);
        const float knob = zest::volumeKnob(r.level);
        g.setColour(mixer::kGreen.withAlpha(r.level <= 0.00001f ? 0.45f : 0.55f + 0.45f * juce::jmin(1.0f, knob)));
        const juce::PathStrokeType pen(r.level <= 0.00001f ? 1.6f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        const float target = to != nullptr ? at(*to) + plan_.send.at.x : r.to < selected() || r.to == 0 ? -1.0e4f : 1.0e4f;
        const float way = target < out.x ? -1.0f : 1.0f, foot = plan_.send.at.y + static_cast<float>(plan_.send.ring) / 2;
        juce::Path cable;
        cable.startNewSubPath(out);
        if (to != nullptr && dockOf(r.to) == home) {
            cable.cubicTo(out.x, h + 8, target, h + 8, target, foot);
            g.strokePath(cable, pen);
        } else {
            const float reach = 9.0f + 5.0f * static_cast<float>(order);
            cable.cubicTo(out.x, out.y + (h - out.y) * 0.6f, out.x + way * reach, h - (h - out.y) * 0.5f, out.x + way * reach, h + 2);
            g.strokePath(cable, pen);
            if (to != nullptr) {
                juce::Path end;
                end.startNewSubPath(target, foot);
                end.cubicTo(target, foot + (h - foot) * 0.6f, target - way * 14, h - (h - foot) * 0.5f, target - way * 14, h + 2);
                g.strokePath(end, pen);
            }
        }
        ++order;
    }
}
