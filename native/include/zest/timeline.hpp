// Compasso e mapa de tempo: a única conta de "passo ↔ compasso ↔ segundos" do app.
// Um passo é sempre uma semicolcheia (1/16), e o BPM conta semínimas (4 passos) por minuto.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace zest {

constexpr float kMinTempo = 10, kMaxTempo = 522;

struct Meter {
    int numerator = 4, denominator = 4; // denominador: 2, 4, 8 ou 16

    bool valid() const {
        return numerator >= 1 && numerator <= 16
               && (denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16);
    }
    int beatSteps() const { return 16 / denominator; }
    int barSteps() const { return numerator * beatSteps(); }
};

/** A partir do passo `step`, a música anda a `bpm`. Com `ramp`, vai mudando aos poucos até a próxima. */
struct TempoChange {
    float step = 0, bpm = 120;
    bool ramp = false;
};

/** A partir do passo `step` (um começo de compasso), vale outra fórmula. */
struct MeterChange {
    float step = 0;
    Meter meter;
};

/** O trecho de compasso igual em que um passo está. */
struct MeterSection {
    double start = 0; // passo em que o trecho começa
    int firstBar = 0; // quantos compassos vieram antes
    Meter meter;
    double end = 1.0e12; // onde começa o próximo trecho
};

/** Se `c` já vale em `step`, o trecho passa a ser o dela; senão, é onde ele termina. */
inline bool enter(MeterSection& s, const MeterChange& c, double step) {
    if (c.step > step) {
        s.end = c.step;
        return false;
    }
    s.firstBar += static_cast<int>(std::ceil((c.step - s.start) / s.meter.barSteps() - 0.001));
    s.start = c.step;
    s.meter = c.meter;
    return true;
}
/** `changes` precisa estar em ordem. */
inline MeterSection meterAt(const Meter& base, const std::vector<MeterChange>& changes, double step) {
    MeterSection s;
    s.meter = base;
    for (const auto& c : changes)
        if (!enter(s, c, step)) break;
    return s;
}

inline void cleanMeters(std::vector<MeterChange>& changes) {
    changes.erase(std::remove_if(changes.begin(), changes.end(),
                                 [](const MeterChange& c) { return !(c.step > 0) || !std::isfinite(c.step) || !c.meter.valid(); }),
                  changes.end());
    std::stable_sort(changes.begin(), changes.end(), [](const MeterChange& a, const MeterChange& b) { return a.step < b.step; });
    std::size_t kept = 0;
    for (std::size_t i = 0; i < changes.size(); ++i)
        if (i + 1 >= changes.size() || changes[i + 1].step != changes[i].step) changes[kept++] = changes[i];
    changes.resize(kept);
}

/** Deixa as mudanças em ordem, dentro dos limites e com no máximo uma por passo (vale a última). */
inline void cleanTempo(std::vector<TempoChange>& changes) {
    changes.erase(std::remove_if(changes.begin(), changes.end(),
                                 [](const TempoChange& c) { return !(c.step >= 0) || !std::isfinite(c.step) || !std::isfinite(c.bpm); }),
                  changes.end());
    std::stable_sort(changes.begin(), changes.end(), [](const TempoChange& a, const TempoChange& b) { return a.step < b.step; });
    std::size_t kept = 0;
    for (std::size_t i = 0; i < changes.size(); ++i) {
        if (i + 1 < changes.size() && changes[i + 1].step == changes[i].step) continue;
        changes[kept] = changes[i];
        changes[kept].bpm = std::clamp(changes[kept].bpm, kMinTempo, kMaxTempo);
        ++kept;
    }
    changes.resize(kept);
}

/** BPM que vale naquele passo. `changes` precisa estar em ordem. */
inline float tempoAt(float base, const std::vector<TempoChange>& changes, double step) {
    float bpm = base;
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const auto& c = changes[i];
        if (c.step > step) break;
        bpm = c.bpm;
        if (c.ramp && i + 1 < changes.size() && changes[i + 1].step > step)
            bpm += (changes[i + 1].bpm - c.bpm) * static_cast<float>((step - c.step) / (changes[i + 1].step - c.step));
    }
    return bpm;
}

namespace detail {
// Num trecho em que o BPM vai de `from` mudando `slope` por passo, o tempo é um logaritmo.
inline double rampSeconds(double from, double slope, double steps) {
    if (std::fabs(slope * steps) < 1.0e-6 * from) return steps * 15.0 / from;
    return 15.0 / slope * std::log((from + slope * steps) / from);
}
inline double rampSteps(double from, double slope, double length, double seconds) {
    if (std::fabs(slope * length) < 1.0e-6 * from) return seconds * from / 15.0;
    return from * (std::exp(slope * seconds / 15.0) - 1.0) / slope;
}
} // namespace detail

/** Quantos segundos de música há do começo até o passo. */
inline double secondsAt(float base, const std::vector<TempoChange>& changes, double step) {
    double seconds = 0, from = 0, bpm = base, slope = 0;
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const auto& c = changes[i];
        if (c.step >= step) break;
        seconds += detail::rampSeconds(bpm, slope, c.step - from);
        from = c.step;
        bpm = c.bpm;
        slope = c.ramp && i + 1 < changes.size() ? (changes[i + 1].bpm - c.bpm) / (changes[i + 1].step - c.step) : 0.0;
    }
    return seconds + detail::rampSeconds(bpm, slope, step - from);
}

/** O inverso de secondsAt: em que passo a música está depois de tantos segundos. */
inline double stepAt(float base, const std::vector<TempoChange>& changes, double seconds) {
    double passed = 0, from = 0, bpm = base, slope = 0;
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const auto& c = changes[i];
        const double section = detail::rampSeconds(bpm, slope, c.step - from);
        if (passed + section >= seconds) break;
        passed += section;
        from = c.step;
        bpm = c.bpm;
        slope = c.ramp && i + 1 < changes.size() ? (changes[i + 1].bpm - c.bpm) / (changes[i + 1].step - c.step) : 0.0;
    }
    return from + detail::rampSteps(bpm, slope, 1, seconds - passed);
}

} // namespace zest
