// Reverb por convolução: aplica no som a "resposta" gravada de um ambiente (um estalo numa sala,
// numa igreja, numa caixa). A conta é feita em blocos, no domínio da frequência, para caber
// respostas de vários segundos. Incluído dentro do namespace anônimo de effects.cpp.

class Convolution final : public Effect {
public:
    static constexpr int kPart = 256, kSize = kPart * 2;
    static constexpr float kMaxSeconds = 6;

    /** Sem áudio, usa uma sala sintética de 1,5 s. */
    Convolution(const float* left, const float* right, int frames, float rate) : Effect(EffectType::Convolution), rate_(rate) {
        if (left != nullptr && right != nullptr && frames > 0) {
            source_[0].assign(left, left + frames);
            source_[1].assign(right, right + frames);
        }
    }

    void prepare(float sampleRate) override {
        sampleRate_ = sampleRate;
        if (source_[0].empty()) makeRoom();
        for (int i = 0; i < kPart; ++i) {
            const float angle = -2 * kPi * static_cast<float>(i) / kSize;
            twiddle_[static_cast<std::size_t>(i)] = {std::cos(angle), std::sin(angle)};
        }
        const double step = rate_ / sampleRate;
        const auto length = static_cast<std::size_t>(
            std::max(1.0, std::min(static_cast<double>(source_[0].size()) / step, static_cast<double>(kMaxSeconds * sampleRate))));
        std::vector<float> impulse[2];
        double energy = 0;
        for (int c = 0; c < 2; ++c) {
            impulse[c].resize(length);
            for (std::size_t i = 0; i < length; ++i) {
                const double at = static_cast<double>(i) * step;
                const auto n = std::min(static_cast<std::size_t>(at), source_[c].size() - 1);
                const auto m = std::min(n + 1, source_[c].size() - 1);
                const float t = static_cast<float>(at - static_cast<double>(n));
                const float v = source_[c][n] + (source_[c][m] - source_[c][n]) * t;
                impulse[c][i] = std::isfinite(v) ? v : 0.0f;
                energy += static_cast<double>(impulse[c][i]) * impulse[c][i];
            }
        }
        // todo ambiente sai com o mesmo volume, não importa como foi gravado
        const float scale = energy > 1e-12 ? static_cast<float>(1.0 / std::sqrt(energy / 2)) : 0.0f;
        parts_ = static_cast<int>((length + kPart - 1) / kPart);
        for (int c = 0; c < 2; ++c) {
            auto& side = sides_[c];
            side.response.assign(static_cast<std::size_t>(parts_ * kSize), {});
            side.history.assign(static_cast<std::size_t>(parts_ * kSize), {});
            for (int p = 0; p < parts_; ++p) {
                Complex* block = side.response.data() + p * kSize;
                for (int i = 0; i < kPart; ++i) {
                    const auto at = static_cast<std::size_t>(p * kPart + i);
                    if (at < length) block[i] = {impulse[c][at] * scale, 0.0f};
                }
                transform(block);
            }
            side.input.fill(0);
            side.output.fill(0);
            side.dry.fill(0);
            side.delay.assign(static_cast<std::size_t>(sampleRate * 0.2f) + 2, 0.0f);
        }
        fill_ = newest_ = delayAt_ = 0;
    }

    int latency() const override { return kPart; }

    void process(float* left, float* right, int frames) override {
        const float mix = param(0), gain = gainOf(param(1));
        const int length = static_cast<int>(sides_[0].delay.size());
        const int wait = std::clamp(static_cast<int>(param(2) * sampleRate_), 0, length - 1);
        float* io[2] = {left, right};
        for (int i = 0; i < frames; ++i) {
            for (int c = 0; c < 2; ++c) {
                auto& side = sides_[c];
                const float in = io[c][i];
                side.delay[static_cast<std::size_t>(delayAt_)] = in;
                side.input[static_cast<std::size_t>(kPart + fill_)] =
                    side.delay[static_cast<std::size_t>((delayAt_ - wait + length) % length)];
                // o som seco espera o mesmo bloco que o reverb, para os dois chegarem juntos
                const float dry = side.dry[static_cast<std::size_t>(fill_)];
                side.dry[static_cast<std::size_t>(fill_)] = in;
                io[c][i] = dry * (1 - mix) + side.output[static_cast<std::size_t>(fill_)] * mix * gain;
            }
            delayAt_ = (delayAt_ + 1) % length;
            if (++fill_ == kPart) {
                fill_ = 0;
                newest_ = (newest_ + 1) % parts_;
                for (auto& side : sides_) convolve(side);
            }
        }
    }

private:
    using Complex = std::complex<float>;
    struct Side {
        std::vector<Complex> response, history; // `parts_` blocos de kSize
        std::array<float, kSize> input{};       // o bloco anterior e o atual
        std::array<float, kPart> output{}, dry{};
        std::vector<float> delay; // pré-atraso
    };

    void makeRoom() {
        const int frames = static_cast<int>(rate_ * 1.5f);
        Noise noise;
        for (int c = 0; c < 2; ++c) {
            source_[c].resize(static_cast<std::size_t>(frames));
            float soft = 0;
            for (int i = 0; i < frames; ++i) {
                soft += 0.5f * (noise.next() - soft); // paredes comem um pouco dos agudos
                source_[c][static_cast<std::size_t>(i)] = soft * std::exp(-4.6f * static_cast<float>(i) / frames);
            }
        }
    }

    /** FFT de kSize pontos, no lugar. */
    void transform(Complex* v) const {
        for (int i = 1, j = 0; i < kSize; ++i) {
            int bit = kSize >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(v[i], v[j]);
        }
        for (int len = 2; len <= kSize; len <<= 1) {
            const int half = len / 2, stride = kSize / len;
            for (int i = 0; i < kSize; i += len)
                for (int k = 0; k < half; ++k) {
                    const Complex w = twiddle_[static_cast<std::size_t>(k * stride)];
                    const Complex a = v[i + k], b = v[i + k + half];
                    // produto à mão: o de std::complex é lento por causa de infinitos
                    const Complex t{b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real()};
                    v[i + k] = a + t;
                    v[i + k + half] = a - t;
                }
        }
    }

    void convolve(Side& side) {
        Complex* spectrum = side.history.data() + newest_ * kSize;
        for (int i = 0; i < kSize; ++i) spectrum[i] = {side.input[static_cast<std::size_t>(i)], 0.0f};
        transform(spectrum);
        sum_.fill({});
        for (int p = 0; p < parts_; ++p) { // o som de p blocos atrás passa pelo pedaço p do ambiente
            const Complex* x = side.history.data() + ((newest_ - p + parts_) % parts_) * kSize;
            const Complex* h = side.response.data() + p * kSize;
            for (int k = 0; k <= kPart; ++k)
                sum_[static_cast<std::size_t>(k)] += Complex{x[k].real() * h[k].real() - x[k].imag() * h[k].imag(),
                                                             x[k].real() * h[k].imag() + x[k].imag() * h[k].real()};
        }
        // o espectro de um sinal real é espelhado; a volta usa a mesma FFT com o conjugado
        for (int k = 0; k <= kPart; ++k) sum_[static_cast<std::size_t>(k)] = std::conj(sum_[static_cast<std::size_t>(k)]);
        for (int k = kPart + 1; k < kSize; ++k) sum_[static_cast<std::size_t>(k)] = std::conj(sum_[static_cast<std::size_t>(kSize - k)]);
        transform(sum_.data());
        for (int i = 0; i < kPart; ++i) {
            side.output[static_cast<std::size_t>(i)] = sum_[static_cast<std::size_t>(kPart + i)].real() / kSize;
            side.input[static_cast<std::size_t>(i)] = side.input[static_cast<std::size_t>(kPart + i)];
        }
    }

    std::vector<float> source_[2];
    float rate_, sampleRate_ = 44100;
    Side sides_[2];
    std::array<Complex, kPart> twiddle_{};
    std::array<Complex, kSize> sum_{};
    int parts_ = 1, fill_ = 0, newest_ = 0, delayAt_ = 0;
};
