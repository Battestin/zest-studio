// Contas do analisador: volume, correlação estéreo e espectro.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>
#include "zest/dsp.hpp"

namespace analysis {

inline float decibels(float amplitude) { return amplitude > 1.0e-5f ? 20.0f * std::log10(amplitude) : -100.0f; }

inline float rms(const float* data, int count) {
    double sum = 0;
    for (int i = 0; i < count; ++i) sum += static_cast<double>(data[i]) * data[i];
    return count > 0 ? static_cast<float>(std::sqrt(sum / count)) : 0.0f;
}

/** +1: os dois lados iguais; 0: sem relação; -1: um é o avesso do outro (some em mono). */
inline float correlation(const float* left, const float* right, int count) {
    double both = 0, ll = 0, rr = 0;
    for (int i = 0; i < count; ++i) {
        both += static_cast<double>(left[i]) * right[i];
        ll += static_cast<double>(left[i]) * left[i];
        rr += static_cast<double>(right[i]) * right[i];
    }
    const double scale = std::sqrt(ll * rr);
    return scale > 1.0e-12 ? static_cast<float>(both / scale) : 0.0f;
}

/** FFT radix-2 no lugar; o tamanho precisa ser potência de 2. */
inline void fft(std::vector<std::complex<float>>& v) {
    const size_t n = v.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) std::swap(v[i], v[j]);
    }
    for (size_t length = 2; length <= n; length <<= 1) {
        const float angle = -6.2831853f / static_cast<float>(length);
        const std::complex<float> turn(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += length) {
            std::complex<float> w(1, 0);
            for (size_t k = 0; k < length / 2; ++k) {
                const auto a = v[i + k], b = v[i + k + length / 2] * w;
                v[i + k] = a + b;
                v[i + k + length / 2] = a - b;
                w *= turn;
            }
        }
    }
}

/** Amplitude de cada faixa (metade do tamanho). Uma senoide cheia aparece com perto de 1. */
inline std::vector<float> spectrum(const float* data, int size) {
    std::vector<std::complex<float>> v(static_cast<size_t>(size));
    for (int i = 0; i < size; ++i) // janela de Hann, para uma nota não se espalhar
        v[static_cast<size_t>(i)] = data[i] * (0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / static_cast<float>(size)));
    fft(v);
    std::vector<float> out(static_cast<size_t>(size / 2));
    for (size_t i = 0; i < out.size(); ++i) out[i] = std::abs(v[i]) * 4.0f / static_cast<float>(size);
    return out;
}

/**
 * Volume percebido em LUFS (ITU-R BS.1770): o número que as plataformas de música usam.
 * Alimente com o áudio em ordem; os valores saem a cada 100 ms.
 */
class Loudness {
public:
    void prepare(double rate) {
        rate_ = rate;
        block_ = static_cast<int>(rate / 10);
        // os dois filtros "K": um realce nos agudos (a cabeça de quem ouve) e um corte nos subgraves
        for (int c = 0; c < 2; ++c) {
            shelf_[c] = {};
            low_[c] = {};
            shelf_[c].set(zest::Biquad::Type::HighShelf, static_cast<float>(rate), 1682.0f, 0.707f, 4.0f);
            low_[c].set(zest::Biquad::Type::HighPass, static_cast<float>(rate), 38.0f, 0.5f);
        }
        reset();
    }
    void reset() {
        sum_ = 0;
        count_ = 0;
        blocks_.clear();
    }
    void add(const float* left, const float* right, int frames) {
        if (block_ <= 0) return;
        for (int i = 0; i < frames; ++i) {
            const float l = low_[0].process(shelf_[0].process(left[i])), r = low_[1].process(shelf_[1].process(right[i]));
            sum_ += static_cast<double>(l) * l + static_cast<double>(r) * r;
            if (++count_ == block_) {
                if (blocks_.size() >= 36000) blocks_.erase(blocks_.begin()); // uma hora
                blocks_.push_back(sum_ / block_);
                sum_ = 0;
                count_ = 0;
            }
        }
    }
    /** Os últimos 400 ms. */
    float momentary() const { return lufs(mean(4)); }
    /** Os últimos 3 segundos. */
    float shortTerm() const { return lufs(mean(30)); }
    /** A música toda, sem contar os silêncios (portas de -70 e -10 LU). */
    float integrated() const {
        std::vector<double> windows;
        for (size_t i = 0; i + 4 <= blocks_.size(); ++i) {
            const double energy = (blocks_[i] + blocks_[i + 1] + blocks_[i + 2] + blocks_[i + 3]) / 4;
            if (lufs(energy) > -70) windows.push_back(energy);
        }
        if (windows.empty()) return -100;
        double all = 0;
        for (const double e : windows) all += e;
        const float gate = lufs(all / static_cast<double>(windows.size())) - 10;
        double kept = 0;
        size_t n = 0;
        for (const double e : windows)
            if (lufs(e) > gate) {
                kept += e;
                ++n;
            }
        return n > 0 ? lufs(kept / static_cast<double>(n)) : -100;
    }

private:
    static float lufs(double energy) { return energy > 1e-10 ? static_cast<float>(-0.691 + 10 * std::log10(energy)) : -100.0f; }
    double mean(size_t count) const {
        const size_t n = std::min(count, blocks_.size());
        double total = 0;
        for (size_t i = blocks_.size() - n; i < blocks_.size(); ++i) total += blocks_[i];
        return n > 0 ? total / static_cast<double>(n) : 0.0;
    }
    zest::Biquad shelf_[2], low_[2];
    std::vector<double> blocks_;
    double rate_ = 48000, sum_ = 0;
    int block_ = 0, count_ = 0;
};

} // namespace analysis
