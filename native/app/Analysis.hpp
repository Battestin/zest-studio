// Contas do analisador: volume, correlação estéreo e espectro.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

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

} // namespace analysis
