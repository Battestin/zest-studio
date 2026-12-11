// Manda o relógio e o timecode para uma porta MIDI, num relógio próprio de 1 ms.
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include "Sync.hpp"
#include "zest/timeline.hpp"

class SyncSender final : private juce::HighResolutionTimer {
public:
    ~SyncSender() override { stopTimer(); }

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
        if (clock || timecode) startTimer(1);
        else stopTimer();
        return true;
    }

    /** Sem identificador: cria a porta "Zest Studio" (Linux) ou usa a primeira que houver (Windows). */
    bool open(const juce::String& identifier) {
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
            steps += since * zest::tempoAt(tempo_, changes_, steps) / 15.0;
        }
        messages_.clear();
        if (sendClock_) clockOut_.advance(playing_, steps, messages_);
        if (sendTimecode_) timecodeOut_.advance(playing_, zest::secondsAt(tempo_, changes_, steps), messages_);
        for (const auto& m : messages_) port_->sendMessageNow(m);
    }

    juce::CriticalSection lock_;
    std::unique_ptr<juce::MidiOutput> port_;
    juce::String name_;
    std::atomic<double> position_{0}, stamp_{0};
    bool playing_ = false, sendClock_ = false, sendTimecode_ = false;
    float tempo_ = 120;
    std::vector<zest::TempoChange> changes_;
    std::vector<juce::MidiMessage> messages_;
    midisync::ClockOut clockOut_;
    midisync::TimecodeOut timecodeOut_;
};
