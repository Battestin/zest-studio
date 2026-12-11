// Um instrumento VST3 mínimo, só para os testes: um tom de 440 Hz enquanto houver tecla presa.
#include <juce_audio_processors/juce_audio_processors.h>

class TestTone final : public juce::AudioProcessor {
public:
    TestTone() : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo())) {
        addParameter(level_ = new juce::AudioParameterFloat(juce::ParameterID{"level", 1}, "Volume", 0.0f, 1.0f, 0.5f));
    }
    const juce::String getName() const override { return "Zest Test Tone"; }
    void prepareToPlay(double rate, int) override { rate_ = rate; held_ = 0; phase_ = 0; }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        auto event = midi.begin();
        for (int i = 0; i < audio.getNumSamples(); ++i) {
            for (; event != midi.end() && (*event).samplePosition <= i; ++event) {
                const auto message = (*event).getMessage();
                if (message.isNoteOn()) ++held_;
                else if (message.isNoteOff() && held_ > 0) --held_;
            }
            const float v = held_ > 0 ? level_->get() * std::sin(static_cast<float>(phase_)) : 0.0f;
            phase_ += juce::MathConstants<double>::twoPi * 440.0 / rate_;
            for (int c = 0; c < audio.getNumChannels(); ++c) audio.setSample(c, i, v);
        }
    }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& out) override {
        juce::MemoryOutputStream stream(out, false);
        stream.writeFloat(level_->get());
    }
    void setStateInformation(const void* data, int size) override {
        juce::MemoryInputStream stream(data, static_cast<size_t>(size), false);
        if (size >= 4) *level_ = stream.readFloat();
    }

private:
    juce::AudioParameterFloat* level_;
    double rate_ = 48000, phase_ = 0;
    int held_ = 0;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestTone(); }
