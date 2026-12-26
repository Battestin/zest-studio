#include "ChannelRack.hpp"
#include "Ask.hpp"
#include "Arrange.hpp"
#include "ClipArt.hpp"
#include "FloatingPanel.hpp"
#include "LoopMenu.hpp"
#include "Prefs.hpp"

using theme::utf8;

namespace {
const juce::Colour kGraph(0xff50cbe9),
    kSelected(0xffa8e03c);

juce::String percent(double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; }
void toolIcon(juce::Button& b, const char* icon, const char* tip, float size = 14) {
    b.getProperties().set("icon", icon);
    b.getProperties().set("flat", true);
    b.getProperties().set("iconsize", size);
    b.setTooltip(i18n::tr(utf8(tip)));
    b.setWantsKeyboardFocus(false);
}
constexpr int kBeforeTools = 5 - 28; // a moldura da janela menos o lugar onde as ferramentas da esquerda começam na barra
void tint(juce::Button& b, juce::Colour colour) { b.getProperties().set("tint", static_cast<juce::int64>(colour.getARGB())); }
} // namespace

// ---------------- editor de gráficos ----------------

/** Uma barra por passo para cada ajuste das notas. Abre embaixo da linha do canal e pode passar da janela. */
class ChannelRack::Graph final : public juce::Component, public juce::TooltipClient {
public:
    enum Kind { Key, Velocity, Release, Fine, Pan, ModX, ModY, Shift, Repeat, Chance, kKinds };
    explicit Graph(ChannelRack& rack) : rack_(rack) { setWantsKeyboardFocus(false); }

    static constexpr int kArea = 216, kTabs = 23;
    void place() {
        juce::Component* host = &rack_;
        if (auto* panel = rack_.findParentComponentOfClass<FloatingPanel>(); panel != nullptr && panel->getParentComponent() != nullptr) host = panel->getParentComponent();
        if (getParentComponent() != host) host->addAndMakeVisible(this);
        const int c = rack_.project_.currentChannel;
        rack_.reveal(c);
        const auto row = host->getLocalArea(&rack_, rack_.preview(c));
        const int height = kArea + kTabs;
        // sem espaço embaixo, abre em cima da linha
        const int y = row.getBottom() + height <= host->getHeight() || row.getY() < height ? row.getBottom() : row.getY() - height;
        setBounds(row.getX(), y, juce::jmax(290, row.getWidth()), height);
        toFront(false);
    }

    void paint(juce::Graphics& g) override {
        const auto& project = rack_.project_;
        const int c = project.currentChannel, first = rack_.firstStep(), group = rack_.group();
        g.fillAll(juce::Colour(0xff34454f));
        for (int s = 0; s * kStep < getWidth(); ++s) {
            const int step = first + s;
            if ((step / group) % 2 == 0) {
                g.setColour(juce::Colour(0xff2f3f49));
                g.fillRect(s * kStep, 0, kStep, kArea);
            }
            g.setColour(step % group == 0 ? juce::Colour(0xff17242c) : juce::Colour(0xff283841));
            g.fillRect(s * kStep, 0, 1, kArea);
        }
        g.setColour(juce::Colour(0xff283841));
        for (int i = 1; i < 4; ++i) g.fillRect(0, kArea * i / 4, getWidth(), 1);
        for (const auto& n : project.pattern().notes) {
            if (n.channel != c || n.muted) continue;
            const int x = (static_cast<int>(n.start) - first) * kStep;
            if (x < 0 || x >= getWidth()) continue;
            const float y = static_cast<float>(kArea) * (1 - get(n)), base = static_cast<float>(kArea) * (centred() ? 0.5f : 1.0f);
            g.setColour(kGraph);
            g.fillRect(static_cast<float>(x), juce::jmin(y, base - 2), static_cast<float>(kStep - 1), juce::jmax(2.0f, std::abs(base - y)));
        }
        // as abas, separadas por riscos inclinados
        g.setGradientFill({juce::Colour(0xff454f55), 0, kArea, juce::Colour(0xff3b4449), 0, static_cast<float>(getHeight()), false});
        g.fillRect(0, kArea, getWidth(), kTabs);
        for (int k = 0; k < kKinds; ++k) {
            const auto tab = tabArea(k);
            const bool on = kind_ == k;
            g.setColour(on ? kGraph : juce::Colour(0xffb9c4ca));
            g.setFont(theme::medium(11.2f));
            theme::drawText(g, i18n::tr(utf8(names()[k])), tab, juce::Justification::centred, false);
            g.setColour(juce::Colour(0xff252c30));
            const auto edge = tab.toFloat();
            if (k + 1 < kKinds) g.drawLine(edge.getRight() + 4, edge.getY(), edge.getRight() - 4, edge.getBottom(), 1.0f);
        }
        g.setColour(juce::Colour(0xff252c30));
        g.fillRect(0, kArea, getWidth(), 1);
        g.drawRect(getLocalBounds());
    }
    void mouseDown(const juce::MouseEvent& e) override {
        drawing_ = e.y < kArea;
        if (!drawing_) {
            for (int k = 0; k < kKinds; ++k)
                if (tabArea(k).contains(e.getPosition())) kind_ = k;
            repaint();
            return;
        }
        rack_.checkpoint();
        before_ = rack_.project_.pattern().notes;
        mouseDrag(e);
    }
    /** Arrastar desenha; com Ctrl, todas as barras acompanham; com o direito, faz uma rampa; com Alt, volta ao padrão. */
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!drawing_) return;
        const auto stepOf = [&](int x) { return rack_.firstStep() + juce::jlimit(0, juce::jmax(0, getWidth() - 1), x) / kStep; };
        const auto valueOf = [](int y) { return 1 - juce::jlimit(0.0f, 1.0f, static_cast<float>(y) / static_cast<float>(kArea)); };
        const int step = stepOf(e.x), from = stepOf(e.getMouseDownX());
        const float value = valueOf(e.y), start = valueOf(e.getMouseDownY());
        auto& notes = rack_.project_.pattern().notes;
        const bool ramp = e.mods.isPopupMenu(), all = e.mods.isCtrlDown() || e.mods.isCommandDown();
        if (ramp || all) notes = before_; // a cada movimento, a conta sai do que havia antes
        float moved = 0;
        if (all)
            for (const auto& n : notes)
                if (mine(n) && static_cast<int>(n.start) == from) moved = value - get(n);
        for (auto& n : notes) {
            const int at = static_cast<int>(n.start);
            if (!mine(n)) continue;
            const bool step1 = rack_.project_.isStep(n);
            if (all) put(n, juce::jlimit(0.0f, 1.0f, get(n) + moved));
            else if (ramp && at >= juce::jmin(from, step) && at <= juce::jmax(from, step))
                put(n, from == step ? value : start + (value - start) * static_cast<float>(at - from) / static_cast<float>(step - from));
            else if (!ramp && at == step) {
                if (e.mods.isAltDown()) reset(n);
                else put(n, value);
            }
            n.step = n.step || step1; // continua sendo um passo, mesmo em outra altura ou atrasado
        }
        rack_.notesChanged();
        repaint();
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override { rack_.mouseWheelMove(e.getEventRelativeTo(&rack_), wheel); }
    juce::String getTooltip() override {
        const auto p = getMouseXYRelative();
        const int step = rack_.firstStep() + p.x / kStep;
        for (const auto& n : rack_.project_.pattern().notes)
            if (p.y < kArea && mine(n) && static_cast<int>(n.start) == step) return i18n::tr(utf8(names()[kind_])) + ": " + describe(n);
        return i18n::tr(utf8("Editor de gráficos"));
    }

private:
    static const char* const* names() {
        static const char* const list[kKinds] = {"Nota", "Força", "Soltar", "Fino", "Pan", "X", "Y", "Atraso", "Rep", "Chance"};
        return list;
    }
    bool mine(const zest::Note& n) const { return n.channel == rack_.project_.currentChannel && !n.muted; }
    juce::Rectangle<int> tabArea(int k) const {
        const auto width = [](int i) { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::medium(11.2f), i18n::tr(utf8(names()[i])))); };
        int total = 0, x = 0;
        for (int i = 0; i < kKinds; ++i) total += width(i);
        const int gap = juce::jmax(2, (getWidth() - total) / kKinds);
        for (int i = 0; i < k; ++i) x += width(i) + gap;
        return {x, kArea, width(k) + gap, kTabs};
    }
    int base() const { return defaultKey(rack_.project_.channels[static_cast<size_t>(rack_.project_.currentChannel)].config); }
    bool centred() const { return kind_ == Key || kind_ == Fine || kind_ == Pan || kind_ == ModX || kind_ == ModY || kind_ == Release; }
    float get(const zest::Note& n) const {
        switch (kind_) {
            case Key: return juce::jlimit(0.0f, 1.0f, static_cast<float>(n.key - base() + 24) / 48.0f);
            case Velocity: return n.velocity;
            case Release: return n.release;
            case Fine: return (n.fine / zest::kMostFine + 1) / 2;
            case Pan: return (n.pan + 1) / 2;
            case ModX: return (n.modX + 1) / 2;
            case ModY: return (n.modY + 1) / 2;
            case Shift: return n.start - std::floor(n.start);
            case Repeat: return static_cast<float>(repeatIndex(n.repeat)) / 14.0f;
            default: return n.chance;
        }
    }
    void put(zest::Note& n, float v) const {
        const float both = std::abs(v - 0.5f) < 0.015f ? 0.0f : v * 2 - 1; // o meio "gruda"
        switch (kind_) {
            case Key: n.key = juce::jlimit(0, edit::kKeys - 1, base() - 24 + juce::roundToInt(v * 48)); break;
            case Velocity: n.velocity = v; break;
            case Release: n.release = std::abs(v - 0.5f) < 0.015f ? 0.5f : v; break;
            case Fine: n.fine = both * zest::kMostFine; break;
            case Pan: n.pan = both; break;
            case ModX: n.modX = both; break;
            case ModY: n.modY = both; break;
            case Shift: n.start = std::floor(n.start) + juce::jmin(0.98f, v); break;
            case Repeat: n.repeat = kRepeats[juce::jlimit(0, 14, juce::roundToInt(v * 14))].steps; break;
            default: n.chance = v; break;
        }
    }
    void reset(zest::Note& n) const {
        switch (kind_) {
            case Velocity: n.velocity = zest::Note{}.velocity; break;
            case Shift: n.start = std::floor(n.start); break;
            case Repeat: n.repeat = 0; break;
            case Chance: n.chance = 1; break;
            default: put(n, 0.5f); break; // as que têm o padrão no meio
        }
    }
    juce::String describe(const zest::Note& n) const {
        static const char* const keys[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        switch (kind_) {
            case Key: return juce::String(keys[n.key % 12]) + juce::String(n.key / 12);
            case Fine: return centsText(n.fine);
            case Pan: return sideText(n.pan);
            case ModX: return percent(n.modX);
            case ModY: return percent(n.modY);
            case Repeat: return i18n::tr(utf8(kRepeats[repeatIndex(n.repeat)].name));
            default: return percent(get(n));
        }
    }
    ChannelRack& rack_;
    int kind_ = Velocity;
    bool drawing_ = false;
    std::vector<zest::Note> before_;
};

// ---------------- montagem ----------------

namespace {
/** Na caixa da repetição, arrastar para cima passa por ---, Compasso, Tempo, Passo, 1, 2, 3... */
int orderOf(int point) { return point > 0 ? point + 3 : point == Pattern::DontLoop ? 0 : 4 + point; }
int pointAt(int order) { return order > 3 ? order - 3 : order == 0 ? static_cast<int>(Pattern::DontLoop) : order - 4; }
constexpr int kNameWidth = 82;
} // namespace

ChannelRack::ChannelRack(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    overview_ = prefs::flag("rack.passos", true);

    // à esquerda do título: ritmo pronto, filtro e a alça da largura
    toolIcon(starter_, "starter", "Ritmo pronto: escolha um estilo e ele preenche o pattern", 16);
    tint(starter_, juce::Colour(0xffffbc40));
    starter_.onClick = [this] {
        MenuBuilder m;
        m.header("Ritmo pronto");
        for (const auto& style : rack::styles()) m.item(utf8(style.name), [this, &style] { change([&] { rack::startBeat(project_, style); }, true); });
        m.show(&starter_);
    };
    filter_.setTooltip(i18n::tr("Filtro dos canais (PgUp/PgDn)"));
    filter_.setWantsKeyboardFocus(false);
    filter_.onChange = [this] {
        const int id = filter_.getSelectedId();
        shownFilter_ = id == 1 ? "*" : id == 2 ? juce::String() : id == 3 ? "clipes" : "g:" + filter_.getText();
        down_.setStart(0);
        refresh();
    };
    filter_.onMenu = [this] { filterMenu(); };
    filter_.getProperties().set("menu", true);
    grip_.setTooltip(i18n::tr(utf8("Arraste para mudar a largura dos botões dos canais")));
    grip_.onStart = [this] { widthBefore_ = columns().width; };
    grip_.onMove = [this](int by) {
        prefs::set("rack.largura", juce::jlimit(kNameWidth, 4 * kNameWidth, widthBefore_ + by));
        refresh();
    };
    for (juce::Component* c : {static_cast<juce::Component*>(&starter_), static_cast<juce::Component*>(&filter_), static_cast<juce::Component*>(&grip_)})
        left_.addAndMakeVisible(c);
    left_.layout = [this](juce::Rectangle<int> r) { // o filtro fica em cima da coluna dos nomes
        const auto cols = columns();
        const int name = juce::jmax(103, cols.name) + kBeforeTools;
        starter_.setBounds(4, r.getCentreY() - 10, 21, 21);
        filter_.setBounds(name - 1, r.getCentreY() - 11, cols.width + 1, 23);
        grip_.setBounds(name + cols.width + 8, 2, 14, 20);
    };
    left_.setInterceptsMouseClicks(false, true);

    // à direita: swing, tamanho, repetição, gráficos e passos
    swing_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    prepareSlider(swing_);
    swing_.getProperties().set("bar", true);
    swing_.setRange(0.0, 1.0, 0.01);
    swing_.setDoubleClickReturnValue(true, 0.0);
    tagMidi(swing_, MidiLink::MasterSwing);
    swing_.hint = [this] { return i18n::tr("Swing geral") + ": " + percent(swing_.getValue()); };
    swing_.onDragStart = [this] { checkpoint(); };
    swing_.onValueChange = [this] {
        project_.swing = static_cast<float>(swing_.getValue());
        notesChanged();
    };
    length_.setRange(0, kRackSteps);
    length_.label = [](int steps) { return steps == 0 ? juce::String("---") : juce::String(steps); };
    length_.hint = [this] {
        const int steps = project_.pattern().steps;
        return i18n::tr("Tamanho do pattern") + (steps == 0 ? juce::String() : ": " + juce::String(steps) + i18n::tr(" passos"));
    };
    length_.onStart = [this] { checkpoint(); };
    length_.onChange = [this](int steps) {
        project_.pattern().steps = steps;
        notesChanged();
        refresh();
    };
    length_.onMenu = [this] {
        MenuBuilder m;
        const int bar = project_.meterOf(project_.pattern()).barSteps();
        m.header("Mudar para").item(utf8("Automático"), [this] { length_.change(0); }).line();
        for (const int bars : {1, 2, 4, 8, 16, 32})
            m.item(juce::String(bars) + (bars == 1 ? " compasso" : " compassos"), [this, bars, bar] { length_.change(bars * bar); });
        m.show(&length_);
    };
    toolIcon(loopTool_, "loop", "Repetição", 16);
    tint(loopTool_, theme::green);
    loopTool_.onClick = [this] { change([this] { looping::toggle(project_.pattern()); }); };
    loopTool_.onMenu = [this] {
        MenuBuilder m;
        looping::fillKinds(m, project_, [this](const std::function<void()>& how) { change(how); }, [this] { refresh(); });
        m.show(&loopTool_);
    };
    toolIcon(graphButton_, "graph", "Editor de gráficos (Ctrl+K)", 16);
    tint(graphButton_, kGraph);
    graphButton_.onClick = [this] { setGraph(!graphOpen()); };
    toolIcon(stepsButton_, "steps", "Passos ou visão do piano roll", 16);
    tint(stepsButton_, juce::Colour(0xffffbe3d));
    stepsButton_.onClick = [this] {
        overview_ = !overview_;
        prefs::set("rack.passos", overview_);
        refresh();
    };
    for (juce::Component* c : {static_cast<juce::Component*>(&swing_), static_cast<juce::Component*>(&length_), static_cast<juce::Component*>(&loopTool_),
                               static_cast<juce::Component*>(&graphButton_), static_cast<juce::Component*>(&stepsButton_)})
        right_.addAndMakeVisible(c);
    right_.layout = [this](juce::Rectangle<int> r) {
        const int y = r.getCentreY();
        swing_.setBounds(0, y - 12, 22, 25);
        length_.setBounds(27, y - 11, 37, 23);
        loopTool_.setBounds(67, y - 10, 21, 21);
        graphButton_.setBounds(90, y - 10, 21, 21);
        stepsButton_.setBounds(113, y - 10, 21, 21);
    };
    right_.setSize(136, 24);
    right_.setInterceptsMouseClicks(false, true);

    // no rodapé: as entradas (microfone e teclado), o + e a rolagem
    toolIcon(mic_, "microphone", "Escolher e ligar o microfone ou outra entrada de áudio. Aceso: clique para desligar.", 14);
    mic_.setButtonText(i18n::tr("Microfone"));
    tint(mic_, theme::accent);
    mic_.onClick = [this] {
        if (mic_.getToggleState()) {
            if (onStopMicrophone) onStopMicrophone();
        } else if (onAddMicrophone) {
            onAddMicrophone();
        }
    };
    toolIcon(midi_, "piano", "Ligar um teclado ou instrumento MIDI (F10)", 14);
    midi_.setButtonText(i18n::tr("Teclado MIDI"));
    midi_.onClick = [this] { if (onMidiKeyboard) onMidiKeyboard(); };
    toolIcon(add_, "plus", "Adicionar um canal", 12);
    add_.onClick = [this] { addMenu(&add_); };
    addAndMakeVisible(add_);
    addAndMakeVisible(mic_);
    addAndMakeVisible(midi_);
    addChildComponent(micLevel_);
    across_.onMove = down_.onMove = [this] { scrolled(); };
    addAndMakeVisible(across_);
    addChildComponent(down_);
    refresh();
}

ChannelRack::~ChannelRack() = default;

ChannelRack::Columns ChannelRack::columns() const {
    const bool selectors = prefs::flag("rack.mixer", true);
    Columns c{};
    c.box = selectors ? 61 : -100;
    c.name = selectors ? 103 : 61;
    c.width = juce::jlimit(kNameWidth, 4 * kNameWidth, prefs::number("rack.largura", kNameWidth));
    c.select = c.name + c.width + 9;
    c.steps = c.select + 18;
    return c;
}
int ChannelRack::tail() const {
    const int loop = project_.pattern().loop;
    return loop == Pattern::LoopAdvanced || prefs::flag("rack.avancado") ? 52 : loop == Pattern::LoopAll ? 33 : 0;
}
/** Passos por grupo na grade: um tempo do compasso, mas nunca menos que quatro. */
int ChannelRack::group() const { return juce::jmax(4, project_.meterOf(project_.pattern()).beatSteps()); }
int ChannelRack::preferredHeight() const { return 2 * kTop + juce::jmax(kRow, listHeight_) + kFoot; }

bool ChannelRack::shows(const ChannelData& c) const {
    if (shownFilter_ == "*") return true;
    if (shownFilter_ == "clipes") return c.clip;
    if (shownFilter_.startsWith("g:")) return c.group.isNotEmpty() && c.group == shownFilter_.substring(2);
    return c.group.isEmpty() && !c.clip;
}

void ChannelRack::showGroup(const juce::String& name) {
    shownFilter_ = "g:" + name;
    refresh();
}

void ChannelRack::loadFilters() {
    juce::StringArray groups(project_.groups);
    bool clips = false;
    for (const auto& c : project_.channels) {
        if (c.group.isNotEmpty()) groups.addIfNotAlreadyThere(c.group);
        clips = clips || c.clip;
    }
    filter_.clear(juce::dontSendNotification);
    filter_.addItem(i18n::tr("Tudo"), 1);
    if (clips) filter_.addItem(i18n::tr(utf8("Clipes de áudio")), 3);
    filter_.addItem(i18n::tr("Sem grupo"), 2);
    for (int i = 0; i < groups.size(); ++i) filter_.addItem(groups[i], 10 + i);
    int id = shownFilter_ == "*" ? 1 : shownFilter_.isEmpty() ? 2 : shownFilter_ == "clipes" && clips ? 3 : 0;
    if (const int at = groups.indexOf(shownFilter_.substring(2)); shownFilter_.startsWith("g:") && at >= 0) id = at + 10;
    if (id == 0) { // o grupo que estava na tela acabou
        shownFilter_ = "*";
        id = 1;
    }
    filter_.setSelectedId(id, juce::dontSendNotification);
}

void ChannelRack::listRows() {
    shown_.clear();
    tops_.assign(project_.channels.size(), -1000);
    int y = 0;
    for (int c = 0; c < count(); ++c) {
        if (!shows(channel(c))) continue;
        shown_.push_back(c);
        tops_[static_cast<size_t>(c)] = y;
        y += channel(c).zipped ? kZipped : kRow;
    }
    listHeight_ = y;
}

int ChannelRack::top(int c) const {
    if (c < 0 || c >= static_cast<int>(tops_.size()) || tops_[static_cast<size_t>(c)] < 0) return -1000;
    return kTop + tops_[static_cast<size_t>(c)] - juce::roundToInt(down_.start());
}
int ChannelRack::channelAt(int y) const {
    if (y >= body().getHeight()) return -1;
    for (const int c : shown_)
        if (const int from = top(c); y >= from && y < from + (channel(c).zipped ? kZipped : kRow)) return c;
    return -1;
}
int ChannelRack::stepAt(int x) const {
    const int from = columns().steps - 1;
    if (x < from || x >= from + visibleSteps() * kStep) return -1;
    const int s = firstStep() + (x - from) / kStep;
    return s < kRackSteps ? s : -1;
}

ChannelRack::Row& ChannelRack::rowOf(int c) {
    reveal(c);
    for (auto* row : rows_)
        if (row->channel == c) return *row;
    jassertfalse;
    return *rows_.getFirst();
}

/** Só as linhas visíveis têm controles de verdade; ao rolar, eles mudam de canal. */
void ChannelRack::layoutRows() {
    const auto cols = columns();
    const bool boxes = tail() > 40, colourful = prefs::flag("rack.colorido");
    const auto& pattern = project_.pattern();
    int used = 0;
    for (const int c : shown_) {
        const int y = top(c);
        if (channel(c).zipped || y + kRow <= 0 || y >= body().getHeight()) continue;
        if (used == rows_.size()) {
            auto* row = rows_.add(new Row());
            for (auto* knob : {&row->pan, &row->volume}) {
                knob->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
                prepareSlider(*knob);
                knob->onDragStart = [this] { checkpoint(); };
                addAndMakeVisible(knob);
            }
            row->pan.setRange(-1.0, 1.0, 0.01);
            row->pan.setDoubleClickReturnValue(true, 0.0);
            row->pan.hint = [row] { return i18n::tr("Pan do canal") + ": " + sideText(row->pan.getValue()); };
            row->volume.setNormalisableRange(rangeOf(0, 1, Law::Gain));
            row->volume.setDoubleClickReturnValue(true, kChannelVolume);
            row->volume.hint = [row] { return i18n::tr("Volume do canal") + ": " + volumeText(zest::volumeKnob(static_cast<float>(row->volume.getValue())), static_cast<float>(row->volume.getValue())); };
            row->pan.onValueChange = [this, row] {
                channel(row->channel).config.pan = static_cast<float>(row->pan.getValue());
                channelsChanged();
            };
            row->volume.onValueChange = [this, row] {
                channel(row->channel).config.volume = static_cast<float>(row->volume.getValue());
                channelsChanged();
            };
            row->insert.label = [](int v) { return v == 0 ? juce::String("---") : juce::String(v); };
            row->insert.hint = [this, row] { return i18n::tr("Canal do mixer") + ": " + project_.insertName(row->insert.value()); };
            row->insert.onStart = [this] { checkpoint(); };
            row->insert.onChange = [this, row](int v) {
                channel(row->channel).config.insert = v;
                project_.strips = juce::jmax(project_.strips, v);
                channelsChanged();
            };
            row->insert.onMenu = [this, row] {
                MenuBuilder m;
                const int own = row->channel, now = channel(own).config.insert;
                const SafePointer<NumberBox> box(&row->insert); // a linha pode sumir com o menu aberto
                m.item(utf8("Voltar ao padrão"), [box] { if (box != nullptr) box->change(0); })
                    .header("Valor")
                    .item("Copiar o valor", [this, now] { copiedInsert_ = now; })
                    .item(i18n::tr("Colar o valor") + (copiedInsert_ < 0 ? juce::String() : "  (" + juce::String(copiedInsert_) + ")"), [this, box] { if (box != nullptr) box->change(copiedInsert_); }, copiedInsert_ >= 0)
                    .item(utf8("Digitar o valor…"), [box] { if (box != nullptr) box->typeIn(); })
                    .line()
                    .item("Ir para um canal livre do mixer", [this, own] { change([&] { if (const int free = rack::freeInsert(project_); free > 0) channel(own).config.insert = free; }); })
                    .sub("Escolher o canal do mixer", [this, own, now](MenuBuilder& s) {
                        for (int i = 0; i <= project_.strips; ++i) {
                            if (i > 0 && i % 33 == 0) s.column();
                            s.radio((i == 0 ? juce::String() : juce::String(i) + "  ") + project_.insertName(i), i == now, [this, own, i] { change([&] { channel(own).config.insert = i; }); });
                        }
                    });
                m.show();
            };
            row->loop.setRange(0, orderOf(kRackSteps));
            row->loop.label = [](int order) {
                static const char* const names[] = {"---", "Compasso", "Tempo¦batida", "Passo"};
                return order > 3 ? juce::String(order - 3) : i18n::tr(utf8(names[order]));
            };
            row->loop.hint = [] { return i18n::tr(utf8("Onde este canal volta ao começo")); };
            row->loop.onStart = [this] { checkpoint(); };
            row->loop.onChange = [this, row](int order) {
                rack::setLoopPoint(project_.pattern(), row->channel, pointAt(order));
                notesChanged();
            };
            row->loop.onMenu = [this, row] { loopMenu(row->channel, &row->loop); };
            addAndMakeVisible(row->insert);
            addChildComponent(row->loop);
        }
        auto* row = rows_[used++];
        row->channel = c;
        const auto& config = channel(c).config;
        tagMidi(row->pan, MidiLink::ChannelPan, c);
        tagMidi(row->volume, MidiLink::ChannelVolume, c);
        row->pan.setValue(config.pan, juce::dontSendNotification);
        row->volume.setValue(config.volume, juce::dontSendNotification);
        row->insert.setRange(0, juce::jmin(zest::kInserts - 1, juce::jmax(project_.strips, config.insert) + 1));
        row->insert.set(config.insert);
        row->insert.setTint(colourful && channel(c).colour != 0 ? juce::Colour(channel(c).colour) : juce::Colour());
        row->loop.set(orderOf(project_.loopPoint(pattern, c)));
        row->loop.setFaded(std::none_of(pattern.notes.begin(), pattern.notes.end(), [c](const zest::Note& n) { return n.channel == c && !n.muted; }));
        const int cy = y + kRow / 2;
        row->pan.setBounds(30 - 8, cy - 8, 16, 16);
        row->volume.setBounds(47 - 8, cy - 8, 16, 16);
        row->insert.setBounds(cols.box, cy - 12, 33, 24);
        row->loop.setBounds(cols.steps + visibleSteps() * kStep + 9, cy - 12, 41, 24);
        row->pan.setVisible(true);
        row->volume.setVisible(true);
        row->insert.setVisible(cols.box > 0);
        row->loop.setVisible(boxes);
    }
    for (int i = used; i < rows_.size(); ++i) {
        auto& row = *rows_[i];
        row.channel = -1;
        for (juce::Component* part : {static_cast<juce::Component*>(&row.pan), static_cast<juce::Component*>(&row.volume),
                                      static_cast<juce::Component*>(&row.insert), static_cast<juce::Component*>(&row.loop)})
            part->setVisible(false);
    }
}

void ChannelRack::reveal(int c) {
    if (c < 0 || c >= count()) return;
    if (!shows(channel(c))) {
        if (!prefs::flag("rack.trocarfiltro", true)) return;
        const auto& group = channel(c).group;
        shownFilter_ = channel(c).clip ? juce::String("clipes") : shownFilter_ == "clipes" ? juce::String("*") : group.isEmpty() ? juce::String() : "g:" + group;
        refresh();
    }
    const int y = top(c), room = body().getHeight() - 2 * kTop;
    if (y < kTop) down_.setStart(down_.start() + y - kTop);
    else if (room >= kRow && y + kRow > kTop + room) down_.setStart(down_.start() + y + kRow - kTop - room);
    layoutRows();
}

void ChannelRack::refresh() {
    const int before = listHeight_;
    loadFilters();
    listRows();
    swing_.setValue(project_.swing, juce::dontSendNotification);
    const auto& p = project_.pattern();
    length_.set(p.steps);
    loopTool_.setToggleState(p.loop != Pattern::NoLoop, juce::dontSendNotification);
    stepsButton_.setToggleState(overview_, juce::dontSendNotification);
    add_.setEnabled(count() < zest::kMaxChannels);
    const int fixed = preferredWidth(0), wider = fixed_ == 0 ? 0 : fixed - fixed_;
    fixed_ = fixed;
    if ((wider != 0 || listHeight_ != before) && onResizeWanted) onResizeWanted(wider);
    resized();
    if (graph_ != nullptr) graph_->repaint();
    repaint();
}

void ChannelRack::resized() {
    const auto cols = columns();
    const auto area = body();
    // a parte de cima fica na barra da janela, mas acompanha a largura dos nomes
    const int left = juce::jmax(103, cols.name) + kBeforeTools + cols.width + 22;
    if (left_.getWidth() != left) {
        left_.setSize(left, 24);
        if (auto* panel = findParentComponentOfClass<FloatingPanel>()) panel->resized();
    } else {
        left_.resized();
    }
    const int foot = area.getBottom(), room = area.getHeight() - 2 * kTop, seen = visibleSteps();
    down_.setRange(juce::jmax(room, listHeight_), room, kRow);
    down_.setVisible(listHeight_ > room + 1);
    down_.setBounds(getWidth() - 11, 2, 10, area.getHeight() - 4);
    across_.setRange(kRackSteps, seen, group());
    across_.setBounds(cols.steps - 14, foot + 13, seen * kStep + 25, 14);
    add_.setBounds(cols.name + cols.width / 2 - 11, foot + 5, 24, 20);
    mic_.setBounds(6, foot + 3, 24, 19);
    midi_.setBounds(33, foot + 3, 24, 19);
    micLevel_.setBounds(8, foot + 22, 20, 2);
    layoutRows();
    if (graph_ != nullptr) graph_->place();
}

void ChannelRack::visibilityChanged() {
    if (graph_ != nullptr && !isShowing()) setGraph(false);
}
void ChannelRack::scrolled() {
    layoutRows();
    if (graph_ != nullptr) graph_->place();
    repaint();
}

juce::Rectangle<int> ChannelRack::cell(int c, int step) const { return {columns().steps + (step - firstStep()) * kStep, top(c) + 5, 13, 20}; }
juce::Rectangle<int> ChannelRack::nameArea(int c) const { return {columns().name, top(c) + 2, columns().width, 26}; }
juce::Rectangle<int> ChannelRack::ledArea(int c) const { return {4, top(c) + 6, 18, 18}; }
juce::Rectangle<int> ChannelRack::selector(int c) const { return {columns().select, top(c) + 2, 8, 26}; }

bool ChannelRack::hasNote(int c, int step) const {
    for (const auto& n : project_.pattern().notes)
        if (n.channel == c && !n.muted && static_cast<int>(n.start) == step) return true;
    return false;
}
bool ChannelRack::inSteps(int c) const { return overview_ && project_.onlySteps(project_.pattern(), c); }

void ChannelRack::setPlayhead(int step) {
    if (step == playhead_) return;
    if (playhead_ < 0 && step >= 0 && prefs::flag("rack.focar")) reveal(project_.currentChannel);
    const auto cols = columns();
    for (const int s : {playhead_, step}) // a coluna que apagou e a que acendeu
        if (s >= firstStep() && s < firstStep() + visibleSteps()) repaint(cols.steps + (s - firstStep()) * kStep - 2, 0, kStep + 2, body().getBottom() + 9);
    playhead_ = step;
}

void ChannelRack::setActivity(const std::function<bool(int)>& sounding) {
    active_.resize(project_.channels.size(), 0);
    for (int c = 0; c < count(); ++c) {
        const char now = sounding(c) ? 1 : 0;
        if (active_[static_cast<size_t>(c)] == now) continue;
        active_[static_cast<size_t>(c)] = now;
        repaint(selector(c));
    }
}

// ---------------- desenho ----------------

const juce::Image& ChannelRack::stepImage(bool on, bool red, float scale) {
    if (std::abs(scale - imageScale_) > 0.001f) {
        for (auto& image : images_) image = {};
        imageScale_ = scale;
    }
    auto& image = images_[(on ? 2 : 0) + (red ? 1 : 0)];
    if (image.isValid()) return image;
    image = juce::Image(juce::Image::ARGB, juce::roundToInt(15 * scale), juce::roundToInt(23 * scale), true);
    juce::Graphics g(image);
    g.addTransform(juce::AffineTransform::scale(scale));
    // de fora para dentro: a borda, uma faixa, um friso claro e a face; cada parte em três alturas (em cima, no meio e embaixo)
    struct Tones { juce::uint32 edge[3], band[4], rim[3], face[3], dash[3], under, gleam[2]; };
    static constexpr Tones kTones[4] = {
        {{0xff464d51, 0xff394145, 0xff2a3236}, {0xff585f63, 0xff4c5256, 0xff353b3e, 0xff2a3135}, {0xff757b7f, 0xff646a6e, 0xff4d5357}, {0xff62686c, 0xff595f63, 0xff4b5155}, {0xff2a3034, 0xff21272b, 0xff1c2226}, 0xff3d4347, {0xff6e7478, 0xff666b6f}},
        {{0xff464d51, 0xff394145, 0xff2a3236}, {0xff66595a, 0xff5a4b4d, 0xff423537, 0xff2c2f33}, {0xff847374, 0xff736263, 0xff5d4c4d}, {0xff726162, 0xff685758, 0xff5b4a4b}, {0xff3b2a2b, 0xff312121, 0xff2c1b1c}, 0xff4d3c3d, {0xff7e6d6e, 0xff756465}},
        {{0xff4f575b, 0xff434b4f, 0xff323a3f}, {0xffaebec7, 0xff94a3ad, 0xff63727b, 0xff3a4449}, {0xffe6f6fe, 0xffc4d4de, 0xff99a9b3}, {0xffc4d4de, 0xffafbfc9, 0xff94a4ae}, {0xff53636d, 0xff40505a, 0xff35454f}, 0xff788892, {0xffdbebf5, 0xffc9d9e3}},
        {{0xff4f575b, 0xff434b4f, 0xff323a3f}, {0xffd2abad, 0xffb99193, 0xff856164, 0xff414045}, {0xfffee1e3, 0xffecc0c2, 0xffc29597}, {0xffebbfc1, 0xffd8abad, 0xffbd9092}, {0xff7c4f51, 0xff6b3e40, 0xff603335}, 0xffa17577, {0xffffd5d7, 0xfff1c4c6}}};
    const auto& t = kTones[(on ? 2 : 0) + (red ? 1 : 0)];
    const auto part = [&](juce::Rectangle<float> r, float radius, std::initializer_list<std::pair<float, juce::uint32>> tones) {
        juce::ColourGradient shade(juce::Colour(tones.begin()->second), 0, 1, juce::Colour((tones.end() - 1)->second), 0, 21, false);
        for (const auto& [row, tone] : tones) shade.addColour((row - 1) / 20, juce::Colour(tone));
        g.setGradientFill(shade);
        g.fillRoundedRectangle(r, radius);
    };
    g.setColour(juce::Colours::black.withAlpha(on ? 0.13f : 0.08f)); // a sombra embaixo
    g.fillRoundedRectangle(juce::Rectangle<float>(1.6f, 5, 11.8f, 18), 3);
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.fillRoundedRectangle(juce::Rectangle<float>(1.4f, 5, 12.2f, 17), 3);
    part({1, 1, 13, 20}, 3.4f, {{1.0f, t.edge[0]}, {5.0f, t.edge[1]}, {17.0f, t.edge[1]}, {20.5f, t.edge[2]}});
    part({2, 1.9f, 11, 18}, 2.8f, {{4.5f, t.band[0]}, {11.5f, t.band[1]}, {17.5f, t.band[2]}, {19.5f, t.band[3]}});
    part({3, 2.15f, 9, 16.6f}, 2, {{3.5f, t.rim[0]}, {12.0f, t.rim[1]}, {17.5f, t.rim[2]}});
    part({4, 4, 7, 15}, 1, {{4.5f, t.face[0]}, {11.5f, t.face[1]}, {18.4f, t.face[2]}, {19.5f, juce::Colour(t.face[2]).interpolatedWith(juce::Colour(t.edge[2]), 0.6f).getARGB()}});
    for (int i = 0; i < 3; ++i) { // o tracinho, com as pontas mais fracas, e o friso logo embaixo dele
        const auto wide = static_cast<float>(7 - 2 * i);
        g.setColour(juce::Colour(t.dash[i]));
        g.fillRect(4.0f + static_cast<float>(i), 6.0f, wide, 1.0f);
        g.setColour(juce::Colour(t.gleam[0]).interpolatedWith(juce::Colour(t.gleam[1]), static_cast<float>(i) * 0.5f));
        g.fillRect(4.0f + static_cast<float>(i), 8.0f, wide, 1.0f);
    }
    g.setColour(juce::Colour(t.under));
    g.fillRect(4.0f, 7.0f, 7.0f, 1.0f);
    return image;
}

/** O botão com o nome de um canal: o relevo e a borda seguem a cor; apertado, ou com a janela aberta, ele afunda. */
static void paintPlate(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, bool sunk) {
    const auto plus = [](juce::Colour c, float by) { return timeline::plus(c, juce::roundToInt(by)); };
    const float light = 0.299f * top.getRed() + 0.587f * top.getGreen() + 0.114f * top.getBlue();
    const auto shade = [&](juce::Rectangle<float> area, float radius, juce::Colour from, juce::Colour to) {
        g.setGradientFill({from, 0, area.getY(), to, 0, area.getBottom(), false});
        g.fillRoundedRectangle(area, radius);
    };
    const float drop = sunk ? 30 + juce::jmax(0.0f, 100 - light) : 28 + juce::jmax(0.0f, 81 - light); // a borda escurece com a cor
    const float fall = sunk ? 4.0f : juce::jlimit(1.0f, 22.0f, (130 - light) * 0.5f);
    if (!sunk) {
        g.setColour(juce::Colours::black.withAlpha(0.04f));
        g.fillRoundedRectangle(r.expanded(1, 0), 3);
        g.setColour(juce::Colours::black.withAlpha(juce::jlimit(0.12f, 0.25f, 0.4f - light * 0.0022f)));
        g.fillRoundedRectangle(r.translated(0, 1), 3);
    }
    shade(r, 2.8f, plus(theme::panel, -drop), plus(theme::panel, -drop - fall));
    const auto foot = plus(top, -0.145f * light);
    if (sunk) {
        shade(r.reduced(1), 2, plus(top, -0.33f * light), plus(foot, -0.2f * light));
        shade(r.reduced(2), 1, plus(top, -0.14f * light), plus(foot, -0.08f * light));
        shade(r.reduced(3), 0.5f, plus(top, -0.1f * light), plus(foot, -0.05f * light));
        return;
    }
    shade(r.reduced(1), 2, plus(top, 0.2f * light), plus(foot, -0.16f * light));
    shade(r.reduced(2), 0.5f, top, foot);
}

/** As notas em miniatura. Por padrão o pattern inteiro cabe na largura à vista; senão, acompanha a rolagem dos passos. */
void ChannelRack::paintPreview(juce::Graphics& g, int c, juce::Rectangle<int> area) {
    const auto& p = project_.pattern();
    int low = 127, high = 0;
    for (const auto& n : p.notes)
        if (n.channel == c) low = juce::jmin(low, n.key), high = juce::jmax(high, n.key);
    const bool whole = prefs::flag("rack.inteiro", true);
    const float length = project_.lengthOf(p), first = whole ? 0 : static_cast<float>(firstStep());
    const float pace = whole ? static_cast<float>(area.getWidth()) / length : static_cast<float>(kStep);
    const auto x = [&](float step) { return static_cast<float>(area.getX()) + (step - first) * pace; };
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(area);
    const float bar = static_cast<float>(project_.meterOf(p).barSteps());
    g.setColour(juce::Colour(0xff384146)); // um compasso sim, outro não
    for (float at = bar; at < length; at += 2 * bar) g.fillRect(x(at), static_cast<float>(area.getY()), bar * pace, static_cast<float>(area.getHeight()));
    if (low > high) return;
    const float tall = juce::jlimit(2.3f, 6.0f, static_cast<float>(area.getHeight()) / static_cast<float>(high - low + 1));
    const float span = static_cast<float>(area.getHeight()) - tall, loop = project_.loopOf(p, c);
    for (const auto& n : p.notes) {
        if (n.channel != c || (loop > 0 && n.start >= loop)) continue;
        const float y = high == low ? static_cast<float>(area.getCentreY()) - tall / 2
                                    : static_cast<float>(area.getY()) + span * static_cast<float>(high - n.key) / static_cast<float>(high - low);
        for (float at = n.start; at < length; at += loop) { // as voltas da repetição, mais apagadas
            const auto ink = juce::Colour(0xff9ed1a5).withAlpha(n.muted ? 0.3f : at > n.start ? 0.45f : 1.0f);
            const float left = std::round(x(at)), wide = juce::jmax(1.0f, std::round(x(at + n.length)) - left);
            g.setColour(ink);
            g.fillRect(left, y, wide, tall);
            if (wide > 2) { // as pontas um pouco mais escuras separam uma nota da outra
                g.setColour(juce::Colour(0xff3f484d).withAlpha(0.18f));
                g.fillRect(left, y, 1.0f, tall);
                g.fillRect(left + wide - 1, y, 1.0f, tall);
            }
            if (loop <= 0) break;
        }
    }
}

void ChannelRack::paintRow(juce::Graphics& g, int c, const Columns& cols, int y) {
    const auto& data = channel(c);
    const auto tone = juce::Colour(colourOf(data));
    if (data.zipped) { // recolhido: um risco com a cor do canal
        const juce::Rectangle<float> r(static_cast<float>(cols.name), static_cast<float>(y) + 1.5f, static_cast<float>(cols.width), 5);
        g.setColour(juce::Colour(0xff39434a));
        g.fillRoundedRectangle(r, 2);
        g.setColour(tone.brighter(c == hot_ ? 0.3f : 0.0f));
        g.fillRoundedRectangle(r.reduced(1), 1.5f);
        return;
    }
    const float cy = static_cast<float>(y) + kRow * 0.5f;
    theme::drawSmallLamp(g, {13, cy}, !data.muted, theme::green, 10);
    if (data.lockMute) theme::drawIcon(g, "lock", {16.0f, cy - 13.0f, 8.0f, 8.0f}, theme::text, 7);

    // o botão com o nome: claro no Sampler, mais escuro nos instrumentos com janela própria e com a janela aberta
    const auto name = nameArea(c).toFloat();
    const bool plain = data.config.type == zest::Instrument::Sampler && !data.isLayer();
    const bool open = isOpen && isOpen(c), lost = plain && data.sample == nullptr && data.sampleName.isNotEmpty();
    auto base = data.colour != 0 ? tone.withMultipliedBrightness(plain ? 1.0f : 0.8f) : juce::Colour(plain ? 0xff5b6469 : 0xff475055);
    if (lost) base = juce::Colour(0xff9c3f3f); // o áudio dele não foi encontrado
    const bool sunk = nameDown_ == c || open;
    paintPlate(g, name, base, sunk);
    const auto tint = timeline::plus(base, -juce::roundToInt(base.getPerceivedBrightness() * 12)); // a cor atrás da letra
    const auto ink = tint.getLightness() > 0.62f ? juce::Colour(0xff1b2226) : clipart::inkOver(tint, 0.54f);
    const bool left = prefs::flag("rack.nomeaesquerda");
    auto room = name.reduced(4.25f, 0);
    if (data.receive.isNotEmpty()) theme::drawIcon(g, "lock", room.removeFromLeft(10), ink, 8);
    if (data.icon.isNotEmpty()) {
        theme::drawIcon(g, data.icon, juce::Rectangle<float>(18, 18).withCentre({name.getRight() - 12, name.getCentreY() + (sunk ? 1.0f : 0.0f)}), juce::Colour(0xffe9edef), 18);
        room.removeFromRight(18);
    }
    const auto words = theme::Lines::fit(theme::names(false), i18n::tr(data.name), room.getWidth());
    g.setColour(ink);
    words.draw(g, left ? room.getX() : room.getCentreX() - words.width() / 2, name.getY() + (sunk ? 17 : 16));

    // o seletor: um aro verde nos canais escolhidos (laranja em quem só ouve um teclado) e o miolo aceso enquanto toca
    const auto pick = selector(c).toFloat();
    const auto chosen = rack::selected(project_);
    const bool on = std::find(chosen.begin(), chosen.end(), c) != chosen.end();
    if (on || data.receive.isNotEmpty()) {
        g.setColour(data.receive.isNotEmpty() ? theme::accent : kSelected);
        g.fillRoundedRectangle(pick, 1.0f);
    }
    const auto inner = pick.reduced(1, 2);
    const bool sounding = static_cast<size_t>(c) < active_.size() && active_[static_cast<size_t>(c)] != 0;
    g.setColour(juce::Colour(0xff2d363b));
    g.fillRect(inner);
    g.setColour(sounding ? kSelected : juce::Colour(0xff4d565b));
    g.fillRect(inner.reduced(1));

    // quem repete, no modo que repete todos
    if (tail() > 0 && tail() < 40)
        theme::drawIcon(g, "undo", juce::Rectangle<float>(static_cast<float>(cols.steps + visibleSteps() * kStep + 11), cy - 9, 18, 18),
                        project_.loopPoint(project_.pattern(), c) == Pattern::DontLoop ? juce::Colour(0xff3d474c) : theme::green, 13);

    if (!inSteps(c)) {
        const auto area = preview(c);
        const auto mouse = getMouseXYRelative();
        const bool under = c == hot_ && area.contains(mouse);
        g.setColour(juce::Colour(0xff3f484d));
        g.fillRect(area);
        paintPreview(g, c, area.reduced(1));
        g.setColour(juce::Colour(0xff323b40));
        g.drawRect(area);
        // com o mouse em cima, ou mudo, ela escurece e mostra o botão de mudo no meio
        if (under || data.muted) {
            g.setColour(juce::Colours::black.withAlpha((under ? 0.11f : 0.0f) + (data.muted ? 0.21f : 0.0f)));
            g.fillRect(area);
        }
        if ((under || data.muted) && prefs::flag("rack.mudonaminiatura", true)) {
            const auto spot = muteSpot(c).toFloat();
            const bool lit = under && muteSpot(c).contains(mouse);
            g.setColour(juce::Colours::white.withAlpha(lit ? 0.28f : 0.18f));
            g.fillRoundedRectangle(spot, 5.5f);
            theme::drawIcon(g, data.muted ? "mute" : "title", spot.withSizeKeepingCentre(16, 16), juce::Colours::white.withAlpha(lit ? 1.0f : 0.72f), data.muted ? 10.2f : 10.4f);
        }
        return;
    }
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto clip = g.getClipBounds();
    const int first = firstStep(), last = juce::jmin(kRackSteps, first + visibleSteps()), end = length();
    const float loop = project_.loopOf(project_.pattern(), c);
    std::vector<char> lit(static_cast<size_t>(kRackSteps), 0); // 1: volta da repetição, 2: escrito
    for (const auto& n : project_.pattern().notes)
        if (n.channel == c && !n.muted && n.start < kRackSteps && (loop <= 0 || n.start < loop)) {
            lit[static_cast<size_t>(n.start)] = 2;
            for (float at = n.start + loop; loop > 0 && at < static_cast<float>(juce::jmin(end, kRackSteps)); at += loop)
                lit[static_cast<size_t>(at)] = juce::jmax<char>(lit[static_cast<size_t>(at)], 1);
        }
    for (int s = first; s < last; ++s) {
        const auto r = cell(c, s);
        if (!clip.intersects(r.expanded(2))) continue;
        const bool red = (s / group()) % 2 != 0;
        const float strength = s < end ? 1.0f : 0.38f; // depois do fim do pattern
        const auto draw = [&](bool full, float alpha) {
            g.setOpacity(alpha * strength);
            g.drawImageTransformed(stepImage(full, red, scale), juce::AffineTransform::scale(1 / scale).translated(static_cast<float>(r.getX() - 1), static_cast<float>(r.getY() - 1)));
        };
        const char state = lit[static_cast<size_t>(s)];
        if (state != 2) draw(false, 1);
        if (state != 0) draw(true, state == 2 ? 1.0f : 0.5f);
        g.setOpacity(1);
        if (state != 0 && s == playhead_) { // o tracinho do passo que está tocando
            g.setColour(juce::Colour(0xffe05f5f));
            g.fillRect(static_cast<float>(r.getX()) + 2.9f, static_cast<float>(r.getY()) + 4.0f, 7.2f, 2.2f);
        }
    }
}

void ChannelRack::paintFoot(juce::Graphics& g) {
    const auto cols = columns();
    const int foot = body().getBottom(), first = firstStep(), seen = visibleSteps();
    g.setColour(theme::ground(*this));
    g.fillRect(0, foot, getWidth(), kFoot);
    g.setColour(juce::Colour(0xff323b40));
    g.fillRect(0, foot, getWidth(), 1);
    // a faixa embaixo dos passos vai até o fim do pattern
    const juce::Rectangle<int> strip(cols.steps - 2, foot + 1, seen * kStep + 1, 7);
    g.fillRect(strip.withWidth(juce::jlimit(0, strip.getWidth(), (length() - first) * kStep + 1)));
    if (playhead_ >= first && playhead_ < first + seen) {
        g.setColour(juce::Colour(0xff727e85));
        g.fillRect(strip.getX() + (playhead_ - first) * kStep, strip.getY(), kStep, strip.getHeight());
    }
}

void ChannelRack::paint(juce::Graphics& g) {
    g.fillAll(theme::panel);
    const auto cols = columns();
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(body());
        const auto clip = g.getClipBounds();
        for (const int c : shown_)
            if (const int y = top(c); y + kRow > clip.getY() && y < clip.getBottom()) paintRow(g, c, cols, y);
    }
    paintFoot(g);
}

// ---------------- mudanças ----------------

void ChannelRack::channelsChanged() {
    if (onChannelsChanged) onChannelsChanged();
    repaint();
}
void ChannelRack::notesChanged() {
    if (onNotesChanged) onNotesChanged();
    repaint();
}
void ChannelRack::structureChanged() {
    if (onStructure) onStructure();
    refresh();
}
void ChannelRack::change(const std::function<void()>& how, bool structure) {
    if (structure && onReorder) onReorder();
    checkpoint();
    how();
    if (structure) {
        structureChanged();
        return;
    }
    if (onNotesChanged) onNotesChanged();
    channelsChanged();
    refresh();
}
void ChannelRack::forSelected(const std::function<void(int)>& action) {
    change([&] {
        for (const int c : rack::selected(project_)) action(c);
    });
}
void ChannelRack::setMuted(int c, bool muted) {
    checkpoint();
    channel(c).muted = muted;
    channelsChanged();
}

void ChannelRack::setStep(int c, int step, bool on) {
    if (hasNote(c, step) == on) return;
    auto& notes = project_.pattern().notes;
    const auto here = [=](const zest::Note& n) { return n.channel == c && static_cast<int>(n.start) == step; };
    const bool keep = prefs::flag("rack.guardarpassos"); // o passo desligado guarda a força, o pan e o resto
    if (on) {
        const auto old = std::find_if(notes.begin(), notes.end(), here);
        if (old != notes.end()) {
            old->muted = false;
        } else {
            zest::Note n{static_cast<float>(step), 1, c, defaultKey(channel(c).config), 0.8f};
            n.step = true;
            notes.push_back(n);
        }
    } else if (keep) {
        for (auto& n : notes)
            if (here(n)) n.muted = true;
    } else {
        notes.erase(std::remove_if(notes.begin(), notes.end(), here), notes.end());
    }
    notesChanged();
}

void ChannelRack::selectOnly(int c) {
    if (c < 0 || c >= count()) return;
    rack::select(project_, {c});
    project_.currentChannel = c;
    if (onSelect) onSelect(c);
    reveal(c);
    if (graph_ != nullptr) graph_->place();
    repaint();
}
void ChannelRack::selectUnused() {
    std::vector<int> unused;
    for (int c = 0; c < count(); ++c) {
        bool used = false;
        for (const auto& p : project_.patterns)
            used = used || std::any_of(p.notes.begin(), p.notes.end(), [c](const zest::Note& n) { return n.channel == c; });
        project_.eachArrangement([&](const Arrangement& a) {
            used = used || std::any_of(a.clips.begin(), a.clips.end(), [c](const Clip& k) { return k.channel == c; });
        });
        if (!used) unused.push_back(c);
    }
    if (unused.empty()) {
        if (onMessage) onMessage(utf8("Todos os canais estão em uso."));
        return;
    }
    rack::select(project_, unused);
    if (onSelect) onSelect(project_.currentChannel);
    repaint();
}

void ChannelRack::setMicrophone(bool on, float peak) {
    mic_.setToggleState(on, juce::dontSendNotification);
    micLevel_.setVisible(on);
    micLevel_.set(on ? peak : 0.0f);
}

bool ChannelRack::graphOpen() const { return graph_ != nullptr; }
void ChannelRack::setGraph(bool open) {
    if (open == graphOpen()) return;
    if (open) {
        graph_ = std::make_unique<Graph>(*this);
        graph_->place();
    } else {
        graph_.reset();
    }
    graphButton_.setToggleState(open, juce::dontSendNotification);
    repaint();
}

void ChannelRack::askNumber(const char* title, const char* label, int now, int low, int high, std::function<void(int)> done) {
    ask::number(utf8(title), utf8(label), now, low, high, 0, [done = std::move(done)](double v) { done(juce::roundToInt(v)); });
}
void ChannelRack::groupSelected() {
    const auto first = rack::selected(project_).front();
    ask::text(utf8("Agrupar os canais escolhidos"), utf8("Nome do grupo. Vazio tira os canais do grupo."), channel(first).group, [this](const juce::String& typed) {
        const auto name = typed.trim().substring(0, 32);
        forSelected([&](int c) { channel(c).group = name; });
        if (name.isNotEmpty()) project_.groups.addIfNotAlreadyThere(name);
        loadFilters();
    });
}
/** Da cor do primeiro escolhido à do último, passando pelas do meio. */
void ChannelRack::gradient() {
    const auto which = rack::selected(project_);
    const auto from = juce::Colour(colourOf(channel(which.front())));
    const auto paint = [this, which, from](juce::Colour to) {
        change([&] {
            for (size_t i = 0; i < which.size(); ++i)
                channel(which[i]).colour = from.interpolatedWith(to, which.size() < 2 ? 1.0f : static_cast<float>(i) / static_cast<float>(which.size() - 1)).withAlpha(1.0f).getARGB();
        });
    };
    palette::chooseDrawn(juce::Colour(colourOf(channel(which.back()))), this, [paint](juce::Colour to) { paint(to.isTransparent() ? juce::Colour(colourOf(ChannelData{})) : to); });
}

// ---------------- menus ----------------

void ChannelRack::addMenu(juce::Component* near, int at, bool replace) {
    MenuBuilder m;
    catalog::fillInstruments(m, pluginNames ? pluginNames() : juce::StringArray(), [this, at, replace](const catalog::Source& s) { if (onAdd) onAdd(s, at, replace); }, onMorePlugins);
    m.show(near);
}

void ChannelRack::ledMenu(int c) {
    MenuBuilder m;
    bool solo = !channel(c).muted && count() > 1;
    for (int i = 0; i < count(); ++i) solo = solo && (i == c || channel(i).muted || channel(i).lockMute);
    m.tick("Solo", solo, [this, c] { change([&] { rack::solo(project_, c); }); })
        .tick("Travar ligado/mudo", channel(c).lockMute, [this, c] { change([&] { channel(c).lockMute = !channel(c).lockMute; }); });
    m.show();
}

void ChannelRack::loopMenu(int c, juce::Component* near) {
    MenuBuilder m;
    looping::fillPoint(m, project_, c, [this](const std::function<void()>& how) { change(how); });
    m.show(near);
}

void ChannelRack::filterMenu() {
    MenuBuilder m;
    const auto now = groupShown();
    const auto swap = [this, now](const juce::String& to) {
        change([&] {
            for (auto& c : project_.channels)
                if (c.group == now) c.group = to;
            project_.groups.removeString(now);
            if (to.isNotEmpty()) project_.groups.addIfNotAlreadyThere(to);
            shownFilter_ = to.isEmpty() ? juce::String("*") : "g:" + to;
        });
    };
    m.item("Adicionar um grupo…", [this] {
         ask::text(utf8("Novo grupo de canais"), "Nome do grupo:", {}, [this](const juce::String& typed) {
             const auto name = typed.trim().substring(0, 32);
             if (name.isEmpty()) return;
             change([&] { project_.groups.addIfNotAlreadyThere(name); shownFilter_ = "g:" + name; });
         });
     })
        .item("Renomear este grupo…", [now, swap] {
            ask::text(utf8("Renomear o grupo"), "Nome do grupo:", now, [swap](const juce::String& typed) { if (typed.trim().isNotEmpty()) swap(typed.trim().substring(0, 32)); });
        }, now.isNotEmpty())
        .item("Apagar este grupo", [swap] { swap({}); }, now.isNotEmpty());
    m.show(&filter_);
}

void ChannelRack::showOptions(juce::Component* near) {
    MenuBuilder m;
    fillOptions(m);
    m.show(near);
}

void ChannelRack::fillOptions(MenuBuilder& m) {
    m.keysOf(keys::Place::Rack);
    m.sub("Adicionar um", [this](MenuBuilder& s) {
         catalog::fillInstruments(s, pluginNames ? pluginNames() : juce::StringArray(), [this](const catalog::Source& what) { if (onAdd) onAdd(what, -1, false); }, onMorePlugins);
     })
        .sub("Ritmo pronto", [this](MenuBuilder& s) {
            for (const auto& style : rack::styles()) s.item(utf8(style.name), [this, &style] { change([&] { rack::startBeat(project_, style); }, true); });
        })
        .item(utf8("Tirar os clipes de áudio sem uso"), [this] { if (onPurgeClips) onPurgeClips(); });
    m.header("Canais")
        .item(utf8("Selecionar os canais sem uso"), [this] { selectUnused(); })
        .item("Clonar os escolhidos", "Alt+C", [this] { change([this] { rack::clone(project_); }, true); }, count() < zest::kMaxChannels)
        .item(utf8("Apagar os escolhidos…"), "Alt+Del", [this] {
            const auto which = rack::selected(project_);
            if (static_cast<int>(which.size()) == count()) {
                if (onMessage) onMessage(utf8("O projeto precisa de pelo menos um canal."));
                return;
            }
            ask::confirm(i18n::tr(which.size() == 1 ? utf8("O canal escolhido vai ser apagado.") : utf8("Os canais escolhidos vão ser apagados.")), {}, this,
                         [this, which] { change([&] { rack::remove(project_, which); }, true); }, "canais");
        }, count() > 1)
        .item("Criar uma camada com os escolhidos", [this] {
            const auto which = rack::selected(project_);
            change([&] {
                if (!rack::add(project_, zest::Instrument::Sampler)) return;
                auto& layer = project_.channels.back();
                layer.name = i18n::tr("Camada");
                layer.layering.on = true;
                layer.config.volume = 1;
                for (const int c : which) layer.layer.push_back(channel(c).id);
            }, true);
        })
        .line()
        .item("Mover os escolhidos para cima", "Alt+Up", [this] { change([this] { rack::move(project_, -1); }, true); })
        .item("Mover os escolhidos para baixo", "Alt+Down", [this] { change([this] { rack::move(project_, 1); }, true); })
        .sub("Ordenar por", [this](MenuBuilder& s) {
            for (const auto& [name, by] : {std::pair<const char*, rack::Order>{"Cor", rack::Order::Colour}, {"Nome", rack::Order::Name},
                                           {"Canal do mixer", rack::Order::Insert}, {"Tipo", rack::Order::Type}})
                s.item(name, [this, by = by] { change([&] { rack::sort(project_, by); }, true); });
        })
        .line()
        .item(utf8("Agrupar os escolhidos…"), "Alt+G", [this] { groupSelected(); });
    m.sub("Colorir os escolhidos", [this](MenuBuilder& s) {
         s.item(utf8("Degradê…"), "Shift+Alt+C", [this] { gradient(); })
             .item(utf8("Aleatório"), "Ctrl+Alt+C", [this] { forSelected([this](int c) { channel(c).colour = palette::any().getARGB(); }); })
             .item(utf8("Todos…"), [this] {
                 palette::chooseDrawn(juce::Colour(colourOf(channel(project_.currentChannel))), this, [this](juce::Colour k) {
                     forSelected([&](int c) { channel(c).colour = k.getARGB(); });
                 });
             })
             .item(utf8("Cor padrão"), [this] { forSelected([this](int c) { channel(c).colour = 0; }); });
     })
        .item("Silenciar os escolhidos", [this] { forSelected([this](int c) { channel(c).muted = true; }); })
        .item("Ligar o som dos escolhidos", [this] { forSelected([this](int c) { channel(c).muted = false; }); })
        .item(utf8("Transpor os escolhidos…"), [this] {
            askNumber("Transpor os canais escolhidos", "Semitons (12 = uma oitava)", 0, -60, 60, [this](int by) {
                if (by == 0) return;
                forSelected([&](int c) {
                    for (auto& n : project_.pattern().notes)
                        if (n.channel == c) n.key = juce::jlimit(0, edit::kKeys - 1, n.key + by);
                });
            });
        })
        .sub("Quanto do swing os escolhidos seguem", [this](MenuBuilder& s) {
            const float now = channel(rack::selected(project_).front()).swingMix;
            for (const int p : {0, 25, 50, 75, 100})
                s.radio(juce::String(p) + "%", juce::roundToInt(now * 100) == p, [this, p] { forSelected([&](int c) { channel(c).swingMix = static_cast<float>(p) / 100; }); });
            s.item(utf8("Outro…"), [this, now] {
                askNumber("Quanto do swing seguir", "De 0 a 100%", juce::roundToInt(now * 100), 0, 100, [this](int p) {
                    forSelected([&](int c) { channel(c).swingMix = static_cast<float>(p) / 100; });
                });
            });
        })
        .sub("Encurtar as notas atrasadas pelo swing", [this](MenuBuilder& s) {
            s.item("Ligar", [this] { forSelected([this](int c) { channel(c).swingCut = true; }); })
                .item("Desligar", [this] { forSelected([this](int c) { channel(c).swingCut = false; }); });
        })
        .item(utf8("Escrever no pattern as repetições dos escolhidos"), [this] { change([this] { rack::burnLoops(project_, rack::selected(project_)); }); },
              project_.pattern().loop != Pattern::NoLoop)
        .item("Ligar os escolhidos a canais livres do mixer", "Ctrl+L", [this] { change([this] { rack::toFreeInserts(project_); }); })
        .item("Mostrar no mixer o canal dos escolhidos", [this] { if (onSelectInsert) onSelectInsert(channel(rack::selected(project_).front()).config.insert); })
        .sub(utf8("Mudar a entrada e a saída dos canais selecionados para"), [this](MenuBuilder& s) {
            for (int i = 0; i < static_cast<int>(std::size(sample::kDeclickNames)); ++i)
                s.item(utf8(sample::kDeclickNames[i]), [this, i] { forSelected([this, i](int c) { channel(c).config.declick = i; }); });
        })
        .line()
        .item("Recolher os escolhidos", "Alt+Z", [this] { forSelected([this](int c) { channel(c).zipped = true; }); })
        .item("Abrir todos os recolhidos", "Alt+U", [this] { change([this] { for (auto& c : project_.channels) c.zipped = false; }); });
    const auto option = [&](const char* name, const char* key, const char* pref, bool standard) {
        m.tick(utf8(name), key, prefs::flag(pref, standard), [this, pref, standard] { prefs::toggle(pref, standard); refresh(); });
    };
    m.header(utf8("Opções")).sub("Altura da janela", [this](MenuBuilder& s) {
        const int now = prefs::number("rack.altura", 1);
        const char* const names[] = {"Livre", "Menor que mostra tudo", "Maior que cabe"};
        for (int i = 0; i < 3; ++i)
            s.radio(names[i], now == i, [this, i] {
                prefs::set("rack.altura", i);
                if (onResizeWanted) onResizeWanted(0);
            });
        s.line().item("Ajustar agora", [this] { if (onFit) onFit(); });
    });
    option("Trocar de filtro sozinho", "", "rack.trocarfiltro", true);
    m.sub(utf8("Largura do botão do canal"), [this](MenuBuilder& s) {
         const int now = columns().width;
         for (const int p : {100, 200, 300, 400})
             s.radio(juce::String(p) + "%", now == kNameWidth * p / 100, [this, p] { prefs::set("rack.largura", kNameWidth * p / 100); refresh(); });
         s.item(utf8("Outro…"), [this, now] {
              askNumber("Largura do botão do canal", "De 100 a 400%", now * 100 / kNameWidth, 100, 400, [this](int p) { prefs::set("rack.largura", kNameWidth * p / 100); refresh(); });
          }).line().item("Ajustar aos nomes", [this] {
             float widest = 60;
             for (const auto& c : project_.channels) widest = juce::jmax(widest, juce::GlyphArrangement::getStringWidth(theme::names(false), i18n::tr(c.name)));
             prefs::set("rack.largura", juce::roundToInt(widest) + 14);
             refresh();
         });
     })
        .sub("Alinhar os nomes", [this](MenuBuilder& s) {
            const bool left = prefs::flag("rack.nomeaesquerda");
            s.radio(utf8("À esquerda"), left, [this] { prefs::set("rack.nomeaesquerda", true); repaint(); }).radio("No centro", !left, [this] { prefs::set("rack.nomeaesquerda", false); repaint(); });
        });
    option("Controles com a cor do canal", "", "rack.colorido", false);
    option("Mostrar o canal escolhido ao tocar", "", "rack.focar", false);
    option("Guardar os passos desligados como notas mudas", "", "rack.guardarpassos", false);
    option("Mostrar o canal do mixer de cada um", "Alt+M", "rack.mixer", true);
    option("Mostrar o pattern inteiro na miniatura", "", "rack.inteiro", true);
    option("Botão de mudo na miniatura", "", "rack.mudonaminiatura", true);
    if (auto* panel = findParentComponentOfClass<FloatingPanel>())
        m.tick("Janela solta", panel->detached(), [panel] { panel->setDetached(!panel->detached()); });
    if (fillStretch)
        m.header("Trocar")
            .sub(utf8("Todos os clipes de áudio passam a"), [this](MenuBuilder& s) { fillStretch(s, false); })
            .sub(utf8("Os clipes de áudio selecionados passam a"), [this](MenuBuilder& s) { fillStretch(s, true); });
}

void ChannelRack::fillChannelMenu(MenuBuilder& m, int c) {
    m.keysOf(keys::Place::Rack);
    const auto& data = channel(c);
    const bool sampler = data.config.type == zest::Instrument::Sampler;
    const auto sources = [this, c](bool replace) {
        return [this, c, replace](MenuBuilder& s) {
            catalog::fillInstruments(s, pluginNames ? pluginNames() : juce::StringArray(), [this, c, replace](const catalog::Source& what) { if (onAdd) onAdd(what, c, replace); }, onMorePlugins);
        };
    };
    m.tick("Piano roll", "F7", false, [this, c] { if (onOpenPianoRoll) onOpenPianoRoll(c); })
        .item(utf8("Editor de gráficos"), [this, c] { selectOnly(c); setGraph(!graphOpen()); })
        .line()
        .item(utf8("Renomear, colorir e escolher o ícone…"), [this, c] { if (onRename) onRename(c); });
    palette::fill(m, juce::Colour(colourOf(data)), this, [this, c](juce::Colour k) { change([&] { channel(c).colour = k.isTransparent() ? 0 : k.getARGB(); }); });
    palette::fillIcon(m, data.icon, this, [this, c](const juce::String& icon) { if (c < count()) change([&] { channel(c).icon = icon; arrange::gather(project_); }); });
    m.line()
        .when(sampler && !data.isLayer(), [&](MenuBuilder& on) { on.item(utf8("Carregar um áudio…"), [this, c] { if (onLoadSample) onLoadSample(c); }); })
        .tick(utf8("Cada nota corta a anterior"), data.config.cutGroup > 0 && data.config.cutGroup == data.config.cutBy, [this, c] { change([&] { rack::cutItself(project_, c); }); })
        .line()
        .sub("Inserir", sources(false), count() < zest::kMaxChannels)
        .sub("Trocar por", sources(true))
        .item(utf8("Clonar com as ligações"), [this, c] { change([&] { rack::select(project_, {c}); rack::clone(project_, true); }, true); }, count() < zest::kMaxChannels)
        .item(utf8("Apagar…"), [this, c] {
            ask::confirm(i18n::tr("O canal escolhido vai ser apagado."), {}, this, [this, c] { change([&] { rack::remove(project_, c); }, true); }, "canais");
        }, count() > 1)
        .line()
        .item("Ligar a uma pista nova da Playlist", [this, c] { if (onNewTrack) onNewTrack(c); });
    m.column()
        .item("Recortar", [this, c] { copied_ = rack::take(project_, c); change([&] { rack::put(project_, c, {}); }); })
        .item("Copiar", [this, c] { copied_ = rack::take(project_, c); })
        .item("Colar", [this, c] { change([&] { rack::put(project_, c, copied_); }); }, !copied_.empty())
        .line();
    for (const int every : {2, 4, 8})
        m.item(i18n::tr("Preencher a cada ") + juce::String(every) + i18n::tr(" passos"), [this, c, every] { change([&] { rack::fill(project_, c, every); }); });
    m.item(utf8("Preencher do seu jeito…"), [this, c] {
         ask::form(utf8("Preencher os passos"), i18n::tr(channel(c).name), {{utf8("Um passo a cada"), "4", {}}, {utf8("Começando no passo"), "1", {}}, {utf8("Força (%)"), "80", {}}},
                   [this, c](const juce::StringArray& v) {
                       change([&] {
                           rack::fill(project_, c, juce::jlimit(1, 64, v[0].getIntValue()), juce::jlimit(0, 63, v[1].getIntValue() - 1),
                                      static_cast<float>(juce::jlimit(1, 100, v[2].getIntValue())) / 100.0f);
                       });
                   });
     })
        .line()
        .item("Girar para a esquerda", "Shift+Ctrl+Left", [this, c] { change([&] { rack::rotate(project_, c, -1); }); })
        .item("Girar para a direita", "Shift+Ctrl+Right", [this, c] { change([&] { rack::rotate(project_, c, 1); }); })
        .line()
        .tick(utf8("Passar o canal MIDI para o plugin"), data.config.midiThrough, [this, c] { change([&] { channel(c).config.midiThrough = !channel(c).config.midiThrough; }); }, data.config.type == zest::Instrument::External)
        .sub("Receber notas de", [this, c](MenuBuilder& s) {
            const auto now = channel(c).receive;
            const auto pick = [this, c](const juce::String& from) { change([&] { channel(c).receive = from; }); };
            s.radio("Qualquer um, quando escolhido", now.isEmpty(), [pick] { pick({}); }).radio("Teclado do computador", now == "typing", [pick] { pick("typing"); });
            if (keyboards)
                for (const auto& name : keyboards()) s.radio(name, now == name, [pick, name] { pick(name); });
        });
    const bool shaped = data.chord != 0 || data.random > 0 || data.scaleLock >= 0 || data.config.arp.direction != zest::Arpeggio::Off || data.config.echo.feedback > 0
                        || data.config.gate < zest::kLongestNote;
    m.line().sub(utf8("Escrever as notas do arpejo, acorde e eco"), [this, c](MenuBuilder& s) {
        s.item("No pattern atual", [this, c] { change([&] { rack::burnEffects(project_, c); }); })
            .item("Num pattern novo", [this, c] { if (onBurnToNew) onBurnToNew(c); });
    }, shaped);
}

// ---------------- mouse e teclado ----------------

juce::Rectangle<int> ChannelRack::muteSpot(int c) const {
    const auto area = preview(c);
    return {area.getCentreX() - 11, area.getCentreY() - 9, 22, 18};
}

void ChannelRack::mouseDown(const juce::MouseEvent& e) {
    if (e.eventComponent != this) return;
    paintChannel_ = nameDown_ = pickFrom_ = -1;
    grabKeyboardFocus();
    const int c = channelAt(e.y);
    if (c < 0) {
        if (e.mods.isPopupMenu() && e.y < body().getBottom()) showOptions(nullptr);
        return;
    }
    const auto cols = columns();
    const bool right = e.mods.isPopupMenu(), ctrl = e.mods.isCtrlDown() || e.mods.isCommandDown();
    if (channel(c).zipped) {
        if (right || e.x < cols.name || e.x >= cols.name + cols.width) change([&] { channel(c).zipped = false; });
        else nameDown_ = c;
        return;
    }
    if (e.x < 22) {
        if (right) ledMenu(c);
        else if (e.mods.isShiftDown()) change([&] { channel(c).lockMute = !channel(c).lockMute; });
        else if (ctrl || e.mods.isAltDown()) change([&] { rack::solo(project_, c); });
        else setMuted(c, !channel(c).muted);
        return;
    }
    if (nameArea(c).contains(e.getPosition())) {
        if (right) {
            selectOnly(c);
            MenuBuilder m;
            fillChannelMenu(m, c);
            m.showAt(*this, nameArea(c).getTopRight());
        } else if (ctrl) { // só ouvir, sem abrir a janela
            selectOnly(c);
            if (onPreview) onPreview(c);
        } else {
            nameDown_ = c;
            repaint(nameArea(c));
        }
        return;
    }
    if (e.x >= cols.select - 5 && e.x < cols.steps - 3) { // o direito soma à escolha; arrastar pega vários
        pickFrom_ = c;
        pickMany_ = right || ctrl || e.mods.isShiftDown();
        pickOn_ = !channel(c).selected;
        if (pickMany_) pick(c, pickOn_);
        else selectOnly(c);
        return;
    }
    if (tail() > 0 && tail() < 40 && e.x > cols.steps + visibleSteps() * kStep) {
        change([&] {
            auto& p = project_.pattern();
            rack::setLoopPoint(p, c, project_.loopPoint(p, c) == Pattern::DontLoop ? Pattern::NextBar : Pattern::DontLoop);
        });
        return;
    }
    const int s = stepAt(e.x);
    if (s < 0) return;
    if (!inSteps(c)) {
        if (!right && prefs::flag("rack.mudonaminiatura", true) && muteSpot(c).contains(e.getPosition())) {
            setMuted(c, !channel(c).muted);
            return;
        }
        if (right && onShowNotes) {
            const auto area = preview(c);
            onShowNotes(c, prefs::flag("rack.inteiro", true) ? project_.lengthOf(project_.pattern()) * static_cast<float>(e.x - area.getX()) / static_cast<float>(area.getWidth())
                                                             : static_cast<float>(s));
        } else if (onOpenPianoRoll) {
            onOpenPianoRoll(c);
        }
        return;
    }
    if (project_.currentChannel != c || rack::selected(project_).size() > 1) selectOnly(c);
    checkpoint();
    paintChannel_ = c;
    // o esquerdo liga e o direito desliga; com um botão só, clicar num passo aceso também desliga
    paintOn_ = !right && (prefs::flag("rack.doisbotoes") || !hasNote(c, s));
    setStep(c, s, paintOn_);
}

/** Põe ou tira um canal da escolha, sem deixar nenhum escolhido. */
void ChannelRack::pick(int c, bool on) {
    auto which = rack::selected(project_);
    const auto at = std::find(which.begin(), which.end(), c);
    if ((at != which.end()) == on) return;
    if (on) which.insert(std::lower_bound(which.begin(), which.end(), c), c);
    else if (which.size() > 1) which.erase(at);
    rack::select(project_, which);
    if (onSelect) onSelect(project_.currentChannel);
    repaint();
}

/** Arrastar pinta (ou apaga) vários passos do mesmo canal; nos seletores, escolhe vários canais. */
void ChannelRack::mouseDrag(const juce::MouseEvent& e) {
    if (paintChannel_ >= 0) {
        if (const int s = stepAt(e.x); s >= 0) setStep(paintChannel_, s, paintOn_);
        return;
    }
    const int c = pickFrom_ >= 0 ? channelAt(e.y) : -1;
    if (c < 0) return;
    if (pickMany_) {
        pick(c, pickOn_);
        return;
    }
    std::vector<int> which;
    for (const int k : shown_)
        if (k >= juce::jmin(pickFrom_, c) && k <= juce::jmax(pickFrom_, c)) which.push_back(k);
    if (which == rack::selected(project_)) return;
    rack::select(project_, which);
    if (onSelect) onSelect(project_.currentChannel);
    repaint();
}
void ChannelRack::mouseUp(const juce::MouseEvent& e) {
    paintChannel_ = pickFrom_ = -1;
    if (nameDown_ < 0) return;
    const int c = nameDown_;
    nameDown_ = -1;
    repaint();
    if (c >= count() || !nameArea(c).contains(e.getPosition())) return;
    selectOnly(c);
    if (onOpenSettings) onOpenSettings(c);
}
void ChannelRack::mouseMove(const juce::MouseEvent& e) {
    const int now = channelAt(e.y), before = hot_;
    hot_ = now;
    for (const int c : {before, now})
        if (c >= 0 && c < count()) repaint(0, top(c), getWidth(), kRow);
}
void ChannelRack::mouseExit(const juce::MouseEvent&) {
    hot_ = -1;
    repaint();
}
void ChannelRack::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto cols = columns();
    if (e.x < cols.select - 5 || e.x >= cols.steps - 3 || channelAt(e.y) < 0 || e.mods.isPopupMenu()) return;
    rack::select(project_, shown_); // duplo clique no seletor: todos
    if (onSelect) onSelect(project_.currentChannel);
    repaint();
}
void ChannelRack::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    const auto cols = columns();
    if (e.mods.isShiftDown() && e.x >= cols.name && e.x < cols.name + cols.width) { // o canal muda de lugar
        const int c = channelAt(e.y);
        if (c < 0) return;
        if (!channel(c).selected) selectOnly(c);
        change([&] { rack::move(project_, wheel.deltaY + wheel.deltaX > 0 ? -1 : 1); }, true);
        return;
    }
    const bool sideways = std::abs(wheel.deltaX) > std::abs(wheel.deltaY);
    if (sideways || e.mods.isShiftDown() || !down_.isVisible()) {
        across_.setStart(across_.start() - ((sideways ? wheel.deltaX : wheel.deltaY + wheel.deltaX) > 0 ? group() : -group()));
    } else {
        down_.setStart(down_.start() - (wheel.deltaY > 0 ? kRow : -kRow));
    }
}

juce::String ChannelRack::getTooltip() {
    const auto p = getMouseXYRelative();
    const auto cols = columns();
    const int c = channelAt(p.y);
    if (c < 0) return p.y >= body().getBottom() && p.x >= cols.steps - 3 && p.y < body().getBottom() + 8 ? i18n::tr("Passo tocando") : juce::String();
    const auto& data = channel(c);
    const auto kind = data.isLayer() ? i18n::tr("Camada") : data.pluginName.isNotEmpty() ? data.pluginName : i18n::tr(instrumentName(data.config.type));
    const auto whole = i18n::tr(data.name) + (data.receive.isNotEmpty() ? " - " + data.receive : juce::String()) + "\t" + kind;
    if (data.zipped || nameArea(c).contains(p)) return whole;
    if (p.x < 22) return i18n::tr("Mudo / solo") + "\t(Shift/Ctrl+)0..9";
    if (p.x >= cols.select - 5 && p.x < cols.steps - 3) return i18n::tr("Escolher") + "\tUp/Down";
    const int s = stepAt(p.x);
    if (s < 0) return {};
    if (inSteps(c)) return project_.placeText(static_cast<float>(s), Mode::Pattern);
    int notes = 0;
    for (const auto& n : project_.pattern().notes) notes += n.channel == c ? 1 : 0;
    const auto area = preview(c);
    const float across = juce::jlimit(0.0f, 1.0f, static_cast<float>(p.x - area.getX() - 1) / static_cast<float>(area.getWidth() - 1));
    const float at = prefs::flag("rack.inteiro", true) ? project_.lengthOf(project_.pattern()) * across : static_cast<float>(s);
    return project_.placeText(at, Mode::Pattern) + "\t" + juce::String(notes) + i18n::tr(notes == 1 ? " nota" : " notas");
}

bool ChannelRack::keyPressed(const juce::KeyPress& pressed) {
    if (keys::run(keys::Place::Rack, pressed)) return true;
    const auto key = keys::real(keys::Place::Rack, pressed); // com as trocas da pessoa
    if (!key.isValid()) return false;
    using K = juce::KeyPress;
    const auto mods = key.getModifiers();
    const bool ctrl = mods.isCtrlDown() || mods.isCommandDown(), shift = mods.isShiftDown(), alt = mods.isAltDown();
    int code = key.getKeyCode();
    if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
    const auto step = [this](int by) {
        if (shown_.empty()) return;
        const auto at = std::find(shown_.begin(), shown_.end(), project_.currentChannel);
        const int now = at == shown_.end() ? 0 : static_cast<int>(at - shown_.begin()), size = static_cast<int>(shown_.size());
        selectOnly(shown_[static_cast<size_t>((now + by + size) % size)]);
    };
    if (code >= '0' && code <= '9' && !alt) { // 1 a 9 e 0: mudo dos dez primeiros; com Shift, dos dez seguintes; com Ctrl, solo
        const size_t at = static_cast<size_t>((code - '0' + 9) % 10 + (shift ? 10 : 0));
        if (at >= shown_.size()) return false;
        const int c = shown_[at];
        if (ctrl) change([&] { rack::solo(project_, c); });
        else setMuted(c, !channel(c).muted);
        return true;
    }
    if (!ctrl && !shift && !alt) {
        if (code == K::upKey || code == K::downKey) step(code == K::upKey ? -1 : 1);
        else if (code == K::pageUpKey || code == K::pageDownKey) {
            const int size = filter_.getNumItems(), now = filter_.getSelectedItemIndex();
            if (size > 0) filter_.setSelectedItemIndex((now + (code == K::pageUpKey ? size - 1 : 1)) % size, juce::sendNotificationSync);
        } else return false;
        return true;
    }
    if (shift && !ctrl && !alt && (code == K::upKey || code == K::downKey)) { // a escolha inteira anda um canal
        const int by = code == K::upKey ? -1 : 1, size = static_cast<int>(shown_.size());
        std::vector<int> next;
        for (int i = 0; i < size; ++i)
            if (channel(shown_[static_cast<size_t>(i)]).selected) next.push_back(shown_[static_cast<size_t>((i + by + size) % size)]);
        if (next.empty()) return true;
        rack::select(project_, next);
        project_.currentChannel = next.front();
        if (onSelect) onSelect(next.front());
        reveal(next.front());
        repaint();
        return true;
    }
    if (ctrl && shift && !alt && (code == K::leftKey || code == K::rightKey)) {
        forSelected([&](int c) { rack::rotate(project_, c, code == K::leftKey ? -1 : 1); });
        return true;
    }
    if (ctrl && !shift && !alt) {
        const int c = project_.currentChannel;
        switch (code) {
            case 'K': setGraph(!graphOpen()); return true;
            case 'L': change([this] { rack::toFreeInserts(project_); }); return true;
            case 'X': copied_ = rack::take(project_, c); forSelected([this](int k) { rack::put(project_, k, {}); }); return true;
            case 'C': copied_ = rack::take(project_, c); return true;
            case 'V': if (!copied_.empty()) forSelected([this](int k) { rack::put(project_, k, copied_); }); return true;
            default: return false;
        }
    }
    if (alt && !ctrl && !shift) {
        switch (code) {
            case 'C': change([this] { rack::clone(project_); }, true); return true;
            case 'G': groupSelected(); return true;
            case 'Z': forSelected([this](int c) { channel(c).zipped = true; }); return true;
            case 'U': change([this] { for (auto& c : project_.channels) c.zipped = false; }); return true;
            case 'M': prefs::toggle("rack.mixer", true); refresh(); return true;
            default: break;
        }
        if (code == K::upKey || code == K::downKey) {
            change([&] { rack::move(project_, code == K::upKey ? -1 : 1); }, true);
            return true;
        }
        if (code == K::deleteKey) {
            const auto which = rack::selected(project_);
            change([&] { rack::remove(project_, which); }, true);
            return true;
        }
        return false;
    }
    if (alt && code == 'C' && ctrl != shift) {
        if (shift) gradient();
        else forSelected([this](int c) { channel(c).colour = palette::any().getARGB(); });
        return true;
    }
    return false;
}
