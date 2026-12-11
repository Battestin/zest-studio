// Mede o atraso real da placa: toca um estalo na saída e conta quantas amostras ele leva para
// voltar pela entrada (com um cabo da saída para a entrada, ou o microfone perto da caixa).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

class LatencyMeter {
public:
    /** Thread da tela. */
    void start(double sampleRate) {
        heard_.assign(static_cast<std::size_t>(sampleRate), 0.0f); // escuta por 1 s
        at_ = 0;
        state_.store(1, std::memory_order_release);
    }
    bool running() const { return state_.load(std::memory_order_acquire) == 1; }
    /** Verdadeiro uma vez, quando a escuta acaba; `samples` recebe o atraso, ou -1 se o estalo não voltou. */
    bool finished(int& samples) {
        int expected = 2;
        if (!state_.compare_exchange_strong(expected, 0)) return false;
        samples = find(heard_);
        return true;
    }
    /** Thread de áudio: recebe a entrada e escreve o que deve sair. */
    void process(const float* input, float* output, int frames) {
        for (int i = 0; i < frames; ++i) {
            const float in = input != nullptr ? input[i] : 0.0f;
            output[i] = at_ < kClick ? ((at_ / 8) % 2 == 0 ? 0.7f : -0.7f) : 0.0f;
            if (at_ < heard_.size()) heard_[at_++] = in;
        }
        if (at_ >= heard_.size()) state_.store(2, std::memory_order_release);
    }

    static int find(const std::vector<float>& heard) {
        float peak = 0;
        double total = 0;
        for (const float v : heard) {
            peak = std::max(peak, std::fabs(v));
            total += std::fabs(v);
        }
        // precisa se destacar bem do ruído da sala
        if (heard.empty() || peak < 0.02f || peak < 8 * total / static_cast<double>(heard.size())) return -1;
        for (std::size_t i = 0; i < heard.size(); ++i)
            if (std::fabs(heard[i]) > peak * 0.4f) return static_cast<int>(i);
        return -1;
    }

private:
    static constexpr std::size_t kClick = 64;
    std::vector<float> heard_;
    std::size_t at_ = 0;
    std::atomic<int> state_{0};
};
