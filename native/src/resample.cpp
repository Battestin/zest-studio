#include "zest/resample.hpp"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace zest {
namespace {
constexpr int kPhases = 256; // entre duas amostras; no meio delas, em linha reta

/** Para cada fase, o peso de cada ponto em volta. As que já foram feitas ficam até o app fechar. */
std::array<std::vector<float>, kReadPoints.size()> tables;

/** Bessel de ordem zero, para a janela de Kaiser. */
double bessel(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) {
        term *= (x / 2 / k) * (x / 2 / k);
        sum += term;
    }
    return sum;
}

std::vector<float> build(int points) {
    constexpr double kBeta = 8, kPi = 3.14159265358979323846;
    std::vector<float> out(static_cast<std::size_t>(points) * (kPhases + 1));
    const int half = points / 2;
    // perto do limite o filtro precisa de espaço para descer: menos pontos, corte um pouco mais baixo
    const double cut = 1 - 2.2 / points;
    for (int phase = 0; phase <= kPhases; ++phase) {
        float* row = out.data() + phase * points;
        double sum = 0;
        for (int i = 0; i < points; ++i) {
            const double x = i - (half - 1) - static_cast<double>(phase) / kPhases;
            const double edge = x / half;
            const double window = std::fabs(edge) >= 1 ? 0 : bessel(kBeta * std::sqrt(1 - edge * edge)) / bessel(kBeta);
            const double wave = std::fabs(x) < 1e-9 ? cut : std::sin(kPi * cut * x) / (kPi * x);
            row[i] = static_cast<float>(wave * window);
            sum += row[i];
        }
        for (int i = 0; i < points; ++i) row[i] = static_cast<float>(row[i] / sum); // o volume não muda com a fase
    }
    return out;
}
} // namespace

void Reader::choose(int quality) {
    static std::mutex once;
    const int next = std::clamp(quality, 0, static_cast<int>(kReadPoints.size()) - 1);
    if (next > kReadHermite) {
        const std::lock_guard<std::mutex> lock(once);
        auto& table = tables[static_cast<std::size_t>(next)];
        if (table.empty()) table = build(kReadPoints[static_cast<std::size_t>(next)]);
    }
    quality_.store(next, std::memory_order_release);
}

float Reader::hermite(const std::vector<float>& d, std::size_t at, float part) {
    const auto get = [&](std::ptrdiff_t i) {
        return d[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(i, 0, static_cast<std::ptrdiff_t>(d.size()) - 1))];
    };
    const auto i = static_cast<std::ptrdiff_t>(at);
    const float a = get(i - 2), b = get(i - 1), c = d[at], e = d[at + 1], f = get(i + 2), g = get(i + 3);
    // quinto grau: nas duas pontas, o valor e as duas primeiras derivadas, tiradas de cinco pontos
    const float speed = (a - 8 * b + 8 * e - f) / 12, speedAfter = (b - 8 * c + 8 * f - g) / 12;
    const float turn = (16 * (b + e) - a - 30 * c - f) / 12, turnAfter = (16 * (c + f) - b - 30 * e - g) / 12;
    const float rest = e - c - speed - turn / 2, lean = speedAfter - speed - turn, twist = turnAfter - turn;
    const float c3 = 10 * rest - 4 * lean + twist / 2, c4 = 7 * lean - 15 * rest - twist, c5 = 6 * rest - 3 * lean + twist / 2;
    return c + part * (speed + part * (turn / 2 + part * (c3 + part * (c4 + part * c5))));
}

float Reader::sinc(const std::vector<float>& d, std::size_t at, float part, int quality) {
    const int points = kReadPoints[static_cast<std::size_t>(quality)];
    const float phase = part * kPhases;
    const int row = std::min(static_cast<int>(phase), kPhases - 1);
    const float mix = phase - static_cast<float>(row);
    const float* a = tables[static_cast<std::size_t>(quality)].data() + row * points;
    const float* b = a + points;
    const auto first = static_cast<std::ptrdiff_t>(at) - (points / 2 - 1);
    const auto size = static_cast<std::ptrdiff_t>(d.size());
    // fora do arquivo é silêncio
    const int from = static_cast<int>(std::max<std::ptrdiff_t>(0, -first)), to = static_cast<int>(std::min<std::ptrdiff_t>(points, size - first));
    const float* s = d.data() + first;
    float sums[4]{}; // quatro somas lado a lado: o compilador as faz de uma vez
    int i = from;
    for (; i + 4 <= to; i += 4)
        for (int k = 0; k < 4; ++k) sums[k] += s[i + k] * (a[i + k] + (b[i + k] - a[i + k]) * mix);
    float out = sums[0] + sums[1] + sums[2] + sums[3];
    for (; i < to; ++i) out += s[i] * (a[i] + (b[i] - a[i]) * mix);
    return out;
}

} // namespace zest
