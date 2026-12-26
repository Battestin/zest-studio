// O que entra pela placa de som: a cópia de cada canal, os picos, a guarda contra microfonia e as gravações
// em andamento. Tudo o que é da thread de áudio aqui não trava, não aloca e não usa o disco.
#pragma once
#include "Recorder.hpp"
#include <array>
#include <cmath>

/** Uma cópia do que chegou em cada canal da placa: o motor escreve a música por cima do mesmo buffer. */
class InputFeed {
public:
    static constexpr int kMost = 32; // quantos canais da placa o mixer alcança

    void prepare(int frames) {
        for (auto& channel : data_) channel.assign(static_cast<size_t>(frames), 0.0f);
    }
    int room() const { return static_cast<int>(data_.front().size()); }
    float* channel(int i) { return data_[static_cast<size_t>(i)].data(); }
    /** Um ponteiro por canal, a partir da amostra `offset`. */
    const float* const* at(int offset) {
        for (size_t i = 0; i < data_.size(); ++i) heads_[i] = data_[i].data() + offset;
        return heads_.data();
    }
    /** Guarda os picos e baixa (ou sobe) o volume de um bloco ao outro, sem estalo. */
    void finish(int channels, int frames, float gain) {
        for (int c = 0; c < channels; ++c) {
            auto* data = channel(c);
            float peak = peaks_[static_cast<size_t>(c)].load(std::memory_order_relaxed);
            for (int i = 0; i < frames; ++i) peak = juce::jmax(peak, std::abs(data[i]));
            peaks_[static_cast<size_t>(c)].store(peak, std::memory_order_relaxed);
            if (gain < 1 || gain_ < 1)
                for (int i = 0; i < frames; ++i) data[i] *= gain_ + (gain - gain_) * static_cast<float>(i + 1) / static_cast<float>(frames);
        }
        gain_ = gain;
    }
    /** O maior pico daquele canal desde a última leitura. */
    float takePeak(int i) { return i >= 0 && i < kMost ? peaks_[static_cast<size_t>(i)].exchange(0, std::memory_order_relaxed) : 0.0f; }

private:
    std::array<std::vector<float>, kMost> data_;
    std::array<const float*, kMost> heads_{};
    std::array<std::atomic<float>, kMost> peaks_{};
    float gain_ = 1;
};

/**
 * Percebe a microfonia: o som das caixas volta pelo microfone e cresce sozinho até o máximo. O apito é forte, sem
 * pausa e quase uma senoide. Para não confundir com um instrumento, a guarda corta a entrada por um instante:
 * um instrumento continua soando, e a microfonia morre. Gravando, nada é cortado, e só o apito no máximo conta.
 */
class HowlGuard {
public:
    /** Com o callback de áudio travado. */
    void prepare(double sampleRate) {
        window_ = juce::jmax(64, juce::roundToInt(sampleRate * 0.02));
        release();
    }
    /** Volta a vigiar do começo (a pessoa ligou a entrada de novo). */
    void release() { released_.store(true, std::memory_order_release); }

    /** O que está passando pelo mixer agora. Devolve quanto disso pode passar. */
    float process(const float* const* inputs, int channels, int frames, bool taking) {
        if (released_.exchange(false, std::memory_order_acquire)) {
            state_ = State::Watching;
            tonal_ = loud_ = left_ = trusted_ = count_ = 0;
            sum_ = peak_ = 0;
        }
        for (int i = 0; i < frames; ++i) {
            float x = 0;
            for (int c = 0; c < channels; ++c) x += inputs[c][i];
            sum_ += x * x;
            peak_ = juce::jmax(peak_, std::abs(x));
            if (++count_ >= window_) {
                measure(std::sqrt(sum_ / static_cast<float>(count_)), peak_, taking);
                count_ = 0;
                sum_ = peak_ = 0;
            }
        }
        return state_ == State::Watching || taking ? 1.0f : 0.0f;
    }
    /** Interface: era mesmo microfonia? Só responde sim uma vez. */
    bool takeHowl() { return howl_.exchange(false, std::memory_order_acq_rel); }

private:
    enum class State { Watching, Testing, Cut };
    static constexpr int kSustained = 20, kTest = 13, kLoud = 50, kTrust = 3000; // em janelas de 20 ms

    void measure(float level, float peak, bool taking) {
        const bool tone = level > 0.06f && peak < level * 1.7f; // a voz e quase todo instrumento têm picos bem mais altos
        tonal_ = tone ? tonal_ + 1 : 0;
        loud_ = tone && level > 0.5f ? loud_ + 1 : 0;
        trusted_ = juce::jmax(0, trusted_ - 1);
        if (state_ == State::Watching && taking) {
            if (loud_ == kLoud) howl_.store(true, std::memory_order_release);
        } else if (state_ == State::Watching && tonal_ >= kSustained && trusted_ == 0) {
            state_ = State::Testing;
            before_ = level;
            left_ = kTest;
        } else if (state_ == State::Testing && --left_ <= 0) {
            if (level < before_ * 0.3f) {
                state_ = State::Cut;
                howl_.store(true, std::memory_order_release);
            } else { // continua igual sem nós: é um som de fora
                state_ = State::Watching;
                trusted_ = kTrust;
                tonal_ = 0;
            }
        }
    }

    State state_ = State::Watching;
    int window_ = 960, count_ = 0, tonal_ = 0, loud_ = 0, left_ = 0, trusted_ = 0;
    float sum_ = 0, peak_ = 0, before_ = 0;
    std::atomic<bool> howl_{false}, released_{true};
};

/** A gravação de um canal do mixer. */
struct Take final : zest::Tap {
    explicit Take(int index) : insert(index) {}
    void push(const float* left, const float* right, int frames) override { recorder.push(left, right, frames); }
    const int insert;
    Recorder recorder;
    bool forgotten = false; // o motor já foi avisado de que ela acabou
};
