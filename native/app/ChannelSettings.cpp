#include "ChannelSettings.hpp"
#include "I18n.hpp"
#include "ChannelParams.hpp"

using theme::utf8;
using zest::Instrument;
using zest::Unit;

ChannelSettings::ChannelSettings(Project& project) : project_(project) {
    setWantsKeyboardFocus(true); // senão o teclado iria direto para o campo de nome
    name_.setInputRestrictions(64);
    name_.onReturnKey = [this] { commitName(); if (onDoneTyping) onDoneTyping(); };
    name_.onEscapeKey = [this] { name_.setText(channel().name, false); if (onDoneTyping) onDoneTyping(); };
    name_.onFocusLost = [this] { commitName(); };
    addAndMakeVisible(name_);
    for (int i = 0; i < 8; ++i) {
        auto* b = swatches_.add(new juce::TextButton());
        b->setColour(juce::TextButton::buttonColourId, juce::Colour(kChannelColours[i]));
        b->setColour(juce::TextButton::textColourOffId, theme::line);
        b->setWantsKeyboardFocus(false);
        b->onClick = [this, i] {
            checkpoint();
            channel().colour = kChannelColours[i];
            refresh();
            changed();
        };
        addAndMakeVisible(b);
    }
    const char* const waves[] = {"Serra", "Quadrada", "Senoide", "Triangular", "Wavetable"}; // ordem de zest::Wave
    for (int i = 0; i < 5; ++i) wave_.addItem(i18n::tr(waves[i]), i + 1);
    const char* const filters[] = {"Passa-baixa", "Passa-alta", "Passa-banda"};
    for (int i = 0; i < 3; ++i) filter_.addItem(i18n::tr(filters[i]), i + 1);
    filter_.setTooltip(i18n::tr("Tipo do filtro"));
    const char* const targets[] = {"LFO desligado", "LFO no filtro", "LFO na afinação", "LFO no volume", "LFO na wavetable"};
    for (int i = 0; i < 5; ++i) lfo_.addItem(i18n::tr(utf8(targets[i])), i + 1);
    lfo_.setTooltip(i18n::tr(utf8("O que o LFO fica mexendo; a força e a rapidez estão nos botões")));
    filter_.onChange = [this] {
        checkpoint();
        channel().config.filterType = filter_.getSelectedId() - 1;
        changed();
        if (onPreview) onPreview();
    };
    lfo_.onChange = [this] {
        checkpoint();
        channel().config.lfoTarget = lfo_.getSelectedId() - 1;
        if (channel().config.lfoTarget != 0 && channel().config.lfoDepth <= 0) channel().config.lfoDepth = 0.4f; // para já se ouvir
        refresh();
        changed();
        if (onPreview) onPreview();
    };
    for (auto* box : {&filter_, &lfo_}) {
        box->setWantsKeyboardFocus(false);
        addChildComponent(box);
    }
    wave_.setWantsKeyboardFocus(false);
    wave_.onChange = [this] {
        checkpoint();
        channel().config.wave = static_cast<zest::Wave>(wave_.getSelectedId() - 1);
        changed();
        if (onPreview) onPreview();
    };
    addChildComponent(wave_);
    const char* const modes[] = {"Tocar inteiro", "Seguir a nota", "Repetir o loop", "Uma fatia por tecla", "Granular"}; // ordem de zest::SampleMode
    for (int i = 0; i < 5; ++i) mode_.addItem(i18n::tr(utf8(modes[i])), i + 1);
    mode_.setTooltip(i18n::tr(utf8("Como o áudio toca. Loop e fatias são marcados no editor de áudio")));
    mode_.setWantsKeyboardFocus(false);
    mode_.onChange = [this] {
        checkpoint();
        channel().config.sampleMode = static_cast<zest::SampleMode>(mode_.getSelectedId() - 1);
        rebuildKnobs();
        refresh();
        changed();
        if (onPreview) onPreview();
    };
    addChildComponent(mode_);
    for (int i = 0; i < kChordTypes; ++i) chord_.addItem(i18n::tr(utf8(kChords[i].name)), i + 1);
    chord_.setTooltip(i18n::tr(utf8("Cada nota vira um acorde, sem mudar o que está escrito")));
    const char* const arps[] = {"Sem arpejo", "Arpejo 1/32", "Arpejo 1/16", "Arpejo 1/8", "Arpejo 1/4"};
    for (int i = 0; i < 5; ++i) arp_.addItem(i18n::tr(arps[i]), i + 1);
    arp_.setTooltip(i18n::tr(utf8("Toca as notas uma de cada vez, em sequência")));
    chord_.onChange = [this] {
        checkpoint();
        channel().chord = chord_.getSelectedId() - 1;
        changed();
        if (onPreview) onPreview();
    };
    arp_.onChange = [this] {
        const float steps[] = {0, 0.5f, 1, 2, 4};
        checkpoint();
        channel().arp = steps[juce::jlimit(0, 4, arp_.getSelectedId() - 1)];
        changed();
    };
    for (auto* box : {&chord_, &arp_}) {
        box->setWantsKeyboardFocus(false);
        addAndMakeVisible(box);
    }
    effects_.setTooltip(i18n::tr(utf8("Travar numa escala, repetir como eco ou variar a força das notas")));
    effects_.setWantsKeyboardFocus(false);
    effects_.onClick = [this] { showNoteEffects(); };
    addAndMakeVisible(effects_);
    info_.setColour(juce::Label::textColourId, theme::muted);
    addAndMakeVisible(info_);
    listen_.setWantsKeyboardFocus(false);
    addChildComponent(plugin_);
    plugin_.setWantsKeyboardFocus(false);
    plugin_.onClick = [this] { if (onOpenPlugin) onOpenPlugin(); };
    addChildComponent(edit_);
    edit_.setWantsKeyboardFocus(false);
    edit_.onClick = [this] { if (onEditSample) onEditSample(); };
    delete_.setWantsKeyboardFocus(false);
    listen_.onClick = [this] { if (onPreview) onPreview(); };
    delete_.onClick = [this] { if (onDelete) onDelete(); };
    addAndMakeVisible(listen_);
    addAndMakeVisible(delete_);
}

void ChannelSettings::setNoteEffect(const std::function<void(ChannelData&)>& how) {
    checkpoint();
    how(channel());
    refresh();
    changed();
}

void ChannelSettings::showNoteEffects() {
    const juce::Component::SafePointer<ChannelSettings> self(this);
    const auto item = [self](juce::PopupMenu& into, const juce::String& label, bool on, std::function<void(ChannelData&)> how) {
        into.addItem(i18n::tr(label), true, on, [self, how] {
            if (self != nullptr) self->setNoteEffect(how);
        });
    };
    const auto& c = channel();
    juce::PopupMenu menu, scale, echo, random;
    item(scale, "Desligado", c.scaleLock < 0, [](ChannelData& d) { d.scaleLock = -1; });
    const char* const names[12] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
    for (int i = 0; i < 24; ++i)
        item(scale, utf8(names[i % 12]) + (i < 12 ? " maior" : " menor"), c.scaleLock == i, [i](ChannelData& d) { d.scaleLock = i; });
    item(echo, "Desligado", c.echo == 0, [](ChannelData& d) { d.echo = 0; });
    const std::pair<const char*, float> gaps[] = {{"1/16", 1.0f}, {"1/8", 2.0f}, {"1/4", 4.0f}};
    for (const auto& [label, gap] : gaps)
        for (const int times : {2, 4})
            item(echo, juce::String(times) + utf8(" repetições a cada ") + label,
                 c.echo == times && std::abs(c.echoStep - gap) < 0.01f, [times = times, gap = gap](ChannelData& d) {
                     d.echo = times;
                     d.echoStep = gap;
                 });
    for (const int percent : {0, 15, 30, 60})
        item(random, percent == 0 ? juce::String("Desligada") : juce::String(percent) + "%",
             juce::roundToInt(c.random * 100) == percent, [percent](ChannelData& d) { d.random = static_cast<float>(percent) / 100.0f; });
    menu.addSubMenu(i18n::tr("Travar na escala"), scale);
    menu.addSubMenu(i18n::tr("Eco de notas"), echo);
    menu.addSubMenu(i18n::tr(utf8("Variação aleatória de força")), random);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&effects_));
}

void ChannelSettings::commitName() {
    const auto text = name_.getText().trim();
    for (auto& c : project_.channels) {
        if (c.id != shownId_ || text.isEmpty() || text == c.name) continue;
        if (onCheckpoint) onCheckpoint();
        c.name = text;
        changed();
        return;
    }
}

void ChannelSettings::refresh() {
    if (project_.channels.empty()) return;
    if (channel().id != shownId_) {
        commitName(); // o que foi digitado pertence ao canal anterior
        shownId_ = channel().id;
        rebuildKnobs();
    }
    const auto& c = channel();
    name_.setText(i18n::tr(c.name), false);
    for (int i = 0; i < 8; ++i) swatches_[i]->setButtonText(i18n::tr(c.colour == kChannelColours[i] ? utf8("✓") : juce::String()));
    wave_.setVisible(c.config.type == Instrument::Synth);
    wave_.setSelectedId(static_cast<int>(c.config.wave) + 1, juce::dontSendNotification);
    filter_.setVisible(c.config.type == Instrument::Synth);
    lfo_.setVisible(c.config.type == Instrument::Synth);
    filter_.setSelectedId(c.config.filterType + 1, juce::dontSendNotification);
    lfo_.setSelectedId(c.config.lfoTarget + 1, juce::dontSendNotification);
    mode_.setVisible(c.config.type == Instrument::Sampler);
    mode_.setSelectedId(static_cast<int>(c.config.sampleMode) + 1, juce::dontSendNotification);
    chord_.setSelectedId(c.chord + 1, juce::dontSendNotification);
    arp_.setSelectedId(c.arp <= 0 ? 1 : c.arp < 0.75f ? 2 : c.arp < 1.5f ? 3 : c.arp < 3 ? 4 : 5, juce::dontSendNotification);
    const bool external = c.config.type == Instrument::External;
    plugin_.setVisible(external && !c.plugin.startsWith("midi:")); // a saída MIDI não tem janela
    edit_.setVisible(c.sample != nullptr);
    info_.setText(i18n::tr(c.config.type == Instrument::Sampler
                      ? (c.sample ? "Arquivo: " + c.sampleName : utf8("Sem arquivo de áudio"))
                  : external ? (c.plugin.startsWith("midi:") ? c.pluginName + utf8(": as notas saem pela porta do sincronismo") : "Plugin: " + c.pluginName)
                             : instrumentName(c.config.type)),
                  juce::dontSendNotification);
    int k = 0;
    for (const auto& p : kParams)
        if (shows(p.type, p.field) && k < knobs_.size()) {
            tagMidi(knobs_[k]->slider, MidiLink::ChannelParam, project_.currentChannel, channelParamIndex(p.field));
            knobs_[k++]->slider.setValue(c.config.*(p.field), juce::dontSendNotification);
        }
    delete_.setEnabled(project_.channels.size() > 1);
    resized();
    repaint();
}

/** Os controles do granular só aparecem quando ele está ligado. */
bool ChannelSettings::shows(Instrument type, float zest::Channel::*field) {
    const auto& config = channel().config;
    if (type != config.type) return false;
    const bool grain = field == &zest::Channel::grainSize || field == &zest::Channel::grainPosition || field == &zest::Channel::grainScan;
    return !grain || config.sampleMode == zest::SampleMode::Granular;
}

void ChannelSettings::rebuildKnobs() {
    knobs_.clear();
    const zest::Channel defaults;
    for (const auto& p : kParams) {
        if (!shows(p.type, p.field)) continue;
        auto* knob = knobs_.add(new Knob(utf8(p.label), p.low, p.high, defaults.*(p.field)));
        const auto unit = p.unit;
        knob->format = [unit](double v) { return describe(unit, v); };
        if (unit == Unit::Hertz) knob->slider.setSkewFactorFromMidPoint(std::sqrt(p.low * p.high));
        knob->slider.setValue(channel().config.*(p.field), juce::dontSendNotification);
        knob->slider.onDragStart = [this] { checkpoint(); };
        const auto field = p.field;
        knob->slider.onValueChange = [this, knob, field] {
            channel().config.*field = static_cast<float>(knob->slider.getValue());
            knob->repaint();
            changed();
        };
        addAndMakeVisible(knob);
    }
}

void ChannelSettings::paint(juce::Graphics& g) {
    g.fillAll(theme::panel);
    g.setColour(theme::muted);
    g.setFont(theme::font(12));
    g.drawText(i18n::tr("Nome"), 10, 8, 50, 24, juce::Justification::centredLeft);
    g.drawText(i18n::tr("Cor"), 10, 40, 50, 22, juce::Justification::centredLeft);
}

void ChannelSettings::resized() {
    const int width = getWidth();
    name_.setBounds(60, 8, width - 70, 24);
    for (int i = 0; i < 8; ++i) swatches_[i]->setBounds(60 + i * 28, 40, 24, 22);
    int y = 70;
    info_.setBounds(6, y, width - 12, 20);
    y += 24;
    if (wave_.isVisible()) {
        const int third = (width - 28) / 3;
        wave_.setBounds(10, y, third, 24);
        filter_.setBounds(14 + third, y, third, 24);
        lfo_.setBounds(18 + third * 2, y, third, 24);
        y += 32;
    }
    if (plugin_.isVisible()) plugin_.setBounds(10, y, 190, 28);
    if (mode_.isVisible()) {
        mode_.setBounds(10, y, 170, 24);
        if (edit_.isVisible()) edit_.setBounds(188, y, 110, 24);
        y += 32;
    } else if (edit_.isVisible()) {
        edit_.setBounds(10, y, 130, 28);
        y += 34;
    }
    const int each = (width - 20) / 4;
    for (int i = 0; i < knobs_.size(); ++i) knobs_[i]->setBounds(10 + (i % 4) * each, y + (i / 4) * 56, each, 54);
    chord_.setBounds(10, getHeight() - 66, (width - 28) / 2, 24);
    arp_.setBounds(18 + (width - 28) / 2, getHeight() - 66, (width - 28) / 2, 24);
    listen_.setBounds(10, getHeight() - 34, 90, 26);
    delete_.setBounds(108, getHeight() - 34, 110, 26);
    effects_.setBounds(226, getHeight() - 34, juce::jmax(60, width - 236), 26);
}
