// Controles compartilhados entre o mixer, o Channel Rack e a janela do canal.
#pragma once
#include "zest/effects.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

/** Com Shift, o mesmo arraste muda seis vezes menos. */
class FineSlider final : public juce::Slider {
public:
    /** Botão direito num controle que aceita MIDI; a janela principal mostra o menu. */
    static inline std::function<void(juce::Slider&)> midiMenu;
    /** Avisa qual controle a pessoa pegou por último. */
    static inline std::function<void(juce::Slider&)> grabbed;
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu() && getProperties().contains("midi") && midiMenu) {
            midiMenu(*this); // sem mexer no valor
            return;
        }
        if (grabbed && getProperties().contains("midi")) grabbed(*this);
        setMouseDragSensitivity(e.mods.isShiftDown() ? 1500 : 250);
        juce::Slider::mouseDown(e);
    }
};

/** O BPM: arrastar na parte inteira anda de 1 em 1; nos milésimos (ou com Ctrl), bem devagar. */
class TempoSlider final : public juce::Slider {
public:
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            if (onMenu) onMenu();
            return;
        }
        fine_ = e.mods.isCtrlDown() || e.getEventRelativeTo(this).x > getWidth() * 6 / 10;
        cents_ = getValue() - std::floor(getValue());
        setMouseDragSensitivity(juce::roundToInt((getMaximum() - getMinimum()) * (fine_ ? 100 : 1.5)));
        juce::Slider::mouseDown(e);
    }
    double snapValue(double value, DragMode mode) override {
        if (mode == notDragging || fine_) return value;
        return std::round(value - cents_) + cents_;
    }
    std::function<void()> onMenu;

private:
    bool fine_ = false;
    double cents_ = 0;
};

/** Diz qual valor do projeto este controle mexe (veja MidiLink), para poder ligar um botão físico. */
inline void tagMidi(juce::Slider& s, int target, int channel = 0, int extra = 0) {
    s.getProperties().set("midi", juce::Array<juce::var>{target, channel, extra});
}

inline void prepareSlider(juce::Slider& s) {
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setColour(juce::Slider::thumbColourId, theme::text);
    s.setWantsKeyboardFocus(false); // o clique passa o teclado para a janela, saindo do campo de nome
    s.setScrollWheelEnabled(false);
    s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff69747d));
    s.setColour(juce::Slider::rotarySliderFillColourId, theme::accent);
}

/** Valor de um parâmetro como o usuário lê. */
inline juce::String describe(zest::Unit unit, double v) {
    using zest::Unit;
    switch (unit) {
        case Unit::Percent: return juce::String(juce::roundToInt(v * 100)) + "%";
        case Unit::Decibels: return juce::String(v, 1) + " dB";
        case Unit::Hertz: return juce::String(v, v < 20 ? 2 : 0) + " Hz";
        case Unit::Millis: return juce::String(juce::roundToInt(v * 1000)) + " ms";
        case Unit::Seconds: return juce::String(v, 1) + " s";
        case Unit::Steps: return juce::String(juce::roundToInt(v)) + " passos";
        case Unit::Ratio: return juce::String(v, 1) + ":1";
        case Unit::Bits: return juce::String(juce::roundToInt(v)) + " bits";
        case Unit::FilterType: {
            const char* const names[] = {"Passa-baixa", "Passa-banda", "Passa-alta"};
            return names[juce::jlimit(0, 2, juce::roundToInt(v))];
        }
        case Unit::Toggle: return v > 0.5 ? juce::String("Sim") : juce::String::fromUTF8("Não");
        case Unit::CompType: return v > 0.5 ? juce::String::fromUTF8("Óptico") : juce::String("FET");
        case Unit::ToneType: {
            const char* const names[] = {"Senoide", "Ruído branco", "Ruído rosa", "Varredura"};
            return juce::String::fromUTF8(names[juce::jlimit(0, 3, juce::roundToInt(v))]);
        }
        case Unit::Key: {
            const char* const names[] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
            return juce::String::fromUTF8(names[juce::jlimit(0, 11, juce::roundToInt(v))]);
        }
        case Unit::ScaleType: {
            const char* const names[] = {"Cromática", "Maior", "Menor"};
            return juce::String::fromUTF8(names[juce::jlimit(0, 2, juce::roundToInt(v))]);
        }
        case Unit::Number: break;
    }
    return juce::String(v, 2);
}

/** Botão giratório com nome: duplo clique volta ao padrão. */
class Knob final : public juce::Component {
public:
    Knob(const juce::String& name, double low, double high, double fallback) : name_(name) {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        prepareSlider(slider);
        slider.setRange(low, high);
        slider.setValue(fallback, juce::dontSendNotification);
        slider.setDoubleClickReturnValue(true, fallback);
        slider.addMouseListener(this, false);
        addAndMakeVisible(slider);
    }
    FineSlider slider;
    std::function<juce::String(double)> format;

    /** Mostra o nome; com o mouse em cima ou arrastando, o valor. */
    void paint(juce::Graphics& g) override {
        const bool showValue = format && slider.isMouseOverOrDragging();
        g.setColour(showValue ? theme::accent : theme::muted);
        g.setFont(theme::font(10));
        g.drawFittedText(i18n::tr(showValue ? format(slider.getValue()) : name_), 0, getHeight() - 14, getWidth(), 14,
                         juce::Justification::centred, 1, 0.7f);
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedBottom(14)); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::String name_;
};
