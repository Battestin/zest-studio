// Piano roll: mouse. O que cada botão faz depende da ferramenta escolhida; as contas partem sempre das notas de antes do
// gesto, para nada se acumular enquanto o mouse anda.
#include "PianoRoll.hpp"
#include "Controls.hpp"
#include "Prefs.hpp"
#include "Scales.hpp"

using theme::utf8;

namespace {
constexpr float kNear = 0.0005f;
constexpr juce::uint32 kHold = 400;     // ms parado para o clique virar outra coisa
constexpr float kNotch = 1.17f;         // o zoom de cada volta da roda
constexpr float kLevelNotch = 4 / 127.0f;
bool near(float a, float b) { return std::abs(a - b) < kNear; }
float distance(juce::Point<int> a, juce::Point<int> b) { return a.toFloat().getDistanceFrom(b.toFloat()); }
/** Os pontos de `a` até `b`, de poucos em poucos pixels: o mouse pula notas estreitas quando anda depressa. */
template <typename Fn> void along(juce::Point<int> a, juce::Point<int> b, Fn&& visit) {
    const int count = juce::jmax(1, juce::roundToInt(distance(a, b) / 3));
    for (int i = 1; i <= count; ++i) visit((a.toFloat() + (b - a).toFloat() * (static_cast<float>(i) / static_cast<float>(count))).roundToInt());
}
/** O JUCE não separa os dois lados do teclado; o número da tecla da direita muda com o sistema. */
bool rightHeld(int windowsKey, int linuxKey) {
#if JUCE_WINDOWS
    juce::ignoreUnused(linuxKey);
    return juce::KeyPress::isKeyCurrentlyDown(0x10000 | windowsKey);
#else
    juce::ignoreUnused(windowsKey);
    return juce::KeyPress::isKeyCurrentlyDown(0x10000000 | linuxKey);
#endif
}
bool rightShift() { return rightHeld(0xa1, 0xe2); }
bool rightAlt() { return rightHeld(0xa5, 0xea); }
} // namespace

void PianoRoll::begin(Drag what) {
    drag_.what = what;
    startTimer(30);
}
void PianoRoll::touch() {
    if (drag_.started) return;
    drag_.started = true;
    checkpoint();
}

// ---------------- apertar ----------------

void PianoRoll::mouseDown(const juce::MouseEvent& e) {
    if (project_.channels.empty()) return;
    if (drag_.what != Drag::None && drag_.what != Drag::Pan) { // outro botão no meio de um gesto não faz nada
        if (!e.mods.isLeftButtonDown() || !e.mods.isRightButtonDown()) finish(e.mods);
        return;
    }
    press(e);
    hover(e.getPosition());
    repaint();
}
void PianoRoll::press(const juce::MouseEvent& e) {
    const auto a = areas();
    const auto p = e.getPosition();
    drag_ = {};
    drag_.from = drag_.now = p;
    drag_.mods = e.mods;
    drag_.right = e.mods.isRightButtonDown();
    drag_.step = stepAt(static_cast<float>(p.x));
    drag_.height = top_ + static_cast<float>(p.y);
    drag_.key = keyAt(p.y);
    drag_.first = first_;
    drag_.top = top_;
    drag_.at = juce::Time::getMillisecondCounter();
    drag_.before = notes();
    drag_.chosen = selection_;
    const auto arrow = [this](Arrow way) {
        drag_.arrow = way;
        scrollBy(way);
        begin(Drag::Button);
    };
    if (ghostPanel_.contains(p)) return pressGhosts(p);
    if (a.corner.contains(p)) return pressCorner(e, a);
    if (a.left.contains(p)) return arrow(Arrow::Left);
    if (a.right.contains(p)) return arrow(Arrow::Right);
    if (a.up.contains(p)) return arrow(Arrow::Up);
    if (a.down.contains(p)) return arrow(Arrow::Down);
    if (a.map.contains(p)) return pressMap(e, a);
    if (a.ruler.contains(p) || a.flags.contains(p)) return pressRuler(e);
    if (a.keys.contains(p)) return pressKeys(e);
    if (a.grid.contains(p)) return pressGrid(e);
    if (a.lane.contains(p)) return pressLane(e);
    if (a.control.contains(p)) return showLevels(nullptr);
    if (a.size.contains(p)) {
        drag_.value = static_cast<float>(row_);
        return begin(Drag::Rows);
    }
    if (a.zoom.contains(p)) {
        drag_.value = laneZoom_;
        return begin(Drag::LaneZoom);
    }
    if (a.splitter.contains(p)) {
        if (drag_.right || e.getNumberOfClicks() == 2) return flipLane();
        drag_.value = static_cast<float>(o_.laneHidden ? 0 : laneHeight());
        return begin(Drag::Lane);
    }
    if (a.scroll.contains(p)) {
        const auto t = thumb(a);
        if (!t.contains(p) && o_.smoothScroll) return arrow(p.y < t.getY() ? Arrow::Up : Arrow::Down);
        begin(Drag::Scroll);
        if (!t.contains(p)) { // pula para onde clicou
            drag_.from.y = t.getCentreY();
            dragged(p, e.mods);
        }
    }
}

void PianoRoll::pressGhosts(juce::Point<int> p) {
    std::vector<int> with;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (c != channel() && std::any_of(notes().begin(), notes().end(), [c](const zest::Note& n) { return n.channel == c; })) with.push_back(c);
    const int line = (p.y - ghostPanel_.getY() - 5) / 24;
    if (line < 0 || line >= static_cast<int>(with.size())) return;
    const int c = with[static_cast<size_t>(line)], id = project_.channels[static_cast<size_t>(c)].id;
    if (drag_.right) { // só este ou todos
        auto others = juce::Array<juce::var>();
        for (const int other : with)
            if (other != c) others.add(project_.channels[static_cast<size_t>(other)].id);
        const bool alone = ghostShown(c) && std::all_of(with.begin(), with.end(), [&](int other) { return other == c || !ghostShown(other); });
        setOption("piano.fantasmas.fora", alone ? juce::Array<juce::var>() : others);
        return;
    }
    auto hidden = o_.hiddenGhosts;
    if (hidden.contains(id)) hidden.removeAllInstancesOf(id);
    else hidden.add(id);
    setOption("piano.fantasmas.fora", hidden);
}

void PianoRoll::pressCorner(const juce::MouseEvent& e, const Areas& a) {
    const bool signs = e.x >= 52 && !drag_.right;
    if (signs && e.y < 21) porta_ = !porta_, slide_ = false;
    else if (signs && e.y >= a.corner.getBottom() - 20) slide_ = !slide_, porta_ = false;
    else if (drag_.right) editColour(colour_);
    else colourMenu();
    repaint();
}

void PianoRoll::pressMap(const juce::MouseEvent& e, const Areas& a) {
    const auto view = mapView(a);
    const auto x = static_cast<float>(e.x);
    if (std::abs(x - view.getStart()) < 4 && x > view.getStart() - 4) begin(Drag::MapLeft);
    else if (std::abs(x - view.getEnd()) < 4) begin(Drag::MapRight);
    else {
        if (!view.contains(x)) { // fora da caixa: ela pula para lá
            first_ = (x - static_cast<float>(a.map.getX())) / static_cast<float>(a.map.getWidth()) * total() - seen() / 2;
            clampScroll();
            drag_.first = first_;
        }
        begin(Drag::Map);
    }
}

/** A régua: um clique leva a música para lá, dois cliques (ou Ctrl) escolhem um tempo. */
void PianoRoll::pressRuler(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const int marker = markerUnder(p);
    if (marker >= 0 || loopFlag().contains(p)) {
        drag_.note = marker;
        if (drag_.right) marker >= 0 ? markerMenu(marker) : loopMenu();
        else if (marker >= 0 && e.getNumberOfClicks() == 2) { // dois cliques: o tempo até o próximo marcador
            const auto at = static_cast<size_t>(marker);
            selectTime(markers()[at].step, at + 1 < markers().size() ? markers()[at + 1].step : project_.lengthOf(project_.pattern()));
        } else begin(marker >= 0 ? Drag::Marker : Drag::Loop);
        return;
    }
    if (drag_.right) return deselect();
    drag_.step = snapped(drag_.step, e.mods.isAltDown());
    if (e.mods.isCtrlDown() || e.getNumberOfClicks() == 2) {
        selectTime(drag_.step, drag_.step);
        return begin(Drag::Time);
    }
    begin(Drag::Seek);
    dragged(p, e.mods);
}

void PianoRoll::pressKeys(const juce::MouseEvent& e) {
    const int key = juce::jlimit(0, edit::kKeys - 1, drag_.key);
    if (drag_.right) return keyMenu(key);
    if (e.mods.isMiddleButtonDown()) {
        drag_.value = static_cast<float>(row_);
        return begin(Drag::Rows);
    }
    if (e.mods.isCtrlDown()) {
        begin(Drag::Pitches);
        return dragged(e.getPosition(), e.mods);
    }
    heard_ = key;
    hear(key);
    begin(Drag::Keys);
}

void PianoRoll::pressLane(const juce::MouseEvent& e) {
    if (e.mods.isMiddleButtonDown()) return begin(Drag::Pan);
    drag_.value = levelAt(e.y);
    begin(drag_.right ? Drag::Straight : e.mods.isAltDown() ? Drag::Usual : e.mods.isShiftDown() ? Drag::Same : Drag::Level);
    if (!drag_.right) dragged(e.getPosition(), e.mods);
}

/** Em que parte da nota: as pontas mudam o tamanho. */
PianoRoll::Grip PianoRoll::gripAt(int note, juce::Point<int> p) const {
    if (note < 0) return Grip::None;
    const auto r = noteArea(notes()[static_cast<size_t>(note)]);
    const int edge = juce::jlimit(2, 8, r.getWidth() / 3);
    if (p.x >= r.getRight() - edge) return Grip::Right;
    return o_.resizeLeft && p.x < r.getX() + edge ? Grip::Left : Grip::Middle;
}

void PianoRoll::pressGrid(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const auto mods = e.mods;
    if (mods.isMiddleButtonDown()) return mods.isRightButtonDown() ? contextMenu() : begin(Drag::Pan);
    if (drag_.right) return pressRight(e);
    int note = noteUnder(p);
    if (note < 0 && o_.editGhosts) note = ghostUnder(p);
    drag_.note = note;
    if (tool_ == Tool::Playback) {
        begin(Drag::Scrub);
        return scrub(p);
    }
    if (tool_ == Tool::Zoom) return begin(Drag::Zoom);
    if (note >= 0 && mods.isShiftDown() && rightShift() && gripAt(note, p) != Grip::Right) return sliceNote(note, snapped(drag_.step, mods.isAltDown()), false);
    if (const auto handle = stretchHandle(); handle.x >= 0 && juce::Rectangle<int>(20, 16).withCentre(handle).contains(p)) {
        drag_.moving = selection_;
        return begin(Drag::Stretch);
    }
    if (mods.isCtrlDown()) { // escolher, com qualquer ferramenta; com Shift, somando ou tirando
        if (note >= 0) {
            auto now = tools::wholeGroups(notes(), {static_cast<size_t>(note)});
            if (mods.isShiftDown()) {
                const bool off = isChosen(static_cast<size_t>(note));
                for (const auto i : selection_)
                    if (const bool here = std::find(now.begin(), now.end(), i) != now.end(); !here) now.push_back(i);
                if (off) now = selection_, now.erase(std::remove(now.begin(), now.end(), static_cast<size_t>(note)), now.end());
            }
            select(std::move(now));
            drag_.chosen = selection_;
        } else if (!mods.isShiftDown()) {
            deselect();
            drag_.chosen.clear();
        }
        return begin(Drag::Box);
    }
    switch (tool_) {
        case Tool::Delete: begin(Drag::Erase); return sweep(p);
        case Tool::Mute:
            drag_.mute = note >= 0 && !notes()[static_cast<size_t>(note)].muted;
            begin(Drag::Mute);
            return sweep(p);
        case Tool::Slice:
            if (mods.isShiftDown() && note >= 0) { // só esta nota, na hora
                return sliceNote(note, snapped(drag_.step, mods.isAltDown()), false);
            }
            return begin(Drag::Slice);
        case Tool::Select:
            if (note < 0 || mods.isShiftDown()) {
                if (note >= 0) {
                    auto now = selection_;
                    const auto found = std::find(now.begin(), now.end(), static_cast<size_t>(note));
                    if (found != now.end()) now.erase(found);
                    else now.push_back(static_cast<size_t>(note));
                    select(std::move(now));
                    drag_.chosen = selection_;
                } else if (!mods.isShiftDown()) {
                    deselect();
                    drag_.chosen.clear();
                }
                return begin(mods.isAltDown() ? Drag::Lasso : Drag::Box); // com Alt, à mão livre
            }
            if (!isChosen(static_cast<size_t>(note))) select(tools::wholeGroups(notes(), {static_cast<size_t>(note)}));
            return pressNote(e, note);
        case Tool::Drums:
            if (note < 0) return pressEmpty(e);
            edit([&] { notes()[static_cast<size_t>(note)].muted = !notes()[static_cast<size_t>(note)].muted; });
            return;
        default: return note >= 0 ? pressNote(e, note) : pressEmpty(e);
    }
}

/** O botão direito: apaga, tira a escolha, volta o zoom ou, no fantasma de outro canal, vai para ele. */
void PianoRoll::pressRight(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    if (e.mods.isAltDown() && rightAlt()) return quickQuantize(true);
    if (e.mods.isShiftDown() && rightShift()) { // corta e joga fora o pedaço menor
        if (const int note = noteUnder(p); note >= 0) sliceNote(note, snapped(drag_.step, false), true);
        return;
    }
    if (e.mods.isShiftDown()) return begin(Drag::Pan);
    if (tool_ == Tool::Zoom || e.mods.isCtrlDown()) return begin(Drag::Zoom);
    if (tool_ == Tool::Playback || e.mods.isAltDown()) {
        begin(Drag::Scrub);
        return scrub(p);
    }
    drag_.note = noteUnder(p);
    if (drag_.note < 0) {
        if (const int ghost = ghostUnder(p); ghost >= 0 && e.getNumberOfClicks() == 2) {
            if (onChannel) onChannel(notes()[static_cast<size_t>(ghost)].channel);
            return;
        }
        if (!selection_.empty() || timeChosen()) deselect();
    }
    begin(Drag::Erase);
    sweep(p);
}

/** Corta uma nota só; `trim`: fica o pedaço maior. */
void PianoRoll::sliceNote(int note, float at, bool trim) {
    const auto i = static_cast<size_t>(note);
    const auto was = notes()[i];
    if (at < was.start + tools::kTick / 2 || at > was.start + was.length - tools::kTick / 2) return;
    edit([&] {
        if (!edit::slice(notes(), i, at) || !trim) return;
        const auto last = notes().size() - 1; // a parte da direita entra no fim da lista
        deleteNotes({at - was.start < was.start + was.length - at ? i : last});
    });
}

/** No vazio, o lápis e os pincéis põem notas. */
void PianoRoll::pressEmpty(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const bool free = e.mods.isAltDown();
    const int key = toScale(drag_.key, drag_.step);
    if (notes().size() >= tools::kMaxNotes) return;
    select({});
    if (tool_ == Tool::Draw) {
        const float start = snapped(drag_.step, free);
        touch();
        if (automatic()) giveKey();
        const auto made = stampNotes(start, key);
        for (const auto& n : made) notes().push_back(n);
        drag_.before = notes();
        drag_.moving.clear();
        for (size_t i = notes().size() - made.size(); i < notes().size(); ++i) drag_.moving.push_back(i);
        drag_.note = static_cast<int>(drag_.moving.front());
        drag_.step = start; // a nota nova anda junto do mouse
        drag_.key = drag_.before[static_cast<size_t>(drag_.note)].key;
        if (stamp_ == kOneNote) remember(made.front());
        else if (!automatic()) select(drag_.moving); // o que o carimbo põe entra escolhido; os acordes automáticos, não
        for (const auto& n : made) hear(n.key);
        changed();
        if (stamp_ != kOneNote && prefs::flag("piano.carimbo.um")) setStamp(kOneNote);
        return begin(e.mods.isShiftDown() ? Drag::Add : Drag::Move);
    }
    // os pincéis: uma fila de notas, a partir de onde o mouse apertou
    const bool drums = tool_ == Tool::Drums, follows = e.mods.isShiftDown();
    drag_.key = key;
    drag_.copies = follows;
    drag_.step = snapped(drag_.step, free, drums || follows);
    begin(drums ? Drag::Drums : Drag::Paint);
    dragPaint(p, e.mods);
}

/** Uma nota: arrastar move (com Shift, uma cópia), a ponta direita muda o tamanho. */
void PianoRoll::pressNote(const juce::MouseEvent& e, int index) {
    const auto i = static_cast<size_t>(index);
    if (!isChosen(i)) select({});
    drag_.moving = isChosen(i) ? selection_ : tools::wholeGroups(notes(), {i});
    drag_.copies = e.mods.isShiftDown();
    remember(notes()[i]);
    hear(notes()[i].key);
    switch (gripAt(index, e.getPosition())) {
        case Grip::Right: return begin(e.mods.isShiftDown() ? Drag::Both : Drag::Right);
        case Grip::Left: return begin(Drag::Left);
        default: return begin(Drag::Move);
    }
}

// ---------------- arrastar ----------------

void PianoRoll::mouseDrag(const juce::MouseEvent& e) {
    if (drag_.what == Drag::None) return;
    if (distance(e.getPosition(), drag_.from) >= 3) drag_.still = false;
    dragged(e.getPosition(), e.mods);
}
void PianoRoll::dragged(juce::Point<int> p, juce::ModifierKeys mods) {
    const auto a = areas();
    drag_.mods = mods;
    mouse_ = p;
    const float dx = static_cast<float>(p.x - drag_.from.x), dy = static_cast<float>(p.y - drag_.from.y);
    const auto mapStep = [&] { return dx / static_cast<float>(juce::jmax(1, a.map.getWidth() - 2)) * total(); };
    switch (drag_.what) {
        case Drag::Move: dragMove(p, mods); break;
        case Drag::Right:
        case Drag::Left:
        case Drag::Both:
        case Drag::Add: dragResize(p, mods); break;
        case Drag::Stretch: dragStretch(p, mods); break;
        case Drag::Paint:
        case Drag::Drums: dragPaint(p, mods); break;
        case Drag::Erase:
        case Drag::Mute: sweep(p); break;
        case Drag::Scrub: scrub(p); break;
        case Drag::Pan:
            first_ = drag_.first - dx / stepWidth_;
            top_ = drag_.top - dy;
            clampScroll();
            break;
        case Drag::Level:
        case Drag::Same:
        case Drag::Usual: dragLevel(p); break;
        case Drag::Keys:
        case Drag::Pitches: {
            const int key = juce::jlimit(0, edit::kKeys - 1, keyAt(p.y));
            if (drag_.what == Drag::Keys) {
                if (key != heard_) hear(heard_ = key);
                break;
            }
            auto now = drag_.mods.isShiftDown() ? drag_.chosen : edit::Selection();
            for (size_t i = 0; i < notes().size(); ++i)
                if (notes()[i].channel == channel() && notes()[i].key >= juce::jmin(key, drag_.key) && notes()[i].key <= juce::jmax(key, drag_.key)) now.push_back(i);
            select(std::move(now));
            break;
        }
        case Drag::Rows: rowsTo(juce::roundToInt(drag_.value * std::pow(1.012f, -dy)), a.grid.getCentreY()); break;
        case Drag::LaneZoom: laneZoom_ = juce::jlimit(1.0f, 8.0f, drag_.value * std::pow(1.02f, -dy)); break;
        case Drag::Lane: {
            const int height = juce::roundToInt(drag_.value + (o_.swapped ? dy : -dy));
            o_.laneHidden = height < 15; // puxar até o fim esconde
            if (!o_.laneHidden) o_.laneHeight = juce::jlimit(30, juce::jmax(30, getHeight() - 160), height);
            clampScroll();
            break;
        }
        case Drag::Map:
            first_ = drag_.first + mapStep();
            clampScroll();
            break;
        case Drag::MapLeft: { // as bordas da caixa mudam o zoom
            const float right = drag_.first + (mapView(a).getLength() > 0 ? seen() : 0), end = drag_.value > 0 ? drag_.value : right;
            drag_.value = end;
            const float from = juce::jlimit(0.0f, end - 0.5f, drag_.first + mapStep());
            stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(a.grid.getWidth()) / (end - from));
            first_ = end - seen();
            clampScroll();
            break;
        }
        case Drag::MapRight: {
            if (drag_.value <= 0) drag_.value = first_ + seen();
            const float end = juce::jmax(drag_.first + 0.5f, drag_.value + mapStep());
            stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(a.grid.getWidth()) / (end - drag_.first));
            first_ = drag_.first;
            clampScroll();
            break;
        }
        case Drag::Scroll: {
            const float room = static_cast<float>(a.scroll.getHeight() - thumb(a).getHeight() - 2);
            if (room > 0) top_ = drag_.top + dy / room * static_cast<float>(edit::kKeys * row_ - a.grid.getHeight());
            clampScroll();
            break;
        }
        case Drag::Seek:
            start_ = juce::jmin(snapped(stepAt(static_cast<float>(p.x)), mods.isAltDown()), kMaxSteps);
            if (onSeek) onSeek(start_);
            break;
        case Drag::Time: selectTime(drag_.step, snapped(stepAt(static_cast<float>(p.x)), mods.isAltDown())); break;
        case Drag::Marker:
        case Drag::Loop: dragMarker(p, mods); break;
        case Drag::Box:
        case Drag::Lasso:
        case Drag::Zoom:
        case Drag::Slice:
            // o ponto do começo fica preso às notas, mesmo que a grade role
            drag_.from = {juce::roundToInt(xFor(drag_.step)), juce::roundToInt(drag_.height - top_)};
            drag_.now = p;
            if (drag_.what == Drag::Lasso) {
                if (drag_.path.isEmpty()) drag_.path.startNewSubPath(drag_.from.toFloat());
                drag_.path.lineTo(p.toFloat());
            }
            if ((drag_.what == Drag::Box || drag_.what == Drag::Lasso) && !drag_.still) dragBox();
            break;
        default: break;
    }
    drag_.now = p;
    repaint();
}

/** As notas andam juntas, em passos do encaixe a partir de onde estavam. Alt: livre; Shift prende a altura e Ctrl, o tempo. */
void PianoRoll::dragMove(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.moving.empty() || drag_.note < 0) return;
    const auto& before = drag_.before;
    const auto& held = before[static_cast<size_t>(drag_.note)];
    float by = snappedMove(held.start, held.start + stepAt(static_cast<float>(p.x)) - drag_.step, mods.isAltDown());
    int keys = keyAt(p.y) - drag_.key;
    if (drag_.still) by = 0, keys = 0;
    if (mods.isShiftDown() && !drag_.copies) keys = 0;
    if (mods.isCtrlDown()) by = 0;
    float first = kMaxSteps, last = 0;
    int low = edit::kKeys, high = 0;
    for (const auto i : drag_.moving) {
        first = juce::jmin(first, before[i].start), last = juce::jmax(last, before[i].start);
        low = juce::jmin(low, before[i].key), high = juce::jmax(high, before[i].key);
    }
    by = juce::jlimit(-first, juce::jmax(0.0f, kMaxSteps - 0.25f - last), by);
    keys = juce::jlimit(-low, edit::kKeys - 1 - high, keys);
    if (near(by, drag_.by) && keys == drag_.keys) return;
    touch();
    if (drag_.copies && !drag_.held && drag_.before.size() + drag_.moving.size() <= tools::kMaxNotes) { // agora sim: a cópia anda e a de antes fica
        drag_.held = true;
        const bool chosen = !selection_.empty();
        edit::Selection made;
        const auto source = drag_.moving;
        for (const auto i : source) {
            if (static_cast<int>(i) == drag_.note) drag_.note = static_cast<int>(drag_.before.size());
            made.push_back(drag_.before.size());
            drag_.before.push_back(notes()[i]);
        }
        drag_.moving = made;
        notes() = drag_.before;
        select(chosen ? made : edit::Selection());
    }
    const bool other = keys != drag_.keys;
    drag_.by = by;
    drag_.keys = keys;
    for (const auto i : drag_.moving) {
        auto& n = notes()[i];
        n.start = drag_.before[i].start + by;
        n.key = keys == 0 ? drag_.before[i].key : toScale(drag_.before[i].key + keys, n.start);
    }
    remember(notes()[static_cast<size_t>(drag_.note)]);
    if (other) hear(notes()[static_cast<size_t>(drag_.note)].key);
    changed();
}

/** Muda o tamanho, também em passos do encaixe a partir do que era. */
void PianoRoll::dragResize(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.moving.empty() || drag_.note < 0 || drag_.still) return;
    const auto& before = drag_.before;
    const auto& held = before[static_cast<size_t>(drag_.note)];
    const bool free = mods.isAltDown(), left = drag_.what == Drag::Left;
    const float size = free || gridSize() <= 0 ? tools::kTick : gridSize();
    if (drag_.what == Drag::Add) { // Shift: a nota nova estica até o mouse
        const float length = juce::jmax(size, snapped(stepAt(static_cast<float>(p.x)), free) - held.start);
        for (const auto i : drag_.moving) notes()[i].length = juce::jmin(length, kMaxSteps - notes()[i].start);
        remember(notes()[static_cast<size_t>(drag_.note)]);
        return changed();
    }
    const float edge = left ? held.start : held.start + held.length;
    const float by = snappedMove(edge, edge + stepAt(static_cast<float>(p.x)) - drag_.step, free);
    if (near(by, drag_.by)) return;
    if (drag_.what == Drag::Both) {
        // com Shift, a divisa entre esta nota e as que começam no fim dela; se não há nenhuma, estica a escolha toda
        edit::Selection next;
        for (size_t i = 0; i < before.size(); ++i)
            if (before[i].channel == held.channel && near(before[i].start, held.start + held.length)) next.push_back(i);
        if (next.empty()) return dragStretch(p, mods);
        float room = kMaxSteps;
        for (const auto i : next) room = juce::jmin(room, before[i].length - tools::kTick);
        const float move = juce::jlimit(tools::kTick - held.length, room, by);
        touch();
        drag_.by = by;
        notes()[static_cast<size_t>(drag_.note)].length = held.length + move;
        for (const auto i : next) notes()[i].start = before[i].start + move, notes()[i].length = before[i].length - move;
        return changed();
    }
    touch();
    drag_.by = by;
    for (const auto i : drag_.moving) {
        const auto& was = before[i];
        auto& n = notes()[i];
        // para antes de sumir: o menor tamanho a que se chega de `size` em `size`
        const float most = std::floor((was.length - tools::kTick) / size + kNear) * size;
        if (left) {
            const float move = juce::jlimit(-was.start, juce::jmax(0.0f, most), by);
            n.start = was.start + move;
            n.length = was.length - move;
        } else {
            n.length = juce::jmin(was.length + juce::jmax(-juce::jmax(0.0f, most), by), kMaxSteps - was.start);
        }
    }
    remember(notes()[static_cast<size_t>(drag_.note)]);
    changed();
}

/** A alça ↔: começos e tamanhos crescem juntos, a partir da primeira nota. Alt: de quarto em quarto do tamanho. */
void PianoRoll::dragStretch(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.still) return;
    float from = kMaxSteps, to = 0;
    for (const auto i : drag_.moving) from = juce::jmin(from, drag_.before[i].start), to = juce::jmax(to, drag_.before[i].start + drag_.before[i].length);
    if (to <= from) return;
    const float dx = stepAt(static_cast<float>(p.x)) - drag_.step;
    float times = mods.isAltDown() ? 1 + std::round(dx / (to - from) * 4) / 4 : (to - from + snappedMove(to, to + dx, false)) / (to - from);
    times = juce::jlimit(0.05f, (kMaxSteps - from) / (to - from), times);
    if (near(times, drag_.by)) return;
    touch();
    drag_.by = times;
    for (const auto i : drag_.moving) {
        notes()[i].start = from + (drag_.before[i].start - from) * times;
        notes()[i].length = juce::jmax(tools::kTick, drag_.before[i].length * times);
    }
    changed();
}

/** Os pincéis: uma nota depois da outra na mesma tecla, sem cobrir as que já existem. */
void PianoRoll::dragPaint(juce::Point<int> p, juce::ModifierKeys mods) {
    const bool drums = drag_.what == Drag::Drums, free = mods.isAltDown();
    if (drag_.copies) return along(drag_.now, p, [&](juce::Point<int> at) { followAt(at, free); });
    float size = gridSize() <= 0 ? 1 : gridSize();
    if (drums && free) size /= 2;
    const float length = drums ? size : fresh(drag_.step, drag_.key).length, every = drums ? size : juce::jmax(tools::kTick, free ? length : std::ceil(length / size - kNear) * size);
    const int last = static_cast<int>(std::floor((stepAt(static_cast<float>(p.x)) - drag_.step) / every + (drums ? 0.0f : 0.5f)));
    if (!drag_.painted.empty() && juce::roundToInt(drag_.painted.back()) == last) return;
    touch();
    if (automatic() && scale(drag_.step).scale < 0) giveKey();
    const bool first = drag_.painted.empty();
    drag_.painted.push_back(static_cast<float>(last));
    notes() = drag_.before;
    for (int turn = juce::jmin(0, last); turn <= juce::jmax(0, last); ++turn) {
        const float start = drag_.step + static_cast<float>(turn) * every;
        if (start < 0 || start >= kMaxSteps - 0.25f || notes().size() + 16 > tools::kMaxNotes) continue;
        for (auto n : stampNotes(start, drag_.key)) {
            n.length = juce::jmin(drums ? length : n.length, kMaxSteps - start);
            if (!edit::overlaps(drag_.before, n.channel, n.key, n.start, n.length - 0.01f)) notes().push_back(n);
        }
    }
    edit::Selection made;
    for (size_t i = drag_.before.size(); i < notes().size(); ++i) made.push_back(i);
    if (first) hear(drag_.key);
    select(std::move(made));
    changed();
}
void PianoRoll::followAt(juce::Point<int> p, bool free) {
    const float at = stepAt(static_cast<float>(p.x));
    const int key = toScale(keyAt(p.y), at);
    if (at < 0 || at >= kMaxSteps - 0.25f) return;
    const float start = snapped(at, free, true);
    float next = kMaxSteps; // a primeira nota depois daqui
    int here = -1;
    bool covered = false;
    for (size_t i = 0; i < notes().size(); ++i) {
        const auto& n = notes()[i];
        if (n.channel != channel()) continue;
        if (at >= n.start && at < n.start + n.length) here = static_cast<int>(i);
        if (n.start > start + kNear) next = juce::jmin(next, n.start);
        covered = covered || (n.start <= start + kNear && n.start + n.length > start + kNear);
    }
    if (here >= 0) {
        auto& n = notes()[static_cast<size_t>(here)];
        if (n.key == key) return;
        touch();
        n.key = key;
    } else {
        if (covered || notes().size() >= tools::kMaxNotes) return;
        touch();
        auto n = fresh(start, key);
        n.length = juce::jmin(n.length, next - start);
        notes().push_back(n);
    }
    hear(key);
    changed();
}

/** Apaga ou silencia as notas por onde o mouse passa. */
void PianoRoll::sweep(juce::Point<int> p) {
    std::vector<size_t> hit;
    along(drag_.now, p, [&](juce::Point<int> at) {
        if (!areas().grid.contains(at)) return;
        int note = noteUnder(at);
        if (note < 0 && o_.editGhosts) note = ghostUnder(at);
        if (note >= 0) hit.push_back(static_cast<size_t>(note));
    });
    std::sort(hit.begin(), hit.end());
    hit.erase(std::unique(hit.begin(), hit.end()), hit.end());
    if (drag_.what == Drag::Mute) hit.erase(std::remove_if(hit.begin(), hit.end(), [this](size_t i) { return notes()[i].muted == drag_.mute; }), hit.end());
    if (hit.empty()) return;
    touch();
    drag_.still = false;
    if (drag_.what == Drag::Mute) {
        for (const auto i : hit) notes()[i].muted = drag_.mute;
    } else {
        deleteNotes(hit);
    }
    changed();
}

void PianoRoll::scrub(juce::Point<int> p) {
    const float at = juce::jlimit(0.0f, kMaxSteps, stepAt(static_cast<float>(p.x)));
    if (!drag_.started) { // o primeiro toque também liga a música
        drag_.started = true;
        if (!playing_ && onPlay) onPlay();
    }
    if (onSeek) onSeek(at);
}

/** As notas que a caixa encosta (ou que o laço cerca), mais as que já estavam escolhidas com Shift. */
void PianoRoll::dragBox() {
    const bool more = drag_.mods.isShiftDown();
    auto now = more ? drag_.chosen : edit::Selection();
    const auto box = juce::Rectangle<int>(drag_.from, drag_.now);
    auto ring = drag_.path;
    if (drag_.what == Drag::Lasso) ring.closeSubPath();
    for (size_t i = 0; i < notes().size(); ++i) {
        if (notes()[i].channel != channel()) continue;
        const auto r = noteArea(notes()[i]);
        if (drag_.what == Drag::Lasso ? !ring.contains(r.getCentre().toFloat()) : !box.intersects(r)) continue;
        now.push_back(i);
    }
    select(tools::wholeGroups(notes(), std::move(now)));
}

void PianoRoll::dragMarker(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.still) return;
    const float at = snapped(stepAt(static_cast<float>(p.x)), mods.isAltDown());
    if (drag_.what == Drag::Loop) { // o fim da volta deste canal
        const int steps = juce::roundToInt(at);
        if (steps < 1 || steps == project_.loopPoint(project_.pattern(), channel())) return;
        touch();
        rack::setLoopPoint(project_.pattern(), channel(), steps);
        return changed();
    }
    if (drag_.note < 0 || drag_.note >= static_cast<int>(markers().size())) return;
    auto moved = markers()[static_cast<size_t>(drag_.note)];
    if (near(moved.step, at)) return;
    touch();
    moved.step = at;
    markers().erase(markers().begin() + drag_.note);
    const auto place = std::upper_bound(markers().begin(), markers().end(), moved, [](const Marker& a, const Marker& b) { return a.step < b.step; });
    drag_.note = static_cast<int>(markers().insert(place, moved) - markers().begin());
    changed();
}

// ---------------- faixa de controle ----------------

void PianoRoll::dragLevel(juce::Point<int> p) {
    auto from = drag_.now, to = p;
    if (drag_.what == Drag::Same) from.y = to.y = drag_.from.y;
    drawLevels(from, to, true);
}
void PianoRoll::drawLevels(juce::Point<int> a, juce::Point<int> b, bool nearest) {
    if (a.x > b.x) std::swap(a, b);
    const auto mine = targets();
    if (mine.empty()) return;
    edit::Selection hit;
    for (const auto i : mine)
        if (const float x = xFor(notes()[i].start); x >= static_cast<float>(a.x) - 1 && x <= static_cast<float>(b.x) + 1) hit.push_back(i);
    if (hit.empty() && nearest) { // longe de todos os palitos, vale o mais perto
        const auto gap = [&](size_t i) { return std::abs(xFor(notes()[i].start) - static_cast<float>(drag_.what == Drag::Straight ? b.x : mouse_.x)); };
        const auto best = *std::min_element(mine.begin(), mine.end(), [&](size_t i, size_t k) { return gap(i) < gap(k); });
        for (const auto i : mine)
            if (near(notes()[i].start, notes()[best].start)) hit.push_back(i);
    }
    const bool usual = drag_.what == Drag::Usual;
    touch();
    for (const auto i : hit) {
        const float turn = b.x == a.x ? 1.0f : juce::jlimit(0.0f, 1.0f, (xFor(notes()[i].start) - static_cast<float>(a.x)) / static_cast<float>(b.x - a.x));
        const float y = static_cast<float>(a.y) + static_cast<float>(b.y - a.y) * turn;
        setLaneValue(notes()[i], usual ? (level_ == kRepeatLevel ? 0.0f : tools::usualLevel(level_)) : levelAt(juce::roundToInt(y)));
        if (std::find(drag_.moving.begin(), drag_.moving.end(), i) == drag_.moving.end()) drag_.moving.push_back(i);
    }
    if (!hit.empty()) remember(notes()[hit.back()]);
    changed();
}
/** Cada nota pintada vai para perto das vizinhas. */
void PianoRoll::smoothLevels() {
    auto which = drag_.moving;
    std::sort(which.begin(), which.end(), [this](size_t a, size_t b) { return notes()[a].start < notes()[b].start; });
    std::vector<float> was;
    for (const auto i : which) was.push_back(laneValue(notes()[i]));
    for (size_t k = 1; k + 1 < which.size(); ++k) setLaneValue(notes()[which[k]], (was[k - 1] + 2 * was[k] + was[k + 1]) / 4);
}

// ---------------- soltar ----------------

void PianoRoll::mouseUp(const juce::MouseEvent& e) {
    finish(e.mods);
    hover(e.getPosition());
}
void PianoRoll::finish(juce::ModifierKeys mods) {
    const auto what = drag_.what;
    if (what == Drag::None) return;
    stopTimer();
    const bool click = drag_.still;
    heard_ = -1;
    switch (what) {
        case Drag::Zoom:
            if (click && drag_.right && drag_.mods.isCtrlDown()) {
                zoomOnSelection();
            } else if (click && drag_.right) { // o direito vai e volta entre os dois zooms
                const View now{stepWidth_, first_, top_, row_};
                if (zoomed_) stepWidth_ = unzoomed_.stepWidth, first_ = unzoomed_.first, top_ = unzoomed_.top, row_ = unzoomed_.row;
                else zoomFar();
                unzoomed_ = now;
                zoomed_ = !zoomed_;
                clampScroll();
            } else if (click) {
                zoomFar();
            } else {
                unzoomed_ = {stepWidth_, first_, top_, row_};
                zoomed_ = true;
                const auto box = juce::Rectangle<int>(drag_.from, drag_.now);
                showRange(stepAt(static_cast<float>(box.getX())), stepAt(static_cast<float>(box.getRight())), keyAt(box.getBottom()), keyAt(box.getY()), 1);
            }
            break;
        case Drag::Slice: sliceAlong(sliceLine(drag_.now, mods.isAltDown())); break;
        case Drag::Straight:
            if (!click) drawLevels(drag_.from, drag_.now, false);
            break;
        case Drag::Level:
            if (o_.smoothLevels && drag_.moving.size() > 2) {
                smoothLevels();
                changed();
            }
            break;
        case Drag::Lane:
            prefs::set("piano.faixa", o_.laneHeight);
            setOption("piano.faixa.oculta", o_.laneHidden);
            break;
        case Drag::Marker:
            if (click && drag_.note >= 0 && drag_.note < static_cast<int>(markers().size())) { // um clique leva a música para ele
                start_ = markers()[static_cast<size_t>(drag_.note)].step;
                if (onSeek) onSeek(start_);
            }
            break;
        default: break;
    }
    drag_ = {};
    updateTools();
    repaint();
}

juce::Line<float> PianoRoll::sliceLine(juce::Point<int> p, bool free) const {
    const auto top = [&](int y) { return static_cast<float>(yFor(keyAt(y))); };
    const auto at = [&](int x) { return xFor(snapped(stepAt(static_cast<float>(x)), free)); };
    const auto from = drag_.from;
    // as pontas cobrem as linhas inteiras das teclas
    const bool down = p.y >= from.y;
    const float a = free ? static_cast<float>(from.y) : top(from.y) + (down ? 0 : static_cast<float>(row_));
    const float b = free ? static_cast<float>(p.y) : top(p.y) + (down ? static_cast<float>(row_) : 0);
    return {at(from.x), a, at(p.x), b};
}
/** Corta cada nota onde a linha passa por ela. */
void PianoRoll::sliceAlong(juce::Line<float> line) {
    struct Cut {
        size_t note;
        float at;
    };
    std::vector<Cut> cuts;
    const float top = juce::jmin(line.getStartY(), line.getEndY()), bottom = juce::jmax(line.getStartY(), line.getEndY());
    for (size_t i = 0; i < notes().size(); ++i) {
        const auto& n = notes()[i];
        if (n.channel != channel() || (!selection_.empty() && !isChosen(i))) continue;
        const float y = static_cast<float>(noteArea(n).getCentreY());
        if (y < top || y > bottom) continue;
        const float turn = bottom - top < 0.01f ? 0 : (y - line.getStartY()) / (line.getEndY() - line.getStartY());
        const float at = stepAt(line.getStartX() + (line.getEndX() - line.getStartX()) * turn);
        if (at > n.start + tools::kTick / 2 && at < n.start + n.length - tools::kTick / 2) cuts.push_back({i, at});
    }
    if (cuts.empty()) return;
    edit([&] {
        auto now = selection_;
        for (const auto& c : cuts) {
            if (notes().size() >= tools::kMaxNotes) break;
            if (edit::slice(notes(), c.note, c.at) && isChosen(c.note)) now.push_back(notes().size() - 1);
        }
        select(std::move(now));
    });
}

// ---------------- o tempo passa com o botão apertado ----------------

/** Meio segundo parado: o clique vira copiar, cortar, colar ou trocar o tipo da nota nova. */
void PianoRoll::held() {
    drag_.at = juce::Time::getMillisecondCounter();
    if (drag_.what == Drag::Erase && drag_.right && !drag_.started) {
        drag_.held = true;
        begin(Drag::Slice);
        return;
    }
    if (drag_.what != Drag::Move || drag_.note < 0) return;
    if (drag_.started) { // a nota acabou de entrar: normal, slide, portamento
        for (const auto i : drag_.moving) {
            auto& n = notes()[i];
            const bool slide = n.slide, porta = n.porta;
            n.slide = !slide && !porta;
            n.porta = slide;
            drag_.before[i] = n;
        }
        return changed();
    }
    if (const int left = chainUnder(drag_.from); left >= 0) { // no ponto entre duas notas ligadas: cola
        const auto n = notes()[static_cast<size_t>(left)];
        edit::Selection both{static_cast<size_t>(left)};
        for (size_t i = 0; i < notes().size(); ++i)
            if (notes()[i].channel == n.channel && notes()[i].key == n.key && near(notes()[i].start, n.start + n.length)) both.push_back(i);
        drag_ = {};
        stopTimer();
        edit([&] { edit::glue(notes(), both); select({}); });
        return;
    }
    drag_.copies = true;
}
void PianoRoll::scrollBy(Arrow way) {
    if (way == Arrow::Left) first_ -= 2;
    if (way == Arrow::Right) first_ += 2;
    if (way == Arrow::Up) top_ -= static_cast<float>(row_);
    if (way == Arrow::Down) top_ += static_cast<float>(row_);
    clampScroll();
    repaint();
}
void PianoRoll::timerCallback() {
    const auto now = juce::Time::getMillisecondCounter();
    if (drag_.what == Drag::Button) {
        if (now - drag_.at > 350) scrollBy(drag_.arrow);
        return;
    }
    if (drag_.still) {
        if (o_.hold && now - drag_.at >= kHold && !drag_.copies) held();
        return;
    }
    // perto das bordas a grade anda sozinha
    using D = Drag;
    const auto is = [this](std::initializer_list<D> list) { return std::find(list.begin(), list.end(), drag_.what) != list.end(); };
    const bool across = is({D::Move, D::Right, D::Left, D::Both, D::Stretch, D::Add, D::Paint, D::Drums, D::Box, D::Lasso, D::Zoom, D::Slice, D::Time, D::Seek, D::Marker, D::Loop});
    const bool tall = is({D::Move, D::Box, D::Lasso, D::Zoom, D::Slice, D::Pitches, D::Keys}) || (drag_.what == D::Paint && drag_.copies);
    if (!across && !tall) return;
    const auto grid = areas().grid;
    const auto beyond = [](int at, int low, int high) { return at < low ? at - low : at > high ? at - high : 0; };
    const auto speed = [](int over) { return static_cast<float>(juce::jlimit(-60, 60, over)) * 0.4f; };
    const float dx = across ? speed(beyond(drag_.now.x, grid.getX(), grid.getRight())) : 0, dy = tall ? speed(beyond(drag_.now.y, grid.getY(), grid.getBottom())) : 0;
    if (std::abs(dx) < 0.1f && std::abs(dy) < 0.1f) return;
    const float first = first_, top = top_;
    first_ += dx / stepWidth_;
    top_ += dy;
    clampScroll();
    if (!near(first, first_) || !near(top, top_)) dragged(drag_.now, drag_.mods);
}

// ---------------- por cima ----------------

int PianoRoll::markerUnder(juce::Point<int> p) const {
    if (!areas().flags.contains(p)) return -1;
    for (size_t i = project_.pattern().markers.size(); i-- > 0;)
        if (flagArea(i).contains(p)) return static_cast<int>(i);
    return -1;
}
int PianoRoll::zoneAt(juce::Point<int> p) const {
    const auto a = areas();
    int zone = 0;
    for (const auto& r : {a.left, a.right, a.size, a.up, a.down, a.zoom, a.control, a.splitter, thumb(a), a.lane, loopFlag()}) {
        ++zone;
        if (r.contains(p)) return zone;
    }
    if (const int marker = markerUnder(p); marker >= 0) return 100 + marker;
    if (const auto handle = stretchHandle(); handle.x >= 0 && juce::Rectangle<int>(20, 16).withCentre(handle).contains(p)) return 50;
    return 0;
}
void PianoRoll::hover(juce::Point<int> p) {
    const int zone = zoneAt(mouse_), before = hovered_, group = before >= 0 && before < static_cast<int>(notes().size()) ? notes()[static_cast<size_t>(before)].group : 0;
    const auto old = mouse_;
    mouse_ = p;
    hovered_ = areas().grid.contains(p) ? noteUnder(p) : -1;
    const int now = hovered_ >= 0 ? notes()[static_cast<size_t>(hovered_)].group : 0;
    setMouseCursor(cursorAt(p));
    if (zoneAt(p) != zone || now != group) repaint();
    if (tool_ == Tool::Playback) repaint(old.x - 1, 0, 3, getHeight()), repaint(p.x - 1, 0, 3, getHeight());
}
void PianoRoll::circle(juce::Point<int> p) {
    if (!o_.lasso || !selection_.empty() || !areas().grid.contains(p)) return trail_.clear();
    const auto now = p.toFloat();
    if (!trail_.empty() && trail_.back().getDistanceFrom(now) < 4) return;
    trail_.push_back(now);
    if (trail_.size() > 160) trail_.erase(trail_.begin());
    if (trail_.size() < 8) return;
    const juce::Line<float> newest(trail_[trail_.size() - 2], now);
    for (size_t i = 0; i + 5 < trail_.size(); ++i) { // o caminho cruzou com ele mesmo: a volta fechou
        juce::Point<float> cross;
        if (!juce::Line<float>(trail_[i], trail_[i + 1]).intersects(newest, cross)) continue;
        juce::Path ring;
        ring.startNewSubPath(cross);
        for (size_t k = i + 1; k + 1 < trail_.size(); ++k) ring.lineTo(trail_[k]);
        ring.closeSubPath();
        edit::Selection inside;
        for (size_t n = 0; n < notes().size(); ++n)
            if (notes()[n].channel == channel() && ring.contains(noteArea(notes()[n]).getCentre().toFloat())) inside.push_back(n);
        trail_.clear();
        if (!inside.empty()) select(tools::wholeGroups(notes(), std::move(inside)));
        return;
    }
}
void PianoRoll::mouseMove(const juce::MouseEvent& e) {
    if (project_.channels.empty()) return;
    hover(e.getPosition());
    circle(e.getPosition());
}
void PianoRoll::mouseExit(const juce::MouseEvent&) {
    if (drag_.what != Drag::None || project_.channels.empty()) return;
    hover({-1, -1});
    repaint();
}

juce::MouseCursor PianoRoll::cursorAt(juce::Point<int> p) const {
    using C = juce::MouseCursor;
    const auto a = areas();
    if (a.splitter.contains(p)) return C::UpDownResizeCursor;
    if (a.map.contains(p)) {
        const auto view = mapView(a);
        return std::abs(static_cast<float>(p.x) - view.getStart()) < 4 || std::abs(static_cast<float>(p.x) - view.getEnd()) < 4 ? C::LeftRightResizeCursor : C::NormalCursor;
    }
    if (a.size.contains(p) || a.zoom.contains(p)) return C::UpDownResizeCursor;
    if (!a.grid.contains(p) || ghostPanel_.contains(p)) return C::NormalCursor;
    if (tool_ == Tool::Draw || tool_ == Tool::Paint || tool_ == Tool::Select) {
        if (const auto grip = gripAt(noteUnder(p), p); grip != Grip::None) return grip == Grip::Middle ? C::DraggingHandCursor : C::LeftRightResizeCursor;
    }
    // a ponta do desenho da ferramenta marca o lugar; igual nos dois sistemas
    static const std::array<juce::MouseCursor, kTools> cursors = [] {
        static const char* const kIcons[kTools] = {"draw", "paint", "paintsteps", "erase", "mute", "slice", "select", "zoom", "playback"};
        std::array<juce::MouseCursor, kTools> list;
        for (size_t i = 0; i < kTools; ++i) {
            const auto tool = static_cast<Tool>(i);
            if (tool == Tool::Select || tool == Tool::Zoom) {
                list[i] = juce::MouseCursor(C::CrosshairCursor);
                continue;
            }
            juce::Image image(juce::Image::ARGB, 22, 22, true);
            juce::Graphics g(image);
            for (const auto by : {juce::Point<float>(-1, 0), juce::Point<float>(1, 0), juce::Point<float>(0, -1), juce::Point<float>(0, 1)})
                theme::drawIcon(g, kIcons[i], juce::Rectangle<float>(3, 3, 16, 16).translated(by.x, by.y), juce::Colour(0xff14191c), 16);
            theme::drawIcon(g, kIcons[i], juce::Rectangle<float>(3, 3, 16, 16), juce::Colours::white, 16);
            const bool tip = tool == Tool::Draw || tool == Tool::Paint || tool == Tool::Drums;
            list[i] = juce::MouseCursor(image, tip ? 4 : 11, tip ? 18 : 11);
        }
        return list;
    }();
    return cursors[static_cast<size_t>(tool_)];
}

void PianoRoll::mouseDoubleClick(const juce::MouseEvent& e) {
    if (project_.channels.empty() || !e.mods.isLeftButtonDown() || !areas().grid.contains(e.getPosition())) return;
    if (tool_ != Tool::Draw && tool_ != Tool::Paint && tool_ != Tool::Select) return;
    if (const int note = noteUnder(e.getPosition()); note >= 0) {
        finish(e.mods);
        noteBox(note);
    }
}

// ---------------- roda ----------------

void PianoRoll::mouseMagnify(const juce::MouseEvent& e, float scale) { zoomTo(stepWidth_ * scale, static_cast<float>(e.x)); }

void PianoRoll::wheelCheckpoint() {
    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastWheel_ > 700) checkpoint();
    lastWheel_ = now;
}
/** O nível que a faixa mostra: das notas escolhidas, da nota debaixo do mouse ou da mais perto. */
void PianoRoll::wheelLevel(juce::Point<int> p, float notches, bool fine) {
    const auto mine = targets();
    if (mine.empty()) return;
    edit::Selection which = selection_;
    if (which.empty()) {
        if (const int note = noteUnder(p); note >= 0) which = {static_cast<size_t>(note)};
        else {
            const auto gap = [&](size_t i) { return std::abs(xFor(notes()[i].start) - static_cast<float>(p.x)); };
            which = {*std::min_element(mine.begin(), mine.end(), [&](size_t a, size_t b) { return gap(a) < gap(b); })};
        }
    }
    wheelCheckpoint();
    const float by = level_ == kRepeatLevel ? 1.0f / static_cast<float>(std::size(kRepeats) - 1) : kLevelNotch * (fine ? 0.25f : 1.0f);
    for (const auto i : which) setLaneValue(notes()[i], juce::jlimit(0.0f, 1.0f, laneValue(notes()[i]) + by * notches));
    remember(notes()[which.back()]);
    changed();
}
void PianoRoll::wheelNudge(juce::Point<int> p, int by) {
    auto which = selection_;
    if (const int note = noteUnder(p); which.empty() && note >= 0) which = tools::wholeGroups(notes(), {static_cast<size_t>(note)});
    if (which.empty()) return;
    const float steps = snap() * static_cast<float>(by);
    for (const auto i : which)
        if (notes()[i].start + steps < 0 || notes()[i].start + steps >= kMaxSteps - 0.25f) return;
    wheelCheckpoint();
    for (const auto i : which) notes()[i].start += steps;
    changed();
}

void PianoRoll::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (project_.channels.empty()) return;
    float turn = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? -wheel.deltaX : wheel.deltaY; // com Shift, a roda pode vir de lado
    if (wheel.isReversed) turn = -turn;
    if (std::abs(turn) < 0.0001f) return;
    const float notches = std::abs(turn) >= 0.1f ? (turn > 0 ? 1.0f : -1.0f) : turn / 0.2f; // os touchpads mandam pedacinhos
    const int by = notches > 0 ? 1 : -1;
    const auto a = areas();
    const auto p = e.getPosition();
    const auto mods = e.mods;
    const auto sideways = [&](float steps) {
        first_ -= notches * steps;
        clampScroll();
        repaint();
    };
    if (mods.isRightButtonDown()) { // com o direito apertado, a roda troca de ferramenta
        drag_ = {};
        stopTimer();
        return setTool(static_cast<Tool>((static_cast<int>(tool_) - by + kTools) % kTools));
    }
    if (a.control.contains(p)) return setLevel((level_ - by + kRepeatLevel + 1) % (kRepeatLevel + 1));
    if (a.map.contains(p)) return sideways(6);
    if (a.ruler.contains(p) || a.flags.contains(p)) return zoomTo(stepWidth_ * std::pow(std::sqrt(kNotch), notches), static_cast<float>(p.x));
    const bool level = mods.isAltDown() && !mods.isShiftDown();
    const bool nudge = o_.wheelNudges ? mods.isShiftDown() && !mods.isAltDown() : mods.isShiftDown() && mods.isAltDown();
    if (level) return wheelLevel(p, notches, mods.isCtrlDown());
    if (nudge) return wheelNudge(p, by);
    if (mods.isShiftDown()) return sideways(2);
    if (mods.isCtrlDown()) return zoomTo(stepWidth_ * std::pow(kNotch, notches), static_cast<float>(p.x));
    top_ -= notches * 3 * static_cast<float>(row_);
    clampScroll();
    hover(p);
    repaint();
}

// ---------------- dicas ----------------

/** O que o painel de dicas mostra: o lugar à esquerda e, à direita, a tecla ou o valor. */
juce::String PianoRoll::getTooltip() {
    if (project_.channels.empty()) return {};
    const auto a = areas();
    const auto p = getMouseXYRelative();
    const float step = juce::jmax(0.0f, stepAt(static_cast<float>(p.x)));
    const auto at = [&](float s) { return project_.placeText(s, Mode::Pattern); };
    const auto key = [](int k) { return noteName(k) + " / " + juce::String(k); };
    const auto length = [&](float steps) {
        const int ticks = juce::roundToInt(steps * 24), bar = project_.meterOf(project_.pattern()).barSteps() * 24;
        return juce::String(ticks / bar) + ":" + juce::String(ticks % bar / 24).paddedLeft('0', 2) + ":" + juce::String(ticks % 24).paddedLeft('0', 2);
    };
    if (a.corner.contains(p)) {
        if (p.x >= 52 && p.y < 21) return i18n::tr("Portamento") + "\tO";
        if (p.x >= 52 && p.y >= a.corner.getBottom() - 20) return i18n::tr("Slide") + "\tS";
        return i18n::tr("Grupo de cor / canal MIDI") + " " + juce::String(colour_ + 1);
    }
    if (a.size.contains(p)) return i18n::tr(utf8("Mudar o tamanho das notas"));
    if (a.zoom.contains(p)) return i18n::tr(utf8("Zoom do valor"));
    if (a.control.contains(p)) return i18n::tr(utf8("O que a faixa mostra"));
    if (a.splitter.contains(p)) return "\t" + i18n::tr(utf8("Direito ou dois cliques: esconder ou mostrar"));
    if (a.ruler.contains(p) || a.flags.contains(p)) {
        const int seconds = static_cast<int>(project_.secondsAt(step, Mode::Pattern));
        return at(step) + "\t" + juce::String(seconds / 60) + "'" + juce::String(seconds % 60).paddedLeft('0', 2) + "''";
    }
    if (a.keys.contains(p)) return "\t" + key(juce::jlimit(0, edit::kKeys - 1, keyAt(p.y)));
    if (a.lane.contains(p)) return at(step) + "\t" + laneText(levelAt(p.y));
    if (!a.grid.contains(p)) return {};
    if (const int i = noteUnder(p); i >= 0) {
        const auto& n = notes()[static_cast<size_t>(i)];
        auto text = at(n.start) + " " + i18n::tr("por") + " " + length(n.length) + "\t";
        if (n.slide) text << i18n::tr(utf8("Slide até")) << " ";
        return text + key(n.key);
    }
    auto text = at(step) + "\t" + key(juce::jlimit(0, edit::kKeys - 1, keyAt(p.y)));
    if (const auto s = scale(); o_.highlight == 2 && s.scale >= 0) text = noteName(s.root).dropLastCharacters(1) + " " + i18n::tr(utf8(scales::kScales[static_cast<size_t>(s.scale)].name)) + "\t" + key(keyAt(p.y));
    return text;
}
