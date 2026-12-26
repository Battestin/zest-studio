// Playlist: mouse. O que cada botão faz depende da ferramenta e do tipo em foco; as contas partem sempre de como as coisas
// eram antes do gesto, para nada se acumular enquanto o mouse anda.
#include "Typing.hpp"
#include "Gestures.hpp"
#include "Playlist.hpp"
#include "Prefs.hpp"

using namespace gestures;
using theme::utf8;

namespace {
constexpr float kNear = 0.0005f;
constexpr float kZoomNotch = 1.165f;    // o zoom de cada volta da roda
constexpr float kDecibelsPerPixel = 0.05f, kFadeTensionPerPixel = 1 / 112.5f, kTensionPerPixel = 1 / 200.0f, kLevelPerPixel = 0.82f;
constexpr int kEdgeWidth = 6;           // a ponta que muda o tamanho
constexpr int kGroupAt = 30;            // puxando o divisor até aqui acima da pista, ela entra no grupo da de cima
bool near(float a, float b) { return std::abs(a - b) < kNear; }
juce::String percent(float part) { return juce::String(juce::roundToInt(part * 100)) + "%"; }
/** Minutos'segundos.milésimos''. */
juce::String clock(double seconds) {
    const auto all = static_cast<juce::int64>(std::llround(juce::jmax(0.0, seconds) * 1000));
    return juce::String(all / 60000) + "'" + juce::String(all / 1000 % 60).paddedLeft('0', 2) + "." + juce::String(all % 1000).paddedLeft('0', 3) + "''";
}
} // namespace

void Playlist::begin(Drag what) {
    drag_.what = what;
    startTimer(30);
}
void Playlist::touch() {
    if (drag_.started) return;
    drag_.started = true;
    checkpoint();
}

// ---------------- o que há debaixo do mouse ----------------

int Playlist::clipUnder(juce::Point<int> p) const {
    if (!areas().grid.contains(p)) return -1;
    int best = -1;
    const int t = trackAt(p.y);
    for (size_t i = 0; i < clips().size(); ++i)
        if (clips()[i].track == t && areaOf(clips()[i]).contains(p) && (best < 0 || above(clips()[static_cast<size_t>(best)], clips()[i]))) best = static_cast<int>(i);
    return best;
}

Playlist::Spot Playlist::spotAt(juce::Point<int> p) const {
    if (!areas().grid.contains(p)) return {};
    const auto q = p.toFloat();
    const bool hands = tool_ == Tool::Draw || tool_ == Tool::Paint || tool_ == Tool::Select; // as que mexem por dentro do bloco
    if (hands && focus_ == ClipSource::Automation && !o_.stepping) { // os pontos passam um pouco das bordas do bloco
        Spot best;
        float nearest = 7;
        for (size_t i = 0; i < clips().size(); ++i) {
            const auto& c = clips()[i];
            if (!c.isAutomation() || c.track != trackAt(p.y)) continue;
            const auto r = areaOf(c), body = bodyOf(c);
            const auto* lane = laneOf(c);
            if (body.isEmpty() || p.y < body.getY() - 2 || !r.expanded(6, 0).contains(p) || lane == nullptr || lane->modulator != zest::Modulator::None) continue;
            for (size_t k = 0; k < lane->points.size(); ++k)
                for (const bool between : {false, true}) {
                    if (between && (k + 1 >= lane->points.size() || lane->points[k].bend == zest::Bend::Hold || (lane->points[k + 1].step - lane->points[k].step) * stepWidth_ < 12)) continue;
                    const auto at = pointOf(c, *lane, k, between);
                    if (at.x < static_cast<float>(r.getX()) - 1 || at.x > static_cast<float>(r.getRight()) + 1) continue;
                    if (const float away = at.getDistanceFrom(q) + (between ? 2.0f : 0.0f); away < nearest) nearest = away, best = {between ? Part::Bend : Part::Point, static_cast<int>(i), static_cast<int>(k)};
                }
        }
        if (best.part != Part::None) return best;
    }

    const int index = clipUnder(p);
    if (index < 0) return {};
    const auto i = static_cast<size_t>(index);
    const auto& c = clips()[i];
    const auto r = areaOf(c), body = bodyOf(c);
    const int edge = juce::jlimit(1, kEdgeWidth, r.getWidth() / 4);
    const bool right = p.x >= r.getRight() - edge, left = o_.resizeLeft && p.x < r.getX() + edge;
    if (body.isEmpty() || p.y < body.getY()) {
        const int name = o_.keepLabels ? juce::jmax(r.getX(), juce::jmin(gridX_, r.getRight() - 24)) : r.getX();
        if (right) return {Part::Right, index};
        if (left && p.x < r.getX() + juce::jmin(edge, 3)) return {Part::Left, index};
        return {r.getWidth() >= 16 && p.x >= name && p.x < name + 14 ? Part::Icon : Part::Title, index};
    }
    if (hands && c.isAudio()) {
        const double begin = project_.secondsAt(c.start, Mode::Song), speed = project_.clipSpeed(c);
        for (size_t k = 1; k < c.warp.size(); ++k) {
            if (c.warp[k].to <= c.offset || c.warp[k].to >= c.offset + c.duration) continue;
            const float x = xFor(static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, begin + (c.warp[k].to - c.offset) / speed)));
            if (std::abs(q.x - x) <= 5 && p.y >= body.getBottom() - 9) return {Part::Warp, index, static_cast<int>(k)};
        }
        if (audioShown() && r.getWidth() >= 14) {
            for (const auto part : {Part::TensionIn, Part::TensionOut}) {
                if (!(part == Part::TensionIn ? c.in : c.out).manual) continue;
                if (const auto at = handleOf(i, part); at && at->getDistanceFrom(q) < 6) return {part, index};
            }
            for (const auto part : {Part::FadeIn, Part::FadeOut}) {
                const auto at = handleOf(i, part);
                const float ahead = (q.x - at->x) * (part == Part::FadeIn ? 1.0f : -1.0f); // o triângulo aponta para dentro
                if (p.y < body.getY() + 10 && ahead >= -4 && ahead <= 10) return {part, index};
            }
            if (const auto at = handleOf(i, Part::Gain); r.getWidth() >= 24 && std::abs(q.x - at->x) <= 8 && p.y >= body.getBottom() - 9) return {Part::Gain, index};
        }
    }
    if (c.isAutomation() && focus_ == ClipSource::Automation) return {Part::Body, index}; // aqui o tamanho só muda pelo título
    return {right ? Part::Right : left ? Part::Left : Part::Body, index};
}

int Playlist::markerUnder(juce::Point<int> p) const {
    if (!areas().flags.contains(p)) return -1;
    for (size_t i = project_.markers.size(); i-- > 0;)
        if (flagArea(i).contains(p)) return static_cast<int>(i);
    return -1;
}
int Playlist::tempoUnder(juce::Point<int> p) const {
    if (!areas().flags.contains(p)) return -1;
    for (size_t i = project_.tempoChanges.size(); i-- > 0;)
        if (tempoArea(i).contains(p)) return static_cast<int>(i);
    return -1;
}

/** 1: o "+" do canto; 2 a 4: os ícones do foco; 5 a 7: as opções dele; depois, o resto do que acende. */
int Playlist::zoneAt(juce::Point<int> p) const {
    const auto a = areas();
    if (a.add.contains(p)) return 1;
    if (performing() && a.box.contains(p)) return queueButton(a).contains(p) ? 8 : 0;
    if (a.box.contains(p)) {
        const int x = p.x - a.box.getX();
        if (p.y < 20) return x < 29 ? 2 : x < 55 ? 3 : 4;
        if (p.y < a.box.getBottom() - 19) return 0;
        if (focus_ == ClipSource::Automation) return x < 50 ? 5 : 6;
        return x < 28 ? 5 : x < 54 ? 6 : 7;
    }
    int zone = 10;
    for (const auto& r : {a.left, a.right, a.size, a.up, a.down, thumb(a), a.splitter}) {
        ++zone;
        if (r.contains(p)) return zone;
    }
    if (a.heads.contains(p)) {
        const int t = trackAt(p.y);
        if (lampOf(t).contains(p)) return 1000 + t * 8;
        if (foldOf(t).contains(p)) return 1001 + t * 8;
        for (int which = 0; which < 3; ++which)
            if (inputOf(t, which).contains(p)) return 1002 + which + t * 8;
    }
    if (const int marker = markerUnder(p); marker >= 0) return 10000 + marker;
    if (const int tempo = tempoUnder(p); tempo >= 0) return 20000 + tempo;
    return 0;
}

// ---------------- apertar ----------------

void Playlist::mouseDown(const juce::MouseEvent& e) {
    if (drag_.what != Drag::None && drag_.what != Drag::Pan) { // outro botão no meio de um gesto não faz nada
        if (!e.mods.isLeftButtonDown() || !e.mods.isRightButtonDown()) finish(e.mods);
        return;
    }
    press(e);
    hover(e.getPosition());
    repaint();
}

void Playlist::press(const juce::MouseEvent& e) {
    const auto a = areas();
    const auto p = e.getPosition();
    drag_ = {};
    drag_.from = drag_.now = p;
    drag_.mods = e.mods;
    drag_.right = e.mods.isRightButtonDown();
    drag_.step = stepAt(static_cast<float>(p.x));
    drag_.height = top_ + p.y;
    drag_.track = trackAt(p.y);
    drag_.first = first_;
    drag_.top = top_;
    drag_.at = juce::Time::getMillisecondCounter();
    for (const auto& c : clips()) drag_.chosen.push_back(c.chosen);
    const auto arrow = [this](Arrow way) {
        drag_.arrow = way;
        scrollBy(way);
        begin(Drag::Button);
    };
    if (a.splitter.contains(p)) return begin(Drag::Splitter);
    if (a.add.contains(p) || a.box.contains(p)) return pressCorner(e, a);
    if (a.left.contains(p)) return arrow(Arrow::Left);
    if (a.right.contains(p)) return arrow(Arrow::Right);
    if (a.up.contains(p)) return arrow(Arrow::Up);
    if (a.down.contains(p)) return arrow(Arrow::Down);
    if (a.map.contains(p)) return pressMap(e, a);
    if (performing()) return pressLive(e, a);
    if (a.ruler.contains(p) || a.flags.contains(p)) return pressRuler(e);
    if (a.heads.contains(p) || a.gutter.contains(p)) return pressHead(e, a);
    if (a.grid.contains(p)) return pressGrid(e);
    if (a.size.contains(p)) {
        drag_.value = static_cast<float>(o_.level);
        return begin(Drag::Level);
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

/** O canto: o "+" das pistas, os ícones do foco e as opções do tipo em foco. */
void Playlist::pressCorner(const juce::MouseEvent& e, const Areas& a) {
    const int zone = zoneAt(e.getPosition());
    if (zone == 1) {
        if (drag_.right) return addAudioTrack();
        MenuBuilder m;
        fillAdd(m);
        menuOpen_ = true;
        return m.showAt(*this, {a.add.getX() + 27, a.add.getBottom() - 19}, [safe = SafePointer<Playlist>(this)](int) { // do lado do "+"
            if (safe == nullptr) return;
            safe->menuOpen_ = false;
            safe->repaint();
        });
    }
    if (zone < 2) return;
    if (zone == 8) {
        queueing_ = !queueing_;
        return repaint();
    }
    if (drag_.right) return focusMenu(zone);
    if (zone <= 4) return setFocus(zone == 2 ? ClipSource::Audio : zone == 3 ? ClipSource::Automation : ClipSource::Pattern);
    if (focus_ == ClipSource::Pattern) return setOption("playlist.cornotas", zone - 5);
    if (focus_ == ClipSource::Automation) return zone == 5 ? setOption("playlist.passos", !o_.stepping) : setOption("playlist.deslizar", !o_.sliding);
    if (zone == 5) setOption("playlist.fades", !o_.fades);
    else if (zone == 6) setOption("playlist.zero", !o_.quiet);
    else setOption("playlist.esticar", !o_.stretch);
}

void Playlist::pressMap(const juce::MouseEvent& e, const Areas& a) {
    const auto view = mapView(a);
    const auto x = static_cast<float>(e.x);
    if (std::abs(x - view.getStart()) < 4) begin(Drag::MapLeft);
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

/**
 * Tocando no modo performance, o esquerdo dispara e o direito para: um clipe ou, na régua, a coluna inteira. Ctrl dispara o
 * grupo do clipe (na régua, soma a coluna ao que toca), Shift põe na fila e Alt não espera a divisão.
 */
void Playlist::pressLive(const juce::MouseEvent& e, const Areas& a) {
    const auto p = e.getPosition();
    const auto mods = e.mods;
    const auto stop = [this, mods](std::vector<int> tracks) {
        host.perform([this, mods, &tracks](live::Player& player, float now) {
            for (const int t : tracks) player.halt(project_, t, now, mods.isAltDown());
        });
    };
    if (a.heads.contains(p) || a.gutter.contains(p)) {
        const int t = drag_.track, bottom = yFor(t) + heightOf(t);
        if (drag_.right || lampOf(t).contains(p) || foldOf(t).contains(p) || p.y >= bottom - 3) return pressHead(e, a);
        return stop({t});
    }
    if (a.size.contains(p)) {
        drag_.value = static_cast<float>(o_.level);
        return begin(Drag::Level);
    }
    if (a.scroll.contains(p)) return begin(Drag::Scroll);
    if (mods.isMiddleButtonDown()) return begin(Drag::Pan);
    Chosen which;
    bool alone = false;
    if (a.ruler.contains(p) || a.flags.contains(p)) {
        const int marker = markerUnder(p);
        const int column = live::columnAt(project_, marker >= 0 ? markers()[static_cast<size_t>(marker)].step : drag_.step);
        if (column < 0) return;
        which = live::inColumn(project_, column);
        alone = !mods.isCtrlDown() && !mods.isShiftDown() && !queueing_;
        if (which.empty() && !alone) return;
    } else if (a.grid.contains(p)) {
        const int clip = spotAt(p).clip;
        if (clip < 0 || !live::inZone(project_, clips()[static_cast<size_t>(clip)])) return;
        if (mods.isCtrlDown()) which = live::sceneOf(project_, static_cast<size_t>(clip));
        else which = {static_cast<size_t>(clip)};
    } else {
        return;
    }
    if (drag_.right) {
        std::vector<int> tracks;
        for (const auto i : which) tracks.push_back(clips()[i].track);
        std::sort(tracks.begin(), tracks.end());
        tracks.erase(std::unique(tracks.begin(), tracks.end()), tracks.end());
        return stop(tracks);
    }
    const live::How how{mods.isShiftDown() || queueing_, mods.isAltDown(), alone};
    host.perform([this, &which, how](live::Player& player, float now) {
        player.scene(project_, which, now, how);
        launched_ = player.touched();
    });
    begin(Drag::Launch);
}

/** A régua: um clique leva a música para lá; Ctrl ou dois cliques escolhem um tempo; o direito leva a borda mais perto dele. */
void Playlist::pressRuler(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const int marker = markerUnder(p), tempo = marker < 0 ? tempoUnder(p) : -1;
    if (marker >= 0 || tempo >= 0) {
        const auto at = static_cast<size_t>(juce::jmax(marker, tempo));
        drag_.item = static_cast<int>(at);
        if (drag_.right) return marker >= 0 ? markerMenu(marker, markers()[at].step) : tempoMenu(tempo);
        if (e.getNumberOfClicks() < 2) return begin(marker >= 0 ? Drag::Marker : Drag::Tempo);
        if (marker < 0) return askTempo(project_.tempoChanges[at].step, tempo);
        const float from = markers()[at].step; // dois cliques: o tempo até o próximo marcador
        return selectTime(from, at + 1 < markers().size() ? markers()[at + 1].step : juce::jmax(from, project_.songLength()));
    }
    drag_.step = snapped(drag_.step, e.mods.isAltDown());
    if (drag_.right) {
        if (areas().flags.contains(p)) return markerMenu(-1, drag_.step);
        if (!timeChosen()) return;
        const bool start = std::abs(drag_.step - project_.loopStart) < std::abs(drag_.step - project_.loopEnd);
        drag_.step = start ? project_.loopEnd : project_.loopStart; // a outra borda fica
        begin(Drag::Time);
        return dragged(p, e.mods);
    }
    if (e.mods.isCtrlDown() || e.getNumberOfClicks() == 2) {
        selectTime(drag_.step, drag_.step);
        return begin(Drag::Time);
    }
    begin(Drag::Seek);
    dragged(p, e.mods);
}

void Playlist::pressHead(const juce::MouseEvent& e, const Areas& a) {
    const int t = drag_.track, bottom = yFor(t) + heightOf(t);
    const auto p = e.getPosition();
    const auto mods = e.mods;
    if (const int over = p.y >= bottom - 3 ? t : p.y < yFor(t) + 2 ? t - 1 : -1; over >= 0 && !drag_.right && heightOf(over) > 0) { // a borda de baixo de uma pista
        if (mods.isAltDown()) return edit([&] { track(over).size = 1, track(over).height = 0; });
        drag_.track = over;
        drag_.value = static_cast<float>(heightOf(over));
        return begin(Drag::TrackSize);
    }
    if (lampOf(t).contains(p)) {
        if (mods.isShiftDown()) return edit([&] { track(t).lockMute = !track(t).lockMute; });
        return drag_.right || mods.isCtrlDown() ? toggleSolo(t, mods.isAltDown()) : toggleMute(t, mods.isAltDown());
    }
    if (foldOf(t).contains(p)) return edit([&] { track(t).collapsed = !track(t).collapsed; });
    for (int which = 0; which < 3; ++which)
        if (inputOf(t, which).contains(p) && host.pressInput) return host.pressInput(track(t).target, which);
    if (drag_.right) {
        if (!trackChosen(t)) chooseTrack(t);
        return trackMenu(t);
    }
    chooseTrack(t);
    if (mods.isShiftDown()) return nameTrack(t);
    if (mods.isCtrlDown()) { // e tudo o que há nela
        Chosen here;
        for (size_t i = 0; i < clips().size(); ++i)
            if (clips()[i].track == t) here.push_back(i);
        return select(here);
    }
    if (e.getNumberOfClicks() == 2 && track(t).mode == TrackInfo::Instrument && host.openChannel) host.openChannel(track(t).target);
    juce::ignoreUnused(a);
}

void Playlist::pressGrid(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const auto mods = e.mods;
    painted_ = false;
    if (mods.isMiddleButtonDown()) return mods.isRightButtonDown() ? showOptions(nullptr) : begin(Drag::Pan);
    if (drag_.right) return pressRight(e);
    const auto spot = spotAt(p);
    const bool over = spot.clip >= 0;
    const auto i = static_cast<size_t>(juce::jmax(0, spot.clip));
    drag_.clip = spot.clip;
    drag_.item = spot.item;
    drag_.part = spot.part;
    if (tool_ == Tool::Zoom) return begin(Drag::Zoom);
    if (tool_ == Tool::Playback) {
        begin(over ? Drag::Hear : Drag::Scrub);
        return scrub(p);
    }
    if (mods.isAltDown() && mods.isShiftDown() && rightShift()) { // a faca, com qualquer ferramenta
        drag_.adds = true;
        return begin(Drag::Slice);
    }
    if (mods.isAltDown() && rightAlt()) {
        if (spot.part == Part::Point) return removePoint(spot.clip, spot.item);
        const auto which = selected();
        return muteClips(!std::all_of(which.begin(), which.end(), [this](size_t k) { return clips()[k].muted; }));
    }
    if (mods.isShiftDown() && rightShift() && atLastEdge(spot)) {
        drag_.moving = selected();
        for (const auto k : drag_.moving) drag_.before.push_back(clips()[k]);
        return begin(Drag::Rescale);
    }
    if (mods.isCtrlDown()) { // escolher, com qualquer ferramenta
        if (over) selectWith({i}, mods);
        else if (!mods.isShiftDown()) select({});
        drag_.chosen.clear();
        for (const auto& c : clips()) drag_.chosen.push_back(c.chosen);
        return begin(Drag::Box);
    }
    switch (tool_) {
        case Tool::Delete:
            if (mods.isShiftDown()) return begin(Drag::Box);
            begin(Drag::Erase);
            return sweep(p);
        case Tool::Mute:
            if (mods.isAltDown() && over) return pressClip(e, spot);
            drag_.mute = over && !clips()[i].muted;
            begin(Drag::Mute);
            return sweep(p);
        case Tool::Slice: return begin(Drag::Slice);
        case Tool::Slip:
            if (over) pressClip(e, spot);
            return;
        case Tool::Select:
            if (over && !mods.isShiftDown()) return pressClip(e, spot);
            if (over) selectWith({i}, juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier);
            else if (!mods.isShiftDown()) select({});
            drag_.chosen.clear();
            for (const auto& c : clips()) drag_.chosen.push_back(c.chosen);
            return begin(mods.isAltDown() ? Drag::Lasso : Drag::Box); // com Alt, à mão livre
        default: return over ? pressClip(e, spot) : pressEmpty(e, (tool_ == Tool::Paint) != mods.isShiftDown());
    }
}
/** Está na ponta direita do bloco que termina por último, entre dois ou mais escolhidos? */
bool Playlist::atLastEdge(const Spot& spot) const {
    if (spot.part != Part::Right || !clips()[static_cast<size_t>(spot.clip)].chosen) return false;
    const auto which = selected();
    return which.size() > 1 && near(arrange::extent(project_, which).second, project_.clipEnd(clips()[static_cast<size_t>(spot.clip)]));
}
/** Ctrl escolhe só estes (e o grupo deles) ou, se já eram os únicos, nenhum; com Shift, soma ou tira. */
void Playlist::selectWith(const Chosen& which, juce::ModifierKeys mods) {
    const auto whole = arrange::wholeGroups(project_, which);
    if (!mods.isShiftDown()) return select(whole == selected() ? Chosen{} : whole);
    const bool off = std::all_of(which.begin(), which.end(), [this](size_t i) { return clips()[i].chosen; });
    for (const auto i : whole) clips()[i].chosen = !off;
    tellWindow();
    repaint();
}

/** O botão direito: apaga, abre o menu do que está debaixo dele, põe um ponto na automação ou tira a escolha. */
void Playlist::pressRight(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    const auto mods = e.mods;
    const auto spot = spotAt(p);
    const bool over = spot.clip >= 0;
    const auto i = static_cast<size_t>(juce::jmax(0, spot.clip));
    if (mods.isAltDown() && rightAlt()) return quantizeClips();
    if (mods.isShiftDown() && rightShift()) { // corta e joga fora o pedaço menor
        if (!over) return;
        const float x = xFor(snapped(drag_.step, mods.isAltDown()));
        const auto r = areaOf(clips()[i]).toFloat();
        return sliceAlong({x, r.getY(), x, r.getBottom()}, true);
    }
    if (mods.isCtrlDown() && mods.isShiftDown() && over) return showRange(clips()[i].start, project_.clipEnd(clips()[i]), 1.1f);
    if (tool_ == Tool::Zoom || mods.isCtrlDown()) return begin(Drag::Zoom);
    if (mods.isAltDown() && over && !(spot.part == Part::Body && clips()[i].isAutomation() && focus_ == ClipSource::Automation)) {
        drag_.clip = spot.clip;
        begin(Drag::Hear);
        return scrub(p);
    }
    if (tool_ == Tool::Playback) {
        begin(Drag::Scrub);
        return scrub(p);
    }
    const bool hands = tool_ == Tool::Draw || tool_ == Tool::Paint;
    if (over && (hands || tool_ == Tool::Select)) {
        const auto part = spot.part;
        if (part == Part::Point) return pointMenu(spot);
        if (part == Part::Bend) return resetHandle(spot);
        if (part == Part::FadeIn || part == Part::FadeOut || part == Part::TensionIn || part == Part::TensionOut || part == Part::Gain || part == Part::Warp) return handleMenu(spot);
        if (part == Part::Icon && hands) return clipMenu(spot.clip, areaOf(clips()[i]).withHeight(kTitle));
        if (part == Part::Body && clips()[i].isAutomation() && focus_ == ClipSource::Automation) return addPoint(spot.clip, p, mods.isShiftDown(), mods.isAltDown());
        if (!hands) return; // a de escolher não apaga
    }
    if (mods.isShiftDown()) return begin(Drag::Pan);
    if (!over && anyChosen()) select({});
    begin(Drag::Erase);
    sweep(p);
}

/** No vazio, o lápis e o pincel põem o conteúdo escolhido (ou o que a pista prende). */
void Playlist::pressEmpty(const juce::MouseEvent& e, bool paint) {
    const auto p = e.getPosition();
    const bool free = e.mods.isAltDown();
    select({});
    const auto what = sourceFor(drag_.track);
    if (what.kind == ClipSource::Nothing) {
        if (onMessage) onMessage(i18n::tr(utf8("Escolha no seletor o que o clique põe na Playlist.")));
        return;
    }
    if (clips().size() >= kMaxClips) return;
    if (paint) {
        begin(Drag::Paint);
        dragPaint(p, e.mods);
        painted_ = drag_.started;
        return;
    }
    touch();
    const int made = arrange::add(project_, fresh(what, snapped(drag_.step, free, true), drag_.track));
    if (made < 0) return;
    painted_ = true;
    drag_.moving = {static_cast<size_t>(made)};
    drag_.before = {clips()[static_cast<size_t>(made)]};
    drag_.item = 0;
    remember(drag_.before.front());
    changing();
    begin(Drag::Move); // o bloco novo anda junto do mouse
}

/** Um bloco: arrastar move (com Shift, uma cópia) e as pontas mudam o tamanho; o conteúdo dele passa a ser o escolhido. */
void Playlist::pressClip(const juce::MouseEvent& e, const Spot& spot) {
    const auto i = static_cast<size_t>(spot.clip);
    const bool shift = e.mods.isShiftDown(), slips = tool_ == Tool::Slip;
    if (spot.part == Part::Icon && !shift) {
        choose(sourceOf(clips()[i]));
        return clipMenu(spot.clip, areaOf(clips()[i]).withHeight(kTitle));
    }
    if (!clips()[i].chosen) select(tool_ == Tool::Select || clips()[i].group != 0 ? arrange::wholeGroups(project_, {i}) : Chosen{}); // um grupo vai junto
    if (pressHandle(e, spot)) return;
    choose(sourceOf(clips()[i]));
    remember(clips()[i]);
    drag_.moving = clips()[i].chosen ? selected() : arrange::wholeGroups(project_, {i});
    for (const auto k : drag_.moving) drag_.before.push_back(clips()[k]);
    drag_.item = static_cast<int>(std::find(drag_.moving.begin(), drag_.moving.end(), i) - drag_.moving.begin());
    if (spot.part == Part::Left || spot.part == Part::Right) {
        const bool end = spot.part == Part::Right;
        drag_.adds = slips; // com a ferramenta de deslizar, o conteúdo anda preso à ponta
        drag_.copies = shift && !slips;
        drag_.edges = arrange::edges(project_, drag_.moving, end != slips, drag_.copies);
        return begin(end ? Drag::Right : Drag::Left);
    }
    if (spot.part == Part::Body && slips) return begin(Drag::Slip);
    if (spot.part == Part::Body && clips()[i].isAutomation() && focus_ == ClipSource::Automation && tool_ != Tool::Select) return; // este só anda pelo título
    drag_.copies = shift;
    drag_.held = !shift; // apertado depois, o Shift prende a pista
    drag_.adds = shift && juce::KeyPress::isKeyCurrentlyDown('V'); // Shift+V: a cópia ganha um conteúdo só dela
    begin(Drag::Move);
}

/** O que há dentro de um bloco: fades, ganho, pontos da automação. Verdadeiro se era uma dessas partes. */
bool Playlist::pressHandle(const juce::MouseEvent& e, const Spot& spot) {
    const auto i = static_cast<size_t>(spot.clip);
    const auto& c = clips()[i];
    const auto* lane = laneOf(c);
    if (lane != nullptr) drag_.lane = *lane;
    drag_.before = {c};
    if (spot.part == Part::Body && lane != nullptr && focus_ == ClipSource::Automation && o_.stepping && lane->modulator == zest::Modulator::None && tool_ != Tool::Slip) {
        begin(Drag::Steps);
        dragSteps(e.getPosition(), e.mods);
        return true;
    }
    Drag what = Drag::None;
    switch (spot.part) {
        case Part::FadeIn:
        case Part::FadeOut:
            what = Drag::Fade;
            drag_.value = handleOf(i, spot.part)->x - static_cast<float>(e.x);
            break;
        case Part::TensionIn:
        case Part::TensionOut: what = Drag::Tension; break;
        case Part::Gain:
            what = Drag::Gain;
            e.source.enableUnboundedMouseMovement(true, true); // a borda da tela não segura o ganho
            break;
        case Part::Point: what = Drag::Point; break;
        case Part::Bend: what = Drag::Bend; break;
        case Part::Warp: what = Drag::Warp; break;
        default: break;
    }
    if (what == Drag::None) {
        drag_.before.clear();
        return false;
    }
    if (e.mods.isAltDown() && what != Drag::Point && what != Drag::Warp) {
        resetHandle(spot);
        return true;
    }
    if (what == Drag::Point) holdPoint();
    if (what == Drag::Tension) // o vizinho com que este bloco se mistura
        for (size_t k = 0; k < clips().size(); ++k) {
            const auto& o = clips()[k];
            if (k == i || o.track != c.track || !o.isAudio()) continue;
            const float from = o.start, to = project_.clipEnd(o), end = project_.clipEnd(c);
            if (spot.part == Part::TensionOut ? from <= c.start || from >= end || to <= end : to <= c.start || to >= end || from >= c.start) continue;
            drag_.moving = {k};
            drag_.before.push_back(o);
            break;
        }
    begin(what);
    return true;
}
void Playlist::resetHandle(const Spot& spot) {
    if (spot.clip < 0 || spot.clip >= static_cast<int>(clips().size())) return;
    auto& c = clips()[static_cast<size_t>(spot.clip)];
    edit([&] {
        if (spot.part == Part::FadeIn) c.in = {};
        else if (spot.part == Part::FadeOut) c.out = {};
        else if (spot.part == Part::TensionIn) c.in.tension = 0;
        else if (spot.part == Part::TensionOut) c.out.tension = 0;
        else if (spot.part == Part::Gain) c.gain = 1;
        else if (auto* lane = laneOf(c); lane != nullptr && spot.part == Part::Bend && spot.item < static_cast<int>(lane->points.size())) lane->points[static_cast<size_t>(spot.item)].curve = 0;
    });
}

// ---------------- arrastar ----------------

void Playlist::mouseDrag(const juce::MouseEvent& e) {
    if (drag_.what == Drag::None) return;
    if (distance(e.getPosition(), drag_.from) >= 3) drag_.still = false;
    dragged(e.getPosition(), e.mods);
}

void Playlist::dragged(juce::Point<int> p, juce::ModifierKeys mods) {
    const auto a = areas();
    const auto last = drag_.now;
    drag_.mods = mods;
    mouse_ = p;
    const auto x = static_cast<float>(p.x), dx = static_cast<float>(p.x - drag_.from.x), dy = static_cast<float>(p.y - drag_.from.y);
    const auto mapStep = [&] { return dx / static_cast<float>(juce::jmax(1, a.map.getWidth() - 2)) * total(); };
    switch (drag_.what) {
        case Drag::Move: dragMove(p, mods); break;
        case Drag::Left:
        case Drag::Right: dragEdges(p, mods); break;
        case Drag::Slip: // o conteúdo anda e as pontas ficam
            if (const float by = drag_.still ? 0 : snappedMove(drag_.step, stepAt(x), mods.isAltDown()); !near(by, drag_.by)) {
                touch();
                drag_.by = by;
                arrange::slip(project_, drag_.moving, drag_.before, by);
                changing();
            }
            break;
        case Drag::Rescale: rescale(p, !mods.isAltDown()); break;
        case Drag::Paint:
        case Drag::Erase:
        case Drag::Mute:
        case Drag::Steps:
            along(last, p, [&](juce::Point<int> at) {
                if (drag_.what == Drag::Paint) dragPaint(at, mods);
                else if (drag_.what == Drag::Steps) dragSteps(at, mods);
                else sweep(at);
                drag_.now = at;
            });
            break;
        case Drag::Scrub:
        case Drag::Hear: scrub(p); break;
        case Drag::Pan:
            first_ = drag_.first - dx / stepWidth_;
            top_ = drag_.top - juce::roundToInt(dy);
            clampScroll();
            break;
        case Drag::Fade:
        case Drag::Tension:
        case Drag::Gain: dragFade(p, mods); break;
        case Drag::Point:
        case Drag::Bend: dragPoint(p, mods); break;
        case Drag::Warp: dragWarp(p); break;
        case Drag::Map:
            first_ = drag_.first + mapStep();
            clampScroll();
            break;
        case Drag::MapLeft: { // as bordas da caixa mudam o zoom
            if (drag_.value <= 0) drag_.value = drag_.first + seen();
            const float from = juce::jlimit(0.0f, drag_.value - 0.5f, drag_.first + mapStep());
            stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(a.grid.getWidth()) / (drag_.value - from));
            first_ = drag_.value - seen();
            clampScroll();
            break;
        }
        case Drag::MapRight: {
            if (drag_.value <= 0) drag_.value = drag_.first + seen();
            const float end = juce::jmax(drag_.first + 0.5f, drag_.value + mapStep());
            stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(a.grid.getWidth()) / (end - drag_.first));
            first_ = drag_.first;
            clampScroll();
            break;
        }
        case Drag::Scroll:
            if (const int room = a.scroll.getHeight() - thumb(a).getHeight(); room > 0)
                top_ = drag_.top + juce::roundToInt(dy / static_cast<float>(room) * static_cast<float>(tops_.back() - a.grid.getHeight()));
            clampScroll();
            break;
        case Drag::Level: levelTo(juce::roundToInt(drag_.value - dy * kLevelPerPixel), a.grid.getCentreY()); break;
        case Drag::Seek: {
            float at = snapped(stepAt(x), mods.isAltDown());
            if (timeChosen() && (at < project_.loopStart || at > project_.loopEnd)) at = project_.loopStart; // fora do tempo escolhido, volta ao começo dele
            start_ = at;
            if (o_.jumps == 0 || !playing_) seekTo(at); // senão, só quando soltar
            else repaint();
            break;
        }
        case Drag::Time: selectTime(drag_.step, snapped(stepAt(x), mods.isAltDown())); break;
        case Drag::Marker:
        case Drag::Tempo: dragMarker(p, mods); break;
        case Drag::TrackSize: dragTracks(p); return;
        case Drag::Splitter: { // as quatro larguras do seletor; quase até a borda, ele some
            const int wide = o_.pickerRight ? getWidth() - p.x : p.x;
            int best = 0;
            for (int i = 1; i < 4; ++i)
                if (std::abs(ClipPicker::widthOf(i) - wide) < std::abs(ClipPicker::widthOf(best) - wide)) best = i;
            if ((wide >= 50) != o_.picker) setOption("playlist.seletor", wide >= 50);
            else if (o_.picker && best != o_.pickerWidth) setOption("playlist.seletor.largura", best);
            break;
        }
        case Drag::Box:
        case Drag::Lasso:
        case Drag::Zoom:
        case Drag::Slice:
            // o começo fica preso à música, mesmo que a grade role
            if (drag_.what == Drag::Slice && !mods.isShiftDown()) drag_.step = stepAt(x);
            else drag_.from.x = juce::roundToInt(xFor(drag_.step));
            drag_.from.y = drag_.height - top_;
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

/** Os blocos andam juntos, em divisões do encaixe a partir de onde estavam. Alt: livre; Shift prende a pista e Ctrl, o tempo. */
void Playlist::dragMove(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.item < 0 || drag_.item >= static_cast<int>(drag_.before.size())) return;
    if (!mods.isShiftDown()) drag_.held = true; // o Shift que já estava apertado é o da cópia; apertado de novo, prende a pista
    const auto& held = drag_.before[static_cast<size_t>(drag_.item)];
    float by = snappedMove(held.start, held.start + stepAt(static_cast<float>(p.x)) - drag_.step, mods.isAltDown());
    int lines = trackAt(p.y) - drag_.track;
    if (drag_.still) by = 0, lines = 0;
    if (mods.isShiftDown() && drag_.held) lines = 0;
    if (mods.isCtrlDown()) by = 0;
    if (near(by, drag_.by) && lines == drag_.lines) return;
    touch();
    if (drag_.copies && !drag_.right) { // agora sim: as cópias andam e os de antes ficam
        drag_.right = true;
        if (const auto made = arrange::duplicate(project_, drag_.moving, 0); made.size() == drag_.moving.size()) {
            for (size_t k = 0; k < made.size(); ++k) {
                clips()[drag_.moving[k]].chosen = false;
                clips()[made[k]].chosen = drag_.before[k].chosen;
            }
            drag_.moving = made;
            if (drag_.adds) arrange::makeUnique(project_, made);
            for (size_t k = 0; k < made.size(); ++k) drag_.before[k] = clips()[made[k]];
        }
    }
    drag_.by = by;
    drag_.lines = lines;
    arrange::move(project_, drag_.moving, drag_.before, by, lines);
    changing();
}

/** A ponta anda em divisões do encaixe a partir de onde estava; com a ferramenta de deslizar, o conteúdo vai junto dela. */
void Playlist::dragEdges(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.item < 0 || drag_.item >= static_cast<int>(drag_.before.size()) || drag_.edges.empty()) return;
    const auto& held = drag_.before[static_cast<size_t>(drag_.item)];
    const bool end = drag_.what == Drag::Right;
    const float edge = end ? project_.clipEnd(held) : held.start;
    float by = drag_.still ? 0 : snappedMove(edge, edge + stepAt(static_cast<float>(p.x)) - drag_.step, mods.isAltDown());
    if (o_.quiet && held.isAudio() && !drag_.still) by = arrange::quietNear(project_, held, edge + by) - edge;
    if (near(by, drag_.by)) return;
    touch();
    drag_.by = by;
    if (drag_.adds) {
        arrange::drag(project_, drag_.edges, -by);
        for (const auto& e : drag_.edges) {
            auto& c = clips()[e.clip];
            c.start = end ? e.origin.start : juce::jmax(0.0f, project_.clipEnd(e.origin) - project_.clipLength(c));
        }
        return changing();
    }
    arrange::drag(project_, drag_.edges, by, o_.stretch);
    if (o_.stretch && !o_.variants) // todos os blocos deste áudio esticam igual
        for (const auto& e : drag_.edges)
            if (const auto& c = clips()[e.clip]; c.isAudio()) {
                const int channel = c.channel;
                const float stretch = c.stretch;
                for (auto& other : clips())
                    if (other.channel == channel) other.stretch = stretch;
            }
    changing();
}

/** Os blocos escolhidos se afastam ou se juntam a partir do primeiro; os tamanhos não mudam. */
void Playlist::rescale(juce::Point<int> p, bool quarters) {
    float first = kMaxSongSteps, last = 0;
    for (const auto& c : drag_.before) first = juce::jmin(first, c.start), last = juce::jmax(last, project_.clipEnd(c));
    if (last - first < 0.01f || drag_.still) return;
    float scale = 1 + (stepAt(static_cast<float>(p.x)) - drag_.step) / (last - first);
    if (quarters) scale = std::round(scale * 4) / 4;
    scale = juce::jlimit(0.0f, (kMaxSongSteps - first) / (last - first), scale);
    if (near(scale, drag_.value)) return;
    touch();
    drag_.value = scale;
    for (size_t k = 0; k < drag_.moving.size(); ++k) clips()[drag_.moving[k]].start = first + (drag_.before[k].start - first) * scale;
    changing();
}

/** O pincel põe cópias na pista em que começou, uma encostada na outra e só onde cabem. */
void Playlist::dragPaint(juce::Point<int> p, juce::ModifierKeys mods) {
    const int t = drag_.track;
    const auto what = sourceFor(t);
    const bool free = mods.isAltDown();
    const float from = juce::jmax(0.0f, stepAt(static_cast<float>(drag_.now.x))), to = juce::jmax(0.0f, stepAt(static_cast<float>(p.x)));
    const bool ahead = to >= from;
    const auto below = [&](float step) { return snapped(step, free, true); };
    const auto after = [&](float step) { // a primeira divisão a partir do passo
        const float at = below(step + kNear);
        const float size = free ? 0 : gridSize(at);
        return at >= step - kNear || size <= 0 ? at : at + size;
    };
    float at = below(from);
    const float goal = below(to);
    bool put = false;
    for (int guard = 0; guard < 4000 && (ahead ? at <= goal + kNear : at >= goal - kNear) && clips().size() < kMaxClips; ++guard) {
        const auto made = fresh(what, at, t);
        const float end = project_.clipEnd(made);
        const Clip* wall = nullptr;
        for (const auto& c : clips())
            if (c.track == t && c.start < end - kNear && project_.clipEnd(c) > at + kNear && (wall == nullptr || (ahead ? project_.clipEnd(c) > project_.clipEnd(*wall) : c.start < wall->start))) wall = &c;
        if (wall == nullptr) {
            touch();
            const int index = arrange::add(project_, made);
            if (index < 0) break;
            clips()[static_cast<size_t>(index)].chosen = put = true;
        }
        const float next = ahead ? after(wall != nullptr ? project_.clipEnd(*wall) : end) : below((wall != nullptr ? wall->start : at) - (end - at));
        if (ahead ? next <= at + kNear : next >= at - kNear) break;
        at = next;
    }
    if (put) changing();
}

/** A borracha e o mudo valem para o grupo inteiro do bloco. */
void Playlist::sweep(juce::Point<int> p) {
    const int i = clipUnder(p);
    if (i < 0) return;
    const auto which = arrange::wholeGroups(project_, {static_cast<size_t>(i)});
    if (drag_.what == Drag::Mute) {
        if (clips()[static_cast<size_t>(i)].muted == drag_.mute) return;
        touch();
        for (const auto k : which) clips()[k].muted = drag_.mute;
    } else {
        touch();
        arrange::erase(project_, which);
        hovered_ = {};
    }
    changing();
}

/** Os blocos que a caixa encosta (ou que o laço cerca), mais os que já estavam escolhidos com Shift. */
void Playlist::dragBox() {
    Chosen now;
    if (drag_.mods.isShiftDown())
        for (size_t i = 0; i < drag_.chosen.size() && i < clips().size(); ++i)
            if (drag_.chosen[i]) now.push_back(i);
    const auto box = juce::Rectangle<int>(drag_.from, drag_.now);
    auto ring = drag_.path;
    if (drag_.what == Drag::Lasso) ring.closeSubPath();
    for (size_t i = 0; i < clips().size(); ++i) {
        if (folded(clips()[i].track)) continue;
        const auto r = areaOf(clips()[i]);
        if (drag_.what == Drag::Lasso ? ring.contains(r.getCentre().toFloat()) : box.intersects(r)) now.push_back(i);
    }
    select(arrange::wholeGroups(project_, now));
}

// ---------------- por dentro dos blocos ----------------

void Playlist::dragFade(juce::Point<int> p, juce::ModifierKeys mods) {
    if ((drag_.still && !drag_.started) || drag_.clip < 0) return;
    touch();
    auto& c = clips()[static_cast<size_t>(drag_.clip)];
    const auto& was = drag_.before.front();
    const auto up = static_cast<float>(drag_.from.y - p.y);
    if (drag_.what == Drag::Gain) {
        const float level = juce::Decibels::gainToDecibels(was.gain, -100.0f) + up * kDecibelsPerPixel;
        c.gain = level < -96 ? 0.0f : juce::Decibels::decibelsToGain(juce::jmin(36.0f, level));
        return changing();
    }
    const bool out = drag_.part == Part::FadeOut || drag_.part == Part::TensionOut;
    if (drag_.what == Drag::Tension) {
        const float before = (out ? was.out : was.in).tension, now = juce::jlimit(-1.0f, 1.0f, before + up * kFadeTensionPerPixel);
        (out ? c.out : c.in).tension = now;
        if (drag_.before.size() > 1) { // na passagem de um áudio para o outro, o fade do vizinho acompanha
            const auto& pair = drag_.before[1];
            const float other = (out ? pair.in : pair.out).tension;
            auto& next = clips()[drag_.moving.front()];
            (out ? next.in : next.out).tension = near(other, -before) && !mods.isCtrlDown() ? (mods.isShiftDown() ? now : -now) : other;
        }
        return changing();
    }
    const float step = stepAt(static_cast<float>(p.x) + drag_.value);
    arrange::fade(project_, c, was, mods.isAltDown() != o_.snapFades ? snapped(step, false) : step, out);
    changing();
}

float Playlist::valueAt(const Clip& c, const AutomationLane& lane, int y) const {
    const auto body = bodyOf(c);
    const auto range = rangeOf(lane);
    const float part = 1 - static_cast<float>(y - body.getY() - 1) / static_cast<float>(juce::jmax(1, body.getHeight() - 2));
    return range.getStart() + juce::jlimit(0.0f, 1.0f, part) * range.getLength();
}

/** Um ponto anda com o mouse: Shift prende o valor, Ctrl o tempo e Alt tira o encaixe. Entre dois pontos, muda a tensão. */
void Playlist::dragPoint(juce::Point<int> p, juce::ModifierKeys mods) {
    if ((drag_.still && !drag_.started) || drag_.clip < 0) return;
    auto& c = clips()[static_cast<size_t>(drag_.clip)];
    auto* lane = laneOf(c);
    const auto& was = drag_.lane.points;
    const auto k = static_cast<size_t>(drag_.item);
    if (lane == nullptr || k >= was.size()) return;
    touch();
    const auto up = static_cast<float>(drag_.from.y - p.y);
    lane->points = was;
    if (drag_.what == Drag::Bend) {
        const auto& a = was[k];
        const float middle = zest::bent(0.5f, 0.2f, a.bend) - zest::bent(0.5f, 0, a.bend); // o meio sobe ou desce com a tensão?
        const bool falls = k + 1 < was.size() && was[k + 1].value < a.value;
        const float sign = std::abs(middle) < 0.001f || (middle > 0) != falls ? 1.0f : -1.0f;
        lane->points[k].curve = juce::jlimit(-1.0f, 1.0f, a.curve + up * sign * kTensionPerPixel * (mods.isCtrlDown() ? 0.1f : 1.0f));
        return changing();
    }
    const auto range = rangeOf(drag_.lane);
    const auto body = bodyOf(c);
    if (!mods.isShiftDown()) lane->points[k].value = juce::jlimit(range.getStart(), range.getEnd(), was[k].value + up / static_cast<float>(juce::jmax(1, body.getHeight() - 2)) * range.getLength());
    if (k > 0 && !mods.isCtrlDown()) { // o primeiro só sobe e desce
        const float at = c.start + was[k].step - c.skip;
        float by = snappedMove(at, at + stepAt(static_cast<float>(p.x)) - drag_.step, mods.isAltDown());
        by = juce::jmax(by, was[k - 1].step - was[k].step);
        if (!o_.sliding && k + 1 < was.size()) by = juce::jmin(by, was[k + 1].step - was[k].step);
        for (size_t i = k; i < (o_.sliding ? was.size() : k + 1); ++i) lane->points[i].step = was[i].step + by;
        for (size_t i = 0; i < drag_.moving.size(); ++i) // os blocos que acabavam no último ponto seguem com ele
            clips()[drag_.moving[i]].length = juce::jmax(kShortest, lane->points.back().step - drag_.before[i + 1].skip);
    }
    changing();
}

/** Desenhar degraus: um ponto em cada divisão do encaixe por onde o mouse passa; com Shift, o valor fica parado até o próximo. */
void Playlist::dragSteps(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.clip < 0) return;
    const auto& c = clips()[static_cast<size_t>(drag_.clip)];
    auto* lane = laneOf(c);
    if (lane == nullptr) return;
    touch();
    const float end = project_.clipEnd(c);
    const auto place = [&](int x) { return juce::jlimit(0.0f, juce::jmax(0.0f, end - c.start + c.skip), snapped(juce::jlimit(c.start, end, stepAt(static_cast<float>(x))), mods.isAltDown()) - c.start + c.skip); };
    const float from = place(drag_.now.x), to = place(p.x), low = juce::jmin(from, to), high = juce::jmax(from, to);
    auto& points = lane->points;
    points.erase(std::remove_if(points.begin(), points.end(), [&](const auto& q) { return q.step > low + 0.02f && q.step < high - 0.02f; }), points.end());
    const auto bend = mods.isShiftDown() ? zest::Bend::Hold : zest::Bend::Single;
    const auto spot = std::find_if(points.begin(), points.end(), [&](const auto& q) { return std::abs(q.step - to) <= 0.02f; });
    const float value = valueAt(c, *lane, p.y);
    if (spot != points.end()) {
        spot->value = value, spot->curve = 0, spot->bend = bend;
    } else if (points.size() < 4096) {
        const auto next = std::upper_bound(points.begin(), points.end(), to, [](float step, const auto& q) { return step < q.step; });
        points.insert(next, {to, value, 0, bend});
    }
    changing();
}

/** Uma batida do áudio vai para onde o mouse a leva; as vizinhas ficam. */
void Playlist::dragWarp(juce::Point<int> p) {
    const auto k = static_cast<size_t>(drag_.item);
    const auto& was = drag_.before.front();
    if (drag_.still || drag_.clip < 0 || k == 0 || k >= was.warp.size()) return;
    touch();
    auto& c = clips()[static_cast<size_t>(drag_.clip)];
    const double passed = project_.secondsAt(stepAt(static_cast<float>(p.x)), Mode::Song) - project_.secondsAt(was.start, Mode::Song);
    const double low = was.warp[k - 1].to + 0.02, high = k + 1 < was.warp.size() ? was.warp[k + 1].to - 0.02 : was.offset + was.duration;
    c.warp[k].to = juce::jlimit(low, juce::jmax(low, high), was.offset + passed * project_.clipSpeed(was));
    changing();
}

/** Um ponto novo na automação, que já fica na mão. */
void Playlist::addPoint(int clip, juce::Point<int> p, bool keepLevel, bool free) {
    const auto& c = clips()[static_cast<size_t>(clip)];
    auto* lane = laneOf(c);
    if (lane == nullptr || lane->modulator != zest::Modulator::None || lane->points.size() >= 4096) return;
    auto& points = lane->points;
    const float step = juce::jmax(0.0f, snapped(drag_.step, free) - c.start + c.skip);
    size_t k = 0;
    while (k < points.size() && points[k].step < step - 0.02f) ++k;
    drag_.clip = clip;
    drag_.item = static_cast<int>(k);
    drag_.part = Part::Point;
    if (k >= points.size() || points[k].step > step + 0.02f) {
        touch();
        zest::AutomationPoint made{step, keepLevel ? zest::valueAt(points, step) : valueAt(c, *lane, p.y), 0};
        if (k > 0) { // o caminho que existia continua o mesmo até o ponto de depois; até o novo, é uma reta
            made.curve = std::exchange(points[k - 1].curve, 0.0f);
            made.bend = std::exchange(points[k - 1].bend, zest::Bend::Single);
        }
        points.insert(points.begin() + static_cast<std::ptrdiff_t>(k), made);
        changing();
    }
    holdPoint();
    begin(Drag::Point);
}
/** Guarda como a linha estava e que blocos acabam no último ponto dela: eles esticam com ele. */
void Playlist::holdPoint() {
    const auto& c = clips()[static_cast<size_t>(drag_.clip)];
    drag_.lane = *laneOf(c);
    drag_.before = {c};
    drag_.moving.clear();
    for (size_t i = 0; i < clips().size(); ++i)
        if (clips()[i].automation == c.automation && c.isAutomation() && std::abs(clips()[i].skip + clips()[i].length - drag_.lane.points.back().step) < 0.03f) {
            drag_.moving.push_back(i);
            drag_.before.push_back(clips()[i]);
        }
}
void Playlist::removePoint(int clip, int point) {
    const auto& c = clips()[static_cast<size_t>(clip)];
    auto* lane = laneOf(c);
    if (lane == nullptr || point <= 0 || point >= static_cast<int>(lane->points.size())) return; // o primeiro fica
    edit([&] {
        const float last = lane->points.back().step;
        auto& before = lane->points[static_cast<size_t>(point) - 1]; // fica o jeito do caminho que chega ao ponto de depois
        before.curve = lane->points[static_cast<size_t>(point)].curve;
        before.bend = lane->points[static_cast<size_t>(point)].bend;
        lane->points.erase(lane->points.begin() + point);
        for (auto& other : clips())
            if (other.automation == lane->id && other.isAutomation() && std::abs(other.skip + other.length - last) < 0.03f) other.length = juce::jmax(kShortest, lane->points.back().step - other.skip);
    });
}

// ---------------- régua, pistas e o som ----------------

void Playlist::dragMarker(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.still || drag_.item < 0) return;
    const float at = snapped(stepAt(static_cast<float>(p.x)), mods.isAltDown());
    const auto shift = [&](auto& list) { // tira, muda o passo e põe no lugar certo da ordem
        if (drag_.item >= static_cast<int>(list.size())) return;
        auto one = list[static_cast<size_t>(drag_.item)];
        if (near(static_cast<float>(one.step), at)) return;
        touch();
        one.step = at;
        list.erase(list.begin() + drag_.item);
        const auto place = std::upper_bound(list.begin(), list.end(), one, [](const auto& a, const auto& b) { return a.step < b.step; });
        drag_.item = static_cast<int>(list.insert(place, one) - list.begin());
        changing();
    };
    if (drag_.what == Drag::Marker) shift(markers());
    else shift(project_.tempoChanges);
}

/** O divisor entre duas pistas muda a altura da de cima; puxado para dentro da pista anterior, ela entra no grupo dessa, ou sai. */
void Playlist::dragTracks(juce::Point<int> p) {
    const int t = drag_.track, wanted = juce::roundToInt(drag_.value) + p.y - drag_.from.y;
    drag_.now = p;
    if (drag_.still) return;
    auto& info = track(t);
    if (t > 0 && p.y < yFor(t) - kGroupAt) {
        touch();
        info.grouped = !info.grouped;
        info.size = 1;
        info.height = 0;
        return finish(drag_.mods);
    }
    const float size = juce::jmax(0.0f, static_cast<float>(wanted - 16) / static_cast<float>(2 * juce::jmax(1, o_.level)));
    if (info.height > 0 ? near(info.height, static_cast<float>(juce::jmax(16, wanted))) : near(size, info.size)) return;
    touch();
    if (info.height > 0) info.height = static_cast<float>(juce::jmax(16, wanted)); // esta tem altura presa
    else info.size = size;
    changing();
}

/** Ouvir a partir do mouse enquanto o botão está apertado: a música ou, em cima de um bloco, só ele. */
void Playlist::scrub(juce::Point<int> p) {
    const float at = juce::jlimit(0.0f, kMaxSongSteps, stepAt(static_cast<float>(p.x)));
    if (!drag_.held) {
        drag_.held = true;
        if (drag_.what == Drag::Hear) {
            if (host.audition) host.audition(drag_.clip, at);
            return;
        }
        drag_.mute = !playing_; // quem ligou, desliga
        if (drag_.mute && onPlay) onPlay();
    }
    if (onSeek) onSeek(at);
}

// ---------------- cortar ----------------

/** A faca fica em pé e corta da pista em que começou até a do mouse; com Shift o começo fica e ela inclina. */
juce::Line<float> Playlist::sliceLine(juce::Point<int> p, juce::ModifierKeys mods) const {
    const bool slanted = mods.isShiftDown() && !drag_.adds;
    const float x = xFor(snapped(drag_.step, mods.isAltDown() && !drag_.adds));
    const int from = drag_.track, to = trackAt(p.y);
    const bool down = to >= from;
    const auto top = [this](int t) { return static_cast<float>(yFor(t)); };
    const auto foot = [this](int t) { return static_cast<float>(yFor(t) + heightOf(t)); };
    if (slanted) return {{x, down ? top(from) : foot(from)}, p.toFloat()};
    return {x, down ? top(from) : foot(from), x, down ? foot(to) : top(to)};
}
/** Corta os blocos por onde a linha passa (só os escolhidos, se ela passa por algum); com `trim`, o pedaço menor some. */
void Playlist::sliceAlong(juce::Line<float> line, bool trim) {
    const float top = juce::jmin(line.getStartY(), line.getEndY()), foot = juce::jmax(line.getStartY(), line.getEndY());
    std::vector<std::pair<size_t, float>> cuts;
    bool chosen = false;
    for (size_t i = 0; i < clips().size(); ++i) {
        const auto r = areaOf(clips()[i]).toFloat();
        const float y0 = juce::jmax(top, r.getY()), y1 = juce::jmin(foot, r.getBottom());
        if (y1 - y0 < 2) continue;
        const float part = foot - top < 1 ? 0 : ((y0 + y1) / 2 - line.getStartY()) / (line.getEndY() - line.getStartY());
        const float x = line.getStartX() + part * (line.getEndX() - line.getStartX());
        if (x <= r.getX() || x >= r.getRight()) continue;
        cuts.emplace_back(i, snapped(stepAt(x), true));
        chosen |= clips()[i].chosen;
    }
    if (chosen) cuts.erase(std::remove_if(cuts.begin(), cuts.end(), [this](const auto& c) { return !clips()[c.first].chosen; }), cuts.end());
    if (cuts.empty()) return;
    attempt([&](Project& next) {
        Chosen rest;
        bool any = false;
        for (const auto& [i, at] : cuts) {
            if (!arrange::split(next, i, o_.quiet ? arrange::quietNear(next, next.clips[i], at) : at)) continue;
            any = true;
            if (trim) rest.push_back(next.clipLength(next.clips[i]) < next.clipLength(next.clips.back()) ? i : next.clips.size() - 1);
        }
        if (trim) arrange::erase(next, rest);
        return any;
    });
}

/** Corta o clipe que está embaixo do mouse, na linha da grade mais perto. */
void Playlist::sliceHere() {
    const int clip = clipUnder(mouse_);
    if (clip < 0) return;
    const float at = snapped(stepAt(static_cast<float>(mouse_.x)), true);
    attempt([&](Project& next) { return arrange::split(next, static_cast<size_t>(clip), o_.quiet ? arrange::quietNear(next, next.clips[static_cast<size_t>(clip)], at) : at); });
}

/** O botão ficou parado: no vazio, o direito vira a faca. */
void Playlist::held() {
    if (drag_.what != Drag::Erase || !drag_.right || drag_.started || clipUnder(drag_.now) >= 0) return;
    drag_.what = Drag::Slice;
    drag_.adds = false;
    repaint();
}

// ---------------- soltar ----------------

void Playlist::mouseUp(const juce::MouseEvent& e) {
    finish(e.mods);
    hover(e.getPosition());
}

void Playlist::finish(juce::ModifierKeys mods) {
    const auto what = drag_.what;
    if (what == Drag::None) return;
    stopTimer();
    const bool click = drag_.still, started = drag_.started;
    bool lists = false;
    switch (what) {
        case Drag::Zoom:
            if (click && drag_.right && drag_.mods.isCtrlDown() && tool_ == Tool::Zoom) {
                zoomOnSelection();
            } else if (click && drag_.right) { // o direito vai e volta entre os dois zooms
                flipZoom();
            } else if (click) {
                zoomFar();
            } else {
                unzoomed_ = {stepWidth_, first_, top_, o_.level};
                zoomed_ = true;
                const auto box = juce::Rectangle<int>(drag_.from, drag_.now);
                const int from = trackAt(box.getY()), to = trackAt(box.getBottom());
                showRange(stepAt(static_cast<float>(box.getX())), stepAt(static_cast<float>(box.getRight())), 1);
                showTracks(from, to);
            }
            break;
        case Drag::Slice:
            drag_.what = Drag::None; // a escolha dos blocos não depende mais do gesto
            sliceAlong(sliceLine(drag_.now, mods.isAnyModifierKeyDown() ? mods : drag_.mods), false);
            break;
        case Drag::Time:
            if (timeChosen()) seekTo(project_.loopStart); // a música passa a começar no tempo escolhido
            break;
        case Drag::Launch: // soltou o clipe
            if (performing()) host.perform([this](live::Player& player, float now) { player.release(project_, launched_, now); });
            launched_.clear();
            break;
        case Drag::Seek:
            if (o_.jumps > 0 && playing_) seekTo(start_);
            break;
        case Drag::Marker:
        case Drag::Tempo:
            if (click && drag_.item >= 0) { // um clique leva a música para ele
                const auto at = static_cast<size_t>(drag_.item);
                if (what == Drag::Marker ? at >= markers().size() : at >= project_.tempoChanges.size()) break;
                seekTo(what == Drag::Marker ? markers()[at].step : static_cast<float>(project_.tempoChanges[at].step));
            }
            break;
        case Drag::Hear:
            if (host.audition) host.audition(-1, 0);
            break;
        case Drag::Scrub:
            if (drag_.mute && onStop) onStop();
            break;
        case Drag::Move:
        case Drag::Left:
        case Drag::Right:
        case Drag::Slip:
            lists = what == Drag::Move && drag_.adds && drag_.copies;
            if (started && drag_.item >= 0 && drag_.item < static_cast<int>(drag_.moving.size())) remember(clips()[drag_.moving[static_cast<size_t>(drag_.item)]]);
            break;
        default: break;
    }
    drag_ = {};
    if (started) changed(lists);
    updateTools();
    repaint();
}

void Playlist::scrollBy(Arrow way) {
    const float bar = static_cast<float>(project_.meterAt(first_).meter.barSteps());
    if (way == Arrow::Left) first_ -= bar;
    if (way == Arrow::Right) first_ += bar;
    if (way == Arrow::Up) rollBy(-1);
    if (way == Arrow::Down) rollBy(1);
    clampScroll();
    repaint();
}

void Playlist::timerCallback() {
    const auto now = juce::Time::getMillisecondCounter();
    if (drag_.what == Drag::Button) {
        if (now - drag_.at > 350) scrollBy(drag_.arrow);
        return;
    }
    if (drag_.still) {
        if (now - drag_.at >= kHold) held();
        return;
    }
    // perto das bordas a grade anda sozinha
    using D = Drag;
    const auto is = [this](std::initializer_list<D> list) { return std::find(list.begin(), list.end(), drag_.what) != list.end(); };
    const bool across = is({D::Move, D::Left, D::Right, D::Paint, D::Box, D::Lasso, D::Zoom, D::Slice, D::Time, D::Seek, D::Marker, D::Tempo, D::Rescale, D::Steps, D::Point});
    const bool tall = is({D::Move, D::Box, D::Lasso, D::Zoom, D::Slice});
    if (!across && !tall) return;
    const auto grid = areas().grid;
    const float dx = across ? beyond(drag_.now.x, grid.getX(), grid.getRight()) : 0, dy = tall ? beyond(drag_.now.y, grid.getY(), grid.getBottom()) : 0;
    if (std::abs(dx) < 0.1f && std::abs(dy) < 0.1f) return;
    const float first = first_;
    const int top = top_;
    first_ += dx / stepWidth_;
    top_ += juce::roundToInt(dy);
    clampScroll();
    if (!near(first, first_) || top != top_) dragged(drag_.now, drag_.mods);
}

// ---------------- o seletor e os arquivos ----------------

/** Um conteúdo arrastado do seletor: a sombra dele acompanha o mouse até cair numa pista. */
void Playlist::carry(const juce::MouseEvent& e, const ClipSource& source) {
    const auto p = e.getPosition();
    if (drag_.what != Drag::Carry) {
        drag_ = {};
        drag_.what = Drag::Carry;
        drag_.before = {fresh(source, 0, 0)};
    }
    drag_.now = p;
    drag_.mods = e.mods;
    if (e.mouseWasDraggedSinceMouseDown() && !juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) { // soltou
        drag_ = {};
        place(source, p, e.mods.isAltDown());
    } else if (areas().grid.contains(p)) {
        auto& ghost = drag_.before.front();
        ghost.start = snapped(stepAt(static_cast<float>(p.x)), e.mods.isAltDown(), true);
        ghost.track = trackAt(p.y);
    }
    repaint();
}
void Playlist::place(const ClipSource& source, juce::Point<int> p, bool free) {
    const auto a = areas();
    const int t = trackAt(p.y);
    if (a.heads.contains(p)) { // no cabeçalho, a pista passa a ser deste conteúdo
        if (o_.headerLocks) setTrackSource(t, source);
        return;
    }
    if (!a.grid.contains(p)) return;
    const auto made = fresh(source, snapped(stepAt(static_cast<float>(p.x)), free, true), t);
    edit([&] { arrange::add(project_, made); });
    remember(made);
}

bool Playlist::isInterestedInFileDrag(const juce::StringArray& files) {
    return host.drop && std::any_of(files.begin(), files.end(), [](const juce::String& path) { return !juce::File(path).hasFileExtension("zestproj;zest;json"); });
}
void Playlist::filesDropped(const juce::StringArray& files, int x, int y) {
    const juce::Point<int> p(x, y);
    const auto a = areas();
    if (host.drop) host.drop(files, a.grid.contains(p) ? snapped(stepAt(static_cast<float>(x)), false, true) : 0.0f, trackAt(p.y), a.heads.contains(p));
}

// ---------------- passar por cima ----------------

void Playlist::hover(juce::Point<int> p) {
    const auto before = hovered_;
    const int zone = zone_, group = groupUnder();
    mouse_ = p;
    hovered_ = spotAt(p);
    zone_ = zoneAt(p);
    setMouseCursor(cursorAt(p));
    if (zone_ != zone || groupUnder() != group) return repaint();
    if (hovered_ == before) return;
    for (const auto& spot : {before, hovered_}) // as alças só aparecem no bloco debaixo do mouse
        if (spot.clip >= 0 && spot.clip < static_cast<int>(clips().size())) repaint(areaOf(clips()[static_cast<size_t>(spot.clip)]).expanded(14, 3));
}
/** O laço mágico: dar a volta em alguns blocos, sem apertar nada, escolhe eles. */
void Playlist::circle(juce::Point<int> p) {
    if (!o_.lasso || anyChosen() || !areas().grid.contains(p)) return trail_.clear();
    const auto now = p.toFloat();
    if (!trail_.empty() && trail_.back().getDistanceFrom(now) < 4) return;
    trail_.push_back(now);
    if (trail_.size() > 160) trail_.erase(trail_.begin());
    const auto ring = ringOf(trail_);
    if (ring.isEmpty()) return;
    Chosen inside;
    for (size_t i = 0; i < clips().size(); ++i)
        if (!folded(clips()[i].track) && ring.contains(areaOf(clips()[i]).getCentre().toFloat())) inside.push_back(i);
    trail_.clear();
    if (!inside.empty()) select(arrange::wholeGroups(project_, inside));
}
void Playlist::mouseMove(const juce::MouseEvent& e) {
    hover(e.getPosition());
    circle(e.getPosition());
}
void Playlist::mouseExit(const juce::MouseEvent&) {
    if (drag_.what != Drag::None) return;
    hover({-1, -1});
    repaint();
}

juce::MouseCursor Playlist::cursorAt(juce::Point<int> p) const {
    using C = juce::MouseCursor;
    const auto a = areas();
    if (a.splitter.contains(p)) return C::LeftRightResizeCursor;
    if (a.map.contains(p)) {
        const auto view = mapView(a);
        const auto x = static_cast<float>(p.x);
        return std::abs(x - view.getStart()) < 4 || std::abs(x - view.getEnd()) < 4 ? C::LeftRightResizeCursor : C::NormalCursor;
    }
    if (a.size.contains(p)) return C::UpDownResizeCursor;
    if (a.heads.contains(p)) {
        const int t = trackAt(p.y);
        return p.y >= yFor(t) + heightOf(t) - 3 || (t > 0 && p.y < yFor(t) + 2) ? C::UpDownResizeCursor : C::NormalCursor;
    }
    if (!a.grid.contains(p)) return C::NormalCursor;
    switch (spotAt(p).part) {
        case Part::Left:
        case Part::Right:
            if (tool_ == Tool::Draw || tool_ == Tool::Paint || tool_ == Tool::Select || tool_ == Tool::Slip) return C::LeftRightResizeCursor;
            break;
        case Part::FadeIn:
        case Part::FadeOut:
        case Part::Warp: return C::LeftRightResizeCursor;
        case Part::TensionIn:
        case Part::TensionOut:
        case Part::Gain:
        case Part::Bend: return C::UpDownResizeCursor;
        case Part::Point: return C::PointingHandCursor;
        case Part::Icon:
            if (tool_ == Tool::Draw || tool_ == Tool::Paint || tool_ == Tool::Select || tool_ == Tool::Slip) return C::PointingHandCursor;
            break;
        default: break;
    }
    // a ponta do desenho da ferramenta marca o lugar; igual nos dois sistemas
    static const std::array<juce::MouseCursor, kTools> cursors = [] {
        static const char* const kIcons[kTools] = {"draw", "paint", "erase", "mute", "slip", "slice", nullptr, nullptr, "playback"};
        std::array<juce::MouseCursor, kTools> list;
        for (size_t i = 0; i < kTools; ++i) list[i] = kIcons[i] == nullptr ? juce::MouseCursor(C::CrosshairCursor) : toolCursor(kIcons[i], i < 2);
        return list;
    }();
    return cursors[static_cast<size_t>(tool_)];
}

/** Dois cliques num bloco abrem o que ele toca. */
void Playlist::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    if (!e.mods.isLeftButtonDown() || e.mods.isCtrlDown() || !areas().grid.contains(p) || std::exchange(painted_, false)) return;
    if (tool_ != Tool::Draw && tool_ != Tool::Paint && tool_ != Tool::Select && tool_ != Tool::Slip) return;
    const auto spot = spotAt(p);
    if (spot.clip < 0 || (spot.part != Part::Body && spot.part != Part::Title)) return;
    const auto c = clips()[static_cast<size_t>(spot.clip)];
    if (spot.part == Part::Body && c.isAutomation() && focus_ == ClipSource::Automation) return;
    finish(e.mods);
    if (c.isAudio()) { // a pessoa escolhe, em Gerenciar atalhos, qual tecla abre o quê
        const int held = modifiersOf(e.mods);
        if (held == prefs::number("playlist.duplo.propriedades", 4)) return clipWindow({static_cast<size_t>(spot.clip)});
        if (held != prefs::number("playlist.duplo.canal", 0)) return;
    }
    openSource(c, juce::jmax(0.0f, stepAt(static_cast<float>(p.x)) - c.start + c.skip), e.mods.isAltDown());
}

// ---------------- roda ----------------

void Playlist::mouseMagnify(const juce::MouseEvent& e, float scale) { zoomTo(stepWidth_ * scale, static_cast<float>(e.x)); }

void Playlist::wheelCheckpoint() {
    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastWheel_ > 700) checkpoint();
    lastWheel_ = now;
}

void Playlist::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    const float turns = notches(wheel);
    if (std::abs(turns) < kNear) return;
    const int by = turns > 0 ? 1 : -1;
    const auto a = areas();
    const auto p = e.getPosition();
    const auto mods = e.mods;
    const auto x = static_cast<float>(p.x);
    if (mods.isRightButtonDown()) { // com o direito apertado, a roda troca de ferramenta
        drag_ = {};
        stopTimer();
        return setTool(static_cast<Tool>((static_cast<int>(tool_) - by + kTools) % kTools));
    }
    const auto sideways = [&] {
        first_ -= turns * static_cast<float>(project_.meterAt(first_).meter.barSteps()) * gestures::rolling(true);
        clampScroll();
        hover(p);
        repaint();
    };
    if (a.map.contains(p)) return sideways();
    if (a.ruler.contains(p) || a.flags.contains(p)) return zoomTo(stepWidth_ * std::pow(std::sqrt(kZoomNotch), turns), x);
    if (a.heads.contains(p) && mods.isShiftDown()) { // a pista troca de lugar com a vizinha
        const bool again = juce::Time::getMillisecondCounter() - lastWheel_ < 700; // ela já saiu de baixo do mouse
        if (!again && !trackChosen(trackAt(p.y))) chooseTrack(trackAt(p.y));
        wheelCheckpoint();
        track_ = trackEnd_ = arrange::moveTrack(project_, track_, -by);
        changed();
        return showTrack(track_);
    }
    if (mods.isAltDown() && !mods.isShiftDown()) return levelTo(o_.level + by * 3, p.y);
    if (o_.wheelNudges ? mods.isShiftDown() && !mods.isAltDown() : mods.isShiftDown() && mods.isAltDown()) { // empurra os blocos
        Chosen which = selected();
        if (which.empty())
            if (const int i = clipUnder(p); i >= 0) which = arrange::wholeGroups(project_, {static_cast<size_t>(i)});
        if (which.empty()) return;
        wheelCheckpoint();
        const float size = gridSize(clips()[which.front()].start);
        arrange::move(project_, which, arrange::copy(project_, which), static_cast<float>(by) * (size > 0 ? size : 1 / 24.0f), 0);
        changed();
        return hover(p);
    }
    if (mods.isShiftDown()) return sideways();
    if (mods.isCtrlDown()) return zoomTo(stepWidth_ * std::pow(kZoomNotch, turns), x);
    const float speed = gestures::rolling(false);
    if (std::abs(turns) >= 1 && juce::exactlyEqual(speed, 1.0f)) {
        rollBy(-by);
    } else { // um touchpad anda aos poucos
        top_ -= juce::roundToInt(turns * speed * static_cast<float>(juce::jmax(16, heightOf(trackAt(p.y)))));
        clampScroll();
    }
    hover(p);
    repaint();
}

// ---------------- dicas ----------------

/** O que está debaixo do mouse, para o painel de dicas: o lugar à esquerda e o nome à direita. */
juce::String Playlist::getTooltip() {
    bool other = false; // o botão direito também faz alguma coisa: o painel de dicas mostra um mouse
    const auto text = hintAt(other);
    getProperties().set("menu", other);
    return text;
}

namespace {
juce::String say(const char* text) { return i18n::tr(utf8(text)); }
} // namespace

/** O que uma parte de um clipe diz: o fade, o ganho, um ponto da automação… ou onde o clipe está e o nome dele. */
juce::String Playlist::clipHint(const Spot& spot, float step, juce::Point<int> p) {
    const auto at = [this](float s) { return project_.placeText(s, Mode::Song); };
    const auto i = static_cast<size_t>(spot.clip);
    const auto& c = clips()[i];
    const auto fade = [&](const char* name, const ClipFade& f, double seconds) {
        return say(name) + "  " + clock(seconds) + (f.manual ? juce::String() : " " + say("(automático)")) + "\t" + (o_.snapFades ? say("Segure Alt para soltar do encaixe") : say("Segure Alt para encaixar"));
    };
    switch (spot.part) {
        case Part::FadeIn: return fade("Fade de entrada:", c.in, edges_[i].in);
        case Part::FadeOut: return fade("Fade de saída:", c.out, edges_[i].out);
        case Part::TensionIn: return say("Tensão:") + "  " + percent(c.in.tension);
        case Part::TensionOut: return say("Tensão:") + "  " + percent(c.out.tension);
        case Part::Gain: return say("Ganho:") + "  " + gainText(c.gain);
        default: break;
    }
    if (const auto* lane = laneOf(c); lane != nullptr) {
        const auto range = rangeOf(*lane);
        const auto part = [&](float value) { return percent(range.isEmpty() ? 0 : (value - range.getStart()) / range.getLength()); };
        const auto count = static_cast<int>(lane->points.size());
        if (spot.part == Part::Point && spot.item < count) {
            const auto& q = lane->points[static_cast<size_t>(spot.item)];
            return say("Ponto") + " " + juce::String(spot.item + 1) + "/" + juce::String(count) + ": " + at(c.start + q.step - c.skip) + "\t" + part(q.value);
        }
        if (spot.part == Part::Bend && spot.item < count)
            return say("Tensão entre os pontos #1 e #2").replace("#1", juce::String(spot.item + 1)).replace("#2", juce::String(spot.item + 2)) + "\t" + percent(lane->points[static_cast<size_t>(spot.item)].curve);
        if (spot.part == Part::Body && focus_ == ClipSource::Automation) return at(step) + "\t" + part(valueAt(c, *lane, p.y));
    }
    const int ticks = juce::roundToInt(project_.clipLength(c) * 24), bar = juce::roundToInt(project_.meter.barSteps() * 24);
    const auto length = juce::String(ticks / bar) + ":" + juce::String(ticks % bar / 24).paddedLeft('0', 2) + ":" + juce::String(ticks % 24).paddedLeft('0', 2);
    return at(c.start) + " " + say("por") + " " + length + "\t" + arrange::nameOf(project_, sourceOf(c)) + (std::abs(c.pitch) < 0.005f ? juce::String() : " (" + say("Tom") + ": " + juce::String(c.pitch, 2) + ")");
}

/** O canto: o "+", os focos e o que cada foco tem de seu. */
juce::String Playlist::zoneHint(int zone, bool& other) const {
    if (zone == 1) return other = true, say("Adicionar pista de instrumento / Adicionar pista de áudio");
    if (zone == 8) return say("Modo de fila: cada clipe disparado espera o anterior acabar");
    if (zone < 5) return say(zone == 2 ? "Foco: clipes de áudio" : zone == 3 ? "Foco: clipes de automação" : "Foco: clipes de pattern") + "\tM";
    if (focus_ == ClipSource::Automation) return say(zone == 5 ? "Edição em degraus (segure Shift: modo de pulsos)" : "Deslizar os pontos seguintes");
    if (focus_ == ClipSource::Pattern) return say(zone == 5 ? "Cor das notas nos clipes de pattern" : zone == 6 ? "Cor das notas nos clipes de pattern: a do canal" : "Cor das notas nos clipes de pattern: a do pattern");
    if (zone == 6) return say("Procurar o cruzamento do zero ao editar clipes de áudio");
    other = true;
    return zone == 5 ? say("Mostrar os controles de fade") + "\tShift+F" : say("Esticar o áudio ao mudar o tamanho dos clipes de áudio") + "\tShift+M";
}

juce::String Playlist::hintAt(bool& other) {
    const auto a = areas();
    const auto p = drag_.what != Drag::None ? drag_.now : getMouseXYRelative();
    const auto at = [this](float step) { return project_.placeText(step, Mode::Song); };
    const float step = juce::jmax(0.0f, stepAt(static_cast<float>(p.x)));

    // o número do que está sendo arrastado
    const bool busy = drag_.clip >= 0 && drag_.clip < static_cast<int>(clips().size());
    if (drag_.what == Drag::Level) return say("Nível de zoom") + " " + juce::String(o_.level);
    if (drag_.what == Drag::Rescale)
        return say("Escala:") + " " + juce::String((drag_.value > 0 || drag_.started ? drag_.value : 1.0f) * 100, 2) + "%\t" + (busy ? arrange::nameOf(project_, sourceOf(clips()[static_cast<size_t>(drag_.clip)])) : juce::String());
    if (drag_.what == Drag::Time && timeChosen()) return at(project_.loopStart) + " " + say("até") + " " + at(project_.loopEnd);
    if (drag_.what == Drag::TrackSize) return titleOf(drag_.track) + "\t" + (track(drag_.track).height > 0 ? juce::String(juce::roundToInt(track(drag_.track).height)) + " px" : percent(track(drag_.track).size));

    const Spot spot = busy ? Spot{drag_.part, drag_.clip, drag_.item} : spotAt(p);
    if (spot.clip >= 0 && (busy || a.grid.contains(p))) return clipHint(spot, step, p);
    if (const int zone = zoneAt(p); zone > 0 && zone < 10) return zoneHint(zone, other);
    if (a.size.contains(p)) return say("Mudar o tamanho dos clipes");
    if (const int marker = markerUnder(p); marker >= 0) return at(markers()[static_cast<size_t>(marker)].step) + "\t" + markerText(markers()[static_cast<size_t>(marker)]);
    if (const int tempo = tempoUnder(p); tempo >= 0) return at(static_cast<float>(project_.tempoChanges[static_cast<size_t>(tempo)].step)) + "\t" + tempoText(static_cast<size_t>(tempo));
    if (a.ruler.contains(p) || a.flags.contains(p)) {
        const auto seconds = static_cast<int>(project_.secondsAt(step, Mode::Song));
        return at(step) + "\t" + juce::String(seconds / 60) + "'" + juce::String(seconds % 60).paddedLeft('0', 2) + "''";
    }
    if (a.heads.contains(p)) {
        const int t = trackAt(p.y);
        const auto& info = track(t);
        if (lampOf(t).contains(p)) return other = true, say("Mudo / solo");
        if (foldOf(t).contains(p)) return other = true, say("Recolher / abrir as pistas do grupo");
        if (inputOf(t, 1).contains(p)) return say("Ouvir a entrada de áudio");
        if (inputOf(t, 2).contains(p)) return say("Armar/desarmar a gravação");
        if (inputOf(t, 0).contains(p)) {
            const auto name = host.inputName ? host.inputName(info.target) : juce::String();
            return say("Entrada de áudio:") + " " + (name.isEmpty() ? say("(nenhuma)") : name);
        }
        if (info.mode == TrackInfo::Audio) return titleOf(t) + " (" + say("Pista de áudio, ligada ao canal do mixer") + " " + juce::String(info.target) + ")";
        if (info.mode == TrackInfo::Instrument) return titleOf(t) + " (" + say("Pista de instrumento") + ")";
        return titleOf(t);
    }
    if (a.grid.contains(p)) return at(step) + "\t" + titleOf(trackAt(p.y));
    return {};
}
