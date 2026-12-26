// O que se faz com o áudio de um canal antes de ele tocar. As contas são feitas uma vez, quando o botão
// é solto; o áudio original fica guardado e nunca muda.
#pragma once
#include "SampleEdit.hpp"
#include "zest/effects.hpp"
#include <memory>

namespace sample {

/**
 * Como o áudio muda de duração e de tom. `Tape` e `Live` são feitos pelo motor enquanto toca; os outros,
 * aqui. O número vai nos arquivos: novos só no fim.
 */
enum class Stretching { Tape, Live, General, Voice, SlicesLonger, SlicesMoved, Auto };
constexpr int kStretchings = 7;
inline constexpr const char* kStretchNames[kStretchings] = {"Resample", "Esticar", "Comum", "Uma voz só", "Esticar fatias", "Mudar fatias de lugar", "Auto"};
/** Como cada nota entra e sai sem estalar, na ordem de zest::kDeclicks. */
inline constexpr const char* kDeclickNames[] = {"Só na saída (sem vazar)", "Transiente (sem vazar)", "Transiente (vaza)", "Comum (vaza)", "Suave (vaza)", "Emenda (vaza)"};
constexpr float kLongestSteps = 368; // 23 compassos

struct Preparation {
    // ajustes
    bool noBias = false, normalise = false, reverse = false, invert = false, fadeSides = false, swap = false;
    float from = 0, to = 1;                               // o pedaço que fica
    float fadeIn = 0, fadeOut = 0, loopFade = 0, trim = 0; // 0 a 1; em 0, desligado
    // efeitos
    float boost = 0;
    bool clip = false;
    float tilt = 0;                       // -1 abafa, 1 clareia
    float ringMix = 0, ringRate = 0.5f;
    float cutoff = 1, resonance = 0;
    bool hall = false;                    // o reverb: sala pequena ou grande
    float reverb = 0;
    float sides = 0;                      // -1 a 1: que lado sai antes
    float pogo = 0;                       // -1 a 1: a afinação escorrega no começo
    // duração e tom
    Stretching stretching = Stretching::Tape;
    float pitch = 0;                      // semitons
    float multiply = 1;                   // vezes a duração
    float steps = 0;                      // a duração em passos da música; 0: a do arquivo

    bool live() const { return stretching == Stretching::Tape || stretching == Stretching::Live; }
    /** O áudio sai como entrou? O esticar que o motor faz não conta. */
    bool neutral() const {
        const bool plain = !noBias && !normalise && !reverse && !invert && !fadeSides && !swap && !clip;
        const bool flat = std::max({from, 1 - to, fadeIn, fadeOut, loopFade, trim, boost, std::fabs(tilt), ringMix, 1 - cutoff, reverb, std::fabs(sides), std::fabs(pogo)}) <= 0;
        return plain && flat && (live() || (steps <= 0 && std::fabs(multiply - 1) < 0.0001f && std::fabs(pitch) < 0.001f));
    }
    /** Quantas vezes a duração do arquivo (`seconds`), neste andamento. */
    double ratio(double seconds, float tempo) const {
        const double wanted = steps > 0 ? steps * 15.0 / tempo : seconds;
        return seconds > 0 ? std::clamp(wanted * multiply / seconds, 0.05, 40.0) : 1.0;
    }
};

/** Estica cada batida sozinha, para o ataque delas não borrar; com `whole`, só muda as batidas de lugar. */
inline Data stretchSlices(const Data& d, double ratio, bool whole, const std::vector<size_t>& marks) {
    const auto starts = marks.size() > 1 ? marks : onsets(d, 0.5f, 256);
    Data out;
    out.rate = d.rate;
    const auto size = static_cast<size_t>(std::max(2.0, static_cast<double>(d.left.size()) * ratio));
    out.left.assign(size, 0.0f);
    out.right.assign(size, 0.0f);
    const auto edge = static_cast<size_t>(d.rate * 0.004f); // as pontas de cada pedaço não estalam
    for (size_t i = 0; i < starts.size(); ++i) {
        const size_t end = i + 1 < starts.size() ? starts[i + 1] : d.left.size();
        if (end < starts[i] + 2) continue;
        auto piece = crop(d, {starts[i], end});
        if (!whole) piece = stretch(piece, ratio);
        const auto at = static_cast<size_t>(static_cast<double>(starts[i]) * ratio), next = std::min(size, static_cast<size_t>(static_cast<double>(end) * ratio));
        const size_t length = std::min(piece.left.size(), next > at ? next - at : 0);
        for (size_t k = 0; k < length; ++k) {
            const float level = std::min(1.0f, static_cast<float>(length - k) / static_cast<float>(edge));
            out.left[at + k] = piece.left[k] * level;
            out.right[at + k] = piece.right[k] * level;
        }
    }
    return out;
}

/** O áudio em outra velocidade, que pode mudar no caminho: `speed(segundos)` amostras a cada uma. */
template <class F>
Data resampled(const Data& d, F speed) {
    Data out;
    out.rate = d.rate;
    const double end = static_cast<double>(d.left.size()) - 1;
    for (double at = 0; at < end && out.left.size() < d.left.size() * 40; at += speed(static_cast<double>(out.left.size()) / d.rate)) {
        const auto whole = static_cast<size_t>(at);
        const auto part = static_cast<float>(at - static_cast<double>(whole));
        out.left.push_back(zest::cubicAt(d.left, whole, part));
        out.right.push_back(zest::cubicAt(d.right, whole, part));
    }
    return out.left.size() < 2 ? d : out;
}

/** O áudio em outra taxa de amostras, com filtro para não sobrar o que não cabe nela (sinc com janela). */
inline Data atRate(const Data& d, float rate) {
    if (std::fabs(d.rate - rate) < 0.5f || d.left.size() < 2) return d;
    constexpr int kTaps = 48, kPhases = 512;
    const double step = d.rate / rate, pass = std::min(1.0, 1 / step);
    const int half = static_cast<int>(std::ceil(kTaps / 2 / pass)), taps = half * 2;
    // o filtro em cada fração de amostra; entre duas, em linha reta
    std::vector<float> table(static_cast<size_t>(taps) * (kPhases + 1));
    for (int phase = 0; phase <= kPhases; ++phase) {
        float* row = &table[static_cast<size_t>(phase) * static_cast<size_t>(taps)];
        double sum = 0;
        for (int k = 0; k < taps; ++k) {
            const double x = (k - half + 1 - static_cast<double>(phase) / kPhases) * pass, edge = x / (half * pass);
            const double y = std::fabs(x) < 1e-9 ? 1.0 : std::sin(3.14159265358979 * x) / (3.14159265358979 * x);
            row[k] = std::fabs(edge) < 1 ? static_cast<float>(y * (0.5 + 0.5 * std::cos(3.14159265358979 * edge))) : 0.0f;
            sum += row[k];
        }
        for (int k = 0; k < taps; ++k) row[k] /= static_cast<float>(sum);
    }
    Data out;
    out.rate = rate;
    const auto count = static_cast<size_t>(static_cast<double>(d.left.size()) / step);
    const auto side = [&](const std::vector<float>& in, std::vector<float>& to) {
        std::vector<float> padded(in.size() + static_cast<size_t>(taps) * 2, 0.0f); // silêncio nas pontas
        std::copy(in.begin(), in.end(), padded.begin() + taps);
        to.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const double at = static_cast<double>(i) * step;
            const auto middle = static_cast<size_t>(at);
            const double phase = (at - static_cast<double>(middle)) * kPhases;
            const auto which = static_cast<size_t>(phase);
            const auto part = static_cast<float>(phase - static_cast<double>(which));
            const float *a = &table[which * static_cast<size_t>(taps)], *b = a + taps, *x = &padded[middle + static_cast<size_t>(taps - half + 1)];
            float sum = 0, next = 0;
            for (int k = 0; k < taps; ++k) {
                sum += x[k] * a[k];
                next += x[k] * b[k];
            }
            to[i] = sum + (next - sum) * part;
        }
    };
    side(d.left, out.left);
    side(d.right, out.right);
    return out;
}

/** Emenda o loop: o fim dele se mistura com o que vem antes do começo, e a volta não se ouve. */
inline Data blendLoop(const Data& d, float amount, float loopStart, float loopEnd) {
    const auto size = static_cast<double>(d.left.size());
    const auto from = static_cast<size_t>(size * loopStart), to = std::min(d.left.size(), static_cast<size_t>(size * loopEnd));
    if (to <= from + 2) return d;
    const auto length = static_cast<size_t>(static_cast<double>(std::min(to - from, from)) * amount);
    Data out = d;
    for (size_t i = 0; i < length; ++i) {
        const float in = static_cast<float>(i + 1) / static_cast<float>(length), up = std::sin(in * zest::kPi / 2), down = std::cos(in * zest::kPi / 2);
        out.left[to - length + i] = d.left[to - length + i] * down + d.left[from - length + i] * up;
        out.right[to - length + i] = d.right[to - length + i] * down + d.right[from - length + i] * up;
    }
    return out;
}

/** O áudio como vai tocar. `marks`: onde começam as batidas, se o arquivo traz; vazio, elas são procuradas. */
inline Data prepared(const Data& original, const Preparation& p, float tempo, float loopStart, float loopEnd, const std::vector<size_t>& marks = {}) {
    Data d = original;
    if (p.from > 0 || p.to < 1) {
        const auto size = static_cast<float>(d.left.size());
        d = crop(d, {static_cast<size_t>(size * std::min(p.from, p.to)), static_cast<size_t>(size * std::max(p.from, p.to))});
    }
    if (p.noBias)
        for (auto* side : {&d.left, &d.right}) {
            double sum = 0;
            for (const float v : *side) sum += v;
            const auto bias = static_cast<float>(sum / static_cast<double>(side->size()));
            for (float& v : *side) v -= bias;
        }
    if (p.trim > 0) { // tira do fim o que está abaixo deste volume
        const float limit = p.trim * p.trim * peak(d);
        size_t end = d.left.size();
        while (end > 2 && std::fabs(d.left[end - 1]) <= limit && std::fabs(d.right[end - 1]) <= limit) --end;
        d = crop(d, {0, end});
    }
    if (p.reverse) d = reverse(d, {});
    if (!p.live()) {
        const double ratio = p.ratio(static_cast<double>(d.left.size()) / d.rate, tempo);
        auto how = p.stretching;
        if (how == Stretching::Auto) how = marks.size() > 2 || onsets(d).size() > 2 ? Stretching::SlicesLonger : Stretching::General;
        if (std::fabs(ratio - 1) > 1e-4) {
            const bool moved = p.reverse || p.from > 0 || p.to < 1; // as marcas do arquivo não servem mais
            d = how == Stretching::SlicesLonger || how == Stretching::SlicesMoved ? stretchSlices(d, ratio, how == Stretching::SlicesMoved, moved ? std::vector<size_t>{} : marks)
                                                                                 : stretch(d, ratio);
        }
        if (std::fabs(p.pitch) > 0.001f) d = how == Stretching::Voice ? voicePitch(d, p.pitch) : pitch(d, p.pitch);
    }
    if (p.pogo != 0) d = resampled(d, [&](double t) { return std::pow(2.0, p.pogo * 3.0 * std::exp(-t / 0.05)); });
    if (p.invert) d = gain(d, {}, -1);
    if (p.swap) std::swap(d.left, d.right);
    if (p.fadeSides) {
        const float span = static_cast<float>(d.left.size());
        for (size_t i = 0; i < d.left.size(); ++i) {
            const float at = static_cast<float>(i) / span, both = 0.5f * (d.left[i] + d.right[i]);
            d.left[i] = both * std::cos(at * zest::kPi / 2) * 1.4142f;
            d.right[i] = both * std::sin(at * zest::kPi / 2) * 1.4142f;
        }
    }
    if (p.tilt != 0 || p.cutoff < 1)
        for (auto* side : {&d.left, &d.right}) {
            zest::Biquad low, high;
            zest::VoiceFilter filter;
            low.set(zest::Biquad::Type::LowShelf, d.rate, 300, 0.7f, -9 * p.tilt);
            high.set(zest::Biquad::Type::HighShelf, d.rate, 2500, 0.7f, 12 * p.tilt);
            filter.set(zest::FilterKind::Svf, d.rate, zest::cutoffAt(p.cutoff), zest::resonanceAt(p.resonance));
            for (float& v : *side) {
                if (p.tilt != 0) v = high.process(low.process(v));
                if (p.cutoff < 1) v = filter.process(v, 0);
            }
        }
    if (p.ringMix > 0) {
        const float step = 2 * zest::kPi * 20 * std::pow(2.0f, p.ringRate * 8) / d.rate;
        for (size_t i = 0; i < d.left.size(); ++i) {
            const float wave = 1 - p.ringMix + p.ringMix * std::sin(step * static_cast<float>(i));
            d.left[i] *= wave;
            d.right[i] *= wave;
        }
    }
    if (p.boost > 0 || p.clip) {
        const float up = std::pow(10.0f, p.boost * 1.2f); // até 24 dB
        for (auto* side : {&d.left, &d.right})
            for (float& v : *side) v = p.clip ? std::clamp(v * up, -1.0f, 1.0f) : v * up;
    }
    if (p.sides != 0) {
        const auto late = static_cast<size_t>(std::fabs(p.sides) * d.rate * 0.03f);
        auto &first = p.sides > 0 ? d.left : d.right, &second = p.sides > 0 ? d.right : d.left;
        first.insert(first.end(), late, 0.0f);
        second.insert(second.begin(), late, 0.0f);
    }
    if (p.reverb > 0) {
        const auto effect = zest::makeEffect(zest::EffectType::Reverb);
        effect->setParam(0, p.hall ? 2.8f : 0.6f);
        effect->setParam(1, p.reverb * 0.6f);
        effect->prepare(d.rate);
        const auto dry = d.left.size();
        const auto tail = static_cast<size_t>(d.rate * (p.hall ? 4.0f : 1.5f));
        d.left.resize(dry + tail);
        d.right.resize(dry + tail);
        for (size_t at = 0; at < d.left.size(); at += 256)
            effect->process(d.left.data() + at, d.right.data() + at, static_cast<int>(std::min<size_t>(256, d.left.size() - at)));
        d = trimSilence(d);
    }
    const auto length = d.left.size();
    const auto part = [&](float knob) { return static_cast<size_t>(knob * static_cast<float>(length)); };
    if (part(p.fadeIn) > 1) d = shape(d, {0, part(p.fadeIn)}, [](float v, float at) { return v * at * at * at; });
    if (part(p.fadeOut) > 1) d = shape(d, {length - part(p.fadeOut), length}, [](float v, float at) { return v * (1 - at) * (1 - at) * (1 - at); });
    if (p.normalise)
        if (const float top = peak(d); top > 1e-5f)
            for (auto* side : {&d.left, &d.right})
                for (float& v : *side) v /= top;
    if (p.loopFade > 0) d = blendLoop(d, p.loopFade, loopStart, loopEnd);
    return d;
}

} // namespace sample
