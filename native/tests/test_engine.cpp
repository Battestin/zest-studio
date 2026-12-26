#include <functional>
#include "zest/demo.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <utility>

// Conta alocações feitas enquanto `counting` está ligado.
static std::atomic<bool> counting{false};
static std::atomic<int> allocations{0};
void* operator new(std::size_t size) {
    if (counting) ++allocations;
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
static void release(void* p) noexcept { if (counting && p) ++allocations; std::free(p); }
void operator delete(void* p) noexcept { release(p); }
void operator delete(void* p, std::size_t) noexcept { release(p); }

using namespace zest;
static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
    if (!ok) ++failures;
}

constexpr int kRate = 48000;

static std::vector<float> render(Engine& e, int frames, int block) {
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(frames) * 2);
    std::vector<float> l(block), r(block);
    for (int done = 0; done < frames; done += block) {
        const int n = std::min(block, frames - done);
        e.process(l.data(), r.data(), n);
        for (int i = 0; i < n; ++i) { out.push_back(l[i]); out.push_back(r[i]); }
    }
    return out;
}
static float peakOf(const std::vector<float>& v) {
    float p = 0;
    for (float x : v) p = std::max(p, std::fabs(x));
    return p;
}
static bool allFinite(const std::vector<float>& v) {
    for (float x : v) if (!std::isfinite(x)) return false;
    return true;
}

/** Efeito de teste que atrasa o som e avisa o quanto, como um plugin com lookahead. */
class Late final : public Effect {
public:
    explicit Late(int samples) : Effect(EffectType::Limiter), samples_(samples) {}
    void prepare(float) override {
        left_.assign(static_cast<std::size_t>(samples_), 0.0f);
        right_ = left_;
        at_ = 0;
    }
    void process(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) {
            std::swap(l[i], left_[at_]);
            std::swap(r[i], right_[at_]);
            at_ = (at_ + 1) % left_.size();
        }
    }
    int latency() const override { return samples_; }

private:
    int samples_;
    std::vector<float> left_, right_;
    std::size_t at_ = 0;
};

static Channel onInsert(Instrument type, int insert) {
    Channel c;
    c.type = type;
    c.insert = insert;
    return c;
}

/** Maior diferença entre `late` e `reference` atrasado em `samples` (áudio estéreo intercalado). */
static float shiftError(const std::vector<float>& late, const std::vector<float>& reference, int samples) {
    float worst = 0;
    for (std::size_t i = 0; i < late.size(); ++i) {
        const auto shift = static_cast<std::size_t>(samples) * 2;
        const float expected = i >= shift ? reference[i - shift] : 0.0f;
        worst = std::max(worst, std::fabs(late[i] - expected));
    }
    return worst;
}

static void testPiano() {
    // banco de mentira: fraco é um seno baixo, forte um seno mais alto na mesma nota
    setPianoSource([] {
        PianoBank bank;
        for (const float velocity : {0.3f, 0.95f}) {
            auto data = std::make_shared<SampleData>();
            data->rate = kRate;
            for (int i = 0; i < static_cast<int>(kRate) * 2; ++i)
                data->left.push_back(0.8f * std::sin(6.2831853f * 220.0f * static_cast<float>(i) / kRate));
            data->right = data->left;
            bank.push_back({60, velocity, data});
        }
        return bank;
    });
    Engine engine(kRate);
    Channel piano;
    piano.type = Instrument::Grand;
    piano.release = 0.1f;
    engine.setChannel(0, piano);
    std::vector<float> l(4800), r(4800);
    auto loudness = [&] {
        float sum = 0;
        for (const float s : l) sum += s * s;
        return std::sqrt(sum / static_cast<float>(l.size()));
    };
    engine.noteOn(0, 60, 0.9f);
    engine.process(l.data(), r.data(), 4800);
    const float strong = loudness();
    engine.process(l.data(), r.data(), 4800);
    check(strong > 0.02f && loudness() > 0.02f, "piano: a nota presa continua soando");
    engine.noteOff(60);
    for (int i = 0; i < 4; ++i) engine.process(l.data(), r.data(), 4800);
    check(loudness() < 0.001f, "piano: soltar a tecla abafa");
    engine.noteOn(0, 60, 0.3f);
    engine.process(l.data(), r.data(), 4800);
    check(loudness() > 0.002f && loudness() < strong * 0.5f, "piano: tecla fraca soa mais baixo");
}

static void testLiveInput() {
    // o microfone passa pelo insert escolhido: sai no som, e calar o insert o cala
    Engine engine(kRate);
    std::vector<float> one(2048, 0.2f), two(2048, 0.1f), l(2048), r(2048);
    const float* in[2] = {one.data(), two.data()};
    const auto play = [&](bool heard) {
        if (heard) engine.hear(in, 2);
        engine.process(l.data(), r.data(), 2048);
    };
    engine.setInput(3, 0, 1, true);
    play(true);
    check(std::fabs(l[2000] - 0.2f) < 0.001f && std::fabs(r[2000] - 0.1f) < 0.001f, "entrada ao vivo: sai pelo insert, cada canal de um lado");
    engine.setInput(4, 1, 1, true);
    play(true);
    check(std::fabs(l[2000] - 0.3f) < 0.001f && std::fabs(r[2000] - 0.2f) < 0.001f, "entrada ao vivo: dois inserts ouvem ao mesmo tempo, um deles em mono");
    engine.setMute(3, true);
    engine.setInput(4, 1, 1, false);
    play(true);
    play(true);
    check(peakOf(l) < 0.001f, "entrada ao vivo: mudo ou sem ouvir, nada sai");
    engine.setMute(3, false);
    play(false);
    check(std::fabs(l[2000]) < 0.001f, "entrada ao vivo: vale só para o bloco em que foi dada");
}

static void testRouting() {
    // um bumbo no insert 1; devolve o pico do insert `watch` e o da saída
    auto kick = [](const Routing& routing, int watch, float& output, auto setup) {
        Engine e(kRate);
        e.setChannel(0, onInsert(Instrument::Kick, 1));
        e.setRouting(routing);
        setup(e);
        render(e, kRate / 10, 256); // os faders terminam de deslizar
        e.takePeak(watch);
        e.trigger(0, 60, 0.8f, 0.2f);
        output = peakOf(render(e, kRate / 2, 256));
        return e.takePeak(watch);
    };
    auto nothing = [](Engine&) {};
    float out = 0, silent = 0;
    Routing bus;
    bus.route(1, {{5}});
    const float atBus = kick(bus, 5, out, nothing);
    kick(bus, 5, silent, [](Engine& e) { e.setInsert(5, 0, 0); });
    check(atBus > 0.1f && out > 0.1f && silent < 1e-3f, "bus: o insert 1 passa pelo 5, e o fader do bus manda no volume");

    Routing send;
    send.route(1, {{0}, {7, 1}});
    auto faderDown = [](Engine& e) { e.setInsert(1, 0, 0); };
    const float post = kick(send, 7, out, nothing);
    const float postDown = kick(send, 7, out, faderDown);
    const float half = kick(send, 7, out, [](Engine& e) { e.setRouteLevel(1, 7, 0.5f); });
    check(std::fabs(half / post - 0.5f) < 0.02f, "send: o volume da ligação muda sem trocar as ligações");
    send.route(1, {{0}, {7, 1, true}});
    const float preDown = kick(send, 7, out, faderDown);
    const float preMuted = kick(send, 7, out, [&](Engine& e) { faderDown(e); e.setMute(1, true); });
    send.route(1, {{0}, {7, 0, true}});
    const float zero = kick(send, 7, out, nothing);
    check(post > 0.1f && postDown < 1e-3f, "send depois do fader acompanha o fader");
    check(preDown > 0.1f, "send antes do fader ignora o fader");
    check(preMuted < 1e-3f && zero < 1e-3f, "mute cala também o send antes do fader; send em zero não manda nada");

    {
        Engine e(kRate);
        Routing r;
        r.route(1, {{2}}).route(2, {{1}});
        const bool outputs = e.setRouting(r);
        Routing viaSend;
        viaSend.route(1, {{2}}).route(2, {{0}, {1, 0}});
        Routing viaKey;
        viaKey.route(1, {{2}});
        viaKey.keys.push_back({1, 0, 2});
        Routing self, master;
        self.route(3, {{3}});
        master.route(0, {{1}});
        check(!outputs && !e.setRouting(viaSend) && !e.setRouting(viaKey) && !e.setRouting(self) && !e.setRouting(master),
              "ciclos e ligações inválidas são recusados");
        check(wouldLoop(bus, 5, 1) && !wouldLoop(bus, 5, 2) && wouldLoop(bus, 1, 1) && wouldLoop(bus, 0, 1),
              "o mixer sabe quais ligações fechariam um ciclo");
    }

    // cadeia de buses, na ordem contrária à dos números: se a ordem estiver errada, o som atrasa
    auto chain = [](bool chained, int block) {
        Engine e(kRate);
        e.setChannel(0, onInsert(Instrument::Kick, 9));
        if (chained) {
            Routing r;
            r.route(9, {{6}}).route(6, {{3}}).route(3, {{1}});
            e.setRouting(r);
        }
        e.trigger(0, 60, 0.8f, 0.2f);
        return render(e, 9600, block);
    };
    check(shiftError(chain(true, 256), chain(false, 256), 0) < 1e-5f, "três buses em cadeia não atrasam nem mudam o som");

    // sidechain: o baixo abaixa quando o bumbo toca
    auto bass = [](bool ducked) {
        Engine e(kRate);
        Channel synth = onInsert(Instrument::Synth, 2);
        e.setChannel(0, onInsert(Instrument::Kick, 1));
        e.setChannel(1, synth);
        auto comp = makeEffect(EffectType::Compressor);
        comp->setParam(0, -45);
        comp->setParam(1, 20);
        e.setEffect(2, 0, std::move(comp));
        Routing r;
        if (ducked) r.keys.push_back({2, 0, 1});
        e.setRouting(r);
        // um compressor sem sidechain reagiria ao próprio baixo; aqui só importa o bumbo
        if (!ducked) e.setEffectBypass(2, 0, true);
        e.trigger(1, 40, 0.8f, 1.0f);
        render(e, kRate / 4, 256);
        e.takePeak(2);
        render(e, kRate / 8, 256);
        const float before = e.takePeak(2);
        e.trigger(0, 60, 1.0f, 0.2f);
        render(e, kRate / 20, 256);
        e.takePeak(2);
        render(e, kRate / 20, 256);
        return std::pair<float, float>(before, e.takePeak(2));
    };
    const auto ducked = bass(true), plain = bass(false);
    char text[120];
    std::snprintf(text, sizeof text, "sidechain: com o bumbo o baixo cai de %.2f para %.2f", ducked.first, ducked.second);
    check(ducked.second < ducked.first * 0.4f && plain.second > plain.first * 0.7f, text);

    // tudo ligado ao mesmo tempo soa igual com qualquer tamanho de buffer
    auto everything = [](int block) {
        Engine e(kRate);
        loadDemo(e);
        e.setEffect(5, 0, makeEffect(EffectType::Compressor));
        e.setEffect(8, 0, makeEffect(EffectType::Delay));
        Routing r;
        r.route(2, {{8}}).route(3, {{8}}).route(8, {{5}});
        r.route(4, {{0}, {8, 0.7f, true}, {9, 0.3f}, {10, 0.2f}, {11}, {12, 0.5f}});
        r.keys.push_back({5, 0, 1});
        e.setRouting(r);
        e.play();
        return render(e, kRate * 2, block);
    };
    const auto a = everything(256);
    check(allFinite(a) && peakOf(a) > 0.1f && shiftError(a, everything(97), 0) < 1e-3f,
          "buses, sends e sidechain: igual com qualquer tamanho de buffer");

    // compensação de atraso: dois caminhos, um deles com um plugin que atrasa
    auto two = [](int latency, bool bypassed, bool throughBus) {
        Engine e(kRate);
        e.setChannel(0, onInsert(Instrument::Kick, 1));
        e.setChannel(1, onInsert(Instrument::Snare, 2));
        e.setChannel(2, onInsert(Instrument::Hat, 0)); // direto no Master
        if (latency > 0) e.setEffect(1, 0, std::make_unique<Late>(latency));
        if (bypassed) e.setEffectBypass(1, 0, true);
        if (throughBus) {
            Routing r;
            r.route(1, {{4}}).route(2, {{4}, {6, 0.5f}});
            e.setRouting(r);
        }
        for (int c = 0; c < 3; ++c) e.trigger(c, 60, 0.5f, 0.2f);
        return render(e, 9600, 256);
    };
    check(shiftError(two(100, false, false), two(0, false, false), 100) < 1e-5f,
          "compensação: todos os caminhos chegam juntos ao Master");
    check(shiftError(two(333, false, true), two(0, false, true), 333) < 1e-5f, "compensação também com bus e send");
    check(shiftError(two(100, true, false), two(0, false, false), 0) < 1e-5f, "plugin desligado não atrasa nada");
}

/** Só um bumbo no canal 0, a 120 BPM: um passo são 6000 amostras. */
static void drumOnly(Engine& e, std::vector<Note> notes, float length, const std::vector<TempoChange>& tempo = {},
                     float loopStart = 0, float loopEnd = 0, Meter meter = {}) {
    Channel kick;
    kick.type = Instrument::Kick;
    e.setTempo(120);
    e.setChannel(0, kick);
    auto s = std::make_unique<Sequence>();
    s->notes = std::move(notes);
    s->length = length;
    s->tempo = tempo;
    s->loopStart = loopStart;
    s->loopEnd = loopEnd;
    s->meter = meter;
    e.setSequence(std::move(s));
}
/** Amostra onde o som aparece depois de pelo menos `quiet` amostras de silêncio. */
static std::vector<int> onsets(const std::vector<float>& stereo, int quiet = 2000) {
    std::vector<int> found;
    int silent = quiet;
    for (std::size_t i = 0; i * 2 < stereo.size(); ++i) {
        if (std::fabs(stereo[i * 2]) > 1e-4f) {
            if (silent >= quiet) found.push_back(static_cast<int>(i));
            silent = 0;
        } else {
            ++silent;
        }
    }
    return found;
}
static bool near(int a, int b) { return std::abs(a - b) <= 8; }
static int crossings(const std::vector<float>& stereo, int from) {
    int count = 0;
    for (int i = from + 3; i < from + 240; ++i)
        if ((stereo[static_cast<std::size_t>(i) * 2] > 0) != (stereo[static_cast<std::size_t>(i - 1) * 2] > 0)) ++count;
    return count;
}

/** Instrumento externo de mentira: 0,25 enquanto houver nota presa, e anota o que recebeu. */
struct FakeSynth final : Generator {
    struct Log { int ons = 0, offs = 0, held = 0, notes[256] = {}, port = -1; };
    explicit FakeSynth(Log& l) : log(l) {}
    Log& log;
    int onAt = -1, offAt = -1;
    void prepare(float) override {}
    void noteOn(int key, float, int offset, int port) override { ++log.ons; ++log.held; ++log.notes[key]; onAt = offset; log.port = port; }
    void noteOff(int key, int offset, int) override { ++log.offs; --log.held; --log.notes[key]; offAt = offset; }
    void render(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) {
            const bool before = (onAt >= 0 && i < onAt), after = (offAt >= 0 && i >= offAt);
            l[i] = r[i] = (log.held > 0 && !before) || (offAt >= 0 && !after) ? 0.25f : 0.0f;
        }
        onAt = offAt = -1;
    }
};

static void testExternalInstrument() {
    {
        // o canal MIDI só chega ao plugin quando a pessoa pede: o do teclado, ou a cor da nota escrita
        const auto portOf = [](bool through, int midi) {
            FakeSynth::Log heard;
            Engine e(kRate);
            auto channel = onInsert(Instrument::External, 0);
            channel.midiThrough = through;
            e.setChannel(0, channel);
            e.setGenerator(0, std::make_unique<FakeSynth>(heard));
            e.noteOn(0, 60, 0.8f, midi);
            render(e, 512, 256);
            return heard.port;
        };
        check(portOf(false, 5) == 0 && portOf(true, 5) == 5, "canal MIDI: chega ao plugin só quando pedido");
    }
    FakeSynth::Log log;
    const auto start = [&](Engine& e, std::vector<Note> notes) {
        e.setTempo(120); // 6000 amostras por passo
        e.setChannel(0, onInsert(Instrument::External, 0));
        e.setGenerator(0, std::make_unique<FakeSynth>(log));
        auto s = std::make_unique<Sequence>();
        s->notes = std::move(notes);
        s->length = 16;
        e.setSequence(std::move(s));
    };
    {
        Engine e(kRate);
        start(e, {{1, 2, 0, 60, 1.0f, false}});
        e.play();
        const auto out = render(e, 24000, 256);
        int first = -1, last = -1;
        for (int i = 0; i < 24000; ++i)
            if (std::fabs(out[static_cast<std::size_t>(i) * 2]) > 0.01f) {
                if (first < 0) first = i;
                last = i;
            }
        check(log.ons == 1 && log.offs == 1 && std::abs(first - 6000) <= 1 && std::abs(last - 17999) <= 1,
              "instrumento externo: a nota começa e termina na amostra certa");
    }
    log = {};
    { // a mesma nota de novo antes de a primeira acabar
        Engine e(kRate);
        start(e, {{0, 4, 0, 60, 1.0f, false}, {2, 4, 0, 60, 1.0f, false}});
        e.play();
        render(e, 30000, 256); // passo 5: a primeira já teria acabado, a segunda não
        check(log.ons == 2 && log.notes[60] == 1, "instrumento externo: repetir a nota não corta a nova");
        e.stop();
        render(e, 256, 256);
        check(log.held == 0, "instrumento externo: parar solta todas as notas");
    }
    log = {};
    { // mais notas que vozes
        Engine e(kRate);
        std::vector<Note> many;
        for (int i = 0; i < kVoices + 20; ++i) many.push_back({0, 8, i % 2, 20 + i / 2, 1.0f, false}); // em dois canais: são mais notas que um teclado
        start(e, many);
        e.setChannel(1, onInsert(Instrument::External, 0));
        e.setGenerator(1, std::make_unique<FakeSynth>(log));
        e.play();
        render(e, 512, 256);
        check(log.held == kVoices, "instrumento externo: voz roubada solta a nota dela");
        e.setGenerator(0, nullptr);
        e.setGenerator(1, nullptr);
        render(e, 512, 256);
        e.collectGarbage();
        check(e.activeVoices() == 0, "instrumento externo: remover o plugin encerra as notas");
    }
}

/** Instrumento externo que só anota: em que amostra, qual tecla, com que força, começando ou acabando. */
struct Recorder final : Generator {
    struct Event { long at; int key; float velocity; bool on; };
    struct Log {
        std::vector<Event> all;
        long clock = 0;
        std::vector<Event> only(bool on) const {
            std::vector<Event> out;
            for (const auto& e : all)
                if (e.on == on) out.push_back(e);
            return out;
        }
    };
    explicit Recorder(Log& l) : log(l) { log.all.reserve(4096); }
    Log& log;
    void prepare(float) override {}
    void noteOn(int key, float velocity, int offset, int) override { if (log.all.size() < 4096) log.all.push_back({log.clock + offset, key, velocity, true}); }
    void noteOff(int key, int offset, int) override { if (log.all.size() < 4096) log.all.push_back({log.clock + offset, key, 0, false}); }
    void render(float* l, float* r, int frames) override {
        std::fill_n(l, frames, 0.0f);
        std::fill_n(r, frames, 0.0f);
        log.clock += frames;
    }
};

/** O que a janela do canal ajusta em qualquer instrumento. A 120 BPM, um passo são 6000 amostras. */
static void testChannelPage() {
    auto steady = std::make_shared<SampleData>(); // quatro segundos parados em 0,5
    steady->rate = kRate;
    steady->left.assign(4 * kRate, 0.5f);
    steady->right = steady->left;
    auto tone = std::make_shared<SampleData>(); // 480 Hz
    tone->rate = kRate;
    for (int i = 0; i < 2 * kRate; ++i) tone->left.push_back(0.5f * std::sin(2 * kPi * 480 * static_cast<float>(i) / kRate));
    tone->right = tone->left;
    const auto sampler = [] {
        Channel c;
        c.type = Instrument::Sampler;
        c.volume = 1;
        return c;
    };
    const auto play = [](const Channel& c, std::vector<Note> notes, int frames, std::shared_ptr<const SampleData> sound) {
        Engine e(kRate);
        e.setTempo(120);
        e.setChannel(0, c);
        e.setSample(0, sound);
        auto s = std::make_unique<Sequence>();
        s->notes = std::move(notes);
        s->length = 64;
        e.setSequence(std::move(s));
        e.play();
        return render(e, frames, 256);
    };
    const auto at = [](const std::vector<float>& out, double steps) { return out[static_cast<std::size_t>(steps * 6000) * 2]; };
    const auto is = [](float a, float b, float slack = 0.01f) { return std::fabs(a - b) <= slack; };
    const auto volume = static_cast<std::size_t>(Target::Volume), pitch = static_cast<std::size_t>(Target::Pitch), modX = static_cast<std::size_t>(Target::ModX);
    Note note; // oito passos de dó
    note.length = 8;
    note.velocity = 1;

    check(is(knobSteps(0.31f), 4, 0.35f) && is(knobSteps(0.5f), 16, 0.5f) && is(knobSteps(0.8f), 128, 3) && is(stepsKnob(knobSteps(0.42f)), 0.42f, 0.001f),
          "tempo dos botões: 31% são 4 passos, 50% são 16, 80% são 128");
    check(is(volumeGain(1), 1, 0.0001f) && is(volumeGain(0.78f), 0.549f, 0.001f) && is(volumeGain(2), 12, 0.001f) && is(volumeKnob(volumeGain(1.37f)), 1.37f, 0.001f),
          "volume dos botões: 78% são -5,2 dB e 200% são +21,6 dB");
    { // envelope de volume em linha reta
        auto c = sampler();
        auto& e = c.envelopes[volume];
        e.on = true;
        e.attack = stepsKnob(2);
        e.hold = stepsKnob(1);
        e.sustain = 0.5f;
        e.decay = stepsKnob(4); // a queda inteira; até a metade, dois passos
        e.release = stepsKnob(2);
        const auto out = play(c, {note}, 12 * 6000, steady);
        check(is(at(out, 1), 0.25f) && is(at(out, 2.5), 0.5f) && is(at(out, 4), 0.375f) && is(at(out, 6), 0.25f) && is(at(out, 9), 0.125f) && is(at(out, 10.2), 0),
              "envelope de volume: ataque, espera, queda, sustentação e soltura nos passos certos");
        c.envelopes[volume].attackTension = -1;
        c.envelopes[volume].releaseTension = -1;
        const auto curved = play(c, {note}, 12 * 6000, steady);
        check(at(curved, 1) < 0.08f && at(curved, 9) < 0.05f && at(curved, 8.05) > 0.18f, "tensão negativa puxa a curva para baixo");
        Engine free(kRate);
        free.setChannel(0, c);
        free.setSample(0, steady);
        free.trigger(0, 60, 1, 0.5f);
        render(free, kRate, 256);
        check(free.activeVoices() == 0, "a voz acaba quando a soltura termina");
        c.envelopes[volume].on = false;
        const auto open = play(c, {note}, 12 * 6000, steady);
        check(is(at(open, 0.01), 0.5f) && is(at(open, 11), 0.5f), "sem envelope, o áudio toca até o fim mesmo com a nota solta");
    }
    { // o tempo ligado segue o andamento
        auto c = sampler();
        c.envelopes[volume].on = c.envelopes[volume].tempo = true;
        c.envelopes[volume].attack = stepsKnob(4);
        Engine e(kRate);
        e.setTempo(60);
        e.setChannel(0, c);
        e.setSample(0, steady);
        e.trigger(0, 60, 1, 4);
        const auto out = render(e, kRate, 256);
        check(is(out[kRate], 0.25f), "envelope no andamento: a 60 BPM, quatro passos duram um segundo");
    }
    { // LFO no volume e no panorama
        auto c = sampler();
        c.lfos[volume].amount = 0.5f;
        c.lfos[volume].attack = 0;
        c.lfos[volume].speed = stepsKnob(4);
        c.lfos[volume].shape = 2;
        const auto out = play(c, {note}, 8 * 6000, steady);
        check(is(at(out, 1), 0.75f) && is(at(out, 3), 0.25f) && is(at(out, 5), 0.75f), "LFO quadrado no volume");
        c.lfos[volume].amount = 0;
        c.lfos[static_cast<std::size_t>(Target::Pan)] = {2, false, false, 0, 0, 1, stepsKnob(4)};
        const auto sides = play(c, {note}, 8 * 6000, steady);
        check(sides[6000 * 2] < 0.001f && sides[6000 * 2 + 1] > 0.4f && sides[3 * 6000 * 2] > 0.4f && sides[3 * 6000 * 2 + 1] < 0.001f, "LFO no panorama leva o som de um lado ao outro");
    }
    { // afinação
        auto c = sampler();
        auto& e = c.envelopes[pitch];
        e.on = true;
        e.amount = 12 / kPitchReach;
        e.attack = e.hold = 0;
        e.decay = stepsKnob(2);
        e.sustain = 0;
        const auto out = play(c, {note}, 8 * 6000, tone);
        const int early = crossings(out, 300), late = crossings(out, 5 * 6000);
        check(early > late * 1.7f && is(static_cast<float>(late), 4.8f, 1), "envelope de afinação: começa uma oitava acima e desce");
        c = sampler();
        c.root = 72;
        const int low = crossings(play(c, {note}, 6000, tone), 2000);
        c.root = 60;
        c.fine = 1;
        c.tune = 11;
        const int high = crossings(play(c, {note}, 6000, tone), 2000);
        check(low <= 3 && high >= 9, "nota-base uma oitava acima deixa o som mais grave; os ajustes finos somam");
    }
    { // filtro
        auto hiss = std::make_shared<SampleData>();
        hiss->rate = kRate;
        Noise dice;
        for (int i = 0; i < 2 * kRate; ++i) hiss->left.push_back(dice.next() * 0.4f);
        hiss->right = hiss->left;
        const auto energy = [&](const std::vector<float>& v, int from) { // só os agudos
            double sum = 0;
            for (int i = from; i < from + 8000; ++i) sum += std::pow(v[static_cast<std::size_t>(i) * 2] - v[static_cast<std::size_t>(i) * 2 - 2], 2);
            return sum;
        };
        auto c = sampler();
        const auto plain = play(c, {note}, 4 * 6000, hiss);
        c.filterType = static_cast<int>(FilterKind::Fast);
        check(play(c, {note}, 4 * 6000, hiss) == plain, "filtro todo aberto não muda uma amostra sequer");
        bool works = true;
        for (int kind = 0; kind < kFilterKinds; ++kind) {
            auto f = sampler();
            f.filterType = kind;
            f.sampleCutoff = 800;
            const auto out = play(f, {note}, 4 * 6000, hiss);
            const double part = energy(out, 2000) / energy(plain, 2000);
            const bool open = kind == static_cast<int>(FilterKind::HighPass) || kind == static_cast<int>(FilterKind::BandStop);
            works = works && allFinite(out) && (open ? part > 0.7 : part < 0.05);
        }
        check(works, "os oito filtros cortam o que devem");
        c.sampleCutoff = 200;
        auto& e = c.envelopes[modX];
        e.on = true;
        e.amount = 1;
        e.attack = e.hold = 0;
        e.decay = stepsKnob(2);
        e.sustain = 0;
        const auto swept = play(c, {note}, 6 * 6000, hiss);
        check(energy(swept, 100) > energy(swept, 4 * 6000) * 50, "envelope no MOD X abre e fecha o filtro");
        c = sampler();
        c.sampleCutoff = 200;
        c.byKey.x = 1;
        auto up = note;
        up.key = 84;
        check(energy(play(c, {up}, 4 * 6000, hiss), 2000) > energy(play(c, {note}, 4 * 6000, hiss), 2000) * 5, "a tecla mais aguda abre o filtro");
    }
    { // panorama pela força, e os ajustes de nível
        auto c = sampler();
        c.byVelocity.pan = 1;
        check(is(play(c, {note}, 6000, steady)[8000], 0) && is(play(c, {note}, 6000, steady)[8001], 0.5f), "nota forte vai para um lado");
        c = sampler();
        c.volumeOffset = volumeKnob(0.5f);
        c.panOffset = 1;
        const auto out = play(c, {note}, 6000, steady);
        check(is(out[8000], 0) && is(out[8001], 0.5f * 0.5f * 1.4142f, 0.02f), "os ajustes de nível somam ao volume e ao panorama do canal");
    }
    const auto record = [&](Channel c, std::vector<Note> notes, int frames) {
        Recorder::Log log;
        Engine e(kRate);
        e.setTempo(120);
        c.type = Instrument::External;
        e.setChannel(0, c);
        e.setGenerator(0, std::make_unique<Recorder>(log));
        auto s = std::make_unique<Sequence>();
        s->notes = std::move(notes);
        s->length = 32;
        e.setSequence(std::move(s));
        e.play();
        render(e, frames, 256);
        return log;
    };
    const auto keys = [](const Recorder::Log& log) {
        std::vector<int> out;
        for (const auto& e : log.only(true)) out.push_back(e.key);
        return out;
    };
    const auto chord = [&](std::vector<int> which, float length) {
        std::vector<Note> out;
        for (const int key : which) {
            Note n;
            n.key = key;
            n.length = length;
            n.velocity = 0.8f;
            out.push_back(n);
        }
        return out;
    };
    { // arpejador
        Channel c;
        c.arp.direction = Arpeggio::Up;
        const auto up = record(c, chord({67, 60, 64}, 6), 8 * 6000);
        const auto ons = up.only(true), offs = up.only(false);
        bool timed = ons.size() == 6 && offs.size() == 6;
        for (std::size_t i = 0; timed && i < 6; ++i)
            timed = std::abs(ons[i].at - static_cast<long>(i) * 6000) <= 1 && std::abs(offs[i].at - static_cast<long>(i + 1) * 6000) <= 1;
        check(timed && keys(up) == std::vector<int>({60, 64, 67, 60, 64, 67}), "arpejo para cima: uma nota por passo, na amostra certa, só enquanto o acorde dura");
        c.arp.direction = Arpeggio::Down;
        check(keys(record(c, chord({60, 64, 67}, 4), 8 * 6000)) == std::vector<int>({67, 64, 60, 67}), "arpejo para baixo");
        c.arp.direction = Arpeggio::Bounce;
        check(keys(record(c, chord({60, 64, 67}, 6), 8 * 6000)) == std::vector<int>({60, 64, 67, 64, 60, 64}), "arpejo que sobe e desce sem repetir as pontas");
        c.arp.direction = Arpeggio::Sticky;
        check(keys(record(c, chord({60, 64, 67}, 7), 8 * 6000)) == std::vector<int>({60, 64, 67, 67, 64, 60, 60}), "arpejo que sobe e desce repetindo as pontas");
        c.arp.direction = Arpeggio::Up;
        c.arp.range = 2;
        c.arp.repeat = 2;
        check(keys(record(c, chord({60, 64}, 8), 9 * 6000)) == std::vector<int>({60, 64, 60, 64, 72, 76, 72, 76}), "arpejo em duas oitavas, repetindo antes de subir");
        c.arp = {};
        c.arp.direction = Arpeggio::Up;
        check(keys(record(c, chord({60}, 4), 6 * 6000)) == std::vector<int>({60}), "arpejo automático sustentado: uma nota só não é arpejada");
        c.arp.chord = Arpeggio::Auto;
        check(keys(record(c, chord({60}, 4), 6 * 6000)).size() == 4, "arpejo automático: uma nota só repete");
        c.arp.chord = 3; // maior
        c.arp.time = 2;
        c.arp.gate = 0.5f;
        const auto major = record(c, chord({60}, 6), 8 * 6000);
        check(keys(major) == std::vector<int>({60, 64, 67}) && std::abs(major.only(false)[0].at - 6000) <= 1, "arpejo com acorde pronto, soando metade do tempo");
        check(std::string(kArpChords[3].name) == "Maior" && kArpChordCount == 91 && kArpChords[kArpChordCount - 1].size == 7, "a lista de acordes e escalas do arpejo está inteira");
    }
    { // o teclado também passa pelo arpejo e pelo eco
        Recorder::Log log;
        Engine e(kRate);
        e.setTempo(120);
        Channel c;
        c.type = Instrument::External;
        c.arp.direction = Arpeggio::Up;
        c.arp.chord = Arpeggio::Auto;
        e.setChannel(0, c);
        e.setGenerator(0, std::make_unique<Recorder>(log));
        e.noteOn(0, 60, 0.8f);
        e.noteOn(0, 64, 0.8f);
        render(e, 4 * 6000 - 100, 256);
        const auto during = keys(log);
        e.noteOff(60);
        e.noteOff(64);
        render(e, 4 * 6000, 256);
        check(during == std::vector<int>({60, 64, 60, 64}) && keys(log).size() == 4 && log.only(false).size() == 4, "tocar no teclado também arpeja, até soltar as teclas");
        log.all.clear();
        c.arp = {};
        c.echo.feedback = 0.5f;
        c.echo.time = 1;
        c.echo.count = 2;
        e.setChannel(0, c);
        const long began = log.clock;
        e.noteOn(0, 60, 0.8f);
        render(e, 1536, 256);
        e.noteOff(60);
        render(e, 5 * 6000, 256);
        const auto ons = log.only(true), offs = log.only(false);
        bool good = ons.size() == 3 && offs.size() == 3;
        for (std::size_t i = 0; good && i < 3; ++i)
            good = std::abs(ons[i].at - began - static_cast<long>(i) * 6000) <= 64 && std::abs(offs[i].at - began - 1536 - static_cast<long>(i) * 6000) <= 64;
        check(good, "eco no teclado: cada repetição é solta na hora dela");
    }
    { // eco
        Channel c;
        c.echo.feedback = 0.5f;
        c.echo.count = 3;
        c.echo.time = 2;
        const auto log = record(c, chord({60}, 1), 10 * 6000);
        const auto ons = log.only(true);
        check(ons.size() == 4 && is(ons[1].velocity, 0.4f, 0.001f) && is(ons[3].velocity, 0.1f, 0.001f) && std::abs(ons[3].at - 6 * 6000) <= 1, "eco: cada repetição com metade da força, no tempo certo");
        auto fat = sampler();
        fat.echo.feedback = 1.75f;
        fat.echo.fat = true;
        fat.echo.count = 2;
        fat.echo.time = 0;
        fat.echo.pan = 0.5f;
        const auto wide = play(fat, {note}, 6000, steady);
        check(is(wide[8000], wide[8001], 0.001f) && wide[8000] > 0.3f && wide[8000] < 1, "eco encorpado: as cópias soam juntas, iguais dos dois lados");
    }
    { // duração máxima, atraso, faixa de teclas
        Channel c;
        c.gate = 1;
        c.shift = 0.5f;
        const auto log = record(c, chord({60}, 4), 6 * 6000);
        check(log.all.size() == 2 && std::abs(log.all[0].at - 3000) <= 1 && std::abs(log.all[1].at - 9000) <= 1, "nota atrasada meio passo e cortada em um passo");
        c = {};
        c.lowKey = 60;
        c.highKey = 72;
        c.root = 64;
        check(keys(record(c, chord({59, 60, 72, 73}, 4), 6000)) == std::vector<int>({56, 68}), "só a faixa de teclas toca, e a nota-base transpõe o instrumento externo");
    }
    { // mono e portamento
        auto c = sampler();
        c.mono = true;
        c.portaTime = 1;
        auto second = note;
        second.start = 4;
        second.key = 72;
        Engine e(kRate);
        e.setTempo(120);
        e.setChannel(0, c);
        e.setSample(0, tone);
        auto s = std::make_unique<Sequence>();
        s->notes = {note, second};
        s->length = 64;
        e.setSequence(std::move(s));
        e.play();
        const auto out = render(e, 7 * 6000, 256);
        const int before = crossings(out, 3 * 6000), middle = crossings(out, 4 * 6000 + 2900), after = crossings(out, 5 * 6000 + 600);
        check(e.activeVoices() == 1 && before < middle && middle < after, "mono: a nota que está soando desliza até a seguinte");
        c = sampler();
        c.porta = true;
        c.portaTime = 2;
        auto first = note;
        first.length = 1;
        second.start = 3;
        const auto slid = play(c, {first, second}, 7 * 6000, tone);
        check(crossings(slid, 3 * 6000) + 2 < crossings(slid, 6 * 6000), "portamento: a nota começa na altura da anterior");
    }
    { // polifonia e grupos de corte
        auto c = sampler();
        c.polyphony = 2;
        Engine e(kRate);
        e.setChannel(0, c);
        e.setSample(0, steady);
        for (const int key : {60, 62, 64, 65}) {
            e.trigger(0, key, 0.5f, 1);
            render(e, 512, 256);
        }
        render(e, 2048, 256);
        check(e.activeVoices() == 2, "polifonia máxima: a nota mais antiga sai");
        Engine hats(kRate);
        auto closed = sampler(), open = sampler();
        closed.cutGroup = 1;
        open.cutBy = 1;
        hats.setChannel(0, closed);
        hats.setChannel(1, open);
        hats.setSample(0, steady);
        hats.setSample(1, steady);
        hats.trigger(1, 60, 0.5f, 1);
        render(hats, 2048, 256);
        hats.trigger(0, 60, 0.5f, 1);
        render(hats, 2048, 256);
        const bool cut = !hats.sounding(1) && hats.sounding(0);
        hats.trigger(1, 60, 0.5f, 1);
        render(hats, 2048, 256);
        check(cut && hats.sounding(0), "grupo de corte: o chimbal fechado cala o aberto, e não o contrário");
    }
    { // loop do áudio
        auto ramp = std::make_shared<SampleData>(); // sobe em linha reta: o valor diz onde está lendo
        ramp->rate = kRate;
        for (int i = 0; i < 24000; ++i) ramp->left.push_back(static_cast<float>(i) / 24000);
        ramp->right = ramp->left;
        auto c = sampler();
        c.loopOn = true;
        c.loopStart = 0.25f;
        c.loopEnd = 0.5f; // de 6000 a 12000
        auto held = note;
        held.length = 8.5f; // solta no meio de uma volta
        const auto out = play(c, {held}, 14 * 6000, ramp);
        const bool looped = is(at(out, 1.5), 0.375f) && is(at(out, 2.5), 0.375f) && is(at(out, 6.5), 0.375f);
        check(looped && is(at(out, 9.5), 0.625f, 0.02f) && is(at(out, 12), 0), "loop enquanto a nota dura; depois o áudio segue até o fim");
        c.pingPong = true;
        const auto back = play(c, {note}, 8 * 6000, ramp);
        check(is(at(back, 1.25), 0.3125f) && is(at(back, 2.25), 0.4375f) && is(at(back, 3.25), 0.3125f), "loop indo e voltando");
        c = sampler();
        c.startOffset = 0.5f;
        check(is(at(play(c, {note}, 6000, ramp), 0.5), 0.625f), "o começo do áudio pode ser pulado");
        c = sampler();
        c.declick = 4;
        check(at(play(c, {note}, 6000, steady), 0.1) < 0.1f, "entrada suave de 100 ms");
    }
    { // esticar
        auto c = sampler();
        c.speed = 2;
        const auto tape = play(c, {note}, 12 * 6000, tone);
        check(crossings(tape, 6000) >= 9 && is(at(tape, 8.5), 0, 0.001f), "esticar como fita: metade do tempo, uma oitava acima");
        c.speed = 1;
        c.stretch = 0.5f;
        const auto kept = play(c, {note}, 12 * 6000, tone);
        check(std::abs(crossings(kept, 6000) - 5) <= 1 && is(at(kept, 8.5), 0, 0.001f), "esticar sem mudar o tom: metade do tempo, a mesma altura");
        c.stretch = 1;
        auto up = note;
        up.key = 72;
        const auto same = play(c, {up}, 18 * 6000, tone);
        check(crossings(same, 6000) >= 9 && at(same, 15.9) != 0 && is(at(same, 16.5), 0, 0.001f), "esticar em tempo real: outra tecla dura o mesmo tanto");
    }
    { // nada disso pode alocar memória na thread de áudio
        Engine e(kRate);
        auto c = sampler();
        for (auto& l : c.lfos) l.amount = 0.3f;
        for (auto& v : c.envelopes) v.on = true, v.amount = 0.3f;
        c.arp.direction = Arpeggio::Random;
        c.arp.range = 3;
        c.arp.time = 0.5f;
        c.echo.feedback = 0.7f;
        c.echo.count = 10;
        c.echo.time = 0.3f;
        c.shift = 0.2f;
        e.setChannel(0, c);
        e.setSample(0, tone);
        auto s = std::make_unique<Sequence>();
        for (int i = 0; i < 32; ++i)
            for (const int key : {48, 55, 60}) {
                Note n;
                n.start = static_cast<float>(i);
                n.length = 1.5f;
                n.key = key + i % 7;
                s->notes.push_back(n);
            }
        s->length = 32;
        e.setSequence(std::move(s));
        e.play();
        std::vector<float> l(256), r(256);
        bool finite = true;
        allocations = 0;
        counting = true;
        for (int b = 0; b < 1500; ++b) {
            e.process(l.data(), r.data(), 256);
            for (const float x : l) finite = finite && std::isfinite(x);
        }
        counting = false;
        check(allocations == 0 && finite, "envelopes, LFOs, arpejo e eco sem alocar memória");
    }
}

/** Ondas na automação têm dois pontos no mesmo passo: o valor tem que saltar, sem virar lixo. */
static void testAutomationJumps() {
    Engine e(kRate);
    FakeSynth::Log log;
    e.setTempo(120);
    e.setChannel(0, onInsert(Instrument::External, 0));
    e.setGenerator(0, std::make_unique<FakeSynth>(log));
    auto s = std::make_unique<Sequence>();
    s->notes = {{0, 16, 0, 60, 1.0f, false}};
    s->length = 16;
    // volume do Master quadrado: 1 nos primeiros 4 passos, 0 nos 4 seguintes, e assim por diante
    s->automation.push_back({0, -1, 0, 1, {{0, 1}, {4, 1}, {4, 0}, {8, 0}, {8, 1}, {12, 1}, {12, 0}, {16, 0}}});
    e.setSequence(std::move(s));
    e.play();
    const auto out = render(e, 90000, 256);
    const auto at = [&](int step) { return std::fabs(out[static_cast<std::size_t>(step * 6000 + 3000) * 2]); };
    check(allFinite(out) && at(1) > 0.1f && at(5) < 0.01f && at(9) > 0.1f && at(13) < 0.01f,
          "automação: pontos no mesmo passo fazem um salto limpo");
}

static void testQueue() {
    const auto beat = [](float at, int notes) {
        auto s = std::make_unique<Sequence>();
        for (int i = 0; i < notes; ++i) s->notes.push_back({at + static_cast<float>(i) * 4, 1, 0, 60, 1.0f, false});
        s->length = 16;
        return s;
    };
    FakeSynth::Log log;
    const auto prepare = [&](Engine& e) {
        log = {}; // cada motor começa sem notas presas
        e.setTempo(120); // 6000 amostras por passo
        e.setChannel(0, onInsert(Instrument::External, 0));
        e.setGenerator(0, std::make_unique<FakeSynth>(log));
    };
    const auto starts = [](const std::vector<float>& out) {
        std::vector<int> found;
        bool on = false;
        for (std::size_t i = 0; i < out.size() / 2; ++i) {
            const bool now = std::fabs(out[i * 2]) > 0.01f;
            if (now && !on) found.push_back(static_cast<int>(i));
            on = now;
        }
        return found;
    };
    for (const int block : {64, 256, 97}) {
        Engine e(kRate);
        prepare(e);
        e.setSequence(beat(2, 1)); // toca no passo 2 de cada volta
        e.play();
        render(e, 1000, block);
        e.queueSequence(beat(1, 1), 16); // a outra toca no passo 1, a partir da próxima volta
        const auto out = render(e, 96000 + 12000 - 1000, block);
        const auto found = starts(out);
        // passo 2 da primeira volta; depois passo 1 da nova, contado a partir da amostra 96000
        check(found.size() == 2 && std::abs(found[0] + 1000 - 12000) <= 1 && std::abs(found[1] + 1000 - 102000) <= 1 && e.switches() == 1,
              "troca marcada: entra exatamente no fim da volta");
        e.collectGarbage();
    }
    {
        Engine e(kRate);
        prepare(e);
        e.setSequence(beat(2, 1));
        e.play();
        render(e, 1000, 256);
        e.queueSequence(beat(0, 4), 4); // no próximo tempo
        const auto found = starts(render(e, 30000, 256));
        // a antiga ainda toca no passo 2; a nova começa no passo 4
        check(found.size() == 2 && std::abs(found[0] + 1000 - 12000) <= 1 && std::abs(found[1] + 1000 - 24000) <= 1,
              "troca marcada: no próximo tempo");
        e.queueSequence(beat(3, 1), 16);
        e.stop();
        render(e, 256, 256);
        check(e.switches() == 2, "troca marcada: parar faz a troca na hora");
        e.play();
        const auto after = starts(render(e, 30000, 256));
        check(!after.empty() && std::abs(after[0] - 18000) <= 1, "troca marcada: depois de parar toca a nova");
        e.queueSequence(beat(0, 1), 16);
        e.setSequence(beat(7, 1)); // cancela a espera
        render(e, 100000, 256);
        e.collectGarbage();
        check(e.switches() == 2, "troca marcada: uma sequência nova na hora cancela a espera");
    }
}

static void testTimeline() {
    { // contas de compasso e tempo
        const Meter waltz{3, 4}, six{6, 8};
        const std::vector<TempoChange> map{{16, 60}};
        check(waltz.barSteps() == 12 && six.barSteps() == 12 && six.beatSteps() == 2 && Meter{}.barSteps() == 16, "passos por compasso");
        check(std::fabs(secondsAt(120, map, 32) - 6.0) < 1e-9 && tempoAt(120, map, 15.9) == 120 && tempoAt(120, map, 16) == 60,
              "segundos e BPM ao longo do mapa de tempo");
        std::vector<TempoChange> messy{{8, 900}, {-1, 100}, {4, 90}, {8, 100}};
        cleanTempo(messy);
        check(messy.size() == 2 && messy[0].step == 4 && messy[1].bpm == 100, "mudanças de tempo arrumadas");
    }
    { // nota depois de uma mudança de tempo
        Engine e(kRate);
        drumOnly(e, {{8, 1, 0, 60, 1}}, 32, {{4, 60}});
        e.play();
        const auto found = onsets(render(e, 90000, 256));
        check(!found.empty() && near(found[0], 4 * 6000 + 4 * 12000), "a mudança de tempo vale na amostra certa");
    }
    { // mesmo resultado com qualquer buffer
        std::vector<float> out[2];
        const int blocks[2] = {256, 97};
        for (int k = 0; k < 2; ++k) {
            Engine e(kRate);
            drumOnly(e, {{0, 1, 0, 60, 1}, {5, 1, 0, 60, 1}, {9, 1, 0, 60, 1}}, 32, {{3, 173}, {7, 61}}, 4, 12, {7, 8});
            e.setMetronome(true);
            e.play(true);
            out[k] = render(e, 300000, blocks[k]);
        }
        check(out[0] == out[1] && allFinite(out[0]), "tempo, trecho repetido e contagem não dependem do buffer");
    }
    { // metrônomo em 3/4: acento a cada três tempos
        Engine e(kRate);
        drumOnly(e, {}, 48, {}, 0, 0, {3, 4});
        e.setMetronome(true);
        e.play();
        const auto out = render(e, 170000, 256);
        const auto found = onsets(out);
        bool ok = found.size() >= 7;
        for (int i = 0; ok && i < 7; ++i)
            ok = near(found[static_cast<std::size_t>(i)], i * 24000)
                 && (crossings(out, found[static_cast<std::size_t>(i)]) >= 13) == (i % 3 == 0);
        check(ok, "metrônomo em 3/4");
    }
    { // trecho repetido
        Engine e(kRate);
        drumOnly(e, {{0, 1, 0, 60, 1}, {8, 1, 0, 60, 1}}, 64, {}, 8, 16);
        e.play();
        const auto found = onsets(render(e, 200000, 256));
        check(found.size() == 5 && near(found[1], 48000) && near(found[2], 96000) && near(found[3], 144000) && near(found[4], 192000),
              "o trecho repete exatamente, sem voltar ao começo");
        check(e.position() >= 8 && e.position() < 16, "o cursor fica dentro do trecho");
        e.seek(40);
        render(e, 26 * 6000, 256);
        check(e.position() >= 0 && e.position() < 8, "depois do trecho, a música segue até o fim e volta ao começo");
    }
    { // contagem inicial
        Engine e(kRate);
        drumOnly(e, {{0, 1, 0, 60, 1}}, 64);
        e.play(true);
        const auto before = render(e, 95744, 256);
        const bool counting = e.countingIn() && e.position() == 0;
        const auto clicks = onsets(before);
        check(counting && clicks.size() == 4 && near(clicks[3], 72000), "contagem de um compasso, com o metrônomo desligado");
        const auto after = onsets(render(e, 4096, 256), 1);
        check(!e.countingIn() && !after.empty() && near(after[0], 96000 - 95744), "a primeira nota vem logo depois da contagem");
        e.stop();
        e.play(true);
        render(e, 1000, 256);
        e.stop();
        const auto silent = render(e, 100000, 256);
        check(!e.countingIn() && peakOf(std::vector<float>(silent.begin() + 20000, silent.end())) < 1e-3f, "parar cancela a contagem");
    }
    { // nada disso aloca memória no áudio
        Engine e(kRate);
        drumOnly(e, {{0, 1, 0, 60, 1}, {5, 1, 0, 60, 1}}, 32, {{3, 173}, {7, 61}}, 4, 12, {5, 4});
        e.setEffect(0, 0, makeEffect(EffectType::Delay));
        e.setMetronome(true);
        e.play(true);
        std::vector<float> l(256), r(256);
        allocations = 0;
        counting = true;
        for (int b = 0; b < 1500; ++b) e.process(l.data(), r.data(), 256);
        counting = false;
        check(allocations == 0, "sem alocação com mapa de tempo, repetição e contagem");
    }
}

/** Arquivo de teste: silêncio com um estalo em `at`, ou um tom constante. */
static std::shared_ptr<const SampleData> clipSound(float rate, int length, int at = -1) {
    auto data = std::make_shared<SampleData>();
    data->rate = rate;
    data->left.assign(static_cast<std::size_t>(length), at < 0 ? 0.25f : 0.0f);
    if (at >= 0) data->left[static_cast<std::size_t>(at)] = 0.5f;
    data->right = data->left;
    return data;
}
static void audioOnly(Engine& e, std::vector<AudioRegion> regions, float length, const std::vector<TempoChange>& tempo = {},
                      float loopStart = 0, float loopEnd = 0, const std::vector<Jump>& jumps = {}, float restart = 0) {
    Channel c;
    c.type = Instrument::Sampler;
    c.volume = 1;
    e.setTempo(120);
    e.setChannel(0, c);
    auto s = std::make_unique<Sequence>();
    s->length = length;
    s->tempo = tempo;
    s->loopStart = loopStart;
    s->loopEnd = loopEnd;
    s->jumps = jumps;
    s->restart = restart;
    s->audio = std::move(regions);
    e.setSequence(std::move(s));
}
static int loudest(const std::vector<float>& stereo) {
    std::size_t best = 0;
    for (std::size_t i = 0; i * 2 < stereo.size(); ++i)
        if (std::fabs(stereo[i * 2]) > std::fabs(stereo[best * 2])) best = i;
    return static_cast<int>(best);
}
/** Quantas amostras do canal esquerdo não são silêncio. */
static int sounding(const std::vector<float>& stereo) {
    int count = 0;
    for (std::size_t i = 0; i < stereo.size(); i += 2)
        if (std::fabs(stereo[i]) > 0.01f) ++count;
    return count;
}

static void testSampler() {
    const auto play = [](Channel c, std::shared_ptr<const SampleData> sound, int key, int frames) {
        auto e = std::make_unique<Engine>(static_cast<float>(kRate));
        c.type = Instrument::Sampler;
        c.volume = 1;
        e->setChannel(0, c);
        e->setSample(0, std::move(sound));
        e->trigger(0, key, 1, 0.1f); // 0,1 s = 4800 amostras
        return render(*e, frames, 256);
    };
    const auto flat = clipSound(48000, 24000, -1); // meio segundo constante
    Channel whole;
    check(sounding(play(whole, flat, 60, 48000)) > 23000, "sampler: tocar inteiro ignora a duração da nota");
    Channel gated;
    auto& shape = gated.envelopes[static_cast<std::size_t>(Target::Volume)];
    shape.on = true;
    shape.attack = shape.hold = 0;
    shape.sustain = 1;
    shape.release = stepsKnob(0.08f); // 10 ms
    const int held = sounding(play(gated, flat, 60, 48000));
    check(held > 4600 && held < 5600, "sampler: com envelope de volume, para depois da soltura");
    Channel loop = gated;
    loop.loopOn = true;
    loop.loopStart = 0.1f;
    loop.loopEnd = 0.2f;
    const auto tiny = clipSound(48000, 2000, -1);
    const int looped = sounding(play(loop, tiny, 60, 48000));
    check(looped > 4600 && looped < 5600, "sampler: o loop segura um áudio curto até a nota acabar");
    Channel sliced;
    sliced.sampleMode = SampleMode::Slices;
    sliced.slices = 2;
    sliced.slice[0] = 0;
    sliced.slice[1] = 0.25f;
    check(std::abs(sounding(play(sliced, flat, 60, 48000)) - 6000) < 100, "sampler: a primeira fatia vai até a segunda");
    check(std::abs(sounding(play(sliced, flat, 61, 48000)) - 18000) < 100, "sampler: a última fatia vai até o fim");
    check(sounding(play(sliced, flat, 62, 48000)) == 0, "sampler: tecla sem fatia não toca");
    Channel dark;
    dark.sampleCutoff = 100;
    auto buzz = std::make_shared<SampleData>();
    buzz->rate = kRate;
    for (int i = 0; i < 4800; ++i) buzz->left.push_back(i % 2 ? 0.5f : -0.5f);
    buzz->right = buzz->left;
    check(peakOf(play(dark, buzz, 60, 4800)) < 0.1f && peakOf(play(whole, buzz, 60, 4800)) > 0.2f, "sampler: o filtro corta os agudos");
}

static void testStretch() {
    // um tom de 440 Hz por 1 s, tocado na metade da velocidade
    auto tone = std::make_shared<SampleData>();
    tone->rate = kRate;
    for (int i = 0; i < kRate; ++i) tone->left.push_back(0.5f * std::sin(2 * kPi * 440.0f * static_cast<float>(i) / kRate));
    tone->right = tone->left;
    Engine e(kRate);
    AudioRegion region{0, 0, 0.0, 2.0, tone};
    region.speed = 0.5;
    audioOnly(e, {region}, 64);
    e.play();
    const auto out = render(e, kRate * 2, 256);
    int crossings = 0;
    for (std::size_t i = 4800; i + 2 < out.size() && i < static_cast<std::size_t>(kRate) * 3; i += 2)
        if (out[i] < 0 && out[i + 2] >= 0) ++crossings;
    const double seconds = (kRate * 3 - 4800) / 2.0 / kRate;
    check(sounding(out) > kRate * 17 / 10, "esticar: o áudio de 1 s dura 2 s");
    check(std::fabs(crossings / seconds - 440) < 25, "esticar: o tom continua o mesmo");
    // warp: o clique que estava em 0,5 s passa a soar em 0,25 s
    Engine w(kRate);
    AudioRegion moved{0, 0, 0.0, 1.0, clipSound(kRate, kRate, kRate / 2)};
    moved.warp = {{0, 0}, {0.25, 0.5}, {1.0, 1.0}};
    audioOnly(w, {moved}, 64);
    w.play();
    const auto bent = render(w, kRate, 256);
    check(std::abs(loudest(bent) - kRate / 4) < kRate / 20, "warp: a batida muda de lugar");
}

static void testNoteChance() {
    const auto play = [](float chance, float pan) {
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Kick;
        c.volume = 1;
        e.setTempo(120);
        e.setChannel(0, c);
        auto s = std::make_unique<Sequence>();
        s->length = 64;
        for (int i = 0; i < 16; ++i) {
            Note n{static_cast<float>(i * 4), 1, 0, 60, 1};
            n.chance = chance;
            n.pan = pan;
            s->notes.push_back(n);
        }
        e.setSequence(std::move(s));
        e.play();
        return render(e, kRate * 8, 256);
    };
    const int always = sounding(play(1, 0)), half = sounding(play(0.5f, 0)), never = sounding(play(0, 0));
    check(never == 0 && half > always / 8 && half < always * 7 / 8, "notas com probabilidade tocam só às vezes");
    const auto left = play(1, -1);
    float right = 0;
    for (std::size_t i = 1; i < left.size(); i += 2) right = std::max(right, std::fabs(left[i]));
    check(sounding(left) > 1000 && right < 0.001f, "pan da nota joga o som para um lado");
}

static void testNewEffects() {
    const auto sine = [](float hz, float level, int frames) {
        std::vector<float> v(static_cast<std::size_t>(frames));
        for (int i = 0; i < frames; ++i) v[static_cast<std::size_t>(i)] = level * std::sin(2 * kPi * hz * static_cast<float>(i) / kRate);
        return v;
    };
    const auto run = [](Effect& fx, std::vector<float>& l, std::vector<float>& r) {
        for (std::size_t i = 0; i < l.size(); i += 64)
            fx.process(l.data() + i, r.data() + i, static_cast<int>(std::min<std::size_t>(64, l.size() - i)));
    };
    const auto level = [](const std::vector<float>& v, std::size_t from) {
        float peak = 0;
        for (std::size_t i = from; i < v.size(); ++i) peak = std::max(peak, std::fabs(v[i]));
        return peak;
    };
    const auto pitch = [](const std::vector<float>& v, std::size_t from) {
        std::size_t first = 0, last = 0;
        int crossings = 0;
        for (std::size_t i = from; i + 1 < v.size(); ++i)
            if (v[i] < 0 && v[i + 1] >= 0) {
                if (crossings++ == 0) first = i;
                last = i;
            }
        return crossings > 1 ? (crossings - 1) * static_cast<float>(kRate) / static_cast<float>(last - first) : 0.0f;
    };
    {
        auto fx = makeEffect(EffectType::Maximizer);
        fx->prepare(kRate);
        fx->setParam(0, 24);
        fx->setParam(1, -6);
        auto l = sine(220, 0.8f, kRate), r = l;
        run(*fx, l, r);
        check(level(l, 0) <= 0.502f && level(l, kRate / 2) > 0.45f && fx->latency() > 0, "maximizer encosta no teto e não passa");
    }
    {
        auto fx = makeEffect(EffectType::GraphicEq);
        fx->prepare(kRate);
        for (int i = 0; i < 8; ++i) fx->setParam(i, 0);
        fx->setParam(3, 12); // 700 Hz
        auto l = sine(700, 0.1f, kRate / 2), r = l;
        run(*fx, l, r);
        check(level(l, 4800) > 0.35f && level(l, 4800) < 0.45f, "EQ gráfico: +12 dB na faixa certa");
    }
    {
        auto fx = makeEffect(EffectType::DeEsser);
        fx->prepare(kRate);
        auto high = sine(9000, 0.5f, kRate / 2), high2 = high, low = sine(300, 0.5f, kRate / 2), low2 = low;
        run(*fx, high, high2);
        fx->prepare(kRate);
        run(*fx, low, low2);
        check(level(high, 4800) < 0.3f && level(low, 4800) > 0.45f, "de-esser abaixa o chiado e deixa o resto");
    }
    {
        auto fx = makeEffect(EffectType::Tuner);
        fx->prepare(kRate);
        fx->setParam(2, 0);
        auto l = sine(452, 0.5f, kRate * 2), r = l; // um Lá desafinado para cima
        run(*fx, l, r);
        const float now = pitch(l, kRate);
        check(std::fabs(now - 440) < 5, "afinador leva 452 Hz para 440 Hz");
        if (std::fabs(now - 440) >= 5) std::printf("       saiu %.1f Hz\n", now);
    }
    {   // vocoder: a portadora só soa quando a voz (sidechain) soa
        auto fx = makeEffect(EffectType::Vocoder);
        fx->prepare(kRate);
        fx->setParam(2, 0);
        const int n = static_cast<int>(kRate);
        auto carrier = sine(220, 0.5f, n), carrierR = carrier;
        auto voice = sine(800, 0.5f, n);
        std::vector<float> silent(static_cast<size_t>(n), 0.0f);
        auto l = carrier, r = carrierR;
        fx->processKeyed(l.data(), r.data(), voice.data(), voice.data(), n);
        const float talking = level(l, n / 2);
        fx->prepare(kRate);
        auto l2 = carrier, r2 = carrierR;
        fx->processKeyed(l2.data(), r2.data(), silent.data(), silent.data(), n);
        check(talking > 0.01f && level(l2, n / 2) < talking * 0.05f, "vocoder: só soa quando há voz");
    }
    {   // repetidor: depois de congelar a fatia, o som passa a se repetir a cada fatia
        auto fx = makeEffect(EffectType::BeatRepeat);
        fx->prepare(kRate);
        fx->setTempo(120);
        fx->setParam(0, 2); // 2 fatias por tempo = 0,25 s
        fx->setParam(1, 2);
        fx->setParam(2, 3);
        const int slice = static_cast<int>(kRate / 4), n = slice * 8;
        std::vector<float> l(static_cast<size_t>(n)), r;
        for (int i = 0; i < n; ++i) l[static_cast<size_t>(i)] = std::sin(0.001f * static_cast<float>(i) * static_cast<float>(i) * 0.01f); // varre: nunca se repete
        const auto input = l;
        r = l;
        fx->process(l.data(), r.data(), n);
        // a fatia 2 (que começa em 2*slice) é a cópia da fatia 1
        float diff = 0, same = 0;
        for (int k = 100; k < slice - 100; ++k) {
            diff += std::fabs(l[static_cast<size_t>(2 * slice + k)] - input[static_cast<size_t>(slice + k)]);
            same += std::fabs(l[static_cast<size_t>(2 * slice + k)] - input[static_cast<size_t>(2 * slice + k)]);
        }
        check(diff < same * 0.05f, "repetidor: repete a fatia que passou");
    }
    {
        auto fx = makeEffect(EffectType::Phase);
        fx->prepare(kRate);
        auto l = sine(100, 0.5f, 4800), r = l;
        const auto before = l;
        run(*fx, l, r);
        check(std::fabs(l[100] + before[100]) < 1e-6f && std::fabs(r[100] - before[100]) < 1e-6f, "fase: inverte só o lado pedido");
    }
    {
        auto fx = makeEffect(EffectType::Gate);
        fx->prepare(kRate);
        auto l = sine(100, 0.5f, 9600), r = l;
        std::vector<float> silent(9600, 0.0f);
        fx->processKeyed(l.data(), r.data(), silent.data(), silent.data(), 9600);
        check(level(l, 4800) < 0.01f, "gate com sidechain fecha quando a outra pista está quieta");
    }
}

static void testTap() {
    struct Count final : Tap {
        float peak = 0;
        void push(const float* l, const float*, int n) override {
            for (int i = 0; i < n; ++i) peak = std::max(peak, std::fabs(l[i]));
        }
    } heard, nothing;
    Engine e(kRate);
    Channel c;
    c.type = Instrument::Kick;
    c.insert = 3;
    e.setChannel(0, c);
    e.setTap(&heard, 3);
    e.trigger(0, 60, 1, 1);
    render(e, 4800, 256);
    e.setTap(&nothing, 5);
    e.trigger(0, 60, 1, 1);
    render(e, 4800, 256);
    check(heard.peak > 0.2f && nothing.peak < 0.001f, "o analisador ouve só o insert escolhido");
}

static void testInstrumentsExtra() {
    const auto play = [](Channel c, std::shared_ptr<const SampleData> sound = nullptr) {
        auto e = std::make_unique<Engine>(static_cast<float>(kRate));
        c.volume = 1;
        e->setChannel(0, c);
        if (sound) e->setSample(0, sound);
        e->trigger(0, 60, 1, 0.5f);
        return render(*e, 24000, 256);
    };
    const auto differs = [](const std::vector<float>& a, const std::vector<float>& b) {
        float most = 0;
        for (std::size_t i = 0; i < a.size(); ++i) most = std::max(most, std::fabs(a[i] - b[i]));
        return most > 0.02f;
    };
    Channel synth;
    synth.type = Instrument::Synth;
    const auto plain = play(synth);
    bool all = true;
    const auto change = [&](const char* what, const std::function<void(Channel&)>& how) {
        Channel c = synth;
        how(c);
        const auto out = play(c);
        const bool ok = allFinite(out) && peakOf(out) <= 1 && sounding(out) > 5000 && differs(plain, out);
        if (!ok) std::printf("       sem efeito ou instável: %s\n", what);
        all = all && ok;
    };
    change("uníssono", [](Channel& c) { c.unison = 7; c.detune = 30; });
    change("ruído", [](Channel& c) { c.noise = 0.8f; });
    change("wavetable", [](Channel& c) { c.wave = Wave::Table; c.shape = 0.1f; });
    change("passa-alta", [](Channel& c) { c.filterType = 1; c.cutoff = 600; });
    change("passa-banda", [](Channel& c) { c.filterType = 2; c.cutoff = 600; });
    change("envelope no filtro", [](Channel& c) { c.cutoff = 300; c.filterEnvelope = 1; });
    change("LFO no filtro", [](Channel& c) { c.lfoTarget = 1; c.lfoDepth = 1; });
    change("LFO na afinação", [](Channel& c) { c.lfoTarget = 2; c.lfoDepth = 1; });
    change("LFO no volume", [](Channel& c) { c.lfoTarget = 3; c.lfoDepth = 1; });
    change("LFO na wavetable", [](Channel& c) { c.wave = Wave::Table; c.lfoTarget = 4; c.lfoDepth = 1; });
    check(all, "synth: uníssono, ruído, wavetable, filtros e LFO mudam o som");
    Channel organ;
    organ.type = Instrument::Organ;
    const auto full = play(organ);
    organ.h2 = organ.h3 = organ.h4 = organ.h6 = 0;
    check(differs(full, play(organ)), "órgão: os harmônicos são ajustáveis");
    Channel grains;
    grains.type = Instrument::Sampler;
    grains.sampleMode = SampleMode::Granular;
    grains.grainScan = 0; // parado no mesmo ponto
    grains.sustain = 1;
    const auto cloud = play(grains, clipSound(kRate, 2000, -1)); // um áudio de 40 ms sustenta a nota toda
    check(allFinite(cloud) && sounding(cloud) > 20000 && peakOf(cloud) < 1, "granular: segura um som curtíssimo");
}

static void testMultisample() {
    // dois "arquivos": um valendo 0,2 (nota 48) e outro 0,6 (nota 72)
    auto sound = std::make_shared<SampleData>();
    sound->rate = static_cast<float>(kRate);
    sound->left.assign(48000, 0.2f);
    std::fill(sound->left.begin() + 24000, sound->left.end(), 0.6f);
    sound->right = sound->left;
    Channel c;
    c.type = Instrument::Sampler;
    c.volume = 1;
    c.zones = 2;
    c.zoneStart[1] = 0.5f;
    c.zoneRoot[0] = 48;
    c.zoneRoot[1] = 72;
    const auto play = [&](int key) {
        auto e = std::make_unique<Engine>(static_cast<float>(kRate));
        e->setChannel(0, c);
        e->setSample(0, sound);
        e->trigger(0, key, 1, 2.0f);
        return render(*e, 30000, 256);
    };
    const auto low = play(48), high = play(72), above = play(84);
    check(peakOf(high) > peakOf(low) * 2, "multisample: cada nota usa o arquivo mais próximo");
    // no tom original o arquivo de 24000 amostras dura 24000; uma oitava acima, a metade
    check(sounding(low) <= 24100 && sounding(high) <= 24100 && sounding(above) <= 12100 && sounding(above) > 11000,
          "multisample: não invade o arquivo vizinho e transpõe a partir da nota dele");
}

static void testAudition() {
    auto e = std::make_unique<Engine>(static_cast<float>(kRate));
    auto sound = std::make_shared<SampleData>();
    sound->rate = static_cast<float>(kRate);
    sound->left.assign(4800, 0.5f);
    sound->right = sound->left;
    e->audition(sound);
    const auto out = render(*e, 9600, 256);
    check(peakOf(out) > 0.2f && sounding(out) > 4700 && sounding(out) <= 4800, "ouvir um arquivo: toca uma vez, sem canal");
    e->audition(sound);
    render(*e, 256, 256);
    e->audition(nullptr);
    check(peakOf(render(*e, 1000, 256)) < 0.001f, "ouvir um arquivo: pode ser interrompido");
    check(e->auditionPlace() < 0, "ouvir um arquivo: calado, não está em lugar nenhum");
    e->setAuditionGain(0.2f);
    e->audition(sound, 0.5f);
    const auto half = render(*e, 1200, 256);
    check(std::abs(e->auditionPlace() - 0.75f) < 0.02f && peakOf(half) < 0.12f, "ouvir um arquivo: começa do meio, no volume pedido, e diz onde está");
    check(sounding(render(*e, 4800, 256)) <= 1201 && e->auditionPlace() < 0, "ouvir um arquivo: e acaba no fim dele");
    e->collectGarbage();
}

static void testReader() {
    // uma onda pura lida fora do tom: quanto mais pontos, menos sujeira
    std::vector<float> wave(4096);
    const double step = 0.35 * 3.14159265358979;
    for (std::size_t i = 0; i < wave.size(); ++i) wave[i] = static_cast<float>(std::sin(step * static_cast<double>(i)));
    std::array<double, kReadPoints.size()> dirt{};
    bool level = true;
    for (std::size_t q = 0; q < kReadPoints.size(); ++q) {
        Reader read;
        read.choose(static_cast<int>(q));
        const std::vector<float> flat(1024, 0.7f);
        for (float part = 0; part < 1; part += 0.09f) level = level && std::abs(read(flat, 500, part) - 0.7f) < 0.0005f;
        for (int i = 0; i < 1500; ++i) {
            const double at = 1000 + i * 1.3711;
            const auto whole = static_cast<std::size_t>(at);
            const double off = read(wave, whole, static_cast<float>(at - static_cast<double>(whole))) - std::sin(step * at);
            dirt[q] += off * off / 1500;
        }
        const float edge = read(wave, 0, 0.5f) + read(wave, wave.size() - 2, 0.5f); // nas pontas, não pode ler fora do áudio
        level = level && std::abs(edge) < 3;
    }
    check(level, "qualidade: nenhuma muda o volume, e as pontas do áudio são lidas com segurança");
    check(dirt[0] > dirt[1] * 4 && dirt[1] > dirt[2] * 4 && dirt[8] < 1.0e-6 && dirt[4] < 1.0e-5, "qualidade: mais pontos, menos sujeira ao mudar o tom");
}
static void testTransport() {
    const auto run = [](bool cut) {
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Organ;
        e.setChannel(0, c);
        auto s = std::make_unique<Sequence>();
        Note n;
        n.start = 0;
        n.length = 12;
        s->notes.push_back(n);
        s->length = 16;
        e.setSequence(std::move(s));
        e.setTransport(cut, false);
        e.seek(6);
        e.play();
        return peakOf(render(e, 4800, 256));
    };
    check(run(true) > 0.01f && run(false) < 0.0001f, "tocar do meio de uma nota: ela soa só com \"Tocar notas cortadas\"");
    // metrônomo e prévia por um insert: calar o insert cala os dois
    const auto side = [](int insert, bool click) {
        Engine e(kRate);
        e.setInsert(2, 1, 0);
        e.setInsert(3, 0, 0);
        e.setSideInserts(click ? 0 : insert, click ? insert : 0);
        if (click) {
            auto s = std::make_unique<Sequence>();
            s->length = 16;
            e.setSequence(std::move(s));
            e.setMetronome(true);
            e.play();
        } else {
            auto sound = std::make_shared<SampleData>();
            sound->rate = static_cast<float>(kRate);
            sound->left.assign(4800, 0.5f);
            sound->right = sound->left;
            e.audition(sound);
        }
        render(e, 2400, 256);
        return peakOf(render(e, 24000, 256)) + (click ? 0.0f : peakOf(render(e, 256, 256)));
    };
    check(side(0, true) > 0.05f && side(3, true) < 0.001f && side(2, true) > 0.05f, "metrônomo: passa pelo canal do mixer escolhido");
    check(side(0, false) > 0.05f && side(3, false) < 0.001f && side(2, false) > 0.05f, "prévia do browser: passa pelo canal do mixer escolhido");
    // lei do panorama: no meio, igual; de lado, a triangular não aumenta
    const auto pan = [](bool flat, float place) {
        Engine e(kRate);
        e.setPanLaw(flat);
        e.setInsert(1, 1, place);
        Channel c;
        c.type = Instrument::Organ;
        c.insert = 1;
        e.setChannel(0, c);
        render(e, 256, 256);
        e.trigger(0, 60, 0.8f, 0.5f);
        return peakOf(render(e, 9600, 256));
    };
    check(std::abs(pan(true, 0) - pan(false, 0)) < 0.001f && pan(false, -0.5f) > pan(true, -0.5f) * 1.05f, "lei do panorama: circular e triangular só diferem fora do meio");
}
static void testConvolution() {
    // um ambiente que é só dois ecos: o resultado da convolução tem que ser exatamente eles
    std::vector<float> room(4000, 0.0f);
    room[0] = 1.0f;
    room[3000] = 1.0f;
    auto fx = makeConvolution(room.data(), room.data(), static_cast<int>(room.size()), static_cast<float>(kRate));
    fx->prepare(static_cast<float>(kRate));
    fx->setParam(0, 1); // só o reverb
    std::vector<float> left(8000, 0.0f), right(8000, 0.0f);
    left[100] = right[100] = 1.0f;
    for (int at = 0; at < 8000; at += 64) fx->process(left.data() + at, right.data() + at, std::min(64, 8000 - at));
    const float each = 1.0f / std::sqrt(2.0f); // o ambiente é normalizado pela energia
    const std::size_t first = 100 + static_cast<std::size_t>(fx->latency()), second = first + 3000;
    float elsewhere = 0;
    for (std::size_t i = 0; i < left.size(); ++i)
        if (i != first && i != second) elsewhere = std::max(elsewhere, std::fabs(left[i]));
    check(std::fabs(left[first] - each) < 0.001f && std::fabs(left[second] - each) < 0.001f && elsewhere < 0.001f,
          "convolução: devolve exatamente os ecos do ambiente carregado");
}

static void testLegato() {
    const auto position = [](bool legato) {
        auto e = std::make_unique<Engine>(static_cast<float>(kRate));
        e->setTempo(120); // um passo = 0,125 s
        auto first = std::make_unique<Sequence>();
        first->length = 16;
        e->setSequence(std::move(first));
        e->play();
        render(*e, kRate / 2, 256); // passo 4
        auto second = std::make_unique<Sequence>();
        second->length = 16;
        e->queueSequence(std::move(second), 0, legato);
        render(*e, 256, 256);
        const float at = e->position();
        e->collectGarbage();
        return at;
    };
    check(position(true) > 3.9f && position(false) < 0.2f, "performance: legato troca sem voltar ao começo");
}

static void testKeyCompensation() {
    // o insert 2 atrasa o som (Maximizer) e comanda um gate no insert 1: o gate tem que abrir
    // junto com o som que ele filtra, também atrasado, e não 5 ms antes
    auto e = std::make_unique<Engine>(static_cast<float>(kRate));
    Channel tone;
    tone.type = Instrument::Synth;
    tone.insert = 1;
    tone.attack = 0.0005f;
    tone.sustain = 1;
    Channel key = tone;
    key.insert = 2;
    e->setChannel(0, tone);
    e->setChannel(1, key);
    e->setEffect(2, 0, makeEffect(EffectType::Maximizer));
    e->setEffect(1, 0, makeEffect(EffectType::Gate));
    Routing routing;
    routing.keys.push_back({1, 0, 2});
    routing.silent.push_back(2);
    e->setRouting(routing);
    e->trigger(0, 60, 1, 0.2f);
    e->trigger(1, 60, 1, 0.2f);
    const auto out = render(*e, 24000, 256);
    check(allFinite(out) && peakOf(out) > 0.02f, "sidechain: um canal só de comando abre o gate sem soar");
    auto silent = std::make_unique<Engine>(static_cast<float>(kRate));
    silent->setChannel(1, key);
    silent->setRouting(routing);
    silent->trigger(1, 60, 1, 0.2f);
    check(peakOf(render(*silent, 24000, 256)) < 0.0001f, "sidechain: o canal de comando não aparece na saída");
}

static void testRampAndMeters() {
    const std::vector<TempoChange> ramp{{0, 60, true}, {16, 120}};
    const double half = secondsAt(60, ramp, 16);
    check(std::fabs(tempoAt(60, ramp, 8) - 90) < 0.01f && std::fabs(half - 4 * std::log(2.0)) < 0.0001
              && std::fabs(stepAt(60, ramp, half) - 16) < 0.001 && std::fabs(stepAt(60, ramp, secondsAt(60, ramp, 7)) - 7) < 0.001
              && std::fabs(secondsAt(60, ramp, 24) - half - 1.0) < 0.0001,
          "tempo: a aceleração gradual bate nas duas direções");
    const Meter four{4, 4};
    const std::vector<MeterChange> changes{{32, {3, 4}}, {56, {4, 4}}};
    const auto first = meterAt(four, changes, 20), waltz = meterAt(four, changes, 45), back = meterAt(four, changes, 60);
    check(first.firstBar == 0 && first.end == 32 && waltz.start == 32 && waltz.firstBar == 2 && waltz.meter.numerator == 3
              && back.firstBar == 4 && back.start == 56,
          "compasso: cada trecho conta os compassos certos");
    auto e = std::make_unique<Engine>(static_cast<float>(kRate));
    e->setTempo(120);
    e->setMetronome(true);
    auto s = std::make_unique<Sequence>();
    s->length = 32;
    s->meters = {{4, {3, 4}}};
    e->setSequence(std::move(s));
    e->play();
    check(allFinite(render(*e, kRate * 4, 256)), "compasso: o metrônomo atravessa a mudança");
    auto player = std::make_unique<Engine>(static_cast<float>(kRate));
    player->setTempo(60);
    auto song = std::make_unique<Sequence>();
    song->length = 256;
    song->tempo = {{0, 60, true}, {16, 120}};
    player->setSequence(std::move(song));
    player->play();
    render(*player, kRate * 2, 512);
    check(std::fabs(player->position() - stepAt(60, ramp, 2.0)) < 0.05, "tempo: o motor acelera junto com a conta");
}

static void testLiveNotes() {
    const auto engine = [] {
        auto e = std::make_unique<Engine>(static_cast<float>(kRate));
        Channel c;
        c.type = Instrument::Synth;
        c.wave = Wave::Sine;
        c.attack = 0.005f;
        c.sustain = 1;
        c.release = 0.05f;
        c.cutoff = 18000;
        e->setChannel(0, c);
        return e;
    };
    const auto level = [](Engine& e, int frames) { return peakOf(render(e, frames, 256)); };
    // quantas vezes o sinal cruza o zero subindo: a frequência
    const auto pitch = [](Engine& e) {
        const auto out = render(e, kRate / 2, 256); // esquerdo e direito alternados
        int crossings = 0;
        for (std::size_t i = 2; i < out.size(); i += 2) crossings += out[i - 2] <= 0 && out[i] > 0;
        return crossings * 2;
    };
    auto e = engine();
    e->noteOn(0, 69, 0.8f);
    level(*e, kRate);
    check(level(*e, kRate / 10) > 0.05f, "ao vivo: a nota continua enquanto a tecla está apertada");
    e->noteOff(69);
    level(*e, kRate / 5);
    check(level(*e, kRate / 10) < 0.001f, "ao vivo: soltar a tecla encerra a nota");
    e->noteOn(0, 69, 0.8f);
    level(*e, kRate / 10);
    const int normal = pitch(*e);
    e->pitchBend(12);
    level(*e, kRate / 10);
    const int bent = pitch(*e);
    check(std::abs(normal - 440) < 10 && std::abs(bent - 880) < 20, "ao vivo: o pitch bend sobe a nota");
    e->pitchBend(0);
    level(*e, kRate / 10);
    const float soft = level(*e, kRate / 10);
    e->pressure(1);
    level(*e, kRate / 20);
    check(level(*e, kRate / 10) > soft * 1.3f, "ao vivo: o aftertouch aumenta o volume");
    e->pressure(0);
    e->sustainPedal(true);
    e->noteOff(69);
    level(*e, kRate / 2);
    check(level(*e, kRate / 10) > 0.05f, "ao vivo: o pedal segura a nota");
    e->sustainPedal(false);
    level(*e, kRate / 5);
    check(level(*e, kRate / 10) < 0.001f, "ao vivo: soltar o pedal encerra a nota");
    auto mpe = engine();
    mpe->noteOn(0, 69, 0.8f, 3);
    mpe->pitchBend(12, 2); // outro dedo
    level(*mpe, kRate / 10);
    const int alone = pitch(*mpe);
    mpe->pitchBend(12, 3);
    level(*mpe, kRate / 10);
    check(std::abs(alone - 440) < 10 && std::abs(pitch(*mpe) - 880) < 20, "ao vivo: no MPE o bend vale só para a nota daquele canal");
    mpe->allNotesOff();
    level(*mpe, kRate / 5);
    check(level(*mpe, kRate / 10) < 0.001f, "ao vivo: soltar tudo silencia");
}

static void testModulators() {
    check(std::fabs(bendCurve(0.5f, 0) - 0.5f) < 0.001f && bendCurve(0.5f, 0.6f) < 0.3f && bendCurve(0.5f, -0.6f) > 0.7f
              && bendCurve(1, 0.9f) == 1,
          "automação: a curva entorta a linha e chega no mesmo ponto");
    // uma nota longa num instrumento cujo volume um LFO quadrado liga e desliga a cada 8 passos (1 s a 120 BPM)
    auto e = std::make_unique<Engine>(static_cast<float>(kRate));
    e->setTempo(120);
    Channel c;
    c.type = Instrument::Synth;
    c.wave = Wave::Sine;
    c.sustain = 1;
    c.cutoff = 18000;
    c.volume = 0.8f;
    e->setChannel(0, c);
    auto s = std::make_unique<Sequence>();
    s->length = 64;
    Automation lfo;
    lfo.insert = 0;
    lfo.slot = -2;
    lfo.param = 0;
    lfo.modulator = Modulator::Square;
    lfo.period = 16;
    lfo.low = 0;
    lfo.high = 0.8f;
    s->automation.push_back(lfo);
    e->setSequence(std::move(s));
    e->noteOn(0, 69, 0.8f); // com a música parada
    const float loud = peakOf(render(*e, kRate / 2, 256));
    render(*e, kRate * 6 / 10, 256);
    const float quiet = peakOf(render(*e, kRate / 4, 256));
    check(loud > 0.05f && quiet < loud * 0.1f, "modulador: o LFO mexe no instrumento mesmo com a música parada");
}

static void testAudioRegions() {
    {
        const std::vector<TempoChange> map{{8, 60}, {24, 240}};
        bool ok = true;
        for (double step = 0; step < 60; step += 3.7) ok = ok && std::fabs(stepAt(120, map, secondsAt(120, map, step)) - step) < 1e-9;
        check(ok, "passo e segundos ida e volta com mudanças de tempo");
    }
    { // o som do arquivo sai na amostra certa
        Engine e(kRate);
        audioOnly(e, {{0, 4, 0.0, 1.0, clipSound(48000, 48000, 1000)}}, 64);
        e.play();
        const auto out = render(e, 40000, 256);
        check(std::abs(loudest(out) - 25000) <= 1 && peakOf(out) > 0.2f, "o áudio toca na amostra certa");
    }
    { // pular para o meio, e pular o começo do arquivo
        Engine e(kRate);
        audioOnly(e, {{0, 0, 0.5, 1.0, clipSound(48000, 96000, 36000)}}, 64);
        e.seek(1); // 6000 amostras depois do começo
        e.play();
        check(std::abs(loudest(render(e, 20000, 256)) - (36000 - 24000 - 6000)) <= 1, "começar no meio do trecho");
    }
    { // mudança de tempo antes do trecho
        Engine e(kRate);
        audioOnly(e, {{0, 8, 0.0, 1.0, clipSound(48000, 48000, 100)}}, 64, {{4, 60}});
        e.play();
        check(std::abs(loudest(render(e, 90000, 256)) - (4 * 6000 + 4 * 12000 + 100)) <= 1, "o áudio respeita o mapa de tempo");
    }
    { // fade de entrada e de saída
        auto flat = std::make_shared<SampleData>();
        flat->rate = kRate;
        flat->left.assign(48000, 0.5f);
        flat->right = flat->left;
        Engine e(kRate);
        AudioRegion region{0, 0, 0.0, 1.0, flat};
        region.in.seconds = 0.25;
        region.out.seconds = 0.5;
        audioOnly(e, {region}, 64);
        e.play();
        const auto out = render(e, 48000, 256);
        const float full = std::fabs(out[40000]); // intercalado: amostra 20000
        check(full > 0.05f && std::fabs(std::fabs(out[12000]) / full - 0.5f) < 0.08f
                  && std::fabs(std::fabs(out[72000]) / full - 0.5f) < 0.08f && std::fabs(out[95800]) < 0.05f * full,
              "fade de entrada e de saída no volume certo");
    }
    { // duração e taxa diferente da placa
        Engine e(kRate);
        audioOnly(e, {{0, 0, 0.0, 0.5, clipSound(44100, 44100)}}, 64);
        e.play();
        check(std::abs(sounding(render(e, 60000, 256)) - 24000) < 200, "arquivo de 44,1 kHz dura o tempo certo");
    }
    { // repetição de um trecho
        Engine e(kRate);
        audioOnly(e, {{0, 0, 0.0, 4.0, clipSound(48000, 192000, 100)}}, 64, {}, 0, 4);
        e.play();
        const auto out = render(e, 70000, 256);
        int clicks = 0;
        for (std::size_t i = 0; i < out.size(); i += 2)
            if (std::fabs(out[i]) > 0.2f) ++clicks;
        check(clicks >= 3 && clicks <= 6, "o áudio recomeça junto com o trecho repetido");
    }
    { // cada ponta com a sua curva
        auto flat = std::make_shared<SampleData>();
        flat->rate = kRate;
        flat->left.assign(48000, 0.5f);
        flat->right = flat->left;
        const auto run = [&](float in, float out, bool declick) {
            Engine e(kRate);
            AudioRegion region{0, 0, 0.0, 1.0, flat};
            region.in.seconds = in > -2 ? 0.25 : 0;
            region.out.seconds = out > -2 ? 0.25 : 0;
            region.in.tension = in;
            region.out.tension = out;
            region.in.declick = region.out.declick = declick;
            audioOnly(e, {region}, 64);
            e.play();
            return render(e, 48000, 256);
        };
        const auto plain = run(-2, -2, true), bent = run(0.5f, -0.5f, true), raw = run(-2, -2, false);
        const float full = std::fabs(plain[40000]);
        check(std::fabs(bent[12000]) > 0.6f * full && std::fabs(bent[96000 - 12000]) < 0.4f * full, "a tensão de um fade muda só o lado dele");
        check(std::fabs(plain[0]) < 0.1f * full && std::fabs(raw[0]) > 0.9f * full && std::fabs(raw[95990]) > 0.9f * full, "sem tirar o estalo, o áudio começa e acaba de uma vez");
    }
    { // um bloco com tom, lado e sentido próprios
        auto tone = std::make_shared<SampleData>();
        tone->rate = kRate;
        for (int i = 0; i < 48000; ++i) tone->left.push_back(i < 24000 ? 0.4f * std::sin(2 * kPi * 440 * static_cast<float>(i) / kRate) : 0.0f);
        tone->right = tone->left;
        const auto run = [&](float pitch, float pan, bool reverse) {
            Engine e(kRate);
            AudioRegion region{0, 0, 0.0, 1.0, tone};
            region.pitch = pitch;
            region.pan = pan;
            region.reverse = reverse;
            audioOnly(e, {region}, 64);
            e.play();
            return render(e, 48000, 256);
        };
        const auto crossings = [](const std::vector<float>& out, int from) {
            int n = 0;
            for (int i = from + 1; i < from + 4800; ++i) n += (out[static_cast<std::size_t>(i - 1) * 2] < 0) != (out[static_cast<std::size_t>(i) * 2] < 0);
            return n;
        };
        const auto plain = run(0, 0, false), high = run(12, 0, false), side = run(0, 1, false), back = run(0, 0, true);
        check(std::abs(crossings(plain, 9600) - 88) <= 2 && std::abs(crossings(high, 9600) - 176) <= 12 && std::fabs(high[2 * 30000]) < 0.01f, "um bloco uma oitava acima dura o mesmo");
        check(std::fabs(side[2 * 12050]) < 0.001f && peakOf(side) > 0.05f, "o pan do bloco");
        check(peakOf(std::vector<float>(back.begin(), back.begin() + 40000)) < 0.001f && std::abs(crossings(back, 36000) - 88) <= 2, "um bloco invertido toca de trás para a frente");
    }
    { // os caminhos da automação
        bool sane = true, meets = true;
        for (int shape = 0; shape < kBends; ++shape)
            for (const float curve : {-1.0f, -0.4f, 0.0f, 0.4f, 1.0f}) {
                for (int i = 0; i <= 200; ++i) {
                    const float y = bent(static_cast<float>(i) / 200, curve, static_cast<Bend>(shape));
                    sane = sane && std::isfinite(y) && y >= -0.0001f && y <= 1.0001f;
                }
                meets = meets && std::fabs(bent(0, curve, static_cast<Bend>(shape))) < 0.0001f && std::fabs(bent(1, curve, static_cast<Bend>(shape)) - 1) < 0.0001f;
            }
        check(sane && meets, "os 13 caminhos da automação saem de um ponto e chegam no outro");
        check(bent(0.99f, 0, Bend::Hold) == 0 && std::fabs(bent(0.5f, 0.7f, Bend::Double) - 0.5f) < 0.001f && turnsOf(0) == 8 && bent(0.13f, 0, Bend::Stairs) == 0.125f,
              "segurar, curva dupla e escada");
        // duas janelas para a mesma subida de 0 a 1: a segunda mostra só a metade de cima
        Engine e(kRate);
        auto s = std::make_unique<Sequence>();
        s->length = 32;
        Automation lane;
        lane.insert = 1;
        lane.points = {{0, 0}, {8, 1}};
        lane.windows = {{0, 8, 0}, {16, 4, 4}};
        s->automation.push_back(lane);
        e.setTempo(150); // dez passos por segundo
        e.setSequence(std::move(s));
        auto tone = std::make_shared<SampleData>();
        tone->rate = kRate;
        tone->left.assign(48000 * 4, 0.5f);
        tone->right = tone->left;
        Channel sampler;
        sampler.insert = 1;
        e.setChannel(0, sampler);
        AudioRegion region{0, 0, 0.0, 3.2, tone};
        auto again = std::make_unique<Sequence>();
        again->length = 32;
        again->automation.push_back(lane);
        again->audio = {region};
        e.setSequence(std::move(again));
        e.play();
        const auto out = render(e, 48000 * 3, 256);
        const auto at = [&](double step) { return out[static_cast<std::size_t>(step * 4800) * 2]; };
        check(at(4) > 0.3f * at(12) && at(4) < 0.7f * at(12) && std::fabs(at(15) - at(12)) < 0.01f && at(16.5) < 0.75f * at(12) && at(16.5) > 0.4f * at(12)
                  && std::fabs(at(25) - at(12)) < 0.01f,
              "a automação toca em janelas, que podem começar no meio da linha");
    }
    { // marcadores que mudam o caminho da música
        const auto clip = clipSound(48000, 48000, 100); // um estalo logo no começo
        const auto clicks = [&](Engine& e, int frames) {
            const auto out = render(e, frames, 256);
            std::vector<int> at;
            for (std::size_t i = 0; i < out.size(); i += 2)
                if (std::fabs(out[i]) > 0.2f && (at.empty() || static_cast<int>(i / 2) - at.back() > 100)) at.push_back(static_cast<int>(i / 2));
            return at;
        };
        const auto near = [](int a, int b) { return std::abs(a - b) <= 4; };
        Engine skip(kRate); // um passo são 6000 amostras
        audioOnly(skip, {{0, 0, 0.0, 0.1, clip}, {0, 2, 0.0, 0.1, clip}, {0, 4, 0.0, 0.1, clip}}, 64, {}, 0, 0, {{1, 4}});
        skip.play();
        const auto a = clicks(skip, 20000);
        check(a.size() == 2 && near(a[0], 100) && near(a[1], 6100), "um marcador pode pular um trecho");
        Engine loop(kRate);
        audioOnly(loop, {{0, 0, 0.0, 0.1, clip}, {0, 2, 0.0, 0.1, clip}}, 64, {}, 0, 0, {{4, 2}});
        loop.play();
        const auto b = clicks(loop, 45000);
        check(b.size() == 4 && near(b[1], 12100) && near(b[2], 24100) && near(b[3], 36100), "ou repetir o trecho entre dois marcadores");
        Engine pause(kRate);
        audioOnly(pause, {{0, 0, 0.0, 0.1, clip}, {0, 2, 0.0, 0.1, clip}}, 64, {}, 0, 0, {{2, -1}});
        pause.play();
        const bool quiet = clicks(pause, 40000).size() == 1 && pause.pausedItself() && !pause.pausedItself() && std::fabs(pause.position() - 2) < 0.01f;
        pause.play();
        check(quiet && near(clicks(pause, 10000).front(), 100), "ou parar a música, que depois segue do mesmo lugar");
        Engine again(kRate);
        audioOnly(again, {{0, 0, 0.0, 0.1, clip}, {0, 4, 0.0, 0.1, clip}}, 8, {}, 0, 0, {}, 4);
        again.play();
        const auto c = clicks(again, 70000);
        check(c.size() == 3 && near(c[2], 48100), "no fim, a música volta para o marcador de repetição, e não para o começo");
        Engine later(kRate);
        audioOnly(later, {{0, 0, 0.0, 0.1, clip}, {0, 2, 0.0, 0.1, clip}, {0, 4, 0.0, 0.1, clip}, {0, 10, 0.0, 0.1, clip}}, 64);
        later.play();
        later.jumpWhen(3, 10);
        const auto d = clicks(later, 40000);
        check(d.size() == 3 && near(d[1], 12100) && near(d[2], 18100), "um salto pedido espera a hora marcada e acontece uma vez só");
        later.stop();
        later.play();
        later.jumpWhen(3, 10);
        later.seek(0);
        check(clicks(later, 40000).size() == 3, "ir para outro lugar desiste do salto");
    }
    { // buffer, contagem e memória
        std::vector<float> out[2];
        const int blocks[2] = {256, 97};
        for (int k = 0; k < 2; ++k) {
            Engine e(kRate);
            audioOnly(e, {{0, 2, 0.1, 0.7, clipSound(44100, 44100)}, {0, 5, 0.0, 0.3, clipSound(48000, 48000, 77)}}, 32, {{3, 97}});
            e.play(true);
            out[k] = render(e, 200000, blocks[k]);
        }
        float worst = 0;
        for (std::size_t i = 0; i < out[0].size(); ++i) worst = std::max(worst, std::fabs(out[0][i] - out[1][i]));
        check(worst < 1e-3f && allFinite(out[0]), "o áudio não depende do tamanho do buffer");
        check(peakOf(std::vector<float>(out[0].begin(), out[0].begin() + 2 * 90000)) < 0.2f, "durante a contagem o áudio não toca");
        Engine e(kRate);
        audioOnly(e, {{0, 2, 0.1, 0.7, clipSound(44100, 44100)}}, 32, {{3, 97}}, 0, 16);
        e.play();
        std::vector<float> l(256), r(256);
        allocations = 0;
        counting = true;
        for (int b = 0; b < 1000; ++b) e.process(l.data(), r.data(), 256);
        counting = false;
        check(allocations == 0, "tocar áudio não aloca memória");
    }
}

static void testAutomation() {
    auto flat = std::make_shared<SampleData>();
    flat->rate = kRate;
    flat->left.assign(96000, 0.4f);
    flat->right = flat->left;
    Engine e(kRate);
    Channel c;
    c.type = Instrument::Sampler;
    c.volume = 1;
    e.setTempo(120); // 6000 amostras por passo
    e.setChannel(0, c);
    auto make = [&](bool automated) {
        auto s = std::make_unique<Sequence>();
        s->length = 64;
        s->audio = {{0, 0, 0.0, 2.0, flat}};
        if (automated) s->automation = {{0, -1, 0, 1.0f, {{0, 0.0f}, {8, 1.0f}}}};
        return s;
    };
    e.setSequence(make(true));
    e.play();
    const auto out = render(e, 90000, 256);
    const float half = std::fabs(out[2 * 24000]), full = std::fabs(out[2 * 72000]);
    check(full > 0.05f && std::fabs(half / full - 0.5f) < 0.06f && std::fabs(out[200]) < 0.1f * full,
          "automação de volume sobe em linha reta");
    Engine plain(kRate);
    plain.setTempo(120);
    plain.setChannel(0, c);
    plain.setSequence(make(true));
    plain.play();
    render(plain, 3000, 256);
    plain.setSequence(make(false)); // a linha foi apagada no meio
    const auto after = render(plain, 30000, 256);
    check(std::fabs(std::fabs(after[2 * 20000]) / full - 1.0f) < 0.06f, "apagar a automação devolve o volume normal");
    { // mexer no mixer reenvia a música várias vezes: com a mesma automação, o som não pode mudar
        auto run = [&](bool swap) {
            Engine x(kRate);
            x.setTempo(120);
            x.setChannel(0, c);
            x.setEffect(0, 0, makeEffect(EffectType::Filter));
            auto with = [&] {
                auto s = make(true);
                s->automation.push_back({0, 0, 0, 8000.0f, {{0, 200.0f}, {16, 6000.0f}}});
                return s;
            };
            x.setSequence(with());
            x.play();
            std::vector<float> all;
            for (int i = 0; i < 100; ++i) {
                if (swap) x.setSequence(with());
                const auto part = render(x, 256, 256);
                all.insert(all.end(), part.begin(), part.end());
                x.collectGarbage();
            }
            return all;
        };
        const auto steady = run(false), swapped = run(true);
        float worst = 0;
        for (std::size_t i = 0; i < steady.size(); ++i) worst = std::max(worst, std::fabs(steady[i] - swapped[i]));
        check(worst < 1e-5f, "reenviar a mesma automação durante a música não estala");
    }
    { // uma linha parada no valor atual não muda o som de nenhum efeito
        bool same = true;
        for (int t = 0; t < kEffectTypes; ++t) {
            const auto type = static_cast<EffectType>(t);
            const auto& info = effectInfo(type);
            for (int p = 0; p < info.count; ++p) {
                auto run = [&](bool automated) {
                    Engine x(kRate);
                    x.setTempo(120);
                    x.setChannel(0, c);
                    x.setEffect(0, 0, makeEffect(type));
                    auto s = make(false);
                    if (automated) s->automation = {{0, 0, p, info.params[p].def, {{0, info.params[p].def}}}};
                    x.setSequence(std::move(s));
                    x.play();
                    return render(x, 12000, 256);
                };
                const auto plain = run(false), automated = run(true);
                for (std::size_t i = 0; i < plain.size(); ++i)
                    if (std::fabs(plain[i] - automated[i]) > 0.02f) {
                        std::printf("       difere: %s, %s\n", info.name, info.params[p].key);
                        same = false;
                        break;
                    }
            }
        }
        check(same, "automação parada no valor atual não altera nenhum efeito");
    }
}

/** O tom de um trecho, contando quantas vezes a onda sobe pelo zero. */
static float pitchOf(const std::vector<float>& stereo, int from, int to) {
    int crossings = 0, first = -1, last = -1;
    for (int i = std::max(1, from); i < to; ++i)
        if (stereo[static_cast<std::size_t>(i - 1) * 2] <= 0 && stereo[static_cast<std::size_t>(i) * 2] > 0) {
            if (first < 0) first = i;
            else ++crossings;
            last = i;
        }
    return crossings > 0 ? static_cast<float>(crossings) * kRate / static_cast<float>(last - first) : 0.0f;
}

/** Ajustes da própria nota: afinação fina, slide, portamento, soltura e filtro; e "corta a si mesmo". */
static void testNoteShape() {
    const auto play = [](const Channel& c, std::vector<Note> notes, int frames) {
        Engine e(kRate);
        e.setTempo(120); // 6000 amostras por passo
        e.setChannel(0, c);
        auto s = std::make_unique<Sequence>();
        s->notes = std::move(notes);
        s->length = 64;
        e.setSequence(std::move(s));
        e.play();
        return render(e, frames, 256);
    };
    Channel sine;
    sine.type = Instrument::Synth;
    sine.wave = Wave::Sine;
    sine.detune = 0;
    sine.sustain = 1;
    sine.release = 0.1f;
    const auto close = [](float hz, float key) { return std::fabs(hz / (440 * std::pow(2.0f, (key - 69) / 12)) - 1) < 0.006f; };
    Note a{0, 8, 0, 69, 0.8f};
    a.fine = 0.5f;
    check(close(pitchOf(play(sine, {a}, 24000), 4000, 24000), 69.5f), "ajuste fino muda o tom da nota");
    auto tuned = sine;
    tuned.tune = -3;
    a.fine = 0;
    check(close(pitchOf(play(tuned, {a}, 24000), 4000, 24000), 66), "afinação do canal");

    Note slide{2, 2, 0, 76, 0.8f};
    slide.slide = true;
    const auto slid = play(sine, {a, slide}, 42000);
    check(close(pitchOf(slid, 4000, 12000), 69) && close(pitchOf(slid, 27000, 42000), 76), "slide leva a nota até a outra tecla e fica lá");
    slide.colour = 3;
    check(close(pitchOf(play(sine, {a, slide}, 42000), 27000, 42000), 69), "slide de outra cor não mexe na nota");
    check(peakOf(play(sine, {slide}, 24000)) < 1e-5f, "slide sozinho não faz som");

    Note first{0, 2, 0, 57, 0.8f}, second{4, 4, 0, 69, 0.8f};
    second.porta = true;
    const auto porta = play(sine, {first, second}, 46000);
    const float start = pitchOf(porta, 24000, 25200), later = pitchOf(porta, 32000, 46000);
    check(start < 300 && close(later, 69), "portamento começa na nota anterior e chega na dela");

    const auto tail = [&](float amount) {
        Note n{0, 1, 0, 69, 0.8f};
        n.release = amount;
        const auto out = play(sine, {n}, 40000);
        int last = 0;
        for (int i = 0; i < 40000; ++i)
            if (std::fabs(out[static_cast<std::size_t>(i) * 2]) > 0.002f) last = i;
        return last;
    };
    check(tail(0) < tail(0.5f) && tail(0.5f) < tail(1), "a soltura da nota encurta ou estica o fim");

    Channel saw = sine;
    saw.wave = Wave::Saw;
    saw.cutoff = 2000;
    const auto bright = [&](float amount) {
        Note n{0, 8, 0, 45, 0.8f};
        n.modX = amount;
        const auto out = play(saw, {n}, 24000);
        float sum = 0;
        for (std::size_t i = 16002; i < out.size(); i += 2) sum += std::fabs(out[i] - out[i - 2]);
        return sum;
    };
    check(bright(-0.5f) < bright(0) * 0.9f && bright(0) * 1.03f < bright(0.5f), "o filtro da nota escurece ou abre o som");

    auto cut = sine;
    cut.cutGroup = cut.cutBy = 1;
    cut.release = 1.0f;
    Note low{0, 8, 0, 45, 0.8f}, high{2, 1, 0, 81, 0.8f};
    const auto rest = [&](const Channel& c) { // quanto da nota grave (110 Hz) ainda soa depois da aguda
        const auto out = play(c, {low, high}, 26000);
        double x = 0, y = 0;
        for (int i = 13000; i < 13000 + 10 * kRate / 110; ++i) {
            const double turn = 2 * 3.14159265358979 * 110 * i / kRate, v = static_cast<double>(out[static_cast<std::size_t>(i) * 2]);
            x += v * std::cos(turn);
            y += v * std::sin(turn);
        }
        return std::sqrt(x * x + y * y);
    };
    check(rest(cut) < rest(sine) * 0.05, "com o corte, a nota nova cala a anterior");
}

/** Mistura de cada efeito e forma do estéreo de um canal do mixer. */
static void testStripShape() {
    const auto play = [](const std::function<void(Engine&)>& set, float left, float right) {
        auto data = std::make_shared<SampleData>();
        data->rate = kRate;
        data->left.assign(kRate, left);
        data->right.assign(kRate, right);
        Channel c;
        c.type = Instrument::Sampler;
        c.volume = 1;
        c.insert = 1;
        Engine e(kRate);
        e.setChannel(0, c);
        e.setSample(0, data);
        set(e);
        e.trigger(0, 60, 1.0f, 2.0f);
        const auto out = render(e, 24000, 256);
        return std::pair<float, float>{out[2 * 20000], out[2 * 20000 + 1]};
    };
    const auto same = [](float a, float b) { return std::fabs(a - b) < 0.004f; };
    const auto dry = play([](Engine&) {}, 0.3f, 0.1f);
    const auto swapped = play([](Engine& e) { e.setShape(1, false, true, 0); }, 0.3f, 0.1f);
    check(same(swapped.first, dry.second) && same(swapped.second, dry.first), "trocar os lados do canal do mixer");
    const auto inverted = play([](Engine& e) { e.setShape(1, true, false, 0); }, 0.3f, 0.1f);
    check(same(inverted.first, -dry.first) && same(inverted.second, -dry.second), "inverter a fase do canal do mixer");
    const auto mono = play([](Engine& e) { e.setShape(1, false, false, 1); }, 0.3f, 0.1f);
    check(same(mono.first, mono.second) && same(mono.first, (dry.first + dry.second) / 2), "separação toda para dentro vira mono");
    const auto wide = play([](Engine& e) { e.setShape(1, false, false, -1); }, 0.3f, 0.1f);
    check(wide.first - wide.second > (dry.first - dry.second) * 1.3f, "separação para fora abre o estéreo");

    class Half final : public Effect {
    public:
        Half() : Effect(EffectType::Limiter) {}
        void prepare(float) override {}
        void process(float* l, float* r, int frames) override {
            for (int i = 0; i < frames; ++i) l[i] *= 0.5f, r[i] *= 0.5f;
        }
    };
    const auto mixed = [&](float amount) {
        return play([amount](Engine& e) {
                   e.setEffect(1, 0, std::make_unique<Half>());
                   e.setEffectMix(1, 0, amount);
               }, 0.3f, 0.3f).first;
    };
    const float full = play([](Engine&) {}, 0.3f, 0.3f).first;
    check(same(mixed(0), full) && same(mixed(1), full * 0.5f) && same(mixed(0.5f), full * 0.75f), "mistura de cada efeito: só antes, só depois e meio a meio");
}

#include "engine_mixer.inl"

int main() {
    testNoteShape();
    testStripShape();
    testStripMixer();
    testPiano();
    testLiveInput();
    testRouting();
    testSampler();
    testInstrumentsExtra();
    testMultisample();
    testAudition();
    testReader();
    testTransport();
    testConvolution();
    testLegato();
    testKeyCompensation();
    testRampAndMeters();
    testLiveNotes();
    testModulators();
    testTap();
    testNewEffects();
    testNoteChance();
    testStretch();
    testAudioRegions();
    testAutomation();
    testExternalInstrument();
    testChannelPage();
    testQueue();
    testAutomationJumps();
    testTimeline();
    { // cada instrumento soa, sem NaN, em volume parecido
        const char* names[] = {"bumbo", "caixa", "chimbal", "palma", "synth", "808"};
        for (int i = 0; i < 6; ++i) {
            Engine e(kRate);
            Channel c;
            c.type = static_cast<Instrument>(i);
            e.setChannel(0, c);
            e.trigger(0, i == 4 ? 48 : i == 5 ? 36 : 60, 0.8f, 0.25f);
            const auto out = render(e, kRate / 2, 256);
            const float p = peakOf(out);
            char text[96];
            std::snprintf(text, sizeof text, "%s: pico %.2f", names[i], p);
            check(allFinite(out) && p > 0.1f && p < 0.9f, text);
        }
    }
    { // instrumentos novos
        auto play = [](const Channel& c, int key, float seconds, std::shared_ptr<const SampleData> sample = {}) {
            Engine e(kRate);
            e.setChannel(0, c);
            if (sample) e.setSample(0, sample);
            e.trigger(0, key, 0.8f, 0.25f);
            return render(e, static_cast<int>(kRate * seconds), 256);
        };
        Channel c;
        for (auto type : {Instrument::Tom, Instrument::Rim, Instrument::Cowbell, Instrument::Cymbal, Instrument::Organ}) {
            Engine e(kRate);
            Channel c;
            c.type = type;
            c.volume = 1;
            e.setChannel(0, c);
            e.trigger(0, 60, 0.9f, 0.4f);
            const auto out = render(e, 20000, 256);
            const float peak = peakOf(out);
            render(e, 3 * 48000, 256);
            check(peak > 0.02f && peak <= 1.0f && peakOf(render(e, 4800, 256)) < 0.001f,
                  "instrumento novo toca e depois silencia");
        }
        for (auto type : {Instrument::FM, Instrument::Pluck}) {
            c = {};
            c.type = type;
            const auto out = play(c, 48, 0.5f);
            const float p = peakOf(out);
            char text[96];
            std::snprintf(text, sizeof text, "%s: pico %.2f", type == Instrument::FM ? "FM" : "pluck", p);
            check(allFinite(out) && p > 0.1f && p < 0.9f, text);
        }
        c = {};
        c.type = Instrument::Bass808;
        const auto base = play(c, 36, 1.5f);
        c.length = 0.2f;
        const auto shorter = play(c, 36, 1.5f);
        c.length = 0.9f;
        c.drive = 1;
        const auto driven = play(c, 36, 1.5f);
        float late = 0;
        for (std::size_t i = kRate; i < shorter.size(); ++i) late = std::max(late, std::fabs(shorter[i]));
        check(late < 1e-4f && base != shorter && base != driven, "808: duração e drive mudam o som");
        c = {};
        const auto saw = play(c, 48, 0.3f);
        c.wave = Wave::Triangle;
        const auto triangle = play(c, 48, 0.3f);
        c.wave = Wave::Saw;
        c.detune = 40;
        check(allFinite(triangle) && peakOf(triangle) > 0.05f && triangle != saw && play(c, 48, 0.3f) != saw,
              "synth: onda triangular e detune");
    }
    { // sampler
        auto tone = std::make_shared<SampleData>();
        tone->rate = 44100;
        for (int i = 0; i < 22050; ++i) { // meio segundo
            tone->left.push_back(0.5f * std::sin(i * 0.06f));
            tone->right.push_back(0.25f * std::sin(i * 0.06f));
        }
        auto lasts = [&](int key) {
            Engine e(kRate);
            Channel c;
            c.type = Instrument::Sampler;
            e.setChannel(0, c);
            e.setSample(0, tone);
            e.trigger(0, key, 1, 0.01f);
            const auto out = render(e, kRate, 256);
            int last = 0;
            for (int i = 0; i < kRate; ++i)
                if (std::fabs(out[static_cast<std::size_t>(i) * 2]) > 1e-4f) last = i;
            return last / static_cast<float>(kRate);
        };
        const float normal = lasts(60), octave = lasts(72);
        char text[128];
        std::snprintf(text, sizeof text, "sampler: 0,5 s dura %.3f s; uma oitava acima, %.3f s", normal, octave);
        check(std::fabs(normal - 0.5f) < 0.01f && std::fabs(octave - 0.25f) < 0.01f, text);
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Sampler;
        e.setChannel(0, c);
        e.trigger(0, 60, 1, 1);
        check(peakOf(render(e, 4800, 256)) == 0 && e.activeVoices() == 0, "sampler sem arquivo fica em silêncio");
        e.setSample(0, tone);
        e.trigger(0, 60, 1, 1);
        render(e, 4800, 256);
        const bool stereo = e.activeVoices() == 1;
        auto other = std::make_shared<SampleData>(*tone);
        e.setSample(0, other); // troca no meio da nota
        render(e, 4800, 256);
        e.collectGarbage();
        e.trigger(0, 60, 1, 1);
        const auto out = render(e, 4800, 256);
        float l = 0, r = 0;
        for (std::size_t i = 0; i < out.size(); i += 2) { l = std::max(l, std::fabs(out[i])); r = std::max(r, std::fabs(out[i + 1])); }
        check(stereo && l > r * 1.5f && tone.use_count() == 1, "sampler estéreo; trocar o arquivo no meio da nota libera o antigo");
        e.clearChannel(0);
        e.trigger(0, 60, 1, 1);
        check(peakOf(render(e, 4800, 256)) < 0.05f && e.activeVoices() == 0, "canal removido para de soar");
    }
    { // cada efeito muda o som e continua estável
        for (int fx = 0; fx < kEffectTypes; ++fx) {
            const auto type = static_cast<EffectType>(fx);
            Engine dry(kRate), wet(kRate);
            loadDemo(dry);
            loadDemo(wet);
            auto effect = makeEffect(type);
            if (type == EffectType::Filter) effect->setParam(1, 500);
            if (type == EffectType::Limiter) effect->setParam(1, -18);
            wet.setEffect(1, 0, std::move(effect)); // no insert do bumbo, antes do limiter do Master
            dry.play();
            wet.play();
            const auto a = render(dry, kRate * 2, 256), b = render(wet, kRate * 2, 256);
            check(allFinite(b) && peakOf(b) <= 1.0f && a != b && wet.takePeak(1) < 4.0f, effectInfo(type).name);
        }
    }
    { // todos os parâmetros no mínimo e no máximo, mudando enquanto toca
        bool stable = true;
        for (int fx = 0; fx < kEffectTypes; ++fx) {
            const auto type = static_cast<EffectType>(fx);
            Engine e(kRate);
            loadDemo(e);
            e.setEffect(1, 0, makeEffect(type));
            e.play();
            for (int extreme = 0; extreme < 2; ++extreme)
                for (int p = 0; p < effectInfo(type).count; ++p) {
                    const auto& info = effectInfo(type).params[p];
                    e.setEffectParam(1, 0, p, extreme ? info.max : info.min);
                    const auto out = render(e, kRate / 4, 256);
                    const float peak = e.takePeak(1);
                    if (!allFinite(out) || !std::isfinite(peak) || peak > 20) {
                        std::printf("      instável: %s, %s = %g, pico %g\n", effectInfo(type).name, info.key,
                                    extreme ? info.max : info.min, peak);
                        stable = false;
                    }
                }
        }
        check(stable, "todos os parâmetros nos extremos continuam estáveis");
    }
    { // ajustar o reverb não corta o rabo dele
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Snare;
        c.insert = 1;
        e.setChannel(0, c);
        auto reverb = makeEffect(EffectType::Reverb);
        reverb->setParam(0, 4);
        reverb->setParam(1, 1);
        e.setEffect(1, 0, std::move(reverb));
        e.trigger(0, 60, 1, 0.1f);
        render(e, kRate / 2, 256);
        e.setEffectParam(1, 0, 0, 5);
        e.setEffectParam(1, 0, 1, 0.8f);
        render(e, kRate / 10, 256);
        const float tail = peakOf(render(e, kRate / 10, 256));
        check(tail > 0.002f, "ajustar o reverb enquanto soa mantém o rabo");
    }
    { // o delay segue o andamento
        auto echoAt = [](Engine& e) {
            e.trigger(0, 60, 1, 0.01f);
            const auto out = render(e, kRate, 256);
            for (int i = 4800; i < kRate; ++i) // depois do som seco do chimbal (60 ms)
                if (std::fabs(out[static_cast<std::size_t>(i) * 2]) > 0.01f) return i;
            return -1;
        };
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Hat;
        c.insert = 1;
        e.setChannel(0, c);
        e.setTempo(120);
        auto delay = makeEffect(EffectType::Delay);
        delay->setParam(0, 2); // 2 passos
        delay->setParam(1, 0);
        delay->setParam(2, 1);
        e.setEffect(1, 0, std::move(delay));
        const int slow = echoAt(e);
        e.setTempo(150);
        render(e, kRate, 256);
        const int fast = echoAt(e);
        char text[128];
        std::snprintf(text, sizeof text, "eco em %d amostras a 120 BPM e %d a 150 BPM (esperado 12000 e 9600)", slow, fast);
        check(std::abs(slow - 12000) < 40 && std::abs(fast - 9600) < 40, text);
    }
    { // desligar um efeito devolve o som original; mudar a ordem não recria nada
        Engine dry(kRate), off(kRate);
        loadDemo(dry);
        loadDemo(off);
        off.setEffect(1, 0, makeEffect(EffectType::Distortion));
        off.setEffectBypass(1, 0, true);
        dry.play();
        off.play();
        check(render(dry, kRate, 256) == render(off, kRate, 256), "efeito desligado não muda o som");

        auto chain = [](bool moved) {
            Engine e(kRate);
            loadDemo(e);
            e.setEffect(1, 0, makeEffect(EffectType::Distortion));
            auto filter = makeEffect(EffectType::Filter);
            filter->setParam(1, 300);
            e.setEffect(1, 1, std::move(filter));
            if (moved) e.moveEffect(1, 1, 0);
            e.play();
            return render(e, kRate, 256);
        };
        check(chain(false) != chain(true), "trocar a ordem dos efeitos muda o som");
    }
    { // o resultado não depende do tamanho do buffer da placa de som
        Engine a(kRate), b(kRate), c(kRate);
        auto noise = std::make_shared<SampleData>();
        Noise source;
        for (int i = 0; i < 30000; ++i) noise->left.push_back(source.next() * 0.2f);
        noise->right = noise->left;
        for (Engine* e : {&a, &b, &c}) {
            loadDemo(*e);
            Channel extra;
            extra.type = Instrument::FM;
            e->setChannel(1, extra);
            extra.type = Instrument::Pluck;
            e->setChannel(2, extra);
            extra.type = Instrument::Sampler;
            e->setChannel(3, extra);
            e->setSample(3, noise);
            e->setEffect(1, 0, makeEffect(EffectType::Phaser));
            e->setEffect(3, 0, makeEffect(EffectType::Flanger));
            e->setEffect(5, 0, makeEffect(EffectType::Filter));
            e->play();
        }
        const auto x = render(a, kRate * 4, 64), y = render(b, kRate * 4, 512), z = render(c, kRate * 4, 137);
        float worst = 0;
        for (std::size_t i = 0; i < x.size(); ++i)
            worst = std::max({worst, std::fabs(x[i] - y[i]), std::fabs(x[i] - z[i])});
        char text[96];
        std::snprintf(text, sizeof text, "mesmo áudio com buffers de 64, 137 e 512 (diferença máx. %g)", worst);
        check(worst < 1e-3f, text);
    }
    { // a nota começa na amostra certa
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Hat;
        e.setChannel(0, c);
        auto s = std::make_unique<Sequence>();
        s->notes.push_back({4, 1, 0, 60, 1});
        e.setSequence(std::move(s));
        e.setTempo(120); // 6000 amostras por passo
        e.play();
        const auto out = render(e, 30000, 512);
        int first = -1;
        for (int i = 0; i < 30000; ++i)
            if (out[i * 2] != 0) { first = i; break; }
        char text[96];
        std::snprintf(text, sizeof text, "nota do passo 4 começa na amostra %d (esperado 24000)", first);
        check(std::abs(first - 24000) <= 2, text);
    }
    { // pular para um ponto: a próxima nota toca na hora certa
        Engine e(kRate);
        Channel c;
        c.type = Instrument::Hat;
        e.setChannel(0, c);
        auto s = std::make_unique<Sequence>();
        s->notes.push_back({0, 1, 0, 60, 1});
        s->notes.push_back({8, 1, 0, 60, 1});
        s->notes.push_back({10, 1, 0, 60, 1, true}); // silenciada
        e.setSequence(std::move(s));
        e.setTempo(120);
        e.seek(6);
        e.play();
        const auto out = render(e, 36000, 512);
        int first = -1;
        for (int i = 0; i < 36000; ++i)
            if (out[i * 2] != 0) { first = i; break; }
        check(std::abs(first - 12000) <= 2, "seek para o passo 6: a nota do passo 8 toca 2 passos depois");
        float late = 0;
        for (int i = 23000; i < 36000; ++i) late = std::max(late, std::fabs(out[i * 2]));
        check(late < 1e-4f, "nota silenciada não toca");
    }
    { // muitas notas ao mesmo tempo: rouba vozes sem estourar
        Engine e(kRate);
        e.setChannel(0, Channel{});
        for (int i = 0; i < 200; ++i) e.trigger(0, 36 + i % 48, 1, 1);
        const auto out = render(e, 4800, 256);
        check(allFinite(out) && peakOf(out) <= 1.0f && e.activeVoices() <= kVoices, "200 notas simultâneas ficam em 128 vozes, sem clipar");
    }
    { // process() não aloca nem libera memória, mesmo trocando sequência e efeitos
        Engine e(kRate);
        loadDemo(e);
        e.play();
        std::vector<float> l(256), r(256);
        e.process(l.data(), r.data(), 256);
        e.setSequence(std::make_unique<Sequence>());
        e.setEffect(2, 0, makeEffect(EffectType::Delay));
        loadDemo(e);
        for (int fx = 0; fx < 10; ++fx) e.setEffect(3, fx, makeEffect(static_cast<EffectType>(fx)));
        e.setEffectParam(3, 0, 0, 5);
        e.setEffectParam(3, 1, 0, 8);
        e.setEffectBypass(3, 2, true);
        e.moveEffect(3, 0, 9);
        e.setTempo(90);
        auto first = std::make_shared<SampleData>();
        first->left.assign(48000, 0.1f);
        first->right = first->left;
        Channel extra;
        extra.type = Instrument::Pluck;
        e.setChannel(6, extra);
        extra.type = Instrument::Sampler;
        e.setChannel(7, extra);
        e.setSample(7, first);
        e.trigger(6, 48, 1, 1);
        e.trigger(7, 60, 1, 1);
        e.process(l.data(), r.data(), 256);
        e.setSample(7, std::make_shared<SampleData>(*first));
        e.clearChannel(6);
        {
            Routing r;
            r.route(1, {{5}}).route(2, {{0}, {7, 0.5f, true}});
            r.keys.push_back({7, 0, 1});
            e.setEffect(7, 0, std::make_unique<Late>(64));
            e.setRouting(r);
            e.setEq(2, {{{4, 100}, {-3, 900}, {2, 7000}}});
        }
        e.setMetronome(true);
        e.play();
        counting = true;
        for (int i = 0; i < 2000; ++i) e.process(l.data(), r.data(), 256);
        counting = false;
        char text[96];
        std::snprintf(text, sizeof text, "zero alocações dentro de process() (contadas: %d)", allocations.load());
        check(allocations == 0, text);
        e.collectGarbage();
    }
    { // o pitch geral (a tecla) também muda a bateria
        bool all = true;
        for (const auto type : {Instrument::Kick, Instrument::Snare, Instrument::Hat, Instrument::Clap}) {
            auto hit = [type](int key) {
                Engine e(kRate);
                Channel c;
                c.type = type;
                e.setChannel(0, c);
                e.trigger(0, key, 0.8f, 0.25f);
                return render(e, kRate / 4, 256);
            };
            all = all && hit(60) != hit(63);
        }
        check(all, "bumbo, caixa, chimbal e palma mudam de altura com a tecla");
    }
    { // metrônomo
        auto run = [](bool metronome, bool playing, int block) {
            Engine e(kRate);
            auto empty = std::make_unique<Sequence>();
            empty->length = 32;
            e.setSequence(std::move(empty));
            e.setTempo(120);
            e.setMetronome(metronome);
            if (playing) e.play();
            return render(e, kRate * 2, block); // 4 tempos de 24000 amostras
        };
        const auto on = run(true, true, 256);
        auto peakAt = [&](int from, int length) {
            float p = 0;
            for (int i = from; i < from + length; ++i) p = std::max(p, std::fabs(on[static_cast<std::size_t>(i) * 2]));
            return p;
        };
        bool beats = true;
        for (int b = 0; b < 4; ++b) beats = beats && peakAt(b * 24000, 200) > 0.1f && peakAt(b * 24000 + 12000, 200) < 0.001f;
        check(beats, "metrônomo: um clique em cada tempo");
        auto crossings = [&](int from) {
            int n = 0;
            for (int i = from + 1; i < from + 480; ++i) n += (on[(i - 1) * 2] < 0) != (on[i * 2] < 0);
            return n;
        };
        check(crossings(0) > crossings(24000) + 3, "metrônomo: o começo do compasso é mais agudo");
        check(on == run(true, true, 97), "metrônomo: igual com qualquer tamanho de buffer");
        check(peakOf(run(false, true, 256)) == 0 && peakOf(run(true, false, 256)) == 0,
              "metrônomo: mudo quando desligado ou parado");
    }
    { // desempenho com o mixer cheio
        Engine e(kRate);
        loadDemo(e);
        for (int i = 0; i < 13; ++i) {
            e.setEffect(i, 0, makeEffect(EffectType::Reverb));
            e.setEffect(i, 1, makeEffect(EffectType::Delay));
            e.setEffect(i, 2, makeEffect(EffectType::Chorus));
            e.setEffect(i, 3, makeEffect(EffectType::Phaser));
            e.setEq(i, {{{3, 150}, {-2, 1000}, {3, 6000}}});
        }
        e.play();
        std::vector<float> l(256), r(256);
        const int blocks = kRate * 20 / 256;
        const auto began = std::chrono::steady_clock::now();
        for (int i = 0; i < blocks; ++i) e.process(l.data(), r.data(), 256);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        std::printf("      desempenho: 13 reverbs, delays, chorus, phasers e EQ rodam a %.0fx o tempo real (1 núcleo)\n", 20.0 / took);
    }
    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
