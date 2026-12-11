// Browser lateral: patterns, instrumentos, efeitos e samples. É desenhado inteiro (sem um
// componente por item), então a lista pode ser refeita durante o próprio clique.
#pragma once
#include "Descriptions.hpp"
#include "Project.hpp"
#include "Theme.hpp"

class Browser final : public juce::Component, public juce::TooltipClient {
public:
    explicit Browser(const Project& project) : project_(project) { refresh(); }

    juce::String getTooltip() override {
        const int y = getMouseXYRelative().y, index = (y - 3) / kRow;
        if (y < 3 || index >= static_cast<int>(rows_.size())) return {};
        const auto& row = rows_[static_cast<size_t>(index)];
        if (row.kind == Kind::Effect) return describeEffect(static_cast<zest::EffectType>(row.value));
        if (row.kind == Kind::Instrument) return describeInstrument(static_cast<zest::Instrument>(row.value));
        if (row.kind == Kind::Sample) return juce::String::fromUTF8("Clique para ouvir");
        return {};
    }

    std::function<void(int)> onPattern;
    std::function<void(zest::Instrument)> onAddInstrument;
    std::function<void(zest::EffectType)> onAddEffect;
    std::function<void(int)> onPreviewChannel;
    std::function<void()> onImport;
    std::function<void()> onResize; // a altura mudou

    enum class Kind { Folder, Pattern, Instrument, Effect, Sample, Import };
    struct Row {
        Kind kind;
        int value = 0;
        juce::String text;
        bool selected = false;
    };
    static constexpr int kRow = 22;

    const std::vector<Row>& rows() const { return rows_; }
    int preferredHeight() const { return static_cast<int>(rows_.size()) * kRow + 6; }

    /** Chame quando o projeto mudar. */
    void refresh() {
        rows_.clear();
        if (folder(0, "Patterns"))
            for (int i = 0; i < static_cast<int>(project_.patterns.size()); ++i)
                rows_.push_back({Kind::Pattern, i, project_.patterns[static_cast<size_t>(i)].name, i == project_.currentPattern});
        if (folder(1, "Instrumentos"))
            for (const auto type : {zest::Instrument::Kick, zest::Instrument::Snare, zest::Instrument::Hat, zest::Instrument::Clap,
                                    zest::Instrument::Tom, zest::Instrument::Rim, zest::Instrument::Cowbell, zest::Instrument::Cymbal,
                                    zest::Instrument::Synth, zest::Instrument::FM, zest::Instrument::Pluck, zest::Instrument::Bass808,
                                    zest::Instrument::Organ})
                rows_.push_back({Kind::Instrument, static_cast<int>(type), "+ " + instrumentName(type)});
        if (folder(2, "Efeitos"))
            for (int i = 0; i < zest::kEffectTypes; ++i)
                rows_.push_back({Kind::Effect, i, "+ " + juce::String(zest::effectInfo(static_cast<zest::EffectType>(i)).name)});
        if (folder(3, "Samples")) {
            for (int i = 0; i < static_cast<int>(project_.channels.size()); ++i) {
                const auto& c = project_.channels[static_cast<size_t>(i)];
                if (c.sample != nullptr) rows_.push_back({Kind::Sample, i, c.sampleName.isNotEmpty() ? c.sampleName : c.name});
            }
            rows_.push_back({Kind::Import, 0, juce::String::fromUTF8("+ Importar áudio…")});
        }
        if (onResize) onResize();
        repaint();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
            const auto& row = rows_[static_cast<size_t>(i)];
            const juce::Rectangle<int> area(0, 3 + i * kRow, getWidth(), kRow);
            if (!g.getClipBounds().intersects(area)) continue;
            const bool folderRow = row.kind == Kind::Folder;
            const float middle = static_cast<float>(area.getCentreY());
            if (folderRow) { // a seta: para baixo se aberta, para o lado se fechada
                juce::Path arrow;
                arrow.addTriangle(6.0f, middle - 2.5f, 12.0f, middle - 2.5f, 9.0f, middle + 3.0f);
                if (closed_[static_cast<size_t>(row.value)])
                    arrow.applyTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, 9.0f, middle));
                g.setColour(theme::text);
                g.fillPath(arrow);
            }
            g.setColour(row.selected ? theme::accent : theme::text);
            g.setFont(theme::font(12, folderRow));
            g.drawText(row.text, area.withTrimmedLeft(folderRow ? 17 : 20).withTrimmedRight(4), juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const int index = (e.y - 3) / kRow;
        if (e.y < 3 || index >= static_cast<int>(rows_.size())) return;
        const Row row = rows_[static_cast<size_t>(index)]; // cópia: a ação pode refazer a lista
        switch (row.kind) {
            case Kind::Folder:
                closed_[static_cast<size_t>(row.value)] = !closed_[static_cast<size_t>(row.value)];
                refresh();
                break;
            case Kind::Pattern: if (onPattern) onPattern(row.value); break;
            case Kind::Instrument: if (onAddInstrument) onAddInstrument(static_cast<zest::Instrument>(row.value)); break;
            case Kind::Effect: if (onAddEffect) onAddEffect(static_cast<zest::EffectType>(row.value)); break;
            case Kind::Sample: if (onPreviewChannel) onPreviewChannel(row.value); break;
            case Kind::Import: if (onImport) onImport(); break;
        }
    }

private:
    /** Adiciona o título da pasta e diz se ela está aberta. */
    bool folder(int index, const char* name) {
        rows_.push_back({Kind::Folder, index, name});
        return !closed_[static_cast<size_t>(index)];
    }
    const Project& project_;
    std::vector<Row> rows_;
    std::array<bool, 4> closed_{};
};

/** O browser com rolagem. */
class BrowserScroll final : public juce::Viewport {
public:
    explicit BrowserScroll(Browser& browser) : browser_(browser) {
        setViewedComponent(&browser, false);
        setScrollBarsShown(true, false);
        setScrollBarThickness(8);
        setWantsKeyboardFocus(false);
        browser.onResize = [this] { fit(); };
    }
    void resized() override {
        juce::Viewport::resized();
        fit();
    }
    void fit() { browser_.setSize(juce::jmax(0, getWidth() - 8), juce::jmax(browser_.preferredHeight(), getHeight())); }

private:
    Browser& browser_;
};
