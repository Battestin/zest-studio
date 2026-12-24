// Channel Rack: um canal por linha, com a grade de passos do pattern atual.
#pragma once
#include "Inputs.hpp"
#include "Controls.hpp"
#include "Look.hpp"
#include "Editing.hpp"

class ChannelRack final : public juce::Component {
public:
    explicit ChannelRack(Project& project);

    std::function<void()> onCheckpoint;          // antes de alterar o projeto
    std::function<void()> onNotesChanged;
    std::function<void()> onChannelsChanged;     // mute, solo, volume, pan, insert
    std::function<void(int)> onSelect;
    std::function<void(int)> onOpenSettings;
    std::function<void(int)> onOpenPianoRoll;
    std::function<void(int)> onPreview;
    std::function<void(zest::Instrument)> onAddChannel;
    std::function<void()> onLayoutChanged;       // mudou o número de canais ou de passos
    // instrumentos VST3: os nomes, criar o canal de um deles e procurar de novo
    std::function<juce::StringArray()> externalInstruments;
    std::function<void(int)> onAddPlugin;
    std::function<void()> onScanPlugins;
    std::function<void()> onAddMicrophone, onMidiKeyboard;
    std::function<void()> onStopMicrophone;
    /** O botão Microfone acende com a entrada ligada e a barrinha mostra o que ela capta. */
    void setMicrophone(bool on, float peak);
    juce::Button& microphoneButton() { return mic_; }
    juce::Button& midiButton() { return midi_; }
    void fillAddList();

    /** Chame quando o projeto mudar por fora (desfazer, abrir, canal novo). */
    void refresh();
    void selectUnused() {}
    int preferredHeight() const;
    int preferredWidth() const;
    int group() const;
    void setPlayhead(int step);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;

    juce::Rectangle<int> cell(int channel, int step) const;
    juce::Rectangle<int> nameArea(int channel) const;
    juce::Rectangle<int> pianoButton(int channel) const;
    juce::Slider& panKnob(int channel) { return rows_[channel]->pan; }
    juce::Slider& volumeKnob(int channel) { return rows_[channel]->volume; }
    juce::ComboBox& insertBox(int channel) { return rows_[channel]->insert; }
    juce::ComboBox& addBox() { return add_; }

private:
    struct Row {
        FineSlider pan, volume;
        juce::ComboBox insert;
    };
    int count() const { return static_cast<int>(project_.channels.size()); }
    int steps() const { return static_cast<int>(project_.lengthOf(project_.pattern())); }
    ChannelData& channel(int index) { return project_.channels[static_cast<size_t>(index)]; }
    bool hasNote(int channel, int step) const;
    void setStep(int channel, int step, bool on);
    void addRow();
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void channelsChanged() { if (onChannelsChanged) onChannelsChanged(); repaint(); }

    Project& project_;
    juce::OwnedArray<Row> rows_;
    juce::ComboBox add_;
    juce::TextButton mic_, midi_;
    LevelBar micLevel_;
    int playhead_ = -1;
    int shownSteps_ = 0;
    int paintChannel_ = -1;
    bool paintOn_ = false;
};

/** Rolagem em volta do rack, para caberem os 32 canais. */
class RackScroll final : public juce::Viewport {
public:
    explicit RackScroll(ChannelRack& rack) : rack_(rack) {
        setViewedComponent(&rack, false);
        setScrollBarsShown(true, true);
        rack.onLayoutChanged = [this] { fit(); };
        setScrollBarThickness(8);
        setWantsKeyboardFocus(false);
    }
    void resized() override {
        juce::Viewport::resized();
        fit();
    }
    void fit() {
        const bool wide = rack_.preferredWidth() > getWidth() - 8;
        const bool tall = rack_.preferredHeight() > getHeight() - (wide ? 8 : 0);
        rack_.setSize(juce::jmax(rack_.preferredWidth(), getWidth() - (tall ? 8 : 0)),
                      juce::jmax(rack_.preferredHeight(), getHeight() - (wide ? 8 : 0)));
    }

private:
    ChannelRack& rack_;
};
