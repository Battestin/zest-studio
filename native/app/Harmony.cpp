#include "Harmony.hpp"
#include "Scales.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace harmony {
namespace {
int wrap(int key) { return (key % 12 + 12) % 12; }

/** As escalas que não têm sete notas emprestam os acordes da maior ou da menor. */
int parent(int scale) {
    int count = 0;
    for (int n = 0; n < 12; ++n) count += scales::contains(scale, 0, n) ? 1 : 0;
    if (count == 7) return scale;
    return scales::contains(scale, 0, 3) && !scales::contains(scale, 0, 4) ? scales::kMinor : scales::kMajor;
}
/** Quanto cada grau (coluna) costuma vir depois de outro (linha), na música tonal. */
constexpr float kNext[7][7] = {
    {0.2f, 2, 1, 4, 4, 3, 0.3f}, {1, 0.1f, 0.7f, 1, 5, 1, 0.8f},   {0.7f, 1, 0.1f, 3, 0.8f, 4, 0.1f}, {3, 2, 0.6f, 0.1f, 4, 1.5f, 0.5f},
    {5, 0.5f, 0.6f, 1.5f, 0.1f, 3, 0.1f}, {1, 3, 1.5f, 4, 2.5f, 0.1f, 0.1f}, {5, 0.1f, 1.5f, 0.2f, 0.4f, 1, 0.1f}};
/** E no começo. */
constexpr float kFirst[7] = {8, 1, 0.5f, 2, 1, 3, 0};
} // namespace

float flow(int from, int to) { return from < 0 ? kFirst[to] : kNext[from][to]; }

bool Chord::contains(int key) const {
    return root >= 0 && std::any_of(notes.begin(), notes.end(), [&](int n) { return wrap(root + n) == wrap(key); });
}

Chord triad(Key key, int degree) {
    const int scale = parent(key.scale), first = scales::degree(scale, degree);
    Chord chord;
    chord.root = wrap(key.root + first);
    chord.notes = {0, scales::degree(scale, degree + 2) - first, scales::degree(scale, degree + 4) - first};
    chord.degree = degree;
    return chord;
}

Chord choose(Key key, const std::vector<int>& melody, const Chord& before, juce::Random& dice) {
    struct Option {
        Chord chord;
        float weight;
    };
    std::vector<Option> options;
    const auto fits = [&](const Chord& c) { return static_cast<int>(std::count_if(melody.begin(), melody.end(), [&](int k) { return c.contains(k); })); };
    int best = 0;
    for (int d = 0; d < 7; ++d) {
        const auto c = triad(key, d);
        const bool stable = c.notes[2] == 7; // os diminutos aparecem pouco
        options.push_back({c, (before.root < 0 ? kFirst[d] : kNext[before.degree][d]) * (stable ? 1.0f : 0.3f) + 0.02f});
        best = std::max(best, fits(c));
    }
    if (!melody.empty() && best == 0) { // nenhuma nota é do tom: maiores e menores de fora que dividem mais notas com ele
        options.clear();
        for (int root = 0; root < 12; ++root)
            for (const int third : {4, 3}) {
                Chord c;
                c.root = root;
                c.notes = {0, third, 7};
                const int inside = static_cast<int>(std::count_if(c.notes.begin(), c.notes.end(), [&](int n) { return scales::contains(key.scale, key.root, root + n); }));
                for (int d = 0; d < 7; ++d) // o grau mais perto, para o próximo acorde
                    if (std::abs(wrap(triad(key, d).root - root + 6) - 6) <= 1) c.degree = d;
                options.push_back({c, static_cast<float>(inside * inside) + (third == 4 ? 0.5f : 0.0f)});
                best = std::max(best, fits(c));
            }
    }
    float whole = 0;
    for (auto& o : options) {
        const int missing = best - fits(o.chord);
        o.weight *= missing == 0 ? 1.0f : missing == 1 && best > 2 ? 0.05f : 0.0f;
        whole += o.weight;
    }
    float roll = dice.nextFloat() * whole;
    for (const auto& o : options)
        if (o.weight > 0 && (roll -= o.weight) <= 0) return o.chord;
    return options.front().chord;
}

std::vector<int> below(const Chord& chord, int top) {
    std::vector<int> keys{top};
    for (int key = top - 1; key > top - 12 && key >= 0 && keys.size() < chord.notes.size(); --key)
        if (chord.contains(key)) keys.push_back(key);
    std::reverse(keys.begin(), keys.end());
    return keys;
}
std::vector<int> above(const Chord& chord, int low) {
    int first = low;
    for (int d = 0; d < 7; ++d) {
        if (chord.contains(low + d)) { first = low + d; break; }
        if (low - d >= 0 && chord.contains(low - d)) { first = low - d; break; }
    }
    std::vector<int> keys;
    for (int key = first; key < 128 && keys.size() < chord.notes.size(); ++key)
        if (chord.contains(key)) keys.push_back(key);
    return keys;
}
std::vector<int> nearest(const Chord& chord, const std::vector<int>& before, int middle) {
    const auto centre = [](const std::vector<int>& keys) { return static_cast<float>(std::accumulate(keys.begin(), keys.end(), 0)) / static_cast<float>(keys.size()); };
    const float aim = before.empty() ? static_cast<float>(middle) : (centre(before) * 2 + static_cast<float>(middle)) / 3; // sem fugir para longe
    std::vector<int> best;
    for (int low = std::max(0, middle - 14); low < middle + 8; ++low) {
        if (!chord.contains(low)) continue;
        const auto keys = above(chord, low);
        if (best.empty() || std::abs(centre(keys) - aim) < std::abs(centre(best) - aim)) best = keys;
    }
    return best;
}
} // namespace harmony
