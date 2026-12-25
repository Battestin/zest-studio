#include "Mixer.hpp"
#include "I18n.hpp"
#include "Descriptions.hpp"

using theme::utf8;

namespace {
constexpr int kFxWidth = 230, kStrip = 54;
void prepareButton(juce::Button& b) {
    b.setWantsKeyboardFocus(false);
}
} // namespace

// ---------------- faixa ----------------

Strip::Strip(int number) : number_(number) {
    fader.setSliderStyle(juce::Slider::LinearVertical);
    prepareSlider(fader);
    fader.setRange(0.0, kMaxVolume, 0.01);
    fader.setDoubleClickReturnValue(true, 1.0);
    pan.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    prepareSlider(pan);
    pan.setRange(-1.0, 1.0, 0.01);
    pan.setDoubleClickReturnValue(true, 0.0);
    pan.setTooltip(i18n::tr("Panorama"));
    tagMidi(fader, number == 0 ? MidiLink::MasterVolume : MidiLink::InsertVolume, number);
    tagMidi(pan, MidiLink::InsertPan, number);
    prepareButton(mute);
    mute.getProperties().set("led", true);
    mute.setTooltip(i18n::tr(theme::utf8("Ligar/silenciar · Ctrl+clique ouve só este (solo)")));
    addAndMakeVisible(fader);
    addAndMakeVisible(pan);
    addAndMakeVisible(mute);
}

void Strip::show(const MixerInsert& insert, bool selected) {
    bus_ = insert.bus;
    name_ = insert.name;
    output_ = insert.output;
    selected_ = selected;
    muted_ = insert.muted;
    fader.setValue(insert.volume, juce::dontSendNotification);
    pan.setValue(insert.pan, juce::dontSendNotification);
    mute.setButtonText(i18n::tr(muted_ ? "Mudo" : "On"));
    mute.setToggleState(!muted_, juce::dontSendNotification);
    repaint();
}

void Strip::setLevel(float peak) {
    const float next = juce::jmax(juce::jmin(1.0f, peak), level_ * 0.82f);
    if (std::abs(next - level_) < 0.002f) return;
    level_ = next < 0.003f ? 0.0f : next;
    repaint(meter_);
}

void Mixer::arm(int insert) {
    armed_ = insert == armed_ || insert <= 0 ? -1 : insert;
    for (int i = 0; i < strips_.size(); ++i) strips_[i]->setArmed(i == armed_);
}

bool Mixer::createBus(int insert) {
    if (insert <= 0 || insert >= zest::kInserts) return false;
    for (int to = zest::kInserts - 1; to > 0; --to) {
        // livre: sem plugins, sem instrumentos e sem nada chegando nele
        bool used = to == insert || !project_.inserts[static_cast<size_t>(to)].slots.empty();
        for (const auto& c : project_.channels) used = used || c.config.insert == to;
        for (const auto& m : project_.inserts) {
            used = used || m.output == to;
            for (const auto& send : m.sends) used = used || send.to == to;
        }
        if (used) continue;
        auto routing = project_.routing();
        if (zest::wouldLoop(routing, insert, to)) continue;
        checkpoint();
        auto& bus = project_.inserts[static_cast<size_t>(to)];
        bus.bus = true;
        bus.name = "Bus";
        project_.inserts[static_cast<size_t>(insert)].output = to;
        refresh();
        changed();
        return true;
    }
    return false;
}

bool Mixer::createReturn(int insert) {
    if (insert <= 0 || insert >= zest::kInserts) return false;
    auto& from = project_.inserts[static_cast<size_t>(insert)];
    if (static_cast<int>(from.sends.size()) >= zest::kSends) return false;
    int to = -1;
    for (int i = 1; i < zest::kInserts; ++i)
        if (i != insert && project_.inserts[static_cast<size_t>(i)].name == "Retorno") to = i;
    const bool fresh = to < 0;
    for (int i = zest::kInserts - 1; i > 0 && to < 0; --i) {
        bool used = i == insert || !project_.inserts[static_cast<size_t>(i)].slots.empty();
        for (const auto& c : project_.channels) used = used || c.config.insert == i;
        for (const auto& m : project_.inserts) {
            used = used || m.output == i;
            for (const auto& send : m.sends) used = used || send.to == i;
        }
        if (!used) to = i;
    }
    if (to < 0) return false;
    for (const auto& send : from.sends)
        if (send.to == to) return false; // já manda para lá
    const auto routing = project_.routing();
    if (zest::wouldLoop(routing, insert, to)) return false;
    checkpoint();
    if (fresh) {
        auto& target = project_.inserts[static_cast<size_t>(to)];
        target.name = "Retorno";
        auto reverb = makeSlot(zest::EffectType::Reverb);
        const auto& info = zest::effectInfo(reverb.type);
        for (int p = 0; p < info.count; ++p) // no retorno vem só o reverb: o som direto já passa pelo canal
            if (juce::String(info.params[p].label) == "Mix") reverb.params[static_cast<size_t>(p)] = info.params[p].max;
        target.slots.push_back(reverb);
    }
    project_.inserts[static_cast<size_t>(insert)].sends.push_back({to, 0.35f, false});
    refresh();
    changed();
    return true;
}

juce::PopupMenu Mixer::stripMenu(int insert) {
    juce::PopupMenu menu;
    if (insert > 0) {
        menu.addItem(i18n::tr("Armar: gravar neste canal"), true, armed_ == insert, [this, insert] { arm(insert); });
        menu.addItem(i18n::tr(utf8("Criar um bus para este canal")), [this, insert] { createBus(insert); });
        menu.addItem(i18n::tr(utf8("Mandar para um retorno com reverb")), [this, insert] { createReturn(insert); });
    }
    menu.addItem(i18n::tr("Ouvir a entrada (use fones)"), true, isMonitoring && isMonitoring(), [this] {
        if (onToggleMonitor) onToggleMonitor();
    });
    return menu;
}

void Strip::paint(juce::Graphics& g) {
    const auto box = getLocalBounds().toFloat();
    g.setColour(juce::Colour(number_ == 0 ? 0xff404a52 : 0xff353d44));
    g.fillRoundedRectangle(box, 4.0f);
    if (selected_) {
        g.setColour(theme::accent);
        g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.0f);
    }
    g.setColour(theme::muted);
    g.setFont(theme::font(10));
    auto number = number_ == 0 ? juce::String("M") : juce::String(number_);
    if (number_ != 0 && output_ != 0) { // mostra o bus para onde vai
        number << utf8(" → ") << output_;
        g.setColour(theme::accent);
    }
    if (bus_) number = "BUS " + number;
    theme::drawText(g, i18n::tr(number), 0, 5, getWidth(), 12, juce::Justification::centred);
    if (armed_) { // vai receber a gravação
        g.setColour(juce::Colour(0xffff5d5d));
        g.fillEllipse(static_cast<float>(getWidth()) - 10.0f, 6.0f, 6.0f, 6.0f);
    }
    g.setColour(theme::text);
    g.setFont(theme::font(10));
    theme::drawText(g, i18n::tr(name_), 3, 22, getWidth() - 6, 13, juce::Justification::centred, true);

    g.setColour(theme::line);
    g.fillRoundedRectangle(meter_.toFloat(), 2.0f);
    const float height = static_cast<float>(meter_.getHeight());
    juce::ColourGradient colours(juce::Colour(0xff5fd35f), 0, static_cast<float>(meter_.getBottom()), juce::Colour(0xffff5d5d),
                                 0, static_cast<float>(meter_.getY()), false);
    colours.addColour(0.65, juce::Colour(0xff5fd35f));
    colours.addColour(0.82, juce::Colour(0xfff4d35e));
    g.setGradientFill(colours);
    g.fillRect(meter_.toFloat().withTrimmedTop((1.0f - std::sqrt(level_)) * height));
}

void Strip::resized() {
    auto area = getLocalBounds().reduced(2, 4).withTrimmedTop(36);
    mute.setBounds(area.removeFromBottom(15));
    area.removeFromBottom(4);
    pan.setBounds(area.removeFromBottom(22));
    area.removeFromBottom(6);
    auto middle = area.withSizeKeepingCentre(33, area.getHeight());
    meter_ = middle.removeFromLeft(7);
    middle.removeFromLeft(6);
    fader.setBounds(middle);
}

// ---------------- plugin ----------------

SlotView::SlotView(const PluginSlot& slot, bool open, bool first, bool last) {
    const auto& info = zest::effectInfo(slot.type);
    const bool external = slot.type == zest::EffectType::External;
    title.setButtonText(i18n::tr(external ? slot.pluginName : juce::String(info.name)));
    title.setTooltip(i18n::tr(describeEffect(slot.type) + utf8(" · clique abre ou fecha os controles")));
    power.setButtonText(i18n::tr(slot.on ? "On" : "Off"));
    power.setToggleState(slot.on, juce::dontSendNotification);
    power.getProperties().set("led", true);
    title.getProperties().set("flat", true);
    up.getProperties().set("icon", "up");
    down.getProperties().set("icon", "down");
    remove.getProperties().set("icon", "close");
    for (auto* b : {&up, &down, &remove}) b->getProperties().set("flat", true);
    power.setTooltip(i18n::tr("Ligar/desligar"));
    up.setTooltip(i18n::tr("Subir"));
    down.setTooltip(i18n::tr("Descer"));
    remove.setTooltip(i18n::tr("Remover"));
    up.setEnabled(!first);
    down.setEnabled(!last);
    for (auto* b : {&power, &title, &up, &down, &remove}) {
        prepareButton(*b);
        addAndMakeVisible(b);
    }
    if (!open) return;
    if (external) {
        window = std::make_unique<juce::TextButton>(utf8("Abrir janela do plugin"));
        prepareButton(*window);
        addAndMakeVisible(*window);
    }
    if (slot.type == zest::EffectType::Convolution) {
        window = std::make_unique<juce::TextButton>(slot.impulse != nullptr ? utf8("Ambiente: ") + slot.impulseName
                                                                            : utf8("Carregar um ambiente (arquivo)…"));
        window->setTooltip(i18n::tr(utf8("Um áudio com a resposta de uma sala, igreja ou equipamento (até 6 segundos)")));
        prepareButton(*window);
        addAndMakeVisible(*window);
    }
    if (slot.type == zest::EffectType::Compressor || slot.type == zest::EffectType::Gate || slot.type == zest::EffectType::Vocoder) {
        sidechain = std::make_unique<juce::ComboBox>();
        sidechain->setWantsKeyboardFocus(false);
        sidechain->setTooltip(i18n::tr(utf8("Sidechain: o efeito reage ao som de outro insert")));
        addAndMakeVisible(*sidechain);
    }
    for (int p = 0; p < info.count; ++p) {
        const auto& q = info.params[p];
        auto* knob = knobs.add(new Knob(utf8(q.label), q.min, q.max, q.def));
        const auto unit = q.unit;
        knob->format = [unit](double v) { return describe(unit, v); };
        if (zest::isChoice(unit))
            knob->slider.setRange(q.min, q.max, 1);
        else if (unit == zest::Unit::Hertz)
            knob->slider.setSkewFactorFromMidPoint(std::sqrt(q.min * q.max));
        knob->slider.setValue(slot.params[static_cast<size_t>(p)], juce::dontSendNotification);
        tagMidi(knob->slider, MidiLink::EffectParam, slot.id, p);
        addAndMakeVisible(knob);
    }
}

int SlotView::height() const { return 28 + ((knobs.size() + 2) / 3) * 54 + (sidechain || window ? 28 : 0); }

void SlotView::resized() {
    auto head = getLocalBounds().removeFromTop(26).reduced(2);
    power.setBounds(head.removeFromLeft(20));
    remove.setBounds(head.removeFromRight(20));
    down.setBounds(head.removeFromRight(18));
    up.setBounds(head.removeFromRight(18));
    title.setBounds(head.reduced(2, 0));
    const int width = getWidth() / 3;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds((i % 3) * width, 28 + (i / 3) * 54, width, 52);
    if (sidechain) sidechain->setBounds(4, height() - 28, getWidth() - 8, 24);
    if (window) window->setBounds(4, height() - 28, getWidth() - 8, 24);
}

void SlotView::paint(juce::Graphics& g) {
    g.setColour(juce::Colour(0xff353d44));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(0, 1), 4.0f);
}

// ---------------- send ----------------

SendView::SendView() {
    destination.setWantsKeyboardFocus(false);
    destination.setTooltip(i18n::tr(utf8("Para onde vai a cópia do som")));
    level.setSliderStyle(juce::Slider::LinearBar);
    level.setRange(0.0, kMaxVolume, 0.01);
    level.setDoubleClickReturnValue(true, 0.8);
    level.setWantsKeyboardFocus(false);
    level.setScrollWheelEnabled(false);
    level.setSliderSnapsToMousePosition(false);
    level.setColour(juce::Slider::trackColourId, theme::accent.withAlpha(0.35f));
    level.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; };
    level.setTooltip(i18n::tr("Quanto do som vai pelo send"));
    pre.setTooltip(i18n::tr(utf8("Antes (Pré) ou depois (Pós) do fader")));
    remove.setTooltip(i18n::tr("Remover send"));
    remove.getProperties().set("icon", "close");
    remove.getProperties().set("flat", true);
    for (auto* b : {&pre, &remove}) prepareButton(*b);
    for (auto* c : std::initializer_list<juce::Component*>{&destination, &level, &pre, &remove}) addAndMakeVisible(c);
}

void SendView::resized() {
    auto area = getLocalBounds().reduced(0, 1);
    remove.setBounds(area.removeFromRight(18));
    pre.setBounds(area.removeFromRight(34).reduced(2, 0));
    destination.setBounds(area.removeFromLeft(106));
    level.setBounds(area.reduced(3, 1));
}

// ---------------- mixer ----------------

Mixer::Mixer(Project& project) : project_(project) {
    // o próprio mixer aceita o teclado; senão o JUCE o entregaria ao campo de nome
    setWantsKeyboardFocus(true);
    viewport_.setWantsKeyboardFocus(false);
    for (int i = 0; i < zest::kInserts; ++i) {
        auto* s = strips_.add(new Strip(i));
        auto value = [this, i]() -> MixerInsert& { return project_.inserts[static_cast<size_t>(i)]; };
        s->onSelect = [this, i] { select(i); };
        s->onMenu = [this, i] { stripMenu(i).showMenuAsync(juce::PopupMenu::Options()); };
        s->fader.onDragStart = [this, i] { select(i); checkpoint(); };
        s->fader.onValueChange = [this, s, value] {
            value().volume = static_cast<float>(s->fader.getValue());
            changed();
        };
        s->pan.onDragStart = [this, i] { select(i); checkpoint(); };
        s->pan.onValueChange = [this, s, value] {
            value().pan = static_cast<float>(s->pan.getValue());
            changed();
        };
        s->mute.onClick = [this, i, value] {
            select(i);
            if (i > 0 && juce::ModifierKeys::getCurrentModifiers().isCommandDown()) {
                solo(i);
                return;
            }
            checkpoint();
            value().muted = !value().muted;
            refresh();
            changed();
        };
        stripList_.addAndMakeVisible(s);
    }
    stripView_.setViewedComponent(&stripList_, false);
    stripView_.setScrollBarsShown(false, true);
    stripView_.setScrollBarThickness(8);
    stripView_.setWantsKeyboardFocus(false);
    addAndMakeVisible(stripView_);

    for (auto* heading : {&eqLabel_, &routingLabel_, &pluginsLabel_}) {
        heading->setFont(theme::font(10, true));
        heading->setColour(juce::Label::textColourId, theme::muted);
        heading->setBorderSize({});
    }
    eqLabel_.setText(i18n::tr("EQUALIZADOR"), juce::dontSendNotification);
    routingLabel_.setText(i18n::tr(utf8("SAÍDA E SENDS")), juce::dontSendNotification);
    addAndMakeVisible(eqLabel_);
    addChildComponent(routingLabel_);

    name_.setTextToShowWhenEmpty("Nome do insert", theme::muted);
    name_.setInputRestrictions(64);
    name_.onReturnKey = [this] { commitName(); if (onDoneTyping) onDoneTyping(); };
    name_.onEscapeKey = [this] { name_.setText(insert().name, false); if (onDoneTyping) onDoneTyping(); };
    name_.onFocusLost = [this] { commitName(); };
    addAndMakeVisible(name_);

    eqView_.setTooltip(i18n::tr(utf8("Abre o equalizador deste canal por cima do espectro do som")));
    eqView_.setWantsKeyboardFocus(false);
    eqView_.onClick = [this] { if (onShowEq) onShowEq(selected_); };
    addAndMakeVisible(eqView_);
    const char* const bands[] = {"Grave", "Médio", "Agudo"};
    for (int b = 0; b < 3; ++b) {
        auto* knob = eq_.add(new Knob(utf8(bands[b]), -kMaxEqDb, kMaxEqDb, 0));
        knob->format = [](double v) { return juce::String(v, 1) + " dB"; };
        knob->slider.onDragStart = [this] { checkpoint(); };
        knob->slider.onValueChange = [this, b, knob] {
            auto& m = insert();
            (b == 0 ? m.low : b == 1 ? m.mid : m.high) = static_cast<float>(knob->slider.getValue());
            changed();
        };
        addAndMakeVisible(knob);
    }

    addAndMakeVisible(pluginsLabel_);
    viewport_.setViewedComponent(&slotList_, false);
    viewport_.setScrollBarsShown(true, false);
    viewport_.setScrollBarThickness(8);
    addAndMakeVisible(viewport_);

    add_.setTextWhenNothingSelected(i18n::tr("+ Adicionar plugin"));
    fillAddList();
    add_.setWantsKeyboardFocus(false);
    add_.onChange = [this] {
        const int id = add_.getSelectedId();
        if (id <= 0) return;
        add_.setSelectedId(0, juce::dontSendNotification);
        if (id == 999) {
            if (onScanPlugins) onScanPlugins();
        } else if (id >= 1000) {
            if (externalSlot) addSlot(externalSlot(id - 1000));
        } else {
            addPlugin(static_cast<zest::EffectType>(id - 1));
        }
        if (onDoneTyping) onDoneTyping();
    };
    addAndMakeVisible(add_);

    inputLabel_.setText(i18n::tr("Entrada"), juce::dontSendNotification);
    inputLabel_.setColour(juce::Label::textColourId, theme::muted);
    addChildComponent(inputLabel_);
    input_.setWantsKeyboardFocus(false);
    input_.setTooltip(i18n::tr(utf8("Microfone ou outra entrada gravada por este canal. Escolher arma o canal.")));
    input_.onChange = [this] {
        const int id = input_.getSelectedId();
        if (id > 0 && onInput) onInput(selected_, id == 1 ? juce::String() : inputNames_[id - 2]);
        afterChoice();
    };
    addChildComponent(input_);
    listen_.setButtonText(i18n::tr(utf8("Ouvir (use fones)")));
    listen_.setWantsKeyboardFocus(false);
    listen_.onClick = [this] {
        if (onToggleMonitor) onToggleMonitor();
        listen_.setToggleState(isMonitoring && isMonitoring(), juce::dontSendNotification);
    };
    addChildComponent(listen_);
    addChildComponent(inputMeter_);
    outputLabel_.setText(i18n::tr(utf8("Saída")), juce::dontSendNotification);
    outputLabel_.setColour(juce::Label::textColourId, theme::muted);
    addChildComponent(outputLabel_);
    output_.setWantsKeyboardFocus(false);
    output_.setTooltip(i18n::tr(utf8("Para onde vai o som deste insert. Escolha outro insert para usá-lo como bus.")));
    output_.onChange = [this] {
        const int to = output_.getSelectedId() - 1;
        if (to < 0 || to == insert().output) return;
        checkpoint();
        insert().output = to;
        refresh();
        changed();
        afterChoice();
    };
    addChildComponent(output_);
    addSend_.setTextWhenNothingSelected(i18n::tr("+ Adicionar send"));
    addSend_.setWantsKeyboardFocus(false);
    addSend_.setTooltip(i18n::tr(utf8("Manda uma cópia do som para outro insert (um reverb compartilhado, por exemplo)")));
    addSend_.onChange = [this] {
        const int to = addSend_.getSelectedId() - 1;
        if (to < 0 || static_cast<int>(insert().sends.size()) >= zest::kSends) return;
        checkpoint();
        insert().sends.push_back({to, 0.8f, false});
        refresh();
        changed();
        afterChoice();
    };
    addChildComponent(addSend_);

    masterNote_.setText(i18n::tr(utf8("O Master tem um limiter de proteção sempre ativo.")), juce::dontSendNotification);
    masterNote_.setFont(theme::font(11));
    masterNote_.setColour(juce::Label::textColourId, theme::muted);
    masterNote_.setMinimumHorizontalScale(0.8f);
    addChildComponent(masterNote_);
    refresh();
}

void Mixer::refresh() {
    for (int b = 0; b < eq_.size(); ++b) tagMidi(eq_[b]->slider, MidiLink::InsertEq, selected_, b);
    for (int i = 0; i < zest::kInserts; ++i) strips_[i]->show(project_.inserts[static_cast<size_t>(i)], i == selected_);
    namedInsert_ = selected_;
    name_.setText(i18n::tr(insert().name), false);
    const float bands[] = {insert().low, insert().mid, insert().high};
    for (int b = 0; b < 3; ++b) eq_[b]->slider.setValue(bands[b], juce::dontSendNotification);
    masterNote_.setVisible(selected_ == 0);
    refreshInput();
    rebuildRouting();
    rebuildSlots();
    resized();
}

void Mixer::refreshInput() {
    const bool here = selected_ != 0;
    const auto current = inputs.current ? inputs.current() : juce::String();
    const bool mine = here && selected_ == armed_ && current.isNotEmpty();
    inputLabel_.setVisible(here);
    input_.setVisible(here);
    listen_.setVisible(mine);
    inputMeter_.setVisible(mine);
    inputNames_ = inputs.devices ? inputs.devices() : juce::StringArray();
    input_.clear(juce::dontSendNotification);
    input_.addItem(i18n::tr("(nenhuma)"), 1);
    for (int i = 0; i < inputNames_.size(); ++i) input_.addItem(inputLabel(inputNames_[i]), i + 2);
    input_.setSelectedId(mine ? inputNames_.indexOf(current) + 2 : 1, juce::dontSendNotification);
    listen_.setToggleState(isMonitoring && isMonitoring(), juce::dontSendNotification);
}

void Mixer::select(int index) {
    if (index == selected_) return;
    commitName(); // o que foi digitado pertence ao insert anterior
    selected_ = index;
    refresh();
}

void Mixer::commitName() {
    auto& target = project_.inserts[static_cast<size_t>(namedInsert_)];
    const auto text = name_.getText().trim();
    if (text.isEmpty() || text == target.name) return;
    if (onCheckpoint) onCheckpoint();
    target.name = text;
    strips_[namedInsert_]->show(target, namedInsert_ == selected_);
    changed();
}

void Mixer::fillAddList() {
    add_.clear(juce::dontSendNotification);
    for (int t = 0; t < zest::kEffectTypes; ++t)
        add_.addItem(i18n::tr(zest::effectInfo(static_cast<zest::EffectType>(t)).name), t + 1);
    if (!onScanPlugins) return;
    add_.addSeparator();
    add_.addSectionHeading("VST3");
    const auto names = externalPlugins ? externalPlugins() : juce::StringArray();
    for (int i = 0; i < names.size(); ++i) add_.addItem(i18n::tr(names[i]), 1000 + i);
    add_.addItem(i18n::tr(utf8("Procurar plugins (VST3 e CLAP)…")), 999);
}

void Mixer::addPlugin(zest::EffectType type) { addSlot(makeSlot(type)); }

void Mixer::addSlot(const PluginSlot& slot) {
    if (static_cast<int>(insert().slots.size()) >= zest::kSlots) return;
    checkpoint();
    insert().slots.push_back(slot);
    open_.insert(insert().slots.back().id);
    rebuildSlots();
    viewport_.setViewPosition(0, slotList_.getHeight());
    changed();
}

void Mixer::fillTargets(juce::ComboBox& box, const std::function<bool(int)>& allowed, int first) {
    for (int i = first; i < zest::kInserts; ++i) {
        if (i == selected_) continue;
        const auto& name = project_.inserts[static_cast<size_t>(i)].name;
        box.addItem(i18n::tr(i == 0 ? juce::String("Master") : juce::String(i) + utf8(" · ") + name), i + 1);
        box.setItemEnabled(i + 1, allowed(i));
    }
}

void Mixer::rebuildRouting() {
    retiredSends_.clear();
    while (!sendViews_.isEmpty()) {
        auto* old = sendViews_.removeAndReturn(0);
        removeChildComponent(old);
        retiredSends_.add(old);
    }
    const bool master = selected_ == 0; // o Master é o fim do caminho
    outputLabel_.setVisible(!master);
    routingLabel_.setVisible(!master);
    output_.setVisible(!master);
    addSend_.setVisible(!master);
    output_.clear(juce::dontSendNotification);
    addSend_.clear(juce::dontSendNotification);
    if (master) return;

    auto without = project_.routing();
    without.output[static_cast<size_t>(selected_)] = 0;
    fillTargets(output_, [&](int to) { return !zest::wouldLoop(without, selected_, to); });
    output_.setSelectedId(insert().output + 1, juce::dontSendNotification);

    const auto routing = project_.routing();
    auto sendsTo = [this](int to) {
        for (const auto& s : insert().sends)
            if (s.to == to) return true;
        return false;
    };
    fillTargets(addSend_, [&](int to) { return !sendsTo(to) && !zest::wouldLoop(routing, selected_, to); });
    addSend_.setEnabled(static_cast<int>(insert().sends.size()) < zest::kSends);

    for (int k = 0; k < static_cast<int>(insert().sends.size()); ++k) {
        const auto send = insert().sends[static_cast<size_t>(k)];
        auto* view = sendViews_.add(new SendView());
        auto others = routing;
        others.sends[static_cast<size_t>(selected_)][static_cast<size_t>(k)].to = -1;
        fillTargets(view->destination, [&](int to) {
            return to == send.to || (!sendsTo(to) && !zest::wouldLoop(others, selected_, to));
        });
        view->destination.setSelectedId(send.to + 1, juce::dontSendNotification);
        view->level.setValue(send.level, juce::dontSendNotification);
        view->level.updateText();
        tagMidi(view->level, MidiLink::SendLevel, selected_, k);
        view->pre.setButtonText(i18n::tr(send.pre ? utf8("Pré") : utf8("Pós")));
        auto* box = &view->destination;
        view->destination.onChange = [this, box, k] {
            const int to = box->getSelectedId() - 1;
            if (to < 0) return;
            checkpoint();
            insert().sends[static_cast<size_t>(k)].to = to;
            refresh();
            changed();
            afterChoice();
        };
        auto* level = &view->level;
        view->level.onDragStart = [this] { checkpoint(); };
        view->level.onValueChange = [this, level, k] {
            insert().sends[static_cast<size_t>(k)].level = static_cast<float>(level->getValue());
            changed();
        };
        view->pre.onClick = [this, k] {
            checkpoint();
            auto& s = insert().sends[static_cast<size_t>(k)];
            s.pre = !s.pre;
            refresh();
            changed();
        };
        view->remove.onClick = [this, k] {
            checkpoint();
            insert().sends.erase(insert().sends.begin() + k);
            // os botões ligados aos sends seguintes acompanham
            auto& links = project_.midiLinks;
            const auto here = [&](const MidiLink& l) { return l.target == MidiLink::SendLevel && l.channel == selected_; };
            links.erase(std::remove_if(links.begin(), links.end(), [&](const MidiLink& l) { return here(l) && l.extra == k; }),
                        links.end());
            for (auto& l : links)
                if (here(l) && l.extra > k) --l.extra;
            refresh();
            changed();
        };
        addAndMakeVisible(view);
    }
}

void Mixer::rebuildSlots() {
    retired_.clear();
    while (!slotViews_.isEmpty()) {
        auto* old = slotViews_.removeAndReturn(0);
        slotList_.removeChildComponent(old);
        retired_.add(old);
    }
    const int count = static_cast<int>(insert().slots.size());
    for (int i = 0; i < count; ++i) {
        const auto slot = insert().slots[static_cast<size_t>(i)];
        auto* view = slotViews_.add(new SlotView(slot, open_.count(slot.id) > 0, i == 0, i == count - 1));
        // Os índices são guardados em variáveis locais porque rebuildSlots() troca este componente.
        view->power.onClick = [this, i] {
            checkpoint();
            auto& s = insert().slots[static_cast<size_t>(i)];
            s.on = !s.on;
            rebuildSlots();
            changed();
        };
        const int id = slot.id;
        view->title.onClick = [this, id] {
            if (!open_.erase(id)) open_.insert(id);
            rebuildSlots();
        };
        auto swap = [this](int from, int to) {
            checkpoint();
            std::swap(insert().slots[static_cast<size_t>(from)], insert().slots[static_cast<size_t>(to)]);
            rebuildSlots();
            changed();
        };
        view->up.onClick = [swap, i] { swap(i, i - 1); };
        view->down.onClick = [swap, i] { swap(i, i + 1); };
        if (auto* open = view->window.get())
            open->onClick = [this, id, room = insert().slots[static_cast<size_t>(i)].type == zest::EffectType::Convolution] {
                if (room) {
                    if (onLoadImpulse) onLoadImpulse(id);
                } else if (onOpenPlugin) {
                    onOpenPlugin(id);
                }
            };
        view->remove.onClick = [this, i] {
            if (onCapturePlugins) onCapturePlugins(); // para o Desfazer trazer o plugin como estava
            checkpoint();
            insert().slots.erase(insert().slots.begin() + i);
            rebuildSlots();
            changed();
        };
        if (auto* box = view->sidechain.get()) {
            box->addItem(i18n::tr("Sem sidechain"), 1000);
            auto routing = project_.routing();
            routing.sidechain[static_cast<size_t>(selected_)][static_cast<size_t>(i)] = -1;
            fillTargets(*box, [&](int source) { return !zest::wouldLoop(routing, source, selected_); }, 1);
            // o texto deixa claro que a lista é de quem comanda
            for (int s = 1; s < zest::kInserts; ++s)
                if (s != selected_)
                    box->changeItemText(s + 1, "Sidechain: " + juce::String(s) + utf8(" · ")
                                                   + project_.inserts[static_cast<size_t>(s)].name);
            box->setSelectedId(slot.sidechain < 0 ? 1000 : slot.sidechain + 1, juce::dontSendNotification);
            box->onChange = [this, box, i] {
                const int id = box->getSelectedId();
                if (id <= 0) return;
                checkpoint();
                insert().slots[static_cast<size_t>(i)].sidechain = id == 1000 ? -1 : id - 1;
                refresh(); // as outras listas dependem desta ligação
                changed();
                afterChoice();
            };
        }
        for (int p = 0; p < view->knobs.size(); ++p) {
            auto* knob = view->knobs[p];
            knob->slider.onDragStart = [this] { checkpoint(); };
            knob->slider.onValueChange = [this, knob, i, p] {
                insert().slots[static_cast<size_t>(i)].params[static_cast<size_t>(p)] = static_cast<float>(knob->slider.getValue());
                knob->repaint();
                changed();
            };
        }
        slotList_.addAndMakeVisible(view);
    }
    pluginsLabel_.setText(i18n::tr("PLUGINS (" + juce::String(count) + "/" + juce::String(zest::kSlots) + ")"), juce::dontSendNotification);
    add_.setEnabled(count < zest::kSlots);
    layoutSlots();
}

void Mixer::layoutSlots() {
    const int width = juce::jmax(0, viewport_.getWidth() - viewport_.getScrollBarThickness());
    int y = 0;
    for (auto* view : slotViews_) {
        view->setBounds(0, y, width, view->height());
        y += view->height() + 2;
    }
    slotList_.setSize(width, y);
}

void Mixer::paint(juce::Graphics& g) {
    g.fillAll(theme::panel);
    g.setColour(theme::line);
    g.fillRect(getWidth() - kFxWidth, 0, 1, getHeight());
}

void Mixer::resized() {
    auto area = getLocalBounds();
    auto fx = area.removeFromRight(kFxWidth).reduced(8, 6);
    stripView_.setBounds(area);
    const int content = zest::kInserts * (kStrip + 2) + 8 + 12;
    const int height = area.getHeight() - (content > area.getWidth() ? 8 : 0);
    stripList_.setSize(juce::jmax(content, area.getWidth()), height);
    int x = 6;
    for (int i = 0; i < strips_.size(); ++i) {
        strips_[i]->setBounds(x, 6, kStrip, height - 12);
        x += kStrip + (i == 0 ? 10 : 2); // o Master fica separado
    }

    name_.setBounds(fx.removeFromTop(23));
    fx.removeFromTop(6);
    auto eqTitle = fx.removeFromTop(13);
    eqView_.setBounds(eqTitle.removeFromRight(86).expanded(0, 2));
    eqLabel_.setBounds(eqTitle);
    auto eqRow = fx.removeFromTop(46);
    for (auto* knob : eq_) knob->setBounds(eqRow.removeFromLeft(54));
    fx.removeFromTop(4);
    if (selected_ != 0) {
        auto inputRow = fx.removeFromTop(26).reduced(0, 2);
        inputLabel_.setBounds(inputRow.removeFromLeft(52));
        input_.setBounds(inputRow);
        if (listen_.isVisible()) {
            auto row = fx.removeFromTop(20);
            listen_.setBounds(row.removeFromLeft(130));
            inputMeter_.setBounds(row.reduced(2, 7));
        }
        fx.removeFromTop(2);
        routingLabel_.setBounds(fx.removeFromTop(13));
        auto outputRow = fx.removeFromTop(26).reduced(0, 2);
        outputLabel_.setBounds(outputRow.removeFromLeft(44));
        output_.setBounds(outputRow);
        for (auto* view : sendViews_) view->setBounds(fx.removeFromTop(24));
        addSend_.setBounds(fx.removeFromTop(26).reduced(0, 2));
        fx.removeFromTop(4);
    }
    pluginsLabel_.setBounds(fx.removeFromTop(15));
    masterNote_.setBounds(fx.removeFromBottom(selected_ == 0 ? 18 : 0));
    add_.setBounds(fx.removeFromBottom(24));
    viewport_.setBounds(fx.reduced(0, 3));
    layoutSlots();
}

/** Deixa soando só o insert e o caminho dele (o que o alimenta e para onde ele vai). */
void Mixer::solo(int index) {
    if (index <= 0 || index >= zest::kInserts) return;
    std::array<bool, zest::kInserts> keep{};
    keep[0] = keep[static_cast<size_t>(index)] = true;
    auto feeds = [this](int from, int to) {
        const auto& in = project_.inserts[static_cast<size_t>(from)];
        if (in.output == to) return true;
        for (const auto& send : in.sends)
            if (send.to == to) return true;
        return false;
    };
    std::array<bool, zest::kInserts> up = keep, down = keep;
    up[0] = false; // todos alimentam o Master; isso não conta
    for (int pass = 0; pass < zest::kInserts; ++pass)
        for (int a = 1; a < zest::kInserts; ++a)
            for (int b = 1; b < zest::kInserts; ++b) {
                if (feeds(a, b) && up[static_cast<size_t>(b)]) up[static_cast<size_t>(a)] = true;
                if (feeds(a, b) && down[static_cast<size_t>(a)]) down[static_cast<size_t>(b)] = true;
            }
    for (size_t j = 0; j < keep.size(); ++j) keep[j] = keep[j] || up[j] || down[j];
    bool already = true;
    for (size_t j = 1; j < keep.size(); ++j) already = already && project_.inserts[j].muted == !keep[j];
    checkpoint();
    for (size_t j = 1; j < keep.size(); ++j) project_.inserts[j].muted = !already && !keep[j];
    refresh();
    changed();
}
