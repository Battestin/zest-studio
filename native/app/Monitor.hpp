// Monitor de desempenho dos plugins: quanto tempo cada efeito do mixer gasta, do mais pesado ao mais leve.
#pragma once
#include "Dialog.hpp"

class PluginMonitor final : public Dialog, private juce::Timer {
public:
    struct Row {
        juce::String name, where;
        double percent = 0; // da duração do bloco de áudio
        int insert = 0, slot = 0;
        bool on = true;
    };
    PluginMonitor() : Dialog("Monitor de desempenho dos plugins") {
        setSize(520, 380);
        startTimer(500);
        head_.set("Efeito");
        for (auto* t : {&head_, &where_, &cost_, &total_}) addAndMakeVisible(t);
        where_.set("Canal do mixer");
        cost_.set("CPU");
        cost_.where = juce::Justification::centredRight;
    }
    std::function<std::vector<Row>()> read;
    std::function<juce::String()> summary;
    std::function<void(const Row&)> onOpen;

    void layout() override {
        head_.setBounds(14, 32, 200, 18);
        where_.setBounds(230, 32, 160, 18);
        cost_.setBounds(getWidth() - 120, 32, 100, 18);
        total_.setBounds(14, getHeight() - 26, getWidth() - 28, 18);
    }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        const juce::Rectangle<int> list(8, 52, getWidth() - 16, getHeight() - 84);
        theme::drawBox(g, list.toFloat(), juce::Colour(0xff2a3237));
        g.setFont(theme::font(12.6f));
        if (rows_.empty()) {
            g.setColour(theme::muted);
            theme::drawText(g, i18n::tr("Nenhum efeito no mixer."), list, juce::Justification::centred);
            return;
        }
        for (int i = 0; i < juce::jmin(kLines, static_cast<int>(rows_.size())); ++i) {
            const auto& r = rows_[static_cast<size_t>(i)];
            const auto line = lineArea(i);
            g.setColour(theme::accent.withAlpha(0.35f));
            g.fillRect(line.withWidth(juce::roundToInt(static_cast<double>(line.getWidth()) * juce::jlimit(0.0, 1.0, r.percent / 100))));
            g.setColour(theme::text.withAlpha(r.on ? 1.0f : 0.4f));
            theme::drawText(g, i18n::tr(r.name), line.getX() + 4, line.getY(), 206, line.getHeight(), juce::Justification::centredLeft, true);
            theme::drawText(g, r.where, 230, line.getY(), 160, line.getHeight(), juce::Justification::centredLeft, true);
            theme::drawText(g, juce::String(r.percent, 2) + "%", getWidth() - 120, line.getY(), 98, line.getHeight(), juce::Justification::centredRight);
        }
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        for (int i = 0; i < juce::jmin(kLines, static_cast<int>(rows_.size())); ++i)
            if (lineArea(i).contains(e.getPosition()) && onOpen) onOpen(rows_[static_cast<size_t>(i)]);
    }

private:
    static constexpr int kLines = 14;
    juce::Rectangle<int> lineArea(int i) const { return {10, 55 + i * 20, getWidth() - 20, 19}; }
    void timerCallback() override {
        if (read) rows_ = read();
        std::sort(rows_.begin(), rows_.end(), [](const Row& a, const Row& b) { return a.percent > b.percent; });
        if (summary) total_.set(summary());
        repaint();
    }
    std::vector<Row> rows_;
    Text head_, where_, cost_, total_;
};
