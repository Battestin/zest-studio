// Controles compartilhados entre o mixer, o Channel Rack e a janela do canal.
#pragma once
#include "Prefs.hpp"
#include "zest/effects.hpp"
#include "zest/engine.hpp"
#include "zest/voice.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

/**
 * Um botão ou fader: 500 pixels de arraste percorrem tudo (com Ctrl, cinco vezes mais devagar), cada clique da
 * roda anda 1/64, ou o que a propriedade "wheel" disser (com Ctrl a metade, com Shift o dobro), e Alt + clique
 * volta ao padrão.
 */
class FineSlider final : public juce::Slider, private juce::Timer {
public:
    FineSlider() { setVelocityModeParameters(1, 1, 0, false); } // Ctrl já tem outro uso aqui
    ~FineSlider() override { stopTimer(); }

    /** Botão direito; a janela principal mostra o menu. */
    static inline std::function<void(juce::Slider&)> midiMenu;
    /** Avisa qual controle a pessoa pegou por último. */
    static inline std::function<void(juce::Slider&)> grabbed;
    /** O que o painel de dicas mostra: o nome e o valor de agora. */
    std::function<juce::String()> hint;
    juce::String getTooltip() override { return hint ? hint() : juce::Slider::getTooltip(); }
    /** Como um valor aparece escrito; sem isto, a caixa de digitar usa o que está na dica. */
    std::function<juce::String(double)> written;

    /** Valores prontos no menu do botão direito: num submenu ou, com `aside`, numa coluna antes dele. */
    struct Choice {
        juce::String name; // vazio: um traço
        double value = 0;
        std::function<void()> action; // no lugar de `value`
    };
    std::vector<Choice> choices;
    bool aside = false;

    void mouseDown(const juce::MouseEvent& e) override {
        settle();
        if (e.mods.isPopupMenu() && midiMenu) {
            if (getProperties().contains("midi") || getProperties().contains("menu")) midiMenu(*this); // sem mexer no valor
            return;
        }
        if (grabbed && getProperties().contains("midi")) grabbed(*this);
        setMouseDragSensitivity(e.mods.isCtrlDown() ? 2500 : 500);
        juce::Slider::mouseDown(e);
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (!isEnabled() || std::abs(wheel.deltaY) < 0.001f) return;
        if (!isTimerRunning() && onDragStart) onDragStart(); // várias voltas seguidas são uma mudança só
        startTimer(400);
        double step = getProperties().getWithDefault("wheel", 1.0 / 64);
        step *= e.mods.isCtrlDown() ? 0.5 : e.mods.isShiftDown() ? 2 : 1;
        if (getInterval() > 0) step = juce::jmax(step, getInterval() / (getMaximum() - getMinimum()));
        const bool up = (wheel.deltaY > 0) != wheel.isReversed;
        setValue(proportionOfLengthToValue(juce::jlimit(0.0, 1.0, valueToProportionOfLength(getValue()) + (up ? step : -step))), juce::sendNotificationSync);
    }

private:
    void settle() {
        if (!isTimerRunning()) return;
        stopTimer();
        if (onDragEnd) onDragEnd();
    }
    void timerCallback() override { settle(); }
};

/** Rolagem fina: um traço curto entre duas setinhas, sem trilho. */
class ThinScroll final : public juce::Component {
public:
    explicit ThinScroll(bool vertical) : vertical_(vertical) { setWantsKeyboardFocus(false); }
    std::function<void()> onMove;
    juce::Colour ink{0xff1d262b}, arrows{0xff20292e};
    double fixed = 0; // o tamanho do traço; 0: conforme o que está à vista
    float inset = 6;  // da ponta até a setinha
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
        g.setColour(isMouseOverOrDragging() ? ink.interpolatedWith(juce::Colour(0xffdfe5e8), 0.7f) : ink);
        g.fillRoundedRectangle(vertical_ ? juce::Rectangle<float>(middle - 1.5f, thumb.getStart(), 3, thumb.getLength())
                                         : juce::Rectangle<float>(thumb.getStart(), middle - 1.5f, thumb.getLength(), 3), 1);
        g.setColour(arrows);
        for (const float side : {-1.0f, 1.0f}) {
            const float at = side < 0 ? inset : static_cast<float>(extent()) - inset;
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
        const double length = fixed > 0 ? fixed : total_ <= 0 ? room : juce::jlimit(juce::jmin(22.0, room), room, room * seen_ / total_);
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

/** Como o valor cresce enquanto o knob gira. */
enum class Law { Straight, Gain, Geometric, Slow, Cutoff };
inline juce::NormalisableRange<double> rangeOf(double low, double high, Law law) {
    using Range = juce::NormalisableRange<double>;
    const auto curve = [&](std::function<double(double)> at, std::function<double(double)> back) {
        return Range(low, high, [at, low, high](double, double, double p) { return juce::jlimit(low, high, at(p)); },
                     [back](double, double, double v) { return juce::jlimit(0.0, 1.0, back(v)); });
    };
    switch (law) {
        case Law::Gain: {
            const double top = zest::volumeKnob(static_cast<float>(high));
            return curve([top](double p) { return zest::volumeGain(static_cast<float>(p * top)); },
                         [top](double v) { return zest::volumeKnob(static_cast<float>(v)) / top; });
        }
        case Law::Geometric:
            return curve([=](double p) { return low * std::pow(high / low, p); }, [=](double v) { return std::log(v / low) / std::log(high / low); });
        case Law::Slow: { // quase tudo do giro fica nos valores curtos
            constexpr double kBend = 5.4;
            const double full = std::exp(kBend) - 1;
            return curve([=](double p) { return high * (std::exp(kBend * p) - 1) / full; }, [=](double v) { return std::log(v / high * full + 1) / kBend; });
        }
        case Law::Cutoff: // todo aberto, o filtro sai do caminho
            return curve([=](double p) { return p > 0.9999 ? high : zest::cutoffAt(static_cast<float>(p)); },
                         [](double v) { return v >= zest::kHighCutoff ? 1.0 : zest::cutoffKnob(static_cast<float>(v)); });
        case Law::Straight: break;
    }
    return Range(low, high);
}

inline void prepareSlider(juce::Slider& s) {
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setColour(juce::Slider::thumbColourId, theme::text);
    s.setWantsKeyboardFocus(false); // o clique passa o teclado para a janela, saindo do campo de nome
    s.setScrollWheelEnabled(false);
    s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff69747d));
    s.setColour(juce::Slider::rotarySliderFillColourId, theme::accent);
}

/** "passos:tiques", com 24 tiques por passo. */
inline juce::String lengthText(double steps) {
    const int ticks = juce::roundToInt(steps * 24);
    return juce::String(ticks / 24) + ":" + juce::String(ticks % 24).paddedLeft('0', 2);
}
/** De quantos em quantos passos uma nota toca de novo dentro da própria duração. */
struct Repeat {
    const char* name;
    float steps;
};
inline constexpr Repeat kRepeats[] = {{"Desligado", 0}, {"1/4 (Tempo)", 4}, {"1/8 pontuada", 3}, {"1/4 tercina", 8 / 3.0f}, {"1/8", 2}, {"1/16 pontuada", 1.5f}, {"1/8 tercina", 4 / 3.0f},
                                      {"1/16 (Passo)", 1}, {"1/32 pontuada", 0.75f}, {"1/16 tercina", 2 / 3.0f}, {"1/32 (Meio passo)", 0.5f}, {"1/64 pontuada", 0.375f},
                                      {"1/32 tercina", 1 / 3.0f}, {"1/64 (Quarto de passo)", 0.25f}, {"1/64 tercina", 1 / 6.0f}};
/** Qual delas é a mais parecida com aquele valor. */
inline int repeatIndex(float steps) {
    int best = 0;
    if (steps > 0)
        for (int i = 1; i < static_cast<int>(std::size(kRepeats)); ++i)
            if (best == 0 || std::abs(kRepeats[i].steps - steps) < std::abs(kRepeats[best].steps - steps)) best = i;
    return best;
}
/** A posição do botão, os decibéis e quantas vezes o som. */
inline juce::String volumeText(double knob, float gain) {
    return juce::String(juce::roundToInt(knob * 100)) + "%  " + (gain <= 0.00001f ? juce::String("-INF") : juce::String(20 * std::log10(gain), 1)) + "dB  " + juce::String(gain, 2);
}
/** O dó central é o C5. */
inline juce::StringArray& noteNames() {
    static juce::StringArray now;
    return now;
}
/** Lê de novo como as notas são escritas: em inglês, alemão ou solfejo, com sustenidos ou bemóis. */
inline void noteNamesChanged() {
    static const char* const kWhite[3][7] = {{"C", "D", "E", "F", "G", "A", "B"}, {"C", "D", "E", "F", "G", "A", "H"}, {"do", "re", "mi", "fa", "sol", "la", "si"}};
    static constexpr int kPlace[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    const int style = juce::jlimit(0, 2, prefs::number("notas.nomes", 0));
    const bool flats = prefs::number("notas.bemois", 0) == 1;
    juce::StringArray names;
    for (int k = 0; k < 12; ++k) {
        const bool black = k > 0 && kPlace[k] == kPlace[k - 1];
        if (!black) names.add(kWhite[style][kPlace[k]]);
        else if (!flats) names.add(kWhite[style][kPlace[k]] + juce::String(style == 1 ? "is" : "#"));
        else if (style == 1) names.add(k == 10 ? "B" : k == 3 ? "Es" : k == 8 ? "As" : kWhite[style][kPlace[k] + 1] + juce::String("es"));
        else names.add(kWhite[style][kPlace[k] + 1] + juce::String("b"));
    }
    noteNames() = names;
}
inline juce::String noteName(int key) {
    if (noteNames().isEmpty()) noteNamesChanged();
    return noteNames()[(key % 12 + 12) % 12] + juce::String(key / 12);
}
/** A afinação de uma nota, em semitons, escrita em cents. */
inline juce::String centsText(float semitones) {
    const int cents = juce::roundToInt(semitones * 10) * 10;
    return (cents > 0 ? "+" : "") + juce::String(cents) + " cents";
}
/** A posição do pan: "Centro", "30% esquerda". */
inline juce::String sideText(double v) {
    if (std::abs(v) < 0.005) return i18n::tr("Centro");
    return juce::String(juce::roundToInt(std::abs(v) * 100)) + "% " + i18n::tr(v < 0 ? "esquerda" : "direita");
}
/** A separação estéreo: 0 é o som original. */
inline juce::String separationText(double v) {
    return std::abs(v) < 0.005 ? i18n::tr("Original") : juce::String(juce::roundToInt(std::abs(v) * 100)) + "% " + i18n::tr(v > 0 ? "junto" : "separado");
}
/** Um controle de um canal do mixer (zest::StripControl), pela posição dele. */
inline juce::String stripText(int control, float v) {
    if (control == zest::kStripVolume || control >= zest::kStripRoute) return volumeText(v, zest::volumeGain(v));
    if (control == zest::kStripPan) return sideText(v);
    if (control == zest::kStripSeparation) return separationText(v);
    if (control >= zest::kStripEqGain && control < zest::kStripEqFrequency) return juce::String(v, 1) + "dB";
    if (control >= zest::kStripEqFrequency && control < zest::kStripEqWidth) return juce::String(juce::roundToInt(zest::eqFrequency(v))) + "Hz";
    return juce::String(v, 2);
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
        case Unit::Length: return lengthText(v);
        case Unit::Limit: return v >= zest::kLongestNote ? juce::String("Sem limite") : lengthText(v);
        case Unit::Cents: return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v * 100)) + " cents";
        case Unit::Volume: return volumeText(v, zest::volumeGain(static_cast<float>(v)));
        case Unit::Note: return noteName(juce::roundToInt(v));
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
        g.setFont(theme::font(9.8f));
        g.drawFittedText(i18n::tr(showValue ? format(slider.getValue()) : name_), 0, getHeight() - 14, getWidth(), 14,
                         juce::Justification::centred, 1, 0.7f);
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedBottom(14)); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::String name_;
};
