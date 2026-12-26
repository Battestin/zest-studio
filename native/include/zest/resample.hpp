// Lê um áudio entre duas amostras. Quanto mais pontos, mais limpo o som fica quando o tom muda, e mais conta por amostra.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace zest {

/** Pontos de cada qualidade, da mais rápida à melhor: reta, curva de Hermite e as de seno. */
constexpr std::array<int, 9> kReadPoints{2, 6, 16, 24, 32, 64, 128, 256, 512};
constexpr int kReadHermite = 1;

/** Interpolação cúbica (Hermite), a dos áudios preparados fora do motor. */
inline float cubicAt(const std::vector<float>& d, std::size_t at, float part) {
    const float b = d[at], c = d[at + 1];
    const float a = at > 0 ? d[at - 1] : b, e = at + 2 < d.size() ? d[at + 2] : c;
    const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2 * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
    return ((c3 * part + c2) * part + c1) * part + b;
}

class Reader {
public:
    /** Fora da thread de áudio: a tabela da qualidade é feita na primeira vez. */
    void choose(int quality);
    int quality() const { return quality_.load(std::memory_order_relaxed); }
    /** `at` e `at + 1` existem; `part` vai de 0 a 1. */
    float operator()(const std::vector<float>& d, std::size_t at, float part) const {
        const int quality = quality_.load(std::memory_order_acquire);
        if (quality == 0) return d[at] + (d[at + 1] - d[at]) * part;
        if (quality == kReadHermite) return hermite(d, at, part);
        return sinc(d, at, part, quality);
    }

private:
    static float hermite(const std::vector<float>& d, std::size_t at, float part);
    static float sinc(const std::vector<float>& d, std::size_t at, float part, int quality);
    std::atomic<int> quality_{kReadHermite};
};

} // namespace zest
