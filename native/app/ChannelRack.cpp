#include "ChannelRack.hpp"
#include "I18n.hpp"

namespace {
constexpr int kRow = 32, kStepsX = 254, kStep = 19;
constexpr int kScanId = 999, kPluginId = 1000; // itens VST3 da lista de canais
// instrumentos na ordem do menu da versão web; o Sampler entra por "Importar sample"
const zest::Instrument kAddable[] = {zest::Instrument::Kick,  zest::Instrument::Snare, zest::Instrument::Hat,
                                     zest::Instrument::Clap,  zest::Instrument::Synth, zest::Instrument::FM,
                                     zest::Instrument::Grand, zest::Instrument::Pluck, zest::Instrument::Bass808, zest::Instrument::Organ,
                                    zest::Instrument::Tom, zest::Instrument::Rim, zest::Instrument::Cowbell, zest::Instrument::Cymbal};
}

ChannelRack::ChannelRack(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    add_.setTextWhenNothingSelected(i18n::tr("+ Adicionar canal"));
    fillAddList();
    add_.setWantsKeyboardFocus(false);
    add_.onChange = [this] {
        const int id = add_.getSelectedId();
        if (id <= 0) return;
        add_.setSelectedId(0, juce::dontSendNotification);
        if (id == 8001) {
            if (onAddMicrophone) onAddMicrophone();
        } else if (id == 8002) {
            if (onMidiKeyboard) onMidiKeyboard();
        } else if (id == kScanId) {
            if (onScanPlugins) onScanPlugins();
        } else if (id >= kPluginId) {
            if (onAddPlugin) onAddPlugin(id - kPluginId);
        } else if (onAddChannel) {
            onAddChannel(kAddable[id - 1]);
        }
        if (isShowing()) grabKeyboardFocus(); // senão as teclas ficariam presas na caixa
    };
    addAndMakeVisible(add_);
    mic_.setButtonText(i18n::tr("Microfone"));
    mic_.setTooltip(i18n::tr(theme::utf8("Escolher e ligar o microfone ou outra entrada de áudio. Aceso: clique para desligar.")));
    mic_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xfff0953a));
    mic_.onClick = [this] {
        if (mic_.getToggleState()) {
            if (onStopMicrophone) onStopMicrophone();
        } else if (onAddMicrophone) {
            onAddMicrophone();
        }
    };
    midi_.setButtonText(i18n::tr("Teclado MIDI"));
    midi_.setTooltip(i18n::tr(theme::utf8("Ligar um teclado ou instrumento MIDI (F10)")));
    midi_.onClick = [this] {
        if (onMidiKeyboard) onMidiKeyboard();
    };
    for (auto* button : {&mic_, &midi_}) {
        button->setWantsKeyboardFocus(false);
        addAndMakeVisible(button);
    }
    addAndMakeVisible(micLevel_);
    micLevel_.setVisible(false);
    refresh();
}

void ChannelRack::fillAddList() {
    add_.clear(juce::dontSendNotification);
    int id = 0;
    for (const auto type : kAddable) add_.addItem(i18n::tr(instrumentName(type)), ++id);
    add_.addSectionHeading(i18n::tr("Gravar e tocar"));
    add_.addItem(i18n::tr(theme::utf8("Microfone / entrada de áudio…")), 8001);
    add_.addItem(i18n::tr(theme::utf8("Teclado ou instrumento MIDI…")), 8002);
    if (!onScanPlugins) return;
    add_.addSectionHeading(i18n::tr("Instrumentos VST3"));
    const auto names = externalInstruments ? externalInstruments() : juce::StringArray();
    for (int i = 0; i < names.size(); ++i) add_.addItem(i18n::tr(names[i]), kPluginId + i);
    add_.addItem(i18n::tr(theme::utf8("Procurar plugins (VST3 e CLAP)…")), kScanId);
}

void ChannelRack::addRow() {
    const int c = rows_.size(); // a linha sempre controla o canal da mesma posição
    auto* row = rows_.add(new Row());
    for (auto* knob : {&row->pan, &row->volume}) {
        knob->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        prepareSlider(*knob);
        knob->onDragStart = [this] { checkpoint(); };
        addAndMakeVisible(knob);
    }
    row->pan.setRange(-1.0, 1.0, 0.01);
    row->pan.setDoubleClickReturnValue(true, 0.0);
    row->pan.setTooltip(i18n::tr("Panorama"));
    row->volume.setRange(0.0, 1.0, 0.01);
    row->volume.setDoubleClickReturnValue(true, 0.8);
    row->volume.setTooltip(i18n::tr("Volume"));
    tagMidi(row->pan, MidiLink::ChannelPan, c);
    tagMidi(row->volume, MidiLink::ChannelVolume, c);
    row->pan.onValueChange = [this, c, row] {
        channel(c).config.pan = static_cast<float>(row->pan.getValue());
        channelsChanged();
    };
    row->volume.onValueChange = [this, c, row] {
        channel(c).config.volume = static_cast<float>(row->volume.getValue());
        channelsChanged();
    };
    row->insert.addItem(i18n::tr("M"), 1);
    for (int i = 1; i < zest::kInserts; ++i) row->insert.addItem(i18n::tr(juce::String(i)), i + 1);
    row->insert.setTooltip(i18n::tr("Canal do mixer"));
    row->insert.setWantsKeyboardFocus(false);
    row->insert.getProperties().set("plain", true);
    row->insert.onChange = [this, c, row] {
        checkpoint();
        channel(c).config.insert = row->insert.getSelectedId() - 1;
        channelsChanged();
        if (isShowing()) grabKeyboardFocus();
    };
    addAndMakeVisible(row->insert);
}

int ChannelRack::preferredHeight() const { return 6 + count() * kRow + 40; }
/** Passos por grupo na grade: um tempo do compasso, mas nunca menos que quatro. */
int ChannelRack::group() const { return juce::jmax(4, project_.meter.beatSteps()); }
int ChannelRack::preferredWidth() const { return kStepsX + steps() * (kStep + 2) + (steps() / group()) * 3 + 8; }

void ChannelRack::refresh() {
    const bool resize = rows_.size() != count() || shownSteps_ != steps();
    shownSteps_ = steps();
    while (rows_.size() < count()) addRow();
    while (rows_.size() > count()) rows_.removeLast();
    for (int c = 0; c < count(); ++c) {
        rows_[c]->pan.setValue(channel(c).config.pan, juce::dontSendNotification);
        rows_[c]->volume.setValue(channel(c).config.volume, juce::dontSendNotification);
        rows_[c]->insert.setSelectedId(channel(c).config.insert + 1, juce::dontSendNotification);
    }
    add_.setEnabled(count() < zest::kMaxChannels);
    if (resize) {
        resized();
        if (onLayoutChanged) onLayoutChanged();
    }
    repaint();
}

void ChannelRack::resized() {
    for (int c = 0; c < rows_.size(); ++c) {
        const int y = 6 + c * kRow;
        rows_[c]->pan.setBounds(25, y + 4, 24, 24);
        rows_[c]->volume.setBounds(51, y + 4, 24, 24);
        rows_[c]->insert.setBounds(79, y + 5, 38, 22);
    }
    const int bottom = 12 + count() * kRow;
    add_.setBounds(10, bottom, 126, 25);
    mic_.setBounds(144, bottom, 96, 25);
    midi_.setBounds(248, bottom, 108, 25);
    micLevel_.setBounds(144, bottom + 28, 96, 4);
}

juce::Rectangle<int> ChannelRack::cell(int channel, int step) const {
    return {kStepsX + step * (kStep + 2) + (step / group()) * 3, 9 + channel * kRow, kStep, 26};
}
juce::Rectangle<int> ChannelRack::nameArea(int channel) const { return {123, 10 + channel * kRow, 96, 24}; }
juce::Rectangle<int> ChannelRack::pianoButton(int channel) const { return {225, 10 + channel * kRow, 20, 24}; }

bool ChannelRack::hasNote(int channel, int step) const {
    for (const auto& n : project_.pattern().notes)
        if (n.channel == channel && static_cast<int>(n.start) == step) return true;
    return false;
}

void ChannelRack::setPlayhead(int step) {
    if (step == playhead_) return;
    playhead_ = step;
    repaint();
}

void ChannelRack::paint(juce::Graphics& g) {
    g.fillAll(theme::panel);
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
        const auto& channel = project_.channels[static_cast<size_t>(c)];
        const int y = 6 + c * kRow;
        if (c == project_.currentChannel) {
            g.setColour(juce::Colours::white.withAlpha(0.05f));
            g.fillRoundedRectangle(6.0f, static_cast<float>(y), static_cast<float>(getWidth() - 12), static_cast<float>(kRow), 4.0f);
        }
        theme::drawLed(g, {15.0f, static_cast<float>(y + kRow / 2)}, !channel.muted);

        const auto name = nameArea(c);
        theme::drawBox(g, name.toFloat(), theme::panel2);
        g.setColour(juce::Colour(channel.colour));
        g.fillRoundedRectangle(name.toFloat().reduced(1.0f).withWidth(4.0f), 2.0f);
        g.setColour(theme::text);
        g.setFont(theme::font(12));
        g.drawText(i18n::tr(channel.name), name.withTrimmedLeft(12).withTrimmedRight(4), juce::Justification::centredLeft);

        theme::drawBox(g, pianoButton(c).toFloat(), theme::panel2);
        theme::drawIcon(g, "note", pianoButton(c).toFloat().reduced(4), theme::text);

        for (int s = 0; s < steps(); ++s) {
            const auto r = cell(c, s).toFloat();
            if (!g.getClipBounds().toFloat().intersects(r)) continue;
            const bool on = hasNote(c, s);
            theme::drawBox(g, r, on ? theme::accent : (s / group()) % 2 ? juce::Colour(0xff6e565a) : juce::Colour(0xff59636c), 3.0f);
            if (on) { // o brilho no topo do passo ligado
                g.setColour(juce::Colours::white.withAlpha(0.4f));
                g.fillRect(r.reduced(1.0f).withHeight(4.0f));
            }
            if (s == playhead_) {
                g.setColour(theme::green);
                g.drawRoundedRectangle(r.reduced(1.0f), 3.0f, 2.0f);
            }
        }
    }
}

void ChannelRack::setStep(int channel, int step, bool on) {
    if (hasNote(channel, step) == on) return;
    auto& notes = project_.pattern().notes;
    if (on) {
        const auto& config = project_.channels[static_cast<size_t>(channel)].config;
        notes.push_back({static_cast<float>(step), 1, channel, defaultKey(config), 0.8f});
    } else {
        notes.erase(std::remove_if(notes.begin(), notes.end(),
                                   [=](const zest::Note& n) { return n.channel == channel && static_cast<int>(n.start) == step; }),
                    notes.end());
    }
    if (onNotesChanged) onNotesChanged();
    repaint();
}

void ChannelRack::mouseDown(const juce::MouseEvent& e) {
    paintChannel_ = -1;
    const int c = (e.y - 6) / kRow;
    if (e.y < 6 || c >= count()) return;
    if (e.x < 26) {
        checkpoint();
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) rack::solo(project_, c);
        else channel(c).muted = !channel(c).muted;
        channelsChanged();
    } else if (pianoButton(c).contains(e.getPosition()) || (nameArea(c).contains(e.getPosition()) && e.mods.isPopupMenu())) {
        if (onOpenPianoRoll) onOpenPianoRoll(c);
    } else if (nameArea(c).contains(e.getPosition())) {
        if (onSelect) onSelect(c);
        if (onPreview) onPreview(c);
        if (onOpenSettings) onOpenSettings(c);
    } else {
        for (int s = 0; s < steps(); ++s) {
            if (!cell(c, s).contains(e.getPosition())) continue;
            if (onCheckpoint) onCheckpoint();
            paintChannel_ = c;
            paintOn_ = !e.mods.isPopupMenu() && !hasNote(c, s);
            if (paintOn_ && onPreview) onPreview(c);
            setStep(c, s, paintOn_);
            break;
        }
    }
}

/** Arrastar pinta (ou apaga) vários passos do mesmo canal. */
void ChannelRack::mouseDrag(const juce::MouseEvent& e) {
    if (paintChannel_ < 0) return;
    for (int s = 0; s < steps(); ++s) {
        const auto r = cell(paintChannel_, s);
        if (e.x >= r.getX() && e.x < r.getRight()) {
            setStep(paintChannel_, s, paintOn_);
            break;
        }
    }
}

void ChannelRack::setMicrophone(bool on, float peak) {
    mic_.setToggleState(on, juce::dontSendNotification);
    micLevel_.setVisible(on);
    micLevel_.set(on ? peak : 0.0f);
}
