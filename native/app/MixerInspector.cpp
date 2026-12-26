#include "MixerInspector.hpp"
#include "Ask.hpp"
#include "Look.hpp"
#include "Prefs.hpp"

using mixer::Cap;
using theme::utf8;

namespace {
const juce::Colour kBody{0xff5f686d}, kSlotEdge{0xff4e575c}, kDim{0xff3c4449}, kText{0xffdde3e7}, kOrange{0xffffa84a}, kClock{0xff9ca2a6};
constexpr int kFirstRow = 32;

const char* pickupMark(zest::Pickup pickup) {
    constexpr const char* kMarks[] = {"EXT", "MIX", "FX", "EQ", "LVL", "POST"};
    return kMarks[static_cast<int>(pickup)];
}
/** "10ms / 441 smp" */
juce::String delayText(double seconds, double rate) {
    return juce::String(juce::roundToInt(seconds * 1000)) + "ms / " + juce::String(juce::roundToInt(seconds * rate)) + " smp";
}
} // namespace

MixerInspector::MixerInspector(Mixer& mixer) : mixer_(mixer) {
    setOpaque(true);
    setWantsKeyboardFocus(false);
}

// ---------------- medidas ----------------

PluginSlot* MixerInspector::slotAt(int place) const {
    auto& slots = insert().slots;
    if (place < 0 || place >= static_cast<int>(slots.size()) || slots[static_cast<size_t>(place)].empty()) return nullptr;
    return &slots[static_cast<size_t>(place)];
}
int MixerInspector::places() const { return juce::jlimit(1, zest::kSlots, juce::jmax(insert().places, static_cast<int>(insert().slots.size()))); }
int MixerInspector::pitch() const { return mixer_.o_.compactList ? juce::jlimit(19, 32, 19 + (getHeight() - 465) * 11 / 152) : juce::jlimit(19, 32, (getHeight() - 170) / 10); }
juce::Rectangle<int> MixerInspector::list() const {
    return juce::Rectangle<int>::leftTopRightBottom(1, kFirstRow, getWidth() - 1, juce::jmax(kFirstRow + 19, getHeight() - (mixer_.o_.equaliser ? 203 : 92)));
}
juce::Rectangle<int> MixerInspector::graph() const {
    if (mixer_.o_.equaliser) return {3, getHeight() - 195, mixer_.o_.eqFaders ? 145 : getWidth() - 7, 79};
    const int from = juce::jmax(90, 34 + juce::roundToInt(theme::Lines::get(theme::titles(), i18n::tr("Equalizador"), theme::Line::kLoose).width())); // o nome em português é mais comprido
    return {from, getHeight() - 86, 216 - from, 18};
}
float MixerInspector::hertzAt(float share) { return 7 + 136.4f * (std::exp(5 * share) - 1); }
float MixerInspector::shareOf(float hertz) { return std::log((juce::jmax(7.0f, hertz) - 7) / 136.4f + 1) / 5; }

int MixerInspector::bandAt(int x) const {
    const auto r = graph();
    const float at = static_cast<float>(x - r.getX()) / static_cast<float>(r.getWidth());
    int best = 0;
    for (int b = 1; b < zest::kEqBands; ++b)
        if (std::abs(shareOf(insert().eq[static_cast<size_t>(b)].frequency) - at) < std::abs(shareOf(insert().eq[static_cast<size_t>(best)].frequency) - at)) best = b;
    return best;
}

juce::Rectangle<int> MixerInspector::areaOf(const Spot& s) const {
    const int h = getHeight(), w = getWidth(), tall = pitch() - 1, top = rowTop(s.index), middle = top + tall / 2;
    const auto square = [](int x, int y, int size) { return juce::Rectangle<int>(size, size).withCentre({x, y}); };
    const bool open = mixer_.o_.equaliser, faders = open && mixer_.o_.eqFaders;
    const int band = 162 + 22 * s.index;
    switch (s.zone) {
        case Zone::Pickup: return {1, 3, 23, 24};
        case Zone::Input: return {26, 4, 160, 23};
        case Zone::InputClock: return square(202, 15, 21);
        case Zone::Arrow: return {1, top, 15, tall};
        case Zone::Name: return {16, top, 165, tall};
        case Zone::Mix: return square(191, middle, 18);
        case Zone::Lamp: return square(210, middle, 16);
        case Zone::Plus: return places() >= zest::kSlots && insert().freePlace() < 0 ? juce::Rectangle<int>() : juce::Rectangle<int>(50, rowTop(places()) + 2, 120, 22);
        case Zone::EqArrow: return {2, h - (open ? 104 : 87), 86, 20};
        case Zone::Graph: return graph();
        case Zone::Corner: return open ? juce::Rectangle<int>(graph().getRight() - 12, graph().getBottom() - 12, 11, 11) : juce::Rectangle<int>();
        case Zone::Gain: return faders ? juce::Rectangle<int>(band - 10, h - 199, 20, 86) : juce::Rectangle<int>();
        case Zone::Frequency: return faders ? square(band, h - 94, 18) : juce::Rectangle<int>();
        case Zone::Width: return faders ? square(band, h - 74, 16) : juce::Rectangle<int>();
        case Zone::Delay: return {2, h - 58, w - 4, 22};
        case Zone::Output: return {2, h - 27, w - 6, 23};
        case Zone::None: break;
    }
    return {};
}

MixerInspector::Spot MixerInspector::spotAt(juce::Point<int> p) const {
    for (const auto zone : {Zone::Pickup, Zone::Input, Zone::InputClock, Zone::Corner, Zone::Graph, Zone::EqArrow, Zone::Delay, Zone::Output})
        if (areaOf({zone, 0}).contains(p)) return {zone, 0};
    for (const auto zone : {Zone::Gain, Zone::Frequency, Zone::Width})
        for (int b = 0; b < zest::kEqBands; ++b)
            if (areaOf({zone, b}).contains(p)) return {zone, b};
    if (!list().contains(p)) return {};
    for (int i = first_; i < places(); ++i)
        for (const auto zone : {Zone::Arrow, Zone::Name, Zone::Mix, Zone::Lamp})
            if (areaOf({zone, i}).contains(p)) return {zone, i};
    return areaOf({Zone::Plus, 0}).contains(p) ? Spot{Zone::Plus, 0} : Spot{};
}

void MixerInspector::refresh() {
    const int fits = juce::jmax(1, (list().getHeight() - 26) / pitch());
    first_ = juce::jlimit(0, juce::jmax(0, places() - fits), first_);
    repaint();
}

// ---------------- desenho ----------------

void MixerInspector::paint(juce::Graphics& g) {
    g.fillAll(kBody);
    paintInput(g);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(list());
        paintSlots(g);
    }
    paintEqualiser(g);
    paintOutput(g);
}

/** Uma caixa de lista: escura, ou da cor do fundo quando não há o que escolher. */
void MixerInspector::paintBox(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool dark, bool lit) {
    const auto box = r.toFloat();
    g.setColour(juce::Colour(dark ? 0xff2e373c : 0xff4b5459));
    g.fillRoundedRectangle(box, 2.5f);
    g.setColour(juce::Colour(dark ? 0xff4e5357 : 0xff585f64));
    g.fillRoundedRectangle(box.reduced(1), 1.5f);
    g.setGradientFill({juce::Colour(dark ? 0xff34393d : 0xff4e555a), 0, box.getY(), juce::Colour(dark ? 0xff272c30 : 0xff495055), 0, box.getBottom(), false});
    g.fillRect(box.reduced(2));
    g.setColour(juce::Colour(lit ? 0xffffffff : dark ? 0xffbdc3c7 : 0xff838b90));
    g.setFont(theme::medium(11.2f));
    theme::drawText(g, text, r.withTrimmedLeft(5).withTrimmedRight(4), juce::Justification::centredLeft);
}

void MixerInspector::paintInput(juce::Graphics& g) {
    const auto& m = insert();
    const auto name = mixer_.host.inputName ? mixer_.host.inputName(mixer_.selected()) : juce::String();
    const bool any = name.isNotEmpty(), over = hovered_.zone == Zone::Pickup;
    const auto ink = m.armed && any ? kOrange : any || over ? juce::Colour(0xffd3d9dd) : juce::Colour(0xff50585d);
    theme::drawIcon(g, "input", juce::Rectangle<float>(16, 16).withCentre({12.5f, m.pickup == zest::Pickup::Eq && !any ? 13.0f : 11.0f}), ink, 16);
    if (any) {
        g.setColour(ink);
        theme::drawWords(g, theme::medium(8.4f), pickupMark(m.pickup), 12.5f, 27, juce::Justification::centredTop);
    }
    paintBox(g, areaOf({Zone::Input, 0}), any ? name : i18n::tr("(nenhuma)"), any, hovered_.zone == Zone::Input);
    if (mixer_.o_.inputLevels && any && mixer_.levelOf(mixer_.selected()) > 0) {
        const auto r = areaOf({Zone::Input, 0}).reduced(3);
        g.setColour(mixer::kGreen.withAlpha(0.75f));
        g.fillRect(r.getX(), r.getBottom() - 1, juce::roundToInt(static_cast<float>(r.getWidth()) * juce::jmin(1.0f, mixer::meterPlace(mixer_.levelOf(mixer_.selected())))), 1);
    }
    const bool clock = hovered_.zone == Zone::InputClock;
    const auto at = juce::Rectangle<float>(20, 20).withCentre({202.5f, 15.5f});
    if (clock) theme::drawHalo(g, at, juce::Colour(0xff6fb7ff));
    mixer::paintClock(g, at.getCentre(), 17, std::abs(m.inputDelay) > 1.0e-6 || clock ? juce::Colour(0xff6fb7ff) : kClock);
}

void MixerInspector::paintSlots(juce::Graphics& g) {
    const auto& m = insert();
    const int tall = pitch() - 1;
    const auto face = theme::names(!mixer_.o_.smallText);
    for (int i = first_; i < places(); ++i) {
        const auto* slot = slotAt(i);
        const int top = rowTop(i);
        if (top > list().getBottom()) break;
        const auto middle = static_cast<float>(top) + static_cast<float>(tall) / 2;
        const auto over = [&](Zone zone) { return hovered_ == Spot{zone, i}; };
        const float alpha = slot != nullptr && (!slot->on || !m.effectsOn) ? 0.5f : 1.0f;
        const juce::Rectangle<int> row(1, top, 183, tall);
        g.setColour(slot != nullptr ? juce::Colour(0xff363e43) : kSlotEdge);
        g.fillRect(row);
        const auto tint = slot != nullptr && slot->colour != 0 ? juce::Colour(slot->colour).withAlpha(1.0f).withMultipliedBrightness(0.6f) : juce::Colour(0xff4e565b);
        if (slot != nullptr) g.setGradientFill({tint.brighter(0.06f), 0, static_cast<float>(top), tint.darker(0.12f), 0, static_cast<float>(top + tall), false});
        else g.setColour(juce::Colour(0xff576065));
        g.fillRect(row.reduced(1));
        if (carried_ >= 0 && over_ == i) {
            g.setColour(kOrange);
            g.drawRect(row);
        }
        // a seta das opções
        const juce::Point<float> arrow(10, middle);
        if (over(Zone::Arrow)) theme::drawUnfolded(g, arrow, kOrange);
        else theme::drawIcon(g, "options", juce::Rectangle<float>(12, 12).withCentre(arrow), juce::Colour(0xffc2c8cc), 11);
        // o nome
        const bool window = slot != nullptr && mixer_.host.effectOpen && mixer_.host.effectOpen(slot->id);
        const int baseline = juce::roundToInt(middle + 4);
        if (slot != nullptr) {
            g.setColour((over(Zone::Name) || window ? juce::Colours::white : kText).withMultipliedAlpha(alpha));
            theme::Lines::fit(face, i18n::tr(slotName(*slot)), 160).draw(g, 19, static_cast<float>(baseline));
        } else {
            juce::Graphics::ScopedSaveState state(g);
            g.setColour(juce::Colour(over(Zone::Name) ? 0xffa7b0b5 : 0xff798287));
            g.addTransform(juce::AffineTransform::shear(-0.2f, 0).translated(19 + 0.2f * static_cast<float>(baseline), 0));
            theme::Lines::fit(face, i18n::tr("Efeito¦lugar") + " " + juce::String(i + 1), 160).draw(g, 0, static_cast<float>(baseline));
        }
        // a mistura
        const juce::Point<float> knob(191.5f, middle);
        const auto disc = [&](float d) { return juce::Rectangle<float>(d, d).withCentre(knob); };
        const float share = slot != nullptr ? slot->mix : 1.0f;
        g.setColour(juce::Colour(0xff434b50));
        g.fillEllipse(disc(17));
        juce::Path arc;
        arc.addCentredArc(knob.x, knob.y, 6.9f, 6.9f, 0, juce::MathConstants<float>::pi, juce::MathConstants<float>::pi * (1 + 2 * share), true);
        g.setColour((slot != nullptr ? juce::Colour(over(Zone::Mix) ? 0xffffffff : 0xffd8dfe3) : juce::Colour(0xff8a9398)).withMultipliedAlpha(alpha));
        g.strokePath(arc, juce::PathStrokeType(2));
        g.setGradientFill({juce::Colour(0xff5c656b), 0, middle - 5, juce::Colour(0xff363e44), 0, middle + 5, false});
        g.fillEllipse(disc(10));
        if (slot != nullptr && slot->locked) theme::drawIcon(g, "lock", juce::Rectangle<float>(12, 12).withCentre({210, middle}), slot->on ? mixer::kGreen : juce::Colour(0xff8d979c), 11);
        else theme::drawSmallLamp(g, {210, middle}, slot == nullptr || slot->on, mixer::kGreen, over(Zone::Lamp) ? 11.0f : 10.0f);
    }
    const auto plus = areaOf({Zone::Plus, 0});
    if (plus.isEmpty()) return;
    const bool over = hovered_.zone == Zone::Plus;
    if (over) {
        g.setColour(juce::Colour(0xffffbc40));
        g.drawRoundedRectangle(plus.toFloat().reduced(0.75f), 4, 1.5f);
    }
    theme::drawIcon(g, "plus", juce::Rectangle<float>(16, 16).withCentre({109.5f, plus.toFloat().getCentreY()}), over ? juce::Colour(0xffffbc40) : kText, 13);
}

void MixerInspector::paintCurve(juce::Graphics& g, juce::Rectangle<int> r, float perDecibel, bool whole) {
    const auto& eq = insert().eq;
    const float middle = static_cast<float>(r.getY()) + static_cast<float>(whole ? 39.5f : 9.0f), width = static_cast<float>(r.getWidth() - 2);
    g.setColour(juce::Colour(0xff565f64));
    for (int b = 0; b < zest::kEqBands; ++b) {
        const float x = static_cast<float>(r.getX()) + 1 + shareOf(eq[static_cast<size_t>(b)].frequency) * width;
        g.fillRect(std::round(x) - 1, static_cast<float>(r.getY() + 1), whole ? 2.0f : 1.0f, static_cast<float>(r.getHeight() - 2));
    }
    juce::Path line;
    for (int x = 1; x < r.getWidth() - 1; ++x) {
        const float y = middle - juce::jlimit(-20.0f, 20.0f, static_cast<float>(zest::eqLevel(eq, hertzAt(static_cast<float>(x) / width)))) * perDecibel;
        if (x == 1) line.startNewSubPath(static_cast<float>(r.getX()), y);
        else line.lineTo(static_cast<float>(r.getX() + x) + 0.5f, y);
    }
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(r);
    g.setColour(juce::Colour(whole ? 0xffbfc8cd : 0xff8a9398));
    g.strokePath(line, juce::PathStrokeType(whole ? 3.0f : 2.0f));
}

void MixerInspector::paintEqualiser(juce::Graphics& g) {
    const int h = getHeight();
    const bool open = mixer_.o_.equaliser, over = hovered_.zone == Zone::EqArrow;
    const auto r = graph();
    const float titleY = static_cast<float>(h - (open ? 94 : 77));
    juce::Path arrow;
    if (open) arrow.addTriangle(8, titleY - 2, 18, titleY - 2, 13, titleY + 3);
    else arrow.addTriangle(8, titleY + 3, 18, titleY + 3, 13, titleY - 2);
    const auto ink = over ? juce::Colour(0xffd3d9dd) : kDim;
    g.setColour(ink);
    g.fillPath(arrow);
    theme::drawWords(g, theme::titles(), i18n::tr("Equalizador"), 26, juce::roundToInt(titleY) + 4);
    g.setColour(juce::Colour(0xff3e474c));
    g.drawRect(r);
    paintCurve(g, r, open ? 2.17f : 0.42f, open);
    if (!open) return;

    const auto& eq = insert().eq;
    g.setFont(theme::font(8.4f));
    for (int b = 0; b < zest::kEqBands; ++b) { // o que mudou aparece escrito, uma faixa por linha
        const auto& band = eq[static_cast<size_t>(b)];
        if (std::abs(band.gain) < 0.05f) continue;
        const auto hertz = band.frequency < 1000 ? juce::String(juce::roundToInt(band.frequency)) + "Hz" : juce::String(band.frequency / 1000, 1) + "k";
        const int x = r.getX() + juce::jlimit(2, r.getWidth() - 48, juce::roundToInt(shareOf(band.frequency) * static_cast<float>(r.getWidth())) + 3);
        g.setColour(kText);
        theme::drawText(g, hertz + " " + juce::String(band.gain, 1), x, r.getY() + 2 + 10 * b, 60, 10, juce::Justification::centredLeft);
    }
    juce::Path corner;
    corner.addTriangle(static_cast<float>(r.getRight() - 2), static_cast<float>(r.getBottom() - 11), static_cast<float>(r.getRight() - 2), static_cast<float>(r.getBottom() - 2), static_cast<float>(r.getRight() - 11), static_cast<float>(r.getBottom() - 2));
    g.setColour(hovered_.zone == Zone::Corner ? kOrange : juce::Colour(0xff565f64));
    g.fillPath(corner);
    if (!mixer_.o_.eqFaders) return;

    const int top = h - 197, foot = h - 114, zero = h - 156;
    g.setColour(juce::Colour(0xff586166));
    for (const int x : {166, 176, 188, 198}) g.fillRect(x, top + 2, 4, foot - top - 4);
    g.setColour(juce::Colour(0xff3e474c));
    for (const int y : {top + 2, zero, foot - 3})
        for (const int x : {166, 188}) g.fillRect(x, y, y == zero ? 16 : 14, 1);
    for (int b = 0; b < zest::kEqBands; ++b) {
        const auto& band = eq[static_cast<size_t>(b)];
        const int x = 162 + 22 * b;
        const juce::Rectangle<int> track(x - 2, top, 4, foot - top);
        g.setColour(juce::Colour(0xff3e474c));
        g.fillRoundedRectangle(track.toFloat(), 1.5f);
        g.setColour(juce::Colour(0xff50595e));
        g.fillRect(track.reduced(1));
        const float at = static_cast<float>(zero) - band.gain * 1.72f;
        g.setColour(kOrange);
        g.fillRect(juce::Rectangle<float>::leftTopRightBottom(static_cast<float>(x - 1), juce::jmin(at, static_cast<float>(zero)), static_cast<float>(x + 1), juce::jmax(at, static_cast<float>(zero))));
        mixer::paintCap(g, {12, 17}, static_cast<float>(x), std::round(at) + 0.5f, Cap::Grey, 1, true);
        const auto knob = [&](Zone zone, float y, float size, float value) {
            theme::drawKnob(g, {static_cast<float>(x), y}, size, value, hovered_ == Spot{zone, b} ? kOrange : juce::Colour(0xffe3e9ec));
        };
        knob(Zone::Frequency, static_cast<float>(h - 94), 16, zest::eqTurn(band.frequency));
        knob(Zone::Width, static_cast<float>(h - 74), 14, band.width);
    }
    g.setColour(kDim); // os sinais de frequência e de largura
    for (const int x : {141, 143, 145}) g.fillRect(x, h - 96, 1, 4);
    g.fillRect(141, h - 92, 5, 1);
    juce::Path sides;
    sides.startNewSubPath(138, static_cast<float>(h - 74));
    sides.lineTo(148, static_cast<float>(h - 74));
    for (const float way : {-1.0f, 1.0f}) {
        sides.startNewSubPath(143 + way * 2.5f, static_cast<float>(h) - 76.5f);
        sides.lineTo(143 + way * 5, static_cast<float>(h - 74));
        sides.lineTo(143 + way * 2.5f, static_cast<float>(h) - 71.5f);
    }
    g.strokePath(sides, juce::PathStrokeType(1.2f));
}

void MixerInspector::paintOutput(juce::Graphics& g) {
    const int h = getHeight(), who = mixer_.selected();
    const auto& m = insert();
    const bool over = hovered_.zone == Zone::Delay, master = who == 0 || who == zest::kCurrent;
    const double waits = mixer_.host.latency ? mixer_.host.latency(who) : 0, all = m.delay + waits;
    const auto blue = juce::Colour(0xff6fb7ff);
    mixer::paintClock(g, {12.5f, static_cast<float>(h) - 47}, 17, std::abs(m.delay) > 1.0e-6 ? blue : waits > 1.0e-6 ? kOrange : kDim);
    g.setColour(over ? juce::Colours::white : kText);
    g.setFont(theme::medium(11.2f));
    theme::drawText(g, std::abs(all) < 1.0e-6 ? i18n::tr("(nenhum)") : delayText(all, mixer_.host.sampleRate ? mixer_.host.sampleRate() : 48000.0), 29, h - 58, 170, 21, juce::Justification::centredLeft);
    theme::drawIcon(g, "options", juce::Rectangle<float>(12, 12).withCentre({211, static_cast<float>(h) - 47}), over ? kOrange : juce::Colour(0xff949ca1), 9);
    const auto name = mixer_.host.outputName ? mixer_.host.outputName(who) : juce::String();
    theme::drawIcon(g, "output", juce::Rectangle<float>(21, 21).withCentre({12.5f, static_cast<float>(h) - 16}), name.isNotEmpty() ? juce::Colour(0xffd3d9dd) : kDim, 21);
    juce::ignoreUnused(master);
    paintBox(g, {26, h - 27, 190, 23}, name.isNotEmpty() ? name : i18n::tr("(nenhuma)"), true, hovered_.zone == Zone::Output);
}

// ---------------- mouse ----------------

void MixerInspector::menu(const std::function<void(MenuBuilder&)>& fill, juce::Point<int> at) {
    MenuBuilder m;
    fill(m);
    m.showAt(*this, at);
}

void MixerInspector::openEffect(int place) {
    if (const auto* slot = slotAt(place); slot != nullptr && mixer_.host.showEffect) {
        mixer_.host.showEffect(slot->id, !(mixer_.host.effectOpen && mixer_.host.effectOpen(slot->id)));
        repaint();
    }
}

void MixerInspector::putEffect(int place, PluginSlot effect) {
    const int id = effect.id;
    mixer_.edit([&] {
        auto& m = insert();
        if (place < static_cast<int>(m.slots.size()) && !m.slots[static_cast<size_t>(place)].empty()) mixer::removeEffect(mixer_.project_, mixer_.selected(), place);
        m.places = juce::jmax(m.places, place + 1);
        m.put(place, std::move(effect));
    });
    if (mixer_.host.showEffect) mixer_.host.showEffect(id, true);
}

/** Escolhe o efeito daquele lugar, no menu ou na janela cheia. `place` negativo: o primeiro vazio. */
void MixerInspector::pick(int place, bool window) {
    if (place < 0) place = insert().freePlace();
    if (place < 0) {
        mixer_.say(i18n::tr(utf8("Este canal já tem o máximo de efeitos")));
        return;
    }
    auto put = [safe = juce::Component::SafePointer<MixerInspector>(this), place, who = mixer_.selected()](PluginSlot effect) {
        if (safe != nullptr && safe->mixer_.selected() == who) safe->putEffect(place, std::move(effect));
    };
    if (window && mixer_.host.pickEffect) mixer_.host.pickEffect(std::move(put));
    else if (mixer_.host.fillEffects) menu([&](MenuBuilder& m) { mixer_.host.fillEffects(m, put); }, getMouseXYRelative());
}

void MixerInspector::mouseDown(const juce::MouseEvent& e) {
    mixer_.grabKeyboardFocus();
    const auto s = spotAt(e.getPosition());
    held_ = s;
    from_ = e.getPosition();
    right_ = e.mods.isPopupMenu();
    carried_ = over_ = -1;
    if (s.zone == Zone::Graph && mixer_.o_.equaliser) {
        held_.index = bandAt(e.x);
        const auto& band = insert().eq[static_cast<size_t>(held_.index)];
        eqFrom_ = {band.gain, right_ ? band.width : zest::eqTurn(band.frequency)};
        mixer_.grab(eqLink(zest::kStripEqGain, held_.index), Mixer::Drag::Dial, from_);
        return;
    }
    if (right_) {
        pressRight(s);
        return;
    }
    const bool reset = e.mods.isAltDown();
    const auto turn = [&](const MidiLink& link, float each) {
        mixer_.grab(link, Mixer::Drag::Dial, from_);
        if (each > 0) mixer_.drag_.each = each;
        if (!reset) return;
        mixer_.touch();
        mixer_.setControl(link, Mixer::defaultOf(link));
    };
    auto* slot = slotAt(s.index);
    switch (s.zone) {
        case Zone::Pickup: if (mixer_.host.fillPickup) menu([&](MenuBuilder& m) { mixer_.host.fillPickup(m, mixer_.selected()); }, {1, 27}); break;
        case Zone::Input: if (mixer_.host.fillInputs) menu([&](MenuBuilder& m) { mixer_.host.fillInputs(m, mixer_.selected()); }, {26, 27}); break;
        case Zone::InputClock: menu([&](MenuBuilder& m) { fillInputClock(m); }, e.getPosition()); break;
        case Zone::Arrow: menu([&](MenuBuilder& m) { fillSlot(m, s.index); }, {1, rowTop(s.index) + pitch() - 1}); break;
        case Zone::Mix: if (slot != nullptr) turn(Mixer::linkOf(*slot, zest::kSlotMix), 0); break;
        case Zone::Lamp:
            if (slot == nullptr) break;
            if (e.mods.isShiftDown()) mixer_.edit([&] { slot->locked = !slot->locked; });
            else mixer_.edit([&] { slot->on = !slot->on; });
            break;
        case Zone::Plus: pick(-1, e.mods.isShiftDown()); break;
        case Zone::EqArrow: mixer_.setOption("mixer.eq", !mixer_.o_.equaliser); break;
        case Zone::Graph: mixer_.setOption("mixer.eq", true); break;
        case Zone::Corner: mixer_.setOption("mixer.eq.faders", !mixer_.o_.eqFaders); break;
        case Zone::Gain: turn(eqLink(zest::kStripEqGain, s.index), 1 / 1.72f); break;
        case Zone::Frequency: turn(eqLink(zest::kStripEqFrequency, s.index), 0); break;
        case Zone::Width: turn(eqLink(zest::kStripEqWidth, s.index), 0); break;
        case Zone::Delay: menu([&](MenuBuilder& m) { mixer_.fillClock(m, mixer_.selected()); }, e.getPosition()); break;
        case Zone::Output: if (mixer_.host.fillOutputs) menu([&](MenuBuilder& m) { mixer_.host.fillOutputs(m, mixer_.selected()); }, {26, getHeight() - 4}); break;
        case Zone::Name: case Zone::None: break; // o nome responde quando o botão sobe, porque pode ser arrastado
    }
}

void MixerInspector::pressRight(const Spot& s) {
    const auto at = from_;
    const auto* slot = slotAt(s.index);
    const auto knob = [&](const MidiLink& link) { if (mixer_.host.fillControl) menu([&](MenuBuilder& m) { mixer_.host.fillControl(m, link); }, at); };
    switch (s.zone) {
        case Zone::Input: case Zone::Pickup: menu([&](MenuBuilder& m) { fillDevice(m, true); }, at); break;
        case Zone::Output: menu([&](MenuBuilder& m) { fillDevice(m, false); }, at); break;
        case Zone::InputClock: menu([&](MenuBuilder& m) { fillInputClock(m); }, at); break;
        case Zone::Delay: menu([&](MenuBuilder& m) { mixer_.fillClock(m, mixer_.selected()); }, at); break;
        case Zone::Arrow: menu([&](MenuBuilder& m) { fillSlot(m, s.index); }, at); break;
        case Zone::Name:
            if (slot != nullptr) openEffect(s.index);
            else pick(s.index, true);
            break;
        case Zone::Mix: if (slot != nullptr) knob(Mixer::linkOf(*slot, zest::kSlotMix)); break;
        case Zone::Lamp: if (slot != nullptr) menu([&](MenuBuilder& m) { fillLamp(m, s.index); }, at); break;
        case Zone::Plus: pick(-1, true); break;
        case Zone::Gain: knob(eqLink(zest::kStripEqGain, s.index)); break;
        case Zone::Frequency: knob(eqLink(zest::kStripEqFrequency, s.index)); break;
        case Zone::Width: knob(eqLink(zest::kStripEqWidth, s.index)); break;
        case Zone::EqArrow: if (mixer_.host.showEq) mixer_.host.showEq(mixer_.selected()); break;
        case Zone::Graph: case Zone::Corner: case Zone::None: break;
    }
}

void MixerInspector::mouseDrag(const juce::MouseEvent& e) {
    if (held_.zone == Zone::Graph && mixer_.o_.equaliser) {
        const auto by = e.getPosition() - from_;
        if (by.isOrigin() && !mixer_.drag_.started) return;
        mixer_.touch();
        mixer_.drag_.others.clear();
        const auto r = graph();
        mixer_.setControl(eqLink(zest::kStripEqGain, held_.index), eqFrom_[0] - static_cast<float>(by.y) / 2.17f);
        if (right_) mixer_.setControl(eqLink(zest::kStripEqWidth, held_.index), eqFrom_[1] + static_cast<float>(by.x) / static_cast<float>(r.getWidth()));
        else {
            const float share = shareOf(zest::eqFrequency(eqFrom_[1])) + static_cast<float>(by.x) / static_cast<float>(r.getWidth());
            mixer_.setControl(eqLink(zest::kStripEqFrequency, held_.index), zest::eqTurn(hertzAt(juce::jlimit(0.0f, 1.0f, share))));
        }
        repaint();
        return;
    }
    if (right_) return;
    if (held_.zone == Zone::Name) {
        if (slotAt(held_.index) == nullptr || (carried_ < 0 && e.getDistanceFromDragStart() < 5)) return;
        carried_ = held_.index;
        const int over = first_ + (e.y - list().getY()) / pitch();
        over_ = juce::jlimit(0, places() - 1, over);
        repaint();
        return;
    }
    mixer_.pull(e.getPosition(), e.mods);
    repaint();
}

void MixerInspector::mouseUp(const juce::MouseEvent& e) {
    const int from = carried_, to = over_;
    carried_ = over_ = -1;
    mixer_.release();
    if (from >= 0) {
        if (to >= 0 && to != from) mixer_.edit([&] { mixer::swapPlaces(mixer_.project_, mixer_.selected(), from, to); });
        repaint();
    } else if (held_.zone == Zone::Name && !right_ && spotAt(e.getPosition()) == held_) {
        if (slotAt(held_.index) != nullptr) openEffect(held_.index);
        else pick(held_.index, false);
    }
    held_ = {};
}

void MixerInspector::mouseMove(const juce::MouseEvent& e) {
    const auto now = spotAt(e.getPosition());
    if (now == hovered_) return;
    hovered_ = now;
    repaint();
}
void MixerInspector::mouseExit(const juce::MouseEvent&) {
    hovered_ = {};
    repaint();
}

void MixerInspector::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (std::abs(wheel.deltaY) < 0.001f) return;
    const bool up = (wheel.deltaY > 0) != wheel.isReversed;
    const auto s = spotAt(e.getPosition());
    const auto* slot = slotAt(s.index);
    switch (s.zone) {
        case Zone::Mix: if (slot != nullptr) mixer_.nudge(Mixer::linkOf(*slot, zest::kSlotMix), up, e.mods); break;
        case Zone::Gain: mixer_.nudge(eqLink(zest::kStripEqGain, s.index), up, e.mods); break;
        case Zone::Frequency: mixer_.nudge(eqLink(zest::kStripEqFrequency, s.index), up, e.mods); break;
        case Zone::Width: mixer_.nudge(eqLink(zest::kStripEqWidth, s.index), up, e.mods); break;
        case Zone::InputClock: mixer_.nudgeDelay(mixer_.selected(), true, up, e.mods); break;
        case Zone::Delay: mixer_.nudgeDelay(mixer_.selected(), false, up, e.mods); break;
        default:
            if (!list().contains(e.getPosition())) return;
            if (e.mods.isShiftDown() && slot != nullptr) {
                const int to = s.index + (up ? -1 : 1);
                if (to >= 0 && to < places()) mixer_.edit([&] { mixer::swapPlaces(mixer_.project_, mixer_.selected(), s.index, to); });
            } else {
                first_ += up ? -1 : 1;
                refresh();
            }
    }
    repaint();
}

juce::String MixerInspector::getTooltip() {
    const auto s = spotAt(getMouseXYRelative());
    const auto& m = insert();
    const auto number = juce::String(s.index + 1);
    const auto* slot = slotAt(s.index);
    const auto rate = mixer_.host.sampleRate ? mixer_.host.sampleRate() : 48000.0;
    bool other = true; // o botão direito também faz algo aqui
    juce::String hint;
    switch (s.zone) {
        case Zone::Pickup: hint = i18n::tr(utf8("O que entra na gravação de áudio")); break;
        case Zone::Input: hint = i18n::tr(utf8("Entrada de áudio")) + "\t" + (mixer_.host.inputName && mixer_.host.inputName(mixer_.selected()).isNotEmpty() ? mixer_.host.inputName(mixer_.selected()) : juce::String()); break;
        case Zone::InputClock: hint = i18n::tr("Atraso da entrada") + (std::abs(m.inputDelay) > 1.0e-6 ? "\t" + delayText(m.inputDelay, rate) : juce::String()); break;
        case Zone::Arrow: hint = i18n::tr(utf8("Opções do efeito #")).replace("#", number); break;
        case Zone::Name: hint = slot != nullptr ? i18n::tr(slotName(*slot)) : i18n::tr("Lugar de efeito #").replace("#", number); break;
        case Zone::Mix: hint = i18n::tr(utf8("Nível da mistura")) + ": " + juce::String(juce::roundToInt((slot != nullptr ? slot->mix : 1.0f) * 100)) + "%"; break;
        case Zone::Lamp: hint = i18n::tr(utf8("Ligar / só este")) + "\t(ctrl+)0..9"; break;
        case Zone::Plus: hint = i18n::tr(utf8("Pôr mais um efeito")) + "\tShift"; break;
        case Zone::EqArrow: hint = i18n::tr("Mostrar ou esconder o equalizador"); break;
        case Zone::Corner: hint = i18n::tr("Mostrar ou esconder os faders do equalizador"), other = false; break;
        case Zone::Graph: {
            const auto r = graph();
            const auto at = getMouseXYRelative().x - r.getX();
            hint = juce::String(juce::roundToInt(hertzAt(static_cast<float>(at) / static_cast<float>(r.getWidth())))) + "Hz\t" + i18n::tr("Ajustar a faixa #").replace("#", juce::String(bandAt(getMouseXYRelative().x) + 1));
            break;
        }
        case Zone::Gain: case Zone::Frequency: case Zone::Width: {
            const auto& band = m.eq[static_cast<size_t>(s.index)];
            const char* kinds[] = {"grave¦faixa", "sino¦faixa", "aguda¦faixa"};
            hint = i18n::tr("Faixa # do equalizador (@)").replace("#", number).replace("@", i18n::tr(kinds[s.index])) + " " + i18n::tr(utf8("nível")) + ": " + juce::String(band.gain, 1) + "dB / " + i18n::tr("freq") + ": "
                 + juce::String(juce::roundToInt(band.frequency)) + "Hz / " + i18n::tr("largura") + ": " + juce::String(band.width, 2);
            break;
        }
        case Zone::Delay: hint = i18n::tr("Atraso do canal"); break;
        case Zone::Output: hint = i18n::tr(utf8("Saída de áudio")); break;
        case Zone::None: other = false; break;
    }
    getProperties().set("menu", other);
    return hint;
}
