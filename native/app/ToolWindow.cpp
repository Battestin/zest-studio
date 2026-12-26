#include "ToolWindow.hpp"
#include "Scores.hpp"

using theme::utf8;

namespace {
constexpr const char* kScores = "*.zscore;*.mid;*.midi";
}

ToolWindow::ToolWindow(const ToolHome& home, const char* title, int width, int height, const juce::String& highlight)
    : Dialog(utf8(title), highlight), roll_(home.roll), before_(roll_.notes()), chosen_(roll_.selection()), place_(roll_.place()), resetAt_(kEdge, height - 36, 60, 29), acceptAt_(width - 67, height - 36, 60, 29), changed_(home.changed),
      alive_(&roll_), full_(height), edits_(roll_.services().edits ? roll_.services().edits() : 0) {
    setSize(width, height);
    if (page()) {
        setBare();
        return;
    }
    addAndMakeVisible(reset_);
    addAndMakeVisible(accept_);
    reset_.onClick = [this] {
        restore();
        sync();
        update();
    };
    accept_.onClick = [this] { accept(); };
    onEnter = [this] { accept_.onClick(); };
}
ToolWindow::~ToolWindow() {
    if (alive_ == nullptr || page()) return;
    roll_.setGuides({});
    if (kept_) return;
    roll_.preview(before_, chosen_);
    if (roll_.services().backTo) roll_.services().backTo(edits_);
}

void ToolWindow::accept() {
    setLive(true);
    remember();
    kept_ = true;
    if (!onlyPicks()) roll_.keep(before_);
    dismiss();
}
void ToolWindow::begin() {
    layout();
    sync();
    if (!page()) update();
}
void ToolWindow::setLive(bool live) {
    if (live == live_) return;
    live_ = live;
    update();
}
void ToolWindow::update() {
    if (page()) {
        changed_();
        return;
    }
    if (!live_) {
        roll_.preview(before_, chosen_);
        return;
    }
    auto notes = before_;
    auto chosen = work(notes);
    roll_.preview(std::move(notes), std::move(chosen));
}
void ToolWindow::sync() {
    for (const auto& follow : syncs_) follow();
}
void ToolWindow::onSync(std::function<void()> follow) {
    follow();
    syncs_.push_back(std::move(follow));
}

void ToolWindow::layout() {
    const int up = full_ - getHeight();
    reset_.setBounds(resetAt_.translated(0, -up));
    accept_.setBounds(acceptAt_.translated(0, -up));
}
/** Um quadro dobrado puxa para cima o que está embaixo dele. */
void ToolWindow::arrange() {
    int up = 0;
    for (auto* s : sections_) {
        s->setTopLeftPosition(s->place().getX(), s->place().getY() - up);
        if (s->folded()) up += s->place().getHeight() - s->getHeight();
    }
    setSize(getWidth(), full_ - up);
}

// ---------------- valores ----------------

ToolWindow::Value ToolWindow::percent(float& v, double low, double high) {
    return {[&v] { return v; }, [&v](double x) { v = static_cast<float>(x); }, [](double x) { return juce::String(juce::roundToInt(x * 100)) + "%"; }, low, high};
}
ToolWindow::Value ToolWindow::length(float& v, double low, double high) {
    const auto text = [](double x) { return (x < 0 ? "-" : "") + lengthText(std::abs(x)); };
    return {[&v] { return v; }, [&v](double x) { v = static_cast<float>(x); }, text, low, high, tools::kTick};
}
ToolWindow::Value ToolWindow::oneOf(float& v, std::vector<std::pair<const char*, float>> choices) {
    const auto list = std::make_shared<std::vector<std::pair<const char*, float>>>(std::move(choices));
    const auto at = [list](double x) { return (*list)[static_cast<size_t>(juce::jlimit(0, static_cast<int>(list->size()) - 1, juce::roundToInt(x)))]; };
    const auto now = [&v, list] {
        size_t best = 0;
        for (size_t i = 1; i < list->size(); ++i)
            if (std::abs((*list)[i].second - v) < std::abs((*list)[best].second - v)) best = i;
        return static_cast<double>(best);
    };
    return {now, [&v, at](double x) { v = at(x).second; }, [at](double x) { return utf8(at(x).first); }, 0, static_cast<double>(list->size() - 1), 1};
}
ToolWindow::Value ToolWindow::times(float& v) {
    return oneOf(v, {{"1/8", 0.125f}, {"1/4", 0.25f}, {"1/2", 0.5f}, {"1", 1.0f}, {"2", 2.0f}, {"3", 3.0f}, {"4", 4.0f}});
}

// ---------------- peças ----------------

parts::Section& ToolWindow::section(const char* name, Head head, Area area, bool folds) {
    auto& made = own<Section>(name, head, area, folds && !page());
    addAndMakeVisible(made);
    made.onFold = [this] { arrange(); };
    sections_.push_back(&made);
    return made;
}
void ToolWindow::put(Where where, juce::Component& part, Area area) {
    if (where.section != nullptr) {
        where.section->add(part, area);
        return;
    }
    addAndMakeVisible(part);
    part.setBounds(area);
}

FineSlider& ToolWindow::bind(FineSlider& s, const char* hint, const Value& value) {
    s.setRange(value.low, value.high, value.step);
    s.setValue(value.get(), juce::dontSendNotification);
    s.setDoubleClickReturnValue(true, value.get());
    s.getProperties().set("menu", true);
    s.written = value.text;
    s.hint = [&s, name = utf8(hint), text = value.text] { return i18n::tr(name) + ": " + i18n::tr(text(s.getValue())); };
    s.onValueChange = [this, &s, set = value.set] {
        set(s.getValue());
        update();
    };
    onSync([&s, get = value.get] { s.setValue(get(), juce::dontSendNotification); });
    return s;
}
FineSlider& ToolWindow::dial(Where where, Spot at, int size, juce::uint32 colour, const char* hint, const Value& value, bool middle) {
    auto& s = own<FineSlider>();
    parts::prepareDial(s, at, size, colour);
    if (middle) {
        s.getProperties().set("size", size);
        s.getProperties().set("middle", true);
        s.getProperties().set("tick", true);
    }
    put(where, s, s.getBounds().expanded(middle ? 5 : 0));
    return bind(s, hint, value);
}
FineSlider& ToolWindow::turn(Where where, Spot at, const char* hint, const Value& value, std::initializer_list<double> marks, std::optional<double> home, juce::uint32 colour) {
    auto& s = own<FineSlider>();
    prepareSlider(s);
    s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    parts::setColour(s, "turn", juce::Colour(colour));
    juce::Array<juce::var> list;
    for (const double m : marks) list.add(m);
    s.getProperties().set("marks", list);
    if (home) s.getProperties().set("home", *home);
    s.getProperties().set("size", 26);
    s.getProperties().set("low", 0.0);
    put(where, s, Area(46, 46).withCentre(at));
    return bind(s, hint, value);
}
FineSlider& ToolWindow::fader(Where where, int x, int top, int bottom, int marks, const char* hint, const Value& value, double home) {
    constexpr int kThumb = 22;
    auto& s = own<FineSlider>();
    prepareSlider(s);
    s.setSliderStyle(juce::Slider::LinearVertical);
    s.getProperties().set("console", home);
    s.getProperties().set("marks", marks);
    put(where, s, span(x - kThumb, x + kThumb - 1, top - kThumb, bottom + kThumb));
    return bind(s, hint, value);
}
NumberBox& ToolWindow::number(Where where, Spot at, const char* hint, int low, int high, int& value) {
    auto& b = own<NumberBox>(NumberBox::Style::Light);
    b.setRange(low, high);
    b.hint = [&b, name = utf8(hint)] { return i18n::tr(name) + ": " + juce::String(b.value()); };
    b.onChange = [this, &value](int v) {
        value = v;
        sync();
        update();
    };
    onSync([&b, &value] { b.set(value); });
    put(where, b, {at.x, at.y, 30, 23});
    return b;
}
parts::ListField& ToolWindow::list(Where where, Area area, const char* hint, std::vector<const char*> names, int& value) {
    auto& f = own<parts::ListField>(hint);
    f.fill = [this, names, &value](MenuBuilder& m) {
        for (int i = 0; i < static_cast<int>(names.size()); ++i)
            m.radio(names[static_cast<size_t>(i)], value == i, [this, i, &value] {
                value = i;
                sync();
                update();
            });
    };
    onSync([&f, names, &value] { f.setText(utf8(names[static_cast<size_t>(juce::jlimit(0, static_cast<int>(names.size()) - 1, value))])); });
    put(where, f, area);
    return f;
}
parts::Lamp& ToolWindow::lamp(Where where, Spot at, const char* name, bool& value, bool small, const char* hint, bool before) {
    auto& l = own<parts::Lamp>(name, hint, before);
    l.small = small;
    l.onClick = [this, &value] {
        value = !value;
        sync();
        update();
    };
    onSync([&l, &value] { l.set(value); });
    l.place(at.x, at.y);
    put(where, l, l.getBounds());
    return l;
}
void ToolWindow::seed(Where where, Spot corner, int& value) {
    auto& b = own<parts::SeedButtons>();
    b.onStep = [this, &value](int v) {
        value = v;
        update();
    };
    onSync([&b, &value] { b.value = value; });
    put(where, b, {corner.x, corner.y, parts::SeedButtons::kWidth, parts::SeedButtons::kHeight});
}
void ToolWindow::levels(Where where, int y, std::initializer_list<int> at, tools::Levels& values, bool bothSides, const char* const (&hints)[tools::kLevels]) {
    size_t i = 0;
    for (const int x : at) {
        auto value = percent(values[i], bothSides ? -1 : 0, 1);
        if (bothSides) value.text = [](double v) { return std::abs(v) < 0.005 ? juce::String("Desligado") : juce::String(juce::roundToInt(v * 100)) + "%"; };
        dial(where, {x, y}, kSmall, kLevelInks[i], hints[i], value, bothSides);
        ++i;
    }
}

namespace {
/** Os acordes e as escalas, em duas colunas. */
void fillScales(MenuBuilder& m, int now, const std::function<void(int)>& choose) {
    int group = 1;
    m.header("Acordes");
    for (int i = tools::kNoScale; i < zest::kArpChordCount; ++i) {
        const int next = zest::kArpChords[i].group;
        if (std::abs(next) == 2 && std::abs(group) != 2) m.column().header("Escalas");
        else if (next < 0) m.line();
        group = next;
        m.radio(zest::kArpChords[i].name, i == now, [choose, i] { choose(i); });
    }
}
} // namespace

void ToolWindow::keys(Where where, int y, int& root, int& scale) {
    static const std::vector<const char*> kNotes{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    list(where, {78, y, 34, 24}, "Tônica", kNotes, root);
    auto& f = own<parts::ListField>("Escala");
    f.plain = true;
    f.fill = [this, &scale](MenuBuilder& m) {
        fillScales(m, scale, [this, &scale](int chosen) {
            scale = chosen;
            sync();
            update();
        });
    };
    onSync([&f, &scale] { f.setText(utf8(zest::kArpChords[scale].name)); });
    put(where, f, {114, y, 120, 24});
}

void ToolWindow::motif(const char* name, int nameAt, int buttonsAt, tools::Motif& value, const std::vector<tools::Motif>& ready, const char* folder) {
    auto& row = section("", Head::None, 28, 56);
    row.label(name, nameAt < 65 ? 13 : 15, 42, juce::Justification::centredLeft);
    auto& shown = own<Dialog::Text>(juce::String(), juce::Justification::centredLeft, 11.4f);
    shown.alpha = 0.72f;
    put(&row, shown, {nameAt, 32, buttonsAt - nameAt - 4, 20});
    onSync([&shown, &value] { shown.set(value.name); });
    const auto choose = [this, &value](const tools::Motif& motif) {
        value = motif;
        sync();
        update();
    };
    const auto load = [this, choose](const juce::File& file) {
        tools::Motif read{file.getFileNameWithoutExtension(), {}};
        const auto result = scores::load(file, 0, read.notes);
        if (result.wasOk() && !read.notes.empty()) choose(read);
        else if (roll_.onMessage) roll_.onMessage(result.failed() ? result.getErrorMessage() : utf8("Este arquivo não tem notas."));
    };
    auto& open = own<juce::TextButton>();
    parts::prepareButton(open, "", "folder", "Abrir um modelo guardado", 15);
    open.getProperties().set("dark", "light");
    open.onClick = [this, load] {
        const auto safe = juce::Component::SafePointer<ToolWindow>(this);
        if (roll_.services().open) roll_.services().open("Abrir modelo", kScores, [safe, load](const juce::File& file) { if (safe != nullptr) load(file); });
    };
    put(&row, open, {buttonsAt, 31, 32, 23});
    auto& more = own<juce::TextButton>();
    parts::prepareButton(more, "", "listarrow", "Modelos", 13);
    more.getProperties().set("dark", "light");
    more.onClick = [this, &more, &value, &ready, choose, load, folder] {
        MenuBuilder m;
        for (const auto& motif : ready) m.radio(motif.name, motif.name == value.name, [choose, &motif] { choose(motif); });
        const auto mine = roll_.services().folder.getChildFile(folder).findChildFiles(juce::File::findFiles, false, kScores);
        if (!mine.isEmpty()) m.header("Meus modelos");
        for (const auto& file : mine) m.radio(file.getFileNameWithoutExtension(), file.getFileNameWithoutExtension() == value.name, [load, file] { load(file); });
        m.show(&more);
    };
    put(&row, more, {buttonsAt + 32, 31, 20, 23});
}
