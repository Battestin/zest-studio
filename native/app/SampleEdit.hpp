// Edições num áudio já carregado. Cada função devolve um áudio novo: o original nunca muda,
// porque o desfazer e o motor ainda podem estar usando ele.
#pragma once
#include "zest/engine.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace sample {

using Data = zest::SampleData;

/** Um trecho em amostras, [from, to). Vazio quer dizer o áudio inteiro. */
struct Range {
    size_t from = 0, to = 0;
};

inline Range whole(const Data& d, Range r) {
    r.to = std::min(r.to, d.left.size());
    if (r.to <= r.from) return {0, d.left.size()};
    return r;
}

inline float peak(const Data& d, Range r = {}) {
    r = whole(d, r);
    float top = 0;
    for (size_t i = r.from; i < r.to; ++i) top = std::max({top, std::fabs(d.left[i]), std::fabs(d.right[i])});
    return top;
}

/** Aplica `f(valor, posição de 0 a 1 dentro do trecho)` aos dois canais. */
template <class F>
Data shape(const Data& d, Range r, F f) {
    Data out = d;
    r = whole(d, r);
    const float span = static_cast<float>(std::max<size_t>(1, r.to - r.from - 1));
    for (size_t i = r.from; i < r.to; ++i) {
        const float at = static_cast<float>(i - r.from) / span;
        out.left[i] = f(out.left[i], at);
        out.right[i] = f(out.right[i], at);
    }
    return out;
}

inline Data gain(const Data& d, Range r, float factor) {
    return shape(d, r, [=](float v, float) { return std::clamp(v * factor, -1.0f, 1.0f); });
}
/** Leva o ponto mais alto do trecho a quase 0 dB. */
inline Data normalise(const Data& d, Range r) {
    const float top = peak(d, r);
    return top > 1.0e-5f ? gain(d, r, 0.98f / top) : d;
}
inline Data fadeIn(const Data& d, Range r) { return shape(d, r, [](float v, float at) { return v * at; }); }
inline Data fadeOut(const Data& d, Range r) { return shape(d, r, [](float v, float at) { return v * (1 - at); }); }
inline Data silence(const Data& d, Range r) { return shape(d, r, [](float, float) { return 0.0f; }); }

inline Data reverse(const Data& d, Range r) {
    Data out = d;
    r = whole(d, r);
    for (auto* side : {&out.left, &out.right})
        std::reverse(side->begin() + static_cast<std::ptrdiff_t>(r.from), side->begin() + static_cast<std::ptrdiff_t>(r.to));
    return out;
}

/** Troca o trecho por `other` (ou põe `other` naquele ponto, com um trecho vazio). */
inline Data insert(const Data& d, Range r, const Data& other) {
    r.from = std::min(r.from, d.left.size());
    r.to = std::clamp(r.to, r.from, d.left.size());
    Data out;
    out.rate = d.rate;
    const double step = other.rate > 0 && d.rate > 0 ? static_cast<double>(other.rate) / d.rate : 1.0;
    const auto count = static_cast<size_t>(static_cast<double>(other.left.size()) / step);
    const auto put = [&](const std::vector<float>& own, const std::vector<float>& extra, std::vector<float>& to) {
        to.reserve(own.size() + count);
        to.assign(own.begin(), own.begin() + static_cast<std::ptrdiff_t>(r.from));
        for (size_t i = 0; i < count; ++i) { // na taxa deste áudio
            const double at = static_cast<double>(i) * step;
            const auto whole = static_cast<size_t>(at);
            const auto part = static_cast<float>(at - static_cast<double>(whole));
            const float a = extra[whole], b = whole + 1 < extra.size() ? extra[whole + 1] : a;
            to.push_back(a + (b - a) * part);
        }
        to.insert(to.end(), own.begin() + static_cast<std::ptrdiff_t>(r.to), own.end());
    };
    put(d.left, other.left, out.left);
    put(d.right, other.right, out.right);
    return out;
}

/** Fica só com o trecho. */
inline Data crop(const Data& d, Range r) {
    r = whole(d, r);
    if (r.to - r.from < 2) return d;
    Data out;
    out.rate = d.rate;
    out.left.assign(d.left.begin() + static_cast<std::ptrdiff_t>(r.from), d.left.begin() + static_cast<std::ptrdiff_t>(r.to));
    out.right.assign(d.right.begin() + static_cast<std::ptrdiff_t>(r.from), d.right.begin() + static_cast<std::ptrdiff_t>(r.to));
    return out;
}

/** Tira o trecho e junta o que sobrou. */
inline Data remove(const Data& d, Range r) {
    r = whole(d, r);
    if (d.left.size() - (r.to - r.from) < 2) return d;
    Data out = d;
    for (auto* side : {&out.left, &out.right})
        side->erase(side->begin() + static_cast<std::ptrdiff_t>(r.from), side->begin() + static_cast<std::ptrdiff_t>(r.to));
    return out;
}

/** Apara o silêncio (abaixo de -60 dB) do começo e do fim. */
inline Data trimSilence(const Data& d) {
    const auto loud = [&](size_t i) { return std::fabs(d.left[i]) > 0.001f || std::fabs(d.right[i]) > 0.001f; };
    size_t from = 0, to = d.left.size();
    while (from < to && !loud(from)) ++from;
    while (to > from && !loud(to - 1)) --to;
    return to - from < 2 ? d : crop(d, {from, to});
}

/**
 * Muda a duração sem mudar o tom (2 = o dobro do tempo). Técnica WSOLA: o áudio é remontado
 * com pedaços curtos sobrepostos, e cada pedaço é escolhido onde a onda emenda melhor.
 */
inline Data stretch(const Data& d, double ratio) {
    const auto length = d.left.size();
    const int window = std::max(64, static_cast<int>(d.rate * 0.046f)) & ~1;
    if (length < static_cast<size_t>(window) * 2 || ratio <= 0.05 || std::fabs(ratio - 1) < 1.0e-6) return d;
    const int hop = window / 2, reach = window / 4;
    const auto wanted = static_cast<size_t>(std::llround(static_cast<double>(length) * ratio));
    Data out;
    out.rate = d.rate;
    out.left.assign(wanted, 0.0f);
    out.right.assign(wanted, 0.0f);
    std::vector<float> weight(wanted, 0.0f), curve(static_cast<size_t>(window));
    for (int i = 0; i < window; ++i)
        curve[static_cast<size_t>(i)] = 0.5f - 0.5f * std::cos(6.2831853f * (static_cast<float>(i) + 0.5f) / static_cast<float>(window));
    const long last = static_cast<long>(length) - window;
    const auto mono = [&](long i) { return d.left[static_cast<size_t>(i)] + d.right[static_cast<size_t>(i)]; };
    long chosen = 0;
    for (long k = 0; k * hop < static_cast<long>(wanted); ++k) {
        long best = std::clamp(std::lround(static_cast<double>(k * hop) / ratio), 0L, last);
        if (k > 0) {
            const long natural = std::min(chosen + hop, last); // como a onda continuaria
            const long target = best;
            double bestScore = -1.0e30;
            for (long at = std::max(0L, target - reach); at <= std::min(last, target + reach); at += 2) {
                double dot = 0, energy = 1.0e-9;
                for (int i = 0; i < hop; i += 3) {
                    const double v = mono(at + i);
                    dot += v * mono(natural + i);
                    energy += v * v;
                }
                const double score = dot / std::sqrt(energy);
                if (score > bestScore) {
                    bestScore = score;
                    best = at;
                }
            }
        }
        chosen = best;
        for (int i = 0; i < window; ++i) {
            const auto to = static_cast<size_t>(k * hop + i);
            if (to >= wanted) break;
            const float w = curve[static_cast<size_t>(i)];
            out.left[to] += d.left[static_cast<size_t>(chosen + i)] * w;
            out.right[to] += d.right[static_cast<size_t>(chosen + i)] * w;
            weight[to] += w;
        }
    }
    for (size_t i = 0; i < wanted; ++i)
        if (weight[i] > 0.05f) {
            out.left[i] /= weight[i];
            out.right[i] /= weight[i];
        }
    return out;
}

/** Muda o tom em semitons sem mudar a duração: estica e depois toca mais rápido (ou devagar). */
inline Data pitch(const Data& d, double semitones) {
    const double factor = std::pow(2.0, semitones / 12.0);
    const Data longer = stretch(d, factor);
    if (longer.left.size() == d.left.size() && std::fabs(factor - 1) > 1.0e-6) return d; // curto demais
    Data out;
    out.rate = d.rate;
    out.left.resize(d.left.size());
    out.right.resize(d.right.size());
    const double step = static_cast<double>(longer.left.size()) / static_cast<double>(d.left.size());
    const long end = static_cast<long>(longer.left.size()) - 1;
    for (size_t i = 0; i < d.left.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        const long n = static_cast<long>(at);
        const float t = static_cast<float>(at - static_cast<double>(n));
        const auto cubic = [&](const std::vector<float>& v) { // Catmull-Rom
            const auto get = [&](long j) { return v[static_cast<size_t>(std::clamp(j, 0L, end))]; };
            const float a = get(n - 1), b = get(n), c = get(n + 1), e = get(n + 2);
            return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)));
        };
        out.left[i] = cubic(longer.left);
        out.right[i] = cubic(longer.right);
    }
    return out;
}

/**
 * Onde cada som começa: pontos em que o volume sobe de repente. `sensitivity` de 0 a 1 (mais alto,
 * mais pontos). O primeiro é sempre o começo.
 */
inline std::vector<size_t> onsets(const Data& d, float sensitivity = 0.5f, size_t limit = 32) {
    std::vector<size_t> found{0};
    const auto hop = static_cast<size_t>(std::max(1.0f, d.rate * 0.005f));
    if (d.left.size() < hop * 4) return found;
    std::vector<float> level(d.left.size() / hop);
    float loudest = 0;
    for (size_t i = 0; i < level.size(); ++i) {
        for (size_t k = i * hop; k < (i + 1) * hop; ++k) level[i] = std::max({level[i], std::fabs(d.left[k]), std::fabs(d.right[k])});
        loudest = std::max(loudest, level[i]);
    }
    const float jump = 2.8f - 1.6f * std::clamp(sensitivity, 0.0f, 1.0f); // quantas vezes mais alto que antes
    const float floor = loudest * (0.15f - 0.12f * std::clamp(sensitivity, 0.0f, 1.0f));
    const auto gap = static_cast<size_t>(d.rate * 0.07f) / hop + 1;
    size_t last = 0;
    for (size_t i = 1; i < level.size() && found.size() < limit; ++i) {
        float before = 0;
        const size_t from = i > 6 ? i - 6 : 0;
        for (size_t k = from; k < i; ++k) before += level[k];
        before /= static_cast<float>(i - from);
        if (level[i] > floor && level[i] > before * jump && i - last >= gap) {
            found.push_back(i * hop);
            last = i;
        }
    }
    return found;
}

/**
 * Muda o tom de uma voz sem mudar o "tamanho da garganta" (os formantes), na mesma duração: não
 * fica com voz de esquilo. Recorta um pedaço a cada período e os reposiciona mais perto ou mais
 * longe uns dos outros (TD-PSOLA). Funciona com uma voz ou um instrumento por vez.
 */
inline Data voicePitch(const Data& d, double semitones) {
    const double ratio = std::clamp(std::pow(2.0, semitones / 12.0), 0.5, 2.0);
    const long size = static_cast<long>(d.left.size());
    const long shortest = static_cast<long>(d.rate / 500), longest = static_cast<long>(d.rate / 70);
    if (size < longest * 4 || shortest < 2) return d;
    std::vector<float> mono(d.left.size());
    for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (d.left[i] + d.right[i]);
    const auto at = [&](long i) { return i >= 0 && i < size ? mono[static_cast<size_t>(i)] : 0.0f; };
    const auto alike = [&](long a, long b, long count, long step) { // correlação de -1 a 1
        double both = 0, one = 0, other = 0;
        for (long i = 0; i < count; i += step) {
            const double x = at(a + i), y = at(b + i);
            both += x * y;
            one += x * x;
            other += y * y;
        }
        return one > 1e-6 && other > 1e-6 ? both / std::sqrt(one * other) : 0.0;
    };
    // onde está cada período
    struct Mark {
        long position, period;
        bool voiced;
    };
    std::vector<Mark> marks;
    const long unvoiced = static_cast<long>(d.rate * 0.008f);
    long period = unvoiced, measured = -longest * 4;
    bool voiced = false;
    for (long t = 0; t < size;) {
        if (t - measured >= longest) { // mede de novo a cada poucos milissegundos
            measured = t;
            const long window = longest * 2, step = std::max(1L, static_cast<long>(d.rate / 12000));
            double best = 0;
            std::vector<double> found(static_cast<size_t>(longest - shortest + 1));
            for (long lag = shortest; lag <= longest; ++lag) {
                found[static_cast<size_t>(lag - shortest)] = alike(t, t + lag, window, step);
                best = std::max(best, found[static_cast<size_t>(lag - shortest)]);
            }
            voiced = best > 0.5;
            period = unvoiced;
            if (voiced) // o primeiro pico quase tão bom quanto o melhor: os seguintes são oitavas abaixo
                for (size_t i = 1; i + 1 < found.size(); ++i)
                    if (found[i] > best * 0.9 && found[i] >= found[i - 1] && found[i] >= found[i + 1]) {
                        period = shortest + static_cast<long>(i);
                        break;
                    }
        }
        marks.push_back({t, period, voiced});
        long next = t + period;
        if (voiced) { // ajusta para o pedaço seguinte encaixar no anterior
            double best = -2;
            long chosen = next;
            for (long c = next - period / 6; c <= next + period / 6; ++c) {
                const double score = alike(t - period / 2, c - period / 2, period, 1);
                if (score > best) {
                    best = score;
                    chosen = c;
                }
            }
            next = chosen;
        }
        t = std::max(next, t + shortest / 2);
    }
    Data out;
    out.rate = d.rate;
    out.left.assign(d.left.size(), 0.0f);
    out.right.assign(d.right.size(), 0.0f);
    std::vector<float> weight(d.left.size(), 0.0f);
    size_t near = 0;
    for (double s = 0; s < static_cast<double>(size);) {
        while (near + 1 < marks.size() && std::fabs(static_cast<double>(marks[near + 1].position) - s)
                                              <= std::fabs(static_cast<double>(marks[near].position) - s))
            ++near;
        const Mark m = marks[near];
        const long centre = static_cast<long>(std::llround(s));
        for (long i = -m.period; i < m.period; ++i) {
            const long from = m.position + i, to = centre + i;
            if (from < 0 || from >= size || to < 0 || to >= size) continue;
            const float w = 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(i) / static_cast<float>(m.period));
            out.left[static_cast<size_t>(to)] += d.left[static_cast<size_t>(from)] * w;
            out.right[static_cast<size_t>(to)] += d.right[static_cast<size_t>(from)] * w;
            weight[static_cast<size_t>(to)] += w;
        }
        s += static_cast<double>(m.period) / (m.voiced ? ratio : 1.0);
    }
    for (size_t i = 0; i < out.left.size(); ++i) {
        const float w = std::max(weight[i], 0.7f);
        out.left[i] /= w;
        out.right[i] /= w;
    }
    return out;
}

/** A tecla escrita no nome de um arquivo ("Piano C#4"), na numeração do piano roll (C5 = 60), ou -1. */
inline int noteInName(const std::string& name) {
    static const int semitone[7] = {9, 11, 0, 2, 4, 5, 7}; // A B C D E F G
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    int found = -1;
    for (size_t i = 0; i < name.size(); ++i) {
        if (name[i] < 'A' || name[i] > 'G' || (i > 0 && letter(name[i - 1]))) continue;
        size_t at = i + 1;
        int key = semitone[name[i] - 'A'];
        if (at < name.size() && (name[at] == '#' || name[at] == 'b')) key += name[at++] == '#' ? 1 : -1;
        if (at >= name.size() || !digit(name[at])) continue;
        int octave = name[at++] - '0';
        if (at < name.size() && digit(name[at])) octave = octave * 10 + (name[at++] - '0');
        if (at < name.size() && letter(name[at])) continue;
        key += octave * 12;
        if (key >= 0 && key <= 127) found = key; // o último vale: o começo costuma ser o nome do instrumento
    }
    return found;
}

struct Part {
    Data data;
    int root = 60;
};
struct Multi {
    Data data;
    std::vector<float> start; // fração do áudio
    std::vector<int> root;
};

/** Emenda os arquivos num áudio só, do mais grave ao mais agudo, todos na taxa do primeiro. */
inline Multi combine(std::vector<Part> parts) {
    Multi out;
    if (parts.empty()) return out;
    out.data.rate = parts.front().data.rate;
    std::stable_sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.root < b.root; });
    std::vector<size_t> at;
    for (const auto& part : parts) {
        at.push_back(out.data.left.size());
        out.root.push_back(part.root);
        const double step = part.data.rate / out.data.rate;
        const auto size = part.data.left.size();
        const auto frames = static_cast<size_t>(static_cast<double>(size) / step);
        for (size_t i = 0; i < frames; ++i) {
            const double from = static_cast<double>(i) * step;
            const size_t n = std::min(static_cast<size_t>(from), size - 1), m = std::min(n + 1, size - 1);
            const float t = static_cast<float>(from - static_cast<double>(n));
            out.data.left.push_back(part.data.left[n] + (part.data.left[m] - part.data.left[n]) * t);
            out.data.right.push_back(part.data.right[n] + (part.data.right[m] - part.data.right[n]) * t);
        }
    }
    for (const auto start : at)
        out.start.push_back(static_cast<float>(static_cast<double>(start) / static_cast<double>(out.data.left.size())));
    return out;
}

/** Só o que está entre os dois instantes, em segundos; vazio se não houver pelo menos 50 ms. */
inline Data between(const Data& d, double from, double to) {
    Data out;
    out.rate = d.rate;
    const double size = static_cast<double>(d.left.size());
    const auto a = static_cast<size_t>(std::clamp(from * d.rate, 0.0, size));
    const auto b = static_cast<size_t>(std::clamp(to * d.rate, 0.0, size));
    if (b <= a || static_cast<double>(b - a) < d.rate * 0.05) return out;
    out.left.assign(d.left.begin() + static_cast<long>(a), d.left.begin() + static_cast<long>(b));
    out.right.assign(d.right.begin() + static_cast<long>(a), d.right.begin() + static_cast<long>(b));
    return out;
}

} // namespace sample
