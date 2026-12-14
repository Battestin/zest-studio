// A escolha do microfone (ou outra entrada de áudio) na janela de configurações.
#pragma once
#include "I18n.hpp"
#include "Look.hpp"

/** O que a interface precisa saber e pedir sobre a entrada de áudio. */
struct InputControl {
    std::function<juce::StringArray()> devices;   // entradas que o sistema oferece
    std::function<juce::String()> current;        // a ligada, ou vazio
    std::function<void(const juce::String&)> pick; // vazio desliga
    std::function<int()> mode;                    // 0 estéreo, 1 só o canal 1, 2 só o canal 2
    std::function<void(int)> setMode;
    std::function<bool()> monitoring;
    std::function<void()> toggleMonitor;
    std::function<float()> level;                 // pico recente da entrada
};

/** O nome que a pessoa reconhece (o ALSA chama o microfone padrão de "Default ALSA Output"). */
inline juce::String inputLabel(const juce::String& device) {
    if (device.startsWith("Default ALSA")) return i18n::tr(theme::utf8("Padrão do sistema"));
    return device.upToFirstOccurrenceOf("; Direct hardware", false, false).replace("; Front output / input", " (front)");
}

/** Barra de nível da entrada: mostra na hora se o microfone está ouvindo. */
class LevelBar final : public juce::Component {
public:
    void set(float peak) {
        const float next = juce::jmax(juce::jlimit(0.0f, 1.0f, std::sqrt(peak)), level_ * 0.85f);
        if (std::abs(next - level_) < 0.005f) return;
        level_ = next;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        g.setColour(juce::Colour(0xff15171a));
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        g.setColour(level_ > 0.95f ? juce::Colours::red : juce::Colour(0xff7dd87d));
        g.fillRoundedRectangle(getLocalBounds().toFloat().withWidth(level_ * static_cast<float>(getWidth())), 2.0f);
    }

private:
    float level_ = 0;
};

class InputSection final : public juce::Component, private juce::Timer {
public:
    explicit InputSection(InputControl control) : control_(std::move(control)) {
        title_.setText(i18n::tr(theme::utf8("Entrada de áudio (microfone)")), juce::dontSendNotification);
        channel_.addItem(i18n::tr(theme::utf8("Estéreo (canais 1 e 2)")), 1);
        channel_.addItem(i18n::tr("Mono: canal 1"), 2);
        channel_.addItem(i18n::tr("Mono: canal 2"), 3);
        channel_.setSelectedId(control_.mode() + 1, juce::dontSendNotification);
        channel_.onChange = [this] { control_.setMode(channel_.getSelectedId() - 1); };
        monitor_.setButtonText(i18n::tr("Ouvir a entrada (use fones)"));
        monitor_.onClick = [this] {
            control_.toggleMonitor();
            monitor_.setToggleState(control_.monitoring(), juce::dontSendNotification);
        };
        device_.onChange = [this] {
            const int id = device_.getSelectedId();
            if (id > 0) control_.pick(id == 1 ? juce::String() : names_[id - 2]);
            fill();
        };
        for (juce::Component* c : std::initializer_list<juce::Component*>{&title_, &device_, &channel_, &monitor_, &level_})
            addAndMakeVisible(c);
        fill();
        startTimerHz(20);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(20, 4);
        title_.setBounds(r.removeFromTop(22));
        device_.setBounds(r.removeFromTop(26));
        r.removeFromTop(6);
        channel_.setBounds(r.removeFromTop(26));
        r.removeFromTop(6);
        level_.setBounds(r.removeFromTop(8));
        r.removeFromTop(4);
        monitor_.setBounds(r.removeFromTop(24));
    }
    juce::ComboBox& deviceBox() { return device_; }

private:
    void fill() {
        names_ = control_.devices();
        device_.clear(juce::dontSendNotification);
        device_.addItem(i18n::tr("(nenhuma)"), 1);
        for (int i = 0; i < names_.size(); ++i) device_.addItem(inputLabel(names_[i]), i + 2);
        const auto now = control_.current();
        device_.setSelectedId(now.isEmpty() ? 1 : names_.indexOf(now) + 2, juce::dontSendNotification);
        monitor_.setToggleState(control_.monitoring(), juce::dontSendNotification);
    }
    void timerCallback() override { level_.set(control_.level()); }

    InputControl control_;
    juce::StringArray names_;
    juce::Label title_;
    juce::ComboBox device_, channel_;
    juce::ToggleButton monitor_;
    LevelBar level_;
};
