// Sincronismo por MIDI: o relógio (MIDI Clock, 24 pulsos por tempo) e o timecode (MTC, a posição em
// horas, minutos, segundos e quadros). Só as contas; quem abre portas e relógios é a janela principal.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <vector>

namespace midisync {

/** Gera o relógio a partir da posição da música, em passos (1 passo = 6 pulsos). */
class ClockOut {
public:
    void advance(bool playing, double steps, std::vector<juce::MidiMessage>& out) {
        const double ticks = steps * 6;
        if (playing && !running_) {
            if (steps < 0.5) {
                out.push_back(juce::MidiMessage::midiStart());
                next_ = 0;
            } else {
                out.push_back(juce::MidiMessage::songPositionPointer(static_cast<int>(steps)));
                out.push_back(juce::MidiMessage::midiContinue());
                next_ = static_cast<long>(std::ceil(ticks));
            }
        } else if (!playing && running_) {
            out.push_back(juce::MidiMessage::midiStop());
        }
        running_ = playing;
        if (!playing) return;
        // a música voltou (loop) ou pulou: o relógio recomeça dali, sem despejar pulsos
        if (ticks < static_cast<double>(next_) - 12 || ticks > static_cast<double>(next_) + 48) next_ = static_cast<long>(std::ceil(ticks));
        while (static_cast<double>(next_) <= ticks) {
            out.push_back(juce::MidiMessage::midiClock());
            ++next_;
        }
    }

private:
    bool running_ = false;
    long next_ = 0;
};

/** Um dos tipos do MTC: quantos quadros cada segundo escreve, quantos passam de verdade e o número do tipo na mensagem. */
struct Rate {
    int frames;
    double real;
    int code;
    bool drop; // pula os números 0 e 1 no começo de cada minuto, menos nos múltiplos de dez, para não se afastar do relógio
};
/** Na ordem da lista das configurações. */
constexpr std::array<Rate, 6> kRates{{{24, 24, 0, false}, {25, 25, 1, false}, {30, 30, 2, true}, {30, 30, 3, false}, {30, 30 / 1.001, 2, true}, {30, 30 / 1.001, 3, false}}};
/** O número escrito no quadro `frame`, com os pulos. */
inline long written(const Rate& rate, long frame) {
    if (!rate.drop) return frame;
    const long tens = frame / 17982, rest = frame % 17982; // dez minutos
    return frame + 18 * tens + (rest < 1800 ? 0 : 2 * ((rest - 1800) / 1798 + 1));
}

/** Gera o timecode em quartos de quadro (oito mensagens contam um instante). */
class TimecodeOut {
public:
    Rate rate = kRates[1];
    void advance(bool playing, double seconds, std::vector<juce::MidiMessage>& out) {
        if (!playing) {
            running_ = false;
            return;
        }
        const long quarter = static_cast<long>(seconds * rate.real * 4);
        if (!running_ || quarter < next_ - 8 || quarter > next_ + 16) next_ = (quarter / 8) * 8;
        running_ = true;
        for (; next_ <= quarter; ++next_) {
            const int piece = static_cast<int>(next_ % 8);
            const long frame = written(rate, (next_ - piece) / 4); // o instante que as oito peças descrevem
            const int frames = static_cast<int>(frame % rate.frames);
            const long total = frame / rate.frames;
            const int secs = static_cast<int>(total % 60), minutes = static_cast<int>(total / 60 % 60),
                      hours = static_cast<int>(total / 3600 % 24);
            const std::array<int, 8> value{frames & 15, frames >> 4, secs & 15, secs >> 4, minutes & 15, minutes >> 4, hours & 15,
                                           (hours >> 4) | rate.code << 1};
            out.push_back(juce::MidiMessage::quarterFrame(piece, value[static_cast<size_t>(piece)]));
        }
    }

private:
    bool running_ = false;
    long next_ = 0;
};

/** Descobre o BPM pelos pulsos que chegam. */
class ClockIn {
public:
    void reset() { count_ = 0; }
    /** Devolve o BPM medido no último tempo inteiro, ou 0 enquanto não há um. `seconds` é a hora do pulso. */
    double tick(double seconds) {
        if (count_ > 0 && (seconds - last_ > 0.5 || seconds < last_)) count_ = 0; // o relógio parou e voltou
        last_ = seconds;
        if (count_ == 0) first_ = seconds;
        if (++count_ <= 24) return 0;
        const double beat = seconds - first_;
        first_ = seconds;
        count_ = 1;
        return beat > 0.1 ? 60.0 / beat : 0;
    }

private:
    int count_ = 0;
    double first_ = 0, last_ = 0;
};

/** Junta as oito peças do timecode que chega. */
class TimecodeIn {
public:
    /** Verdadeiro quando um instante ficou completo; `seconds` recebe a posição de agora. */
    bool feed(int piece, int value, double& seconds) {
        if (piece < 0 || piece > 7) return false;
        if (piece == 0) seen_ = 0;
        data_[static_cast<size_t>(piece)] = value & 15;
        seen_ |= 1 << piece;
        if (piece != 7 || seen_ != 255) return false;
        const int frames = data_[0] | (data_[1] & 1) << 4;
        const int secs = data_[2] | (data_[3] & 3) << 4;
        const int minutes = data_[4] | (data_[5] & 3) << 4;
        const int hours = data_[6] | (data_[7] & 1) << 4;
        const double rates[] = {24, 25, 29.97, 30};
        const double rate = rates[(data_[7] >> 1) & 3];
        // as oito peças levam dois quadros para chegar
        seconds = hours * 3600 + minutes * 60 + secs + (frames + 2) / rate;
        return true;
    }

private:
    std::array<int, 8> data_{};
    int seen_ = 0;
};

} // namespace midisync
