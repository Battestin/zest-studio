// Janela do analisador: o som de um canal do mixer em espectro, forma de onda e números, com o
// equalizador dele desenhado por cima (os três pontos podem ser arrastados).
#pragma once
#include <array>
#include "zest/engine.hpp"
#include "I18n.hpp"
#include "Analysis.hpp"
#include "Look.hpp"

class Analyzer final : public juce::Component, public zest::Tap, private juce::Timer {
public:
    Analyzer() {
        loudness_.prepare(rate_);
        source_.setTooltip(i18n::tr(theme::utf8("Qual parte do mixer analisar")));
        source_.setWantsKeyboardFocus(false);
        source_.addItem(i18n::tr("Master"), 1);
        source_.setSelectedId(1, juce::dontSendNotification);
        source_.onChange = [this] {
            loudness_.reset();
            if (onSource) onSource(source());
        };
        restart_.setTooltip(i18n::tr(theme::utf8("Recomeçar a medição de volume")));
        restart_.setWantsKeyboardFocus(false);
        restart_.onClick = [this] { loudness_.reset(); };
        addAndMakeVisible(source_);
        addAndMakeVisible(restart_);
        startTimerHz(30);
    }
    /** O insert escolhido: 0 é o Master. */
    std::function<void(int)> onSource;
    // o equalizador do insert escolhido: grave, médio e agudo em dB
    std::function<std::array<float, 3>()> getEq;
    std::function<void()> onEqStart;
    std::function<void(int band, float db)> onEq;
    void choose(int insert) { source_.setSelectedId(insert + 1, juce::sendNotificationSync); }
    static constexpr float kEqRange = 18;

    /** Quanto o equalizador aumenta ou corta em uma frequência, em dB. */
    static std::vector<float> eqResponse(const std::array<float, 3>& gains, double rate) {
        std::vector<std::complex<float>> impulse(kSize);
        zest::Biquad bands[3];
        bands[0].set(zest::Biquad::Type::LowShelf, static_cast<float>(rate), 150, 0.707f, gains[0]);
        bands[1].set(zest::Biquad::Type::Peak, static_cast<float>(rate), 1000, 0.8f, gains[1]);
        bands[2].set(zest::Biquad::Type::HighShelf, static_cast<float>(rate), 6000, 0.707f, gains[2]);
        for (int i = 0; i < kSize; ++i) {
            float v = i == 0 ? 1.0f : 0.0f;
            for (auto& band : bands) v = band.process(v);
            impulse[static_cast<size_t>(i)] = v;
        }
        analysis::fft(impulse);
        std::vector<float> out(kSize / 2);
        for (size_t i = 0; i < out.size(); ++i) out[i] = 20.0f * std::log10(juce::jmax(1.0e-6f, std::abs(impulse[i])));
        return out;
    }
    /** Onde fica o ponto de uma banda do equalizador. */
    juce::Point<float> eqPoint(int band) const {
        const auto area = spectrumArea().toFloat();
        const float hz = band == 0 ? 80.0f : band == 1 ? 1000.0f : 11000.0f;
        const float db = getEq ? getEq()[static_cast<size_t>(band)] : 0.0f;
        return {area.getX() + std::log(hz / 20.0f) / std::log(1000.0f) * area.getWidth(), eqY(db)};
    }
    void mouseDown(const juce::MouseEvent& e) override {
        dragged_ = -1;
        if (!getEq || !onEq) return;
        for (int b = 0; b < 3; ++b)
            if (eqPoint(b).getDistanceFrom(e.position) < 10) dragged_ = b;
        if (dragged_ >= 0 && onEqStart) onEqStart();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragged_ < 0) return;
        const auto area = spectrumArea().toFloat();
        const float db = (area.getCentreY() - e.position.y) / (area.getHeight() * 0.45f) * kEqRange;
        onEq(dragged_, juce::jlimit(-kEqRange, kEqRange, db));
        repaint();
    }
    int source() const { return source_.getSelectedId() - 1; }
    /** Os nomes dos inserts, na ordem do mixer (sem o Master). */
    void setInserts(const juce::StringArray& names) {
        const int chosen = source_.getSelectedId();
        source_.clear(juce::dontSendNotification);
        source_.addItem(i18n::tr("Master"), 1);
        for (int i = 0; i < names.size(); ++i) source_.addItem(i18n::tr(juce::String(i + 1) + theme::utf8(" · ") + names[i]), i + 2);
        source_.setSelectedId(chosen > 0 ? chosen : 1, juce::dontSendNotification);
    }
    void resized() override {
        source_.setBounds(8, 6, 190, 22);
        restart_.setBounds(204, 6, 90, 22);
    }
    const analysis::Loudness& loudness() const { return loudness_; }

    /** Thread de áudio: guarda o que saiu. Se a tela atrasar, o excesso é descartado. */
    void push(const float* left, const float* right, int frames) override {
        const auto scope = fifo_.write(juce::jmin(frames, fifo_.getFreeSpace()));
        int at = 0;
        for (const auto& part : {std::pair<int, int>{scope.startIndex1, scope.blockSize1}, {scope.startIndex2, scope.blockSize2}})
            for (int i = 0; i < part.second; ++i, ++at) {
                incomingL_[static_cast<size_t>(part.first + i)] = left[at];
                incomingR_[static_cast<size_t>(part.first + i)] = right[at];
            }
    }
    void setSampleRate(double rate) {
        rate_ = rate;
        loudness_.prepare(rate);
    }

    /** Lê o que chegou e recalcula. A janela chama sozinha; os testes chamam direto. */
    void update() {
        const int ready = fifo_.getNumReady();
        if (ready > 0) {
            const auto scope = fifo_.read(ready);
            for (const auto& part : {std::pair<int, int>{scope.startIndex1, scope.blockSize1}, {scope.startIndex2, scope.blockSize2}})
            {
                if (part.second > 0)
                    loudness_.add(incomingL_.data() + part.first, incomingR_.data() + part.first, part.second);
                for (int i = 0; i < part.second; ++i) {
                    left_[static_cast<size_t>(write_)] = incomingL_[static_cast<size_t>(part.first + i)];
                    right_[static_cast<size_t>(write_)] = incomingR_[static_cast<size_t>(part.first + i)];
                    write_ = (write_ + 1) % kSize;
                }
            }
        }
        // os últimos kSize em ordem
        std::array<float, kSize> l{}, r{}, mono{};
        peak_ = 0;
        for (int i = 0; i < kSize; ++i) {
            const auto from = static_cast<size_t>((write_ + i) % kSize);
            const auto n = static_cast<size_t>(i);
            l[n] = left_[from];
            r[n] = right_[from];
            mono[n] = 0.5f * (l[n] + r[n]);
            peak_ = juce::jmax(peak_, std::abs(l[n]), std::abs(r[n]));
        }
        wave_ = mono;
        rms_ = analysis::rms(mono.data(), kSize);
        correlation_ = analysis::correlation(l.data(), r.data(), kSize);
        const auto now = analysis::spectrum(mono.data(), kSize);
        for (size_t i = 0; i < bands_.size(); ++i) { // sobe na hora, desce devagar
            const float db = analysis::decibels(now[i]);
            bands_[i] = juce::jmax(db, bands_[i] - 2.5f);
        }
    }

    float peakDb() const { return analysis::decibels(peak_); }
    float rmsDb() const { return analysis::decibels(rms_); }
    /** A frequência mais forte do momento, em Hz. */
    float loudestHz() const {
        size_t best = 1;
        for (size_t i = 1; i < bands_.size(); ++i)
            if (bands_[i] > bands_[best]) best = i;
        return static_cast<float>(static_cast<double>(best) * rate_ / kSize);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        auto rest = getLocalBounds().reduced(8).withTrimmedTop(26);
        auto loud = rest.removeFromBottom(18);
        auto numbers = rest.removeFromBottom(18);
        auto wave = rest.removeFromBottom(juce::jmax(40, rest.getHeight() / 3));
        const auto area = spectrumArea();
        theme::drawBox(g, area.toFloat(), theme::panel2);
        theme::drawBox(g, wave.toFloat(), theme::panel2);

        // espectro, com a frequência em escala logarítmica (como o ouvido)
        const auto xFor = [&](float hz) {
            return static_cast<float>(area.getX()) + std::log(hz / 20.0f) / std::log(1000.0f) * static_cast<float>(area.getWidth());
        };
        g.setFont(theme::font(10));
        for (const float hz : {100.0f, 1000.0f, 10000.0f}) {
            g.setColour(juce::Colours::white.withAlpha(0.1f));
            g.fillRect(xFor(hz), static_cast<float>(area.getY()), 1.0f, static_cast<float>(area.getHeight()));
            g.setColour(theme::muted);
            theme::drawText(g, i18n::tr(hz < 1000 ? "100 Hz" : hz < 10000 ? "1 kHz" : "10 kHz"), static_cast<int>(xFor(hz)) + 3, area.getY() + 2, 50, 12,
                       juce::Justification::centredLeft);
        }
        juce::Path line;
        bool started = false;
        for (int x = 0; x < area.getWidth(); x += 2) {
            const auto hzAt = [&](int px) { return 20.0 * std::pow(1000.0, static_cast<double>(px) / area.getWidth()); };
            const auto first = static_cast<size_t>(juce::jlimit(1.0, static_cast<double>(bands_.size() - 1), hzAt(x) * kSize / rate_));
            const auto last = static_cast<size_t>(juce::jlimit(static_cast<double>(first), static_cast<double>(bands_.size() - 1),
                                                               hzAt(x + 2) * kSize / rate_));
            float db = -100;
            for (size_t i = first; i <= last; ++i) db = juce::jmax(db, bands_[i]);
            const float y = juce::jmap(juce::jlimit(-90.0f, 0.0f, db), -90.0f, 0.0f, static_cast<float>(area.getBottom() - 2),
                                       static_cast<float>(area.getY() + 2));
            if (!started) line.startNewSubPath(static_cast<float>(area.getX() + x), y);
            else line.lineTo(static_cast<float>(area.getX() + x), y);
            started = true;
        }
        g.setColour(theme::accent);
        g.strokePath(line, juce::PathStrokeType(1.5f));

        if (getEq) { // a curva do equalizador, com 0 dB no meio
            const auto response = eqResponse(getEq(), rate_);
            juce::Path curve;
            for (int x = 0; x <= area.getWidth(); x += 3) {
                const double hz = 20.0 * std::pow(1000.0, static_cast<double>(x) / area.getWidth());
                const auto bin = static_cast<size_t>(juce::jlimit(1.0, static_cast<double>(response.size() - 1), hz * kSize / rate_));
                const float px = static_cast<float>(area.getX() + x);
                if (x == 0) curve.startNewSubPath(px, eqY(response[bin]));
                else curve.lineTo(px, eqY(response[bin]));
            }
            g.setColour(theme::text.withAlpha(0.8f));
            g.strokePath(curve, juce::PathStrokeType(1.5f));
            for (int b = 0; b < 3; ++b) g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(eqPoint(b)));
        }

        juce::Path scope;
        for (int x = 0; x < wave.getWidth(); ++x) {
            const float v = wave_[static_cast<size_t>(x * (kSize - 1) / juce::jmax(1, wave.getWidth() - 1))];
            const float y = static_cast<float>(wave.getCentreY()) - juce::jlimit(-1.0f, 1.0f, v) * static_cast<float>(wave.getHeight()) * 0.47f;
            if (x == 0) scope.startNewSubPath(static_cast<float>(wave.getX()), y);
            else scope.lineTo(static_cast<float>(wave.getX() + x), y);
        }
        g.setColour(theme::green);
        g.strokePath(scope, juce::PathStrokeType(1.0f));

        g.setColour(theme::text);
        g.setFont(theme::mono(11));
        const auto show = [](float db) { return db <= -99 ? juce::String("-inf") : juce::String(db, 1); };
        theme::drawText(g, i18n::tr("Pico " + show(peakDb()) + " dB    RMS " + show(rmsDb()) + theme::utf8(" dB    Estéreo ")
                       + juce::String(correlation_, 2)),
                   numbers, juce::Justification::centredLeft);
        theme::drawText(g, i18n::tr("LUFS   agora " + show(loudness_.momentary()) + "    3 s " + show(loudness_.shortTerm()) + theme::utf8("    música ")
                       + show(loudness_.integrated())),
                   loud, juce::Justification::centredLeft);
    }

private:
    static constexpr int kSize = 2048, kRoom = 16384;
    juce::Rectangle<int> spectrumArea() const {
        auto rest = getLocalBounds().reduced(8).withTrimmedTop(26).withTrimmedBottom(36);
        rest.removeFromBottom(juce::jmax(40, rest.getHeight() / 3));
        return rest.withTrimmedBottom(6);
    }
    float eqY(float db) const {
        const auto area = spectrumArea().toFloat();
        return area.getCentreY() - juce::jlimit(-kEqRange, kEqRange, db) / kEqRange * area.getHeight() * 0.45f;
    }
    int dragged_ = -1;
    void timerCallback() override {
        if (!isShowing()) {
            fifo_.read(fifo_.getNumReady()); // fechado, só joga fora (o scope descarta ao sair)
            return;
        }
        update();
        repaint();
    }

    juce::AbstractFifo fifo_{kRoom};
    std::array<float, kRoom> incomingL_{}, incomingR_{};
    std::array<float, kSize> left_{}, right_{}, wave_{};
    std::vector<float> bands_ = std::vector<float>(kSize / 2, -100.0f);
    int write_ = 0;
    float peak_ = 0, rms_ = 0, correlation_ = 0;
    double rate_ = 48000;
    analysis::Loudness loudness_;
    juce::ComboBox source_;
    juce::TextButton restart_{i18n::tr("Zerar")};
};
