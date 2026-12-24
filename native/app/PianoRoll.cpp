#include "PianoRoll.hpp"
#include "I18n.hpp"
#include "Typing.hpp"

namespace {
constexpr int kToolbar = 0, kRuler = 22, kKeysWidth = 56, kRow = 16, kVelocity = 70;
const char* const kNoteNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
bool isBlack(int key) { return kNoteNames[key % 12][1] == '#'; }
juce::String keyName(int key) { return juce::String(kNoteNames[key % 12]) + juce::String(key / 12); }

struct ToolInfo { PianoRoll::Tool tool; char shortcut; const char* label; const char* icon; };
const ToolInfo kTools[] = {
    {PianoRoll::Tool::Draw, 'P', "Desenhar", "draw"}, {PianoRoll::Tool::Paint, 'B', "Pintar", "paint"},
    {PianoRoll::Tool::Delete, 'D', "Apagar", "erase"}, {PianoRoll::Tool::Mute, 'T', "Mudo", "mute"},
    {PianoRoll::Tool::Slice, 'C', "Cortar", "slice"}, {PianoRoll::Tool::Select, 'E', "Selecionar", "select"},
};
const float kSnaps[] = {0.25f, 0.5f, 1, 4, 16}; // os dois últimos seguem o compasso
} // namespace

PianoRoll::PianoRoll(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    for (const auto& info : kTools) {
        auto* b = toolButtons_.add(new juce::TextButton(info.label));
        b->setTooltip(i18n::tr(juce::String(info.label) + " (" + juce::String::charToString(info.shortcut) + ")"));
        b->setWantsKeyboardFocus(false);
        b->setMouseClickGrabsKeyboardFocus(false);
        b->getProperties().set("icon", info.icon);
        const auto tool = info.tool;
        b->onClick = [this, tool] { setTool(tool); };
        toolbar_.addAndMakeVisible(b);
    }
    for (int i = 0; i < toolButtons_.size(); ++i) toolButtons_[i]->setBounds(i * 27, 0, 24, 21);
    const char* const labels[] = {"Snap: 1/4 passo", "Snap: 1/2 passo", "Snap: passo", "Snap: batida", "Snap: compasso",
                                  "Snap: tercina 1/8", "Snap: tercina 1/16"};
    for (int i = 0; i < 7; ++i) snapBox_.addItem(i18n::tr(labels[i]), i + 1);
    snapBox_.setSelectedId(3, juce::dontSendNotification);
    snapBox_.setWantsKeyboardFocus(false);
    snapBox_.onChange = [this] { updateSnap(); };
    snapBox_.setBounds(6 * 27 + 2, 0, 110, 21);
    toolbar_.addAndMakeVisible(snapBox_);
    toolbar_.setSize(kToolbarWidth, 21);
    setTool(Tool::Draw);
}

/** "Batida" e "compasso" dependem da fórmula de compasso. */
void PianoRoll::updateSnap() {
    const int choice = juce::jlimit(0, 6, snapBox_.getSelectedId() - 1);
    snap_ = choice == 5   ? static_cast<float>(project_.meter.beatSteps()) / 3
            : choice == 6 ? static_cast<float>(project_.meter.beatSteps()) / 6
            : choice == 3 ? static_cast<float>(project_.meter.beatSteps())
            : choice == 4 ? static_cast<float>(project_.barSteps())
                          : kSnaps[choice];
}

void PianoRoll::setTool(Tool tool) {
    tool_ = tool;
    for (int i = 0; i < toolButtons_.size(); ++i)
        toolButtons_[i]->setToggleState(kTools[i].tool == tool, juce::dontSendNotification);
}

void PianoRoll::refresh() {
    updateSnap();
    selection_.clear();
    drag_ = Drag::None;
    if (shownChannel_ != channel() || shownPattern_ != project_.currentPattern) {
        shownChannel_ = channel();
        shownPattern_ = project_.currentPattern;
        needsCentre_ = true;
        if (!gridArea().isEmpty()) centre();
    }
    repaint();
}

// ---------------- geometria ----------------

juce::Rectangle<int> PianoRoll::gridArea() const {
    return {kKeysWidth, kToolbar + kRuler, juce::jmax(0, getWidth() - kKeysWidth),
            juce::jmax(0, getHeight() - kToolbar - kRuler - kVelocity)};
}
juce::Rectangle<int> PianoRoll::velocityArea() const {
    return {kKeysWidth, getHeight() - kVelocity, juce::jmax(0, getWidth() - kKeysWidth), kVelocity};
}
void PianoRoll::showStep(float step) {
    scrollX_ = step * stepWidth_ - static_cast<float>(gridArea().getWidth()) / 2;
    clampScroll();
    repaint();
}
float PianoRoll::xFor(float step) const { return kKeysWidth + step * stepWidth_ - scrollX_; }
int PianoRoll::yFor(int key) const { return gridArea().getY() + (edit::kKeys - 1 - key) * kRow - juce::roundToInt(scrollY_); }
float PianoRoll::stepAt(int x) const { return (static_cast<float>(x - kKeysWidth) + scrollX_) / stepWidth_; }
int PianoRoll::keyAt(int y) const {
    const float row = std::floor((static_cast<float>(y - gridArea().getY()) + scrollY_) / kRow);
    return edit::kKeys - 1 - static_cast<int>(row);
}
juce::Point<int> PianoRoll::pointFor(float step, int key) const {
    return {juce::roundToInt(std::ceil(xFor(step))) + 1, yFor(key) + kRow / 2};
}
float PianoRoll::snapped(float step) const { return juce::jmax(0.0f, std::floor(step / snap_) * snap_); }

void PianoRoll::clampScroll() {
    const float maxX = juce::jmax(0.0f, (project_.lengthOf(project_.pattern()) + 64) * stepWidth_ - static_cast<float>(gridArea().getWidth()));
    const float maxY = juce::jmax(0.0f, static_cast<float>(edit::kKeys * kRow - gridArea().getHeight()));
    scrollX_ = juce::jlimit(0.0f, maxX, scrollX_);
    scrollY_ = juce::jlimit(0.0f, maxY, scrollY_);
}

/** Rola até as notas do canal (ou até a nota padrão dele). */
void PianoRoll::centre() {
    if (project_.channels.empty()) return;
    int low = edit::kKeys, high = -1;
    for (const auto& n : project_.pattern().notes) {
        if (n.channel != channel()) continue;
        low = juce::jmin(low, n.key);
        high = juce::jmax(high, n.key);
    }
    if (high < 0) low = high = defaultKey(project_.channels[static_cast<size_t>(channel())].config);
    const float middle = (static_cast<float>(edit::kKeys - 1) - (low + high) / 2.0f + 0.5f) * kRow;
    scrollY_ = middle - static_cast<float>(gridArea().getHeight()) / 2;
    scrollX_ = 0;
    clampScroll();
    needsCentre_ = false;
}

void PianoRoll::resized() {
    if (needsCentre_ && !gridArea().isEmpty()) centre();
    clampScroll();
}

// ---------------- desenho ----------------

void PianoRoll::paint(juce::Graphics& g) {
    g.fillAll(theme::panel);
    if (project_.channels.empty()) return;
    const auto grid = gridArea();
    const juce::Colour colour(colourOf(project_.channels[static_cast<size_t>(channel())]));
    const float length = project_.lengthOf(project_.pattern());
    const int topKey = juce::jmin(edit::kKeys - 1, keyAt(grid.getY()));
    const int bottomKey = juce::jmax(0, keyAt(grid.getBottom()));
    const int firstStep = juce::jmax(0, static_cast<int>(stepAt(grid.getX())));
    const int lastStep = static_cast<int>(stepAt(getWidth())) + 1;

    { // grade e notas (só o que está visível)
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grid);
        for (int k = bottomKey; k <= topKey; ++k) {
            g.setColour(isBlack(k) ? juce::Colour(0xff252a30) : juce::Colour(0xff2e353c));
            if (scaleRoot_ >= 0) { // com uma escala, o que manda é estar dentro dela
                const bool root = (k - scaleRoot_) % 12 == 0;
                g.setColour(juce::Colour(root ? 0xff4a3f34 : edit::inScale(k, scaleRoot_, scaleMinor_) ? 0xff343d46 : 0xff202429));
            }
            g.fillRect(grid.getX(), yFor(k), grid.getWidth(), kRow - 1);
        }
        for (int s = firstStep; s <= lastStep; ++s) {
            const int barSteps = project_.barSteps();
            const bool bar = s % barSteps == 0, beat = s % project_.meter.beatSteps() == 0;
            if (!beat && stepWidth_ < 8) continue;
            g.setColour(juce::Colour(bar ? 0xff5b6670 : beat ? 0xff3d454d : 0xff2c3238));
            g.fillRect(juce::roundToInt(xFor(static_cast<float>(s))), grid.getY(), 1, grid.getHeight());
        }
        g.setColour(juce::Colours::black.withAlpha(0.18f));
        g.fillRect(juce::Rectangle<float>(xFor(length), static_cast<float>(grid.getY()),
                                          juce::jmax(0.0f, static_cast<float>(getWidth()) - xFor(length)),
                                          static_cast<float>(grid.getHeight())));
        const auto& list = project_.pattern().notes;
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& n = list[i];
            if (n.channel != channel()) continue;
            const juce::Rectangle<float> r(xFor(n.start), static_cast<float>(yFor(n.key)),
                                           juce::jmax(3.0f, n.length * stepWidth_ - 1), kRow - 2);
            if (!r.intersects(grid.toFloat())) continue;
            const bool isSelected = std::find(selection_.begin(), selection_.end(), i) != selection_.end();
            g.setColour((isSelected ? theme::selected : colour).withAlpha(n.muted ? 0.3f : 0.55f + n.velocity * 0.45f));
            g.fillRect(r);
            if (r.getWidth() > 24) {
                g.setColour(theme::line);
                g.setFont(theme::font(10));
                g.drawText(i18n::tr(keyName(n.key)), r.withTrimmedLeft(3), juce::Justification::centredLeft, false);
            }
        }
        if (drag_ == Drag::Box) {
            g.setColour(juce::Colours::white);
            g.drawRect(box_);
        }
        if (drag_ == Drag::Lasso) {
            g.setColour(juce::Colours::white);
            g.strokePath(lasso_, juce::PathStrokeType(1.0f));
        }
    }

    // teclado
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(0, grid.getY(), kKeysWidth, grid.getHeight());
        for (int k = bottomKey; k <= topKey; ++k) {
            g.setColour(isBlack(k) ? juce::Colour(0xff16191c) : juce::Colour(0xffd8dde2));
            g.fillRect(0, yFor(k), kKeysWidth - 2, kRow - 1);
            if (k % 12 == 0) {
                g.setColour(juce::Colour(0xff333333));
                g.setFont(theme::font(10));
                g.drawText(i18n::tr(keyName(k)), 0, yFor(k), kKeysWidth - 6, kRow, juce::Justification::centredRight);
            }
        }
    }

    // régua
    g.setColour(juce::Colour(0xff20252a));
    g.fillRect(0, kToolbar, getWidth(), kRuler);
    g.setColour(theme::muted);
    g.setFont(theme::font(11));
    for (int s = (firstStep / project_.barSteps()) * project_.barSteps(); s <= lastStep; s += project_.barSteps()) {
        const int x = juce::roundToInt(xFor(static_cast<float>(s)));
        if (x < kKeysWidth) continue;
        g.fillRect(x, kToolbar + 10, 1, 10);
        g.drawText(i18n::tr(juce::String(s / project_.barSteps() + 1)), x + 4, kToolbar, 40, kRuler, juce::Justification::centredLeft);
    }

    // faixa de velocity
    const auto lane = velocityArea();
    g.setColour(juce::Colour(0xff1c2024));
    g.fillRect(0, lane.getY(), getWidth(), lane.getHeight());
    g.setColour(theme::muted);
    g.setFont(theme::font(10));
    g.drawText(i18n::tr("Velocity"), 6, lane.getY() + 4, 50, 14, juce::Justification::centredLeft);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(lane);
        const auto& list = project_.pattern().notes;
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& n = list[i];
            if (n.channel != channel()) continue;
            const float x = xFor(n.start), h = n.velocity * (kVelocity - 10);
            const bool isSelected = std::find(selection_.begin(), selection_.end(), i) != selection_.end();
            g.setColour(isSelected ? theme::selected : colour);
            g.fillRect(juce::Rectangle<float>(x, static_cast<float>(getHeight()) - h, 3, h));
            g.fillRect(juce::Rectangle<float>(x - 1, static_cast<float>(getHeight()) - h - 3, 6, 5));
        }
    }

    if (playhead_ >= 0 && xFor(playhead_) >= kKeysWidth) {
        g.setColour(theme::green);
        g.fillRect(juce::Rectangle<float>(xFor(playhead_) - 1, kToolbar, 2, static_cast<float>(getHeight() - kToolbar)));
    }
}

void PianoRoll::setPlayhead(float step) {
    if (std::abs(step - playhead_) * stepWidth_ < 0.5f && (step < 0) == (playhead_ < 0)) return;
    auto strip = [this](float s) {
        if (s >= 0) repaint(juce::roundToInt(xFor(s)) - 3, kToolbar, 7, getHeight() - kToolbar);
    };
    strip(playhead_);
    playhead_ = step;
    strip(playhead_);
}

// ---------------- mouse ----------------

int PianoRoll::noteUnder(juce::Point<int> p) const {
    return edit::noteAt(project_.pattern().notes, project_.currentChannel, stepAt(p.x), keyAt(p.y), 4 / stepWidth_);
}

void PianoRoll::eraseAt(juce::Point<int> p) {
    if (!gridArea().contains(p)) return;
    const int hit = noteUnder(p);
    if (hit < 0) return;
    edit::erase(notes(), {static_cast<size_t>(hit)});
    selection_.clear();
    changed();
}

void PianoRoll::setVelocityAt(juce::Point<int> p) {
    const float value = juce::jlimit(0.05f, 1.0f, static_cast<float>(getHeight() - p.y) / (kVelocity - 10));
    bool any = false;
    for (auto& n : notes())
        if (n.channel == channel() && std::abs(xFor(n.start) - static_cast<float>(p.x)) < 6) {
            n.velocity = value;
            any = true;
        }
    if (any) changed();
}

void PianoRoll::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    drag_ = Drag::None;
    if (project_.channels.empty()) return;
    const auto p = e.getPosition();
    anchor_ = p;

    if (velocityArea().contains(p)) {
        checkpoint();
        drag_ = Drag::Velocity;
        setVelocityAt(p);
        return;
    }
    if (p.y >= kToolbar && p.y < kToolbar + kRuler && p.x >= kKeysWidth) {
        if (onSeek) onSeek(std::floor(juce::jmax(0.0f, stepAt(p.x))));
        return;
    }
    if (p.x < kKeysWidth) {
        if (p.y >= gridArea().getY() && p.y < gridArea().getBottom()) preview(keyAt(p.y));
        return;
    }
    if (!gridArea().contains(p)) return;
    const int key = keyAt(p.y);
    if (key < 0 || key >= edit::kKeys) return;
    const int hit = noteUnder(p);

    if (e.mods.isRightButtonDown() || tool_ == Tool::Delete) {
        checkpoint();
        drag_ = Drag::Erase;
        eraseAt(p);
        return;
    }
    if (tool_ == Tool::Mute) {
        if (hit >= 0) {
            checkpoint();
            auto& n = notes()[static_cast<size_t>(hit)];
            n.muted = !n.muted;
            changed();
        }
        return;
    }
    if (tool_ == Tool::Slice) {
        if (hit < 0) return;
        const float at = std::round(stepAt(p.x) / snap_) * snap_;
        const auto& n = notes()[static_cast<size_t>(hit)];
        if (at > n.start && at < n.start + n.length) {
            checkpoint();
            edit::slice(notes(), static_cast<size_t>(hit), at);
            selection_.clear();
            changed();
        }
        return;
    }
    if (tool_ == Tool::Select || e.mods.isCtrlDown() || e.mods.isCommandDown()) {
        if (hit >= 0) {
            const auto index = static_cast<size_t>(hit);
            if (std::find(selection_.begin(), selection_.end(), index) == selection_.end()) selection_ = {index};
            startMove(e, index, false);
        } else {
            selection_.clear();
            box_ = {};
            lasso_.clear();
            lasso_.startNewSubPath(p.toFloat());
            drag_ = e.mods.isAltDown() ? Drag::Lasso : Drag::Box; // Alt: contornar à mão
            repaint();
        }
        return;
    }
    if (hit >= 0) {
        startMove(e, static_cast<size_t>(hit), false);
        return;
    }

    checkpoint();
    const auto index = edit::add(notes(), channel(), snapped(stepAt(p.x)), lastLength_, key);
    preview(key);
    selection_.clear();
    changed();
    if (tool_ == Tool::Paint) {
        drag_ = Drag::Paint;
        paintKey_ = key;
    } else {
        startMove(e, index, true);
    }
}

/** Começa a arrastar notas, ou a redimensionar pela borda direita. */
void PianoRoll::startMove(const juce::MouseEvent& e, size_t hit, bool fresh) {
    const auto n = notes()[hit];
    const float edgeZone = juce::jmin(7.0f, n.length * stepWidth_ / 3);
    const bool resizing = !fresh && static_cast<float>(e.x) > xFor(n.start + n.length) - edgeZone;
    if (std::find(selection_.begin(), selection_.end(), hit) == selection_.end()) selection_ = {hit};
    if (!fresh) checkpoint();
    dragNote_ = hit;
    if (e.mods.isShiftDown() && !fresh && !resizing) { // Shift+arrastar duplica
        const auto position = static_cast<size_t>(std::find(selection_.begin(), selection_.end(), hit) - selection_.begin());
        selection_ = edit::paste(notes(), edit::copy(notes(), selection_), channel());
        dragNote_ = selection_[position];
    }
    origin_ = edit::copy(notes(), selection_);
    lastKey_ = n.key;
    drag_ = resizing ? Drag::Resize : Drag::Move;
    repaint();
}

void PianoRoll::mouseDrag(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const float steps = std::round(static_cast<float>(p.x - anchor_.x) / stepWidth_ / snap_) * snap_;
    switch (drag_) {
        case Drag::Move: {
            const int keys = -juce::roundToInt(static_cast<float>(p.y - anchor_.y) / kRow);
            edit::move(notes(), selection_, origin_, steps, keys);
            const int key = notes()[dragNote_].key;
            if (key != lastKey_) {
                lastKey_ = key;
                preview(key);
            }
            changed();
            break;
        }
        case Drag::Resize:
            edit::resize(notes(), selection_, origin_, steps, snap_);
            lastLength_ = notes()[dragNote_].length;
            changed();
            break;
        case Drag::Paint: {
            const float s = snapped(stepAt(p.x));
            if (!edit::overlaps(notes(), channel(), paintKey_, s, lastLength_)) {
                edit::add(notes(), channel(), s, lastLength_, paintKey_);
                changed();
            }
            break;
        }
        case Drag::Erase: eraseAt(p); break;
        case Drag::Velocity: setVelocityAt(p); break;
        case Drag::Box: {
            box_ = juce::Rectangle<int>(anchor_, p);
            selection_.clear();
            const auto& list = notes();
            for (size_t i = 0; i < list.size(); ++i) {
                const juce::Rectangle<float> r(xFor(list[i].start), static_cast<float>(yFor(list[i].key)),
                                               list[i].length * stepWidth_, kRow);
                if (list[i].channel == channel() && r.intersects(box_.toFloat())) selection_.push_back(i);
            }
            repaint();
            break;
        }
        case Drag::Lasso: {
            lasso_.lineTo(p.toFloat());
            auto closed = lasso_;
            closed.closeSubPath();
            selection_.clear();
            const auto& list = notes();
            for (size_t i = 0; i < list.size(); ++i) { // entra quem tiver o meio dentro do contorno
                const juce::Point<float> middle(xFor(list[i].start) + list[i].length * stepWidth_ * 0.5f,
                                                static_cast<float>(yFor(list[i].key)) + kRow * 0.5f);
                if (list[i].channel == channel() && closed.contains(middle)) selection_.push_back(i);
            }
            repaint();
            break;
        }
        case Drag::None: break;
    }
}

void PianoRoll::mouseUp(const juce::MouseEvent&) {
    drag_ = Drag::None;
    repaint();
}

void PianoRoll::mouseMove(const juce::MouseEvent& e) {
    auto shape = juce::MouseCursor::NormalCursor;
    if (gridArea().contains(e.getPosition()) && !project_.channels.empty()) {
        const int hit = noteUnder(e.getPosition());
        if (hit >= 0) {
            const auto& n = project_.pattern().notes[static_cast<size_t>(hit)];
            shape = static_cast<float>(e.x) > xFor(n.start + n.length) - 7 ? juce::MouseCursor::LeftRightResizeCursor
                                                                            : juce::MouseCursor::DraggingHandCursor;
        }
    }
    setMouseCursor(shape);
}

void PianoRoll::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (e.mods.isCtrlDown() || e.mods.isCommandDown()) { // zoom mantendo o ponto sob o mouse
        const float at = stepAt(e.x);
        stepWidth_ = juce::jlimit(3.0f, 80.0f, stepWidth_ * (wheel.deltaY > 0 ? 1.15f : 1 / 1.15f));
        scrollX_ = at * stepWidth_ - static_cast<float>(e.x - kKeysWidth);
    } else if (e.mods.isShiftDown()) {
        scrollX_ -= (std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * 300;
    } else {
        scrollX_ -= wheel.deltaX * 300;
        scrollY_ -= wheel.deltaY * 300;
    }
    clampScroll();
    repaint();
}

void PianoRoll::apply(Magic what) {
    if (project_.channels.empty()) return;
    const auto t = targets();
    if (t.empty()) return;
    checkpoint();
    switch (what) {
        case Magic::Humanize: edit::humanize(notes(), t, juce::Time::currentTimeMillis()); break;
        case Magic::Major: selection_ = edit::chord(notes(), t, {4, 7}); break;
        case Magic::Minor: selection_ = edit::chord(notes(), t, {3, 7}); break;
        case Magic::Strum: edit::strum(notes(), t); break;
        case Magic::Arpeggio: selection_ = edit::arpeggiate(notes(), t, 1.0f); break;
        case Magic::Legato: edit::legato(notes(), t); break;
        case Magic::Invert: edit::invert(notes(), t); break;
        case Magic::Mirror: edit::mirror(notes(), t); break;
        case Magic::QuantizeEnds: edit::quantizeEnds(notes(), t, snap_); break;
        case Magic::QuantizeHalf: edit::quantizeBy(notes(), t, snap_, 0.5f); break;
        case Magic::Flam: edit::flam(notes(), t); selection_.clear(); break;
        case Magic::Glue: selection_ = edit::glue(notes(), t); break;
        case Magic::FitScale:
            if (scaleRoot_ >= 0) edit::snapToScale(notes(), t, scaleRoot_, scaleMinor_);
            break;
    }
    changed();
    repaint();
}

// ---------------- teclado ----------------

edit::Selection PianoRoll::targets() { return selection_.empty() ? edit::allOf(notes(), channel()) : selection_; }

/** Devolve false para o que não usa, para o Espaço e o Ctrl+Z chegarem à janela principal. */
bool PianoRoll::keyPressed(const juce::KeyPress& key) {
    if (project_.channels.empty()) return false;
    // com o teclado-piano ligado, letras como C, E e T são notas e não ferramentas
    if (typingActive && typingActive() && !typedNotes(key).empty()) return false;
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    const int letter = code < 128 ? static_cast<int>(juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code))) : 0;

    if (mods.isCommandDown() || mods.isCtrlDown()) {
        if (letter == 'A') selection_ = edit::allOf(notes(), channel());
        else if (letter == 'C') clipboard_ = edit::copy(notes(), targets());
        else if (letter == 'X') {
            const auto t = targets();
            if (t.empty()) return true;
            checkpoint();
            clipboard_ = edit::copy(notes(), t);
            edit::erase(notes(), t);
            selection_.clear();
            changed();
        } else if (letter == 'V') {
            if (clipboard_.empty()) return true;
            checkpoint();
            selection_ = edit::paste(notes(), clipboard_, channel());
            changed();
        } else if (letter == 'B') {
            const auto t = targets();
            if (t.empty()) return true;
            checkpoint();
            selection_ = edit::duplicate(notes(), t);
            changed();
        } else if (letter == 'Q') {
            checkpoint();
            edit::quantize(notes(), targets(), snap_);
            changed();
        } else if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
            checkpoint();
            edit::transpose(notes(), targets(), code == juce::KeyPress::upKey ? 12 : -12);
            changed();
        } else {
            return false;
        }
        repaint();
        return true;
    }
    for (const auto& info : kTools)
        if (letter == info.shortcut) {
            setTool(info.tool);
            return true;
        }
    if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && !selection_.empty()) {
        checkpoint();
        edit::erase(notes(), selection_);
        selection_.clear();
        changed();
        return true;
    }
    return false;
}
