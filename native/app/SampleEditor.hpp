// Editor de áudio: a forma de onda do canal, um trecho selecionável e as operações.
#pragma once
#include "Project.hpp"
#include "SampleEdit.hpp"
#include "Look.hpp"

class SampleEditor final : public juce::Component {
public:
    explicit SampleEditor(Project& project) : project_(project) {
        add("Inverter", "Toca de trás para a frente", [](const sample::Data& d, sample::Range r) { return sample::reverse(d, r); });
        add("Normalizar", "Aumenta até o volume máximo sem estourar", [](const sample::Data& d, sample::Range r) { return sample::normalise(d, r); });
        add("+3 dB", "Mais alto", [](const sample::Data& d, sample::Range r) { return sample::gain(d, r, 1.4125f); });
        add("-3 dB", "Mais baixo", [](const sample::Data& d, sample::Range r) { return sample::gain(d, r, 0.7079f); });
        add("Fade in", "Começa do silêncio", [](const sample::Data& d, sample::Range r) { return sample::fadeIn(d, r); });
        add("Fade out", "Termina em silêncio", [](const sample::Data& d, sample::Range r) { return sample::fadeOut(d, r); });
        add("Silenciar", "Zera o trecho", [](const sample::Data& d, sample::Range r) { return sample::silence(d, r); });
        add("Recortar", "Fica só com o trecho selecionado", [](const sample::Data& d, sample::Range r) { return sample::crop(d, r); }, true);
        add("Apagar", "Tira o trecho selecionado", [](const sample::Data& d, sample::Range r) { return sample::remove(d, r); }, true);
        add("Aparar silêncio", "Tira o silêncio do começo e do fim", [](const sample::Data& d, sample::Range) { return sample::trimSilence(d); });
        add("Mais lento", "10% mais comprido, no mesmo tom", [](const sample::Data& d, sample::Range) { return sample::stretch(d, 1.1); });
        add("Mais rápido", "10% mais curto, no mesmo tom", [](const sample::Data& d, sample::Range) { return sample::stretch(d, 1 / 1.1); });
        add("Tom +1", "Um semitom acima, na mesma duração", [](const sample::Data& d, sample::Range) { return sample::pitch(d, 1); });
        add("Tom -1", "Um semitom abaixo, na mesma duração", [](const sample::Data& d, sample::Range) { return sample::pitch(d, -1); });
        listen_.setWantsKeyboardFocus(false);
        listen_.onClick = [this] { if (onPreview) onPreview(); };
        addAndMakeVisible(listen_);
    }

    std::function<void()> onCheckpoint, onPreview;
    /** O áudio do canal mudou; `before` é a duração anterior, em segundos. */
    std::function<void(int channel, double before)> onChanged;

    /** Chame quando o canal selecionado ou o projeto mudar. */
    void refresh() {
        const auto* audio = current();
        if (audio != shown_) {
            shown_ = audio;
            selection_ = {};
        }
        for (auto* b : buttons_) b->setEnabled(audio != nullptr && (!needsSelection_.contains(b) || hasSelection()));
        listen_.setEnabled(audio != nullptr);
        repaint();
    }

    sample::Range selection() const { return selection_; }
    void select(sample::Range r) {
        selection_ = r;
        refresh();
    }
    juce::Button* button(const juce::String& name) {
        for (auto* b : buttons_)
            if (b->getButtonText() == name) return b;
        return nullptr;
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        const auto area = wave();
        theme::drawBox(g, area.toFloat(), theme::panel2);
        const auto* audio = current();
        g.setFont(theme::font(12));
        if (audio == nullptr) {
            g.setColour(theme::muted);
            g.drawFittedText(theme::utf8("Este canal não tem áudio. Selecione um canal Sampler ou um bloco de áudio."),
                             area.reduced(12), juce::Justification::centred, 2);
            return;
        }
        const auto length = audio->left.size();
        if (hasSelection()) {
            g.setColour(theme::accent.withAlpha(0.22f));
            g.fillRect(juce::Rectangle<int>::leftTopRightBottom(xOf(selection_.from), area.getY(), xOf(selection_.to), area.getBottom()));
        }
        g.setColour(theme::green);
        const float middle = static_cast<float>(area.getCentreY()), half = static_cast<float>(area.getHeight()) * 0.46f;
        for (int x = 1; x < area.getWidth() - 1; ++x) {
            const auto from = static_cast<size_t>(static_cast<double>(x) / area.getWidth() * static_cast<double>(length));
            const auto to = std::min(length, static_cast<size_t>(static_cast<double>(x + 1) / area.getWidth() * static_cast<double>(length)) + 1);
            float top = 0;
            for (size_t i = from; i < to; i += 1 + (to - from) / 256) top = std::max(top, std::fabs(audio->left[i]));
            const float h = std::max(0.5f, std::min(1.0f, top) * half);
            g.fillRect(static_cast<float>(area.getX() + x), middle - h, 1.0f, h * 2);
        }
        g.setColour(theme::muted);
        const double total = secondsOf(*audio);
        auto text = juce::String(total, 2) + " s";
        if (hasSelection())
            text = "Trecho: " + juce::String(static_cast<double>(selection_.to - selection_.from) / audio->rate, 2) + " s de " + text;
        else
            text += theme::utf8(" · arraste para escolher um trecho");
        g.drawText(text, area.reduced(6, 2), juce::Justification::topRight);
    }

    void resized() override {
        int x = 8, y = getHeight() - 60;
        auto place = [&](juce::Button& b) {
            const int w = juce::jmax(52, 18 + b.getButtonText().length() * 7);
            if (x + w > getWidth() - 8) {
                x = 8;
                y += 28;
            }
            b.setBounds(x, y, w, 24);
            x += w + 4;
        };
        place(listen_);
        for (auto* b : buttons_) place(*b);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (current() == nullptr || !wave().contains(e.getPosition())) return;
        anchor_ = sampleAt(e.x);
        select({});
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (current() == nullptr || !wave().contains(e.getMouseDownPosition())) return;
        const auto at = sampleAt(e.x);
        select({std::min(anchor_, at), std::max(anchor_, at)});
    }
    void mouseDoubleClick(const juce::MouseEvent&) override { select({}); }

    juce::Rectangle<int> wave() const { return {8, 8, juce::jmax(10, getWidth() - 16), juce::jmax(10, getHeight() - 76)}; }

private:
    using Operation = std::function<sample::Data(const sample::Data&, sample::Range)>;

    int channelIndex() const { return project_.currentChannel; }
    const zest::SampleData* current() const {
        if (channelIndex() < 0 || channelIndex() >= static_cast<int>(project_.channels.size())) return nullptr;
        return project_.channels[static_cast<size_t>(channelIndex())].sample.get();
    }
    bool hasSelection() const { return selection_.to > selection_.from + 1; }
    int xOf(size_t at) const {
        const auto* audio = current();
        return wave().getX() + juce::roundToInt(static_cast<double>(at) / static_cast<double>(audio->left.size()) * wave().getWidth());
    }
    size_t sampleAt(int x) const {
        const double at = juce::jlimit(0.0, 1.0, static_cast<double>(x - wave().getX()) / wave().getWidth());
        return static_cast<size_t>(at * static_cast<double>(current()->left.size()));
    }

    void add(const char* name, const char* tip, Operation operation, bool needsSelection = false) {
        auto* b = buttons_.add(new juce::TextButton(theme::utf8(name)));
        b->setTooltip(theme::utf8(tip));
        b->setWantsKeyboardFocus(false);
        b->onClick = [this, operation, needsSelection] { apply(operation, needsSelection); };
        if (needsSelection) needsSelection_.add(b);
        addAndMakeVisible(b);
    }

    void apply(const Operation& operation, bool dropsSelection) {
        const auto* audio = current();
        if (audio == nullptr) return;
        juce::MouseCursor::showWaitCursor(); // esticar um áudio longo leva alguns segundos
        auto next = operation(*audio, selection_);
        juce::MouseCursor::hideWaitCursor();
        if (next.left.size() < 2 || static_cast<double>(next.left.size()) > next.rate * kMaxClipSeconds) return;
        const double before = secondsOf(*audio);
        const bool sameLength = next.left.size() == audio->left.size();
        const auto kept = selection_;
        if (onCheckpoint) onCheckpoint();
        const int index = channelIndex();
        project_.channels[static_cast<size_t>(index)].sample = std::make_shared<const zest::SampleData>(std::move(next));
        shown_ = current();
        selection_ = sameLength && !dropsSelection ? kept : sample::Range{};
        if (onChanged) onChanged(index, before);
        refresh();
    }

    Project& project_;
    juce::OwnedArray<juce::TextButton> buttons_;
    juce::Array<juce::Button*> needsSelection_;
    juce::TextButton listen_{juce::String::fromUTF8("▶ Ouvir")};
    const zest::SampleData* shown_ = nullptr;
    sample::Range selection_;
    size_t anchor_ = 0;
};
