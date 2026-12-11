// Janela de ajustes do canal selecionado: nome, cor e parâmetros do instrumento.
#pragma once
#include "Controls.hpp"
#include "Project.hpp"

class ChannelSettings final : public juce::Component {
public:
    explicit ChannelSettings(Project& project);

    std::function<void()> onCheckpoint;   // antes de alterar o projeto
    std::function<void()> onChanged;
    std::function<void()> onPreview;
    std::function<void()> onDelete;
    std::function<void()> onDoneTyping;
    std::function<void()> onOpenPlugin; // abre a janela do instrumento VST3
    std::function<void()> onEditSample; // abre o editor de áudio

    /** Mostra o canal selecionado. Chame quando ele mudar ou o projeto mudar por fora. */
    void refresh();
    void finishTyping() {
        commitName();
        grabKeyboardFocus();
    }

    juce::TextEditor& nameEditor() { return name_; }
    juce::TextButton& swatch(int index) { return *swatches_[index]; }
    juce::ComboBox& waveBox() { return wave_; }
    juce::ComboBox& modeBox() { return mode_; }
    juce::ComboBox& chordBox() { return chord_; }
    juce::ComboBox& arpBox() { return arp_; }
    int knobCount() const { return knobs_.size(); }
    Knob& knob(int index) { return *knobs_[index]; }
    juce::TextButton& listenButton() { return listen_; }
    juce::TextButton& deleteButton() { return delete_; }
    juce::TextButton& pluginButton() { return plugin_; }
    juce::TextButton& editSampleButton() { return edit_; }

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ChannelData& channel() { return project_.channels[static_cast<size_t>(project_.currentChannel)]; }
    void checkpoint() {
        commitName();
        if (name_.hasKeyboardFocus(true)) grabKeyboardFocus();
        if (onCheckpoint) onCheckpoint();
    }
    void changed() { if (onChanged) onChanged(); }
    void commitName();
    void rebuildKnobs();
    bool shows(zest::Instrument type, float zest::Channel::*field);
    void showNoteEffects();
    void setNoteEffect(const std::function<void(ChannelData&)>& how);

    Project& project_;
    int shownId_ = 0; // canal que está na tela; o nome digitado pertence a ele
    juce::TextEditor name_;
    juce::OwnedArray<juce::TextButton> swatches_;
    juce::ComboBox wave_, filter_, lfo_, mode_, chord_, arp_;
    juce::OwnedArray<Knob> knobs_;
    juce::Label info_;
    juce::TextButton listen_{juce::String::fromUTF8("▶ Ouvir")}, delete_{"Excluir canal"},
        plugin_{juce::String::fromUTF8("Abrir janela do plugin")},
        edit_{juce::String::fromUTF8("Editar áudio")}, effects_{juce::String::fromUTF8("Mais efeitos…")};
};
