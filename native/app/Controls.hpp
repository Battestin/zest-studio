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
    /** O que o painel de dicas mostra: o nome e o valor de agora. */
    std::function<juce::String()> hint;
    juce::String getTooltip() override { return hint ? hint() : juce::Slider::getTooltip(); }
};

/** Rolagem fina: um traço curto entre duas setinhas, sem trilho. */
class ThinScroll final : public juce::Component {
public:
    explicit ThinScroll(bool vertical) : vertical_(vertical) { setWantsKeyboardFocus(false); }
    std::function<void()> onMove;
    double start() const { return start_; }
    /** Quanto existe, quanto cabe à vista e quanto cada setinha anda. */
    void setRange(double total, double seen, double step) {
        total_ = total;
        seen_ = juce::jmin(seen, total);
        step_ = step;
        start_ = juce::jlimit(0.0, total_ - seen_, start_);
        repaint();
    }
    void setStart(double start) {
        start = juce::jlimit(0.0, juce::jmax(0.0, total_ - seen_), start);
        if (juce::exactlyEqual(start, start_)) return;
        start_ = start;
        repaint();
        if (onMove) onMove();
    }
    void paint(juce::Graphics& g) override {
        const float middle = static_cast<float>(vertical_ ? getWidth() : getHeight()) * 0.5f;
        const auto thumb = thumbSpan();
        g.setColour(juce::Colour(isMouseOverOrDragging() ? 0xffa9b4ba : 0xff1d262b));
        g.fillRoundedRectangle(vertical_ ? juce::Rectangle<float>(middle - 1.5f, thumb.getStart(), 3, thumb.getLength())
                                         : juce::Rectangle<float>(thumb.getStart(), middle - 1.5f, thumb.getLength(), 3), 1);
        g.setColour(juce::Colour(0xff20292e));
        for (const float side : {-1.0f, 1.0f}) {
            const float at = side < 0 ? 5.0f : static_cast<float>(extent()) - 5;
            juce::Path p;
            const auto point = [&](float along, float across) { return vertical_ ? juce::Point<float>(middle + across, at + along) : juce::Point<float>(at + along, middle + across); };
            p.startNewSubPath(point(-side * 1.4f, -3));
            p.lineTo(point(side * 1.4f, 0));
            p.lineTo(point(-side * 1.4f, 3));
            g.strokePath(p, juce::PathStrokeType(1.4f));
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int at = vertical_ ? e.y : e.x;
        const auto thumb = thumbSpan();
        held_ = start_;
        moving_ = false;
        if (at < kEnd) setStart(start_ - step_);
        else if (at >= extent() - kEnd) setStart(start_ + step_);
        else if (static_cast<float>(at) < thumb.getStart()) setStart(start_ - seen_);
        else if (static_cast<float>(at) > thumb.getEnd()) setStart(start_ + seen_);
        else moving_ = true;
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        const double room = static_cast<double>(static_cast<float>(extent() - 2 * kEnd) - thumbSpan().getLength());
        if (moving_ && room > 0) setStart(held_ + (vertical_ ? e.getDistanceFromDragStartY() : e.getDistanceFromDragStartX()) * (total_ - seen_) / room);
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    static constexpr int kEnd = 12;
    int extent() const { return vertical_ ? getHeight() : getWidth(); }
    juce::Range<float> thumbSpan() const {
        const double room = juce::jmax(1, extent() - 2 * kEnd);
        const double length = total_ <= 0 ? room : juce::jlimit(juce::jmin(22.0, room), room, room * seen_ / total_);
        const double from = total_ > seen_ ? (room - length) * start_ / (total_ - seen_) : 0;
        return juce::Range<float>::withStartAndLength(static_cast<float>(kEnd + from), static_cast<float>(length));
    }
    bool vertical_, moving_ = false;
    double total_ = 1, seen_ = 1, step_ = 1, start_ = 0, held_ = 0;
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
