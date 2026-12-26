// Playlist: desenho. Tudo cai em pixels inteiros, para as linhas ficarem finas e nítidas.
#include "ClipArt.hpp"
#include "Controls.hpp"
#include "Icons.hpp"
#include "PianoRoll.hpp"
#include "Playlist.hpp"
#include "Prefs.hpp"

using theme::utf8;

namespace {
using juce::Colour;
using timeline::kEdge;
using timeline::plus;

const Colour kGap(0xff1b272e), kGutter(0xff333f46), kPicked(0xffa8e44a), kInkOn(0xffd3d9dd), kInkOff(0xff787f82), kTrackGrey(0xff485156);

juce::Rectangle<float> around(juce::Point<float> p, float size) { return juce::Rectangle<float>(size, size).withCentre(p); }
} // namespace

/** As cores de um bloco. */
struct Playlist::Ink {
    clipart::Shade shade;
    Colour text, icon, content;
    bool chosen = false, muted = false, joined = false, grouped = false, faded = false;
};

/** A grade à vista, pronta para ser pintada quantas vezes for preciso: atrás de tudo e, com outra cor, dentro dos blocos. */
struct Playlist::Canvas {
    struct Stretch {
        int from, to;
        Colour colour;
    };
    struct Line {
        int x, shade;
    };
    juce::Rectangle<int> area;
    std::vector<Stretch> stretches;
    std::vector<Line> lines;

    /** A própria grade, mais clara ou mais escura. */
    void shade(juce::Graphics& g, juce::Rectangle<int> r, int by) const {
        paint(g, r, [by](Colour c) { return plus(c, by); });
    }
    template <typename Map> void paint(juce::Graphics& g, juce::Rectangle<int> r, Map&& map) const {
        r = r.getIntersection(area).getIntersection(g.getClipBounds());
        if (r.isEmpty()) return;
        auto line = std::lower_bound(lines.begin(), lines.end(), r.getX(), [](const Line& l, int x) { return l.x < x; });
        for (const auto& s : stretches) {
            const int from = juce::jmax(r.getX(), s.from), to = juce::jmin(r.getRight(), s.to);
            if (from >= to) continue;
            g.setColour(map(s.colour));
            g.fillRect(from, r.getY(), to - from, r.getHeight());
            for (; line != lines.end() && line->x < to; ++line) {
                if (line->x < from) continue;
                g.setColour(map(plus(s.colour, line->shade)));
                g.fillRect(line->x, r.getY(), 1, r.getHeight());
            }
        }
    }
};

const clipart::Notes& Playlist::notesOf(int pattern) const {
    const auto found = notes_.find(pattern);
    return found != notes_.end() ? found->second : notes_.emplace(pattern, clipart::notesOf(project_, pattern)).first->second;
}

// ---------------- onde fica cada parte ----------------

juce::Rectangle<int> Playlist::areaOf(const Clip& c) const {
    const int x = juce::roundToInt(xFor(c.start)), right = juce::jmax(x + 3, juce::roundToInt(xFor(project_.clipEnd(c))));
    return {x, yFor(c.track), right - x, heightOf(c.track)};
}
juce::Rectangle<int> Playlist::bodyOf(const Clip& c) const {
    const auto r = areaOf(c);
    return r.getHeight() <= tileHeight() ? juce::Rectangle<int>() : r.withTrimmedTop(kTitle).withTrimmedBottom(2);
}
bool Playlist::above(const Clip& a, const Clip& b) const { return a.chosen != b.chosen ? b.chosen : arrange::inFront(a, b, focus_); }

juce::Rectangle<int> Playlist::lampOf(int t) const {
    const auto a = areas();
    const int h = heightOf(t);
    if (h < 14) return {};
    return juce::Rectangle<int>(15, 15).withCentre({a.heads.getX() + 89, h <= kLow ? yFor(t) + h / 2 - 1 : yFor(t) + h - 10});
}
juce::Rectangle<int> Playlist::foldOf(int t) const {
    if (track(t).grouped || t + 1 >= kTracks || !track(t + 1).grouped || heightOf(t) < 14) return {};
    return juce::Rectangle<int>(15, 13).withCentre({areas().heads.getX() + 73, lampOf(t).getCentreY()});
}
juce::Rectangle<int> Playlist::inputOf(int t, int which) const {
    if (track(t).mode != TrackInfo::Audio || !o_.audioControls || heightOf(t) < 40) return {};
    return {areas().heads.getX() + (track(t).grouped ? 10 : 4) + which * 20, yFor(t) + 17, 20, 14};
}

AutomationLane* Playlist::laneOf(const Clip& c) { return c.isAutomation() ? project_.laneWithId(c.automation) : nullptr; }
const AutomationLane* Playlist::laneOf(const Clip& c) const { return c.isAutomation() ? project_.laneWithId(c.automation) : nullptr; }
juce::Range<float> Playlist::rangeOf(const AutomationLane& lane) const {
    float low = 0, high = 1;
    project_.rangeOf(lane, low, high);
    return {juce::jmin(low, high), juce::jmax(low, high)};
}
juce::Point<float> Playlist::pointOf(const Clip& c, const AutomationLane& lane, size_t index, bool between) const {
    const auto body = bodyOf(c).toFloat();
    const auto& p = lane.points[index];
    float step = p.step, value = p.value;
    if (between && index + 1 < lane.points.size()) {
        step = (p.step + lane.points[index + 1].step) / 2;
        value = zest::valueAt(lane.points, step);
    }
    const auto range = rangeOf(lane);
    const float part = range.isEmpty() ? 0.5f : juce::jlimit(0.0f, 1.0f, (value - range.getStart()) / range.getLength());
    return {xFor(c.start + step - c.skip), body.getY() + 1 + (1 - part) * (body.getHeight() - 2)};
}
std::optional<juce::Point<float>> Playlist::handleOf(size_t index, Part part) const {
    const auto& c = clips()[index];
    const auto body = bodyOf(c).toFloat();
    if (!c.isAudio() || body.isEmpty() || index >= edges_.size()) return std::nullopt;
    const float left = xFor(c.start), right = xFor(project_.clipEnd(c));
    if (part == Part::Gain) { // no meio do que está à vista
        const auto grid = areas().grid.toFloat();
        return juce::Point<float>((juce::jmax(left, juce::jmin(right, grid.getX())) + juce::jmin(right, juce::jmax(left, grid.getRight()))) / 2, body.getBottom());
    }
    const bool out = part == Part::FadeOut || part == Part::TensionOut, tension = part == Part::TensionIn || part == Part::TensionOut;
    const auto& shape = out ? c.out : c.in;
    const double begin = project_.secondsAt(c.start, Mode::Song), length = project_.clipSeconds(c), seconds = juce::jmin(length, out ? edges_[index].out : edges_[index].in);
    const auto xAt = [&](double passed) { return xFor(static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, begin + passed))); };
    if (!tension) return juce::Point<float>(xAt(out ? length - seconds : seconds), body.getY());
    const float x = xAt(out ? length - seconds / 2 : seconds / 2);
    if (seconds <= 0 || std::abs(x - (out ? right : left)) < 8) return std::nullopt; // sem espaço para ela
    const float level = zest::Fade{seconds, shape.curve, shape.tension, false}.level(seconds / 2);
    return juce::Point<float>(x, body.getBottom() - level * body.getHeight());
}

// ---------------- a tela ----------------

void Playlist::paint(juce::Graphics& g) {
    measure();
    g.fillAll(theme::ground(*this));
    const auto a = areas();
    paintGrid(g, a);
    paintHeads(g, a);
    paintRuler(g, a);
    paintMap(g, a);
    paintCorner(g, a);
    paintScroll(g, a);
    paintBorders(g, a);
    paintPlayhead(g, a);
    paintGesture(g, a);
}

/** Os riscos escuros entre as partes. */
void Playlist::paintBorders(juce::Graphics& g, const Areas& a) {
    g.setColour(kEdge);
    const int left = a.heads.getX() - 1, bottom = a.grid.getBottom(), end = a.grid.getRight();
    g.fillRect(left, a.heads.getY() - 5, 1, bottom - a.heads.getY() + 5);
    g.fillRect(left, a.heads.getY() - 1, a.grid.getX() - left, 1);
    g.fillRect(a.grid.getX() - 1, 0, 1, a.heads.getY());
    g.setColour(kGap);
    g.fillRect(a.heads.getRight(), a.heads.getY(), 1, a.heads.getHeight());
    g.fillRect(a.grid.getX() - 1, a.heads.getY(), 1, bottom - a.heads.getY());
    g.setColour(kEdge);
    g.fillRect(left, bottom, end + 21 - left, 1);
    g.fillRect(end, 0, 1, bottom);
    g.fillRect(end + 20, 0, 1, bottom + 1);
}

// ---------------- o canto ----------------

/** A aba do "+", para pistas novas, e os três focos com o que cada um tem de seu. */
void Playlist::paintCorner(juce::Graphics& g, const Areas& a) {
    const auto whole = a.add.getUnion(a.box);
    if (!g.clipRegionIntersects(whole)) return;
    const float left = static_cast<float>(a.add.getX()), right = static_cast<float>(a.add.getRight()), bottom = static_cast<float>(a.add.getBottom());
    const float slant = 1.75f + 0.309f * (bottom - 17.2f);
    const auto shape = [&](float in) {
        juce::Path p;
        p.startNewSubPath(left + in, bottom - in);
        p.lineTo(left + in, bottom - 2);
        p.quadraticTo(left + in, bottom - 4.9f, left + 1.75f + in, bottom - 10);
        p.lineTo(left + slant + in, 7.2f + in);
        p.quadraticTo(left + slant + 1.9f + in, 1 + in, left + slant + 7 + in, 1 + in);
        p.lineTo(right - in, 1 + in);
        p.lineTo(right - in, bottom - in);
        p.closeSubPath();
        return p;
    };
    {
        juce::Graphics::ScopedSaveState state(g); // sem invadir o primeiro cabeçalho
        g.reduceClipRegion(whole.expanded(1, 0).withTop(0).withBottom(a.add.getBottom()));
        g.setColour(kEdge);
        g.strokePath(shape(-0.6f), juce::PathStrokeType(1.4f));
    }
    g.setColour(timeline::kRim);
    g.fillPath(shape(0));
    g.setColour(timeline::kFace);
    g.fillPath(shape(1));
    const juce::Point<float> plus(left + 16.5f, bottom - 11);
    const bool lit = zone_ == 1 || menuOpen_; // com o mouse em cima ou com o menu dele aberto
    if (lit) {
        g.setColour(juce::Colour(0xffffbc40));
        g.drawRoundedRectangle(left + 9.5f, bottom - 18.5f, 18, 15, 3, 1);
    }
    g.setColour(lit ? juce::Colour(0xffffbc40) : kInkOn);
    g.fillRect(juce::Rectangle<float>(8, 2).withCentre(plus));
    g.fillRect(juce::Rectangle<float>(2, 8).withCentre(plus));
    g.setColour(kEdge);
    g.fillRect(a.add.getRight(), 1, 1, a.add.getHeight());
    g.fillRect(a.add.getRight(), 0, a.box.getWidth() + 1, 1);
    timeline::drawSmall(g, a.box, false);
    if (performing()) { // só o botão da fila: uma folha com um "+" na frente de outra
        const auto r = queueButton(a).toFloat().withSizeKeepingCentre(17, 17);
        const auto ink = queueing_ ? theme::green : zone_ == 8 ? juce::Colours::white : juce::Colour(0xffd3d9dd);
        juce::Path behind;
        behind.startNewSubPath(r.getX() + 0.5f, r.getY() + 4);
        behind.lineTo(r.getX() + 0.5f, r.getBottom() - 2.5f);
        behind.quadraticTo(r.getX() + 0.5f, r.getBottom() - 0.5f, r.getX() + 2.5f, r.getBottom() - 0.5f);
        behind.lineTo(r.getRight() - 4, r.getBottom() - 0.5f);
        g.setColour(ink);
        g.strokePath(behind, juce::PathStrokeType(1));
        const auto front = r.withTrimmedLeft(3).withTrimmedBottom(3);
        g.fillRoundedRectangle(front, 1.5f);
        g.setColour(timeline::kFace);
        g.fillRect(juce::Rectangle<float>(8, 2).withCentre(front.getCentre()));
        g.fillRect(juce::Rectangle<float>(2, 8).withCentre(front.getCentre()));
        return;
    }

    const auto icon = [&](const char* name, int x, float y, bool on, float size, int zone) {
        theme::drawIcon(g, name, around({static_cast<float>(a.box.getX() + x), y}, 24), on ? kInkOn : zone_ == zone ? kInkOff.brighter(0.25f) : kInkOff, size);
    };
    icon("focusaudio", 15, 10, focus_ == ClipSource::Audio, 24, 2);
    icon("focusautomation", 42, 10, focus_ == ClipSource::Automation, 24, 3);
    icon("focuspatterns", 66, 10, focus_ == ClipSource::Pattern, 24, 4);
    const float low = bottom - 9;
    if (focus_ == ClipSource::Audio) {
        icon("fades", 15, low, o_.fades, 24, 5);
        icon("zerocross", 41, low, o_.quiet, 24, 6);
        icon("stretch", 66, low, o_.stretch, 24, 7);
    } else if (focus_ == ClipSource::Automation) { // ligada, um ponto no anel; desligada, a caixa vazia
        const auto box = [&](int x, bool on, int zone) {
            const auto c = juce::Point<float>(static_cast<float>(a.box.getX() + x), low) + juce::Point<float>(0.5f, 0.5f);
            const auto ink = zone_ == zone ? juce::Colours::white : kInkOn;
            if (on) {
                g.setColour(ink.withAlpha(0.18f));
                g.drawEllipse(around(c, 8), 1);
                g.setColour(ink);
                g.fillEllipse(around(c, 3));
            } else {
                g.setColour(ink.withMultipliedAlpha(0.75f));
                g.drawRoundedRectangle(around(c, 10), 3, 1);
            }
        };
        box(32, o_.stepping, 5);
        box(69, o_.sliding, 6);
    } else { // de onde vem a cor das notas nos blocos
        const char* const names[] = {"NOTA", "CANAL", "PAT"};
        g.setFont(theme::narrow(10.5f));
        for (int i = 0; i < 3; ++i) {
            g.setColour(o_.noteInk == i ? kInkOn : zone_ == 5 + i ? kInkOff.brighter(0.25f) : kInkOff);
            theme::drawText(g, i18n::tr(names[i]), juce::Rectangle<float>(26, 12).withCentre({static_cast<float>(a.box.getX() + 14 + i * 26), low}), juce::Justification::centred, false);
        }
    }
}

// ---------------- miniatura ----------------

float Playlist::mapX(const Areas& a, float step) const { return static_cast<float>(a.map.getX()) + 2 + step / juce::jmax(1.0f, total()) * static_cast<float>(a.map.getWidth() - 3); }
juce::Range<float> Playlist::mapView(const Areas& a) const { return {mapX(a, first_) - 1, juce::jmin(static_cast<float>(a.map.getRight()), mapX(a, first_ + seen()))}; }

void Playlist::paintMap(juce::Graphics& g, const Areas& a) {
    const auto whole = a.left.getUnion(a.size).withTop(0).withBottom(a.map.getBottom());
    if (!g.clipRegionIntersects(whole)) return;
    const auto hot = [this](juce::Rectangle<int> r) { return r.contains(mouse_); };
    g.setColour(kEdge);
    g.fillRect(a.left.getX(), 0, a.size.getRight() - a.left.getX(), a.map.getBottom());
    g.setColour(timeline::kTrack);
    g.fillRect(a.map);
    timeline::drawSmall(g, a.left, hot(a.left));
    timeline::drawChevron(g, a.left, -1, 0);
    timeline::drawSmall(g, a.right, hot(a.right));
    timeline::drawChevron(g, a.right, 1, 0);
    timeline::drawSizer(g, a.size, hot(a.size), juce::jlimit(2, 13, 4 + o_.level / 12)); // a altura das pistas
    const auto view = mapView(a);
    const auto box = juce::Rectangle<float>(view.getStart(), 1, view.getLength(), static_cast<float>(a.map.getHeight()) - 2).toNearestInt();
    g.setColour(Colour(0xff4f5d64));
    g.fillRect(box);
    g.setColour(timeline::kRim);
    g.drawRect(box);
    if (!o_.map) return;

    int last = 0;
    for (const auto& c : clips()) last = juce::jmax(last, c.track);
    const float room = static_cast<float>(a.map.getHeight()) - 4, unit = juce::jmin(3.0f, room / static_cast<float>(last + 1));
    const float top = 3 + std::floor((room - unit * static_cast<float>(last + 1)) / 2), tall = juce::jmax(1.0f, unit > 2 ? unit - 1 : unit);
    const auto lines = [&](bool chosen) {
        for (const auto& c : clips()) {
            if (c.chosen != chosen) continue;
            const float x = mapX(a, c.start), y = top + static_cast<float>(c.track) * unit;
            const bool inside = c.start < first_ + seen() && project_.clipEnd(c) > first_;
            const auto colour = chosen ? Colour(0xffaf3637) : plus(Colour(arrange::shownColour(project_, sourceOf(c))).withMultipliedBrightness(inside ? 0.95f : 0.65f), 17);
            g.setColour(project_.silent(c) ? colour.withMultipliedSaturation(0.3f).withMultipliedAlpha(0.6f) : colour);
            g.fillRect(x, unit >= 2 ? std::round(y) : y, juce::jmax(1.0f, mapX(a, project_.clipEnd(c)) - x), tall);
        }
    };
    lines(false);
    lines(true);
    if (o_.mapMarkers)
        for (const auto& m : project_.markers) timeline::paintMapMarker(g, juce::roundToInt(mapX(a, m.step)), m.kind);
    if (song_) timeline::paintMapLine(g, a.map.withTrimmedTop(1).withTrimmedBottom(1), juce::roundToInt(mapX(a, playhead_)), position());
}

// ---------------- régua ----------------

void Playlist::paintRuler(juce::Graphics& g, const Areas& a) {
    const auto area = a.ruler.getUnion(a.flags.isEmpty() ? a.ruler : a.flags).withBottom(a.grid.getY());
    if (!g.clipRegionIntersects(area)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(area);
    const int top = area.getY();
    timeline::paintRuler(g, area, timeChosen() ? juce::Range<int>(juce::roundToInt(xFor(project_.loopStart)), juce::roundToInt(xFor(project_.loopEnd))) : juce::Range<int>());

    // antes do marcador de começo não há compassos contados, e a régua fica lisa
    const float zone = project_.songStart();
    if (const int end = juce::jmin(area.getRight(), juce::roundToInt(xFor(zone))); zone > 0 && end > area.getX()) {
        g.setColour(Colour(0xff17232a));
        g.fillRect(area.withRight(end).withTrimmedTop(2).withTrimmedBottom(3));
    }
    auto numbers = timeline::cutsOf([this](double step) { return project_.meterAt(step); }, juce::jmax(first_, zone), first_ + seen() + 1, 0, false);
    for (auto& n : numbers) n.bar -= project_.barsBefore();

    // o risco da posição passa na frente do número do compasso dela
    timeline::paintNumbers(g, area, numbers, [this](float step) { return xFor(step); },
                           static_cast<float>(project_.meterAt(first_).meter.barSteps()) * stepWidth_, Colour(0xff9aa6ad), song_ && !playing_ ? xFor(start_) : -1.0f);
    paintFlags(g, a);
    if (!song_) return;
    const int x = juce::roundToInt(xFor(playhead_ >= 0 ? playhead_ : start_));
    timeline::paintPosition(g, x, top + 2, position());
}

juce::Rectangle<int> Playlist::flagArea(size_t marker) const {
    const auto a = areas();
    if (a.flags.isEmpty() || marker >= project_.markers.size()) return {};
    const auto& m = project_.markers[marker];
    return {juce::roundToInt(xFor(m.step)) + 1, a.flags.getY() + 1, timeline::tagWidth(m.kind, markerText(m)), a.flags.getHeight() - 1};
}
juce::String Playlist::tempoText(size_t change) const {
    const auto& t = project_.tempoChanges[change];
    return juce::String(t.bpm, 3).trimCharactersAtEnd("0").trimCharactersAtEnd(".,") + (t.ramp ? " >" : "");
}
/** Uma mudança de tempo é uma etiqueta também, depois da do marcador que esteja no mesmo lugar. */
juce::Rectangle<int> Playlist::tempoArea(size_t change) const {
    const auto a = areas();
    if (a.flags.isEmpty() || change >= project_.tempoChanges.size()) return {};
    int x = juce::roundToInt(xFor(project_.tempoChanges[change].step)) + 1;
    for (size_t i = 0; i < project_.markers.size(); ++i)
        if (std::abs(project_.markers[i].step - project_.tempoChanges[change].step) < 0.01f) x = juce::jmax(x, flagArea(i).getRight() + 1);
    return {x, a.flags.getY() + 1, timeline::tagWidth(Marker::Signature, tempoText(change)), a.flags.getHeight() - 1};
}
void Playlist::paintFlags(juce::Graphics& g, const Areas& a) {
    if (a.flags.isEmpty()) return;
    const auto inside = [&](float step) { return timeChosen() && step > project_.loopStart - 0.001f && step < project_.loopEnd - 0.001f; };
    for (size_t i = 0; i < project_.markers.size(); ++i) {
        const auto r = flagArea(i);
        if (r.getRight() < a.flags.getX() || r.getX() > a.flags.getRight()) continue;
        timeline::paintMarker(g, r, project_.markers[i].kind, markerText(project_.markers[i]), r.contains(mouse_), inside(project_.markers[i].step));
    }
    for (size_t i = 0; i < project_.tempoChanges.size(); ++i) {
        const auto r = tempoArea(i);
        if (r.getRight() < a.flags.getX() || r.getX() > a.flags.getRight()) continue;
        const bool hot = r.contains(mouse_), chosen = inside(project_.tempoChanges[i].step);
        const Colour ink(hot || chosen ? 0xffffffff : 0xffc5d1d8);
        timeline::paintTag(g, r, hot, chosen);
        theme::drawIcon(g, "metronome", around({static_cast<float>(r.getX()) + 7, static_cast<float>(r.getCentreY())}, 12), theme::green, 10);
        g.setColour(ink);
        timeline::paintTagText(g, r.withTrimmedLeft(timeline::signWidth(Marker::Signature)), tempoText(i));
    }
}

// ---------------- cabeçalhos das pistas ----------------

void Playlist::paintHeads(juce::Graphics& g, const Areas& a) {
    const auto whole = a.heads.getUnion(a.gutter);
    if (!g.clipRegionIntersects(whole)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(whole);
    g.setColour(kGap);
    g.fillRect(whole);
    const auto seen = tracksSeen(a);
    for (int t = seen.getStart(); t < seen.getEnd(); ++t) {
        if (heightOf(t) <= 0) continue;
        paintHead(g, a, t);
        // a faixa entre o cabeçalho e a grade: a pista escolhida e o volume do que passa por ela
        const auto cell = a.gutter.withY(yFor(t)).withHeight(heightOf(t));
        g.setColour(kGutter);
        g.fillRect(cell.toFloat().withTrimmedTop(0.5f).withTrimmedBottom(1.5f));
        const auto& info = track(t);
        const int insert = info.mode == TrackInfo::Audio ? info.target : info.mode == TrackInfo::Instrument && info.target < static_cast<int>(project_.channels.size()) ? project_.channels[static_cast<size_t>(info.target)].config.insert : -1;
        if (insert > 0 && host.level && (info.mode == TrackInfo::Audio ? o_.audioLevels : o_.instrumentLevels)) {
            const auto bar = cell.withTrimmedTop(2).withTrimmedBottom(3).reduced(2, 0);
            const int tall = juce::roundToInt(static_cast<float>(bar.getHeight()) * juce::jlimit(0.0f, 1.0f, host.level(insert)));
            g.setColour(theme::green);
            g.fillRect(bar.withTop(bar.getBottom() - tall));
        }
        if (trackChosen(t)) {
            g.setColour(kPicked);
            g.drawRect(cell.withTrimmedTop(1).withTrimmedBottom(2));
        }
    }
}

/** O cadeado que fica no lugar da luz quando o mudo da pista está travado. */
static void paintLock(juce::Graphics& g, juce::Point<float> c, Colour ink, Colour ground) {
    juce::Path arch;
    arch.startNewSubPath(c.x - 3.15f, c.y - 1);
    arch.lineTo(c.x - 3.15f, c.y - 5.4f);
    arch.addCentredArc(c.x, c.y - 5.4f, 3.15f, 3.15f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    arch.lineTo(c.x + 3.15f, c.y - 1);
    g.setColour(ink);
    g.strokePath(arch, juce::PathStrokeType(1.5f));
    g.fillRect(juce::Rectangle<float>(c.x - 5.1f, c.y - 1.05f, 10.2f, 6.05f));
    g.setColour(ink.interpolatedWith(ground, 0.48f));
    g.fillRect(juce::Rectangle<float>(c.x - 1, c.y + 0.75f, 2, 3.1f));
}

void Playlist::paintHead(juce::Graphics& g, const Areas& a, int t) {
    const auto& info = track(t);
    const int height = heightOf(t), y = yFor(t);
    const bool child = t > 0 && info.grouped, more = t + 1 < kTracks && track(t + 1).grouped, muted = project_.trackMuted(t), low = height <= kLow;
    const auto r = a.heads.withY(y).withHeight(height).withTrimmedLeft(child ? 6 : 0);
    if (child || more) { // o vão ao lado das pistas do grupo, que aparece também no canto da primeira
        static const juce::Image tile = timeline::checks(0xff273035, 0xff2f383d);
        g.setTiledImageFill(tile, 0, 0, 1);
        g.fillRect(a.heads.withWidth(8).withTop(child ? y : juce::jmax(y, y + height - 8)).withBottom(y + height));
    }
    // as pistas de um grupo formam um cabeçalho só, com cantos redondos no alto e embaixo dele
    const float lead = child ? 0.0f : 1.0f, round = juce::jmin(7.5f, static_cast<float>(height));
    juce::Path shape;
    shape.addRoundedRectangle(static_cast<float>(r.getX()), static_cast<float>(y) - lead, static_cast<float>(r.getWidth()) - 0.5f, static_cast<float>(height) + lead, round, round, false, !child, !child && more, !more);
    juce::Graphics::ScopedSaveState inside(g);
    g.reduceClipRegion(r);
    const auto base = info.colour == 0 ? kTrackGrey : Colour(info.colour).withMultipliedBrightness(0.79f);
    const auto grey = [&](Colour c) { return muted ? c.withMultipliedSaturation(0.35f).withMultipliedBrightness(0.86f) : c; };
    const auto fill = grey(base);
    int first = t, last = t; // o degradê também corre pelo grupo inteiro
    while (first > 0 && track(first).grouped) --first;
    while (last + 1 < kTracks && track(last + 1).grouped) ++last;
    g.setGradientFill({plus(fill, 3), 0, static_cast<float>(yFor(first)), plus(fill, -3), 0, static_cast<float>(yFor(last) + heightOf(last)), false});
    g.fillPath(shape);
    if (muted) { // riscada na diagonal
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(shape);
        g.setColour(juce::Colours::black.withAlpha(0.12f));
        for (int x = r.getX() - height; x < r.getRight(); x += 6) g.drawLine(static_cast<float>(x), static_cast<float>(y + height), static_cast<float>(x + height), static_cast<float>(y), 1.4f);
    }
    g.setColour(plus(fill, 10));
    g.fillRect(r.getX(), y, 1, height - (!child && more ? 7 : 0));
    if (height < 14) return;

    const bool used = std::any_of(clips().begin(), clips().end(), [t](const Clip& c) { return c.track == t; });
    const auto lamp = lampOf(t), fold = foldOf(t);
    float from = static_cast<float>(r.getX()) + (child ? 1.9f : 1.6f);
    const float middle = low ? static_cast<float>(y) + static_cast<float>(height) / 2 : static_cast<float>(y) + 9;
    const auto ink = muted ? Colour(0xff8d979c) : used || info.name.isNotEmpty() ? clipart::inkOver(fill, 0.53f) : Colour(0xff788084);
    if (info.mode != TrackInfo::Free) {
        theme::drawIcon(g, info.mode == TrackInfo::Audio ? "audiotrack" : "instrumenttrack", around({from + 6.4f, middle}, 14), ink, 11);
        from += 15;
    }
    // o símbolo dela fica antes da luz; a corrente de quem está presa a um conteúdo passa para o lado dele
    const float sign = static_cast<float>((fold.isEmpty() ? lamp.getCentreX() : fold.getCentreX()) - 19), signY = lamp.toFloat().getCentreY();
    if (info.icon.isNotEmpty()) theme::drawIcon(g, info.icon, around({sign, signY - 0.5f}, 18), ink, 18);
    const int to = low ? (info.icon.isNotEmpty() ? juce::roundToInt(sign) - 11 : fold.isEmpty() ? lamp.getX() + 1 : fold.getX() - 5) : a.heads.getRight() - 3;
    g.setColour(ink);
    paintClock(g, r, t);
    g.setColour(ink);
    theme::Lines::fit(theme::names(true), titleOf(t), static_cast<float>(to) - from).draw(g, from, static_cast<float>(low ? y + height / 2 + 4 : y + 13));

    if (height > 26 && !project_.performing) {
        g.setColour(plus(fill, -32));
        for (int i = 0; i < 3; ++i) g.fillRect(a.heads.getX() + 14 + i * 4, y + height - 6, 2, 2);
    }
    if (!fold.isEmpty()) {
        const auto c = fold.toFloat().getCentre();
        const float way = info.collapsed ? 1.0f : -1.0f;
        juce::Path p;
        p.addTriangle(c.x - 4.55f, c.y - 2.5f * way, c.x + 4.55f, c.y - 2.5f * way, c.x, c.y + 2.55f * way);
        g.setColour(fold.contains(mouse_) ? juce::Colours::white : ink);
        g.fillPath(p);
    }
    if (info.content.kind != ClipSource::Nothing) // presa a um conteúdo
        theme::drawIcon(g, "link", around({sign - (info.icon.isNotEmpty() ? 19.0f : 0.0f), signY}, 18), muted ? Colour(0xff8d979c) : Colour(0xffc7cdd0), 18);
    const juce::Point<float> light(std::floor(lamp.toFloat().getCentreX()) + 0.5f, std::floor(lamp.toFloat().getCentreY()) + 0.5f);
    if (info.lockMute) paintLock(g, light.translated(0.5f, 0), muted ? Colour(0xff8d979c) : Colour(0xff86d51f), fill);
    else theme::drawSmallLamp(g, light, !muted, theme::green, 11);
    paintInputs(g, t);
}

/** Numa pista de áudio: de onde ela grava, se dá para ouvir a entrada e se ela vai gravar. */
void Playlist::paintInputs(juce::Graphics& g, int t) {
    if (inputOf(t, 0).isEmpty()) return;
    const auto pill = inputOf(t, 0).getUnion(inputOf(t, 2)).toFloat();
    g.setColour(Colour(0xff2b3338));
    g.fillRoundedRectangle(pill, 7);
    const char* const icons[] = {"input", "voices", "record"};
    const juce::uint32 lights[] = {0xffd3d9dd, 0xffffac5e, 0xffff5d54};
    for (int i = 0; i < 3; ++i) {
        const auto r = inputOf(t, i);
        const bool on = host.inputLit && host.inputLit(track(t).target, i);
        theme::drawIcon(g, icons[i], r.toFloat(), on ? Colour(lights[i]) : r.contains(mouse_) ? Colour(0xffa3adb3) : Colour(0xff6f7a80), 10);
    }
}

// ---------------- grade ----------------

void Playlist::paintGrid(juce::Graphics& g, const Areas& a) {
    if (!g.clipRegionIntersects(a.grid)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.grid);
    const auto sections = [this](double step) { return project_.meterAt(step); };
    const auto view = g.getClipBounds();
    const float from = stepAt(static_cast<float>(view.getX()) - 1), to = stepAt(static_cast<float>(view.getRight()) + 1);

    Canvas canvas;
    canvas.area = a.grid;
    std::vector<float> flips; // onde o tom da grade troca
    if (o_.segments == Options::ByMarkers) {
        for (const auto& m : project_.markers) flips.push_back(m.step);
    } else if (o_.segments != Options::NoSegments) {
        for (const auto& cut : timeline::cutsOf(sections, 0, to, 0, o_.segments == Options::Beats))
            if (cut.step > 0 && (o_.segments != Options::FourBars || cut.bar % 4 == 1)) flips.push_back(cut.step);
    }
    const auto base = o_.colour, other = plus(base, -6);
    auto flip = std::upper_bound(flips.begin(), flips.end(), from);
    bool odd = (flip - flips.begin()) % 2 == 1;
    for (int x = view.getX(); x < view.getRight(); odd = !odd) {
        const int end = flip == flips.end() ? view.getRight() : juce::jlimit(x, view.getRight(), juce::roundToInt(xFor(*flip)));
        if (end > x) canvas.stretches.push_back({x, end, odd ? other : base});
        x = end;
        if (flip == flips.end()) break;
        ++flip;
    }
    if (const int zone = juce::roundToInt(xFor(project_.songStart())); project_.songStart() > 0 && zone > view.getX()) { // a área de performance é mais escura, com uma coluna sim, outra não
        auto after = std::move(canvas.stretches);
        canvas.stretches.clear();
        const auto all = live::columns(project_);
        for (size_t i = 0; i < all.size(); ++i) {
            const int x = juce::jmax(view.getX(), juce::roundToInt(xFor(i == 0 ? 0.0f : all[i].getStart()))), end = juce::jmin(view.getRight(), juce::roundToInt(xFor(all[i].getEnd())));
            if (end > x) canvas.stretches.push_back({x, end, plus(base, i % 2 == 0 ? -18 : -12)});
        }
        for (auto stretch : after) {
            stretch.from = juce::jmax(stretch.from, zone);
            if (stretch.to > stretch.from) canvas.stretches.push_back(stretch);
        }
    }
    const auto meter = project_.meterAt(first_).meter;
    const float bar = static_cast<float>(meter.barSteps()) * stepWidth_;
    int every = 1;
    while (bar * static_cast<float>(every) < 6) every *= 4; // de muito longe, só alguns compassos
    const bool beats = static_cast<float>(meter.beatSteps()) * stepWidth_ >= 5;
    for (const auto& cut : timeline::cutsOf(sections, from, to, thinnest(), beats))
        if (cut.rank < 2 || (cut.bar - 1) % every == 0) canvas.lines.push_back({juce::roundToInt(xFor(cut.step)), timeline::shadeOf(cut.rank, o_.contrast, o_.invert)});
    std::sort(canvas.lines.begin(), canvas.lines.end(), [](const Canvas::Line& x, const Canvas::Line& y) { return x.x < y.x; });
    canvas.paint(g, a.grid, [](Colour c) { return c; });

    if (const auto file = prefs::get("playlist.imagem").toString(); file != backdropFile_) {
        backdropFile_ = file;
        backdrop_ = file.isEmpty() ? juce::Image() : juce::ImageFileFormat::loadFrom(juce::File(file));
    }
    if (backdrop_.isValid()) {
        g.setOpacity(0.35f);
        g.drawImage(backdrop_, a.grid.toFloat(), juce::RectanglePlacement::fillDestination);
        g.setOpacity(1);
    }

    if (const auto lit = column(); !lit.isEmpty())
        timeline::paintColumn(g, juce::Rectangle<int>::leftTopRightBottom(juce::roundToInt(xFor(lit.getStart())), a.grid.getY(), juce::roundToInt(xFor(lit.getEnd())), a.grid.getBottom()), playing_);

    // de cada pista à vista, os blocos na ordem em que ficam um por cima do outro
    const auto seenTracks = tracksSeen(a);
    std::vector<std::vector<int>> rows(static_cast<size_t>(juce::jmax(0, seenTracks.getLength())));
    for (size_t i = 0; i < clips().size(); ++i) {
        const auto& c = clips()[i];
        if (!seenTracks.contains(c.track) || c.start > to || project_.clipEnd(c) < from - 4 / stepWidth_) continue;
        rows[static_cast<size_t>(c.track - seenTracks.getStart())].push_back(static_cast<int>(i));
    }
    std::vector<Spans> shadows;
    for (const auto& row : rows) shadows.push_back(o_.shadow ? shadowsOf(row) : Spans());
    paintSeams(g, canvas, seenTracks, shadows);
    paintRims(g, a.grid, a.grid);
    for (int t = seenTracks.getStart(); t < seenTracks.getEnd(); ++t) {
        if (heightOf(t) <= 0) continue;
        if (t > seenTracks.getStart() && heightOf(t - 1) > tileHeight() && o_.behind != Options::Nothing) // a sombra destes clipes cai também nos da pista de cima
            for (const auto& r : shadows[static_cast<size_t>(t - seenTracks.getStart())]) {
                g.setColour(juce::Colours::black.withAlpha(0.04f));
                g.fillRect(r.getStart(), yFor(t) - 3, r.getLength(), 1);
                g.setColour(juce::Colours::black.withAlpha(0.2f));
                g.fillRect(r.getStart(), yFor(t) - 2, r.getLength(), 1);
            }
        auto& row = rows[static_cast<size_t>(t - seenTracks.getStart())];
        std::stable_sort(row.begin(), row.end(), [this](int x, int z) {
            const auto &one = clips()[static_cast<size_t>(x)], &two = clips()[static_cast<size_t>(z)];
            const auto rank = [this](const Clip& c) { return (c.chosen ? 2 : 0) + (sourceOf(c).kind == focus_ ? 1 : 0); };
            return rank(one) != rank(two) ? rank(one) < rank(two) : one.start < two.start;
        });
        for (const int i : row) paintClip(g, canvas, clips()[static_cast<size_t>(i)], i);
    }

    if (timeChosen()) {
        g.setColour(Colour(0xffff8080).withAlpha(0.055f));
        g.fillRect(juce::Rectangle<float>::leftTopRightBottom(std::round(xFor(project_.loopStart)), static_cast<float>(a.grid.getY()), std::round(xFor(project_.loopEnd)), static_cast<float>(a.grid.getBottom())));
    }
}

/** A sombra das duas bordas da grade, dentro de uma área. Os títulos dos clipes ficam por cima dela. */
void Playlist::paintRims(juce::Graphics& g, juce::Rectangle<int> r, juce::Rectangle<int> grid) const {
    const auto column = [&](int x, float dark) {
        if (x < r.getX() || x >= r.getRight()) return;
        g.setColour(juce::Colours::black.withAlpha(dark));
        g.fillRect(x, r.getY(), 1, r.getHeight());
    };
    column(grid.getX(), 0.16f);
    column(grid.getX() + 1, 0.05f);
    column(grid.getRight() - 2, 0.06f);
    column(grid.getRight() - 1, 0.38f);
}

/** Os trechos de uma pista em que os clipes fazem sombra; os que se encostam viram um só. */
Playlist::Spans Playlist::shadowsOf(const std::vector<int>& clipsOfTrack) const {
    Spans found;
    for (const int i : clipsOfTrack) {
        const auto& c = clips()[static_cast<size_t>(i)];
        if (!project_.silent(c)) found.push_back(areaOf(c).getHorizontalRange());
    }
    std::sort(found.begin(), found.end(), [](juce::Range<int> x, juce::Range<int> z) { return x.getStart() < z.getStart(); });
    size_t last = 0;
    for (size_t i = 1; i < found.size(); ++i) {
        if (found[i].getStart() <= found[last].getEnd()) found[last] = found[last].getUnionWith(found[i]);
        else found[++last] = found[i];
    }
    if (!found.empty()) found.resize(last + 1);
    return found;
}

/** O que cai na grade entre uma pista e a outra: os riscos e a sombra dos clipes de cima e dos de baixo. */
void Playlist::paintSeams(juce::Graphics& g, const Canvas& canvas, juce::Range<int> tracks, const std::vector<Spans>& shadows) {
    // da terceira linha antes da divisa à terceira depois dela
    constexpr int kLines = 6, kSeam[kLines] = {0, -10, -28, -10, 0, 0}, kAbove[kLines] = {0, 0, -27, -13, -6, -2}, kBelow[kLines] = {-2, -8, -21, 0, 0, 0};
    const auto whole = canvas.area.getHorizontalRange();
    const auto paint = [&](juce::Range<int> x, int y, bool above, bool below) {
        for (int i = 0; i < kLines; ++i)
            if (const int by = (o_.separators ? kSeam[i] : 0) + (above ? kAbove[i] : 0) + (below ? kBelow[i] : 0); by != 0) canvas.shade(g, {x.getStart(), y - 3 + i, x.getLength(), 1}, by);
    };
    Spans above;
    for (int t = tracks.getStart(); t <= tracks.getEnd(); ++t) {
        const int y = yFor(t);
        const auto below = tracks.contains(t) ? shadows[static_cast<size_t>(t - tracks.getStart())] : Spans();
        const bool bare = o_.behind == Options::Nothing && t > tracks.getStart() && heightOf(t - 1) > tileHeight(); // só o título tem sombra
        paint(whole, y, false, false);
        for (const auto& r : above) {
            if (!bare) paint(r, y, true, false);
            else
                for (int i = 2; i < kLines; ++i) canvas.shade(g, {r.getStart(), yFor(t - 1) + kTitle - 2 + i, r.getLength(), 1}, kAbove[i]);
        }
        for (const auto& r : below) paint(r, y, false, true);
        if (!bare)
            for (const auto& r : above)
                for (const auto& s : below) {
                    if (s.getStart() >= r.getEnd()) break;
                    if (const auto both = r.getIntersectionWith(s); !both.isEmpty()) paint(both, y, true, true);
                }
        if (t < tracks.getEnd() && heightOf(t) > 0) above = below;
    }
}

Playlist::Ink Playlist::inkOf(const Clip& c, int index, bool low) const {
    const bool silent = project_.silent(c), joined = std::any_of(drag_.edges.begin(), drag_.edges.end(), [&](const arrange::Edge& e) { return static_cast<int>(e.clip) == index; }) && drag_.edges.size() > 1 && drag_.copies;
    const bool grouped = c.group != 0 && c.group == groupUnder(); // o grupo inteiro do bloco debaixo do mouse
    auto base = Colour(arrange::shownColour(project_, sourceOf(c)));
    if (grouped) base = base.interpolatedWith(Colour(0xff3280bf), 0.42f);
    Ink ink{c.chosen ? (c.group != 0 ? clipart::groupShade() : clipart::chosenShade()) : clipart::Shade(base), {}, {}, {}, c.chosen, silent, joined, grouped};
    if (joined) ink.shade = clipart::Shade(Colour(0xff309c78));
    ink.faded = silent && low;
    if (ink.faded && !c.chosen) { // numa pista baixa, a cor do clipe mudo quase some no fundo da grade
        const auto full = ink.shade.top;
        ink.shade = clipart::Shade(full.interpolatedWith(Colour(0xff283943), 0.9f).withMultipliedBrightness(1 / 0.79f));
        ink.content = plus(ink.shade.foot, 10);
        ink.icon = plus(ink.shade.top, 74);
        ink.text = plus(ink.shade.top, 65);
        return ink;
    }
    ink.icon = plus(ink.shade.top, 142);
    ink.text = clipart::inkOver(ink.shade.foot, 0.49f);
    if (c.chosen) ink.text = Colour(c.group != 0 ? 0xffb8d0e6 : 0xffdda2a2), ink.icon = Colour(c.group != 0 ? 0xffd8ecff : 0xffffb0b0);
    ink.content = c.chosen ? Colour(c.group != 0 ? 0xff81c1f9 : 0xffe07878) : plus(ink.shade.top, c.isPattern() ? 79 : 90);
    if (ink.faded) ink.icon = ink.shade.top.interpolatedWith(ink.icon, 0.45f), ink.text = ink.shade.top.interpolatedWith(ink.text, 0.4f);
    else if (silent) ink.content = ink.content.withMultipliedAlpha(0.45f), ink.text = ink.text.withMultipliedAlpha(0.6f);
    return ink;
}

void Playlist::paintClip(juce::Graphics& g, const Canvas& canvas, const Clip& c, int index) {
    const auto r = areaOf(c);
    if (r.getHeight() < 3 || !g.clipRegionIntersects(r.withHeight(r.getHeight() + 3))) return;
    const bool low = r.getHeight() <= tileHeight();
    const auto ink = inkOf(c, index, low);
    const auto title = low ? r.withTrimmedBottom(1) : r.withHeight(kTitle);
    if (!ink.muted && !low) {
        const auto body = r.withTrimmedTop(kTitle).withTrimmedBottom(1);
        paintBody(g, canvas, body, c.track, ink);
        if (o_.behind != Options::Nothing) paintRims(g, body, canvas.area);
    }
    if (!ink.muted && o_.shadow) // atrás dos cantos redondos do título
        for (const int x : {title.getX(), title.getRight() - 3}) {
            g.setColour(juce::Colours::black.withAlpha(0.75f));
            g.fillRect(x, title.getY(), 3, 2);
            g.fillRect(x, title.getBottom() - 2, 3, 2);
        }
    if (low) {
        paintTitle(g, c, index, title, ink);
        return paintProgress(g, c, index, title);
    }
    const auto inside = bodyOf(c);
    if (c.isAudio()) paintWave(g, c, index, inside, ink.content);
    else if (c.isPattern()) paintNotes(g, c, inside, ink);
    else paintCurve(g, c, inside, ink.content);
    paintTitle(g, c, index, title, ink);
    paintProgress(g, c, index, title);
    if (c.isAudio()) paintHandles(g, c, index, inside, ink.content);
}

/** No modo performance: quanto do clipe já tocou, como uma faixa clara por cima do título (ou dele todo, quando é só o título). */
void Playlist::paintProgress(juce::Graphics& g, const Clip& c, int index, juce::Rectangle<int> area) {
    if (!performing() || !o_.clipProgress || host.player->heard(c.track) != index) return;
    const auto done = area.toFloat().withWidth(static_cast<float>(area.getWidth()) * host.player->progress(c.track));
    g.setColour(juce::Colours::white.withAlpha(0.22f));
    g.fillRect(done);
    g.setColour(juce::Colours::white.withAlpha(0.8f));
    g.fillRect(done.withLeft(done.getRight() - 1));
}
/** E, no cabeçalho da pista, como um relógio que dá uma volta por clipe. */
void Playlist::paintClock(juce::Graphics& g, juce::Rectangle<int> head, int t) {
    if (!performing() || !o_.trackProgress || host.player->heard(t) < 0) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(head);
    const float size = static_cast<float>(head.getWidth() + head.getHeight()) * 1.5f;
    juce::Path pie;
    pie.addPieSegment(juce::Rectangle<float>(size, size).withCentre(head.toFloat().getCentre()), 0, host.player->progress(t) * juce::MathConstants<float>::twoPi, 0);
    g.setColour(juce::Colours::black.withAlpha(0.2f));
    g.fillPath(pie);
}

/** O que há atrás do conteúdo: a cor da pista misturada com a grade ou um dos outros estilos. A primeira linha fica na sombra do título e a última na do clipe. */
void Playlist::paintBody(juce::Graphics& g, const Canvas& canvas, juce::Rectangle<int> r, int t, const Ink& ink) {
    if (r.isEmpty()) return;
    const auto& info = track(t);
    auto tone = info.colour == 0 ? kTrackGrey : Colour(info.colour).withMultipliedBrightness(0.79f);
    if (project_.trackMuted(t)) tone = tone.withMultipliedSaturation(0.3f);
    const int height = r.getHeight();
    const auto row = [&](int y) { return r.withY(r.getY() + y).withHeight(1); };
    // a grade vista através de um vidro da cor "tint"
    const auto through = [&](juce::Rectangle<int> area, Colour tint, float amount, int by) {
        canvas.paint(g, area, [&](Colour c) { return plus(c.interpolatedWith(tint, amount), by); });
    };
    const int foot = (o_.shadow ? -14 : 0) - (o_.separators ? o_.behind == Options::Cel ? 5 : 2 : 0);
    switch (o_.behind) {
        case Options::Nothing: return;
        case Options::Plain:
        case Options::Cel: {
            const bool cel = o_.behind == Options::Cel;
            const float amount = cel ? 0.47f : 0.8f;
            const int by = cel ? -20 : -26;
            through(r, tone, amount, by);
            through(row(0), tone, amount, by - 5);
            through(row(height - 1), tone, amount, by + foot);
            return;
        }
        case Options::Glass:
        case Options::Aqua: { // um brilho em cima e embaixo; no segundo estilo, o de cima vai até o meio
            const Colour shine(0xffb1c3cb);
            const float half = static_cast<float>(height) / 2;
            for (int y = 0; y < height; ++y) {
                const float place = (static_cast<float>(y) + 0.5f - half) / half, far = std::abs(place), up = juce::jmax(0.0f, 1 - static_cast<float>(y) / half), down = juce::jmax(0.0f, place - 0.2f);
                float amount = far * (0.21f + 0.48f * far);
                if (o_.behind == Options::Aqua) amount = up > 0 || place < 0.05f ? 0.1f + up * (0.35f + 0.33f * up) : juce::jmax(down * (0.23f + 0.23f * down), 0.04f - 0.2f * (place - 0.05f));
                if (y == 0) amount = o_.behind == Options::Aqua ? 0.25f : 0.14f;
                else if (y == 1) amount += 0.08f;
                through(row(y), shine, amount, y == 0 ? -16 : y == height - 1 ? -13 + 2 * foot : -13);
            }
            return;
        }
        case Options::Solid: g.setGradientFill({ink.shade.top, 0, static_cast<float>(r.getY()), ink.shade.foot, 0, static_cast<float>(r.getBottom()), false}); break;
        default: g.setColour(ink.shade.top.withMultipliedBrightness(0.6f)); break;
    }
    g.fillRect(r);
    if (o_.behind == Options::Solid) { // um lado na sombra e o outro na luz
        g.setColour(juce::Colours::black.withAlpha(0.12f));
        g.fillRect(r.withWidth(1));
        g.setColour(juce::Colours::white.withAlpha(0.03f));
        g.fillRect(r.withLeft(r.getRight() - 1));
    } else {
        g.setColour(ink.shade.top);
        g.fillRect(row(0));
    }
    g.setColour(ink.shade.edge);
    g.fillRect(row(height - 1));
}

/** O título de um bloco; numa pista baixa, o bloco inteiro é ele, com o conteúdo atrás do nome. */
void Playlist::paintTitle(juce::Graphics& g, const Clip& c, int index, juce::Rectangle<int> r, const Ink& ink) {
    const bool low = r.getHeight() != kTitle, folded = r.getHeight() < kFolded, narrow = r.getWidth() < 5;
    const float alpha = ink.muted && !ink.faded ? 0.4f : 1.0f;
    const auto& shade = ink.shade;
    g.setColour(shade.edge.withMultipliedAlpha(alpha));
    const float round = folded ? 2.4f : low ? 3.3f : 2.6f;
    if (narrow) g.fillRect(r);
    else g.fillRoundedRectangle(r.toFloat(), round);
    const bool open = !low && !ink.muted && o_.behind >= Options::Solid; // título e corpo são uma peça só
    const auto inner = open ? r.withTrimmedTop(1) : r.reduced(1);
    if (!inner.isEmpty()) {
        g.setGradientFill({plus(shade.top, open ? -2 : 0).withMultipliedAlpha(alpha), 0, static_cast<float>(inner.getY()), plus(shade.foot, open ? 3 : 0).withMultipliedAlpha(alpha), 0, static_cast<float>(inner.getBottom()), false});
        if (narrow || folded || !low) g.fillRect(inner);
        else g.fillRoundedRectangle(inner.toFloat(), round - 1);
        const int corner = low && !narrow && !folded ? 2 : 0;
        g.setColour(shade.light.withMultipliedAlpha(alpha));
        g.fillRect(inner.withHeight(1).reduced(corner, 0));
        if (!narrow) {
            g.setColour(juce::Colours::white.withAlpha(0.045f * alpha));
            g.fillRect(inner.withWidth(1).reduced(0, juce::jmax(1, corner)));
            g.fillRect(inner.withLeft(inner.getRight() - 1).reduced(0, juce::jmax(1, corner)));
        }
        const float glow[] = {0.127f, 0.069f, 0.037f, 0.016f}; // o clipe que continua fora da tela clareia na borda dela
        for (int i = 0; i < 4 && (!ink.muted || ink.faded); ++i) {
            g.setColour(juce::Colours::white.withAlpha(glow[i]));
            if (r.getX() < gridX_) g.fillRect(gridX_ + i, inner.getY(), 1, inner.getHeight());
            if (r.getRight() > gridRight_) g.fillRect(gridRight_ - 1 - i, inner.getY(), 1, inner.getHeight());
        }
    }
    if (folded) return; // numa pista recolhida, só a faixa de cor
    if (low && o_.content) {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(inner);
        auto faint = ink;
        faint.content = ink.faded ? plus(shade.foot, 10) : plus(shade.foot, c.isPattern() ? 20 : 26).withMultipliedAlpha(alpha);
        if (c.isAudio()) paintWave(g, c, index, inner, faint.content);
        else if (c.isPattern()) paintNotes(g, c, inner, faint);
        else paintCurve(g, c, inner, faint.content);
    }
    if (r.getWidth() < 9) return;

    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(r);
    const int left = o_.keepLabels ? juce::jmax(r.getX(), juce::jmin(gridX_, r.getRight() - 24)) : r.getX(); // o nome não sai da tela antes do bloco
    const float middle = static_cast<float>(r.getY()) + static_cast<float>(r.getHeight()) / 2;
    const float strong = r.getWidth() < 13 ? 0.7f : 1.0f; // num clipe estreitinho o sinal fica mais fraco
    const auto shadow = juce::Colours::black.withAlpha(0.7f * strong), icon = hovered_.clip == index && hovered_.part == Part::Icon ? juce::Colours::white : ink.icon.withMultipliedAlpha(ink.muted && !ink.faded ? 0.7f : strong);
    if (ink.faded && !ink.grouped) {
        juce::Path cross;
        const float x = static_cast<float>(left) + 2.5f, y = std::floor(middle) - 4;
        cross.addLineSegment({x, y, x + 8, y + 9}, 1.3f);
        cross.addLineSegment({x + 8, y, x, y + 9}, 1.3f);
        g.setColour(icon);
        g.fillPath(cross);
    } else if (ink.grouped || ink.muted) {
        const char* const sign = ink.grouped ? "link" : "close";
        const auto spot = around({static_cast<float>(left) + 7, middle}, 12);
        const float size = ink.grouped ? 13.0f : 11.0f;
        if (low) theme::drawIcon(g, sign, spot.translated(1, 1), shadow, size);
        theme::drawIcon(g, sign, spot, icon, size);
    } else {
        const int kind = sourceOf(c).kind;
        const auto size = clipart::signSize(kind);
        const int x = left + 7 - size.x / 2, y = r.getY() + (r.getHeight() - size.y) / 2;
        if (low) clipart::paintSign(g, kind, x + 1, y + 1, shadow);
        clipart::paintSign(g, kind, x, y, icon);
    }
    const auto name = theme::Lines::fit(theme::names(low), i18n::tr(arrange::nameOf(project_, sourceOf(c))), static_cast<float>(juce::jmin(r.getRight(), gridRight_) - left) - 15.9f);
    const float x = static_cast<float>(left) + 14, base = std::floor(middle) + (low ? 5 : 4);
    if (low && !ink.faded) {
        g.setColour(shadow);
        name.draw(g, x + 1, base + 1);
    }
    g.setColour(low && !ink.faded ? plus(ink.text, 4) : ink.text);
    name.draw(g, x, base);
}

void Playlist::paintNotes(juce::Graphics& g, const Clip& c, juce::Rectangle<int> r, const Ink& ink) {
    const auto channelInk = [&](int channel) {
        const auto colour = channel >= 0 && channel < static_cast<int>(project_.channels.size()) ? Colour(::colourOf(project_.channels[static_cast<size_t>(channel)])) : ink.content;
        return plus(colour.withMultipliedBrightness(0.79f), 60);
    };
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(r);
    clipart::paintNotes(g, notesOf(c.pattern), r.withHeight(r.getHeight()), c.skip, stepWidth_, [&](const zest::Note& n) {
        const auto colour = o_.noteInk == 2 || c.chosen || project_.trackMuted(c.track) ? ink.content : o_.noteInk == 1 ? channelInk(n.channel) : noteColours::get(n.colour);
        return c.muted && o_.noteInk != 2 ? colour.withMultipliedAlpha(0.45f) : colour;
    });
}

void Playlist::paintWave(juce::Graphics& g, const Clip& c, int index, juce::Rectangle<int> r, juce::Colour colour) {
    const auto& channel = project_.channels[static_cast<size_t>(c.channel)];
    if (channel.sample == nullptr) return;
    const Wave wave(channel.sample);
    const double begin = project_.secondsAt(c.start, Mode::Song), speed = project_.clipSpeed(c), length = project_.clipSeconds(c);
    const auto passedAt = [&](int x) { return project_.secondsAt(juce::jmax(0.0f, stepAt(static_cast<float>(x))), Mode::Song) - begin; };
    const float gain = o_.gainScale ? c.gain : 1;
    const auto fileAt = [&](double passed) { return zest::warped(c.warp, c.reverse ? c.offset + c.duration - passed * speed : c.offset + passed * speed); };
    const auto ends = static_cast<size_t>(index) < edges_.size() ? edges_[static_cast<size_t>(index)] : Project::Edges{};
    const bool shaped = o_.showFades && (ends.in > 0 || ends.out > 0);
    if (!shaped) return clipart::paintWave(g, wave, r, gain, colour, [&](int x) { return fileAt(juce::jlimit(0.0, length, passedAt(x))); });
    // o desenho segue os fades
    const auto view = g.getClipBounds().getIntersection(r);
    const zest::Fade in{ends.in, c.in.curve, c.in.tension, false}, out{ends.out, c.out.curve, c.out.tension, false};
    const float middle = static_cast<float>(r.getY()) + static_cast<float>(r.getHeight()) / 2, half = static_cast<float>(r.getHeight()) / 2;
    juce::RectangleList<float> bars;
    for (int x = view.getX(); x < view.getRight(); ++x) {
        const double from = juce::jlimit(0.0, length, passedAt(x)), to = juce::jlimit(0.0, length, passedAt(x + 1));
        float level = wave.peak(fileAt(from), fileAt(to)) * gain;
        if (ends.in > 0 && from < ends.in) level *= in.level(from);
        if (ends.out > 0 && length - from < ends.out) level *= out.level(length - from);
        level = juce::jmin(1.0f, level) * half;
        bars.addWithoutMerging({static_cast<float>(x), middle - juce::jmax(0.5f, level), 1.0f, juce::jmax(1.0f, 2 * level)});
    }
    g.setColour(colour);
    g.fillRectList(bars);
}

void Playlist::paintCurve(juce::Graphics& g, const Clip& c, juce::Rectangle<int> r, juce::Colour colour) {
    const auto* lane = laneOf(c);
    if (lane == nullptr) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(r.expanded(0, 1));
    if (lane->modulator != zest::Modulator::None) { // sem pontos: o que move o controle é um LFO ou o volume de um canal
        g.setColour(colour);
        g.setFont(theme::narrow(12));
        theme::drawText(g, i18n::tr(lane->modulator == zest::Modulator::Follower ? "Segue o volume de um canal" : "LFO"), r.reduced(5, 2), juce::Justification::centred, true);
        return;
    }
    clipart::paintCurve(g, lane->points, rangeOf(*lane), r, c.skip, stepWidth_, colour);
    const int index = static_cast<int>(&c - clips().data());
    const bool held = drag_.clip == index && (drag_.what == Drag::Point || drag_.what == Drag::Bend);
    if (focus_ != ClipSource::Automation || o_.stepping || r.getHeight() < kLow - kTitle || (!held && (drag_.what != Drag::None || hovered_.clip != index))) return;
    for (size_t i = 0; i < lane->points.size(); ++i) {
        for (const bool between : {true, false}) { // os da curva são menores
            if (between && (i + 1 >= lane->points.size() || lane->points[i].bend == zest::Bend::Hold)) continue;
            const auto p = pointOf(c, *lane, i, between);
            if (p.x < static_cast<float>(r.getX()) - 1 || p.x > static_cast<float>(r.getRight()) + 1) continue;
            if (between && lane->points[i + 1].step - lane->points[i].step < 12 / stepWidth_) continue;
            const Spot here{between ? Part::Bend : Part::Point, index, static_cast<int>(i)};
            const bool hot = held ? here == Spot{drag_.part, drag_.clip, drag_.item} : hovered_ == here;
            const float size = between ? (hot ? 9.0f : 6.0f) : hot ? 14.0f : 9.0f;
            if (hot && held && !between) { // o valor dele, de ponta a ponta do bloco
                g.setColour(colour.withMultipliedAlpha(0.5f));
                g.fillRect(static_cast<float>(r.getX()), std::round(p.y), static_cast<float>(r.getWidth()), 1.0f);
            }
            g.setColour(colour.withMultipliedAlpha(hot ? 0.45f : 0.28f));
            g.fillEllipse(around(p, size));
            g.setColour(hot ? juce::Colours::white : colour);
            g.drawEllipse(around(p, size), 1.0f);
        }
    }
}

/** Os fades, o ganho, os trechos que o arquivo marca e as batidas alinhadas. */
void Playlist::paintHandles(juce::Graphics& g, const Clip& c, int index, juce::Rectangle<int> body, juce::Colour colour) {
    const auto r = body.toFloat();
    if (body.isEmpty()) return;
    const auto& channel = project_.channels[static_cast<size_t>(c.channel)];
    const auto inside = [](Part part) { return part == Part::FadeIn || part == Part::FadeOut || part == Part::TensionIn || part == Part::TensionOut || part == Part::Gain; };
    const bool held = drag_.clip == index && inside(drag_.part), near = held || (drag_.what == Drag::None && hovered_.clip == index);
    const Part hot = held ? drag_.part : near && inside(hovered_.part) ? hovered_.part : Part::None; // com o mouse numa alça, todas clareiam
    const Colour bright = hot != Part::None ? juce::Colours::white : colour;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(body.expanded(5, 1));
    const double begin = project_.secondsAt(c.start, Mode::Song), length = project_.clipSeconds(c), speed = project_.clipSpeed(c);
    const auto xAt = [&](double passed) { return xFor(static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, begin + passed))); };

    if (channel.sample != nullptr && !channel.file.regions.empty()) {
        g.setColour(Colour(0xffffa84a));
        const double all = secondsOf(*channel.sample);
        for (const auto part : channel.file.regions) {
            const double at = (static_cast<double>(part) * all - c.offset) / speed, passed = c.reverse ? length - at : at;
            if (passed < 0 || passed > length) continue;
            const float x = std::round(xAt(passed));
            juce::Path p;
            p.addTriangle(x, r.getY(), x + 5, r.getY(), x, r.getY() + 5);
            g.fillPath(p);
        }
    }
    for (size_t i = 1; i < c.warp.size(); ++i) {
        if (c.warp[i].to <= c.offset || c.warp[i].to >= c.offset + c.duration) continue;
        const float x = xAt((c.warp[i].to - c.offset) / speed);
        juce::Path p;
        p.addTriangle(x - 4, r.getBottom(), x + 4, r.getBottom(), x, r.getBottom() - 7);
        g.setColour(hovered_ == Spot{Part::Warp, index, static_cast<int>(i)} ? juce::Colours::white : theme::accent);
        g.fillPath(p);
    }
    const bool changed = std::abs(c.gain - 1) > 0.001f;
    if (!audioShown() || r.getWidth() < 14 || (!near && !changed)) return;

    for (const bool out : {false, true}) {
        const auto& shape = out ? c.out : c.in;
        const double seconds = out ? edges_[static_cast<size_t>(index)].out : edges_[static_cast<size_t>(index)].in;
        const auto handle = handleOf(static_cast<size_t>(index), out ? Part::FadeOut : Part::FadeIn);
        if (!handle || !near) continue;
        if (seconds > 0) { // a curva
            const zest::Fade fade{seconds, shape.curve, shape.tension, false};
            juce::Path line;
            const float edge = out ? xAt(length) : xAt(0);
            const int count = juce::jlimit(2, 400, juce::roundToInt(std::abs(handle->x - edge) / 2) + 2);
            for (int i = 0; i <= count; ++i) {
                const double passed = seconds * i / count;
                const juce::Point<float> p(xAt(out ? length - passed : passed), r.getBottom() - fade.level(passed) * r.getHeight());
                if (i == 0) line.startNewSubPath(p);
                else line.lineTo(p);
            }
            g.setColour(bright.withAlpha(0.9f));
            g.strokePath(line, juce::PathStrokeType(1.2f));
            const auto tension = out ? Part::TensionOut : Part::TensionIn;
            if (const auto ring = handleOf(static_cast<size_t>(index), tension); ring && shape.manual) {
                const float size = hot == tension ? 11.0f : 8.0f;
                g.setColour(bright.withAlpha(hot == tension ? 0.5f : 0.3f));
                g.fillEllipse(around(*ring, size));
                g.setColour(bright);
                g.drawEllipse(around(*ring, size), 1.0f);
            }
            if (held && hot == (out ? Part::FadeOut : Part::FadeIn)) {
                g.setColour(bright.withAlpha(0.6f));
                g.fillRect(std::round(handle->x), r.getY(), 1.0f, r.getHeight());
            }
        }
        const float wide = shape.manual ? 9.0f : 4.0f, tall = shape.manual ? 8.0f : 5.0f, way = out ? -1.0f : 1.0f;
        const float x = juce::jlimit(r.getX(), r.getRight(), handle->x);
        juce::Path p;
        p.addTriangle(x, r.getY(), x + wide * way, r.getY(), x, r.getY() + tall);
        g.setColour(bright);
        g.fillPath(p);
    }

    // o ganho: meia-lua no pé do bloco, no meio do que está à vista, com o valor quando não é o de fábrica
    if (r.getWidth() < 24) return;
    const auto handle = *handleOf(static_cast<size_t>(index), Part::Gain);
    if (near) {
        juce::Path half;
        half.addPieSegment(around(handle, hot == Part::Gain ? 17 : 10), -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, 0);
        g.setColour(bright);
        g.fillPath(half);
    }
    if (hot != Part::Gain && !(changed && o_.showGain)) return;
    const auto text = gainText(c.gain);
    const auto font = theme::narrow(14);
    g.setFont(font);
    const float width = juce::GlyphArrangement::getStringWidth(font, text) + 12;
    const auto badge = juce::Rectangle<float>(width, 20).withCentre({handle.x, handle.y - 22}).toNearestInt().toFloat();
    g.setColour(colour.withAlpha(0.33f));
    g.fillRoundedRectangle(badge, 5);
    g.setColour(juce::Colours::white);
    theme::drawText(g, text, badge, juce::Justification::centred, false);
}
juce::String Playlist::gainText(float gain) {
    if (gain < 0.0000158f) return utf8("-∞dB");
    return juce::String(juce::Decibels::gainToDecibels(gain, -100.0f), 1) + "dB";
}

// ---------------- rolagem ----------------

juce::Rectangle<int> Playlist::thumb(const Areas& a) const {
    const float whole = static_cast<float>(tops_.back()), room = static_cast<float>(a.scroll.getHeight());
    const float size = juce::jlimit(20.0f, juce::jmax(20.0f, room), room * static_cast<float>(a.grid.getHeight()) / juce::jmax(1.0f, whole));
    const float most = juce::jmax(1.0f, whole - static_cast<float>(a.grid.getHeight()));
    return {a.scroll.getX(), a.scroll.getY() + juce::roundToInt((room - size) * juce::jlimit(0.0f, 1.0f, static_cast<float>(top_) / most)), a.scroll.getWidth(), juce::roundToInt(size)};
}
void Playlist::paintScroll(juce::Graphics& g, const Areas& a) {
    const auto whole = a.up.getUnion(a.down);
    if (!g.clipRegionIntersects(whole)) return;
    g.setColour(kEdge);
    g.fillRect(whole);
    timeline::paintTrack(g, a.scroll);
    timeline::drawSmall(g, a.up, a.up.contains(mouse_));
    timeline::drawChevron(g, a.up, 0, -1);
    timeline::drawSmall(g, a.down, a.down.contains(mouse_));
    timeline::drawChevron(g, a.down, 0, 1);
    timeline::paintThumb(g, thumb(a), drag_.what == Drag::Scroll || thumb(a).contains(mouse_));
}

// ---------------- o que anda ----------------

void Playlist::paintPlayhead(juce::Graphics& g, const Areas& a) {
    if (!song_ || !o_.precise || (playhead_ < 0 && start_ <= 0)) return; // sem o indicador preciso, quem mostra é a coluna acesa (em paintGrid)
    const int x = juce::roundToInt(xFor(playhead_ >= 0 ? playhead_ : start_));
    if (x < a.grid.getX() - 30 || x > a.grid.getRight() + 30) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.grid);
    timeline::paintLine(g, a.grid, x, position());
}
float Playlist::thinnest() const { return 0.25f * stepWidth_ >= 24 ? 0.25f : stepWidth_ >= 6 ? 1.0f : 0.0f; }
juce::Range<float> Playlist::column() const {
    if (o_.precise || !song_) return {};
    const float at = playhead_ >= 0 ? playhead_ : start_, bar = static_cast<float>(project_.meterAt(at).meter.barSteps());
    const bool beats = static_cast<float>(project_.meterAt(at).meter.beatSteps()) * stepWidth_ >= 5;
    return timeline::columnAt(timeline::cutsOf([this](double step) { return project_.meterAt(step); }, juce::jmax(0.0f, at - bar), at + 2 * bar, thinnest(), beats), at);
}

void Playlist::paintGesture(juce::Graphics& g, const Areas& a) {
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.grid);
    const auto box = juce::Rectangle<int>(drag_.from, drag_.now);
    switch (drag_.what) {
        case Drag::Box: timeline::paintBox(g, box, timeline::kPicking); break;
        case Drag::Zoom:
            if (!drag_.still) timeline::paintBox(g, box, timeline::kZooming);
            break;
        case Drag::Lasso:
            g.setColour(timeline::kPicking);
            g.strokePath(drag_.path, juce::PathStrokeType(2));
            break;
        case Drag::Slice: timeline::paintKnife(g, sliceLine(drag_.now, drag_.mods)); break;
        case Drag::Carry: { // onde o conteúdo vai cair
            if (!a.grid.contains(drag_.now) || drag_.before.empty()) break;
            const auto& c = drag_.before.front();
            const auto r = areaOf(c).withTrimmedBottom(1);
            g.setColour(Colour(arrange::shownColour(project_, sourceOf(c))).withAlpha(0.45f));
            g.fillRoundedRectangle(r.toFloat(), 2);
            g.setColour(kPicked);
            g.drawRect(r);
            break;
        }
        default: break;
    }
}

/** Onde a música está: tocando, uma linha que anda; parada, a bandeirinha verde. */
void Playlist::setPlayhead(float step, bool playing) {
    const bool song = step >= 0;
    playing = playing && song;
    const float was = playhead_ >= 0 ? playhead_ : start_, now = song ? step : start_;
    if (std::abs(now - was) * stepWidth_ < 0.5f && playing == playing_ && song == song_) return;
    const auto a = areas();
    const auto strip = [&](float s) { repaint(juce::roundToInt(xFor(s)) - 30, a.ruler.getY(), 61, getHeight() - a.ruler.getY()); };
    const auto lamp = column();
    strip(was);
    if (playing != playing_ || song != song_) repaint();
    playhead_ = playing ? now : -1;
    if (!playing) start_ = now;
    playing_ = playing;
    song_ = song;
    if (column() != lamp) repaint(a.grid);
    if (playing && follow != 0 && drag_.what == Drag::None) { // se a música sai da tela, a grade vai atrás
        const float before = first_;
        if (follow == 2) first_ = now - seen() / 2;
        else if (now < first_ || now >= first_ + seen()) first_ = now;
        clampScroll();
        if (std::abs(before - first_) * stepWidth_ >= 0.5f) repaint();
    }
    strip(now);
    if (o_.map) repaint(a.map);
    if (playing && host.level && (o_.audioLevels || o_.instrumentLevels)) repaint(a.gutter);
}
