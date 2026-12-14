// Mixer: Master + 12 inserts, com equalizador e plugins do insert selecionado.
#pragma once
#include "I18n.hpp"
#include "Project.hpp"
#include "Controls.hpp"
#include "Inputs.hpp"
#include <set>

class Strip final : public juce::Component {
public:
    explicit Strip(int number);
    FineSlider fader;
    FineSlider pan;
    juce::TextButton mute;
    std::function<void()> onSelect, onMenu;
    void setArmed(bool armed) {
        armed_ = armed;
        repaint();
    }

    void show(const MixerInsert& insert, bool selected);
    void setLevel(float peak);
    float level() const { return level_; }
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override {
        if (onSelect) onSelect();
        if (e.mods.isPopupMenu() && onMenu) onMenu();
    }

private:
    int number_;
    juce::String name_;
    int output_ = 0;
    bool selected_ = false, muted_ = false, armed_ = false, bus_ = false;
    juce::Rectangle<int> meter_;
    float level_ = 0;
};

/** Um plugin na lista: liga/desliga, abrir os controles, subir, descer, remover. */
class SlotView final : public juce::Component {
public:
    SlotView(const PluginSlot& slot, bool open, bool first, bool last);
    juce::TextButton power, title, up{juce::String::fromUTF8("▲")}, down{juce::String::fromUTF8("▼")},
        remove{juce::String::fromUTF8("✕")};
    juce::OwnedArray<Knob> knobs;
    std::unique_ptr<juce::ComboBox> sidechain; // só o compressor aberto tem
    std::unique_ptr<juce::TextButton> window;  // só plugins VST3 abertos têm
    int height() const;
    void resized() override;
    void paint(juce::Graphics&) override;
};

/** Um send: destino, volume, antes/depois do fader, remover. */
class SendView final : public juce::Component {
public:
    SendView();
    juce::ComboBox destination;
    FineSlider level;
    juce::TextButton pre, remove{juce::String::fromUTF8("✕")};
    void resized() override;
};

class Mixer final : public juce::Component {
public:
    explicit Mixer(Project& project);

    std::function<void()> onCheckpoint; // antes de alterar o projeto
    std::function<void()> onChanged;
    std::function<void()> onDoneTyping; // devolver o teclado à janela principal
    // plugins VST3
    std::function<juce::StringArray()> externalPlugins;
    std::function<PluginSlot(int)> externalSlot;
    std::function<void()> onScanPlugins;
    std::function<void(int)> onOpenPlugin; // id do slot
    std::function<void(int)> onLoadImpulse; // id do reverb por convolução
    std::function<void(int)> onShowEq; // abrir o equalizador com o espectro
    std::function<void()> onToggleMonitor;
    std::function<bool()> isMonitoring;
    /** Entradas de áudio: a lista de cada canal, como o "external input" dos sequenciadores. */
    InputControl inputs;
    std::function<void(int insert, const juce::String&)> onInput;
    juce::ComboBox& inputBox() { return input_; }
    void setInputLevel(float peak) { inputMeter_.set(peak); }
    /** Canal do mixer que recebe a próxima gravação, ou -1. */
    int armed() const { return armed_; }
    void arm(int insert);
    /** Cria um bus num canal livre e manda este canal para ele. Falso se não houver canal livre. */
    bool createBus(int insert);
    /** Um canal com reverb que recebe uma cópia deste (send). Reaproveita o retorno que já existir. */
    bool createReturn(int insert);
    juce::PopupMenu stripMenu(int insert);
    std::function<void()> onCapturePlugins;
    void addSlot(const PluginSlot& slot);
    /** Refaz a lista de "Adicionar plugin" (depois de procurar VST3). */
    void fillAddList();

    /** Chame quando o projeto mudar por fora (desfazer, abrir). */
    void refresh();
    /** Ouve só este insert; chamar de novo traz todos de volta. */
    void solo(int index);
    void select(int insert);
    /** Aplica o nome digitado e tira o teclado do campo. */
    void finishTyping() {
        commitName();
        grabKeyboardFocus();
    }
    int selected() const { return selected_; }
    void addPlugin(zest::EffectType type);
    void setLevel(int insert, float peak) { strips_[insert]->setLevel(peak); }

    Strip& strip(int insert) { return *strips_[insert]; }
    SlotView& slotView(int index) { return *slotViews_[index]; }
    int slotCount() const { return slotViews_.size(); }
    Knob& eqKnob(int band) { return *eq_[band]; }
    juce::TextEditor& nameEditor() { return name_; }
    juce::ComboBox& addBox() { return add_; }
    juce::ComboBox& outputBox() { return output_; }
    juce::ComboBox& addSendBox() { return addSend_; }
    SendView& sendView(int index) { return *sendViews_[index]; }
    int sendCount() const { return sendViews_.size(); }

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    int armed_ = -1;
    juce::TextButton eqView_{i18n::tr("Ver espectro")};
    MixerInsert& insert() { return project_.inserts[static_cast<size_t>(selected_)]; }
    /** Mexer em outro controle encerra a digitação, e o nome é aplicado antes (ordem do desfazer). */
    void checkpoint() {
        commitName();
        if (name_.hasKeyboardFocus(true)) grabKeyboardFocus();
        if (onCheckpoint) onCheckpoint();
    }
    void changed() { if (onChanged) onChanged(); }
    void commitName();
    void rebuildSlots();
    void layoutSlots();
    void rebuildRouting();
    /** Preenche uma lista de inserts, desligando os que fechariam um ciclo. */
    void fillTargets(juce::ComboBox& box, const std::function<bool(int)>& allowed, int first = 0);
    void afterChoice() { if (onDoneTyping) onDoneTyping(); }

    Project& project_;
    int selected_ = 0, namedInsert_ = 0;
    juce::OwnedArray<Strip> strips_;
    juce::Component stripList_;
    juce::Viewport stripView_; // as faixas rolam de lado quando não cabem
    juce::TextEditor name_;
    juce::OwnedArray<Knob> eq_;
    juce::Label pluginsLabel_, masterNote_;
    juce::Viewport viewport_;
    juce::Component slotList_;
    juce::OwnedArray<SlotView> slotViews_;
    // os componentes trocados só são destruídos na próxima troca: o botão clicado ainda está em uso
    juce::OwnedArray<SlotView> retired_;
    juce::ComboBox add_;
    juce::Label inputLabel_;
    juce::ComboBox input_;
    juce::ToggleButton listen_;
    LevelBar inputMeter_;
    juce::StringArray inputNames_;
    void refreshInput();
    juce::Label outputLabel_, eqLabel_, routingLabel_;
    juce::ComboBox output_, addSend_;
    juce::OwnedArray<SendView> sendViews_, retiredSends_;
    std::set<int> open_; // ids dos plugins com os controles visíveis
};
