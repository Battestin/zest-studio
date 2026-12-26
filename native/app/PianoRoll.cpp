// Piano roll: medidas, rolagem, encaixe e tudo o que mexe nas notas e nos marcadores.
#include "PianoRoll.hpp"
#include "Controls.hpp"
#include "KeyMenu.hpp"
#include "MidiWindow.hpp"
#include "Prefs.hpp"
#include "Scales.hpp"
#include "Scores.hpp"
#include "ToolWindows.hpp"

using theme::utf8;

namespace {
constexpr float kNear = 0.0005f; // folga nas contas em passos
bool near(float a, float b) { return std::abs(a - b) < kNear; }
float toTick(float step) { return std::round(step / tools::kTick) * tools::kTick; }
} // namespace

PianoRoll::PianoRoll(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    readOptions();
    last_.length = 2;
    last_.velocity = tools::kUsual;
    snap_ = static_cast<snap::Kind>(juce::jlimit<int>(snap::Main, snap::Markers, prefs::number("piano.encaixe", snap::Main)));
    level_ = juce::jlimit(0, kRepeatLevel, prefs::number("piano.controle", tools::Velocity));
    makeTools();
    setTool(Tool::Draw);
}

PianoRoll::~PianoRoll() { stopTimer(); }

void PianoRoll::readOptions() {
    o_ = {};
    const auto flag = [](bool& out, const char* pref) { out = prefs::flag(pref, out); };
    const auto choice = [](int& out, const char* pref, int low, int high) { out = juce::jlimit(low, high, prefs::number(pref, out)); };
    choice(o_.laneHeight, "piano.faixa", 30, 600);
    choice(o_.contrast, "piano.contraste", 0, 2);
    choice(o_.segments, "piano.segmentos", 0, 4);
    choice(o_.highlight, "piano.realce", 0, 2 + scales::kChromatic);
    choice(o_.root, "piano.tonica", 0, 11);
    choice(o_.keyboard, "piano.teclado", 0, 4);
    choice(o_.labels, "piano.rotulos", 0, 3);
    if (const auto colour = prefs::get("piano.cor"); !colour.isVoid()) o_.colour = juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(colour))).withAlpha(1.0f);
    flag(o_.laneHidden, "piano.faixa.oculta");
    flag(o_.swapped, "piano.trocar");
    flag(o_.invert, "piano.inverter");
    flag(o_.map, "piano.miniatura");
    flag(o_.highMap, "piano.miniatura.alta");
    flag(o_.mapMarkers, "piano.miniatura.marcadores");
    flag(o_.keepLabels, "piano.nomes.presos");
    flag(o_.shadow, "piano.sombra");
    flag(o_.rounded, "piano.redondas");
    flag(o_.precise, "piano.preciso");
    flag(o_.smoothScroll, "piano.rolagem");
    flag(o_.helpers, "piano.guias");
    flag(o_.chordName, "piano.acorde");
    flag(o_.ghosts, "piano.fantasmas");
    flag(o_.editGhosts, "piano.fantasmas.editar");
    flag(o_.wave, "piano.onda");
    flag(o_.whiteOnly, "piano.rotulos.brancas");
    flag(o_.lengthInBox, "piano.duracao");
    flag(o_.snapScale, "piano.ajustar");
    flag(o_.resizeLeft, "piano.esquerda");
    flag(o_.wheelNudges, "piano.roda");
    flag(o_.smoothLevels, "piano.suavizar");
    flag(o_.hearPlaying, "piano.ouvir");
    flag(o_.hold, "piano.segurar");
    flag(o_.mono, "piano.mono");
    flag(o_.lasso, "piano.laco");
    flag(o_.autoLocate, "piano.canal.localizar");
    flag(o_.sameType, "piano.canal.tipo");
    if (const auto hidden = prefs::get("piano.fantasmas.fora"); hidden.isArray()) o_.hiddenGhosts = *hidden.getArray();
}
void PianoRoll::setOption(const char* pref, const juce::var& value) {
    prefs::set(pref, value);
    readOptions();
    clampScroll();
    updateTools();
    repaint();
}

void PianoRoll::refresh() {
    if (project_.channels.empty()) return;
    const bool same = shownChannel_ == channel() && shownPattern_ == project_.currentPattern;
    if (shownPattern_ >= 0 && shownPattern_ != project_.currentPattern && o_.autoLocate) locate();
    if (!same || shownNotes_ != notes().size()) select({}); // os índices podem ser de outras notas
    if (!same) {
        shownChannel_ = channel();
        shownPattern_ = project_.currentPattern;
        needsCentre_ = true;
        from_ = to_ = 0;
        drag_ = {};
        if (!areas().grid.isEmpty()) centre();
    }
    shownNotes_ = notes().size();
    gatherOutside();
    clampScroll();
    updateTools();
    repaint();
}

/** Num pattern em que este canal não toca nada, vai para o primeiro que toca. */
void PianoRoll::locate() {
    int first = -1;
    for (const auto& n : notes()) {
        if (n.channel == channel()) return;
        if (first < 0 || n.channel < first) first = n.channel;
    }
    if (first < 0) return;
    juce::MessageManager::callAsync([safe = SafePointer<PianoRoll>(this), first] {
        if (safe != nullptr && first < static_cast<int>(safe->project_.channels.size()) && safe->onChannel) safe->onChannel(first);
    });
}

/** As notas mudaram: avisa o app e arruma o que depende delas. */
void PianoRoll::changed() {
    // uma nota feita no rack deixa de ser um passo quando muda de altura ou de tamanho aqui
    if (!project_.channels.empty()) {
        const int usual = defaultKey(project_.channels[static_cast<size_t>(channel())].config);
        for (auto& n : notes())
            if (n.step && n.channel == channel() && (n.key != usual || n.length > 1.001f)) n.step = false;
    }
    shownNotes_ = notes().size();
    detected_.reset();
    if (chosen_.size() != notes().size()) select(selection_);
    if (onNotesChanged) onNotesChanged();
    updateTools();
    clampScroll();
    repaint();
}

void PianoRoll::select(edit::Selection which) {
    std::sort(which.begin(), which.end());
    which.erase(std::unique(which.begin(), which.end()), which.end());
    while (!which.empty() && which.back() >= notes().size()) which.pop_back();
    selection_ = std::move(which);
    detected_.reset();
    chosen_.assign(notes().size(), 0);
    for (const auto i : selection_) chosen_[i] = 1;
    repaint();
}

void PianoRoll::edit(const std::function<void()>& how) {
    if (project_.channels.empty()) return;
    checkpoint();
    how();
    changed();
}
void PianoRoll::onTargets(const std::function<void(zest::Note&)>& how) {
    const auto which = targets();
    if (which.empty()) return;
    edit([&] { for (const auto i : which) how(notes()[i]); });
}
void PianoRoll::hear(int key) {
    if (playing_ && !o_.hearPlaying) return;
    if (onPreview && key >= 0 && key < edit::kKeys) onPreview(channel(), key);
}

// ---------------- medidas ----------------

bool PianoRoll::flagsShown() const { return !project_.pattern().markers.empty() || project_.pattern().loop != Pattern::NoLoop; }

PianoRoll::Areas PianoRoll::areas() const {
    Areas a;
    const int w = getWidth(), h = getHeight(), end = juce::jmax(kKeysWidth + 60, w - kRight), across = end - kKeysWidth;
    const int map = o_.highMap ? 41 : 21, head = map + 20 + (flagsShown() ? kFlag : 0);
    const bool hidden = o_.laneHidden, swapped = o_.swapped;
    const int lane = laneHeight();
    a.corner = {0, 0, kKeysWidth, head};
    a.left = {kKeysWidth, 1, 19, map - 2};
    a.right = {end - 19, 1, 19, map - 2};
    a.map = {a.left.getRight(), 0, a.right.getX() - a.left.getRight(), map};
    a.size = {end + 1, 1, 19, map - 2};
    a.ruler = {kKeysWidth, map, across, 19};
    a.flags = {kKeysWidth, map + 19, across, head - map - 20};
    int top = head, bottom = h - 1;
    if (swapped) {
        a.lane = {kKeysWidth, head, across, hidden ? 0 : lane};
        a.splitter = {0, a.lane.getBottom() + 1, w, 8};
        top = a.splitter.getBottom() + 2;
        a.size = {end + 1, top, 19, 19};
    } else {
        a.lane = {kKeysWidth, hidden ? h + 1 : h - 1 - lane, across, hidden ? 0 : lane};
        a.splitter = {0, a.lane.getY() - 9, w, 8};
        bottom = a.splitter.getY() - 1;
    }
    a.keys = {0, top, kKeysWidth, juce::jmax(0, bottom - top)};
    a.grid = {kKeysWidth, top, across, juce::jmax(0, bottom - top)};
    const int up = swapped ? a.size.getBottom() + 1 : map;
    a.up = {end + 1, up, 19, 19};
    a.down = {end + 1, juce::jmax(up + 19, bottom - 19), 19, 19};
    a.scroll = {end + 1, a.up.getBottom(), 19, juce::jmax(0, a.down.getY() - a.up.getBottom())};
    if (!hidden) {
        a.control = {9, a.lane.getY() + 1, 63, 20};
        a.zoom = {end + 1, a.lane.getY(), 19, 19};
    }
    return a;
}

int PianoRoll::yFor(int key) const { return areas().grid.getY() + (edit::kKeys - 1 - key) * row_ - juce::roundToInt(top_); }
int PianoRoll::keyAt(int y) const {
    const float row = std::floor((static_cast<float>(y - areas().grid.getY()) + top_) / static_cast<float>(row_));
    return edit::kKeys - 1 - static_cast<int>(row);
}
float PianoRoll::seen() const { return static_cast<float>(areas().grid.getWidth()) / stepWidth_; }
/** Sempre sobram quatro compassos depois da última nota. */
float PianoRoll::total() const {
    const auto& p = project_.pattern();
    float end = project_.lengthOf(p);
    for (const auto& n : p.notes)
        if (n.channel == channel()) end = juce::jmax(end, n.start + n.length);
    for (const auto& m : p.markers) end = juce::jmax(end, m.step);
    return juce::jmin(kMaxSteps, end + 4 * static_cast<float>(project_.meterOf(p).barSteps()));
}
void PianoRoll::clampScroll() {
    first_ = juce::jlimit(0.0f, juce::jmax(0.0f, total() - seen()), first_);
    top_ = juce::jlimit(0.0f, juce::jmax(0.0f, static_cast<float>(edit::kKeys * row_ - areas().grid.getHeight())), top_);
}

/** O zoom da faixa é em volta do valor de fábrica do nível. */
juce::Range<float> PianoRoll::levelsSeen() const {
    const float usual = level_ < tools::kLevels ? tools::usualLevel(level_) : 0, size = 1 / laneZoom_;
    return juce::Range<float>::withStartAndLength(juce::jlimit(0.0f, 1 - size, usual - size / 2), size);
}
float PianoRoll::levelAt(int y) const {
    const auto lane = areas().lane;
    const auto seen = levelsSeen();
    return juce::jlimit(0.0f, 1.0f, seen.getStart() + seen.getLength() * static_cast<float>(lane.getBottom() - y) / static_cast<float>(juce::jmax(1, lane.getHeight())));
}
float PianoRoll::yOfLevel(float value) const {
    const auto lane = areas().lane;
    const auto seen = levelsSeen();
    return static_cast<float>(lane.getBottom()) - (value - seen.getStart()) / seen.getLength() * static_cast<float>(lane.getHeight());
}
float PianoRoll::laneValue(const zest::Note& n) const {
    return level_ == kRepeatLevel ? static_cast<float>(repeatIndex(n.repeat)) / static_cast<float>(std::size(kRepeats) - 1) : tools::levelOf(n, level_);
}
void PianoRoll::setLaneValue(zest::Note& n, float value) const {
    if (level_ == kRepeatLevel) n.repeat = kRepeats[juce::jlimit(0, static_cast<int>(std::size(kRepeats)) - 1, juce::roundToInt(value * static_cast<float>(std::size(kRepeats) - 1)))].steps;
    else tools::setLevel(n, level_, value);
}

juce::Point<int> PianoRoll::pointFor(float step, int key) const { return {juce::roundToInt(std::ceil(xFor(step))) + 1, yFor(key) + row_ / 2}; }
juce::Point<int> PianoRoll::levelPoint(float step, float value) const { return {juce::roundToInt(xFor(step)), juce::roundToInt(yOfLevel(value))}; }

/** Põe no meio da altura as notas do canal ou, sem nenhuma, a nota padrão dele. */
void PianoRoll::centre() {
    if (project_.channels.empty()) return;
    int low = edit::kKeys, high = -1;
    for (const auto& n : notes())
        if (n.channel == channel()) low = juce::jmin(low, n.key), high = juce::jmax(high, n.key);
    if (high < 0) low = high = defaultKey(project_.channels[static_cast<size_t>(channel())].config);
    const float middle = (static_cast<float>(edit::kKeys - 1) - static_cast<float>(low + high) / 2.0f + 0.5f) * static_cast<float>(row_);
    top_ = middle - static_cast<float>(areas().grid.getHeight()) / 2;
    first_ = 0;
    needsCentre_ = false;
    clampScroll();
    repaint();
}
void PianoRoll::showStep(float step) {
    if (needsCentre_) centre();
    first_ = step - seen() / 2;
    clampScroll();
    repaint();
}
void PianoRoll::zoomTo(float stepWidth, float x) {
    const float at = stepAt(x);
    stepWidth_ = juce::jlimit(kNarrowest, kWidest, stepWidth);
    first_ = at - (x - kKeysWidth) / stepWidth_;
    clampScroll();
    repaint();
}
void PianoRoll::rowsTo(int height, int y) {
    const auto grid = areas().grid;
    const float at = (static_cast<float>(y - grid.getY()) + top_) / static_cast<float>(row_);
    row_ = juce::jlimit(6, 90, height);
    top_ = at * static_cast<float>(row_) - static_cast<float>(y - grid.getY());
    clampScroll();
    repaint();
}
/** Escolhe o zoom que mostra este pedaço inteiro, com `margin` vezes de folga em volta. */
void PianoRoll::showRange(float from, float to, int low, int high, float margin) {
    const auto grid = areas().grid;
    if (grid.isEmpty()) return;
    stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(grid.getWidth()) / juce::jmax(0.25f, (to - from) * margin));
    row_ = juce::jlimit(6, 76, grid.getHeight() / juce::jmax(1, high - low + 1));
    first_ = from - (seen() - (to - from)) / 2;
    top_ = (static_cast<float>(edit::kKeys) - static_cast<float>(low + high + 1) / 2.0f) * static_cast<float>(row_) - static_cast<float>(grid.getHeight()) / 2;
    clampScroll();
    repaint();
}
/** As notas todas, com uma oitava de folga. */
void PianoRoll::zoomFar() {
    int low = edit::kKeys, high = -1;
    float end = 0;
    for (const auto& n : notes())
        if (n.channel == channel()) low = juce::jmin(low, n.key), high = juce::jmax(high, n.key), end = juce::jmax(end, n.start + n.length);
    if (high < 0) low = high = 60;
    end = juce::jmax(end, project_.lengthOf(project_.pattern()));
    showRange(0, end * 1.5f, juce::jmax(0, low - 12), juce::jmin(edit::kKeys - 1, high + 12), 1);
    first_ = 0;
    clampScroll();
}
void PianoRoll::zoomOnSelection() {
    int low = edit::kKeys, high = -1;
    float from = kMaxSteps, to = 0;
    for (const auto i : selection_) {
        const auto& n = notes()[i];
        low = juce::jmin(low, n.key), high = juce::jmax(high, n.key);
        from = juce::jmin(from, n.start), to = juce::jmax(to, n.start + n.length);
    }
    if (timeChosen()) from = from_, to = to_;
    if (to <= from) return zoomFar(); // sem nada escolhido, tudo
    if (high >= 0) {
        showRange(from, to, juce::jmax(0, low - 6), juce::jmin(edit::kKeys - 1, high + 6), 1.05f);
        return;
    }
    stepWidth_ = juce::jlimit(kNarrowest, kWidest, static_cast<float>(areas().grid.getWidth()) / ((to - from) * 1.05f));
    first_ = from - (seen() - (to - from)) / 2;
    clampScroll();
    repaint();
}

void PianoRoll::resized() {
    if (needsCentre_ && !areas().grid.isEmpty()) centre();
    clampScroll();
}

// ---------------- encaixe ----------------

float PianoRoll::gridSize() const {
    const auto meter = project_.meterOf(project_.pattern());
    return snap::size(snap_, stepWidth_, meter.beatSteps(), meter.barSteps());
}
float PianoRoll::snap() const {
    const float size = gridSize();
    return size > 0 ? size : 1;
}
bool PianoRoll::bySnapLines() const { return snap_ == snap::Events || snap_ == snap::Markers; }

float PianoRoll::snapped(float step, bool free, bool down) const {
    step = juce::jlimit(0.0f, kMaxSteps, step);
    if (free) return toTick(step);
    if (bySnapLines()) { // o começo ou o fim de outra nota, ou um marcador
        float best = -1;
        const auto offer = [&](float at) { if (best < 0 || std::abs(at - step) < std::abs(best - step)) best = at; };
        if (snap_ == snap::Markers) {
            for (const auto& m : project_.pattern().markers) offer(m.step);
        } else {
            const auto moving = [&](size_t i) { return std::find(drag_.moving.begin(), drag_.moving.end(), i) != drag_.moving.end(); };
            for (size_t i = 0; i < notes().size(); ++i)
                if (!moving(i)) offer(notes()[i].start), offer(notes()[i].start + notes()[i].length);
        }
        return best >= 0 ? best : std::round(step);
    }
    const float size = gridSize();
    if (size <= 0) return toTick(step);
    const auto origin = static_cast<float>(project_.meterAt(project_.pattern(), static_cast<double>(step) + 0.0001).start);
    return origin + snap::place(step - origin, size, down ? snap::Cell : snap_);
}
float PianoRoll::snappedMove(float from, float to, bool free) const {
    if (free) return toTick(to - from);
    if (bySnapLines()) return snapped(to, false) - from;
    const float size = gridSize();
    return size <= 0 ? toTick(to - from) : std::round((to - from) / size) * size;
}

std::pair<int, int> PianoRoll::highlightAt(float step) const {
    const Marker* last = nullptr;
    for (const auto& m : project_.pattern().markers)
        if (m.kind == Marker::Key && m.step <= step + kNear) last = &m;
    if (last == nullptr) return {o_.root, o_.highlight};
    return {juce::jlimit(0, 11, last->a), juce::jlimit(0, 2 + scales::kChromatic, last->b)};
}
PianoRoll::Scale PianoRoll::scale(float step) const {
    const auto [root, highlight] = highlightAt(step < 0 ? first_ : step);
    if (highlight >= 3) return {root, highlight - 3};
    if (highlight != 2 || project_.channels.empty()) return {root, -1};
    if (!detected_) { // só se descobre de novo quando as notas mudam
        int found = 0;
        bool minor = false;
        const auto which = targets();
        const bool known = which.size() >= 3 && edit::detectScale(notes(), which, found, minor);
        detected_ = Scale{known ? found : root, known ? minor ? scales::kMinor : scales::kMajor : -1};
    }
    return *detected_;
}
bool PianoRoll::scaleSnap(float step) const { return o_.snapScale && scale(step).scale >= 0; }
int PianoRoll::toScale(int key, float step) const {
    key = juce::jlimit(0, edit::kKeys - 1, key);
    if (!o_.snapScale) return key;
    const auto s = scale(step);
    return s.scale < 0 ? key : juce::jlimit(0, edit::kKeys - 1, scales::nearest(s.scale, s.root, key));
}

int PianoRoll::inScale(int key) const {
    const auto s = scale(playhead_ >= 0 ? playhead_ : start_);
    return s.scale < 0 ? key : juce::jlimit(0, edit::kKeys - 1, scales::nearest(s.scale, s.root, key));
}

// ---------------- escolher ----------------

int PianoRoll::noteUnder(juce::Point<int> p) const {
    if (project_.channels.empty()) return -1;
    return edit::noteAt(notes(), channel(), stepAt(static_cast<float>(p.x)), keyAt(p.y), 4 / stepWidth_);
}
int PianoRoll::ghostUnder(juce::Point<int> p) const {
    if (!o_.ghosts) return -1;
    const float step = stepAt(static_cast<float>(p.x));
    const int key = keyAt(p.y);
    for (size_t i = notes().size(); i-- > 0;) {
        const auto& n = notes()[i];
        if (n.channel != channel() && n.key == key && step >= n.start && step < n.start + n.length && ghostShown(n.channel)) return static_cast<int>(i);
    }
    return -1;
}
int PianoRoll::chainUnder(juce::Point<int> p) const {
    const int key = keyAt(p.y);
    const auto x = static_cast<float>(p.x);
    for (size_t i = 0; i < notes().size(); ++i) {
        const auto& n = notes()[i];
        if (n.channel != channel() || n.key != key || std::abs(xFor(n.start + n.length) - x) > 3) continue;
        for (const auto& next : notes())
            if (next.channel == channel() && next.key == key && near(next.start, n.start + n.length)) return static_cast<int>(i);
    }
    return -1;
}

void PianoRoll::selectAll() {
    select(edit::allOf(notes(), channel()));
    const auto bar = static_cast<float>(project_.meterOf(project_.pattern()).barSteps());
    from_ = 0;
    to_ = juce::jmax(bar, project_.lengthOf(project_.pattern()));
    repaint();
}
void PianoRoll::deselect() {
    select({});
    from_ = to_ = 0;
    repaint();
}
/** O tempo na régua e as notas que começam dentro dele. */
void PianoRoll::selectTime(float from, float to) {
    from_ = juce::jmax(0.0f, juce::jmin(from, to));
    to_ = juce::jmin(kMaxSteps, juce::jmax(from, to));
    edit::Selection inside;
    if (timeChosen())
        for (size_t i = 0; i < notes().size(); ++i)
            if (const auto& n = notes()[i]; n.channel == channel() && n.start < to_ - kNear && n.start + n.length > from_ + kNear) inside.push_back(i);
    select(std::move(inside));
}
void PianoRoll::selectTimeAround() {
    float from = kMaxSteps, to = 0;
    for (const auto i : targets()) from = juce::jmin(from, notes()[i].start), to = juce::jmax(to, notes()[i].start + notes()[i].length);
    if (to <= from) return;
    const auto beat = static_cast<float>(project_.meterOf(project_.pattern()).beatSteps());
    from_ = std::floor(from / beat + kNear) * beat;
    to_ = std::ceil(to / beat - kNear) * beat;
    repaint();
}
void PianoRoll::moveTime(int by) {
    const auto bar = static_cast<float>(project_.meterOf(project_.pattern()).barSteps());
    if (!timeChosen()) {
        selectTime(0, bar);
        return;
    }
    const float size = to_ - from_, from = juce::jlimit(0.0f, kMaxSteps - size, from_ + static_cast<float>(by) * size);
    selectTime(from, from + size);
    if (from_ < first_ || to_ > first_ + seen()) showStep((from_ + to_) / 2);
}

// ---------------- mexer nas notas ----------------

tools::Place PianoRoll::place() const {
    const auto& p = project_.pattern();
    const auto meter = project_.meterOf(p);
    tools::Place place;
    place.channel = channel();
    place.snap = gridSize();
    place.beat = static_cast<float>(meter.beatSteps());
    place.bar = static_cast<float>(meter.barSteps());
    place.whole = project_.lengthOf(p);
    place.from = from_;
    place.to = to_;
    place.tempo = project_.tempo;
    return place;
}
void PianoRoll::preview(edit::Notes now, edit::Selection chosen) {
    notes() = std::move(now);
    select(std::move(chosen));
    changed();
}
void PianoRoll::keep(edit::Notes before) {
    auto now = std::move(notes());
    notes() = std::move(before);
    checkpoint();
    notes() = std::move(now);
    changed();
}
void PianoRoll::setGuides(std::function<std::vector<float>(float, float)> guides) {
    guides_ = std::move(guides);
    repaint();
}

/** Uma nota nova sai igual à última em que se mexeu. */
zest::Note PianoRoll::fresh(float start, int key) const {
    auto n = last_;
    n.start = juce::jlimit(0.0f, kMaxSteps - 0.25f, start);
    n.length = juce::jmin(n.length, kMaxSteps - n.start);
    n.channel = channel();
    n.key = juce::jlimit(0, edit::kKeys - 1, key);
    n.muted = n.step = false;
    n.group = 0;
    n.colour = colour_;
    n.slide = slide_;
    n.porta = porta_ && !slide_;
    return n;
}
void PianoRoll::remember(const zest::Note& note) { last_ = note; }

void PianoRoll::deleteNotes(const edit::Selection& which) {
    std::vector<char> gone(notes().size(), 0);
    for (const auto i : which)
        if (i < gone.size()) gone[i] = 1;
    edit::Notes left;
    edit::Selection kept;
    for (size_t i = 0; i < notes().size(); ++i) {
        if (gone[i] != 0) continue;
        if (isChosen(i)) kept.push_back(left.size());
        left.push_back(notes()[i]);
    }
    notes() = std::move(left);
    select(std::move(kept));
}
void PianoRoll::copyNotes() {
    clipboard_ = edit::copy(notes(), targets());
    prefs::set("piano.copiado", first_); // colar guarda o lugar na tela
}
/** As notas aparecem no mesmo lugar da tela em que estavam ao copiar, em tempos inteiros. */
void PianoRoll::pasteNotes() {
    if (clipboard_.empty()) return;
    const auto beat = static_cast<float>(project_.meterOf(project_.pattern()).beatSteps());
    float earliest = kMaxSteps;
    for (const auto& n : clipboard_) earliest = juce::jmin(earliest, n.start);
    const float scrolled = first_ - static_cast<float>(prefs::get("piano.copiado", 0.0));
    const float by = juce::jmax(-earliest, std::round(scrolled / beat) * beat);
    auto copies = clipboard_;
    copies.erase(std::remove_if(copies.begin(), copies.end(), [by](const zest::Note& n) { return n.start + by >= kMaxSteps - 0.25f; }), copies.end());
    for (auto& n : copies) n.start += by;
    if (notes().size() + copies.size() > tools::kMaxNotes) return;
    edit([&] { select(edit::paste(notes(), copies, channel())); });
}
void PianoRoll::duplicateNotes() {
    const auto which = targets();
    if (which.empty() || notes().size() + which.size() > tools::kMaxNotes) return;
    edit([&] {
        if (!timeChosen()) {
            select(edit::duplicate(notes(), which));
            return;
        }
        auto copies = edit::copy(notes(), which); // o tempo escolhido é o intervalo da repetição
        const float size = to_ - from_;
        copies.erase(std::remove_if(copies.begin(), copies.end(), [size](const zest::Note& n) { return n.start + size >= kMaxSteps - 0.25f; }), copies.end());
        for (auto& n : copies) n.start += size;
        select(edit::paste(notes(), copies, channel()));
        from_ += size;
        to_ += size;
    });
}
/** Anda com as notas, todas juntas, sem sair da grade. */
void PianoRoll::nudge(float steps, int keys) {
    const auto which = targets();
    if (which.empty()) return;
    float earliest = kMaxSteps, latest = 0;
    int low = edit::kKeys, high = 0;
    for (const auto i : which) {
        const auto& n = notes()[i];
        earliest = juce::jmin(earliest, n.start), latest = juce::jmax(latest, n.start);
        low = juce::jmin(low, n.key), high = juce::jmax(high, n.key);
    }
    steps = juce::jlimit(-earliest, juce::jmax(0.0f, kMaxSteps - 0.25f - latest), steps);
    keys = juce::jlimit(-low, edit::kKeys - 1 - high, keys);
    if (near(steps, 0) && keys == 0) return;
    edit([&] {
        for (const auto i : which) {
            auto& n = notes()[i];
            const auto s = scale(n.start);
            const bool degrees = o_.snapScale && s.scale >= 0 && std::abs(keys) == 1; // na escala, um semitom vira um grau
            n.start += steps;
            int key = n.key + keys;
            while (degrees && key > 0 && key < edit::kKeys - 1 && !scales::contains(s.scale, s.root, key)) key += keys;
            n.key = juce::jlimit(0, edit::kKeys - 1, key);
        }
    });
    if (keys != 0) hear(notes()[which.back()].key);
}
void PianoRoll::rotateNotes(int by) {
    if (targets().empty()) return;
    edit([&] { tools::rotate(notes(), targets(), static_cast<float>(by) * snap(), place().bar); });
}
void PianoRoll::glueNotes() {
    const auto which = targets();
    if (which.empty()) return;
    edit([&] {
        const bool some = !selection_.empty();
        auto glued = edit::glue(notes(), which);
        select(some ? std::move(glued) : edit::Selection());
    });
}
void PianoRoll::legato() {
    const auto which = targets();
    if (which.empty()) return;
    edit([&] { select(tools::run(notes(), selection_, place(), tools::Articulate())); });
}
void PianoRoll::quickQuantize(bool ends) {
    if (targets().empty()) return;
    tools::Quantize how;
    how.start = 1;
    how.reach = 1000;
    how.length = ends ? 1.0f : 0.0f;
    how.ends = ends ? tools::Quantize::ToEnd : tools::Quantize::LeaveLength;
    edit([&] { select(tools::run(notes(), selection_, place(), how)); });
}
void PianoRoll::quickChop() {
    if (targets().empty()) return;
    tools::Chop how;
    how.pattern = tools::cuts().front();
    edit([&] { select(tools::run(notes(), selection_, place(), how)); });
}
void PianoRoll::muteNotes(bool mute) {
    onTargets([mute](zest::Note& n) { n.muted = mute; });
}
void PianoRoll::space(bool open, bool cut) {
    if (!timeChosen()) return;
    edit([&] {
        if (open) tools::insertSpace(notes(), channel(), from_, to_, cut);
        else tools::deleteSpace(notes(), channel(), from_, to_);
        select({});
    });
}
void PianoRoll::trim() {
    if (!timeChosen()) return;
    edit([&] {
        tools::trim(notes(), channel(), from_, to_);
        deselect();
        first_ = 0;
    });
}

// ---------------- fantasmas ----------------

bool PianoRoll::ghostShown(int c) const {
    return o_.ghosts && c >= 0 && c < static_cast<int>(project_.channels.size()) && !o_.hiddenGhosts.contains(project_.channels[static_cast<size_t>(c)].id);
}
/** As notas dos outros canais neste pattern. */
std::vector<zest::Note> PianoRoll::ghosts() const {
    std::vector<zest::Note> list;
    std::vector<char> shown;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) shown.push_back(c != channel() && ghostShown(c));
    for (const auto& n : notes())
        if (n.channel < static_cast<int>(shown.size()) && shown[static_cast<size_t>(n.channel)] != 0) list.push_back(n);
    return list;
}
/** Notas de outros patterns que tocam ao mesmo tempo que este na Playlist: as deste canal e as das pistas que as mostram. */
void PianoRoll::gatherOutside() {
    outside_.clear();
    const Clip* mine = nullptr;
    for (const auto& c : project_.clips)
        if (c.isPattern() && c.pattern == project_.currentPattern && (mine == nullptr || c.start < mine->start)) mine = &c;
    if (mine == nullptr) return;
    const float origin = mine->start - mine->skip, to = mine->start + mine->length;
    for (const auto& c : project_.clips) {
        if (!c.isPattern() || c.pattern == project_.currentPattern || c.muted || c.start >= to || c.start + c.length <= mine->start) continue;
        const bool all = project_.tracks[static_cast<size_t>(c.track)].ghosts;
        for (auto n : ::cutNotes(project_.patterns[static_cast<size_t>(c.pattern)].notes, c.skip, c.length, false)) {
            n.start += c.start - origin;
            if (n.muted || (!all && n.channel != channel()) || n.start < mine->skip || n.start >= mine->skip + mine->length) continue;
            if (outside_.size() >= 2000) return;
            outside_.push_back(n);
        }
    }
}

// ---------------- marcadores ----------------

/** Entre os do mesmo passo, o mais novo fica por cima. */
void PianoRoll::putMarker(const Marker& marker) {
    const auto place = std::upper_bound(markers().begin(), markers().end(), marker, [](const Marker& a, const Marker& b) { return a.step < b.step; });
    markers().insert(place, marker);
}
/** Onde um marcador novo entra: no começo do tempo escolhido ou onde está tocando. */
float PianoRoll::markerPlace() const { return timeChosen() ? from_ : playhead_ >= 0 ? std::floor(playhead_) : start_; }
/** Onde a caixa de nome abre: embaixo da régua, naquele passo. */
juce::Point<int> PianoRoll::nameSpot(float step) const {
    const auto a = areas();
    const int x = juce::jlimit(kKeysWidth, juce::jmax(kKeysWidth, a.ruler.getRight() - 40), juce::roundToInt(xFor(step)));
    auto* parent = host.names != nullptr ? host.names->getParentComponent() : nullptr;
    return parent == nullptr ? juce::Point<int>() : parent->getLocalPoint(this, juce::Point<int>(x, a.ruler.getBottom() + 2));
}
/** `usual`, ou com o primeiro número livre: "Auto", "Auto #2", "Auto #3"… */
juce::String PianoRoll::freeName(const juce::String& usual, bool alone) const {
    const auto taken = [this](const juce::String& name) {
        const auto& list = project_.pattern().markers;
        return std::any_of(list.begin(), list.end(), [&](const Marker& m) { return m.name == name; });
    };
    if (alone && !taken(usual)) return usual;
    for (int i = alone ? 2 : 1;; ++i)
        if (const auto name = usual + " #" + juce::String(i); !taken(name)) return name;
}
void PianoRoll::addMarker() { addMarkerAt(markerPlace()); }
void PianoRoll::addMarkerAt(float step) {
    if (host.names == nullptr) return;
    host.names->open(nameSpot(step), freeName(i18n::tr("Marcador"), false), i18n::tr("Nome do marcador"), std::nullopt, [safe = SafePointer<PianoRoll>(this), step](const juce::String& name, juce::Colour) {
        if (safe != nullptr) safe->edit([&] { safe->putMarker({step, name}); });
    });
}
void PianoRoll::autoMarker() {
    edit([&] { putMarker({markerPlace(), freeName("Auto", true)}); });
}
/** Dentro do tempo escolhido; o nome escrito é a base do nome de todos. */
void PianoRoll::addMarkers(int bars) {
    if (host.names == nullptr || (bars == 0 && !timeChosen())) return;
    const float first = timeChosen() ? from_ : 0.0f, last = timeChosen() ? to_ : project_.lengthOf(project_.pattern()); // sem tempo escolhido, o pattern todo
    host.names->open(nameSpot(first), {}, i18n::tr("Nome de base dos marcadores"), std::nullopt, [safe = SafePointer<PianoRoll>(this), bars, from = first, to = last](const juce::String& typed, juce::Colour) {
        if (safe == nullptr) return;
        const auto base = typed.isEmpty() ? i18n::tr("Marcador") : typed;
        safe->edit([&] {
            if (bars == 0) {
                safe->putMarker({from, base + " - " + i18n::tr(utf8("começo"))});
                safe->putMarker({to, base + " - " + i18n::tr("fim")});
                return;
            }
            const auto size = static_cast<float>(bars * safe->project_.meterAt(safe->project_.pattern(), from).meter.barSteps());
            int number = 0;
            for (float at = from; at < to - kNear; at += size) { // onde já há um, só o número anda
                const auto name = base + " #" + juce::String(++number);
                const auto& list = safe->markers();
                if (std::none_of(list.begin(), list.end(), [at](const Marker& m) { return near(m.step, at); })) safe->putMarker({at, name});
            }
        });
    });
}
void PianoRoll::addKey(int root, int highlight) {
    edit([&] { putMarker({markerPlace(), {}, Marker::Key, root, highlight}); });
}
void PianoRoll::nameMarker(int index) {
    if (host.names == nullptr || index < 0 || index >= static_cast<int>(markers().size())) return;
    const auto& m = markers()[static_cast<size_t>(index)];
    host.names->open(nameSpot(m.step), markerText(m), i18n::tr("Nome do marcador"), std::nullopt, [safe = SafePointer<PianoRoll>(this), index, step = m.step](const juce::String& name, juce::Colour) {
        if (safe == nullptr || index >= static_cast<int>(safe->markers().size()) || !near(safe->markers()[static_cast<size_t>(index)].step, step)) return;
        safe->edit([&] { safe->markers()[static_cast<size_t>(index)].name = name; });
    });
}
/** Os do tempo escolhido ou, sem nenhum, todos. */
void PianoRoll::removeMarkers() {
    edit([&] {
        auto& list = markers();
        list.erase(std::remove_if(list.begin(), list.end(), [this](const Marker& m) { return !timeChosen() || (m.step > from_ - kNear && m.step < to_ - kNear); }), list.end());
    });
}
void PianoRoll::moveContent(int index, int by) {
    const int left = juce::jmin(index, index + by);
    if (left < 0 || left + 1 >= static_cast<int>(markers().size())) return;
    const float a = markers()[static_cast<size_t>(left)].step, b = markers()[static_cast<size_t>(left) + 1].step;
    const float c = left + 2 < static_cast<int>(markers().size()) ? markers()[static_cast<size_t>(left) + 2].step : juce::jmax(b, project_.lengthOf(project_.pattern()));
    if (b <= a || c <= b) return;
    edit([&] {
        for (auto& n : notes()) {
            if (n.start >= a - kNear && n.start < b - kNear) n.start += c - b;
            else if (n.start >= b - kNear && n.start < c - kNear) n.start -= b - a;
        }
        markers()[static_cast<size_t>(left) + 1].step = a + (c - b); // com trechos de tamanhos diferentes, a divisa muda de lugar
    });
}
juce::String PianoRoll::markerText(const Marker& m) const {
    if (m.name.isNotEmpty()) return m.name;
    switch (m.kind) {
        case Marker::Key: return keymenu::text(m.a, m.b);
        case Marker::Signature: return juce::String(m.a) + "/" + juce::String(m.b);
        case Marker::Length: return i18n::tr("Tamanho do pattern");
        case Marker::StartRecording: return i18n::tr(utf8("Começar a gravar"));
        case Marker::StopRecording: return i18n::tr("Parar de gravar");
        default: return {};
    }
}
/** Uma mudança de compasso. Com um tempo escolhido, o compasso de antes volta no fim dele. */
void PianoRoll::addSignature() { addSignatureAt(markerPlace(), -1); }
void PianoRoll::addSignatureAt(float step, int index) {
    if (host.dialogs == nullptr) return;
    const auto now = project_.meterAt(project_.pattern(), step).meter;
    const float end = index < 0 && timeChosen() && near(step, from_) ? to_ : -1;
    host.dialogs->show(makeSignatureWindow(now, [safe = SafePointer<PianoRoll>(this), step, end, now, index](zest::Meter meter) {
        if (safe == nullptr) return;
        safe->edit([&] {
            auto& list = safe->markers();
            const auto put = [&](float at, zest::Meter m) {
                list.erase(std::remove_if(list.begin(), list.end(), [&](const Marker& k) { return k.kind == Marker::Signature && near(k.step, at); }), list.end());
                safe->putMarker({at, {}, Marker::Signature, m.numerator, m.denominator});
            };
            if (index >= 0 && index < static_cast<int>(list.size()) && near(list[static_cast<size_t>(index)].step, step)) list.erase(list.begin() + index);
            put(step, meter);
            if (end > step) put(end, now);
        });
    }));
}

// ---------------- arquivos ----------------

void PianoRoll::loadScore(const juce::File& file, bool ask) {
    if (!file.hasFileExtension("mid;midi")) {
        edit::Notes found;
        const auto result = scores::load(file, channel(), found);
        if (result.wasOk()) return takeScore(found, false, {});
        if (onMessage) onMessage(result.getErrorMessage());
        return;
    }
    midi::Song song;
    if (const auto result = midi::read(file, false, song); result.failed()) {
        if (onMessage) onMessage(result.getErrorMessage());
        return;
    }
    const auto take = [safe = SafePointer<PianoRoll>(this), file](midi::Song read, const midi::Pick& pick) {
        if (safe == nullptr || (pick.zero && midi::read(file, true, read).failed())) return;
        const auto chosen = midi::picked(read, pick);
        safe->takeScore(scores::notesOf(chosen, safe->channel()), pick.blend, chosen.meters);
    };
    if (host.dialogs == nullptr || !(ask || midi::asks(song, juce::ModifierKeys::getCurrentModifiersRealtime()))) return take(std::move(song), {});
    host.dialogs->show(makeMidiWindow(song, {}, true, [take, song](midi::Pick pick) { take(song, pick); }));
}
/** As notas entram no lugar das que o canal tinha, ou junto com elas. */
void PianoRoll::takeScore(const edit::Notes& found, bool blend, const std::vector<zest::MeterChange>& meters) {
    if (found.empty()) {
        if (onMessage) onMessage(i18n::tr(utf8("Nenhuma nota nas pistas e canais escolhidos.")));
        return;
    }
    edit([&] {
        edit::Notes others;
        for (const auto& n : notes())
            if (blend || n.channel != channel()) others.push_back(n);
        edit::Selection made;
        for (const auto& n : found) {
            if (others.size() >= tools::kMaxNotes) break;
            made.push_back(others.size());
            others.push_back(n);
        }
        notes() = std::move(others);
        midi::putMeters(markers(), meters);
        select(std::move(made));
    });
    centre();
}
void PianoRoll::saveScore(const juce::File& file) {
    const auto result = scores::save(edit::copy(notes(), targets()), file, project_.tempo, project_.meterOf(project_.pattern()));
    if (onMessage) onMessage(result.failed() ? result.getErrorMessage() : i18n::tr("Salvo: ") + file.getFileName());
}
/** O MIDI vai na área de transferência do sistema como texto, para passar de um programa para outro. */
void PianoRoll::copyMidi() {
    const auto which = targets();
    if (which.empty()) return;
    juce::SystemClipboard::copyTextToClipboard(scores::toText(edit::copy(notes(), which), project_.tempo, project_.meterOf(project_.pattern())));
}
bool PianoRoll::pasteMidi() {
    edit::Notes found;
    if (!scores::fromText(juce::SystemClipboard::getTextFromClipboard(), channel(), found)) {
        if (onMessage) onMessage(i18n::tr(utf8("A área de transferência não tem notas MIDI.")));
        return false;
    }
    if (notes().size() + found.size() > tools::kMaxNotes) return false;
    edit([&] { select(edit::paste(notes(), found, channel())); });
    return true;
}
bool PianoRoll::isInterestedInFileDrag(const juce::StringArray& files) {
    return files.size() == 1 && juce::File(files[0]).hasFileExtension("zscore;mid;midi;png;jpg;jpeg;gif;wav;aif;aiff;flac;ogg;mp3");
}
/** Notas entram no canal; uma imagem ou um áudio viram o fundo da grade. */
void PianoRoll::filesDropped(const juce::StringArray& files, int, int) {
    const juce::File file(files[0]);
    if (file.hasFileExtension("zscore;mid;midi")) loadScore(file);
    else if (file.hasFileExtension("png;jpg;jpeg;gif")) setOption("piano.imagem", file.getFullPathName());
    else {
        std::shared_ptr<const zest::SampleData> sound;
        const auto result = loadSample(file, sound, kMaxClipSeconds);
        if (result.failed()) {
            if (onMessage) onMessage(result.getErrorMessage());
            return;
        }
        wave_ = std::move(sound);
        setOption("piano.onda", true);
    }
    repaint();
}
