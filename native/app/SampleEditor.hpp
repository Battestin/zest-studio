// Editor de áudio: a forma de onda do canal, um trecho selecionável e as operações.
#pragma once
#include "Project.hpp"
#include "I18n.hpp"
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
        add("Aparar", "Fica só com o trecho selecionado", [](const sample::Data& d, sample::Range r) { return sample::crop(d, r); }, true);
        add("Apagar", "Tira o trecho selecionado", [](const sample::Data& d, sample::Range r) { return sample::remove(d, r); }, true);
        add("Aparar silêncio", "Tira o silêncio do começo e do fim", [](const sample::Data& d, sample::Range) { return sample::trimSilence(d); });
        add("Mais lento", "10% mais comprido, no mesmo tom", [](const sample::Data& d, sample::Range) { return sample::stretch(d, 1.1); });
        add("Mais rápido", "10% mais curto, no mesmo tom", [](const sample::Data& d, sample::Range) { return sample::stretch(d, 1 / 1.1); });
        add("Tom +1", "Um semitom acima, na mesma duração", [](const sample::Data& d, sample::Range) { return sample::pitch(d, 1); });
        add("Tom -1", "Um semitom abaixo, na mesma duração", [](const sample::Data& d, sample::Range) { return sample::pitch(d, -1); });
        add("Voz +1", "Um semitom acima sem ficar com voz de esquilo (para voz ou um instrumento só)",
            [](const sample::Data& d, sample::Range) { return sample::voicePitch(d, 1); });
        add("Voz -1", "Um semitom abaixo mantendo o timbre da voz",
            [](const sample::Data& d, sample::Range) { return sample::voicePitch(d, -1); });
        loop_.setTooltip(i18n::tr(theme::utf8("O trecho selecionado passa a se repetir enquanto a nota durar")));
        loop_.onClick = [this] { setLoop(); };
        slice_.setTooltip(i18n::tr(theme::utf8("Acha onde cada som começa e põe um em cada tecla, a partir do dó central")));
        slice_.onClick = [this] { slice(); };
        all_.setTooltip(i18n::tr(theme::utf8("Volta a mostrar o áudio inteiro (a roda do mouse aproxima)")));
        all_.onClick = [this] {
            viewFrom_ = 0;
            viewTo_ = 1;
            refresh();
        };
        multi_.setTooltip(i18n::tr(theme::utf8("Um arquivo para cada faixa de notas: escolha vários com a nota no nome, como Piano C4")));
        multi_.onClick = [this] { if (onMultisample) onMultisample(); };
        listen_.onClick = [this] { if (onPreview) onPreview(); };
        for (auto* b : {&listen_, &loop_, &slice_, &all_, &multi_}) {
            b->setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        }
    }

    /** O trecho selecionado vira o loop do canal. */
    void setLoop() {
        const auto* audio = current();
        if (audio == nullptr || !hasSelection()) return;
        if (onCheckpoint) onCheckpoint();
        auto& config = project_.channels[static_cast<size_t>(channelIndex())].config;
        const auto size = static_cast<float>(audio->left.size());
        config.loopStart = static_cast<float>(selection_.from) / size;
        config.loopEnd = static_cast<float>(selection_.to) / size;
        config.loopOn = true;
        if (config.sampleMode == zest::SampleMode::Slices) config.sampleMode = zest::SampleMode::Whole;
        if (onSettings) onSettings();
        refresh();
    }
    void slice() {
        const auto* audio = current();
        if (audio == nullptr) return;
        const auto starts = sample::onsets(*audio, 0.5f, zest::kMaxSlices);
        if (onCheckpoint) onCheckpoint();
        auto& config = project_.channels[static_cast<size_t>(channelIndex())].config;
        config.slices = static_cast<int>(starts.size());
        for (size_t i = 0; i < starts.size(); ++i)
            config.slice[i] = static_cast<float>(starts[i]) / static_cast<float>(audio->left.size());
        config.sampleMode = zest::SampleMode::Slices;
        if (onSettings) onSettings();
        refresh();
    }
    /** Copia, recorta ou cola o trecho selecionado (Ctrl+C, Ctrl+X, Ctrl+V). */
    bool keyPressed(const juce::KeyPress& key) override {
        if (!key.getModifiers().isCtrlDown() && !key.getModifiers().isCommandDown()) return false;
        const auto* audio = current();
        const int code = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(key.getKeyCode() & 0xff));
        if (audio == nullptr) return false;
        if (code == 'A') {
            select({0, audio->left.size()});
            return true;
        }
        if ((code == 'C' || code == 'X') && hasSelection()) {
            copied_ = std::make_shared<const zest::SampleData>(sample::crop(*audio, selection_));
            if (code == 'X') apply([](const sample::Data& d, sample::Range r) { return sample::remove(d, r); }, true);
            return true;
        }
        if (code == 'V' && copied_ != nullptr) {
            const auto where = hasSelection() ? selection_ : sample::Range{anchor_, anchor_};
            apply([this, where](const sample::Data& d, sample::Range) { return sample::insert(d, where, *copied_); }, true);
            return true;
        }
        return false;
    }
    bool hasClipboard() const { return copied_ != nullptr; }
    const zest::SampleData& clipboard() const { return *copied_; }

    double viewStart() const { return viewFrom_; }
    double viewEnd() const { return viewTo_; }

    std::function<void()> onCheckpoint, onPreview;
    std::function<void()> onSettings; // mudou o loop ou as fatias do canal
    std::function<void()> onMultisample; // pediram para escolher vários arquivos
    /** O áudio do canal mudou; `before` é a duração anterior, em segundos. */
    std::function<void(int channel, double before)> onChanged;

    /** Chame quando o canal selecionado ou o projeto mudar. */
    void refresh() {
        const auto* audio = current();
        if (audio != shown_) {
            shown_ = audio;
            selection_ = {};
            viewFrom_ = 0;
            viewTo_ = 1;
        }
        for (auto* b : buttons_) b->setEnabled(audio != nullptr && (!needsSelection_.contains(b) || hasSelection()));
        listen_.setEnabled(audio != nullptr);
        slice_.setEnabled(audio != nullptr);
        loop_.setEnabled(audio != nullptr && hasSelection());
        all_.setEnabled(viewTo_ - viewFrom_ < 0.999);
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
            g.drawFittedText(i18n::tr(theme::utf8("Este canal não tem áudio. Selecione um canal Sampler ou um clipe de áudio.")),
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
        const double first = viewFrom_ * static_cast<double>(length), shown = (viewTo_ - viewFrom_) * static_cast<double>(length);
        for (int x = 1; x < area.getWidth() - 1; ++x) {
            const auto from = std::min(length, static_cast<size_t>(first + static_cast<double>(x) / area.getWidth() * shown));
            const auto to = std::min(length, static_cast<size_t>(first + static_cast<double>(x + 1) / area.getWidth() * shown) + 1);
            float top = 0;
            for (size_t i = from; i < to; i += 1 + (to - from) / 256) top = std::max(top, std::fabs(audio->left[i]));
            const float h = std::max(0.5f, std::min(1.0f, top) * half);
            g.fillRect(static_cast<float>(area.getX() + x), middle - h, 1.0f, h * 2);
        }
        const auto& config = project_.channels[static_cast<size_t>(channelIndex())].config;
        const auto mark = [&](float fraction, juce::Colour colour) {
            if (fraction < viewFrom_ || fraction > viewTo_) return;
            g.setColour(colour);
            g.fillRect(xOf(static_cast<size_t>(static_cast<double>(fraction) * static_cast<double>(length))), area.getY() + 1, 2,
                       area.getHeight() - 2);
        };
        if (config.loopOn && config.loopEnd > config.loopStart) {
            mark(config.loopStart, theme::accent);
            mark(config.loopEnd, theme::accent);
        }
        if (config.sampleMode == zest::SampleMode::Slices)
            for (int i = 0; i < config.slices; ++i) mark(config.slice[i], juce::Colours::white.withAlpha(0.7f));
        else // multisample: onde cada arquivo começa e em que nota ele está
            for (int i = 0; i < config.zones; ++i) {
                mark(config.zoneStart[i], theme::accent.withAlpha(0.8f));
                if (config.zoneStart[i] < viewFrom_ || config.zoneStart[i] > viewTo_) continue;
                static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
                theme::drawText(g, i18n::tr(juce::String(names[config.zoneRoot[i] % 12]) + juce::String(config.zoneRoot[i] / 12)),
                           xOf(static_cast<size_t>(static_cast<double>(config.zoneStart[i]) * static_cast<double>(length))) + 5,
                           area.getBottom() - 18, 40, 16, juce::Justification::centredLeft);
            }
        g.setColour(theme::muted);
        const double total = secondsOf(*audio);
        auto text = juce::String(total, 2) + " s";
        if (hasSelection())
            text = "Trecho: " + juce::String(static_cast<double>(selection_.to - selection_.from) / audio->rate, 2) + " s de " + text;
        else
            text += theme::utf8(" · arraste para escolher um trecho, roda para aproximar");
        theme::drawText(g, i18n::tr(text), area.reduced(6, 2), juce::Justification::topRight);
    }

    void resized() override {
        int x = 8, y = getHeight() - 88;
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
        place(loop_);
        place(slice_);
        place(all_);
        place(multi_);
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
    /** Roda aproxima onde o mouse está; com Shift, anda para os lados. */
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const auto* audio = current();
        if (audio == nullptr || !wave().contains(e.getPosition())) return;
        const double span = viewTo_ - viewFrom_;
        const double delta = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX;
        double next = span, from = viewFrom_;
        if (e.mods.isShiftDown()) {
            from -= delta * span * 0.5;
        } else {
            const double under = juce::jlimit(0.0, 1.0, static_cast<double>(e.x - wave().getX()) / wave().getWidth());
            next = juce::jlimit(juce::jmin(1.0, 64.0 / static_cast<double>(audio->left.size())), 1.0, span * std::pow(0.8, delta * 5));
            from += under * (span - next);
        }
        viewFrom_ = juce::jlimit(0.0, 1.0 - next, from);
        viewTo_ = viewFrom_ + next;
        refresh();
    }

    juce::Rectangle<int> wave() const { return {8, 8, juce::jmax(10, getWidth() - 16), juce::jmax(10, getHeight() - 104)}; }

private:
    using Operation = std::function<sample::Data(const sample::Data&, sample::Range)>;

    int channelIndex() const { return project_.currentChannel; }
    const zest::SampleData* current() const {
        if (channelIndex() < 0 || channelIndex() >= static_cast<int>(project_.channels.size())) return nullptr;
        return project_.channels[static_cast<size_t>(channelIndex())].source().get();
    }
    bool hasSelection() const { return selection_.to > selection_.from + 1; }
    int xOf(size_t at) const {
        const auto* audio = current();
        const double fraction = static_cast<double>(at) / static_cast<double>(audio->left.size());
        return wave().getX() + juce::roundToInt(juce::jlimit(0.0, 1.0, (fraction - viewFrom_) / (viewTo_ - viewFrom_)) * wave().getWidth());
    }
    size_t sampleAt(int x) const {
        const double at = juce::jlimit(0.0, 1.0, static_cast<double>(x - wave().getX()) / wave().getWidth());
        return static_cast<size_t>((viewFrom_ + at * (viewTo_ - viewFrom_)) * static_cast<double>(current()->left.size()));
    }

    void add(const char* name, const char* tip, Operation operation, bool needsSelection = false) {
        auto* b = buttons_.add(new juce::TextButton(theme::utf8(name)));
        b->setTooltip(i18n::tr(theme::utf8(tip)));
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
        const int index = channelIndex();
        auto& channel = project_.channels[static_cast<size_t>(index)];
        const double before = secondsOf(*channel.sample);
        const bool sameLength = next.left.size() == audio->left.size();
        const auto kept = selection_;
        if (onCheckpoint) onCheckpoint();
        if (!sameLength) channel.config.zones = 0; // as divisas deixam de valer
        channel.file = {}; // não é mais o que está no disco
        channel.keepOnDisk = false;
        setSound(channel, std::make_shared<const zest::SampleData>(std::move(next)), project_.tempo);
        shown_ = current();
        selection_ = sameLength && !dropsSelection ? kept : sample::Range{};
        if (onChanged) onChanged(index, before);
        refresh();
    }

    Project& project_;
    juce::OwnedArray<juce::TextButton> buttons_;
    juce::Array<juce::Button*> needsSelection_;
    juce::TextButton listen_{juce::String::fromUTF8("▶ Ouvir")}, loop_{"Marcar loop"}, slice_{"Fatiar"},
        all_{juce::String::fromUTF8("Ver tudo")},
        multi_{juce::String::fromUTF8("Vários arquivos…")};
    double viewFrom_ = 0, viewTo_ = 1; // o pedaço na tela, em frações
    const zest::SampleData* shown_ = nullptr;
    sample::Range selection_;
    size_t anchor_ = 0; // onde foi o último clique: o ponto em que colar põe o áudio
    std::shared_ptr<const zest::SampleData> copied_;
};
