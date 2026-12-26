#include "ChannelWindow.hpp"
#include "Editing.hpp"
#include "Prefs.hpp"

using theme::utf8;
using zest::Instrument;

// ---------------- o que as páginas têm em comum ----------------

ChannelData& ChannelPage::channel() const { return window_.channel(); }
void ChannelPage::begin() const { if (window_.onCheckpoint) window_.onCheckpoint(); }

void ChannelPage::done(Touches touches) const {
    if (touches == Touches::Sound) window_.prepareAudio();
    else if (touches == Touches::Notes && window_.onNotes) window_.onNotes();
    else if (window_.onChanged) window_.onChanged();
}

void ChannelPage::change(const std::function<void()>& how, Touches touches) {
    begin();
    how();
    done(touches);
    window_.refresh();
}

void ChannelPage::clear() {
    lights_.clear();
    numbers_.clear();
    lists_.clear();
    dials_.clear();
    pieces_.clear();
}

void ChannelPage::refresh() {
    const auto& data = channel();
    const auto standard = standardConfig(data.config.type);
    const sample::Preparation untouched;
    for (auto* d : dials_) {
        if (d->field != nullptr) {
            tagMidi(d->slider, MidiLink::ChannelParam, window_.index(), channelParamIndex(d->field));
            d->slider.setDoubleClickReturnValue(true, valueIn(standard, d->field));
            d->slider.setValue(valueIn(data.config, d->field), juce::dontSendNotification);
        } else {
            d->slider.setDoubleClickReturnValue(true, untouched.*(d->prep));
            d->slider.setValue(data.prep.*(d->prep), juce::dontSendNotification);
        }
    }
    for (const auto& l : lights_) l.lamp->set(l.value());
    for (const auto& n : numbers_) n.box->set(n.value());
    for (const auto& l : lists_) l.field->setText(l.text());
    repaint();
}

juce::String ChannelPage::getTooltip() {
    const auto at = getMouseXYRelative();
    for (const auto& [area, text] : hints_)
        if (area.contains(at)) return i18n::tr(text);
    return {};
}

void ChannelPage::prepare(Dial& dial, int x, int y, int d, juce::uint32 colour) {
    auto& s = dial.slider;
    parts::prepareDial(s, {x, y}, d, colour);
    s.hint = [&dial] {
        const auto name = i18n::tr(dial.name.trimCharactersAtEnd(":"));
        return dial.name.endsWithChar(':') || dial.slider.isMouseButtonDown() ? name + ": " + dial.format(dial.slider.getValue()) : name;
    };
    s.written = [&dial](double v) { return dial.format(v); };
    s.onDragStart = [this] { begin(); };
    addAndMakeVisible(s);
}

ChannelPage::Dial& ChannelPage::dial(const char* name, zest::ChannelField field, int x, int y, int d, juce::uint32 colour, Law law) {
    auto& made = *dials_.add(new Dial());
    made.name = utf8(name);
    made.law = law;
    prepare(made, x, y, d, colour);
    rebind(made, field);
    made.slider.onValueChange = [this, &made] {
        made.field(config()) = static_cast<float>(made.slider.getValue());
        done(Touches::Engine);
        repaint();
    };
    return made;
}

void ChannelPage::rebind(Dial& dial, zest::ChannelField field) {
    dial.field = field;
    const auto* p = paramOf(config(), field);
    if (p == nullptr) return;
    dial.slider.setNormalisableRange(rangeOf(p->low, p->high, dial.law));
    if (p->low < 0 && std::abs(p->low + p->high) < 0.0001f) dial.slider.getProperties().set("middle", true);
    dial.format = [unit = p->unit](double v) { return i18n::tr(describe(unit, v)); };
}

ChannelPage::Dial& ChannelPage::dial(const char* name, float sample::Preparation::*field, double low, double high, int x, int y, Law law) {
    auto& made = *dials_.add(new Dial());
    made.name = utf8(name);
    made.law = law;
    made.prep = field;
    prepare(made, x, y, 34, 0xffffa830);
    if (low < 0) made.slider.getProperties().set("middle", true);
    made.slider.getProperties().set("menu", true);
    made.slider.setNormalisableRange(rangeOf(low, high, law));
    made.format = [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; };
    made.slider.onValueChange = [this, &made] { channel().prep.*(made.prep) = static_cast<float>(made.slider.getValue()); };
    made.slider.onDragEnd = [this] {
        done(Touches::Sound);
        window_.refresh();
    };
    return made;
}

parts::Lamp& ChannelPage::lamp(const char* name, const char* hint, int x, int y, std::function<bool()> value, std::function<void()> flip, Touches touches, bool before) {
    auto* made = new parts::Lamp(name, hint, before);
    pieces_.add(made);
    made->place(x, y);
    made->onClick = [this, flip = std::move(flip), touches] { change(flip, touches); };
    lights_.push_back({made, std::move(value)});
    addAndMakeVisible(made);
    return *made;
}

NumberBox& ChannelPage::number(const char* hint, juce::Rectangle<int> area, int low, int high, std::function<int&()> value, bool none) {
    auto* made = new NumberBox(NumberBox::Style::Light);
    pieces_.add(made);
    made->setBounds(area);
    made->setRange(low, high);
    made->setTooltip(i18n::tr(utf8(hint)));
    if (none) made->label = [low](int v) { return v == low ? juce::String("---") : juce::String(v); };
    made->onStart = [this] { begin(); };
    made->onChange = [this, value](int v) {
        value() = v;
        done(Touches::Engine);
    };
    numbers_.push_back({made, std::move(value)});
    addAndMakeVisible(made);
    return *made;
}

parts::ListField& ChannelPage::list(const char* hint, juce::Rectangle<int> area, std::function<juce::String()> text, std::function<void(MenuBuilder&)> fill) {
    auto* made = new parts::ListField(hint);
    pieces_.add(made);
    made->setBounds(area);
    made->fill = std::move(fill);
    lists_.push_back({made, std::move(text)});
    addAndMakeVisible(made);
    return *made;
}

ToolButton& ChannelPage::button(const char* text, const char* icon, const char* hint, juce::Rectangle<int> area, float iconSize) {
    auto* made = new ToolButton();
    pieces_.add(made);
    parts::prepareButton(*made, text, icon, hint, iconSize);
    made->setBounds(area);
    addAndMakeVisible(made);
    return *made;
}

ToolButton& ChannelPage::more(const char* hint, int x, int y, float size) {
    auto& made = button("", "options", hint, {x - 8, y - 8, 16, 16}, size);
    made.getProperties().remove("dark");
    made.getProperties().set("flat", true);
    return made;
}

parts::ListField& ChannelPage::filterList(juce::Rectangle<int> area) {
    static constexpr std::pair<zest::FilterKind, const char*> kFilters[] = {
        {zest::FilterKind::Fast, "Fast LP"}, {zest::FilterKind::LowPass, "LP"}, {zest::FilterKind::BandPass, "BP"}, {zest::FilterKind::HighPass, "HP"},
        {zest::FilterKind::BandStop, "BS"}, {zest::FilterKind::LowPass2, "LPx2"}, {zest::FilterKind::Svf, "SVF LP"}, {zest::FilterKind::Svf2, "SVF LPx2"}};
    return list("Tipo de filtro", area, [this] {
        for (const auto& [kind, name] : kFilters)
            if (static_cast<int>(kind) == config().filterType) return juce::String(name);
        return juce::String();
    }, [this](MenuBuilder& m) {
        for (const auto& [kind, name] : kFilters)
            m.radio(name, config().filterType == static_cast<int>(kind), [this, type = static_cast<int>(kind)] { change([&] { config().filterType = type; }); });
    });
}

// ---------------- os modelos de som, na barra ----------------

juce::String PresetBar::shown() const { return i18n::tr(text_.isEmpty() || !prefs::flag("modelo.nome", true) ? "Modelos" : text_); }
/** A largura segue o nome, e o título da janela fica com o que sobra. */
void PresetBar::fit() {
    if (getWidth() == 0) return;
    const int width = juce::jlimit(82, 150, 46 + juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(theme::font(12.6f), shown()))));
    if (width == getWidth()) return;
    setSize(width, getHeight());
    if (auto* window = getParentComponent()) window->resized();
}
void PresetBar::setText(const juce::String& text) {
    text_ = text;
    repaint();
    fit();
}

void PresetBar::paint(juce::Graphics& g) {
    const int hot = isMouseOver() ? spotAt(getMouseXYRelative().x) : -1;
    const auto ink = [hot](int spot) { return juce::Colour(hot == spot ? 0xffffffff : spot == 0 ? 0xff98a3a9 : 0xffd5dde2); };
    g.setColour(juce::Colour(0xff374045));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(0, 0.5f), 2.5f);
    g.setColour(ink(0));
    g.setFont(theme::font(12.6f));
    theme::drawText(g, shown(), 0, 0, getWidth() - 38, getHeight(), juce::Justification::centredRight, true);
    const float y = static_cast<float>(getHeight()) * 0.5f;
    for (const int side : {1, 2}) {
        const float x = static_cast<float>(getWidth()) - (side == 1 ? 27.0f : 12.0f), way = side == 1 ? -1.0f : 1.0f;
        juce::Path arrow;
        arrow.addTriangle(x - way * 2.5f, y - 5, x - way * 2.5f, y + 5, x + way * 2.5f, y);
        g.setColour(ink(side));
        g.fillPath(arrow);
    }
}

void PresetBar::mouseDown(const juce::MouseEvent& e) {
    const int spot = spotAt(e.x);
    if (spot == 0 || e.mods.isPopupMenu()) {
        if (onMenu) onMenu();
    } else if (onStep) {
        onStep(spot == 1 ? -1 : 1);
    }
}

juce::String PresetBar::getTooltip() {
    const char* const hints[] = {"Modelos de som", "Modelo anterior", "Próximo modelo"};
    return i18n::tr(utf8(hints[spotAt(getMouseXYRelative().x)]));
}

// ---------------- a janela ----------------

ChannelWindow::ChannelWindow(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    sample_ = std::make_unique<SamplePage>(*this);
    envelope_ = std::make_unique<EnvelopePage>(*this);
    misc_ = std::make_unique<MiscPage>(*this, false);
    layer_ = std::make_unique<MiscPage>(*this, true);
    instrument_ = std::make_unique<InstrumentPage>(*this);
    for (juce::Component* page : {static_cast<juce::Component*>(sample_.get()), static_cast<juce::Component*>(envelope_.get()), static_cast<juce::Component*>(misc_.get()),
                                  static_cast<juce::Component*>(layer_.get()), static_cast<juce::Component*>(instrument_.get())})
        addChildComponent(page);
    buildStrip();
}
ChannelWindow::~ChannelWindow() = default;

void ChannelWindow::buildStrip() {
    tabs_.shade = theme::darkBody;
    tabs_.onChange = [this](int index) { open(available_[static_cast<size_t>(index)]); };
    addAndMakeVisible(tabs_);
    const auto change = [this](const std::function<void()>& how, bool notes) {
        if (onCheckpoint) onCheckpoint();
        how();
        if (notes ? onNotes != nullptr : onChanged != nullptr) (notes ? onNotes : onChanged)();
        refresh();
    };
    mute_.colour = juce::Colour(0xff9cf05c);
    mute_.place(344, 18);
    mute_.onClick = [this, change] {
        const auto mods = juce::ModifierKeys::getCurrentModifiers();
        change([&] {
            if (mods.isCtrlDown() || mods.isAltDown()) rack::solo(project_, index());
            else channel().muted = !channel().muted;
        }, true);
    };
    addAndMakeVisible(mute_);
    const auto knob = [this](FineSlider& s, int x, juce::uint32 colour) {
        parts::prepareDial(s, {x, 18}, 30, colour);
        s.onDragStart = [this] { if (onCheckpoint) onCheckpoint(); };
        addAndMakeVisible(s);
    };
    addAndMakeVisible(reach_); // atrás do knob do pitch
    knob(pan_, 379, 0xff4bebff);
    knob(volume_, 411, 0xff47f49a);
    knob(pitch_, 449, 0xffff4f73);
    pan_.setRange(-1, 1);
    pan_.getProperties().set("middle", true);
    pan_.setDoubleClickReturnValue(true, 0);
    pan_.hint = [this] { return i18n::tr("Pan do canal") + ": " + sideText(pan_.getValue()); };
    pan_.onValueChange = [this] {
        channel().config.pan = static_cast<float>(pan_.getValue());
        if (onChanged) onChanged();
    };
    volume_.setNormalisableRange(rangeOf(0, 1, Law::Gain));
    volume_.setDoubleClickReturnValue(true, kChannelVolume);
    volume_.hint = [this] {
        const auto gain = static_cast<float>(volume_.getValue());
        return i18n::tr("Volume do canal") + ": " + volumeText(zest::volumeKnob(gain), gain);
    };
    volume_.onValueChange = [this] {
        channel().config.volume = static_cast<float>(volume_.getValue());
        if (onChanged) onChanged();
    };
    pitch_.getProperties().set("middle", true);
    pitch_.getProperties().set("backdrop", true);
    pitch_.setDoubleClickReturnValue(true, 0);
    pitch_.hint = [this] { return i18n::tr("Pitch do canal") + ": " + describe(zest::Unit::Cents, pitch_.getValue()); };
    pitch_.onValueChange = [this] {
        channel().config.tune = static_cast<float>(pitch_.getValue());
        if (onChanged) onChanged();
    };
    reach_.setRounded(true);
    reach_.setRange(1, 48);
    reach_.setBounds(449, 6, 41, 24);
    reach_.setTooltip(i18n::tr(utf8("Alcance do botão de pitch (semitons)")));
    reach_.onStart = [this] { if (onCheckpoint) onCheckpoint(); };
    reach_.onChange = [this](int v) { // o botão fica parado: a afinação acompanha o alcance
        auto& c = channel();
        c.config.tune *= static_cast<float>(v) / static_cast<float>(c.pitchRange);
        c.pitchRange = v;
        if (onChanged) onChanged();
        refresh();
    };
    insert_.setBounds(511, 6, 41, 24);
    insert_.label = [](int v) { return v == 0 ? juce::String("---") : juce::String(v); };
    insert_.hint = [this] { return i18n::tr("Canal do mixer") + ": " + project_.insertName(insert_.value()) + "\t(" + i18n::tr("duplo clique") + ")"; };
    insert_.onStart = [this] { if (onCheckpoint) onCheckpoint(); };
    insert_.onChange = [this](int v) {
        channel().config.insert = v;
        project_.strips = juce::jmax(project_.strips, v);
        if (onChanged) onChanged();
    };
    insert_.onOpen = [this] { if (onSelectInsert) onSelectInsert(channel().config.insert); };
    addAndMakeVisible(insert_);
    parts::prepareIcon(gear_, "gear", "Ajustes detalhados", 13);
    gear_.onClick = [this] { setDetailed(!detailed()); };
}

void ChannelWindow::prepareAudio() {
    auto& c = channel();
    const bool slow = c.sample != nullptr && secondsOf(*c.source()) > 5;
    if (slow) juce::MouseCursor::showWaitCursor();
    const double before = c.sample == nullptr ? 0 : secondsOf(*c.sample);
    prepareSound(c, project_.tempo);
    if (slow) juce::MouseCursor::hideWaitCursor();
    if (onSound) onSound(before);
}

bool ChannelWindow::hides() const {
    const auto& c = channel();
    return !c.isLayer() && (c.config.type != Instrument::Sampler || c.config.sampleMode != zest::SampleMode::Whole);
}

std::vector<ChannelWindow::Page> ChannelWindow::pages() const {
    const auto& c = channel();
    if (c.isLayer()) return {Page::Misc};
    if (c.config.type == Instrument::External) return {Page::Plugin, Page::Misc};
    if (c.config.type != Instrument::Sampler) return {Page::Plugin, Page::Envelope, Page::Misc};
    if (c.config.sampleMode != zest::SampleMode::Whole) return {Page::Plugin, Page::Sample, Page::Envelope, Page::Misc};
    return {Page::Sample, Page::Envelope, Page::Misc};
}

ChannelPage& ChannelWindow::shown() const {
    switch (page_) {
        case Page::Plugin: return *instrument_;
        case Page::Sample: return *sample_;
        case Page::Envelope: return *envelope_;
        case Page::Misc: break;
    }
    return channel().isLayer() ? *layer_ : *misc_;
}

juce::Point<int> ChannelWindow::preferredSize() const {
    auto size = shown().fullSize();
    if (!detailed()) size.y -= kStrip;
    return size;
}

void ChannelWindow::open(Page page) {
    page_ = page;
    if (hides() && page != Page::Plugin) detailed_ = true;
    refresh();
}

void ChannelWindow::setDetailed(bool detailed) {
    detailed_ = detailed;
    if (!detailed && hides()) page_ = Page::Plugin; // sem a faixa, só os controles do instrumento
    refresh();
}

int ChannelWindow::index() const {
    const auto& all = project_.channels;
    const auto at = std::find_if(all.begin(), all.end(), [this](const ChannelData& c) { return c.id == id_; });
    return at != all.end() ? static_cast<int>(at - all.begin()) : juce::jlimit(0, static_cast<int>(all.size()) - 1, project_.currentChannel);
}

void ChannelWindow::show(int index) {
    const int next = project_.channels[static_cast<size_t>(index)].id;
    if (next != id_) { // cada canal volta à página em que estava
        if (id_ != 0) memory_.insert_or_assign(id_, Memory{page_, detailed_});
        id_ = next;
        const auto before = memory_.find(id_);
        page_ = before == memory_.end() ? pages().front() : before->second.page;
        detailed_ = before != memory_.end() && before->second.detailed;
    }
    refresh();
}

void ChannelWindow::refresh() {
    if (project_.channels.empty()) return;
    const auto available = pages();
    if (std::find(available.begin(), available.end(), page_) == available.end()) page_ = available.front();
    if (available != available_) {
        available_ = available;
        std::vector<parts::Tabs::Tab> tabs;
        const juce::Colour lit(0xff8cf27c);
        for (const auto p : available) {
            if (p == Page::Plugin) tabs.push_back({{}, "socket", "Controles do instrumento", 44, lit});
            else if (p == Page::Sample) tabs.push_back({{}, "sample", utf8("Ajustes do áudio"), 44, lit, 27});
            else if (p == Page::Misc) tabs.push_back({{}, "wrench", utf8("Funções diversas"), 44, lit, 18.7f});
            else tabs.push_back({{}, available.front() == Page::Plugin ? "socketgear" : "envelope", "Envelopes e ajustes do instrumento", 44, lit});
        }
        tabs_.setTabs(std::move(tabs));
        tabs_.place(0, 0, kStrip);
    }
    const bool own = hides();
    gear_.setSize(own ? 21 : 0, 21);
    if (detailed()) parts::setColour(gear_, "tint", juce::Colour(0xff8cf27c));
    else gear_.getProperties().remove("tint");
    gear_.repaint();
    if ((presetBar_.getWidth() > 0) != own) presetBar_.setSize(own ? 150 : 0, 20);
    presetBar_.setText(channel().preset);
    tabs_.choose(static_cast<int>(std::find(available_.begin(), available_.end(), page_) - available_.begin()));
    refreshStrip();
    auto& page = shown();
    page.refresh();
    for (juce::Component* p : {static_cast<juce::Component*>(sample_.get()), static_cast<juce::Component*>(envelope_.get()), static_cast<juce::Component*>(misc_.get()),
                               static_cast<juce::Component*>(layer_.get()), static_cast<juce::Component*>(instrument_.get())})
        p->setVisible(p == &page);
    if (onResize) onResize();
    resized();
    repaint();
}

void ChannelWindow::refreshStrip() {
    const auto& c = channel();
    const int index = this->index();
    const bool strip = detailed();
    for (juce::Component* part : {static_cast<juce::Component*>(&tabs_), static_cast<juce::Component*>(&mute_), static_cast<juce::Component*>(&pan_), static_cast<juce::Component*>(&volume_),
                                  static_cast<juce::Component*>(&pitch_), static_cast<juce::Component*>(&reach_)})
        part->setVisible(strip);
    insert_.setVisible(strip && !c.isLayer());
    mute_.set(!c.muted);
    tagMidi(pan_, MidiLink::ChannelPan, index);
    tagMidi(volume_, MidiLink::ChannelVolume, index);
    tagMidi(pitch_, MidiLink::ChannelParam, index, channelParamIndex(fields::own<&zest::Channel::tune>));
    pan_.setValue(c.config.pan, juce::dontSendNotification);
    volume_.setValue(c.config.volume, juce::dontSendNotification);
    pitch_.setRange(-c.pitchRange, c.pitchRange);
    pitch_.setValue(c.config.tune, juce::dontSendNotification);
    reach_.set(c.pitchRange);
    insert_.setRange(0, juce::jmin(zest::kInserts - 1, juce::jmax(project_.strips, c.config.insert) + 1));
    insert_.set(c.config.insert);
}

void ChannelWindow::resized() {
    // cada página conhece a faixa; escondida, ela sai por cima
    const int up = detailed() ? 0 : kStrip;
    const auto size = shown().fullSize();
    shown().setBounds(0, -up, size.x, size.y);
}

void ChannelWindow::paint(juce::Graphics& g) {
    g.fillAll(theme::darkBody);
    if (!detailed()) return;
    g.setColour(theme::darkField);
    g.fillRect(0, 0, getWidth(), kStrip);
    g.setColour(juce::Colour(0xff191f23));
    g.fillRect(0, kStrip, getWidth(), 1);
    if (channel().isLayer()) theme::drawIcon(g, "layers", {518, 10, 24, 24}, juce::Colour(0xff4a5257), 24);
}
