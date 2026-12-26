// Playlist: medidas, rolagem, encaixe e tudo o que mexe nos blocos, nas pistas e nos marcadores.
#include "Playlist.hpp"
#include "Ask.hpp"
#include "KeyMenu.hpp"
#include "Prefs.hpp"
#include "SampleEdit.hpp"
#include "ToolWindows.hpp"

using theme::utf8;

namespace {
constexpr float kNear = 0.0005f; // folga nas contas em passos
bool near(float a, float b) { return std::abs(a - b) < kNear; }
float toTick(float step) { return std::round(step * 24) / 24; }
} // namespace

Playlist::Playlist(Project& project) : project_(project), picker_(project) {
    setWantsKeyboardFocus(true);
    snap_ = static_cast<snap::Kind>(juce::jlimit<int>(snap::Main, snap::Markers, prefs::number("playlist.encaixe", snap::Main)));
    addAndMakeVisible(picker_);
    picker_.onTab = [this](int kind) { picker_.show(kind, source()); };
    picker_.onTabMenu = [this](int kind) { tabMenu(kind, picker_); };
    picker_.onPick = [this](const ClipSource& s) {
        last_.erase(std::remove_if(last_.begin(), last_.end(), [&](const Clip& c) { return sourceOf(c) == s; }), last_.end()); // entra inteiro
        choose(s);
    };
    picker_.onOpen = [this](const ClipSource& s) { openSource(arrange::fresh(project_, s, 0, 0), 0, false); };
    picker_.onRename = [this](const ClipSource& s) { nameSource(s, &picker_); };
    picker_.onMenu = [this](const ClipSource& s) { sourceMenu(s, picker_); };
    picker_.onHear = [this](const ClipSource& s) {
        Project alone = project_;
        alone.clips = {arrange::fresh(project_, s, 0, 0)};
        if (host.hear) host.hear(renderClips(alone, {0}, 0));
    };
    picker_.onMove = [this](const ClipSource& s, int by) {
        ClipSource now = s;
        edit([&] {
            if (s.kind == ClipSource::Pattern) {
                patterns::move(project_, s.index, by);
                now.index = juce::jlimit(0, static_cast<int>(project_.patterns.size()) - 1, s.index + by);
            } else if (s.kind == ClipSource::Automation) {
                auto& lanes = project_.automation;
                const auto found = std::find_if(lanes.begin(), lanes.end(), [&](const AutomationLane& l) { return l.id == s.index; });
                const auto to = found - lanes.begin() + by;
                if (found != lanes.end() && to >= 0 && to < static_cast<std::ptrdiff_t>(lanes.size())) std::iter_swap(found, lanes.begin() + to);
            } else { // troca de lugar com o áudio vizinho, que pode não ser o canal vizinho
                const auto all = picker_.items();
                const auto at = std::find(all.begin(), all.end(), s) - all.begin() + by;
                if (at < 0 || at >= static_cast<std::ptrdiff_t>(all.size())) return;
                now = all[static_cast<size_t>(at)];
                rack::swap(project_, s.index, now.index);
            }
        });
        if (onListChanged) onListChanged();
        choose(now);
    };
    picker_.onCarry = [this](const juce::MouseEvent& e, const ClipSource& s) { carry(e.getEventRelativeTo(this), s); };
    picker_.onAdd = [this] { if (host.findEmptyPattern) host.findEmptyPattern(true, true); };
    makeTools();
    readOptions();
    refresh();
    setTool(Tool::Paint);
}

Playlist::~Playlist() { stopTimer(); }

void Playlist::readOptions() {
    o_ = {};
    const auto flag = [](bool& out, const char* pref) { out = prefs::flag(pref, out); };
    const auto choice = [](int& out, const char* pref, int high) { out = juce::jlimit(0, high, prefs::number(pref, out)); };
    choice(o_.contrast, "playlist.contraste", 2);
    choice(o_.segments, "playlist.segmentos", 4);
    choice(o_.behind, "playlist.fundo", 6);
    choice(o_.level, "playlist.altura", 132);
    choice(o_.headerDrop, "playlist.cabecalho", 3);
    choice(o_.noteInk, "playlist.cornotas", 2);
    choice(o_.editIn, "playlist.editar", 3);
    choice(o_.jumps, "playlist.saltos", 5);
    choice(o_.pickerWidth, "playlist.seletor.largura", 3);
    if (const auto colour = prefs::get("playlist.cor"); !colour.isVoid()) o_.colour = juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(colour))).withAlpha(1.0f);
    flag(o_.invert, "playlist.inverter");
    flag(o_.separators, "playlist.separadores");
    flag(o_.keepLabels, "playlist.nomes.presos");
    flag(o_.content, "playlist.conteudo");
    flag(o_.shadow, "playlist.sombra");
    flag(o_.hideCollapsed, "playlist.recolhidas");
    flag(o_.showFades, "playlist.fades.ver");
    flag(o_.showGain, "playlist.ganho.ver");
    flag(o_.gainScale, "playlist.ganho.escala");
    flag(o_.smoothScroll, "playlist.rolagem");
    flag(o_.precise, "playlist.preciso");
    flag(o_.map, "playlist.miniatura");
    flag(o_.highMap, "playlist.miniatura.alta");
    flag(o_.mapMarkers, "playlist.miniatura.marcadores");
    flag(o_.audioControls, "playlist.audio.botoes");
    flag(o_.audioLevels, "playlist.audio.niveis");
    flag(o_.instrumentLevels, "playlist.instrumento.niveis");
    flag(o_.resizeLeft, "playlist.esquerda");
    flag(o_.wheelNudges, "playlist.roda");
    flag(o_.headerLocks, "playlist.prender");
    flag(o_.manualFades, "playlist.fades.manuais");
    flag(o_.snapFades, "playlist.fades.encaixe");
    flag(o_.variants, "playlist.variantes");
    flag(o_.selectDropped, "playlist.soltos");
    flag(o_.fades, "playlist.fades");
    flag(o_.quiet, "playlist.zero");
    flag(o_.stretch, "playlist.esticar");
    flag(o_.stepping, "playlist.passos");
    flag(o_.sliding, "playlist.deslizar");
    flag(o_.scrollTo, "playlist.editar.rolar");
    flag(o_.lasso, "playlist.laco");
    flag(o_.picker, "playlist.seletor");
    flag(o_.clipProgress, "playlist.performance.clipes");
    flag(o_.trackProgress, "playlist.performance.pistas");
    flag(o_.pickerRight, "playlist.seletor.direita");
    picker_.setOptions(prefs::flag("playlist.seletor.vazios", false), prefs::flag("playlist.seletor.arrastar", true));
    measure();
}
void Playlist::setOption(const char* pref, const juce::var& value) {
    const float from = first_;
    prefs::set(pref, value);
    readOptions();
    first_ = from; // o tempo à vista continua o mesmo quando o seletor muda de tamanho
    resized();
    updateTools();
    repaint();
}

void Playlist::refresh() {
    if (!telling_) drag_ = {};
    notes_.clear();
    edges_ = project_.edges();
    if (project_.laneWithId(automation_) == nullptr) automation_ = 0;
    resized();
    hovered_ = spotAt(mouse_);
    picker_.show(picker_.kind(), source());
    picker_.refresh();
    updateTools();
    if (onTitle) onTitle();
    tellWindow();
    repaint();
}

void Playlist::startOver() {
    drag_ = {};
    clipboard_.clear();
    last_.clear();
    track_ = trackEnd_ = -1;
    automation_ = 0;
    first_ = 0;
    top_ = 0;
    refresh();
}

void Playlist::changed(bool lists) {
    notes_.clear();
    edges_ = project_.edges();
    resized();
    hovered_ = spotAt(mouse_);
    if (lists) picker_.show(picker_.kind(), source());
    picker_.refresh();
    {
        const juce::ScopedValueSetter<bool> mine(telling_, true);
        if (const auto& tell = lists ? onListChanged : onChanged) tell();
    }
    updateTools();
    tellWindow();
    repaint();
}

void Playlist::edit(const std::function<void()>& how) {
    checkpoint();
    how();
    changed();
}
bool Playlist::attempt(const std::function<bool(Project&)>& how, bool lists) {
    Project next = project_;
    if (!how(next)) return false;
    checkpoint();
    project_ = std::move(next);
    changed(lists);
    return true;
}
void Playlist::changing() {
    edges_ = project_.edges();
    measure();
    if (onChanged) onChanged();
    tellWindow();
    repaint();
}
void Playlist::onClips(const Chosen& which, const std::function<void(Clip&)>& how) {
    if (which.empty()) return;
    edit([&] {
        for (const auto i : which)
            if (i < clips().size()) how(clips()[i]);
    });
}

// ---------------- medidas ----------------

Playlist::Areas Playlist::areas() const {
    Areas a;
    const int w = getWidth(), h = getHeight(), list = ClipPicker::widthOf(o_.pickerWidth);
    const bool right = o_.picker && o_.pickerRight, left = o_.picker && !o_.pickerRight;
    const int heads = left ? list + 6 : 1, end = juce::jmax(heads + kHeads + 40, (right ? w - list - 5 : w) - 21);
    const int map = o_.highMap ? 41 : 21, head = map + 20 + (flagsShown() ? kFlag : 0), bottom = juce::jmax(head, h - 1);
    if (left) {
        a.picker = {0, 0, list, h};
        a.splitter = {list, 0, 5, h};
    } else if (right) {
        a.picker = {end + 26, 0, list, h};
        a.splitter = {end + 21, 0, 5, h};
    }
    const int grid = heads + kHeads + 2;
    a.add = {heads, 1, 29, head - 2};
    a.box = {heads + 30, 1, 80, head - 2};
    a.left = {grid, 1, 19, map - 2};
    a.right = {end - 19, 1, 19, map - 2};
    a.map = {a.left.getRight(), 0, juce::jmax(0, a.right.getX() - a.left.getRight()), map};
    a.size = {end + 1, 1, 19, map - 2};
    a.ruler = {grid, map, end - grid, 19};
    a.flags = {grid, map + 19, end - grid, head - map - 20};
    a.heads = {heads, head, 100, bottom - head};
    a.gutter = {heads + 101, head, 9, bottom - head};
    a.grid = {grid, head, end - grid, bottom - head};
    a.up = {end + 1, map, 19, 19};
    a.down = {end + 1, juce::jmax(map + 19, bottom - 19), 19, 19};
    a.scroll = {end + 1, a.up.getBottom(), 19, juce::jmax(0, a.down.getY() - a.up.getBottom())};
    return a;
}

bool Playlist::folded(int t) const { return track(t).grouped && track(project_.groupOf(t)).collapsed; }
int Playlist::naturalHeight(int t) const {
    const auto& info = track(t);
    if (info.height > 0) return juce::jlimit(8, 600, juce::roundToInt(info.height));
    return 16 + juce::roundToInt(static_cast<float>(2 * o_.level) * info.size);
}
void Playlist::measure() {
    const auto a = areas();
    gridX_ = a.grid.getX();
    gridRight_ = a.grid.getRight();
    gridY_ = a.grid.getY();
    bool closed = false; // o grupo em que a conta está passando
    for (int t = 0, y = 0; t < kTracks; ++t) {
        const auto& info = track(t);
        const bool child = t > 0 && info.grouped;
        if (!child) closed = info.collapsed;
        tops_[static_cast<size_t>(t)] = y;
        y += child && closed ? (o_.hideCollapsed ? 0 : kFolded) : naturalHeight(t);
        tops_[static_cast<size_t>(t) + 1] = y;
    }
}
int Playlist::trackAt(int y) const {
    const auto found = std::upper_bound(tops_.begin(), tops_.end(), y - gridY_ + top_);
    return juce::jlimit(0, kTracks - 1, static_cast<int>(found - tops_.begin()) - 1);
}
juce::Range<int> Playlist::tracksSeen(const Areas& a) const { return {trackAt(a.grid.getY()), trackAt(a.grid.getBottom() - 1) + 1}; }

float Playlist::seen() const { return static_cast<float>(areas().grid.getWidth()) / stepWidth_; }
/** Sempre sobram dezesseis compassos depois do fim. */
float Playlist::total() const {
    float end = project_.songLength();
    for (const auto& m : project_.markers) end = juce::jmax(end, m.step);
    for (const auto& t : project_.tempoChanges) end = juce::jmax(end, t.step);
    if (timeChosen()) end = juce::jmax(end, project_.loopEnd);
    return juce::jmin(kMaxSongSteps, end + 16 * static_cast<float>(project_.meterAt(end).meter.barSteps()));
}
void Playlist::clampScroll() {
    first_ = juce::jlimit(0.0f, juce::jmax(0.0f, total() - seen()), first_);
    top_ = juce::jlimit(0, juce::jmax(0, tops_.back() - areas().grid.getHeight()), top_);
}
void Playlist::resized() {
    measure();
    const auto a = areas();
    picker_.setVisible(!a.picker.isEmpty());
    picker_.setBounds(a.picker);
    picker_.setShape(a.grid.getY(), o_.pickerRight);
    clampScroll();
}

void Playlist::zoomTo(float stepWidth, float x) {
    const float at = stepAt(x);
    stepWidth_ = juce::jlimit(kNarrowest, kWidest, stepWidth);
    first_ = at - (x - static_cast<float>(gridX_)) / stepWidth_;
    clampScroll();
    repaint();
}
/** A altura das pistas, com a que está em `y` parada. */
void Playlist::levelTo(int level, int y) {
    level = juce::jlimit(0, 132, level);
    if (level == o_.level) return;
    const int t = trackAt(y);
    const float part = static_cast<float>(y - yFor(t)) / static_cast<float>(juce::jmax(1, heightOf(t)));
    o_.level = level;
    prefs::set("playlist.altura", level);
    measure();
    top_ = tops_[static_cast<size_t>(t)] + juce::roundToInt(part * static_cast<float>(heightOf(t))) - (y - gridY_);
    clampScroll();
    repaint();
}
/** Escolhe o zoom que mostra este trecho inteiro, com `margin` vezes de folga em volta. */
void Playlist::showRange(float from, float to, float margin) {
    const auto width = static_cast<float>(areas().grid.getWidth());
    if (to <= from || width < 1) return;
    stepWidth_ = juce::jlimit(kNarrowest, kWidest, width / ((to - from) * margin));
    first_ = from - (seen() - (to - from)) / 2;
    clampScroll();
    repaint();
}
/** Muda a altura das pistas para caberem de `from` a `to`. */
void Playlist::showTracks(int from, int to) {
    const int room = areas().grid.getHeight();
    int low = 0, high = 132;
    while (low < high) { // a maior altura em que elas ainda cabem
        const int middle = (low + high + 1) / 2;
        o_.level = middle;
        measure();
        if (tops_[static_cast<size_t>(to) + 1] - tops_[static_cast<size_t>(from)] <= room) low = middle;
        else high = middle - 1;
    }
    o_.level = juce::jmin(low, 48);
    prefs::set("playlist.altura", o_.level);
    measure();
    top_ = tops_[static_cast<size_t>(from)];
    clampScroll();
    repaint();
}
void Playlist::showTrack(int t) {
    const int height = areas().grid.getHeight(), from = tops_[static_cast<size_t>(t)], to = tops_[static_cast<size_t>(t) + 1];
    if (from < top_) top_ = from;
    else if (to > top_ + height) top_ = to - height;
    clampScroll();
    repaint();
}
void Playlist::showStep(float step) {
    first_ = step - seen() / 2;
    clampScroll();
    repaint();
}
/** A música toda. */
void Playlist::zoomFar() {
    int last = 0;
    for (const auto& c : clips()) last = juce::jmax(last, c.track);
    showRange(0, juce::jmax(static_cast<float>(project_.barSteps()), project_.songLength()), 1.02f);
    first_ = 0;
    showTracks(0, juce::jmax(3, last));
}
/** Vai e volta entre o zoom de agora e o de ver tudo. */
void Playlist::flipZoom() {
    const View now{stepWidth_, first_, top_, o_.level};
    if (zoomed_) {
        o_.level = unzoomed_.level;
        prefs::set("playlist.altura", o_.level);
        measure();
        stepWidth_ = unzoomed_.stepWidth, first_ = unzoomed_.first, top_ = unzoomed_.top;
        clampScroll();
        repaint();
    } else {
        zoomFar();
    }
    unzoomed_ = now;
    zoomed_ = !zoomed_;
}
void Playlist::zoomOnSelection() {
    auto which = selected();
    if (timeChosen()) {
        showRange(project_.loopStart, project_.loopEnd, 1.02f);
        if (which.empty()) return;
    }
    if (which.empty()) return zoomFar(); // sem nada escolhido, a música toda
    int low = kTracks, high = 0;
    for (const auto i : which) low = juce::jmin(low, clips()[i].track), high = juce::jmax(high, clips()[i].track);
    if (!timeChosen()) {
        const auto [from, to] = arrange::extent(project_, which);
        showRange(from, to, 1.05f);
    }
    showTracks(low, high);
}
/** A roda anda de pista em pista, com a de cima sempre inteira. */
void Playlist::rollBy(int tracks) {
    int t = trackAt(gridY_);
    if (tracks < 0 && tops_[static_cast<size_t>(t)] < top_) ++tracks;
    for (; tracks > 0 && t < kTracks - 1; --tracks) do ++t; while (t < kTracks - 1 && heightOf(t) == 0);
    for (; tracks < 0 && t > 0; ++tracks) do --t; while (t > 0 && heightOf(t) == 0);
    top_ = tops_[static_cast<size_t>(t)];
    clampScroll();
    repaint();
}

juce::Point<int> Playlist::pointFor(float step, int t) const {
    const int height = heightOf(t);
    return {static_cast<int>(std::ceil(xFor(step))) + 1, yFor(t) + (height > tileHeight() ? kTitle + (height - kTitle) / 2 : height / 2)};
}
juce::Point<int> Playlist::rulerPoint(float step) const { return {juce::roundToInt(xFor(step)), areas().ruler.getCentreY()}; }
bool Playlist::locate(juce::Point<int> p, float& step, int& t) const {
    const auto a = areas();
    if (!a.grid.contains(p) && !a.heads.contains(p)) return false;
    step = a.grid.contains(p) ? project_.barStart(juce::jmax(0.0f, stepAt(static_cast<float>(p.x)))) : 0;
    t = trackAt(p.y);
    return true;
}

// ---------------- encaixe ----------------

float Playlist::gridSize(float step) const {
    const auto meter = project_.meterAt(step).meter;
    return snap::size(snap_, stepWidth_, meter.beatSteps(), meter.barSteps());
}
float Playlist::snap() const {
    const float size = gridSize(first_);
    return size > 0 ? size : 1;
}
float Playlist::snapped(float step, bool free, bool down) const {
    step = juce::jlimit(0.0f, kMaxSongSteps, step);
    if (free) return toTick(step);
    if (snap_ == snap::Events || snap_ == snap::Markers) { // uma ponta de outro bloco ou um marcador
        float best = -1;
        const auto offer = [&](float at) { if (best < 0 || std::abs(at - step) < std::abs(best - step)) best = at; };
        if (snap_ == snap::Markers) {
            for (const auto& m : project_.markers) offer(m.step);
        } else {
            for (size_t i = 0; i < clips().size(); ++i)
                if (std::find(drag_.moving.begin(), drag_.moving.end(), i) == drag_.moving.end()) offer(clips()[i].start), offer(project_.clipEnd(clips()[i]));
        }
        return best >= 0 ? best : std::round(step);
    }
    const float size = gridSize(step);
    if (size <= 0) return toTick(step);
    const auto section = project_.meterAt(static_cast<double>(step) + 0.001);
    const auto origin = static_cast<float>(section.start);
    return juce::jmin(static_cast<float>(section.end), origin + snap::place(step - origin, size, down ? snap::Cell : snap_));
}
float Playlist::snappedMove(float from, float to, bool free) const {
    if (free) return toTick(to - from);
    if (snap_ == snap::Events || snap_ == snap::Markers) return snapped(to, false) - from;
    const float size = gridSize(from);
    return size <= 0 ? toTick(to - from) : std::round((to - from) / size) * size;
}

// ---------------- o conteúdo escolhido ----------------

ClipSource Playlist::source() const {
    if (kind_ == ClipSource::Pattern) return {kind_, project_.currentPattern};
    if (kind_ == ClipSource::Automation) return project_.laneWithId(automation_) != nullptr ? ClipSource{kind_, automation_} : ClipSource{};
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (const auto& channel = project_.channels[static_cast<size_t>(c)]; channel.id == audio_ && channel.sample != nullptr) return {kind_, c};
    return {};
}
juce::String Playlist::sourceName() const {
    const auto now = source();
    return now.kind == ClipSource::Nothing ? i18n::tr("(nenhum)") : i18n::tr(arrange::nameOf(project_, now));
}
void Playlist::choose(const ClipSource& s) {
    if (!arrange::exists(project_, s)) return;
    const bool other = source() != s;
    kind_ = focus_ = s.kind;
    if (s.kind == ClipSource::Audio) audio_ = project_.channels[static_cast<size_t>(s.index)].id;
    if (s.kind == ClipSource::Automation) automation_ = s.index;
    if (s.kind == ClipSource::Pattern && s.index != project_.currentPattern && onPattern) onPattern(s.index);
    if (s.kind == ClipSource::Audio && other && prefs::flag("playlist.seletor.canais", true) && onChannel) onChannel(s.index);
    const bool follows = prefs::flag("playlist.seletor.segue", true);
    picker_.show(follows ? s.kind : picker_.kind(), source());
    if (follows) picker_.reveal(source());
    updateTools();
    if (onTitle) onTitle();
    repaint();
}
void Playlist::setFocus(int kind) {
    focus_ = juce::jlimit<int>(ClipSource::Pattern, ClipSource::Automation, kind);
    updateTools();
    repaint();
}
/** M: patterns, áudio, automação, na ordem dos ícones do canto. */
void Playlist::nextFocus() {
    setFocus(focus_ == ClipSource::Audio ? ClipSource::Automation : focus_ == ClipSource::Automation ? ClipSource::Pattern : ClipSource::Audio);
}
void Playlist::nextSource(int by) {
    const auto all = picker_.itemsOf(kind_);
    if (all.empty()) return;
    const auto found = std::find(all.begin(), all.end(), source());
    const auto count = static_cast<int>(all.size());
    const int now = found == all.end() ? (by > 0 ? -1 : 0) : static_cast<int>(found - all.begin());
    choose(all[static_cast<size_t>((now + by + count) % count)]);
}
void Playlist::nextArrangement(int by) {
    const int count = static_cast<int>(project_.arrangements.size()), to = (project_.currentArrangement + by + count) % count;
    if (to == project_.currentArrangement) return;
    project_.useArrangement(to);
    track_ = trackEnd_ = -1;
    changed();
    if (onTitle) onTitle();
}
void Playlist::selectPattern(int pattern) {
    choose({ClipSource::Pattern, pattern});
    selectSource({ClipSource::Pattern, pattern});
}
void Playlist::chooseChannel(int channel) {
    if (channel < 0 || channel >= static_cast<int>(project_.channels.size()) || project_.channels[static_cast<size_t>(channel)].sample == nullptr) return;
    choose({ClipSource::Audio, channel});
}

// ---------------- escolher ----------------

Playlist::Chosen Playlist::selected() const {
    Chosen out;
    for (size_t i = 0; i < clips().size(); ++i)
        if (clips()[i].chosen) out.push_back(i);
    return out;
}
void Playlist::select(const Chosen& which) {
    for (auto& c : clips()) c.chosen = false;
    for (const auto i : which)
        if (i < clips().size()) clips()[i].chosen = true;
    tellWindow();
    repaint();
}
bool Playlist::anyChosen() const {
    return std::any_of(clips().begin(), clips().end(), [](const Clip& c) { return c.chosen; });
}
Playlist::Chosen Playlist::targets() const { return anyChosen() ? selected() : arrange::all(project_); }

/** Só este trecho toca, em volta. Não entra no desfazer, como no resto do app a posição também não. */
void Playlist::setTime(float from, float to) {
    if (to < from) std::swap(from, to);
    project_.loopStart = juce::jmax(0.0f, from);
    project_.loopEnd = juce::jmin(kMaxSongSteps, to);
    project_.loopOn = project_.loopEnd > project_.loopStart + 0.001f;
    if (onChanged) onChanged();
    clampScroll();
    repaint();
}
void Playlist::selectTime(float from, float to) {
    setTime(from, to);
    select(timeChosen() ? arrange::within(project_, project_.loopStart, project_.loopEnd) : Chosen{});
}
/** Em volta dos blocos escolhidos ou, sem nenhum, tudo o que está à vista. */
void Playlist::selectTimeAround() {
    if (!anyChosen()) return setTime(snapped(first_, false), snapped(first_ + seen(), false));
    const auto [from, to] = arrange::extent(project_, selected());
    setTime(from, to);
}
void Playlist::moveTime(int by) {
    if (!timeChosen()) return selectTime(0, static_cast<float>(project_.barSteps()));
    const float size = project_.loopEnd - project_.loopStart, from = juce::jlimit(0.0f, kMaxSongSteps - size, project_.loopStart + static_cast<float>(by) * size);
    selectTime(from, from + size);
    if (from < first_ || from + size > first_ + seen()) showStep(from + size / 2);
}
void Playlist::selectAll() { select(arrange::all(project_)); }
void Playlist::deselect() {
    select({});
    if (project_.loopOn) setTime(0, 0);
}

// ---------------- mexer nos blocos ----------------

Clip Playlist::fresh(const ClipSource& s, float start, int t) const {
    auto c = arrange::fresh(project_, s, t, start);
    c.in.manual = c.out.manual = c.isAudio() && o_.manualFades;
    c.muted = project_.performing && live::inZone(project_, c); // espera ser disparado
    for (const auto& was : last_) {
        if (sourceOf(was) != s) continue;
        auto like = was;
        like.track = c.track;
        like.start = c.start;
        like.muted = c.muted;
        like.chosen = false;
        like.group = like.take = 0;
        if (like.isAudio()) { // o arquivo pode ter encurtado desde então
            const double all = secondsOf(*project_.channels[static_cast<size_t>(s.index)].sample);
            if (like.offset >= all) return c;
            like.duration = juce::jmin(like.duration, all - like.offset);
        }
        return like;
    }
    return c;
}
void Playlist::remember(const Clip& clip) {
    last_.erase(std::remove_if(last_.begin(), last_.end(), [&](const Clip& c) { return sourceOf(c) == sourceOf(clip) || !arrange::exists(project_, sourceOf(c)); }), last_.end());
    if (last_.size() >= 64) last_.erase(last_.begin());
    last_.push_back(clip);
}
ClipSource Playlist::sourceFor(int t) const {
    const auto& content = track(t).content;
    return arrange::exists(project_, content) ? content : source();
}

void Playlist::hear(const Chosen& which) {
    if (which.empty() || !host.hear) return;
    if (host.renderPlugins) host.renderPlugins();
    host.hear(renderClips(project_, which, arrange::extent(project_, which).first));
}
void Playlist::copyClips() { clipboard_ = arrange::copy(project_, targets()); }
void Playlist::cutClips() {
    copyClips();
    deleteClips();
}
void Playlist::pasteClips() {
    if (clipboard_.empty()) return;
    edit([&] { select(arrange::paste(project_, clipboard_, timeChosen() ? project_.barStart(project_.loopStart) : snapped(first_, false))); });
}
void Playlist::duplicateClips() {
    const auto which = targets();
    if (which.empty()) return;
    const auto [from, to] = arrange::extent(project_, which);
    const float interval = timeChosen() ? project_.loopEnd - project_.loopStart : to - from;
    edit([&] { select(arrange::duplicate(project_, which, interval)); });
}
void Playlist::deleteClips() {
    const auto which = targets();
    if (!which.empty()) edit([&] { arrange::erase(project_, which); });
}
void Playlist::shiftClips(int bySnap, int tracks) {
    const auto which = arrange::wholeGroups(project_, targets());
    if (which.empty()) return;
    const float size = gridSize(clips()[which.front()].start);
    edit([&] { arrange::move(project_, which, arrange::copy(project_, which), static_cast<float>(bySnap) * (size > 0 ? size : 1 / 24.0f), tracks); });
}
void Playlist::muteClips(bool mute) { onClips(selected(), [mute](Clip& c) { c.muted = mute; }); }
void Playlist::quantizeClips() {
    const auto which = targets();
    if (!which.empty()) edit([&] { arrange::quantize(project_, which, juce::jmax(0.0f, gridSize(0))); });
}
void Playlist::groupClips(bool together) {
    const auto which = selected();
    if (which.empty()) return;
    edit([&] { together ? arrange::group(project_, which) : arrange::ungroup(project_, which); });
}
void Playlist::uniqueClips(const Chosen& which) {
    if (which.empty()) return;
    if (!attempt([&](Project& p) { return arrange::makeUnique(p, which); }, true)) {
        if (onMessage) onMessage(i18n::tr(utf8("Não cabem mais cópias neste projeto.")));
        return;
    }
    remember(clips()[which.front()]);
    choose(sourceOf(clips()[which.front()]));
}
/** Cada bloco de áudio ganha um canal que só tem o pedaço que ele toca. */
void Playlist::uniqueSample(const Chosen& which) {
    Chosen audio;
    for (const auto i : which)
        if (clips()[i].isAudio()) audio.push_back(i);
    if (audio.empty() || project_.channels.size() + audio.size() > static_cast<size_t>(zest::kMaxChannels)) return;
    attempt([&](Project& p) {
        for (const auto i : audio) {
            const auto [from, size, source] = std::tuple(p.clips[i].offset, p.clips[i].duration, p.clips[i].channel);
            const int made = rack::cloneOne(p, source); // entra logo depois do canal, e os índices dos seguintes andam
            if (made < 0) return false;
            auto& channel = p.channels[static_cast<size_t>(made)];
            auto part = std::make_shared<zest::SampleData>(sample::between(*channel.sample, from, from + size));
            if (part->left.empty()) return false;
            channel.file = {};
            channel.prep = {};
            channel.original = nullptr;
            channel.sample = std::move(part);
            channel.sampleName = channel.name + ".wav";
            auto& c = p.clips[i];
            c.channel = made;
            c.offset = 0;
            c.duration = secondsOf(*channel.sample);
            for (auto& w : c.warp) w.from -= from, w.to -= from;
        }
        return true;
    }, true);
    choose(sourceOf(clips()[audio.front()]));
}
/** Patterns viram um pattern só; áudios, um áudio só. */
void Playlist::mergeClips(const Chosen& which, bool similar) {
    Chosen notes, audio;
    for (const auto i : which) (clips()[i].isPattern() ? notes : audio).push_back(i);
    audio.erase(std::remove_if(audio.begin(), audio.end(), [this](size_t i) { return !clips()[i].isAudio(); }), audio.end());
    if (notes.size() < 2) {
        if (!similar && !audio.empty()) consolidate(audio, false, false);
        return;
    }
    Chosen made;
    if (!attempt([&](Project& p) {
            made = arrange::merge(p, notes, similar, " " + i18n::tr("(juntados)"));
            return !made.empty();
        }, true)) {
        if (onMessage) onMessage(i18n::tr(utf8("Juntos, eles passariam do tamanho de um pattern.")));
        return;
    }
    select(made);
    choose(sourceOf(clips()[made.front()]));
}
void Playlist::mergeAutomation() {
    Chosen lanes;
    for (const auto i : selected())
        if (clips()[i].isAutomation()) lanes.push_back(i);
    if (lanes.size() < 2) return;
    ask::Box::Shape s;
    s.title = i18n::tr(utf8("Juntar clipes de automação")), s.message = i18n::tr(utf8("O que fazer com as ligações com os controles?")), s.stacked = true;
    s.buttons = {i18n::tr("Manter as do primeiro clipe"), i18n::tr("Juntar todas"), i18n::tr("Apagar todas")};
    ask::open(s, this, [safe = SafePointer<Playlist>(this), lanes](int way, ask::Box&) {
        if (safe == nullptr || way < 0) return;
        int made = -1;
        safe->attempt([&](Project& p) { return (made = arrange::mergeAutomation(p, lanes, static_cast<arrange::Links>(way))) >= 0; }, true);
        if (made < 0) return;
        safe->select({static_cast<size_t>(made)});
        safe->choose(sourceOf(safe->clips()[static_cast<size_t>(made)]));
    });
}
void Playlist::consolidate(const Chosen& which, bool fromSongStart, bool keep) {
    if (which.empty()) return;
    if (host.renderPlugins) host.renderPlugins();
    const auto [from, to] = arrange::extent(project_, which);
    const float start = fromSongStart ? 0 : from;
    const auto sound = renderClips(project_, which, start);
    if (sound == nullptr) {
        if (onMessage) onMessage(i18n::tr(utf8("Nada para juntar: estes clipes não fazem som.")));
        return;
    }
    const auto& first = clips()[which.front()];
    const auto name = i18n::tr(arrange::nameOf(project_, sourceOf(first))) + " " + i18n::tr("(consolidado)");
    const int t = first.track;
    const bool done = attempt([&](Project& p) {
        const auto colour = arrange::colourOf(p, sourceOf(p.clips[which.front()]));
        if (arrange::addAudio(p, sound, name, t, start) < 0) return false;
        const auto made = p.clips.back();
        p.channels.back().colour = colour;
        p.channels.back().clip = true;
        if (keep) {
            for (const auto i : which) p.clips[i].muted = true;
        } else {
            arrange::erase(p, which);
            p.clips.back() = made;
        }
        for (auto& c : p.clips) c.chosen = false;
        p.clips.back().chosen = true;
        return true;
    }, true);
    if (!done) {
        if (onMessage) onMessage(i18n::tr(utf8("Não há canal livre para o áudio novo.")));
        return;
    }
    choose(sourceOf(clips().back()));
    if (onSeek) onSeek(start);
}
/** Cada pista escolhida vira um áudio nela mesma; os blocos de antes ficam mudos. */
void Playlist::consolidateTracks(bool fromSongStart) {
    for (const int t : chosenTracks()) {
        Chosen which;
        for (size_t i = 0; i < clips().size(); ++i)
            if (clips()[i].track == t && !clips()[i].muted && !clips()[i].isAutomation()) which.push_back(i);
        consolidate(which, fromSongStart, true);
    }
}
void Playlist::pitchClips(int semitones) {
    Chosen audio;
    for (const auto i : selected())
        if (clips()[i].isAudio()) audio.push_back(i);
    onClips(audio, [semitones](Clip& c) { c.pitch = juce::jlimit(-48.0f, 48.0f, c.pitch + static_cast<float>(semitones)); });
}
void Playlist::reverseClips() {
    Chosen audio;
    for (const auto i : selected())
        if (clips()[i].isAudio()) audio.push_back(i);
    onClips(audio, [](Clip& c) { c.reverse = !c.reverse; });
}
void Playlist::space(bool open, bool cut) {
    if (!timeChosen()) return;
    edit([&] {
        select(open ? arrange::insertSpace(project_, project_.loopStart, project_.loopEnd, cut) : arrange::deleteSpace(project_, project_.loopStart, project_.loopEnd));
    });
}
void Playlist::trim() {
    if (!timeChosen()) return;
    edit([&] {
        arrange::trim(project_, project_.loopStart, project_.loopEnd);
        project_.loopOn = false;
    });
    first_ = 0;
}
void Playlist::chopClips(const Chosen& which, size_t how) {
    if (which.empty()) return;
    juce::Random dice;
    Chosen made;
    if (attempt([&](Project& p) { return !(made = arrange::chop(p, which, how, dice)).empty(); })) select(made);
}
/** Os dois áudios se emendam onde se encontram: o de antes some enquanto o de depois aparece. */
void Playlist::crossfade(int clip, int other) {
    if (clip < 0 || other < 0) return;
    const bool first = clips()[static_cast<size_t>(clip)].start <= clips()[static_cast<size_t>(other)].start;
    const auto a = static_cast<size_t>(first ? clip : other), b = static_cast<size_t>(first ? other : clip);
    const float from = clips()[b].start, to = project_.clipEnd(clips()[a]);
    if (to <= from + kNear) return;
    const double seconds = project_.secondsAt(to, Mode::Song) - project_.secondsAt(from, Mode::Song);
    edit([&] {
        for (auto* fade : {&clips()[a].out, &clips()[b].in}) {
            fade->seconds = seconds;
            fade->manual = true;
        }
    });
}

// ---------------- pistas ----------------

std::vector<int> Playlist::chosenTracks() const {
    std::vector<int> out;
    if (track_ < 0) return out;
    for (int t = juce::jmin(track_, trackEnd_); t <= juce::jmax(track_, trackEnd_); ++t) out.push_back(t);
    return out;
}
void Playlist::chooseTrack(int t, bool extend) {
    trackEnd_ = juce::jlimit(0, kTracks - 1, t);
    if (!extend || track_ < 0) track_ = trackEnd_;
    showTrack(trackEnd_);
}
/** Muda as pistas escolhidas, num passo só do desfazer; o nome e a cor vão para o canal ou o insert ligado a elas. */
void Playlist::editTracks(const std::function<void(int)>& how) {
    checkpoint();
    for (const int t : chosenTracks()) {
        how(t);
        if (track(t).mode != TrackInfo::Free) arrange::spread(project_, t);
    }
    changed(true);
}
/** Uma pista presa a um conteúdo e sem nome mostra o nome dele. */
juce::String Playlist::titleOf(int t) const {
    const auto& info = track(t);
    return i18n::tr(info.name.isEmpty() && arrange::exists(project_, info.content) ? arrange::nameOf(project_, info.content) : project_.trackName(t));
}
void Playlist::toggleMute(int t, bool group) {
    const auto [first, last] = group ? arrange::family(project_, t) : std::pair{t, t};
    edit([&, first = first, last = last] {
        const bool mute = !project_.trackMuted(t);
        for (int i = first; i <= last; ++i) project_.mutedTracks[static_cast<size_t>(i)] = mute;
    });
}
/** Só esta toca (ou, com `group`, o grupo dela inteiro). */
void Playlist::toggleSolo(int t, bool group) {
    edit([&] { arrange::solo(project_, t, group); });
}
void Playlist::foldAll(bool fold) {
    edit([&] {
        for (int t = 0; t + 1 < kTracks; ++t)
            if (!track(t).grouped && track(t + 1).grouped) track(t).collapsed = fold;
    });
}
void Playlist::moveTracks(int by) {
    if (track_ < 0) return;
    checkpoint();
    track_ = trackEnd_ = arrange::moveTrack(project_, track_, by);
    changed();
    showTrack(track_);
}
void Playlist::nameTrack(int t) {
    if (host.names == nullptr) return;
    auto* parent = host.names->getParentComponent();
    const auto spot = parent == nullptr ? juce::Point<int>() : parent->getLocalPoint(this, juce::Point<int>(areas().heads.getX(), yFor(t)));
    host.names->ask(spot, {i18n::tr(track(t).name), i18n::tr("Nome de #").replace("#", i18n::tr("Track " + juce::String(t + 1))), juce::Colour(track(t).colour), track(t).icon, ready::Set::Track},
                     [safe = SafePointer<Playlist>(this), t](const juce::String& name, juce::Colour colour, const juce::String& icon) {
                         if (safe == nullptr) return;
                         safe->checkpoint();
                         auto& info = safe->track(t);
                         info.name = name == i18n::tr("Track " + juce::String(t + 1)) ? juce::String() : name.substring(0, 64);
                         info.colour = colour.isTransparent() ? 0 : colour.getARGB();
                         info.icon = icon;
                         if (info.mode != TrackInfo::Free) arrange::spread(safe->project_, t);
                         safe->changed(true);
                     });
}
void Playlist::setTrackSource(int t, const ClipSource& s) {
    edit([&] { track(t).content = s; });
}
/** O nome e a cor do primeiro bloco da pista. */
void Playlist::autoName(int t) {
    const Clip* first = nullptr;
    for (const auto& c : clips())
        if (c.track == t && (first == nullptr || (c.isPattern() != first->isPattern() ? c.isPattern() : c.start < first->start))) first = &c;
    if (first == nullptr) return;
    const auto s = sourceOf(*first);
    track(t).name = arrange::nameOf(project_, s);
    track(t).colour = arrange::colourOf(project_, s);
}
/** O contrário: os conteúdos dela ganham o nome e a cor da pista. */
void Playlist::nameClipsAsTrack(int t) {
    std::vector<ClipSource> done;
    const auto name = project_.trackName(t);
    for (const auto& c : clips()) {
        const auto s = sourceOf(c);
        if (c.track != t || std::find(done.begin(), done.end(), s) != done.end()) continue;
        done.push_back(s);
        arrange::setSource(project_, s, done.size() == 1 ? name : name + " #" + juce::String(done.size()), track(t).colour);
    }
}
void Playlist::lockTracks(bool lock) {
    edit([&] {
        for (int t = 0; t < kTracks; ++t) track(t).content = lock ? arrange::commonContent(project_, t) : ClipSource{};
    });
}
void Playlist::resetEmptyTracks() {
    edit([&] {
        std::array<bool, kTracks> busy{};
        for (const auto& c : clips()) busy[static_cast<size_t>(c.track)] = true;
        for (size_t t = 0; t < kTracks; ++t)
            if (!busy[t] && !project_.tracks[t].grouped && (t + 1 >= kTracks || !project_.tracks[t + 1].grouped)) project_.tracks[t] = {}, project_.mutedTracks[t] = false;
    });
}
void Playlist::pickTracks(int from, int to) {
    track_ = juce::jlimit(0, kTracks - 1, from);
    trackEnd_ = juce::jlimit(track_, kTracks - 1, to);
    showTrack(track_);
}
/** A primeira pista vazia passa a ser de áudio, num insert do mixer que ninguém usa. */
void Playlist::addAudioTrack() {
    const int t = arrange::emptyTrack(project_);
    if (!attempt([t](Project& p) { return arrange::linkAudio(p, t, 0); }, true)) {
        if (onMessage) onMessage(i18n::tr(utf8("Todos os canais do mixer estão em uso.")));
        return;
    }
    track_ = trackEnd_ = t;
    showTrack(t);
}

// ---------------- marcadores ----------------

void Playlist::putMarker(const Marker& marker) { arrange::put(markers(), marker); }
/** Onde um marcador novo entra: no começo do tempo escolhido ou onde a música está. */
float Playlist::markerPlace() const { return timeChosen() ? project_.loopStart : playhead_ >= 0 ? std::floor(playhead_) : start_; }
/** Onde a caixa de nome abre: embaixo da régua, naquele passo. */
juce::Point<int> Playlist::nameSpot(float step) const {
    const auto a = areas();
    const int x = juce::jlimit(gridX_, juce::jmax(gridX_, a.ruler.getRight() - 40), juce::roundToInt(xFor(step)));
    auto* parent = host.names != nullptr ? host.names->getParentComponent() : nullptr;
    return parent == nullptr ? juce::Point<int>() : parent->getLocalPoint(this, juce::Point<int>(x, a.ruler.getBottom() + 2));
}
/** `usual`, ou com o primeiro número livre: "Auto", "Auto #2", "Auto #3"… */
juce::String Playlist::freeName(const juce::String& usual, bool alone) const {
    const auto taken = [this](const juce::String& name) {
        return std::any_of(project_.markers.begin(), project_.markers.end(), [&](const Marker& m) { return m.name == name; });
    };
    if (alone && !taken(usual)) return usual;
    for (int i = alone ? 2 : 1;; ++i)
        if (const auto name = usual + " #" + juce::String(i); !taken(name)) return name;
}
void Playlist::addMarkerAt(float step) {
    if (host.names == nullptr) return;
    host.names->open(nameSpot(step), freeName(i18n::tr("Marcador"), false), i18n::tr("Nome do marcador"), std::nullopt, [safe = SafePointer<Playlist>(this), step](const juce::String& name, juce::Colour) {
        if (safe != nullptr) safe->edit([&] { safe->putMarker({step, name}); });
    });
}
void Playlist::autoMarker() {
    edit([&] { putMarker({markerPlace(), freeName("Auto", true)}); });
}
void Playlist::addTwo() { addMarkers(0); }
/** Dentro do tempo escolhido: um em cada ponta ou, com `bars`, um a cada tantos compassos. O nome escrito é a base do de todos. */
void Playlist::addMarkers(int bars) {
    if (host.names == nullptr || (bars == 0 && !timeChosen())) return;
    const float first = timeChosen() ? project_.loopStart : 0.0f, last = timeChosen() ? project_.loopEnd : project_.songLength(); // sem tempo escolhido, a música toda
    host.names->open(nameSpot(first), {}, i18n::tr("Nome de base dos marcadores"), std::nullopt, [safe = SafePointer<Playlist>(this), bars, from = first, to = last](const juce::String& typed, juce::Colour) {
        if (safe == nullptr) return;
        const auto base = typed.isEmpty() ? i18n::tr("Marcador") : typed;
        safe->edit([&] {
            if (bars == 0) {
                safe->putMarker({from, base + " - " + i18n::tr(utf8("começo"))});
                safe->putMarker({to, base + " - " + i18n::tr("fim")});
                return;
            }
            const auto size = static_cast<float>(bars * safe->project_.meterAt(from).meter.barSteps());
            int number = 0;
            for (float at = from; at < to - kNear; at += size) { // onde já há um, só o número anda
                const auto name = base + " #" + juce::String(++number);
                const auto& list = safe->markers();
                if (std::none_of(list.begin(), list.end(), [at](const Marker& m) { return near(m.step, at); })) safe->putMarker({at, name});
            }
        });
    });
}
/** No próximo compasso, um que pula para o marcador seguinte. */
void Playlist::addJump() {
    const float now = markerPlace(), bar = project_.barStart(now), size = static_cast<float>(project_.meterAt(now).meter.barSteps());
    edit([&] { putMarker({juce::jmin(kMaxSongSteps - 1, bar + size), i18n::tr("Pular"), Marker::MarkerSkip}); });
}
void Playlist::addKey(int root, int highlight) {
    edit([&] { putMarker({markerPlace(), {}, Marker::Key, root, highlight}); });
}
void Playlist::placeLoopAt(float step) {
    edit([&] {
        auto& list = markers();
        list.erase(std::remove_if(list.begin(), list.end(), [](const Marker& m) { return m.kind == Marker::Loop; }), list.end()); // só há um
        putMarker({step, {}, Marker::Loop});
    });
}
void Playlist::addSignatureAt(float step, float to, int index) {
    if (host.dialogs == nullptr) return;
    host.dialogs->show(makeSignatureWindow(project_.meterAt(step).meter, [safe = SafePointer<Playlist>(this), step, to, index](zest::Meter meter) {
        if (safe == nullptr) return;
        safe->edit([&] {
            auto& list = safe->markers();
            if (index >= 0 && index < static_cast<int>(list.size()) && near(list[static_cast<size_t>(index)].step, step)) list.erase(list.begin() + index);
            arrange::setMeter(safe->project_, step, to, meter);
        });
    }));
}
void Playlist::nameMarker(int index) {
    if (host.names == nullptr || index < 0 || index >= static_cast<int>(markers().size())) return;
    const auto& m = markers()[static_cast<size_t>(index)];
    host.names->open(nameSpot(m.step), markerText(m), i18n::tr("Nome do marcador"), std::nullopt, [safe = SafePointer<Playlist>(this), index, step = m.step](const juce::String& name, juce::Colour) {
        if (safe == nullptr || index >= static_cast<int>(safe->markers().size()) || !near(safe->markers()[static_cast<size_t>(index)].step, step)) return;
        safe->edit([&] { safe->markers()[static_cast<size_t>(index)].name = name; });
    });
}
/** Os do tempo escolhido ou, sem nenhum, todos. */
void Playlist::removeMarkers() {
    edit([&] {
        auto& list = markers();
        list.erase(std::remove_if(list.begin(), list.end(), [this](const Marker& m) { return !timeChosen() || (m.step > project_.loopStart - kNear && m.step < project_.loopEnd - kNear); }), list.end());
    });
}
void Playlist::moveSection(int index, int by) {
    if (index >= 0 && !attempt([&](Project& p) { return arrange::moveSection(p, static_cast<size_t>(index), by); }) && onMessage) onMessage(i18n::tr(utf8("Não há outro trecho desse lado.")));
}
juce::String Playlist::markerText(const Marker& m) const {
    if (m.name.isNotEmpty()) return m.name;
    switch (m.kind) {
        case Marker::Key: return keymenu::text(m.a, m.b);
        case Marker::Signature: return juce::String(m.a) + "/" + juce::String(m.b);
        case Marker::Start: return i18n::tr(utf8("Início"));
        case Marker::StartRecording: return i18n::tr(utf8("Começar a gravar"));
        case Marker::StopRecording: return i18n::tr("Parar de gravar");
        default: return {};
    }
}
/** O BPM a partir de um passo; `index`: a mudança que já está lá, ou -1. */
void Playlist::askTempo(float step, int index) {
    const float now = index >= 0 ? project_.tempoChanges[static_cast<size_t>(index)].bpm : zest::tempoAt(project_.tempo, project_.tempoChanges, step);
    ask::number(i18n::tr("Tempo a partir do compasso ") + juce::String(project_.barNumber(step)), "BPM:", now, zest::kMinTempo, zest::kMaxTempo, 3, [safe = SafePointer<Playlist>(this), step, index](double bpm) {
        if (safe == nullptr) return;
        safe->edit([&] {
            auto& list = safe->project_.tempoChanges;
            const bool ramp = index >= 0 && index < static_cast<int>(list.size()) && list[static_cast<size_t>(index)].ramp;
            list.push_back({step, static_cast<float>(bpm), ramp});
            zest::cleanTempo(list); // substitui a que já houvesse no mesmo ponto
        });
    });
}
void Playlist::jumpToMarker(int direction) {
    const float now = playhead_ >= 0 ? playhead_ : start_;
    const Marker* target = nullptr;
    for (const auto& m : project_.markers) {
        // voltando, uma folga: senão, tocando, nunca sairia do marcador atual
        if (direction > 0 ? m.step > now + 0.5f : m.step < now - (playing_ ? 4.0f : 0.01f)) {
            if (target == nullptr || direction < 0) target = &m;
        }
    }
    if (target != nullptr) seekTo(target->step);
    if (onMessage)
        onMessage(target != nullptr ? markerText(*target)
                                    : i18n::tr(project_.markers.empty() ? utf8("Sem marcadores. Clique com o botão direito embaixo da régua da Playlist para criar um.") : utf8("Não há mais marcadores nessa direção.")));
}
void Playlist::seekTo(float step) {
    start_ = step;
    if (playing_ && playhead_ >= 0 && o_.jumps > 0 && host.jump) {
        const auto section = project_.meterAt(static_cast<double>(playhead_) + 0.001);
        static constexpr int kBars[] = {0, 0, 1, 2, 4, 8};
        const double size = o_.jumps == 1 ? section.meter.beatSteps() : section.meter.barSteps() * kBars[o_.jumps];
        const double line = section.start + (std::floor((static_cast<double>(playhead_) - section.start) / size + 0.001) + 1) * size;
        host.jump(static_cast<float>(juce::jmin(line, section.end)), step);
        return;
    }
    if (onSeek) onSeek(step);
}

// ---------------- modo performance ----------------

void Playlist::performingChanged() {
    launched_.clear();
    drag_ = {};
    shownLive_.clear();
    updateTools();
    if (onTitle) onTitle();
    refresh();
}

/** Redesenha só as pistas em que algo mudou. */
void Playlist::followLaunches() {
    if (!performing()) return;
    const auto seenTracks = tracksSeen(areas());
    std::vector<std::pair<int, int>> now;
    for (int t = seenTracks.getStart(); t < seenTracks.getEnd(); ++t) {
        const int clip = host.player->heard(t);
        const bool here = clip >= 0 && clip < static_cast<int>(clips().size());
        now.push_back({clip, here ? juce::roundToInt(host.player->progress(t) * juce::jmax(60.0f, static_cast<float>(areaOf(clips()[static_cast<size_t>(clip)]).getWidth()))) : 0});
    }
    if (now == shownLive_) return;
    if (now.size() == shownLive_.size())
        for (size_t i = 0; i < now.size(); ++i) {
            if (now[i] == shownLive_[i]) continue;
            const int t = seenTracks.getStart() + static_cast<int>(i);
            repaint(0, yFor(t) - 3, getWidth(), heightOf(t) + 6);
        }
    else repaint();
    shownLive_ = std::move(now);
}

void Playlist::showZone() {
    const float end = project_.songStart();
    if (end > 0) showRange(0, end, 1.0f);
}

void Playlist::switchPerforming() {
    if (performing() && onStop) onStop();
    edit([this] { project_.performing = !project_.performing; });
    if (project_.performing && project_.songStart() <= 0 && onMessage)
        onMessage(i18n::tr(utf8("Ponha um marcador de começo: os clipes antes dele são os que você dispara. \"Preparar para o modo performance\" faz isso.")));
}
