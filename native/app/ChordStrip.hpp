// A régua e os blocos da janela da progressão de acordes: cada bloco mostra as notas do acorde, o nome e os botões dele.
#pragma once
#include "Parts.hpp"
#include "Progression.hpp"
#include "Scales.hpp"
#include <set>

class ChordStrip final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kRuler = 40, kBlocks = 143, kBar = 20;
    explicit ChordStrip(progression::Song& song) : song_(song) { setWantsKeyboardFocus(false); }

    // ---------------- o que a janela diz ----------------
    std::set<int> picked;
    float snap = 4, bar = 16, beat = 4; // em passos; 0: sem encaixe
    bool relative = false, swapping = false;
    int learning = -1; // o bloco que espera o acorde do teclado
    void setNotes(edit::Notes notes, std::vector<int> owner, int channel) {
        notes_ = std::move(notes);
        owner_ = std::move(owner);
        channel_ = channel;
        setStart(start_);
        repaint();
    }
    void setHead(float step) {
        if (juce::approximatelyEqual(step, head_)) return;
        head_ = step;
        repaint(0, 0, getWidth(), kRuler + kBlocks);
    }

    // ---------------- o que ele avisa ----------------
    std::function<void(bool done)> onChanged; // `done`: a mudança acabou
    std::function<void()> onPicked;
    std::function<void(MenuBuilder&, int)> fillChord; // o botão direito num bloco...
    std::function<void(MenuBuilder&)> fillScale;      // ...e na aba da escala
    std::function<void(int)> onAlternatives, onAgain, onHear, onPassing;
    std::function<void(int, int)> onTurn, onShift;
    std::function<void(float)> onNew, onSeek;

    // ---------------- a parte à vista ----------------
    float whole() const { return juce::jmax(song_.end() + bar, 1.0f); }
    void setStart(float step) {
        start_ = juce::jlimit(0.0f, juce::jmax(0.0f, whole() - seen()), step);
        repaint();
    }
    void zoom(float times, float x) {
        const float under = stepAt(x);
        scale_ = juce::jlimit(1.0f, 120.0f, scale_ * times);
        setStart(under - x / scale_);
    }
    /** Todos à vista; de novo, volta ao tamanho de antes. */
    void zoomAll() {
        const float fit = juce::jlimit(1.0f, 120.0f, static_cast<float>(getWidth()) / juce::jmax(1.0f, song_.end()));
        if (std::abs(fit - scale_) < 0.001f && start_ < 0.001f) scale_ = kUsual * 16 / bar;
        else scale_ = fit;
        setStart(0);
    }
    juce::Rectangle<int> areaOf(int index) const {
        const auto& b = song_.blocks[static_cast<size_t>(index)];
        const int left = juce::roundToInt(xOf(b.start)), right = juce::roundToInt(xOf(b.end()));
        return {left, kRuler, right - left, kBlocks};
    }
    enum Part { None, Ruler, Tab, Body, Edge, Lock, Up, Down, Again, More, Bass, Bar };
    /** O centro de um botão do bloco. */
    juce::Point<int> spotOf(int index, Part part) const {
        const auto r = areaOf(index);
        switch (part) {
            case Lock: return {r.getX() + 13, r.getY() + 13};
            case Up: return {r.getRight() - 18, r.getY() + 9};
            case Down: return {r.getRight() - 18, r.getY() + 17};
            case Again: return {r.getX() + 13, r.getBottom() - 11};
            case More: return {r.getCentreX() + 1, r.getBottom() - 11};
            case Bass: return {r.getRight() - 12, r.getBottom() - 11};
            case Edge: return {r.getRight() - 1, r.getCentreY()};
            default: return r.getCentre().translated(0, 30);
        }
    }

    void paint(juce::Graphics& g) override {
        paintRuler(g);
        g.setColour(juce::Colour(0xff3f484d));
        g.fillRect(0, kRuler, getWidth(), kBlocks);
        for (int i = 0; i < static_cast<int>(song_.blocks.size()); ++i) paintBlock(g, i);
        if (picking_) {
            const auto r = juce::Rectangle<float>(pressed_, mouse_.toFloat());
            g.setColour(juce::Colour(0x30a6e02a));
            g.fillRect(r);
            g.setColour(juce::Colour(0xffa6e02a));
            g.drawRect(r, 1);
        }
        if (head_ >= 0) {
            g.setColour(juce::Colour(0xffb5f43c));
            g.fillRect(xOf(head_), static_cast<float>(kRuler), 2.0f, static_cast<float>(kBlocks));
        }
        paintBar(g);
    }

    juce::String getTooltip() override {
        const auto [part, index] = at(getMouseXYRelative());
        const auto say = [](const char* text) { return i18n::tr(theme::utf8(text)); };
        const auto name = index >= 0 ? progression::nameOf(song_.blocks[static_cast<size_t>(index)], song_.key, relative) : juce::String();
        switch (part) {
            case Tab: return say("Tônica e escala (botão direito)");
            case Ruler: return say("Mudar o ponto de tocar");
            case Lock: return say("Trancar o acorde");
            case Up: case Down: return say("Inverter o acorde (Shift+roda)");
            case Again: return say("Refazer este acorde");
            case More: return say("Mostrar alternativas para o acorde");
            case Bass: return say("Nota do baixo");
            case Edge: return say("Mudar o tamanho (Shift mexe no começo do próximo)");
            case Body: return name + "\t" + say("Alt + direito: ouvir");
            default: return {};
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {
        mouse_ = e.getPosition();
        const auto part = at(e.getPosition()).first;
        setMouseCursor(part == Edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
    void mouseExit(const juce::MouseEvent&) override {
        mouse_ = {-1, -1};
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override {
        pressed_ = e.position;
        mouse_ = e.getPosition();
        const auto [part, index] = at(e.getPosition());
        held_ = None;
        hold_ = index;
        moved_ = false;
        if (e.mods.isPopupMenu()) return pressRight(e, part, index);
        if (part == Bar) return pressBar(e.position.x);
        if (part == Tab) return showScale();
        if (part == Ruler) {
            held_ = Ruler;
            return seek(e.position.x);
        }
        if (e.mods.isCommandDown()) {
            picking_ = true;
            if (index >= 0) toggle(index);
            return;
        }
        if (index < 0) {
            picked.clear();
            return call(onPicked);
        }
        auto& b = song_.blocks[static_cast<size_t>(index)];
        if (part != Edge && picked.count(index) == 0) picked = {index}, call(onPicked);
        switch (part) {
            case Lock: b.locked = !b.locked; return changed();
            case Bass: b.bass = !b.bass; return changed();
            case Up: return onTurn ? onTurn(index, 1) : void();
            case Down: return onTurn ? onTurn(index, -1) : void();
            case Again: return onAgain ? onAgain(index) : void();
            case More: return onAlternatives ? onAlternatives(index) : void();
            default: break;
        }
        held_ = part;
        before_ = song_;
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        mouse_ = e.getPosition();
        if (picking_) {
            const juce::Range<float> range = juce::Range<float>::between(stepAt(pressed_.x), stepAt(e.position.x));
            if (e.getDistanceFromDragStart() > 3) {
                picked.clear();
                for (int i = 0; i < static_cast<int>(song_.blocks.size()); ++i)
                    if (song_.blocks[static_cast<size_t>(i)].end() > range.getStart() && song_.blocks[static_cast<size_t>(i)].start < range.getEnd()) picked.insert(i);
                call(onPicked);
            }
            return repaint();
        }
        if (held_ == Ruler) return seek(e.position.x);
        if (held_ == Bar) return setStart(from_ + (e.position.x - pressed_.x) * whole() / trackWidth());
        if ((held_ != Body && held_ != Edge) || (!moved_ && e.getDistanceFromDragStart() < 4)) return;
        moved_ = true;
        const auto grid = [&](float step) { return snap > 0 && !e.mods.isAltDown() ? std::round(step / snap) * snap : step; };
        const auto was = static_cast<size_t>(hold_);
        const float by = (e.position.x - pressed_.x) / scale_;
        const int target = held_ == Body && swapping ? at(e.getPosition()).second : -1;
        song_ = before_;
        if (held_ == Edge) progression::resize(song_, hold_, grid(before_.blocks[was].end() + by) - before_.blocks[was].start, e.mods.isShiftDown());
        else if (!swapping) progression::slide(song_, hold_, grid(before_.blocks[was].start + by) - before_.blocks[was].start);
        else if (target >= 0 && target != hold_) progression::swap(song_, hold_, target), picked = {target};
        else picked = {hold_};
        if (onChanged) onChanged(false);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        picking_ = false;
        if (moved_) changed();
        else if (held_ == Body && !e.mods.isAnyModifierKeyDown() && picked.size() > 1) picked = {hold_}, call(onPicked);
        held_ = None;
        repaint();
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        const auto [part, index] = at(e.getPosition());
        if (e.mods.isPopupMenu() || e.getPosition().y < kRuler || e.getPosition().y >= kRuler + kBlocks) return;
        if (index < 0) return onNew ? onNew(stepAt(e.position.x)) : void();
        if (part != Body) return;
        if (e.mods.isShiftDown()) return onPassing ? onPassing(index) : void();
        if (onAlternatives) onAlternatives(index);
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const float by = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX;
        if (std::abs(by) < 0.001f) return;
        const int index = at(e.getPosition()).second, way = by > 0 ? 1 : -1;
        if (e.mods.isCommandDown()) return zoom(std::pow(1.25f, static_cast<float>(way)), e.position.x);
        if (e.mods.isShiftDown() && index >= 0) return onTurn ? onTurn(index, way) : void();
        if (e.mods.isAltDown() && index >= 0) return onShift ? onShift(index, way) : void();
        setStart(start_ - by * seen() * 0.4f);
    }

private:
    static constexpr float kUsual = 174.5f / 16; // pixels por passo
    static constexpr float kLeft = 20;           // o ‹ e o › da barra
    float seen() const { return static_cast<float>(getWidth()) / scale_; }
    float xOf(float step) const { return (step - start_) * scale_; }
    float stepAt(float x) const { return juce::jmax(0.0f, start_ + x / scale_); }
    float trackWidth() const { return static_cast<float>(getWidth()) - 2 * kLeft; }
    static void call(const std::function<void()>& f) { if (f) f(); }
    void changed() { if (onChanged) onChanged(true); }
    void toggle(int index) {
        if (picked.erase(index) == 0) picked.insert(index);
        call(onPicked);
        repaint();
    }
    void seek(float x) {
        const float step = stepAt(x);
        if (onSeek) onSeek(snap > 0 ? std::floor(step / snap) * snap : step);
    }
    void pressRight(const juce::MouseEvent& e, Part part, int index) {
        if (part == Tab) return showScale();
        if (e.mods.isCommandDown()) return zoomAll();
        if (index < 0) return;
        if (e.mods.isAltDown()) return onHear ? onHear(index) : void();
        if (picked.count(index) == 0) picked = {index}, call(onPicked);
        repaint();
        if (!fillChord) return;
        MenuBuilder m;
        fillChord(m, index);
        m.show();
    }
    void showScale() {
        if (!fillScale) return;
        MenuBuilder m;
        fillScale(m);
        m.show();
    }
    juce::Rectangle<float> thumb() const {
        const float track = trackWidth(), all = juce::jmax(whole(), start_ + seen());
        return {kLeft + track * start_ / all, static_cast<float>(kRuler + kBlocks), juce::jmax(16.0f, track * juce::jmin(1.0f, seen() / all)), static_cast<float>(kBar)};
    }
    void pressBar(float x) {
        const auto t = thumb();
        if (x < kLeft) return setStart(start_ - bar);
        if (x > static_cast<float>(getWidth()) - kLeft) return setStart(start_ + bar);
        if (!t.contains(x, t.getCentreY())) return setStart(start_ + (x < t.getX() ? -seen() : seen()));
        held_ = Bar;
        from_ = start_;
    }
    int tabWidth() const { return tab_; }
    std::pair<Part, int> at(juce::Point<int> p) const {
        if (p.y >= kRuler + kBlocks) return {Bar, -1};
        if (p.y < kRuler) return {p.y >= 22 && p.x < tabWidth() ? Tab : Ruler, -1};
        int found = -1;
        for (int i = 0; i < static_cast<int>(song_.blocks.size()); ++i) {
            const auto r = areaOf(i);
            if (std::abs(p.x - (r.getRight() - 1)) <= 3 && (p.x < r.getRight() || i + 1 >= static_cast<int>(song_.blocks.size()) || areaOf(i + 1).getX() <= p.x)) return {Edge, i};
            if (r.contains(p)) found = i;
        }
        if (found < 0) return {None, -1};
        for (const auto part : {Lock, Up, Down, Again, More, Bass}) {
            if (!shows(found, part)) continue;
            const auto spot = spotOf(found, part);
            const int tall = part == Up || part == Down ? 4 : 9;
            if (std::abs(p.x - spot.x) <= 9 && p.y >= spot.y - tall && p.y < spot.y + tall) return {part, found};
        }
        return {Body, found};
    }
    /** Num bloco estreito, só os botões que cabem. */
    bool shows(int index, Part part) const {
        const int w = areaOf(index).getWidth();
        return part == Lock || part == Again ? w >= 24 : part == More ? w >= 66 : w >= 44;
    }

    void paintRuler(juce::Graphics& g) {
        g.setColour(juce::Colour(0xff1c272e));
        g.fillRect(0, 0, getWidth(), kRuler);
        const float room = beat * scale_;
        for (float step = std::floor(start_ / beat) * beat; xOf(step) < static_cast<float>(getWidth()); step += beat) {
            const bool first = std::abs(std::remainder(step, bar)) < 0.01f;
            if (!first && room < 6) continue;
            const float x = std::round(xOf(step));
            g.setColour(juce::Colour(first ? 0xff2d3a42 : 0xff24313a));
            g.fillRect(x, 0.0f, 1.0f, static_cast<float>(kRuler));
            if (!first || bar * scale_ < 14 || step < 0) continue;
            g.setColour(juce::Colour(0xff8c999f));
            theme::drawWords(g, theme::labels(11.2f), juce::String(juce::roundToInt(step / bar) + 1), x + (step < 0.01f ? 12.0f : 4.0f), 13);
        }
        juce::Path flag; // o começo
        const float x = xOf(0);
        flag.addTriangle(x, 2, x + 8.5f, 2, x, 12);
        g.setColour(juce::Colour(0xffffd45a));
        g.fillPath(flag);

        const auto scale = theme::utf8(scales::kScales[static_cast<size_t>(song_.key.scale)].name);
        const auto line = theme::Lines::fit(theme::names(true), progression::noteName(song_.key.root, song_.key) + " " + i18n::tr(scale), 104);
        const float words = juce::jmin(118.0f, line.width()), end = 19 + words + 4;
        tab_ = juce::roundToInt(end + 8);
        juce::Path tab;
        tab.startNewSubPath(0, 22);
        tab.lineTo(end - 3, 22);
        tab.quadraticTo(end, 22, end + 2, 25);
        tab.lineTo(end + 9, static_cast<float>(kRuler));
        tab.lineTo(0, static_cast<float>(kRuler));
        tab.closeSubPath();
        g.setColour(juce::Colour(0xff3f484d));
        g.fillPath(tab);
        theme::drawIcon(g, "note", {4, 24, 13, 14}, juce::Colour(0xffc4cdd2), 13);
        g.setColour(juce::Colour(0xffc4cdd2));
        line.draw(g, 19, 35);
    }

    void paintBlock(juce::Graphics& g, int index) {
        const auto& b = song_.blocks[static_cast<size_t>(index)];
        const auto place = areaOf(index);
        if (!place.intersects(getLocalBounds())) return;
        const auto r = place.toFloat().withTrimmedLeft(1).withTrimmedRight(1).withTrimmedTop(1).withTrimmedBottom(1);
        const juce::Colour body(index == learning ? 0xff7d4a4a : 0xff4a5c67);
        g.setColour(juce::Colour(0xff2b353b));
        g.fillRoundedRectangle(r.expanded(1, 1), 5);
        g.setColour(theme::plus(body, 12));
        g.fillRoundedRectangle(r, 4);
        g.setColour(body);
        g.fillRoundedRectangle(r.withTrimmedTop(1), 4);
        const bool on = picked.count(index) != 0;
        if (on) {
            g.setColour(juce::Colour(0xffa6e02a));
            g.drawRoundedRectangle(r.reduced(0.5f), 4, 2);
        }
        g.saveState();
        g.reduceClipRegion(r.toNearestInt());
        paintNotes(g, index);
        const auto ink = [&](Part part, bool lit) {
            const auto [hot, which] = at(mouse_);
            return hot == part && which == index ? juce::Colour(0xffffffff) : lit ? juce::Colour(0xffe3e9ec) : juce::Colour(0xff8f9ba2);
        };
        const auto icon = [&](Part part, const char* name, float size, bool lit) {
            if (!shows(index, part)) return;
            theme::drawIcon(g, name, juce::Rectangle<float>(18, 18).withCentre(spotOf(index, part).toFloat()), ink(part, lit), size);
        };
        icon(Lock, "lock", 11.5f, b.locked);
        icon(Again, "again", 13, true);
        icon(Bass, "bass", 13, b.bass);
        const auto chevron = [&](Part part, float up) {
            if (!shows(index, part)) return;
            const auto c = spotOf(index, part).toFloat();
            juce::Path p;
            p.startNewSubPath(c.x - 3, c.y + 1.5f * up);
            p.lineTo(c.x, c.y - 1.5f * up);
            p.lineTo(c.x + 3, c.y + 1.5f * up);
            g.setColour(ink(part, true));
            g.strokePath(p, juce::PathStrokeType(part == More ? 2.0f : 1.6f));
        };
        chevron(Up, 1);
        chevron(Down, -1);
        chevron(More, -1);
        if (const int size = static_cast<int>(b.notes.size()), turn = size > 0 ? ((b.turn % size) + size) % size : 0; turn > 0 && shows(index, Up) && r.getWidth() > 56) {
            g.setColour(juce::Colour(0xffc4cdd2));
            theme::drawWords(g, theme::labels(9.8f), juce::String(turn), r.getRight() - 27, juce::roundToInt(r.getY()) + 16, juce::Justification::right);
        }
        const auto letter = theme::labels(11.2f);
        const auto name = theme::shortened(letter, progression::nameOf(b, song_.key, relative), r.getWidth() - 10);
        const float wide = juce::GlyphArrangement::getStringWidth(letter, name) + 8;
        const auto tag = juce::Rectangle<float>(wide, 16).withCentre({r.getCentreX() + 1, static_cast<float>(kRuler) + 77});
        g.setColour(juce::Colour(0xff3f4f59));
        g.fillRoundedRectangle(tag, 3);
        g.setColour(juce::Colour(0xffe3e9ec));
        theme::drawWords(g, letter, name, tag.getCentreX(), juce::roundToInt(tag.getY()) + 12, juce::Justification::horizontallyCentred);
        g.restoreState();
    }
    void paintNotes(juce::Graphics& g, int index) {
        int low = 128, high = 0;
        for (size_t i = 0; i < notes_.size() && i < owner_.size(); ++i)
            if (owner_[i] >= 0) low = juce::jmin(low, notes_[i].key), high = juce::jmax(high, notes_[i].key);
        const float each = high > low ? juce::jmin(2.42f, 83.0f / static_cast<float>(high - low)) : 0;
        const auto& b = song_.blocks[static_cast<size_t>(index)];
        for (size_t i = 0; i < notes_.size() && i < owner_.size(); ++i) {
            const auto& n = notes_[i];
            if (owner_[i] != index || n.muted || n.channel != channel_) continue;
            const float left = juce::jmax(xOf(b.start) + 5, xOf(n.start) + (n.start - b.start < 0.01f ? 5.0f : 0.5f)), right = juce::jmin(xOf(b.end()) - 4, xOf(n.start + n.length) - 0.5f);
            g.setColour(juce::Colour(0xffa9e6b5));
            g.fillRect(left, static_cast<float>(kRuler) + std::round(30.0f + static_cast<float>(high - n.key) * each), juce::jmax(1.0f, right - left), 2.0f);
        }
    }
    void paintBar(juce::Graphics& g) {
        const float y = static_cast<float>(kRuler + kBlocks), w = static_cast<float>(getWidth());
        g.setColour(juce::Colour(0xff2f373c));
        g.fillRect(0.0f, y, w, static_cast<float>(kBar));
        const auto box = [&](juce::Rectangle<float> r, bool hot) {
            g.setColour(juce::Colour(0xff7b868c));
            g.fillRect(r);
            g.setColour(juce::Colour(hot ? 0xff66727a : 0xff566067));
            g.fillRect(r.reduced(1));
        };
        const auto small = [&](float x, float way) {
            const juce::Rectangle<float> r(x, y, kLeft - 1, static_cast<float>(kBar));
            g.setColour(juce::Colour(0xff566067));
            g.drawRect(r, 1);
            juce::Path p;
            p.startNewSubPath(r.getCentreX() - way * 2, r.getCentreY() - 4);
            p.lineTo(r.getCentreX() + way * 2, r.getCentreY());
            p.lineTo(r.getCentreX() - way * 2, r.getCentreY() + 4);
            g.setColour(juce::Colour(0xffa8b1b6));
            g.strokePath(p, juce::PathStrokeType(1.2f));
        };
        small(0, -1);
        small(w - kLeft + 1, 1);
        box(thumb(), held_ == Bar);
    }

    progression::Song& song_;
    progression::Song before_;
    edit::Notes notes_;
    std::vector<int> owner_;
    int channel_ = 0, hold_ = -1, tab_ = 120;
    float start_ = 0, scale_ = kUsual, head_ = -1, from_ = 0;
    juce::Point<float> pressed_;
    juce::Point<int> mouse_{-1, -1};
    Part held_ = None;
    bool picking_ = false, moved_ = false;
};
