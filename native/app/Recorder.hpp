// Gravação do microfone. A thread de áudio só copia para uma fila circular (sem travas, sem
// alocar, sem disco); a interface esvazia a fila várias vezes por segundo.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <memory>
#include <vector>
#include "zest/engine.hpp"

class Recorder {
public:
    /**
     * Começa uma gravação. `skip`: amostras descartadas no começo, o atraso entre o que o
     * músico ouve e o que chega pelo microfone; negativo, o silêncio que entra antes. `slack`: os segundos
     * que a interface pode ficar sem esvaziar a fila. Chamar com o callback de áudio travado.
     */
    void start(double sampleRate, int skip, double maxSeconds, double slack = 10) {
        rate_ = sampleRate;
        skip_ = juce::jmax(0, skip);
        room_ = static_cast<size_t>(maxSeconds * sampleRate);
        const int size = static_cast<int>(sampleRate * slack);
        ringL_.assign(static_cast<size_t>(size), 0.0f);
        ringR_.assign(static_cast<size_t>(size), 0.0f);
        fifo_.setTotalSize(size);
        fifo_.reset();
        lead_ = static_cast<size_t>(juce::jmax(0, -skip));
        left_.assign(lead_, 0.0f);
        right_.assign(lead_, 0.0f);
        taken_ = lead_;
        dropped_.store(0);
        active_.store(true, std::memory_order_release);
    }

    /** Thread de áudio: o que chegou pelo microfone enquanto a música andava. */
    void push(const float* left, const float* right, int frames) {
        if (!active_.load(std::memory_order_acquire)) return;
        const int skipped = juce::jmin(skip_, frames);
        skip_ -= skipped;
        const int wanted = static_cast<int>(juce::jmin(static_cast<size_t>(frames - skipped), room_ - taken_));
        const auto write = fifo_.write(wanted);
        auto copy = [&](int to, int count, int from) {
            if (count <= 0) return;
            std::copy_n(left + skipped + from, count, ringL_.begin() + to);
            std::copy_n(right + skipped + from, count, ringR_.begin() + to);
        };
        copy(write.startIndex1, write.blockSize1, 0);
        copy(write.startIndex2, write.blockSize2, write.blockSize1);
        const int written = write.blockSize1 + write.blockSize2;
        taken_ += static_cast<size_t>(written);
        if (written < wanted) dropped_.fetch_add(wanted - written);
    }

    /** Interface: guarda o que está na fila. */
    void drain() {
        const auto read = fifo_.read(fifo_.getNumReady());
        auto take = [&](int from, int count) {
            if (count <= 0) return;
            left_.insert(left_.end(), ringL_.begin() + from, ringL_.begin() + from + count);
            right_.insert(right_.end(), ringR_.begin() + from, ringR_.begin() + from + count);
        };
        take(read.startIndex1, read.blockSize1);
        take(read.startIndex2, read.blockSize2);
    }

    /** Encerra e devolve o áudio, ou nullptr se não deu nem um décimo de segundo. */
    std::shared_ptr<const zest::SampleData> finish() {
        stop();
        drain();
        if (rate_ <= 0 || static_cast<double>(left_.size() - lead_) < rate_ * 0.1) return nullptr;
        auto data = std::make_shared<zest::SampleData>();
        data->rate = static_cast<float>(rate_);
        data->left = std::move(left_);
        data->right = std::move(right_);
        left_.clear();
        right_.clear();
        return data;
    }

    /** Para de aceitar áudio. Rápido: pode ser chamado com o callback de áudio travado. */
    void stop() { active_.store(false, std::memory_order_release); }
    bool active() const { return active_.load(std::memory_order_acquire); }
    bool full() const { return left_.size() >= room_; }
    double seconds() const { return rate_ > 0 ? static_cast<double>(left_.size()) / rate_ : 0; }
    double sampleRate() const { return rate_; }
    int dropped() const { return dropped_.load(); }

private:
    juce::AbstractFifo fifo_{1};
    std::vector<float> ringL_, ringR_, left_, right_;
    std::atomic<bool> active_{false};
    std::atomic<int> dropped_{0};
    double rate_ = 0;
    size_t room_ = 0, taken_ = 0, lead_ = 0;
    int skip_ = 0;
};
