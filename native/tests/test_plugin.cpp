// Um VST3 mínimo, só para os testes: multiplica o som por um ganho (0,5 de fábrica).
#include <juce_audio_processors/juce_audio_processors.h>

class TestGain final : public juce::AudioProcessor {
public:
    TestGain()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo()).withOutput("Out", juce::AudioChannelSet::stereo())) {
        addParameter(gain_ = new juce::AudioParameterFloat(juce::ParameterID{"gain", 1}, "Ganho", 0.0f, 1.0f, 0.5f));
    }
    const juce::String getName() const override { return "Zest Test Gain"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override { audio.applyGain(gain_->get()); }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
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
        stream.writeFloat(gain_->get());
    }
    void setStateInformation(const void* data, int size) override {
        juce::MemoryInputStream stream(data, static_cast<size_t>(size), false);
        if (size >= 4) *gain_ = stream.readFloat();
    }

private:
    juce::AudioParameterFloat* gain_;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestGain(); }
