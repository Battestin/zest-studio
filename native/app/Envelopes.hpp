// Transformações dos pontos de uma linha de automação. Os valores vão de `low` a `high`; nenhuma delas muda onde a linha
// começa nem onde ela acaba.
#pragma once
#include "SampleEdit.hpp"
#include <algorithm>
#include <cmath>

namespace envelope {

using Points = std::vector<zest::AutomationPoint>;
constexpr size_t kMost = 4096;

struct Range {
    float low = 0, high = 1;
    float size() const { return high - low; }
    float clamp(float v) const { return std::clamp(v, low, high); }
};

inline void flip(Points& points, Range r) {
    for (auto& p : points) p.value = r.low + r.high - p.value;
}
/** Em volta de `centre` (de 0 a 1 na faixa), `times` vezes mais longe; depois sobe `offset` (de -1 a 1). */
inline void scale(Points& points, Range r, float centre, float times, float offset) {
    const float middle = r.low + centre * r.size();
    for (auto& p : points) p.value = r.clamp(middle + (p.value - middle) * times + offset * r.size());
}
/** O ponto mais baixo vai para o começo da faixa e o mais alto para o fim. */
inline void normalise(Points& points, Range r) {
    if (points.empty()) return;
    const auto [least, most] = std::minmax_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.value < b.value; });
    const float from = least->value, span = most->value - from;
    if (span < 1.0e-6f) return;
    for (auto& p : points) p.value = r.low + (p.value - from) / span * r.size();
}

/** Tira os pontos que menos fazem falta até sobrarem `keep`; os das pontas ficam. */
inline void decimate(Points& points, size_t keep, Range r) {
    keep = std::max<size_t>(2, keep);
    // quanto a linha muda sem este ponto: a área do triângulo dele com os vizinhos
    const auto weight = [&](size_t i) {
        const auto &a = points[i - 1], &b = points[i], &c = points[i + 1];
        const float at = c.step - a.step < 1.0e-6f ? 0 : (b.step - a.step) / (c.step - a.step);
        return std::fabs(b.value - (a.value + (c.value - a.value) * at)) / std::max(1.0e-6f, r.size()) * std::max(0.01f, c.step - a.step);
    };
    std::vector<float> weights(points.size(), 1.0e9f);
    for (size_t i = 1; i + 1 < points.size(); ++i) weights[i] = weight(i);
    while (points.size() > keep) {
        const auto at = static_cast<size_t>(std::min_element(weights.begin() + 1, weights.end() - 1) - weights.begin());
        points[at - 1].curve = 0;
        points[at - 1].bend = zest::Bend::Single;
        points.erase(points.begin() + static_cast<std::ptrdiff_t>(at));
        weights.erase(weights.begin() + static_cast<std::ptrdiff_t>(at));
        for (const size_t i : {at - 1, at})
            if (i > 0 && i + 1 < points.size()) weights[i] = weight(i);
    }
}

/** Cada valor passa a ser a média do que há em volta, até `reach` passos para cada lado, com os de perto pesando mais. */
inline void smooth(Points& points, float reach) {
    if (reach <= 0 || points.size() < 3) return;
    const Points was = points;
    for (size_t i = 0; i < points.size(); ++i) {
        float sum = was[i].value, weights = 1;
        for (size_t k = i; k-- > 0 && was[i].step - was[k].step < reach;) {
            const float w = 1 - (was[i].step - was[k].step) / reach;
            sum += was[k].value * w, weights += w;
        }
        for (size_t k = i + 1; k < was.size() && was[k].step - was[i].step < reach; ++k) {
            const float w = 1 - (was[k].step - was[i].step) / reach;
            sum += was[k].value * w, weights += w;
        }
        points[i].value = sum / weights;
    }
}
/** Um degrau que o som ouviria como um estalo vira uma rampa curta. */
inline void soften(Points& points, float ramp = 0.25f) {
    for (size_t i = 1; i < points.size(); ++i) {
        const auto& before = points[i - 1];
        const float gap = points[i].step - before.step;
        if (before.bend == zest::Bend::Hold && gap > ramp && points.size() < kMost) { // o valor fica parado até perto do próximo
            points.insert(points.begin() + static_cast<std::ptrdiff_t>(i), {points[i].step - ramp, before.value, 0});
            points[i - 1].bend = zest::Bend::Single;
            points[i - 1].curve = 0;
            ++i;
        } else if (gap < ramp && std::fabs(points[i].value - before.value) > 1.0e-4f) {
            const float room = i + 1 < points.size() ? points[i + 1].step : points[i].step;
            points[i].step = std::min(before.step + ramp, room);
        }
    }
}
inline void roundAll(Points& points) {
    for (auto& p : points) {
        p.bend = zest::Bend::Smooth;
        p.curve = 0;
    }
}

/** O volume de um áudio ao longo do tempo, com `perStep` medidas por passo, esticado para `length` passos. */
inline Points follow(const zest::SampleData& sound, float length, int perStep, Range r) {
    Points out;
    const size_t frames = sound.left.size();
    const auto count = static_cast<size_t>(std::clamp(length * static_cast<float>(perStep), 1.0f, static_cast<float>(kMost - 1)));
    if (frames == 0) return out;
    float top = 1.0e-6f;
    for (size_t i = 0; i <= count; ++i) {
        const size_t from = std::min(frames - 1, frames * i / (count + 1)), to = std::max(from + 1, frames * (i + 1) / (count + 1));
        double sum = 0;
        for (size_t k = from; k < std::min(frames, to); ++k) sum += static_cast<double>(sound.left[k]) * sound.left[k] + static_cast<double>(sound.right[k]) * sound.right[k];
        const auto level = static_cast<float>(std::sqrt(sum / static_cast<double>(2 * (to - from))));
        out.push_back({length * static_cast<float>(i) / static_cast<float>(count), level, 0});
        top = std::max(top, level);
    }
    for (auto& p : out) p.value = r.low + p.value / top * r.size();
    return out;
}
} // namespace envelope
