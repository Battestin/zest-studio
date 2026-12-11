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

/** A partir do passo `step`, a música anda a `bpm`. */
struct TempoChange { float step = 0, bpm = 120; };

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
    for (const auto& c : changes) {
        if (c.step > step) break;
        bpm = c.bpm;
    }
    return bpm;
}

/** Quantos segundos de música há do começo até o passo. */
inline double secondsAt(float base, const std::vector<TempoChange>& changes, double step) {
    double seconds = 0, from = 0, bpm = base;
    for (const auto& c : changes) {
        if (c.step >= step) break;
        seconds += (c.step - from) * 15.0 / bpm;
        from = c.step;
        bpm = c.bpm;
    }
    return seconds + (step - from) * 15.0 / bpm;
}

/** O inverso de secondsAt: em que passo a música está depois de tantos segundos. */
inline double stepAt(float base, const std::vector<TempoChange>& changes, double seconds) {
    double passed = 0, from = 0, bpm = base;
    for (const auto& c : changes) {
        const double section = (c.step - from) * 15.0 / bpm;
        if (passed + section >= seconds) break;
        passed += section;
        from = c.step;
        bpm = c.bpm;
    }
    return from + (seconds - passed) * bpm / 15.0;
}

} // namespace zest
