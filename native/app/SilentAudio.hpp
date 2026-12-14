// Uma placa de som de mentira, que anda no tempo certo e não toca nem escuta nada.
// Serve para testar com a variável ZEST_SILENT_AUDIO=1 sem fazer barulho no computador de ninguém.
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>

namespace silent {

class Device final : public juce::AudioIODevice, private juce::Thread {
public:
    Device() : juce::AudioIODevice("Silent", "Silent"), juce::Thread("silent audio") {}
    ~Device() override { close(); }
    juce::StringArray getOutputChannelNames() override { return {"1", "2"}; }
    juce::StringArray getInputChannelNames() override { return {"1", "2"}; }
    juce::Array<double> getAvailableSampleRates() override { return {48000.0}; }
    juce::Array<int> getAvailableBufferSizes() override { return {512}; }
    int getDefaultBufferSize() override { return 512; }
    juce::String open(const juce::BigInteger& in, const juce::BigInteger& out, double, int) override {
        close();
        inputs_ = in;
        outputs_ = out;
        open_ = true;
        return {};
    }
    void close() override {
        stop();
        open_ = false;
    }
    bool isOpen() override { return open_; }
    void start(juce::AudioIODeviceCallback* callback) override {
        stop();
        if (callback == nullptr) return;
        callback->audioDeviceAboutToStart(this);
        callback_ = callback;
        startThread(juce::Thread::Priority::high);
    }
    void stop() override {
        stopThread(2000);
        if (callback_ != nullptr) callback_->audioDeviceStopped();
        callback_ = nullptr;
    }
    bool isPlaying() override { return callback_ != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return outputs_; }
    juce::BigInteger getActiveInputChannels() const override { return inputs_; }
    int getOutputLatencyInSamples() override { return 512; }
    int getInputLatencyInSamples() override { return 512; }

private:
    void run() override {
        juce::AudioBuffer<float> in(2, 512), out(2, 512);
        in.clear();
        double next = juce::Time::getMillisecondCounterHiRes();
        while (!threadShouldExit()) {
            const int numIn = juce::jmin(2, inputs_.countNumberOfSetBits());
            const int numOut = juce::jmin(2, outputs_.countNumberOfSetBits());
            callback_->audioDeviceIOCallbackWithContext(in.getArrayOfReadPointers(), numIn, out.getArrayOfWritePointers(),
                                                        numOut, 512, {});
            next += 512.0 * 1000.0 / 48000.0;
            const int wait = static_cast<int>(next - juce::Time::getMillisecondCounterHiRes());
            if (wait > 0) juce::Thread::sleep(wait);
        }
    }
    juce::BigInteger inputs_, outputs_;
    juce::AudioIODeviceCallback* callback_ = nullptr;
    bool open_ = false;
};

class Type final : public juce::AudioIODeviceType {
public:
    Type() : juce::AudioIODeviceType("Silent") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool input) const override { return {input ? "Silent input" : "Silent output"}; }
    int getDefaultDeviceIndex(bool) const override { return 0; }
    int getIndexOfDevice(juce::AudioIODevice* device, bool) const override { return device != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    juce::AudioIODevice* createDevice(const juce::String&, const juce::String&) override { return new Device(); }
};

inline bool wanted() { return juce::SystemStats::getEnvironmentVariable("ZEST_SILENT_AUDIO", {}) == "1"; }

} // namespace silent
