// Marcador de tempo (Ctrl+F5): bata no ritmo e o BPM aparece; "- mais lento" e "mais rápido +"
// empurram a música por um instante, para casar com um som de fora.
#pragma once
#include "Dialog.hpp"

class Tapper final : public Dialog {
public:
    /** O botão de bater é o da janela principal, que já mede os toques. */
    explicit Tapper(juce::TextButton& tap) : Dialog("Marcador de tempo"), tap_(tap) {
        tap_.getProperties().set("pad", true);
        addAndMakeVisible(tap_);
        const auto side = [this](juce::TextButton& b, const char* tip, int direction) {
            darken(b);
            b.setTooltip(i18n::tr(juce::String::fromUTF8(tip)));
            b.onStateChange = [this, &b, direction] {
                if (b.isDown() == down_) return;
                down_ = b.isDown();
                if (onNudge) onNudge(down_ ? direction : 0);
            };
            addAndMakeVisible(b);
        };
        side(slower_, "Segure para a música andar mais devagar por um instante", -1);
        side(faster_, "Segure para a música andar mais depressa por um instante", 1);
        darken(now_);
        now_.setTooltip(i18n::tr(juce::String::fromUTF8("Usar agora o tempo medido")));
        now_.onClick = [this] { if (onNow) onNow(); };
        sync_.setTooltip(i18n::tr(juce::String::fromUTF8("Cada batida recomeça a música junto com ela")));
        mute_.setTooltip(i18n::tr(juce::String::fromUTF8("Cala a música enquanto você bate")));
        apply_.setTooltip(i18n::tr(juce::String::fromUTF8("O tempo da música muda enquanto você bate")));
        apply_.setToggleState(true, juce::dontSendNotification);
        mute_.onClick = [this] { if (onMute) onMute(mute_.getToggleState()); };
        for (auto* b : {&sync_, &mute_, &apply_}) {
            b->setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        }
        addAndMakeVisible(now_);
        setSize(156, 292);
    }
    ~Tapper() override {
        if (onNudge) onNudge(0);
        if (onMute) onMute(false);
        tap_.setButtonText("TAP");
        removeChildComponent(&tap_);
    }
    bool applies() const { return apply_.getToggleState(); }
    bool syncs() const { return sync_.getToggleState(); }
    void show(double bpm) {
        bpm_ = bpm;
        beat_ = !beat_;
        repaint();
    }
    std::function<void(int)> onNudge; // -1, 0 ou 1
    std::function<void(bool)> onMute;
    std::function<void()> onNow;

    void layout() override {
        tap_.setBounds(12, 32, 132, 132);
        slower_.setBounds(18, 174, 59, 22);
        faster_.setBounds(79, 174, 59, 22);
        sync_.setBounds(6, 220, 50, 20);
        mute_.setBounds(56, 220, 56, 20);
        now_.setBounds(114, 220, 36, 20);
        apply_.setBounds(26, 250, 110, 20);
    }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        g.setColour(juce::Colour(0xff2a3237));
        g.fillRect(6, 276, getWidth() - 12, 10);
        if (bpm_ > 0) {
            g.setColour(theme::accent);
            g.fillRect(beat_ ? getWidth() / 2 : 7, 277, getWidth() / 2 - 8, 8);
            g.setColour(theme::text);
            g.setFont(theme::font(11.2f));
            theme::drawText(g, juce::String(bpm_, 1) + " BPM", 0, 198, getWidth(), 18, juce::Justification::centred);
        }
    }

private:
    juce::TextButton& tap_;
    juce::TextButton slower_{i18n::tr("- lento")}, faster_{i18n::tr(juce::String::fromUTF8("rápido +"))}, now_{i18n::tr("agora")};
    juce::ToggleButton sync_{i18n::tr("Sinc.")}, mute_{i18n::tr("Mudo")}, apply_{i18n::tr("Aplicar o tempo")};
    double bpm_ = 0;
    bool beat_ = false, down_ = false;
};
