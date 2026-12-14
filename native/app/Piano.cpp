// Gravações: Steinway & Sons modelo B, University of Iowa Electronic Music Studios (uso livre).
// Ver assets/piano/LEIAME.md e tools/piano.py.
#include "Piano.hpp"
#include "PianoData.h"
#include "zest/engine.hpp"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <thread>

namespace piano {
namespace {

zest::PianoBank decode() {
    zest::PianoBank bank(static_cast<size_t>(PianoData::namedResourceListSize));
    std::atomic<int> next{0};
    auto work = [&] {
        juce::OggVorbisAudioFormat ogg;
        for (int i = next++; i < PianoData::namedResourceListSize; i = next++) {
            // "mf_060.ogg": força e nota MIDI
            const juce::String file(PianoData::originalFilenames[i]);
            int size = 0;
            const char* bytes = PianoData::getNamedResource(PianoData::namedResourceList[i], size);
            std::unique_ptr<juce::AudioFormatReader> reader(
                ogg.createReaderFor(new juce::MemoryInputStream(bytes, static_cast<size_t>(size), false), true));
            if (reader == nullptr) continue;
            const int frames = static_cast<int>(reader->lengthInSamples);
            juce::AudioBuffer<float> audio(2, frames);
            reader->read(&audio, 0, frames, 0, true, true);
            auto data = std::make_shared<zest::SampleData>();
            data->rate = static_cast<float>(reader->sampleRate);
            data->left.assign(audio.getReadPointer(0), audio.getReadPointer(0) + frames);
            data->right.assign(audio.getReadPointer(1), audio.getReadPointer(1) + frames);
            auto& zone = bank[static_cast<size_t>(i)];
            zone.root = file.fromFirstOccurrenceOf("_", false, false).getIntValue();
            zone.velocity = file.startsWith("mf") ? 0.6f : 0.95f;
            zone.data = std::move(data);
        }
    };
    std::vector<std::thread> helpers;
    for (unsigned t = 1; t < juce::jlimit(1u, 6u, std::thread::hardware_concurrency()); ++t) helpers.emplace_back(work);
    work();
    for (auto& t : helpers) t.join();
    bank.erase(std::remove_if(bank.begin(), bank.end(), [](const auto& z) { return z.data == nullptr; }), bank.end());
    return bank;
}

} // namespace

void install() { zest::setPianoSource(decode); }

} // namespace piano
