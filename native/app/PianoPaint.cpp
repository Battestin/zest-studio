// Piano roll: desenho. Tudo cai em pixels inteiros, para as linhas ficarem finas e nítidas.
#include "PianoRoll.hpp"
#include "Controls.hpp"
#include "Prefs.hpp"
#include "Scales.hpp"
#include "TimeParts.hpp"

using theme::utf8;

namespace {
using juce::Colour;
using timeline::plus;
using timeline::kEdge;

const Colour kChosen(0xffe08080), kMuted(0xffa3b3be), kBoth(0xffbca4bb), kGrouped(0xff93cbc9), kHeld(0xff82c2fa), kChosenGroup(0xffb79ab2), kGhost(0xff4a5a64);

/** As linhas da grade do pattern aberto. */
std::vector<timeline::Cut> cutsOf(const Project& project, float from, float to, float unit, bool beats) {
    return timeline::cutsOf([&](double step) { return project.meterAt(project.pattern(), step); }, from, to, unit, beats);
}
} // namespace

// ---------------- cores das notas ----------------

namespace noteColours {
namespace {
constexpr int kCount = 16;
Colour factory(int i, bool strong) {
    const float hue = std::fmod(128 + 22.5f * static_cast<float>(i), 360.0f) / 360;
    return strong ? Colour::fromHSL(hue, 0.85f, 0.62f, 1.0f) : Colour::fromHSL(hue, 0.36f, 0.72f, 1.0f);
}
std::array<Colour, kCount>& all() {
    static std::array<Colour, kCount> colours = [] {
        std::array<Colour, kCount> list;
        const auto saved = prefs::get("piano.cores");
        for (int i = 0; i < kCount; ++i)
            list[static_cast<size_t>(i)] = i < saved.size() ? Colour(static_cast<juce::uint32>(static_cast<juce::int64>(saved[i]))) : factory(i, false);
        return list;
    }();
    return colours;
}
void save() {
    juce::Array<juce::var> list;
    for (const auto c : all()) list.add(static_cast<juce::int64>(c.getARGB()));
    prefs::set("piano.cores", list);
}
} // namespace

Colour get(int index) { return all()[static_cast<size_t>(juce::jlimit(0, kCount - 1, index))]; }
void set(int index, Colour colour) {
    all()[static_cast<size_t>(juce::jlimit(0, kCount - 1, index))] = colour.withAlpha(1.0f);
    save();
}
void reset(bool strong) {
    for (int i = 0; i < kCount; ++i) all()[static_cast<size_t>(i)] = factory(i, strong);
    save();
}
} // namespace noteColours

/** As cores de uma nota. Tudo sai de uma só: mais clara em cima, mais escura no contorno; a força muda o brilho. */
struct PianoRoll::Inks {
    Colour base, middle;
    bool chosen = false, flat = false;

    Inks(Colour c, float velocity, bool isChosen = false, bool isFlat = false)
        : base(c), middle(isFlat ? c : plus(c, juce::roundToInt(40 * (velocity - tools::kUsual)))), chosen(isChosen), flat(isFlat) {}
    Colour top() const { return plus(middle, flat ? 8 : chosen ? 31 : 36); }
    Colour side() const { return plus(middle, 33); }
    /** O miolo vai do claro ao escuro, sem estourar as cores que já são fortes. */
    Colour body() const { return flat ? middle : shaded([](float v) { return 17 - 0.62f * juce::jmax(0.0f, v - 205); }); }
    Colour foot() const { return flat ? middle : shaded([](float v) { return 2 - 0.06f * juce::jmax(0.0f, v - 165) - 0.22f * juce::jmax(0.0f, v - 200); }); }
    Colour outline() const { return middle.withMultipliedBrightness(0.709f); }
    /** Na faixa de controle, o palito clareia com o valor. */
    Colour stick(float strength) const { return plus(base, -30 + juce::roundToInt(100 * strength)); }
    Colour dot() const { return plus(base, -70); }
    Colour letters() const { return middle.withMultipliedBrightness(0.46f); }

private:
    template <typename Fn> Colour shaded(Fn&& by) const {
        const auto of = [&](juce::uint8 v) { return juce::roundToInt(by(static_cast<float>(v))); };
        return plus(middle, of(middle.getRed()), of(middle.getGreen()), of(middle.getBlue()));
    }
};

/** O mouse está segurando notas? */
bool PianoRoll::holding() const { return drag_.what == Drag::Move || drag_.what == Drag::Right || drag_.what == Drag::Left || drag_.what == Drag::Both; }
/** Debaixo do mouse, um grupo inteiro muda de cor; mais ainda enquanto o botão está apertado. */
PianoRoll::Inks PianoRoll::inksFor(size_t i) const {
    const auto& n = notes()[i];
    const bool chosen = isChosen(i);
    const int under = holding() ? drag_.note : hovered_;
    const bool near = under >= 0 && under < static_cast<int>(notes().size()) && n.group != 0 && notes()[static_cast<size_t>(under)].group == n.group;
    if (n.muted) return {chosen ? kBoth : kMuted, n.velocity, chosen};
    if (chosen) return {near && !holding() ? kChosenGroup : kChosen, n.velocity, true};
    return {!near ? noteColours::get(n.colour) : holding() ? kHeld : kGrouped, n.velocity};
}

// ---------------- a tela ----------------

void PianoRoll::paint(juce::Graphics& g) {
    g.fillAll(theme::ground(*this));
    if (project_.channels.empty() || project_.patterns.empty()) return;
    const auto a = areas();
    paintGrid(g, a);
    paintKeys(g, a);
    paintLane(g, a);
    paintRuler(g, a);
    paintMap(g, a);
    paintCorner(g, a);
    paintScroll(g, a);
    g.setColour(kEdge); // os riscos escuros entre as partes
    g.fillRect(kKeysWidth - 1, 0, 1, a.grid.getBottom());
    g.fillRect(0, a.keys.getY() - 1, kKeysWidth, 1);
    g.fillRect(0, a.keys.getY() - 6, 1, a.keys.getBottom() - a.keys.getY() + 6);
    g.fillRect(0, a.grid.getBottom(), getWidth(), 1);
    g.fillRect(getWidth() - 1, 0, 1, a.grid.getBottom());
    g.fillRect(a.grid.getRight(), 0, 1, a.grid.getBottom());
    if (!a.lane.isEmpty()) g.drawRect(kKeysWidth - 1, a.lane.getY() - 1, getWidth() - kKeysWidth + 1, a.lane.getHeight() + 2);
    paintPlayhead(g, a);
    paintGesture(g, a);
    paintGhostPanel(g, a);
}

/** O canto verde: a cor das notas novas e, na direita, os sinais de portamento e de slide. */
void PianoRoll::paintCorner(juce::Graphics& g, const Areas& a) {
    if (!g.clipRegionIntersects(a.corner)) return;
    const auto colour = noteColours::get(colour_);
    const float right = static_cast<float>(kKeysWidth) - 1, bottom = static_cast<float>(a.corner.getBottom()) - 1;
    const auto shape = [&](float in) {
        juce::Path p;
        p.startNewSubPath(1 + in, bottom - in);
        p.lineTo(1 + in, bottom - 5);
        p.lineTo(16 + in, 6);
        p.quadraticTo(19 + in, 1 + in, 25 + in, 1 + in);
        p.lineTo(right - in, 1 + in);
        p.lineTo(right - in, bottom - in);
        p.closeSubPath();
        return p;
    };
    g.setColour(kEdge);
    g.strokePath(shape(-0.5f), juce::PathStrokeType(1.4f));
    g.setColour(plus(colour, 24));
    g.fillPath(shape(0));
    g.setColour(plus(colour, -14));
    g.fillPath(shape(1));
    const auto sign = [&](bool on) { g.setColour(on ? Colour(0xff20382a).interpolatedWith(colour, 0.1f) : colour.withMultipliedBrightness(0.69f)); };
    juce::Path bend;
    bend.startNewSubPath(58, 16);
    bend.lineTo(60.5f, 16);
    bend.cubicTo(65, 16, 63, 9, 67, 9);
    bend.lineTo(69, 9);
    sign(porta_);
    g.strokePath(bend, juce::PathStrokeType(2.0f));
    juce::Path slope;
    slope.addTriangle(56, bottom - 6, 66, bottom - 6, 66, bottom - 15.5f);
    sign(slide_);
    g.fillPath(slope);
}

// ---------------- miniatura e régua ----------------

float PianoRoll::mapX(const Areas& a, float step) const {
    return static_cast<float>(a.map.getX()) + 1 + step / juce::jmax(1.0f, total()) * static_cast<float>(a.map.getWidth() - 2);
}
juce::Range<float> PianoRoll::mapView(const Areas& a) const { return {mapX(a, first_), juce::jmin(static_cast<float>(a.map.getRight()), mapX(a, first_ + seen()))}; }

void PianoRoll::paintMap(juce::Graphics& g, const Areas& a) {
    const auto whole = a.left.getUnion(a.size).withTop(0).withBottom(a.map.getBottom());
    if (!g.clipRegionIntersects(whole)) return;
    const auto hot = [this](juce::Rectangle<int> r) { return r.contains(mouse_); };
    g.setColour(kEdge);
    g.fillRect(kKeysWidth, 0, getWidth() - kKeysWidth, a.map.getBottom());
    g.setColour(timeline::kTrack);
    g.fillRect(a.map);
    timeline::drawSmall(g, a.left, hot(a.left));
    timeline::drawChevron(g, a.left, -1, 0);
    timeline::drawSmall(g, a.right, hot(a.right));
    timeline::drawChevron(g, a.right, 1, 0);
    timeline::drawSizer(g, a.size, hot(a.size), juce::jmax(3, row_ / 6)); // a altura das linhas
    const auto view = mapView(a);
    const auto box = juce::Rectangle<float>(view.getStart(), 1, view.getLength(), static_cast<float>(a.map.getHeight()) - 2).toNearestInt();
    g.setColour(Colour(0xff4f5d64));
    g.fillRect(box);
    g.setColour(timeline::kRim);
    g.drawRect(box);
    if (!o_.map) return;

    int low = edit::kKeys, high = -1;
    for (const auto& n : notes())
        if (n.channel == channel() || ghostShown(n.channel)) low = juce::jmin(low, n.key), high = juce::jmax(high, n.key);
    const float room = static_cast<float>(a.map.getHeight()) - 4, unit = juce::jmin(3.0f, room / static_cast<float>(juce::jmax(1, high - low + 1)));
    const float middle = static_cast<float>(a.map.getHeight()) / 2, centre = static_cast<float>(low + high) / 2;
    const auto mark = [&](const zest::Note& n, Colour colour) {
        const float x = mapX(a, n.start), h = juce::jlimit(1.0f, 3.0f, unit);
        g.setColour(colour);
        g.fillRect(x, middle - (static_cast<float>(n.key) - centre) * unit - h / 2, juce::jmax(2.0f, mapX(a, n.start + n.length) - x), h);
    };
    for (const auto& n : ghosts()) mark(n, Colour(0xff7f9099));
    for (size_t i = 0; i < notes().size(); ++i) {
        const auto& n = notes()[i];
        if (n.channel != channel()) continue;
        const bool inside = n.start + n.length > first_ && n.start < first_ + seen();
        mark(n, isChosen(i) ? Colour(0xffffb0b0) : inside ? Colour(0xffedfff7) : Colour(0xff8db594));
    }
    if (o_.mapMarkers)
        for (const auto& m : project_.pattern().markers) timeline::paintMapMarker(g, juce::roundToInt(mapX(a, m.step)), m.kind);
    timeline::paintMapLine(g, a.map.withTrimmedTop(1).withTrimmedBottom(1).withX(0), juce::roundToInt(mapX(a, playhead_)) - 1, position());
}

void PianoRoll::paintRuler(juce::Graphics& g, const Areas& a) {
    const auto area = a.ruler.getUnion(a.flags.isEmpty() ? a.ruler : a.flags).withBottom(a.corner.getBottom());
    if (!g.clipRegionIntersects(area)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(area);
    const int top = area.getY();
    timeline::paintRuler(g, area, timeChosen() ? juce::Range<int>(juce::roundToInt(xFor(from_)), juce::roundToInt(xFor(to_))) : juce::Range<int>());

    timeline::paintNumbers(g, area, cutsOf(project_, first_, first_ + seen() + 1, 0, false), [this](float step) { return xFor(step); },
                           static_cast<float>(project_.meterAt(project_.pattern(), first_).meter.barSteps()) * stepWidth_, Colour(timeChosen() ? 0xffa9b4b9 : 0xff9aa6ad));
    paintFlags(g, a);

    timeline::paintPosition(g, juce::roundToInt(xFor(playing_ && playhead_ >= 0 ? playhead_ : start_)), top + 2, position());
}

juce::Rectangle<int> PianoRoll::flagArea(size_t marker) const {
    const auto a = areas();
    if (a.flags.isEmpty() || marker >= project_.pattern().markers.size()) return {};
    const auto& m = project_.pattern().markers[marker];
    return {juce::roundToInt(xFor(m.step)) + 1, a.flags.getY() + 1, timeline::tagWidth(m.kind, markerText(m)), a.flags.getHeight() - 1};
}
juce::String PianoRoll::loopText() const {
    const auto& p = project_.pattern();
    const auto part = [](const char* text) { return i18n::tr("Volta") + ": " + i18n::tr(theme::utf8(text)); };
    switch (project_.loopPoint(p, channel())) {
        case Pattern::DontLoop: return i18n::tr("Sem volta");
        case Pattern::NextStep: return part("Passo");
        case Pattern::NextBeat: return part("Tempo¦batida");
        case Pattern::NextBar: return part("Compasso");
        default: return i18n::tr("Volta") + ": " + lengthText(project_.loopPoint(p, channel()));
    }
}
juce::Rectangle<int> PianoRoll::loopFlag() const {
    const auto a = areas();
    if (a.flags.isEmpty() || project_.pattern().loop == Pattern::NoLoop) return {};
    const float width = timeline::tagLine(loopText()).width() + 21;
    return {juce::roundToInt(xFor(project_.loopOf(project_.pattern(), channel()))) + 1, a.flags.getY() + 1, juce::roundToInt(width), a.flags.getHeight() - 1};
}
/** Os marcadores e, no fim da volta de um canal que repete, a etiqueta dela. */
void PianoRoll::paintFlags(juce::Graphics& g, const Areas& a) {
    if (a.flags.isEmpty()) return;
    const auto& list = project_.pattern().markers;
    for (size_t i = 0; i < list.size(); ++i) {
        const auto r = flagArea(i);
        if (r.getRight() < a.flags.getX() || r.getX() > a.flags.getRight()) continue;
        const bool chosen = timeChosen() && list[i].step > from_ - 0.001f && list[i].step < to_ - 0.001f;
        timeline::paintMarker(g, r, list[i].kind, markerText(list[i]), r.contains(mouse_), chosen);
    }
    const auto loop = loopFlag();
    if (loop.isEmpty()) return;
    timeline::paintTag(g, loop, loop.contains(mouse_), false);
    const bool on = project_.loopPoint(project_.pattern(), channel()) != Pattern::DontLoop;
    theme::drawIcon(g, "undo", loop.withWidth(11).toFloat(), on ? theme::green : Colour(0xffc5d1d8), 10);
    g.setColour(Colour(0xffc5d1d8));
    timeline::paintTagText(g, loop.withTrimmedLeft(11), loopText());
}

// ---------------- teclado ----------------

bool PianoRoll::sounding(int key) const {
    if (key == heard_) return true;
    if (!playing_ || playhead_ < 0) return false;
    for (const auto& n : notes())
        if (n.channel == channel() && n.key == key && !n.muted && playhead_ >= n.start && playhead_ < n.start + n.length) return true;
    return false;
}
/** A letra dos nomes das teclas e das notas: maiúsculas de 8 px, menores nas linhas baixas e maiores nas muito altas. */
static float labelSize(int row) { return row < 10 ? 8.4f : row < 12 ? 9.8f : row < 64 ? 11.2f : 16.8f; }
/** A base de um nome desses no meio de uma altura. */
static float labelBase(float top, float height, const juce::Font& letters) { return std::floor(top + (height + letters.getHeightInPoints() * 0.711f) / 2 + 0.3f); }

juce::String PianoRoll::keyLabel(int key) const {
    const auto& names = project_.channels[static_cast<size_t>(channel())].keyNames;
    if (const auto found = names.find(key); found != names.end()) return found->second;
    const int tone = key % 12;
    const bool black = juce::MidiMessage::isMidiNoteBlack(key);
    const auto s = scale();
    switch (o_.labels) {
        case 0: return {};
        case 2: if (tone != (s.scale >= 0 ? s.root : 0)) return {}; break;
        case 3: if (s.scale >= 0 && !scales::contains(s.scale, s.root, key)) return {}; break;
        default: break;
    }
    if (black && o_.whiteOnly && !(o_.labels == 2 && s.scale >= 0)) return {};
    return noteName(key);
}

void PianoRoll::paintKeys(juce::Graphics& g, const Areas& a) {
    if (!g.clipRegionIntersects(a.keys)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.keys);
    const auto area = a.keys.withTrimmedLeft(1).withTrimmedRight(1);
    const auto across = [&](juce::uint32 from, juce::uint32 to) {
        g.setGradientFill({Colour(from), static_cast<float>(area.getX()), 0, Colour(to), static_cast<float>(area.getRight()), 0, false});
    };
    const bool light = o_.keyboard <= 2;
    if (light) across(0xffbcc0c7, 0xffe9edf4);
    else across(0xff373e43, 0xff545c62);
    g.fillRect(area);
    const int high = keyAt(area.getY()), low = keyAt(area.getBottom());
    for (int key = juce::jmin(edit::kKeys - 1, high + 1); key >= juce::jmax(0, low - 1); --key) paintKey(g, key, {area.getX(), yFor(key), area.getWidth(), row_}, sounding(key));
    if (light) {
        g.setColour(Colour(0xff7c8087));
        g.fillRect(area.getRight() - 1, area.getY(), 1, area.getHeight());
    }
}
/** `row` começa no risco que separa a linha da de cima. */
void PianoRoll::paintKey(juce::Graphics& g, int key, juce::Rectangle<int> row, bool lit) {
    const int tone = key % 12;
    const bool black = juce::MidiMessage::isMidiNoteBlack(key), light = o_.keyboard <= 2, wide = o_.keyboard == 2;
    const auto across = [&](juce::Rectangle<int> r, Colour from, Colour to) {
        g.setGradientFill({from, static_cast<float>(row.getX()), 0, to, static_cast<float>(row.getRight()), 0, false});
        g.fillRect(r);
    };
    const auto face = row.withTrimmedTop(1);
    const int length = 45; // das teclas pretas
    if (light) {
        if (tone == 0) {
            across(face, Colour(0xff9b9fa6), Colour(0xffcfd3da));
            if (!wide) across({row.getX() + length, row.getY() - row_ / 2, row.getWidth() - length, row_ / 2 + 1}, Colour(0xff9b9fa6), Colour(0xffcfd3da));
        }
        if (tone == 11 || tone == 4) { // entre si e dó, e entre mi e fá, há um risco fino
            g.setColour(juce::Colours::black.withAlpha(0.13f));
            g.fillRect(row.withHeight(1));
        } else if (o_.keyboard == 0 && !black) {
            g.setColour(juce::Colours::black.withAlpha(0.1f));
            g.fillRect(row.withHeight(1).withTrimmedLeft(tone == 0 || tone == 5 ? length : 0));
        }
        if (black) {
            const auto r = row.translated(0, 1).withWidth(wide ? row.getWidth() : length);
            across(r, Colour(0xff292a2c), Colour(wide ? 0xff5a5b5d : 0xff64656a));
            if (o_.keyboard == 0) { // com relevo
                g.setColour(Colour(0xff6c6f73));
                g.drawRect(r.reduced(1).withTrimmedLeft(1), 1);
                g.setColour(Colour(0xff1c1d1f));
                g.drawRect(r, 1);
            }
        }
    } else {
        if (black && o_.keyboard == 3) across(face, Colour(0xff2f353a), Colour(0xff474e54));
        g.setColour(juce::Colours::black.withAlpha(tone == 11 ? 0.28f : o_.keyboard == 3 ? 0.12f : 0.0f));
        g.fillRect(row.withHeight(1));
    }
    if (lit && black && light) {
        const auto r = row.translated(0, 1).withWidth(wide ? row.getWidth() : length);
        g.setGradientFill({Colour(0xffd95c01), static_cast<float>(r.getX()), 0, Colour(0xfffd7f25), static_cast<float>(r.getRight()), 0, false});
        g.fillRect(r);
        g.setColour(juce::Colours::black.withAlpha(0.19f));
        g.fillRect(r.withHeight(1));
    } else if (lit) { // a tecla branca acende inteira, também atrás das pretas vizinhas
        const Colour from(light && tone == 0 ? 0xffc08549 : 0xffdda266), to(light && tone == 0 ? 0xffeeb377 : 0xffffd195);
        across(face, from, to);
        if (light && !wide) {
            const auto side = row.withTrimmedLeft(length).withHeight(row_ / 2);
            if (juce::MidiMessage::isMidiNoteBlack(key + 1)) across(side.withY(row.getY() - row_ / 2 + 1), from, to);
            if (juce::MidiMessage::isMidiNoteBlack(key - 1)) across(side.withY(row.getBottom()), from, to);
        }
    }
    const auto label = keyLabel(key);
    if (label.isEmpty() || row_ < 8) return;
    const auto letters = theme::labels(labelSize(row_));
    const bool dark = light && (!black || lit), list = o_.keyboard == 4;
    const int left = row.getX() + 5, right = black && light && !wide ? row.getX() + length - 5 : row.getRight() - 2;
    // com só as tônicas escritas, o nome do dó fica no meio da tecla inteira, que sobe por trás do dó sustenido
    const int up = light && !wide && tone == 0 && o_.labels == 2 ? row_ / 4 : 0;
    g.setColour(!dark ? Colour(0xffabafaf) : tone == 0 ? Colour(0xff374146) : Colour(0xff616b71));
    const auto shown = theme::Lines::start(letters, label, static_cast<float>(right - left));
    shown.draw(g, list ? static_cast<float>(left) : static_cast<float>(right) - shown.width(), labelBase(static_cast<float>(row.getY() + 1 - up), static_cast<float>(row_ - 1), letters));
}

// ---------------- grade ----------------

/** As linhas finas acompanham o encaixe: sem um tamanho escolhido, uma por passo. */
float PianoRoll::unit() const {
    auto kind = snap_ == snap::Main ? snap::main() : snap_;
    const auto meter = project_.meterOf(project_.pattern());
    if (kind == snap::Bar) return 0;
    if (kind < snap::Step6 || kind > snap::Bar) kind = snap::Step;
    const float size = snap::size(kind, stepWidth_, meter.beatSteps(), meter.barSteps());
    return size * stepWidth_ >= 5 ? size : 1 * stepWidth_ >= 5 ? 1.0f : 0.0f;
}
std::vector<PianoRoll::Span> PianoRoll::spans(float from, float to) const {
    std::vector<float> flips; // onde o tom troca
    if (o_.segments == 4) {
        for (const auto& m : project_.pattern().markers) flips.push_back(m.step);
    } else if (o_.segments > 0) {
        for (const auto& cut : cutsOf(project_, 0, to, 0, o_.segments == 1))
            if (cut.step > 0 && (o_.segments != 3 || cut.bar % 4 == 1)) flips.push_back(cut.step);
    }
    std::vector<float> edges{from, to};
    const auto add = [&](float at) { if (at > from && at < to) edges.push_back(at); };
    for (const float at : flips) add(at);
    if (timeChosen()) add(from_), add(to_);
    for (const auto& m : project_.pattern().markers)
        if (m.kind == Marker::Key) add(m.step);
    std::sort(edges.begin(), edges.end());
    std::vector<Span> list;
    for (size_t i = 0; i + 1 < edges.size(); ++i) {
        const float middle = (edges[i] + edges[i + 1]) / 2;
        const auto before = std::count_if(flips.begin(), flips.end(), [middle](float at) { return at <= middle; });
        const auto [root, highlight] = highlightAt(middle);
        list.push_back({edges[i], edges[i + 1], before % 2 == 1, timeChosen() && middle > from_ && middle < to_, root, highlight});
    }
    return list;
}

/** As linhas das teclas e as divisões do tempo; na faixa de controle (`keys` falso) há uma linha só, com as marcas do nível. */
void PianoRoll::paintLines(juce::Graphics& g, juce::Rectangle<int> area, bool keys) {
    const auto clip = g.getClipBounds().getIntersection(area);
    if (clip.isEmpty()) return;
    const auto by = [this](int rank) { return timeline::shadeOf(rank, o_.contrast, o_.invert); };
    std::vector<juce::Rectangle<int>> dark; // as linhas mais escuras: teclas pretas ou fora da escala
    juce::RectangleList<int> marks;          // os riscos deitados
    juce::RectangleList<int> strong;         // e o de cada oitava
    const auto row = [&](int y, int height) { return juce::Rectangle<int>(area.getX(), y, area.getWidth(), height); };
    const auto rowsOf = [&](const Span& span) {
        dark.clear();
        marks.clear();
        strong.clear();
        const auto s = scale(span.from);
        for (int key = juce::jmin(edit::kKeys - 1, keyAt(clip.getY())); key >= juce::jmax(0, keyAt(clip.getBottom())); --key) {
            const int y = yFor(key);
            const bool out = s.scale >= 0 ? !scales::contains(s.scale, s.root, key) : span.highlight == 1 && juce::MidiMessage::isMidiNoteBlack(key);
            if (out && o_.helpers) dark.push_back(row(y + 1, row_ - 1));
            if (row_ >= 5) (key % 12 == (s.scale >= 0 ? (s.root + 11) % 12 : 11) ? strong : marks).addWithoutMerging(row(y, 1));
        }
    };
    if (!keys) {
        const int count = level_ == kRepeatLevel ? static_cast<int>(std::size(kRepeats)) - 1 : 4;
        for (int i = 0; i <= count; ++i)
            if (const int y = juce::roundToInt(std::floor(yOfLevel(static_cast<float>(i) / static_cast<float>(count)))); y > area.getY() && y < area.getBottom() - 1) marks.addWithoutMerging(row(y, 1));
    }
    const float from = juce::jmax(first_, stepAt(static_cast<float>(clip.getX()) - 1)), to = stepAt(static_cast<float>(clip.getRight()) + 1);
    const auto cuts = cutsOf(project_, from, to, unit(), snap_ != snap::Bar && 4 * stepWidth_ >= 5);
    std::pair<int, int> now{-1, -1}; // o tom das linhas já preparadas
    for (const auto& span : spans(from, to)) {
        if (keys && now != std::pair(span.root, span.highlight)) {
            rowsOf(span);
            now = {span.root, span.highlight};
        }
        const int left = juce::jmax(clip.getX(), juce::roundToInt(xFor(span.from))), right = juce::jmin(clip.getRight(), juce::roundToInt(xFor(span.to)));
        const auto cut = juce::Rectangle<int>(left, clip.getY(), right - left, clip.getHeight());
        if (cut.isEmpty()) continue;
        auto light = plus(o_.colour, span.odd ? -6 : 0);
        if (span.chosen) light = plus(light, 16, 6, 6);
        const auto shade = plus(light, -6);
        g.setColour(light);
        g.fillRect(cut);
        g.setColour(shade);
        for (const auto& r : dark) g.fillRect(r.getIntersection(cut));
        g.setColour(plus(light, by(0)));
        for (const auto& r : marks) g.fillRect(r.getIntersection(cut));
        g.setColour(plus(light, by(0) - 2));
        for (const auto& r : strong) g.fillRect(r.getIntersection(cut));
        for (int rank = 0; rank <= 2; ++rank) {
            juce::RectangleList<int> lines, over;
            for (const auto& line : cuts) {
                const int x = juce::roundToInt(xFor(line.step));
                if (line.rank != rank || x < left || x >= right) continue;
                lines.addWithoutMerging({x, cut.getY(), 1, cut.getHeight()});
                for (const auto& r : dark)
                    if (const auto piece = r.withX(x).withWidth(1).getIntersection(cut); !piece.isEmpty()) over.addWithoutMerging(piece);
            }
            g.setColour(plus(light, by(rank)));
            g.fillRectList(lines);
            g.setColour(plus(shade, by(rank)));
            g.fillRectList(over);
        }
    }
    if (const auto lit = column(); !lit.isEmpty())
        timeline::paintColumn(g, juce::Rectangle<int>::leftTopRightBottom(juce::roundToInt(xFor(lit.getStart())), clip.getY(), juce::roundToInt(xFor(lit.getEnd())), clip.getBottom()).getIntersection(clip), playing_);
}
juce::Range<float> PianoRoll::column() const {
    if (o_.precise || position().away || project_.patterns.empty()) return {};
    const float at = playhead_ >= 0 ? playhead_ : start_, bar = static_cast<float>(project_.meterOf(project_.pattern()).barSteps());
    return timeline::columnAt(cutsOf(project_, juce::jmax(0.0f, at - bar), at + 2 * bar, unit(), snap_ != snap::Bar && 4 * stepWidth_ >= 5), at);
}

void PianoRoll::paintGrid(juce::Graphics& g, const Areas& a) {
    if (!g.clipRegionIntersects(a.grid)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.grid);
    paintLines(g, a.grid, true);
    if (holding()) { // da nota mais alta à mais baixa que o mouse segura
        juce::Range<int> band;
        for (const auto i : drag_.moving)
            if (i < notes().size()) {
                const auto r = noteArea(notes()[i]);
                band = band.isEmpty() ? r.getVerticalRange() : band.getUnionWith(r.getVerticalRange());
            }
        g.setColour(juce::Colours::white.withAlpha(0.02f));
        g.fillRect(a.grid.withTop(band.getStart()).withBottom(band.getEnd()));
    }
    if (const auto file = prefs::get("piano.imagem").toString(); file != backdropFile_) {
        backdropFile_ = file;
        backdrop_ = file.isEmpty() ? juce::Image() : juce::ImageFileFormat::loadFrom(juce::File(file));
    }
    if (backdrop_.isValid()) {
        g.setOpacity(0.35f);
        g.drawImage(backdrop_, a.grid.toFloat(), juce::RectanglePlacement::fillDestination);
        g.setOpacity(1);
    }
    if (o_.wave) paintWave(g, a.grid);
    if (guides_) {
        g.setColour(Colour(0xffd05050).withAlpha(0.7f));
        for (const float at : guides_(first_, first_ + seen())) g.fillRect(juce::roundToInt(xFor(at)), a.grid.getY(), 1, a.grid.getHeight());
    }
    paintOutside(g);
    for (const auto& n : ghosts()) {
        const auto r = noteArea(n);
        g.setColour(kGhost);
        g.fillRect(r.reduced(0, 1).withTrimmedRight(1));
        g.setColour(kGhost.brighter(0.12f));
        g.drawRect(r.reduced(0, 1).withTrimmedRight(1));
    }
    paintRepeats(g);
    const auto clip = g.getClipBounds();
    for (const bool chosen : {false, true}) // as escolhidas ficam por cima
        for (size_t i = 0; i < notes().size(); ++i)
            if (notes()[i].channel == channel() && isChosen(i) == chosen && clip.intersects(noteArea(notes()[i]).expanded(1))) paintNote(g, notes()[i], inksFor(i));
    if (const auto handle = stretchHandle(); handle.x >= 0) {
        const auto c = handle.toFloat();
        juce::Path p;
        p.addTriangle(c.x - 7.5f, c.y, c.x - 3, c.y - 4.5f, c.x - 3, c.y + 4.5f);
        p.addTriangle(c.x + 7.5f, c.y, c.x + 3, c.y - 4.5f, c.x + 3, c.y + 4.5f);
        p.addRectangle(c.x - 3, c.y - 1.2f, 6, 2.4f);
        g.setColour(juce::Rectangle<int>(18, 14).withCentre(handle).contains(mouse_) ? Colour(0xffe08080) : Colour(0xff70808a));
        g.fillPath(p);
    }
    if (o_.chordName && selection_.size() > 1) {
        const auto name = edit::chordName(notes(), selection_);
        juce::Rectangle<int> around;
        for (const auto i : selection_) around = around.isEmpty() ? noteArea(notes()[i]) : around.getUnion(noteArea(notes()[i]));
        g.setFont(theme::font(11));
        g.setColour(theme::text.withAlpha(0.85f));
        theme::drawText(g, name, around.getX(), juce::jmax(a.grid.getY(), around.getY() - 17), 220, 15, juce::Justification::centredLeft, false);
    }
    g.setColour(juce::Colours::black.withAlpha(0.055f)); // a sombra das bordas
    g.fillRect(a.grid.withWidth(1).translated(1, 0));
    g.fillRect(a.grid.withLeft(a.grid.getRight() - 2));
    g.setColour(juce::Colours::black.withAlpha(0.14f));
    g.fillRect(a.grid.withLeft(a.grid.getRight() - 1));
}

void PianoRoll::paintWave(juce::Graphics& g, juce::Rectangle<int> grid) {
    if (wave_ == nullptr || wave_->left.empty()) return;
    const double perStep = 15.0 / project_.tempo * wave_->rate; // amostras
    const auto middle = static_cast<float>(grid.getCentreY()), half = static_cast<float>(grid.getHeight()) * 0.3f;
    const auto clip = g.getClipBounds().getIntersection(grid);
    g.setColour(Colour(0xff7f95a2).withAlpha(0.45f));
    for (int x = clip.getX(); x < clip.getRight(); ++x) {
        const auto from = static_cast<juce::int64>(stepAt(static_cast<float>(x)) * perStep), to = static_cast<juce::int64>(stepAt(static_cast<float>(x + 1)) * perStep);
        const auto size = static_cast<juce::int64>(wave_->left.size());
        if (from < 0 || from >= size) continue;
        float low = 0, high = 0;
        const auto stride = juce::jmax<juce::int64>(1, (to - from) / 64);
        for (auto i = from; i < juce::jmin(to, size); i += stride) low = juce::jmin(low, wave_->left[static_cast<size_t>(i)]), high = juce::jmax(high, wave_->left[static_cast<size_t>(i)]);
        g.fillRect(static_cast<float>(x), middle - high * half, 1.0f, juce::jmax(1.0f, (high - low) * half));
    }
}

// ---------------- notas ----------------

/** Da linha do começo até a linha do fim, sem o risco entre as teclas. */
juce::Rectangle<int> PianoRoll::noteArea(const zest::Note& n) const {
    const int left = juce::roundToInt(xFor(n.start)), right = juce::roundToInt(xFor(n.start + n.length));
    return {left, yFor(n.key) + 1, juce::jmax(3, right - left), juce::jmax(2, row_ - 1)};
}

void PianoRoll::paintNote(juce::Graphics& g, const zest::Note& n, const Inks& k) {
    const auto r = noteArea(n);
    const int x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    if (h < 6 || w < 5) { // de longe, só um bloquinho
        g.setColour(k.middle);
        g.fillRect(r);
        return;
    }
    if (o_.shadow) {
        g.setColour(juce::Colours::black.withAlpha(0.3f));
        g.fillRect(x + 2, y + h, w - 1, 2);
        g.fillRect(x + w, y + 2, 2, h);
    }
    if (o_.rounded) {
        const auto f = r.toFloat();
        const float radius = juce::jmin(6.0f, f.getHeight() * 0.4f, f.getWidth() * 0.4f);
        g.setColour(k.outline());
        g.fillRoundedRectangle(f, radius);
        g.setGradientFill({k.top(), 0, f.getY() + 1, k.foot(), 0, f.getBottom() - 1, false});
        g.fillRoundedRectangle(f.reduced(1), radius - 1);
        g.setGradientFill({k.body(), 0, f.getY() + 2, k.foot(), 0, f.getBottom() - 1, false});
        g.fillRoundedRectangle(f.reduced(2, 2), juce::jmax(0.0f, radius - 2));
    } else {
        if (row_ >= 5) { // o risco das linhas escurece junto da nota
            g.setColour(juce::Colours::black.withAlpha(0.14f));
            g.fillRect(x + 1, y - 1, w - 1, 1);
            g.fillRect(x + 1, y + h, w - 1, 1);
        }
        g.setColour(k.outline());
        g.fillRect(x + 1, y, w - 2, 1);
        g.fillRect(x + 1, y + h - 1, w - 2, 1);
        g.fillRect(x, y + 1, 1, h - 2);
        g.fillRect(x + w - 1, y + 1, 1, h - 2);
        const auto top = static_cast<float>(y) + 1, bottom = static_cast<float>(y + h) - 1;
        if (k.flat) g.setColour(k.middle);
        else g.setGradientFill({k.side(), 0, top, plus(k.middle, 5), 0, bottom, false});
        g.fillRect(x + 1, y + 1, w - 2, h - 2);
        if (w > 6) {
            if (!k.flat) g.setGradientFill({k.body(), 0, top + 1, k.foot(), 0, bottom - 1, false});
            g.fillRect(x + 2, y + 2, w - 4, h - 4);
        }
        g.setColour(k.top());
        g.fillRect(x + 1, y + 1, w - 2, 1);
        g.setColour(k.middle);
        g.fillRect(x + 1, y + h - 2, w - 2, 1);
    }
    paintDetails(g, n, k, r);
}

/** O que vai escrito na nota: a repetição, os sinais de slide e de portamento, o nome e, em linhas altas, os seis níveis. */
void PianoRoll::paintDetails(juce::Graphics& g, const zest::Note& n, const Inks& k, juce::Rectangle<int> r) {
    const auto f = r.toFloat();
    if (n.repeat > 0 && n.repeat * stepWidth_ >= 3) {
        g.setColour(k.outline().withAlpha(0.7f));
        for (float at = n.repeat; at < n.length - 0.001f; at += n.repeat) g.fillRect(juce::roundToInt(xFor(n.start + at)), r.getY() + 1, 1, r.getHeight() - 2);
    }
    const float name = juce::jmin(17.0f, f.getHeight()); // a altura da linha do nome
    float right = f.getRight() - 3;
    if (r.getWidth() >= 14 && r.getHeight() >= 9) {
        g.setColour(k.outline());
        if (n.slide) {
            juce::Path p;
            p.addTriangle(right, f.getY() + name - 4, right, f.getY() + 4, right - 9, f.getY() + name - 4);
            g.fillPath(p);
            right -= 12;
        } else if (n.porta) {
            juce::Path p;
            const float t = f.getY() + 5, b = f.getY() + name - 5;
            p.startNewSubPath(right - 10, b);
            p.lineTo(right - 8, b);
            p.cubicTo(right - 4, b, right - 6, t, right - 2, t);
            p.lineTo(right, t);
            g.strokePath(p, juce::PathStrokeType(1.6f));
            right -= 13;
        }
    }
    // o nome fica à vista mesmo com o começo da nota fora da tela
    const float left = (o_.keepLabels ? juce::jmax(f.getX(), static_cast<float>(kKeysWidth)) : f.getX()) + 1;
    if (row_ >= 11) {
        const auto letters = theme::labels(labelSize(row_));
        const auto shown = theme::Lines::get(letters, noteName(n.key), theme::Line::kLoose);
        g.setColour(k.letters());
        if (shown.width() <= right - left) shown.draw(g, left, labelBase(f.getY(), name, letters));
    }
    if (r.getHeight() < 26 || r.getWidth() < 20) return;
    const float x = f.getX() + 2, width = f.getWidth() - 4;
    const auto bar = [&](int level, float y, float height) {
        const float v = level < tools::kLevels ? tools::levelOf(n, level) : laneValue(n);
        const bool centred = level != tools::Velocity && level != tools::Release && level != kRepeatLevel;
        const float zero = centred ? 0.5f : 0.0f;
        g.setColour(k.middle);
        g.fillRect(x, y, width, height);
        g.setColour(k.middle.withMultipliedBrightness(0.66f));
        g.fillRect(x + juce::jmin(zero, v) * width, y, juce::jmax(centred ? 1.0f : 0.0f, std::abs(v - zero) * width), height);
    };
    if (r.getHeight() < 44) { // só o que a faixa de controle mostra
        bar(level_, f.getBottom() - 8, 6);
        return;
    }
    // os seis níveis, um embaixo do outro; o da faixa de controle fica mais alto
    const float room = f.getHeight() - name - 2, one = (room - 10) / (level_ < tools::kLevels ? 7.5f : 6.0f);
    float y = f.getY() + name;
    for (int i = 0; i < tools::kLevels; ++i) {
        const float height = i == level_ ? one * 2.5f : one;
        bar(i, y, height);
        y += height + 2;
    }
}

/** Notas deste canal que outros patterns tocam ao mesmo tempo na Playlist: só o contorno. */
void PianoRoll::paintOutside(juce::Graphics& g) {
    if (!o_.ghosts) return;
    const auto clip = g.getClipBounds();
    for (const auto& n : outside_) {
        const auto r = noteArea(n);
        if (!clip.intersects(r)) continue;
        g.setColour(kGhost.brighter(0.15f));
        g.drawRect(r.reduced(0, 1).withTrimmedRight(1));
    }
}
/** As voltas de um canal que repete, apagadas até o fim do pattern. */
void PianoRoll::paintRepeats(juce::Graphics& g) {
    const auto& p = project_.pattern();
    const float turn = project_.loopOf(p, channel());
    if (turn <= 0) return;
    const float whole = project_.lengthOf(p);
    const Inks dim(Colour(0xff586a5f), tools::kUsual, false, true);
    const auto clip = g.getClipBounds();
    for (const auto& n : p.notes) {
        if (n.channel != channel() || n.muted || n.start >= turn) continue;
        for (float at = n.start + turn; at < whole - 0.001f; at += turn) {
            auto copy = n;
            copy.start = at;
            copy.length = juce::jmin(copy.length, whole - at);
            if (clip.intersects(noteArea(copy))) paintNote(g, copy, dim);
        }
    }
}

/** A alça ↔ que estica todas as notas escolhidas, à direita delas. */
juce::Point<int> PianoRoll::stretchHandle() const {
    if (selection_.size() < 2 || drag_.what == Drag::Box || drag_.what == Drag::Lasso) return {-1, -1};
    juce::Rectangle<int> around;
    for (const auto i : selection_) around = around.isEmpty() ? noteArea(notes()[i]) : around.getUnion(noteArea(notes()[i]));
    return {around.getRight() + 30, around.getCentreY()};
}

// ---------------- faixa de controle ----------------

void PianoRoll::paintLane(juce::Graphics& g, const Areas& a) {
    if (g.clipRegionIntersects(a.splitter)) {
        g.setColour(theme::ground(*this));
        g.fillRect(a.splitter.withTrimmedLeft(1).withTrimmedRight(1));
        g.setColour(Colour(a.splitter.contains(mouse_) ? 0xff8a959b : 0xff2e373c));
        for (int i = 0; i < 5; ++i) g.fillRect(a.splitter.getWidth() / 2 - 8 + 4 * i, a.splitter.getY() + 3, 2, 2);
    }
    if (a.lane.isEmpty()) return;
    static const char* const kNames[] = {"Pan", "Força¦faixa", "Soltura", "Mod X", "Mod Y", "Afinação¦faixa", "Repetição¦faixa"};
    const auto face = theme::medium(12.6f, 1.05f);
    if (g.clipRegionIntersects(a.control)) {
        const bool hot = a.control.contains(mouse_);
        g.setColour(levelsOpen_ ? theme::accent : hot ? juce::Colours::white : Colour(0xffd5dde2));
        theme::drawWords(g, face, i18n::tr("Controle"), static_cast<float>(a.control.getRight()) - 11.4f, a.lane.getY() + 15, juce::Justification::right);
        const auto arrow = a.control.withLeft(a.control.getRight() - 9).toFloat();
        if (levelsOpen_) {
            juce::Path p;
            p.addTriangle(arrow.getCentreX() - 4, arrow.getCentreY() - 2, arrow.getCentreX() + 4, arrow.getCentreY() - 2, arrow.getCentreX(), arrow.getCentreY() + 3);
            g.fillPath(p);
        } else theme::drawIcon(g, "options", arrow, hot ? juce::Colours::white : Colour(0xff929ca1), 10.5f);
    }
    if (!g.clipRegionIntersects(a.lane)) return;
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(a.lane);
    paintLines(g, a.lane, false);
    const bool near = a.lane.contains(mouse_) || a.control.contains(mouse_) || levelsOpen_;
    g.setColour(near ? Colour(0xff7d8c96) : Colour(0xff3f4e58));
    theme::drawWords(g, face, i18n::tr(utf8(kNames[level_])), static_cast<float>(a.lane.getX()) + 7, a.lane.getY() + 14);
    const auto clip = g.getClipBounds();
    for (const bool chosen : {false, true})
        for (size_t i = 0; i < notes().size(); ++i) {
            const auto& n = notes()[i];
            if (n.channel != channel() || isChosen(i) != chosen) continue;
            if (xFor(n.start) - 5 > static_cast<float>(clip.getRight()) || xFor(n.start + n.length) + 5 < static_cast<float>(clip.getX())) continue;
            paintStick(g, n, inksFor(i));
        }
    g.setColour(juce::Colours::black.withAlpha(0.055f));
    g.fillRect(a.lane.withWidth(1).translated(1, 0));
    g.fillRect(a.lane.withLeft(a.lane.getRight() - 2));
    g.setColour(juce::Colours::black.withAlpha(0.14f));
    g.fillRect(a.lane.withLeft(a.lane.getRight() - 1));
}
/** O nível de uma nota: um palito no começo dela, a bolinha no valor e um risco até o fim. */
void PianoRoll::paintStick(juce::Graphics& g, const zest::Note& n, const Inks& k) {
    const auto lane = areas().lane;
    const float v = laneValue(n);
    const bool middle = level_ != tools::Velocity && level_ != tools::Release && level_ != kRepeatLevel;
    const int x = juce::roundToInt(xFor(n.start)), end = juce::roundToInt(xFor(n.start + n.length));
    const int y = juce::jlimit(lane.getY(), lane.getBottom() - 1, juce::roundToInt(yOfLevel(v))), zero = middle ? juce::roundToInt(yOfLevel(0.5f)) : lane.getBottom();
    g.setColour(k.stick(middle ? std::abs(v - 0.5f) * 2 : v));
    if (std::abs(zero - y) > 3) g.fillRect(x - 1, juce::jmin(y, zero) + (y < zero ? 3 : 0), 3, std::abs(zero - y) - 3);
    if (end > x + 3) g.fillRect(x + 3, y, end - x - 3, 1);
    const auto dot = juce::Rectangle<float>(7, 7).withCentre({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f});
    g.fillEllipse(dot);
    g.setColour(k.dot());
    g.fillEllipse(dot.reduced(1.1f));
}

// ---------------- bordas ----------------

juce::Rectangle<int> PianoRoll::thumb(const Areas& a) const {
    const float most = juce::jmax(1.0f, static_cast<float>(edit::kKeys * row_ - a.grid.getHeight()));
    const int size = juce::jmin(32, a.scroll.getHeight());
    return {a.scroll.getX(), a.scroll.getY() + 1 + juce::roundToInt(top_ / most * static_cast<float>(juce::jmax(0, a.scroll.getHeight() - size - 2))), a.scroll.getWidth(), size};
}
void PianoRoll::paintScroll(juce::Graphics& g, const Areas& a) {
    const auto column = a.up.getUnion(a.down);
    if (g.clipRegionIntersects(column)) {
        timeline::paintTrack(g, a.scroll);
        timeline::drawSmall(g, a.up, a.up.contains(mouse_));
        timeline::drawChevron(g, a.up, 0, -1);
        timeline::drawSmall(g, a.down, a.down.contains(mouse_));
        timeline::drawChevron(g, a.down, 0, 1);
        timeline::paintThumb(g, thumb(a), thumb(a).contains(mouse_) || drag_.what == Drag::Scroll);
    }
    if (a.lane.isEmpty()) return;
    timeline::paintTrack(g, {a.zoom.getX(), a.zoom.getBottom() + 1, a.zoom.getWidth(), a.lane.getBottom() - a.zoom.getBottom() - 1});
    timeline::drawSizer(g, a.zoom, a.zoom.contains(mouse_), juce::roundToInt(laneZoom_ * 2) - 1);
}

/** O risco de onde a música está; sem o "Indicador de tempo preciso", ele dá lugar à coluna acesa (em paintLines). */
void PianoRoll::paintPlayhead(juce::Graphics& g, const Areas& a) {
    const auto both = [&](const auto& draw) {
        for (const auto& area : {a.grid, a.lane}) {
            if (area.isEmpty() || !g.clipRegionIntersects(area)) continue;
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(area);
            draw(area);
        }
    };
    if (tool_ == Tool::Playback && a.grid.getUnion(a.lane).contains(mouse_) && drag_.what == Drag::None)
        both([&](juce::Rectangle<int> r) {
            g.setColour(Colour(0xff93a0a8).withAlpha(0.7f));
            g.fillRect(mouse_.x, r.getY(), 1, r.getHeight());
        });
    if (!o_.precise || position().away || (playhead_ < 0 && start_ <= 0)) return; // parada no começo, basta a bandeirinha
    const int x = juce::roundToInt(xFor(playhead_ >= 0 ? playhead_ : start_));
    both([&](juce::Rectangle<int> r) { timeline::paintLine(g, r, x, position()); });
}

/** O que o mouse está fazendo: a caixa de escolher ou de zoom, o laço, a faca, a reta na faixa de controle. */
void PianoRoll::paintGesture(juce::Graphics& g, const Areas& a) {
    const auto box = [&](Colour colour) { timeline::paintBox(g, juce::Rectangle<int>(drag_.from, drag_.now), colour); };
    juce::Graphics::ScopedSaveState state(g);
    if (drag_.what == Drag::Straight) {
        g.reduceClipRegion(a.lane);
        g.setColour(theme::accent);
        g.drawLine(juce::Line<int>(drag_.from, drag_.now).toFloat(), 1.5f);
        return;
    }
    g.reduceClipRegion(a.grid);
    if (drag_.what == Drag::Box) box(timeline::kPicking);
    if (drag_.what == Drag::Zoom) box(timeline::kZooming);
    if (drag_.what == Drag::Lasso) {
        g.setColour(timeline::kPicking);
        g.strokePath(drag_.path, juce::PathStrokeType(1.8f));
    }
    if (drag_.what == Drag::Slice) timeline::paintKnife(g, sliceLine(drag_.now, drag_.mods.isAltDown()));
}

/** Os canais com notas neste pattern, cada um com uma luz que mostra ou esconde as dele. */
void PianoRoll::paintGhostPanel(juce::Graphics& g, const Areas& a) {
    ghostPanel_ = {};
    if (!ghostList_) return;
    std::vector<int> with;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (c != channel() && std::any_of(notes().begin(), notes().end(), [c](const zest::Note& n) { return n.channel == c; })) with.push_back(c);
    constexpr int kLine = 24, kPad = 5;
    const auto font = theme::font(11);
    const auto empty = i18n::tr(utf8("Nenhum outro canal tem notas neste pattern"));
    float wide = with.empty() ? juce::GlyphArrangement::getStringWidth(font, empty) + 16 : 0;
    for (const int c : with) wide = juce::jmax(wide, juce::GlyphArrangement::getStringWidth(font, project_.channels[static_cast<size_t>(c)].name) + 36);
    const int width = juce::roundToInt(wide), height = juce::jmax(1, static_cast<int>(with.size())) * kLine + 2 * kPad;
    ghostPanel_ = {a.grid.getRight() - width - 6, a.grid.getY() + 6, width, height};
    if (!g.clipRegionIntersects(ghostPanel_)) return;
    g.setColour(theme::bar);
    g.fillRoundedRectangle(ghostPanel_.toFloat(), 3);
    g.setColour(theme::line);
    g.drawRoundedRectangle(ghostPanel_.toFloat().reduced(0.5f), 3, 1);
    g.setFont(font);
    if (with.empty()) {
        g.setColour(theme::text);
        theme::drawText(g, empty, ghostPanel_, juce::Justification::centred, false);
        return;
    }
    for (size_t i = 0; i < with.size(); ++i) {
        const auto line = juce::Rectangle<int>(ghostPanel_.getX(), ghostPanel_.getY() + kPad + static_cast<int>(i) * kLine, width, kLine);
        theme::drawLamp(g, {static_cast<float>(line.getX()) + 15, static_cast<float>(line.getCentreY())}, ghostShown(with[i]));
        g.setColour(theme::text);
        theme::drawText(g, project_.channels[static_cast<size_t>(with[i])].name, line.withTrimmedLeft(27), juce::Justification::centredLeft, true);
    }
}
