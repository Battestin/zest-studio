// Guarda sempre os últimos minutos do que o app tocou, para recuperar uma ideia que não foi gravada
// (FERRAMENTAS › Registro do áudio). A thread de áudio só copia para uma memória já reservada.
#pragma once
#include "zest/engine.hpp"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

class AudioLog {
public:
    bool on() const { return on_.load(std::memory_order_relaxed); }
    int minutes() const { return minutes_; }
    int megabytes() const { return static_cast<int>(ring_.size() * sizeof(std::int16_t) / (1024 * 1024)); }

    /** Com o callback de áudio parado ou travado: a memória é refeita. */
    void prepare(bool on, int minutes, double rate) {
        on_.store(false, std::memory_order_release);
        minutes_ = minutes;
        rate_ = rate;
        const auto frames = on && rate > 0 ? static_cast<std::size_t>(rate * 60 * minutes) : 0;
        if (ring_.size() != frames * 2) std::vector<std::int16_t>(frames * 2).swap(ring_);
        written_.store(0);
        on_.store(on, std::memory_order_release);
    }
    /** Thread de áudio. */
    void push(const float* left, const float* right, int frames) {
        if (!on_.load(std::memory_order_acquire) || ring_.empty()) return;
        const auto size = ring_.size() / 2;
        auto at = written_.load(std::memory_order_relaxed);
        for (int i = 0; i < frames; ++i, ++at) {
            const auto to = (at % size) * 2;
            ring_[to] = pack(left[i]);
            ring_[to + 1] = pack(right[i]);
        }
        written_.store(at, std::memory_order_release);
    }
    /** O que está guardado, sem o silêncio do começo; nullptr se só há silêncio. */
    std::shared_ptr<const zest::SampleData> dump() const {
        const auto size = ring_.size() / 2, end = written_.load(std::memory_order_acquire);
        if (size == 0 || end == 0) return nullptr;
        // meio segundo de folga: a música continua escrevendo por cima do pedaço mais antigo
        const auto guard = static_cast<std::size_t>(rate_ * 0.5);
        auto from = end > size - guard ? end - (size - guard) : 0;
        while (from < end && std::abs(ring_[(from % size) * 2]) < 8 && std::abs(ring_[(from % size) * 2 + 1]) < 8) ++from;
        if (end - from < static_cast<std::size_t>(rate_ * 0.1)) return nullptr;
        auto sound = std::make_shared<zest::SampleData>();
        sound->rate = static_cast<float>(rate_);
        sound->left.reserve(end - from);
        sound->right.reserve(end - from);
        for (auto i = from; i < end; ++i) {
            sound->left.push_back(static_cast<float>(ring_[(i % size) * 2]) / 32767.0f);
            sound->right.push_back(static_cast<float>(ring_[(i % size) * 2 + 1]) / 32767.0f);
        }
        return sound;
    }

private:
    static std::int16_t pack(float v) {
        if (!(v > -1)) return -32767; // também quando não é um número
        return static_cast<std::int16_t>(std::lround((v < 1 ? v : 1.0f) * 32767.0f));
    }
    std::vector<std::int16_t> ring_;
    std::atomic<std::size_t> written_{0};
    std::atomic<bool> on_{false};
    int minutes_ = 1;
    double rate_ = 0;
};
