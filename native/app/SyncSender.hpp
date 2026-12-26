// Manda o relógio e o timecode para uma porta MIDI, num relógio próprio de 1 ms.
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include "Sync.hpp"
#include "zest/engine.hpp"
#include "zest/timeline.hpp"

class SyncSender final : private juce::HighResolutionTimer {
public:
    ~SyncSender() override { stopTimer(); }

    /** Thread de áudio: uma mensagem de um canal de saída MIDI. Sai no próximo milissegundo. */
    void send(int status, int data1, int data2) {
        if (silenced_.load(std::memory_order_relaxed)) return;
        const auto scope = fifo_.write(1);
        if (scope.blockSize1 > 0) queue_[static_cast<size_t>(scope.startIndex1)] = {status, data1, data2};
    }
    /** Abre a porta e liga o relógio, para as notas dos canais de saída MIDI. */
    bool startNotes() {
        if (port() == nullptr && !open({})) return false;
        notes_ = true;
        startTimer(1);
        return true;
    }
    /** OPÇÕES › Ligar a saída MIDI. */
    void setNotes(bool on) { silenced_ = !on; }
    /** Para os testes: tira da fila o que ainda não saiu. */
    std::vector<juce::MidiMessage> takeQueued() {
        std::vector<juce::MidiMessage> out;
        const auto scope = fifo_.read(fifo_.getNumReady());
        scope.forEach([&](int i) {
            const auto& m = queue_[static_cast<size_t>(i)];
            out.emplace_back(m[0], m[1], m[2]);
        });
        return out;
    }

    /** Thread de áudio: onde a música está agora, em passos. */
    void heard(double steps) {
        position_.store(steps, std::memory_order_relaxed);
        stamp_.store(juce::Time::getMillisecondCounterHiRes(), std::memory_order_release);
    }
    /** Thread da tela: o que está acontecendo, para as contas entre um bloco de áudio e outro. */
    void state(bool playing, float tempo, const std::vector<zest::TempoChange>& changes, bool songMode) {
        const juce::ScopedLock lock(lock_);
        playing_ = playing;
        tempo_ = tempo;
        changes_ = songMode ? changes : std::vector<zest::TempoChange>{};
    }

    bool clock() const { return sendClock_; }
    bool timecode() const { return sendTimecode_; }
    juce::String portName() const { return name_; }

    /** Liga ou desliga cada tipo. Abre a porta na primeira vez; falso se não deu. */
    bool enable(bool clock, bool timecode) {
        if ((clock || timecode) && port() == nullptr && !open({})) return false;
        {
            const juce::ScopedLock lock(lock_);
            sendClock_ = clock;
            sendTimecode_ = timecode;
        }
        if (clock || timecode || notes_) startTimer(1);
        else stopTimer();
        return true;
    }

    /** O sincronismo sai estes milissegundos adiantado (mais) ou atrasado (menos). */
    void setOffset(int milliseconds) { offset_ = milliseconds; }
    /** 0 = relógio; depois, os tipos de timecode de midisync::kRates. */
    void setRate(int type) {
        if (type < 1 || type > static_cast<int>(midisync::kRates.size())) return;
        const juce::ScopedLock lock(lock_);
        timecodeOut_.rate = midisync::kRates[static_cast<size_t>(type - 1)];
    }
    /** A porta que a pessoa escolheu da última vez; vale quando alguma for preciso. */
    void prefer(const juce::String& name) { preferred_ = name; }
    /** Fim de todas as notas, nos 16 canais. */
    void quiet() {
        const juce::ScopedLock lock(lock_);
        if (port_ != nullptr && notes_)
            for (int c = 1; c <= 16; ++c) port_->sendMessageNow(juce::MidiMessage::allNotesOff(c));
    }

    /** Sem identificador: a porta preferida, a "Zest Studio" (Linux) ou a primeira que houver (Windows). */
    bool open(const juce::String& chosen) {
        auto identifier = chosen;
        if (chosen.isEmpty() && preferred_.isNotEmpty())
            for (const auto& device : juce::MidiOutput::getAvailableDevices())
                if (device.name == preferred_) identifier = device.identifier;
        std::unique_ptr<juce::MidiOutput> next;
        juce::String name;
        if (identifier.isEmpty()) {
#if !JUCE_WINDOWS
            next = juce::MidiOutput::createNewDevice("Zest Studio");
            name = "Zest Studio";
#endif
            if (next == nullptr) {
                const auto devices = juce::MidiOutput::getAvailableDevices();
                if (!devices.isEmpty()) {
                    next = juce::MidiOutput::openDevice(devices.getFirst().identifier);
                    name = devices.getFirst().name;
                }
            }
        } else {
            next = juce::MidiOutput::openDevice(identifier);
            if (next != nullptr) name = next->getName();
        }
        if (next == nullptr) return false;
        const juce::ScopedLock lock(lock_);
        port_ = std::move(next);
        name_ = name;
        return true;
    }

private:
    juce::MidiOutput* port() {
        const juce::ScopedLock lock(lock_);
        return port_.get();
    }
    void hiResTimerCallback() override {
        const juce::ScopedLock lock(lock_);
        if (port_ == nullptr) return;
        const double stamp = stamp_.load(std::memory_order_acquire);
        double steps = position_.load(std::memory_order_relaxed);
        if (playing_) { // avança o que passou desde o último bloco, sem passar muito dele
            const double since = juce::jlimit(0.0, 100.0, juce::Time::getMillisecondCounterHiRes() - stamp) * 0.001;
            steps += (since + offset_ * 0.001) * zest::tempoAt(tempo_, changes_, steps) / 15.0;
            steps = juce::jmax(0.0, steps);
        }
        messages_ = takeQueued();
        if (sendClock_) clockOut_.advance(playing_, steps, messages_);
        if (sendTimecode_) timecodeOut_.advance(playing_, zest::secondsAt(tempo_, changes_, steps), messages_);
        for (const auto& m : messages_) port_->sendMessageNow(m);
    }

    juce::AbstractFifo fifo_{512};
    std::array<std::array<int, 3>, 512> queue_{};
    std::atomic<bool> notes_{false}, silenced_{false};
    juce::CriticalSection lock_;
    std::unique_ptr<juce::MidiOutput> port_;
    juce::String name_, preferred_;
    std::atomic<int> offset_{0};
    std::atomic<double> position_{0}, stamp_{0};
    bool playing_ = false, sendClock_ = false, sendTimecode_ = false;
    float tempo_ = 120;
    std::vector<zest::TempoChange> changes_;
    std::vector<juce::MidiMessage> messages_;
    midisync::ClockOut clockOut_;
    midisync::TimecodeOut timecodeOut_;
};

/** O "instrumento" de um canal de saída MIDI: não faz som, manda as notas para o aparelho de fora. */
class MidiOutInstrument final : public zest::Generator {
public:
    MidiOutInstrument(SyncSender& sender, int midiChannel) : sender_(sender), channel_(juce::jlimit(1, 16, midiChannel) - 1) {}
    void prepare(float) override {}
    void noteOn(int key, float velocity, int, int port) override {
        sender_.send(0x90 | lane(port), key & 127, juce::jlimit(1, 127, juce::roundToInt(velocity * 127)));
    }
    void noteOff(int key, int, int port) override { sender_.send(0x80 | lane(port), key & 127, 0); }
    void midi(int status, int data1, int data2) override {
        if (status >= 0x80 && status < 0xf0) sender_.send((status & 0xf0) | channel_, data1, data2);
    }
    void render(float* left, float* right, int frames) override {
        std::fill_n(left, frames, 0.0f);
        std::fill_n(right, frames, 0.0f);
    }

private:
    int lane(int port) const { return port > 0 ? juce::jmin(16, port) - 1 : channel_; }
    SyncSender& sender_;
    int channel_;
};
