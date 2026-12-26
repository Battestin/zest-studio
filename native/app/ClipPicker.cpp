#include "ClipPicker.hpp"
#include "ClipArt.hpp"
#include "I18n.hpp"
#include "Icons.hpp"
#include "Prefs.hpp"

using theme::utf8;
using juce::Colour;

namespace {
const Colour kListBack(0xff313c45), kOn(0xffd3d9dd), kOff(0xff4a5358), kPicked(0xffa8e44a);
constexpr const char* kTabIcons[] = {"focuspatterns", "focusaudio", "focusautomation"};
constexpr const char* kTabNames[] = {"Seletor: patterns", "Seletor: clipes de áudio", "Seletor: clipes de automação"};
} // namespace

ClipPicker::ClipPicker(Project& project) : project_(project) {
    setWantsKeyboardFocus(false);
    height_ = juce::jlimit(16, 80, prefs::number("playlist.seletor.altura", 28));
}

void ClipPicker::setShape(int head, bool right) {
    if (head_ == head && right_ == right) return;
    head_ = head;
    right_ = right;
    clampScroll();
    repaint();
}
void ClipPicker::setOptions(bool empties, bool rearranges) {
    empties_ = empties;
    rearranges_ = rearranges;
    clampScroll();
    repaint();
}
void ClipPicker::show(int kind, const ClipSource& chosen) {
    if (kind_ != kind) {
        kind_ = kind;
        scroll_ = 0;
        marked_.clear();
    }
    if (chosen_ != chosen) marked_.clear();
    chosen_ = chosen;
    clampScroll();
    repaint();
}
void ClipPicker::refresh() {
    clampScroll();
    repaint();
}

std::vector<ClipSource> ClipPicker::itemsOf(int kind) const {
    std::vector<ClipSource> out;
    if (kind == ClipSource::Pattern) {
        for (int i = 0; i < static_cast<int>(project_.patterns.size()); ++i)
            if (empties_ || i == project_.currentPattern || !project_.patterns[static_cast<size_t>(i)].notes.empty()) out.push_back({kind, i});
    } else if (kind == ClipSource::Audio) {
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
            if (const auto& channel = project_.channels[static_cast<size_t>(c)]; channel.clip && channel.sample != nullptr) out.push_back({kind, c});
    } else {
        for (const auto& lane : project_.automation)
            if (lane.id > 0) out.push_back({kind, lane.id});
    }
    return out;
}
std::vector<ClipSource> ClipPicker::marked() const {
    if (!marked_.empty()) return marked_;
    return chosen_.kind == ClipSource::Nothing ? std::vector<ClipSource>{} : std::vector<ClipSource>{chosen_};
}

void ClipPicker::mark(const std::vector<ClipSource>& which) {
    marked_ = which;
    if (!which.empty()) reveal(which.front());
    repaint();
}

// ---------------- medidas ----------------

juce::Rectangle<int> ClipPicker::listArea() const {
    const int list = getWidth() - 17;
    return {1, head_, list, juce::jmax(0, getHeight() - head_ - 22)};
}
juce::Rectangle<int> ClipPicker::column() const { return {listArea().getRight() + 1, head_, kColumn, listArea().getHeight()}; }
juce::Rectangle<int> ClipPicker::tabArea(int tab) const {
    // os três ícones dividem a largura da lista, a partir da borda
    const int step = juce::roundToInt(static_cast<float>(getWidth() - 17) * 47 / 139), first = step / 2 + (right_ ? 1 : 0);
    return juce::Rectangle<int>(step, 26).withCentre({first + tab * step, head_ - 15});
}
juce::Rectangle<int> ClipPicker::addArea() const { return juce::Rectangle<int>(24, 18).withCentre({listArea().getCentreX(), getHeight() - 11}); }
juce::Rectangle<int> ClipPicker::rowArea(int row) const {
    const auto list = listArea();
    return {list.getX() + (right_ ? 2 : 3), list.getY() + kGap + row * pitch() - scroll_, list.getWidth() - 4, height_};
}
int ClipPicker::room() const { return juce::jmax(0, static_cast<int>(items().size()) * pitch() + kGap - listArea().getHeight()); }
void ClipPicker::clampScroll() { scroll_ = juce::jlimit(0, room(), scroll_); }
int ClipPicker::rowAt(juce::Point<int> p) const {
    if (!listArea().contains(p)) return -1;
    const int y = p.y - listArea().getY() - kGap + scroll_, row = y < 0 ? -1 : y / pitch();
    return row >= 0 && row < static_cast<int>(items().size()) && rowArea(row).contains(p) ? row : -1;
}
int ClipPicker::rowOf(const ClipSource& source) const {
    const auto all = items();
    const auto found = std::find(all.begin(), all.end(), source);
    return found == all.end() ? -1 : static_cast<int>(found - all.begin());
}
juce::Rectangle<int> ClipPicker::itemArea(const ClipSource& source) const {
    const int row = rowOf(source);
    return row < 0 ? juce::Rectangle<int>() : rowArea(row);
}
juce::Point<int> ClipPicker::pointOf(const ClipSource& source) const { return itemArea(source).getCentre(); }
void ClipPicker::reveal(const ClipSource& source) {
    const int row = rowOf(source);
    if (row < 0) return;
    const int top = row * pitch(), size = pitch() + kGap, seen = listArea().getHeight();
    if (top < scroll_) scroll_ = top;
    else if (top + size > scroll_ + seen) scroll_ = top + size - seen;
    clampScroll();
    repaint();
}
/** O puxador da barra de rolagem; vazio quando a lista inteira cabe. */
juce::Rectangle<int> ClipPicker::thumb() const {
    if (room() == 0) return {};
    const auto c = column();
    const int top = c.getY() + kColumn + 1 + kSmall + 1, track = juce::jmax(0, c.getBottom() - kSmall - 1 - top);
    const float whole = static_cast<float>(room() + listArea().getHeight());
    const int size = juce::jmax(16, juce::roundToInt(static_cast<float>(track * listArea().getHeight()) / whole));
    return {c.getX(), top + juce::roundToInt(static_cast<float>((track - size) * scroll_) / static_cast<float>(room())), kColumn, size};
}

// ---------------- desenho ----------------

void ClipPicker::paint(juce::Graphics& g) {
    g.fillAll(theme::ground(*this));
    const auto list = listArea();
    for (int i = 0; i < 3; ++i) {
        const bool on = kind_ == ClipSource::Pattern + i, hot = tabArea(i).contains(mouse_);
        const auto r = tabArea(i).toFloat();
        theme::drawIcon(g, kTabIcons[i], juce::Rectangle<float>(24, 24).withCentre({std::round(r.getCentreX()), std::round(r.getCentreY())}), on ? kOn : hot ? Colour(0xff7d888e) : kOff, 24);
    }
    g.setColour(timeline::kEdge);
    g.drawRect(0, head_ - 1, getWidth(), list.getHeight() + 2);
    g.fillRect(list.getRight(), head_, 1, list.getHeight());
    g.setColour(kListBack);
    g.fillRect(list);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(list);
        const auto all = items();
        const int first = juce::jmax(0, (scroll_ - kGap) / pitch());
        for (int i = first; i < static_cast<int>(all.size()) && rowArea(i).getY() < list.getBottom(); ++i) paintItem(g, all[static_cast<size_t>(i)], rowArea(i));
    }
    // a seta do pattern atual passa por cima da borda da lista
    if (kind_ == ClipSource::Pattern)
        if (const auto r = itemArea({kind_, project_.currentPattern}); !r.isEmpty() && list.contains(r.getCentre())) {
            const float x = static_cast<float>(r.getX()) - 2, y = static_cast<float>(r.getCentreY());
            juce::Path arrow;
            arrow.addTriangle(x, y - 5, x, y + 5, x + 6, y);
            g.setColour(juce::Colours::black);
            g.strokePath(arrow, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved));
            g.setColour(Colour(0xffe64363));
            g.fillPath(arrow);
        }
    // a coluna: o tamanho dos itens e a rolagem
    const auto c = column();
    timeline::paintTrack(g, c);
    timeline::drawSizer(g, c.withHeight(kColumn), c.withHeight(kColumn).contains(mouse_) || hold_ == Hold::Size, juce::jlimit(3, 10, 6 + (height_ - 28) / 6));
    g.setColour(timeline::kEdge);
    g.fillRect(c.getX(), c.getY() + kColumn, kColumn, 1);
    if (const auto t = thumb(); !t.isEmpty()) {
        const juce::Rectangle<int> up(c.getX(), c.getY() + kColumn + 1, kColumn, kSmall), down(c.getX(), c.getBottom() - kSmall, kColumn, kSmall);
        timeline::drawSmall(g, up, up.contains(mouse_));
        timeline::drawChevron(g, up, 0, -1);
        timeline::drawSmall(g, down, down.contains(mouse_));
        timeline::drawChevron(g, down, 0, 1);
        g.setColour(timeline::kEdge);
        g.fillRect(c.getX(), up.getBottom(), kColumn, 1);
        g.fillRect(c.getX(), down.getY() - 1, kColumn, 1);
        timeline::paintThumb(g, t, t.contains(mouse_) || hold_ == Hold::Thumb);
    }
    if (kind_ == ClipSource::Pattern) theme::drawIcon(g, "plus", addArea().toFloat(), addArea().contains(mouse_) ? juce::Colours::white : kOn, 13);
}

void ClipPicker::paintItem(juce::Graphics& g, const ClipSource& source, juce::Rectangle<int> r) {
    if (!g.clipRegionIntersects(r.expanded(4, 1))) return;
    const bool pattern = source.kind == ClipSource::Pattern, audio = source.kind == ClipSource::Audio;
    const auto colour = Colour(arrange::shownColour(project_, source));
    const auto shade = pattern && project_.patterns[static_cast<size_t>(source.index)].colour == 0 ? clipart::Shade(0xff4c545a, 0xff424b50, 0xff353c41, 0xff586166) : pattern ? clipart::Shade(colour) : clipart::Shade::bright(colour);
    const auto inner = r.reduced(1);
    g.setColour(shade.edge);
    if (audio) g.fillRoundedRectangle(r.toFloat(), 2);
    else g.fillRect(r);
    g.setGradientFill({shade.top, 0, static_cast<float>(inner.getY() + 1), shade.foot, 0, static_cast<float>(inner.getBottom()), false});
    g.fillRect(inner);
    g.setColour(shade.light);
    g.fillRect(inner.withHeight(1));
    if (!audio) g.setColour(juce::Colours::white.withAlpha(0.03f));
    g.fillRect(inner.withWidth(1).withTrimmedTop(1));
    g.fillRect(inner.withLeft(inner.getRight() - 1).withTrimmedTop(1));

    const auto left = static_cast<float>(r.getX());
    const int signTop = r.getCentreY() - 5;
    const auto sign = timeline::plus(shade.top, pattern ? 142 : 124);
    float textFrom = left + 14;
    Colour ink = clipart::inkOver(shade.foot, pattern ? 0.5f : 0.55f);
    if (pattern) {
        const auto notes = clipart::notesOf(project_, source.index);
        const auto faint = timeline::plus(shade.foot, 24);
        clipart::paintNotes(g, notes, inner.withTrimmedTop(2), 0, static_cast<float>(r.getWidth()) / juce::jmax(1.0f, notes.length), [&](const zest::Note&) { return faint; });
        if (notes.notes.empty()) {
            g.setColour(Colour(0xff8d979c));
            g.fillEllipse(juce::Rectangle<float>(4, 4).withCentre({left + 6, static_cast<float>(r.getCentreY())}));
        } else {
            clipart::paintSign(g, ClipSource::Pattern, r.getX() + 3, signTop, sign);
        }
    } else if (audio) {
        const auto& channel = project_.channels[static_cast<size_t>(source.index)];
        const Wave wave(channel.sample);
        const double each = wave.seconds() / juce::jmax(1, r.getWidth());
        clipart::paintWave(g, wave, inner, 1, shade.top.withMultipliedBrightness(0.8f), [&](int x) { return (x - r.getX()) * each; });
        if (channel.icon.isEmpty()) theme::drawIcon(g, "focusaudio", juce::Rectangle<float>(16, 16).withCentre({static_cast<float>(r.getRight()) - 11.5f, static_cast<float>(r.getCentreY()) - 0.8f}), sign, 16);
        textFrom = left + 4;
        ink = juce::Colours::white;
    } else if (const auto* lane = project_.laneWithId(source.index)) {
        float low = 0, high = 1;
        project_.rangeOf(*lane, low, high);
        const float length = lane->points.empty() ? 16 : juce::jmax(1.0f, lane->points.back().step);
        clipart::paintCurve(g, lane->points, {low, high}, inner, 0, static_cast<float>(r.getWidth()) / length, timeline::plus(shade.foot, 24));
        clipart::paintSign(g, ClipSource::Automation, r.getX() + 2, signTop, sign);
        textFrom = left + 14;
    }
    g.setColour(ink);
    const auto icon = arrange::iconOf(project_, source);
    if (icon.isNotEmpty()) theme::drawIcon(g, icon, juce::Rectangle<float>(18, 18).withCentre({static_cast<float>(r.getRight()) - 11, static_cast<float>(r.getCentreY())}), sign, 18);
    const float room = static_cast<float>(r.getRight() - (audio ? 28 : icon.isNotEmpty() ? 21 : 2)) - textFrom;
    const auto name = i18n::tr(arrange::nameOf(project_, source));
    const auto line = audio ? theme::Lines::start(theme::boldNames(), name, room) : theme::Lines::fit(theme::names(true), name, room);
    line.draw(g, textFrom, static_cast<float>(r.getY() + r.getHeight() / 2 + (audio ? 5 : 4)));

    if (source == chosen_ || std::find(marked_.begin(), marked_.end(), source) != marked_.end()) {
        g.setColour(kPicked);
        g.drawRect(r.expanded(1, 0).withTrimmedRight(0));
    }
    if (hold_ == Hold::Item && carried_ && source == held_) {
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.fillRect(r);
    }
}

// ---------------- mouse ----------------

void ClipPicker::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const auto c = column();
    before_ = scroll_;
    carried_ = false;
    hold_ = Hold::None;
    for (int i = 0; i < 3; ++i)
        if (tabArea(i).contains(p) && p.y < head_) {
            const int kind = ClipSource::Pattern + i;
            if (e.mods.isPopupMenu()) {
                if (onTabMenu) onTabMenu(kind);
            } else if (onTab) {
                onTab(kind);
            }
            return;
        }
    if (kind_ == ClipSource::Pattern && addArea().contains(p)) {
        if (onAdd) onAdd();
        return;
    }
    if (c.withHeight(kColumn).contains(p)) {
        hold_ = Hold::Size;
        before_ = height_;
        return;
    }
    if (c.contains(p)) {
        const auto t = thumb();
        if (t.isEmpty()) return;
        if (t.contains(p)) hold_ = Hold::Thumb;
        else {
            scroll_ += p.y < t.getY() ? -pitch() : pitch();
            clampScroll();
            repaint();
        }
        return;
    }
    const int row = rowAt(p);
    if (row < 0) return;
    const auto source = items()[static_cast<size_t>(row)];
    if (e.mods.isPopupMenu()) {
        if (e.mods.isAltDown()) {
            if (onHear) onHear(source);
        } else {
            if (marked_.empty() && onPick) onPick(source);
            if (onMenu) onMenu(source);
        }
        return;
    }
    if (e.mods.isCtrlDown()) { // marca mais um
        if (marked_.empty() && chosen_.kind != ClipSource::Nothing) marked_.push_back(chosen_);
        if (const auto found = std::find(marked_.begin(), marked_.end(), source); found != marked_.end()) marked_.erase(found);
        else marked_.push_back(source);
        repaint();
        return;
    }
    marked_.clear();
    if (onPick) onPick(source);
    if (e.mods.isShiftDown()) {
        if (onRename) onRename(source);
        return;
    }
    hold_ = Hold::Item;
    held_ = source;
    repaint();
}

void ClipPicker::mouseDrag(const juce::MouseEvent& e) {
    const int by = e.getDistanceFromDragStartY();
    switch (hold_) {
        case Hold::Size:
            height_ = juce::jlimit(16, 80, before_ + by / 2);
            prefs::set("playlist.seletor.altura", height_);
            break;
        case Hold::Thumb: {
            const auto c = column();
            const int track = c.getHeight() - kColumn - 2 * kSmall - 3 - thumb().getHeight();
            scroll_ = before_ + (track > 0 ? juce::roundToInt(static_cast<float>(by * room()) / static_cast<float>(track)) : 0);
            break;
        }
        case Hold::Item: {
            if (!carried_ && e.getDistanceFromDragStart() < 5) return;
            carried_ = true;
            const auto p = e.getPosition();
            if (listArea().expanded(6, 0).contains(p.withY(listArea().getCentreY()))) { // dentro da lista, muda de lugar
                if (!rearranges_) break;
                const int from = rowOf(held_), to = rowAt({listArea().getCentreX(), p.y});
                if (from >= 0 && to >= 0 && to != from && onMove) {
                    onMove(held_, to > from ? 1 : -1);
                    if (held_.kind != ClipSource::Automation) held_ = chosen_; // o índice anda com ele
                }
            } else if (onCarry) {
                onCarry(e, held_);
            }
            break;
        }
        default: return;
    }
    clampScroll();
    repaint();
}

void ClipPicker::mouseUp(const juce::MouseEvent& e) {
    const auto was = hold_;
    hold_ = Hold::None;
    if (was == Hold::Item && carried_ && onCarry) onCarry(e, held_);
    carried_ = false;
    repaint();
}

void ClipPicker::mouseMove(const juce::MouseEvent& e) {
    mouse_ = e.getPosition();
    repaint();
}
void ClipPicker::mouseExit(const juce::MouseEvent&) {
    mouse_ = {-1, -1};
    repaint();
}
void ClipPicker::mouseDoubleClick(const juce::MouseEvent& e) {
    const int row = rowAt(e.getPosition());
    if (row >= 0 && !e.mods.isPopupMenu() && !e.mods.isAnyModifierKeyDown() && onOpen) onOpen(items()[static_cast<size_t>(row)]);
}
void ClipPicker::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    float turn = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? -wheel.deltaX : wheel.deltaY;
    if (wheel.isReversed) turn = -turn;
    if (juce::exactlyEqual(turn, 0.0f)) return;
    if (e.mods.isShiftDown()) {
        if (rearranges_ && onMove && chosen_.kind != ClipSource::Nothing) onMove(chosen_, turn > 0 ? -1 : 1);
        return;
    }
    scroll_ += juce::roundToInt(std::abs(turn) >= 0.1f ? (turn > 0 ? -1.0f : 1.0f) * static_cast<float>(pitch()) : -turn * 5 * static_cast<float>(pitch()));
    clampScroll();
    repaint();
}

juce::String ClipPicker::getTooltip() {
    getProperties().set("menu", true); // em tudo aqui, o botão direito abre um menu
    for (int i = 0; i < 3; ++i)
        if (tabArea(i).contains(mouse_) && mouse_.y < head_) return i18n::tr(utf8(kTabNames[i]));
    if (kind_ == ClipSource::Pattern && addArea().contains(mouse_)) return i18n::tr(utf8("Pattern novo (acha o primeiro vazio / o próximo vazio)"));
    const int row = rowAt(mouse_);
    return row < 0 ? juce::String() : i18n::tr(arrange::nameOf(project_, items()[static_cast<size_t>(row)]));
}
