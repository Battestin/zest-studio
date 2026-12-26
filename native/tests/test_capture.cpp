// A entrada da placa: gravações com atraso, cópia dos canais e a guarda contra microfonia.
#include "../app/Capture.hpp"
#include <cstdio>
#include <functional>
#include <random>

void check(bool ok, const char* what);

namespace {
constexpr int kBlock = 256, kRate = 48000;

/** Uma sala: o que sai pelas caixas volta pelo microfone por alguns caminhos. */
struct Room {
    std::vector<float> air = std::vector<float>(8192, 0.0f);
    size_t now = 0;
    float at(int ago) const { return air[(now + air.size() - static_cast<size_t>(ago)) % air.size()]; }
    void push(float x) {
        now = (now + 1) % air.size();
        air[now] = x;
    }
};

struct Heard {
    double howlAt = -1, silent = 0; // segundos
    float last = 0;                 // o pico do último décimo de segundo
};

/** Passa `seconds` pela guarda como o app faz. `sound(n)` é o que chega de fora; `loop`, quanto as caixas voltam. */
Heard listen(double seconds, float loop, bool taking, const std::function<float(int)>& sound) {
    InputFeed feed;
    HowlGuard guard;
    Room room;
    feed.prepare(kBlock);
    guard.prepare(kRate);
    Heard out;
    const int blocks = static_cast<int>(seconds * kRate / kBlock);
    for (int b = 0; b < blocks; ++b) {
        auto* in = feed.channel(0);
        std::array<float, kBlock> came{};
        for (int i = 0; i < kBlock; ++i) came[static_cast<size_t>(i)] = in[i] = sound(b * kBlock + i) + loop * (0.6f * room.at(1440 - i) + 0.4f * room.at(2100 - i) + 0.25f * room.at(3500 - i));
        const float gain = guard.process(feed.at(0), 1, kBlock, taking);
        feed.finish(1, kBlock, gain);
        for (int i = 0; i < kBlock; ++i) room.push(juce::jlimit(-1.0f, 1.0f, in[i] * 3));
        if (gain < 1) out.silent += static_cast<double>(kBlock) / kRate;
        if (out.howlAt < 0 && guard.takeHowl()) out.howlAt = static_cast<double>(b) * kBlock / kRate;
        if (b >= blocks - kRate / 10 / kBlock)
            for (int i = 0; i < kBlock; ++i) out.last = juce::jmax(out.last, std::abs(in[i]));
    }
    return out;
}

void testHowl() {
    std::mt19937 dice(7);
    std::normal_distribution<float> hiss(0, 0.0002f), voice(0, 0.2f);
    const auto noise = [&](int) { return hiss(dice); };
    const auto open = listen(4, 1, false, noise);
    check(open.howlAt > 0 && open.howlAt < 2 && open.last < 0.01f, "microfonia: percebida em menos de dois segundos, e a entrada é cortada");
    const auto taking = listen(4, 1, true, noise);
    check(taking.howlAt > 0 && taking.howlAt < 3 && taking.silent == 0, "microfonia: gravando, avisa sem cortar nada");
    check(listen(4, 0.1f, false, noise).howlAt < 0, "microfonia: com fones, nada acontece");
    const auto tone = [](int n) { return 0.3f * std::sin(static_cast<float>(n % kRate) * 0.0575958653f); }; // 440 Hz
    const auto synth = listen(20, 0, false, tone);
    check(synth.howlAt < 0 && synth.silent < 0.35 && synth.last > 0.29f, "microfonia: um instrumento que segura a nota não é confundido com ela");
    const auto talk = listen(6, 0, false, [&](int n) { return voice(dice) * (0.5f + 0.5f * std::sin(static_cast<float>(n) * 0.0008f)); });
    check(talk.howlAt < 0 && talk.silent == 0, "microfonia: a voz passa sem nenhum corte");
}

void testRecorder() {
    std::vector<float> ramp(kRate);
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = static_cast<float>(i);
    const auto take = [&](int skip) {
        auto recorder = std::make_unique<Recorder>();
        recorder->start(kRate, skip, 10, 2);
        for (int at = 0; at < kRate; at += 480) recorder->push(ramp.data() + at, ramp.data() + at, 480);
        return recorder->finish();
    };
    const auto late = take(1000), early = take(-300);
    check(late != nullptr && late->left.size() == kRate - 1000 && late->left[0] == 1000.0f, "gravação: o atraso da placa sai do começo");
    check(early != nullptr && early->left.size() == kRate + 300 && early->left[299] == 0.0f && early->left[301] == 1.0f, "gravação: um ajuste para trás entra como silêncio");
}

void testFeed() {
    InputFeed feed;
    feed.prepare(64);
    std::fill_n(feed.channel(3), 64, 0.5f);
    feed.finish(4, 64, 1);
    check(feed.takePeak(3) == 0.5f && feed.takePeak(3) == 0.0f && feed.takePeak(0) == 0.0f && feed.takePeak(99) == 0.0f, "entrada: o pico de cada canal é lido uma vez");
    check(feed.at(10)[3][0] == 0.5f, "entrada: um ponteiro por canal");
}
} // namespace

void testCapture() {
    testHowl();
    testRecorder();
    testFeed();
}
