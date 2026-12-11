#include "zest/demo.hpp"

namespace zest {

std::array<Channel, 5> demoChannels() {
    const Instrument types[5] = {Instrument::Kick, Instrument::Clap, Instrument::Hat, Instrument::Snare, Instrument::Synth};
    std::array<Channel, 5> channels;
    for (int i = 0; i < 5; ++i) {
        Channel& c = channels[static_cast<std::size_t>(i)];
        c.type = types[i];
        c.insert = i + 1;
        if (c.type == Instrument::Synth) { c.cutoff = 900; c.resonance = 4; c.release = 0.08f; }
    }
    return channels;
}

Sequence demoSequence() {
    Sequence seq;
    for (int s : {0, 4, 8, 12}) seq.notes.push_back({float(s), 1, 0, 60, 0.8f});
    for (int s : {4, 12}) seq.notes.push_back({float(s), 1, 1, 60, 0.8f});
    for (int s : {2, 6, 10, 14}) seq.notes.push_back({float(s), 1, 2, 60, 0.8f});
    const int bass[6][2] = {{0, 36}, {3, 36}, {6, 39}, {8, 41}, {11, 36}, {14, 34}};
    for (const auto& n : bass) seq.notes.push_back({float(n[0]), 2, 4, n[1], 0.8f});
    return seq;
}

void loadDemo(Engine& engine) {
    const auto channels = demoChannels();
    for (int i = 0; i < static_cast<int>(channels.size()); ++i)
        engine.setChannel(i, channels[static_cast<std::size_t>(i)]);
    engine.setSequence(std::make_unique<Sequence>(demoSequence()));
    auto reverb = makeEffect(EffectType::Reverb);
    reverb->setParam(0, kDemoReverbSize);
    reverb->setParam(1, kDemoReverbMix);
    engine.setEffect(kDemoReverbInsert, 0, std::move(reverb));
    engine.setTempo(kDemoTempo);
}

} // namespace zest
