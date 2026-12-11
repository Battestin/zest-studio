// Mais efeitos: dinâmica, equalização, fita, amplificador e utilitários.
// Incluído por effects.cpp, dentro do namespace anônimo.

/** Ligado/desligado e escolhas chegam como número. */
inline int choice(float value) { return static_cast<int>(std::lround(value)); }

/** Compressor à moda antiga: FET (rápido, agressivo) ou óptico (lento, macio). */
class VintageComp final : public Effect {
public:
    VintageComp() : Effect(EffectType::VintageComp) {}
    void prepare(float sr) override { sr_ = sr; level_ = 0; slow_ = 0; }
    void process(float* l, float* r, int frames) override {
        const bool optical = choice(param(0)) == 1;
        const float threshold = param(1), makeup = gainOf(param(2));
        const float attack = follow(optical ? 0.015f : 0.0004f, sr_);
        const float release = follow(optical ? 0.12f : 0.06f, sr_), memory = follow(1.2f, sr_);
        const float ratio = optical ? 3.0f : 10.0f;
        for (int i = 0; i < frames; ++i) {
            const float in = std::max(std::fabs(l[i]), std::fabs(r[i]));
            level_ += (in - level_) * (in > level_ ? attack : release);
            slow_ += (level_ - slow_) * memory;
            // a célula óptica "lembra" do volume alto e demora mais a soltar
            const float seen = optical ? std::max(level_, slow_) : level_;
            const float over = 20 * std::log10(seen + 1e-9f) - threshold;
            const float gain = over > 0 ? gainOf(-over * (1 - 1 / ratio)) : 1.0f;
            float a = l[i] * gain * makeup, b = r[i] * gain * makeup;
            if (!optical) { // o FET também colore
                a = std::tanh(a * 1.2f) / 1.2f;
                b = std::tanh(b * 1.2f) / 1.2f;
            }
            l[i] = a;
            r[i] = b;
        }
    }
private:
    float sr_ = 48000, level_ = 0, slow_ = 0;
};

/** Limiter que olha 5 ms à frente: aumenta o volume sem estalar. O atraso é compensado pelo mixer. */
class Maximizer final : public Effect {
public:
    Maximizer() : Effect(EffectType::Maximizer) {}
    void prepare(float sr) override {
        sr_ = sr;
        ahead_ = static_cast<int>(sr * 0.005f);
        line_.prepare(static_cast<std::size_t>(ahead_) + 4);
        need_.assign(static_cast<std::size_t>(ahead_) + 1, 1.0f);
        at_ = 0;
        lowest_ = 1;
        gain_ = 1;
    }
    int latency() const override { return ahead_; }
    void process(float* l, float* r, int frames) override {
        const float drive = gainOf(param(0)), ceiling = gainOf(param(1));
        const float release = follow(param(2), sr_), attack = follow(0.001f, sr_);
        for (int i = 0; i < frames; ++i) {
            const float a = l[i] * drive, b = r[i] * drive;
            const float peak = std::max(std::fabs(a), std::fabs(b));
            const float needed = peak > ceiling ? ceiling / peak : 1.0f;
            const float leaving = need_[at_];
            need_[at_] = needed;
            if (++at_ == need_.size()) at_ = 0;
            if (needed <= lowest_) lowest_ = needed;
            else if (leaving <= lowest_) { // o menor saiu da janela: procura o próximo
                lowest_ = 1;
                for (const float n : need_) lowest_ = std::min(lowest_, n);
            }
            gain_ += (lowest_ - gain_) * (lowest_ < gain_ ? attack : release);
            float dl, dr;
            line_.read(static_cast<float>(ahead_), dl, dr);
            line_.push(a, b);
            l[i] = std::clamp(dl * gain_, -ceiling, ceiling);
            r[i] = std::clamp(dr * gain_, -ceiling, ceiling);
        }
    }
private:
    float sr_ = 48000, lowest_ = 1, gain_ = 1;
    int ahead_ = 240;
    Line line_;
    std::vector<float> need_;
    std::size_t at_ = 0;
};

/** Abaixa só o chiado dos "s" e "t" da voz. */
class DeEsser final : public Effect {
public:
    DeEsser() : Effect(EffectType::DeEsser) {}
    void prepare(float sr) override {
        sr_ = sr;
        level_ = 0;
        low_[0] = low_[1] = {};
        changed();
    }
    void process(float* l, float* r, int frames) override {
        const float threshold = gainOf(param(1)), most = gainOf(-param(2));
        const float attack = follow(0.001f, sr_), release = follow(0.05f, sr_);
        for (int i = 0; i < frames; ++i) {
            const float lowL = low_[0].process(l[i]), lowR = low_[1].process(r[i]);
            const float highL = l[i] - lowL, highR = r[i] - lowR;
            const float in = std::max(std::fabs(highL), std::fabs(highR));
            level_ += (in - level_) * (in > level_ ? attack : release);
            const float gain = level_ > threshold ? std::max(most, threshold / level_) : 1.0f;
            l[i] = lowL + highL * gain;
            r[i] = lowR + highR * gain;
        }
    }
protected:
    void changed() override {
        for (auto& f : low_) f.set(Biquad::Type::LowPass, sr_, param(0), 0.707f);
    }
private:
    float sr_ = 48000, level_ = 0;
    Biquad low_[2];
};

/** Três compressores, um para os graves, um para os médios e um para os agudos. */
class Multiband final : public Effect {
public:
    Multiband() : Effect(EffectType::Multiband) {}
    void prepare(float sr) override {
        sr_ = sr;
        for (auto& f : low_) { f = {}; f.set(Biquad::Type::LowPass, sr, 200, 0.5f); }
        for (auto& f : high_) { f = {}; f.set(Biquad::Type::HighPass, sr, 2500, 0.5f); }
        for (auto& v : level_) v = 0;
    }
    void process(float* l, float* r, int frames) override {
        const float threshold[3] = {param(0), param(1), param(2)};
        const float slope = 1 - 1 / param(3), makeup = gainOf(param(4));
        const float attack = follow(0.01f, sr_), release = follow(0.15f, sr_);
        for (int i = 0; i < frames; ++i) {
            float band[3][2];
            const float in[2] = {l[i], r[i]};
            for (int c = 0; c < 2; ++c) { // as três somadas dão exatamente o original
                band[0][c] = low_[c].process(in[c]);
                const float rest = in[c] - band[0][c];
                band[2][c] = high_[c].process(rest);
                band[1][c] = rest - band[2][c];
            }
            float out[2] = {0, 0};
            for (int b = 0; b < 3; ++b) {
                const float peak = std::max(std::fabs(band[b][0]), std::fabs(band[b][1]));
                level_[b] += (peak - level_[b]) * (peak > level_[b] ? attack : release);
                const float over = 20 * std::log10(level_[b] + 1e-9f) - threshold[b];
                const float gain = over > 0 ? gainOf(-over * slope) : 1.0f;
                out[0] += band[b][0] * gain;
                out[1] += band[b][1] * gain;
            }
            l[i] = out[0] * makeup;
            r[i] = out[1] * makeup;
        }
    }
private:
    float sr_ = 48000, level_[3] = {};
    Biquad low_[2], high_[2];
};

/** Realça ou amacia o começo de cada batida, e encurta ou alonga a cauda. */
class Transient final : public Effect {
public:
    Transient() : Effect(EffectType::Transient) {}
    void prepare(float sr) override { sr_ = sr; fast_ = slow_ = tail_ = 0; gain_ = 1; }
    void process(float* l, float* r, int frames) override {
        const float punch = param(0), sustain = param(1), out = gainOf(param(2));
        const float quick = follow(0.001f, sr_), lazy = follow(0.03f, sr_), fall = follow(0.1f, sr_), longer = follow(0.4f, sr_),
                    smooth = follow(0.001f, sr_);
        for (int i = 0; i < frames; ++i) {
            const float in = std::max(std::fabs(l[i]), std::fabs(r[i]));
            fast_ += (in - fast_) * (in > fast_ ? quick : fall);
            slow_ += (in - slow_) * (in > slow_ ? lazy : fall);
            tail_ += (in - tail_) * (in > tail_ ? lazy : longer);
            const float attacking = fast_ > 1e-5f ? std::clamp((fast_ - slow_) / fast_, 0.0f, 1.0f) : 0.0f;
            const float decaying = tail_ > 1e-5f ? std::clamp((tail_ - slow_) / tail_, 0.0f, 1.0f) : 0.0f;
            const float wanted = gainOf(punch * 12 * attacking + sustain * 12 * decaying);
            gain_ += (wanted - gain_) * smooth;
            l[i] *= gain_ * out;
            r[i] *= gain_ * out;
        }
    }
private:
    float sr_ = 48000, fast_ = 0, slow_ = 0, tail_ = 0, gain_ = 1;
};

/** Equalizador gráfico de 8 faixas fixas. */
class GraphicEq final : public Effect {
public:
    GraphicEq() : Effect(EffectType::GraphicEq) {}
    void prepare(float sr) override {
        sr_ = sr;
        for (auto& side : band_)
            for (auto& f : side) f = {};
        changed();
    }
    void process(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) {
            float a = l[i], b = r[i];
            for (int k = 0; k < 8; ++k) {
                a = band_[0][k].process(a);
                b = band_[1][k].process(b);
            }
            l[i] = a;
            r[i] = b;
        }
    }
protected:
    void changed() override {
        static const float hz[8] = {60, 150, 350, 700, 1400, 2800, 5600, 11000};
        for (auto& side : band_)
            for (int k = 0; k < 8; ++k) side[k].set(Biquad::Type::Peak, sr_, hz[k], 1.4f, param(k));
    }
private:
    float sr_ = 48000;
    Biquad band_[2][8];
};

/** Uma faixa do equalizador que só abaixa quando ela fica alta demais. */
class DynamicEq final : public Effect {
public:
    DynamicEq() : Effect(EffectType::DynamicEq) {}
    void prepare(float sr) override {
        sr_ = sr;
        level_ = 0;
        count_ = 0;
        listen_[0] = listen_[1] = cut_[0] = cut_[1] = {};
        changed();
    }
    void process(float* l, float* r, int frames) override {
        const float threshold = param(1), range = param(2);
        const float attack = follow(0.005f, sr_), release = follow(0.12f, sr_);
        for (int i = 0; i < frames; ++i) {
            const float heard = std::max(std::fabs(listen_[0].process(l[i])), std::fabs(listen_[1].process(r[i])));
            level_ += (heard - level_) * (heard > level_ ? attack : release);
            if (count_-- <= 0) { // recalcula o filtro a cada 32 amostras
                count_ = 31;
                const float over = 20 * std::log10(level_ + 1e-9f) - threshold;
                const float dip = -std::clamp(over, 0.0f, range);
                for (auto& f : cut_) f.set(Biquad::Type::Peak, sr_, param(0), param(3), dip);
            }
            l[i] = cut_[0].process(l[i]);
            r[i] = cut_[1].process(r[i]);
        }
    }
protected:
    void changed() override {
        for (auto& f : listen_) f.set(Biquad::Type::BandPass, sr_, param(0), param(3));
        count_ = 0;
    }
private:
    float sr_ = 48000, level_ = 0;
    int count_ = 0;
    Biquad listen_[2], cut_[2];
};

/** Eco de fita: o tempo balança, cada repetição fica mais escura e um pouco saturada. */
class TapeDelay final : public Effect {
public:
    TapeDelay() : Effect(EffectType::TapeDelay) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 10) + 4);
        glide_ = follow(0.2f, sr);
        mix_.prepare(sr, param(4));
        wow_ = {};
        flutter_ = {};
        darkL_ = darkR_ = 0;
        started_ = false;
    }
    void setTempo(float bpm) override { bpm_ = bpm; }
    void process(float* l, float* r, int frames) override {
        const float wanted = std::min(9.0f, std::round(param(0)) * 60.0f / bpm_ / 4) * sr_;
        if (!started_) { time_ = wanted; started_ = true; }
        const float feedback = param(1), wobble = param(2), tone = std::min(1.0f, 2 * kPi * param(3) / sr_);
        mix_.mix.target = param(4);
        for (int i = 0; i < frames; ++i) {
            time_ += (wanted - time_) * glide_;
            const float drift = (wow_.next(0.6f, sr_) * 0.0016f + flutter_.next(7.3f, sr_) * 0.00015f) * wobble * sr_;
            float dl, dr;
            line_.read(time_ + drift, dl, dr);
            darkL_ += (dl - darkL_) * tone;
            darkR_ += (dr - darkR_) * tone;
            line_.push(std::tanh(l[i] + darkL_ * feedback), std::tanh(r[i] + darkR_ * feedback));
            const float m = mix_.mix.next();
            l[i] = mix_.apply(l[i], darkL_, m);
            r[i] = mix_.apply(r[i], darkR_, m);
        }
    }
private:
    float sr_ = 48000, bpm_ = 128, time_ = 1, glide_ = 0.001f, darkL_ = 0, darkR_ = 0;
    bool started_ = false;
    DryWet mix_;
    Line line_;
    Lfo wow_, flutter_;
};

/** A altura do som oscila. */
class Vibrato final : public Effect {
public:
    Vibrato() : Effect(EffectType::Vibrato) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 0.05f) + 4);
        lfo_ = {};
        depth_.prepare(sr);
        depth_.snap(param(1));
    }
    void process(float* l, float* r, int frames) override {
        depth_.target = param(1);
        for (int i = 0; i < frames; ++i) {
            const float swing = depth_.next() * 0.004f * sr_;
            const float delay = 0.006f * sr_ + lfo_.next(param(0), sr_) * swing;
            line_.push(l[i], r[i]);
            line_.read(delay, l[i], r[i]);
        }
    }
private:
    float sr_ = 48000;
    Line line_;
    Lfo lfo_;
    Smoothed depth_;
};

/** Amplificador de guitarra: pré saturado, tom e caixa. */
class Amp final : public Effect {
public:
    Amp() : Effect(EffectType::Amp) {}
    void prepare(float sr) override {
        sr_ = sr;
        for (auto& side : tone_)
            for (auto& f : side) f = {};
        changed();
    }
    void process(float* l, float* r, int frames) override {
        const float drive = gainOf(param(0)), level = gainOf(param(3));
        const float norm = 1.0f / std::tanh(std::min(drive, 4.0f));
        for (int i = 0; i < frames; ++i) {
            float* side[2] = {&l[i], &r[i]};
            for (int c = 0; c < 2; ++c) {
                float x = tone_[c][0].process(*side[c]); // tira o grave que embola
                x = std::tanh(x * drive + 0.15f) - 0.1489f; // assimétrico, como válvula
                x = tone_[c][1].process(tone_[c][2].process(x));
                *side[c] = tone_[c][3].process(x) * norm * level * 0.6f;
            }
        }
    }
protected:
    void changed() override {
        for (auto& side : tone_) {
            side[0].set(Biquad::Type::HighPass, sr_, 90, 0.707f);
            side[1].set(Biquad::Type::LowShelf, sr_, 200, 0.707f, param(1));
            side[2].set(Biquad::Type::HighShelf, sr_, 2500, 0.707f, param(2));
            side[3].set(Biquad::Type::LowPass, sr_, 4800, 0.9f); // o alto-falante não passa disso
        }
    }
private:
    float sr_ = 48000;
    Biquad tone_[2][4];
};

/** Inverte a polaridade de cada lado e atrasa um em relação ao outro, para alinhar dois microfones. */
class Phase final : public Effect {
public:
    Phase() : Effect(EffectType::Phase) {}
    void prepare(float sr) override {
        sr_ = sr;
        line_.prepare(static_cast<std::size_t>(sr * 0.025f) + 4);
    }
    void process(float* l, float* r, int frames) override {
        const float signL = choice(param(0)) ? -1.0f : 1.0f, signR = choice(param(1)) ? -1.0f : 1.0f;
        const float shift = param(2) * sr_; // positivo atrasa a direita
        for (int i = 0; i < frames; ++i) {
            line_.push(l[i], r[i]);
            float dl, dr, unused;
            if (shift > 0.5f) line_.read(shift + 1, unused, dr), dl = l[i];
            else if (shift < -0.5f) line_.read(-shift + 1, dl, unused), dr = r[i];
            else dl = l[i], dr = r[i];
            l[i] = dl * signL;
            r[i] = dr * signR;
        }
    }
private:
    float sr_ = 48000;
    Line line_;
};

/** Gera um sinal conhecido por cima do som, para testar caixas e plugins. */
class TestTone final : public Effect {
public:
    TestTone() : Effect(EffectType::TestTone) {}
    void prepare(float sr) override { sr_ = sr; phase_ = 0; sweep_ = 0; noise_ = {}; pink_[0] = pink_[1] = pink_[2] = 0; }
    void process(float* l, float* r, int frames) override {
        const int kind = choice(param(0));
        const float level = gainOf(param(2));
        for (int i = 0; i < frames; ++i) {
            float x = 0;
            if (kind == 0 || kind == 3) {
                float hz = param(1);
                if (kind == 3) { // varredura de 20 Hz a 20 kHz em 10 segundos
                    hz = 20 * std::pow(1000.0f, sweep_);
                    sweep_ += 0.1f / sr_;
                    if (sweep_ >= 1) sweep_ -= 1;
                }
                x = std::sin(2 * kPi * phase_);
                phase_ += hz / sr_;
                phase_ -= std::floor(phase_);
            } else {
                const float white = noise_.next();
                if (kind == 1) x = white;
                else { // ruído rosa (filtro de Paul Kellet, versão econômica)
                    pink_[0] = 0.99765f * pink_[0] + white * 0.0990460f;
                    pink_[1] = 0.96300f * pink_[1] + white * 0.2965164f;
                    pink_[2] = 0.57000f * pink_[2] + white * 1.0526913f;
                    x = (pink_[0] + pink_[1] + pink_[2] + white * 0.1848f) * 0.2f;
                }
            }
            l[i] += x * level;
            r[i] += x * level;
        }
    }
private:
    float sr_ = 48000, phase_ = 0, sweep_ = 0, pink_[3] = {};
    Noise noise_;
};

/**
 * Afina a voz: descobre a nota que está soando e puxa para a mais próxima da escala. A altura é
 * medida por autocorrelação num sinal reduzido e mudada com dois leitores numa linha de atraso.
 */
class Tuner final : public Effect {
public:
    Tuner() : Effect(EffectType::Tuner) {}
    void prepare(float sr) override {
        sr_ = sr;
        skip_ = std::max(1, static_cast<int>(sr / 12000));
        heard_.assign(1024, 0.0f);
        line_.prepare(static_cast<std::size_t>(sr * 0.1f) + 4);
        write_ = counter_ = fresh_ = 0;
        ratio_ = wanted_ = 1;
        phase_ = 0;
        sum_ = 0;
    }
    void process(float* l, float* r, int frames) override {
        const float glide = follow(0.002f + param(2) * 0.15f, sr_);
        const float window = 0.03f * sr_;
        for (int i = 0; i < frames; ++i) {
            sum_ += (l[i] + r[i]) * 0.5f;
            if (++counter_ == skip_) {
                heard_[static_cast<std::size_t>(write_)] = sum_ / static_cast<float>(skip_);
                write_ = (write_ + 1) % 1024;
                counter_ = 0;
                sum_ = 0;
                if (++fresh_ >= 256) {
                    fresh_ = 0;
                    measure();
                }
            }
            ratio_ += (wanted_ - ratio_) * glide;
            line_.push(l[i], r[i]);
            phase_ += (1 - ratio_) / window;
            phase_ -= std::floor(phase_);
            float outL = 0, outR = 0;
            for (int voice = 0; voice < 2; ++voice) {
                float p = phase_ + voice * 0.5f;
                p -= std::floor(p);
                const float weight = std::sin(kPi * p);
                float a, b;
                line_.read(p * window + 2, a, b);
                outL += a * weight * weight;
                outR += b * weight * weight;
            }
            l[i] = outL;
            r[i] = outR;
        }
    }
private:
    void measure() {
        const float rate = sr_ / static_cast<float>(skip_);
        const int shortest = static_cast<int>(rate / 900), longest = static_cast<int>(rate / 70);
        constexpr int kWindow = 512;
        const auto at = [&](int back) { return heard_[static_cast<std::size_t>((write_ - 1 - back + 2048) % 1024)]; };
        float energy = 0;
        for (int i = 0; i < kWindow; ++i) energy += at(i) * at(i);
        if (energy < 0.05f) { // silêncio: não mexe
            wanted_ = 1;
            return;
        }
        float best = 0;
        std::array<float, 200> found{};
        for (int lag = shortest; lag <= longest && lag < 200; ++lag) {
            float both = 0, other = 0;
            for (int i = 0; i < kWindow; ++i) {
                both += at(i) * at(i + lag);
                other += at(i + lag) * at(i + lag);
            }
            found[static_cast<std::size_t>(lag)] = both / std::sqrt(energy * other + 1e-9f);
            best = std::max(best, found[static_cast<std::size_t>(lag)]);
        }
        if (best < 0.7f) { // ruído ou consoante
            wanted_ = 1;
            return;
        }
        int lag = shortest + 1; // o primeiro pico forte: os seguintes são oitavas abaixo
        while (lag < longest && lag < 198
               && !(found[static_cast<std::size_t>(lag)] > best * 0.9f
                    && found[static_cast<std::size_t>(lag)] >= found[static_cast<std::size_t>(lag - 1)]
                    && found[static_cast<std::size_t>(lag)] >= found[static_cast<std::size_t>(lag + 1)]))
            ++lag;
        const float a = found[static_cast<std::size_t>(lag - 1)], b = found[static_cast<std::size_t>(lag)],
                    c = found[static_cast<std::size_t>(lag + 1)];
        const float bend = std::fabs(a - 2 * b + c) > 1e-6f ? 0.5f * (a - c) / (a - 2 * b + c) : 0.0f;
        const float hz = rate / (static_cast<float>(lag) + std::clamp(bend, -0.5f, 0.5f));
        const float note = 69 + 12 * std::log2(hz / 440);
        static const bool major[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};
        static const bool minor[12] = {1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0};
        const int root = choice(param(0)), mode = choice(param(1));
        float target = std::round(note), distance = 100;
        for (int k = static_cast<int>(note) - 2; k <= static_cast<int>(note) + 3; ++k) {
            const int degree = ((k - root) % 12 + 12) % 12;
            const bool allowed = mode == 0 || (mode == 1 ? major[degree] : minor[degree]);
            if (allowed && std::fabs(k - note) < distance) {
                distance = std::fabs(k - note);
                target = static_cast<float>(k);
            }
        }
        wanted_ = std::clamp(std::pow(2.0f, (target - note) / 12), 0.8f, 1.25f);
    }
    float sr_ = 48000, sum_ = 0, ratio_ = 1, wanted_ = 1, phase_ = 0;
    int skip_ = 4, write_ = 0, counter_ = 0, fresh_ = 0;
    std::vector<float> heard_;
    Line line_;
};
