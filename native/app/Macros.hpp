// Macros: quatro knobs que mexem em vários controles de uma vez. O que cada um mexe é escolhido
// com o botão direito no controle desejado ("Controlar com a Macro").
#pragma once
#include "Controls.hpp"
#include "I18n.hpp"
#include "Project.hpp"

class Macros final : public juce::Component {
public:
    explicit Macros(Project& project) : project_(project) {
        for (int i = 0; i < kMacros; ++i) {
            auto& s = knobs_[static_cast<size_t>(i)];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            prepareSlider(s);
            s.setRange(0.0, 1.0, 0.01);
            s.setTooltip(i18n::tr(theme::utf8("Macro ") + juce::String(i + 1)));
            tagMidi(s, MidiLink::Macro, i);
            s.onDragStart = [this] { if (onCheckpoint) onCheckpoint(); };
            s.onValueChange = [this, i] {
                if (onMacro) onMacro(i, static_cast<float>(knobs_[static_cast<size_t>(i)].getValue()));
            };
            addAndMakeVisible(s);
        }
        refresh();
    }

    std::function<void()> onCheckpoint;
    std::function<void(int macro, float value)> onMacro;

    juce::Slider& knob(int i) { return knobs_[static_cast<size_t>(i)]; }

    void refresh() {
        for (int i = 0; i < kMacros; ++i)
            knobs_[static_cast<size_t>(i)].setValue(project_.macros[static_cast<size_t>(i)], juce::dontSendNotification);
        repaint();
    }

    void resized() override {
        const int each = getWidth() / kMacros;
        for (int i = 0; i < kMacros; ++i) knobs_[static_cast<size_t>(i)].setBounds(i * each + (each - 56) / 2, 28, 56, 56);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        const int each = getWidth() / kMacros;
        for (int i = 0; i < kMacros; ++i) {
            int count = 0;
            for (const auto& l : project_.midiLinks) count += l.controller == kFirstMacro + i ? 1 : 0;
            g.setColour(theme::text);
            g.setFont(theme::font(12, true));
            theme::drawText(g, i18n::tr("Macro " + juce::String(i + 1)), i * each, 8, each, 16, juce::Justification::centred);
            g.setColour(theme::muted);
            g.setFont(theme::font(11));
            theme::drawText(g, i18n::tr(count == 0 ? juce::String("livre") : juce::String(count) + (count == 1 ? " controle" : " controles")), i * each, 88,
                       each, 14, juce::Justification::centred);
        }
        g.drawFittedText(i18n::tr(theme::utf8("Clique com o botão direito num knob de qualquer janela e escolha \"Controlar com a Macro\".")),
                         getLocalBounds().removeFromBottom(36).reduced(8, 0), juce::Justification::centred, 2);
    }

private:
    Project& project_;
    std::array<FineSlider, kMacros> knobs_;
};
