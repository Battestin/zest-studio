// O mixer do motor: ligações, atrasos, equalizador, entradas e saídas da placa.
// O som dos testes entra pela placa: assim ele é exatamente o que se quer medir.

namespace {

/** Um motor com um som conhecido entrando pelo canal 0 (esquerda) e 1 (direita) da placa. */
struct Desk {
    std::unique_ptr<Engine> engine = std::make_unique<Engine>(static_cast<float>(kRate));
    Engine& e = *engine;
    std::function<float(int)> left, right; // por amostra, desde o começo
    int at = 0;

    explicit Desk(std::function<float(int)> sound) : left(sound), right(std::move(sound)) {}
    /** Tudo o que saiu, um lado por vez. */
    std::pair<std::vector<float>, std::vector<float>> run(int frames, int block = 256) {
        std::pair<std::vector<float>, std::vector<float>> out;
        std::vector<float> inL(block), inR(block), l(block), r(block);
        for (int done = 0; done < frames; done += block) {
            const int n = std::min(block, frames - done);
            for (int i = 0; i < n; ++i, ++at) inL[i] = left(at), inR[i] = right(at);
            const float* in[2] = {inL.data(), inR.data()};
            e.hear(in, 2);
            e.process(l.data(), r.data(), n);
            out.first.insert(out.first.end(), l.begin(), l.begin() + n);
            out.second.insert(out.second.end(), r.begin(), r.begin() + n);
        }
        return out;
    }
};
float click(int i) { return i == 0 ? 0.5f : 0.0f; }
std::function<float(int)> tone(float hertz, float level = 0.1f) {
    return [=](int i) { return level * std::sin(2 * kPi * hertz * static_cast<float>(i) / kRate); };
}
/** Onde estão os estalos. */
std::vector<int> clicks(const std::vector<float>& sound, float over = 0.02f) {
    std::vector<int> found;
    for (std::size_t i = 0; i < sound.size(); ++i)
        if (std::fabs(sound[i]) > over) found.push_back(static_cast<int>(i));
    return found;
}
/** O nível de um tom, em dB, na segunda metade do trecho. */
float level(const std::vector<float>& sound) {
    double sum = 0;
    const std::size_t from = sound.size() / 2;
    for (std::size_t i = from; i < sound.size(); ++i) sum += static_cast<double>(sound[i]) * sound[i];
    return static_cast<float>(10 * std::log10(sum / static_cast<double>(sound.size() - from) + 1e-20));
}
/** Guarda tudo o que recebe. */
class Tape final : public Tap {
public:
    void push(const float* l, const float* r, int frames) override {
        left.insert(left.end(), l, l + frames);
        right.insert(right.end(), r, r + frames);
    }
    std::vector<float> left, right;
};
class Gain final : public Effect {
public:
    explicit Gain(float by) : Effect(EffectType::Limiter), by_(by) {}
    void prepare(float) override {}
    void process(float* l, float* r, int frames) override {
        for (int i = 0; i < frames; ++i) l[i] *= by_, r[i] *= by_;
    }

private:
    float by_;
};

void testLinks() {
    Routing r;
    check(r.links.size() == kInserts - 1 && r.find(1, 0) != nullptr && r.find(kInserts - 1, 0) != nullptr && r.find(1, 2) == nullptr,
          "ligações: no começo todos os inserts vão para o Master");
    r.route(3, {{0}, {8, 0.5f}, {9, 0}});
    Routing other;
    check(r.find(3, 8)->level == 0.5f && r.find(2, 0) != nullptr && r.find(4, 0) != nullptr && !(r == other) && r.route(3, {{0}}) == other,
          "ligações: trocar as de um insert não mexe nas dos outros");
    r.route(1, {{2}}).route(2, {{3}});
    r.keys.push_back({7, 0, 3}); // o 3 comanda um plugin do 7
    const auto up = feeders(r, 7);
    check(up[1] && up[2] && up[3] && up[7] && !up[4] && !up[0] && wouldLoop(r, 7, 1) && !wouldLoop(r, 7, 4),
          "ligações: quem alimenta um insert, inclusive comandando um plugin");
    std::vector<int> order;
    const auto place = [&](int insert) { return std::find(order.begin(), order.end(), insert) - order.begin(); };
    check(routingOrder(r, order) && order.size() == kStrips && place(1) < place(2) && place(2) < place(3) && place(3) < place(7)
              && order[kStrips - 2] == 0 && order[kStrips - 1] == kCurrent,
          "ligações: quem alimenta é processado antes; o Master e o Atual no fim");
    // muitas ligações de um canal só, e uma cadeia de 500
    Desk many(tone(500));
    std::vector<Route> all;
    for (int i = 2; i < 42; ++i) all.push_back({i, 0.025f});
    Routing wide;
    wide.route(1, all);
    many.e.setInput(1, 0, 1, true);
    many.e.setRouting(wide);
    check(std::fabs(level(many.run(9600).first) - (-23.01f)) < 0.1f, "ligações: um canal manda para outros 40, cada um com o seu volume");
    Routing chain;
    for (int i = 1; i < kInserts - 1; ++i) chain.route(i, {{i + 1}});
    many.e.setRouting(chain);
    many.run(4800);
    check(std::fabs(level(many.run(9600).first) - (-23.01f)) < 0.1f, "ligações: 500 canais em cadeia, sem perder nada");
    Routing cut;
    cut.route(1, {});
    many.e.setRouting(cut);
    many.run(4800);
    check(peakOf(many.run(4800).first) == 0, "ligações: sem nenhuma, o canal não sai em lugar nenhum");
}

void testDelays() {
    const auto two = [](std::function<void(Engine&)> set, int block = 256) {
        Desk d([](int i) { return click(i); });
        d.e.setInput(1, 0, 0, true); // o mesmo estalo em dois canais; o segundo mais baixo
        d.e.setInput(2, 0, 0, true);
        d.e.setInsert(2, 0.5f, 0);
        set(d.e);
        return clicks(d.run(60000, block).first);
    };
    using Places = std::vector<int>;
    check(two([](Engine&) {}) == Places{0}, "atraso: sem nada, os dois canais chegam juntos");
    check(two([](Engine& e) { e.setDelay(1, 480); }) == Places{0, 480}, "atraso manual: positivo atrasa só o canal");
    check(two([](Engine& e) { e.setDelay(1, -480); }) == Places{0, 480} && two([](Engine& e) { e.setDelay(1, -480); }, 97) == Places{0, 480},
          "atraso manual: negativo atrasa todos os outros");
    check(two([](Engine& e) { e.setEffect(1, 0, std::make_unique<Late>(9000)); }) == Places{9000}, "compensação: um plugin que atrasa 9000 amostras");
    check(two([](Engine& e) {
              e.setEffect(1, 0, std::make_unique<Late>(300));
              e.setCompensation(false);
          }) == Places{0, 300},
          "compensação desligada: cada um chega na sua hora");
    check(two([](Engine& e) {
              e.setEffect(1, 0, std::make_unique<Late>(300));
              e.setDelay(2, 50);
          }) == Places{300, 350},
          "atraso manual soma-se à compensação");
    check(two([](Engine& e) {
              e.setEffect(1, 24, std::make_unique<Late>(300));
              e.setEffectsOn(1, false);
          }) == Places{0},
          "atraso: com os efeitos do canal desligados, ninguém espera");
    check(two([](Engine& e) {
              e.setEffect(1, 0, std::make_unique<Late>(300));
              e.setDelay(2, 0, LatencyBypass::Always);
          }) == Places{0, 300},
          "compensação ignorada num canal");
    const auto live = [&](bool recording) {
        return two([=](Engine& e) {
            e.setEffect(1, 0, std::make_unique<Late>(300));
            e.setDelay(2, 0, LatencyBypass::Live);
            auto s = std::make_unique<Sequence>();
            s->length = 64;
            e.setSequence(std::move(s));
            e.setRecording(recording);
            e.play();
        });
    };
    check(live(false) == Places{300} && live(true) == Places{0, 300}, "compensação ignorada só ao gravar");
    {
        Desk d([](int i) { return click(i % 4000); });
        d.e.setInput(1, 0, 0, true);
        d.e.setInput(2, 0, 0, true);
        d.run(8000);
        d.e.setEffect(1, 3, std::make_unique<Late>(100));
        d.e.setEffectMix(1, 3, 0.5f);
        d.run(4000);
        check(d.e.latencyOf(1) == 100 && d.e.latencyOf(2) == 0 && clicks(d.run(4000).first) == Places{100}, "mistura: o som de antes espera o efeito");
        d.e.moveEffect(1, 3, 0);
        d.e.setEffect(1, 0, nullptr);
        d.run(4000);
        check(d.e.latencyOf(1) == 0 && clicks(d.run(4000).first) == Places{0}, "atraso: tirado o efeito, volta ao que era");
    }
    { // um plugin que muda de atraso sozinho
        class Moody final : public Effect {
        public:
            Moody() : Effect(EffectType::Limiter) {}
            void prepare(float) override {}
            void process(float*, float*, int) override {}
            int latency() const override { return now; }
            int now = 0;
        };
        Desk d([](int i) { return click(i); });
        auto moody = std::make_unique<Moody>();
        auto* seen = moody.get();
        d.e.setInput(1, 0, 0, true);
        d.e.setInput(2, 0, 0, true);
        d.e.setEffect(1, 0, std::move(moody));
        seen->now = 64;
        d.e.collectGarbage();
        check(clicks(d.run(4800).first) == Places{0, 64}, "atraso: a compensação acompanha um plugin que muda sozinho");
    }
}

void testEq() {
    const auto heard = [](const EqCurve& eq, float hertz) {
        Desk d(tone(hertz, 0.02f));
        d.e.setInput(1, 0, 1, true);
        d.e.setEq(1, eq);
        return level(d.run(24000).first) - level(std::vector<float>(24000, 0.02f / std::sqrt(2.0f)));
    };
    const EqCurve eq{{{9, 90, 0.27f}, {-12, 1500, 0.5f}, {6, 8000, 0.1f}}};
    float worst = 0;
    for (const float hertz : {30.0f, 90.0f, 200.0f, 700.0f, 1500.0f, 1700.0f, 4000.0f, 8000.0f, 15000.0f})
        worst = std::max(worst, std::fabs(heard(eq, hertz) - eqLevel(eq, hertz)));
    check(worst < 0.1f, "equalizador: o som bate com a curva desenhada");
    check(std::fabs(eqLevel(eq, 20) - 9) < 0.7f && std::fabs(eqLevel({{{0, 90}, {-12, 1500}, {0, 8000}}}, 1500) + 12) < 0.01f && eqLevel(flatEq(), 100) == 0,
          "equalizador: cada faixa chega ao ganho pedido");
    check(std::fabs(eqFrequency(0) - 10) < 0.01f && std::fabs(eqFrequency(1) - 16000) < 1 && std::fabs(eqFrequency(eqTurn(1500)) - 1500) < 0.5f,
          "equalizador: a lei do botão de frequência vai de 10 a 16000 Hz");
    // os valores que a versão antiga usava continuam soando igual
    FineBiquad old, now;
    old.set(FineBiquad::Type::Peak, kRate, 1000, 0.8f, 6);
    setBand(now, 1, {6, 1000, std::log(0.8f / 0.097f) / 6.8f}, kRate);
    FineBiquad oldLow, nowLow;
    oldLow.set(FineBiquad::Type::LowShelf, kRate, 150, 0.70710678f, -9);
    setBand(nowLow, 0, {-9, 150, 0.88f / 1.87f}, kRate);
    check(std::fabs(old.b0 - now.b0) < 1e-5f && std::fabs(old.a2 - now.a2) < 1e-5f && std::fabs(oldLow.b0 - nowLow.b0) < 1e-5f && std::fabs(oldLow.b2 - nowLow.b2) < 1e-5f,
          "equalizador: dá para repetir exatamente o de antes");
    // girar os botões tocando não estala
    Desk d(tone(200, 0.2f));
    d.e.setInput(1, 0, 1, true);
    d.run(4800);
    float jump = 0, last = 0;
    bool first = true;
    for (int turn = 0; turn < 40; ++turn) {
        d.e.setEq(1, {{{turn % 2 ? 9.0f : -9.0f, turn % 3 ? 90.0f : 900.0f}, {0, 1500}, {0, 8000}}});
        for (const float x : d.run(480).first) {
            if (!std::exchange(first, false)) jump = std::max(jump, std::fabs(x - last));
            last = x;
        }
    }
    check(jump < 0.2f * 2 * kPi * 200 / kRate * 6, "equalizador: girar os botões não estala");
    d.e.setEq(1, flatEq());
    d.run(24000);
    check(std::fabs(level(d.run(9600).first) - 20 * std::log10(0.2f / std::sqrt(2.0f))) < 0.01f, "equalizador: de volta ao zero, o som volta inteiro");
}

void testOutputsAndCurrent() {
    Desk d([](int) { return 0.4f; });
    d.right = [](int) { return 0.2f; };
    d.e.setInput(1, 0, 1, true);
    d.e.setCurrent(1);
    d.e.setInsert(1, 0.5f, 0);
    d.run(9600);
    d.e.takePeaks(1);
    d.e.takePeaks(0);
    d.e.takePeaks(kCurrent);
    d.run(960);
    const auto one = d.e.takePeaks(1), master = d.e.takePeaks(0), current = d.e.takePeaks(kCurrent);
    check(std::fabs(one.left - 0.2f) < 0.001f && std::fabs(one.right - 0.1f) < 0.001f && std::fabs(master.left - 0.2f) < 0.001f,
          "medidores: um valor de cada lado, depois do fader");
    check(std::fabs(current.left - 0.2f) < 0.001f && std::fabs(current.right - 0.1f) < 0.001f, "o Atual ouve o canal escolhido");
    d.e.setEffect(kCurrent, 0, std::make_unique<Gain>(2.0f));
    const auto out = d.run(960).first;
    check(std::fabs(d.e.takePeaks(kCurrent).left - 0.4f) < 0.001f && std::fabs(out.back() - 0.2f) < 0.001f, "o Atual tem efeitos, e não soa na saída");
    d.e.setCurrent(-1);
    d.run(960);
    d.e.takePeaks(kCurrent);
    d.run(960);
    check(d.e.takePeaks(kCurrent).left == 0, "o Atual sem canal fica em silêncio");

    // um canal direto num par de saídas da placa
    std::vector<float> l(512), r(512), l2(512), r2(512), in(512, 0.3f);
    const float* ins[1] = {in.data()};
    float* outs[4] = {nullptr, nullptr, l2.data(), r2.data()};
    Engine e(kRate);
    e.setInput(1, 0, 0, true);
    e.setInput(2, 0, 0, true);
    e.setDevice(2, 1);
    Routing alone;
    alone.route(2, {});
    e.setRouting(alone);
    const auto play = [&] {
        std::fill(l2.begin(), l2.end(), 0.0f);
        std::fill(r2.begin(), r2.end(), 0.0f);
        e.hear(ins, 1);
        e.playTo(outs, 2);
        e.process(l.data(), r.data(), 512);
    };
    play();
    check(std::fabs(l[500] - 0.3f) < 0.001f && std::fabs(l2[500] - 0.3f) < 0.001f && std::fabs(r2[500] - 0.3f) < 0.001f, "saídas da placa: um canal sai direto no segundo par");
    e.setDevice(2, 0);
    e.setDevice(0, 1);
    play();
    check(std::fabs(l[500] - 0.3f) < 0.001f && std::fabs(l2[500] - 0.3f) < 0.001f, "saídas da placa: o Master também pode mudar de par");
    e.setInsert(2, 4, 0);
    in.assign(512, 0.9f);
    e.takeLimit();
    for (int i = 0; i < 10; ++i) play();
    check(peakOf(l) <= 0.981f, "saídas da placa: a proteção vale em cada par");
    check(e.takeLimit() < 0.5f && e.takeLimit() == 1, "a proteção diz quanto precisou abaixar o som");
    std::vector<float> only(512);
    e.setDevice(2, 1); // e a placa só tem um par agora: nada se perde na memória
    e.hear(ins, 1);
    e.process(l.data(), r.data(), 512);
    check(allFinite(l), "saídas da placa: um par que sumiu é ignorado");

    // direto na placa, um canal pode esperar pelos plugins dos outros ou sair na hora
    for (const bool together : {true, false}) {
        Engine two(kRate);
        two.setInput(1, 0, 0, true);
        two.setRouting(Routing().route(1, {}));
        two.setDevice(1, 1, together);
        two.setEffect(0, 0, std::make_unique<Late>(256));
        two.flush();
        in.assign(512, 0.3f);
        l2.assign(512, 0.0f);
        r2.assign(512, 0.0f);
        two.hear(ins, 1);
        two.playTo(outs, 2);
        two.process(l.data(), r.data(), 512);
        check((l2[100] == 0) == together && std::fabs(l2[400] - 0.3f) < 0.001f, together ? "saída da placa: espera pelo Master" : "saída da placa: sai sem esperar");
    }
}

void testPickups() {
    const auto taken = [](Pickup where, bool heard, bool muted) {
        Desk d([](int) { return 0.1f; });
        Tape tape;
        d.e.setInput(1, 0, 1, heard);
        d.e.setEffect(1, 0, std::make_unique<Gain>(2.0f));
        d.e.setEq(1, {{{6, 200, 0.47f}, {0, 1500}, {0, 8000}}}); // no som parado (0 Hz), +6 dB
        d.e.setInsert(1, 0.5f, 0);
        d.e.setMute(1, muted);
        d.e.setInput(2, 0, 1, true); // e o 2 manda para o 1
        Routing r;
        r.route(2, {{1}});
        d.e.setRouting(r);
        d.e.record(1, &tape, where, true);
        d.run(24000);
        d.e.record(1, nullptr);
        d.run(256);
        return tape.left.back();
    };
    const float up = std::pow(10.0f, 6.0f / 20);
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    check(near(taken(Pickup::Input, true, false), 0.1f) && near(taken(Pickup::Mixed, true, false), 0.2f) && near(taken(Pickup::Effects, true, false), 0.4f)
              && near(taken(Pickup::Eq, true, false), 0.4f * up) && near(taken(Pickup::Fader, true, true), 0.2f * up)
              && near(taken(Pickup::Track, true, false), 0.2f * up) && near(taken(Pickup::Track, true, true), 0),
          "gravar um canal: cada ponto do caminho dele");
    check(near(taken(Pickup::Input, false, false), 0.1f) && near(taken(Pickup::Mixed, false, false), 0.2f) && near(taken(Pickup::Effects, false, false), 0.2f + 0.1f),
          "gravar um canal: a entrada que não se ouve entra assim mesmo, sem os efeitos");
    // só enquanto a música anda, e vários canais ao mesmo tempo
    Desk d(tone(300));
    Tape one, two;
    auto s = std::make_unique<Sequence>();
    s->length = 64;
    d.e.setSequence(std::move(s));
    d.e.setInput(1, 0, 1, true);
    d.e.record(1, &one, Pickup::Eq);
    d.e.record(9, &two, Pickup::Track);
    d.run(1000);
    const bool waited = one.left.empty() && two.left.empty();
    d.e.play();
    d.run(1000, 97);
    check(waited && one.left.size() == 1000 && two.left.size() == 1000 && peakOf(one.left) > 0.09f && peakOf(two.left) == 0,
          "gravar canais: começam com a música, e o que está em silêncio grava silêncio");
}

void testStripAutomation() {
    // cada controle do canal, movido por uma linha parada num valor
    const auto moved = [](int slot, int param, float value, std::function<void(Desk&)> set = {}, Scale scale = Scale::Value) {
        Desk d([](int) { return 0.1f; });
        d.right = [](int) { return 0.05f; };
        d.e.setInput(1, 0, 1, true);
        Routing r;
        r.route(1, {{0}, {2, 0}});
        r.route(2, {});
        d.e.setRouting(r);
        d.e.setDevice(2, 1);
        if (set) set(d);
        auto s = std::make_unique<Sequence>();
        s->length = 64;
        s->automation.push_back({1, slot, param, 0, {{0, value}, {64, value}}});
        s->automation[0].scale = scale;
        d.e.setSequence(std::move(s));
        d.run(256);
        d.e.play();
        d.run(24000);
        d.e.takePeaks(1);
        d.e.takePeaks(2);
        d.run(512);
        const auto here = d.e.takePeaks(1), there = d.e.takePeaks(2);
        return std::array<float, 3>{here.left, here.right, there.left};
    };
    const auto is = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    check(is(moved(-1, kStripVolume, 0.5f)[0], 0.05f) && moved(-1, kStripPan, 1)[0] < 0.001f, "automação do canal: volume e panorama");
    check(is(moved(-1, kStripSeparation, 1)[0], 0.075f) && moved(-1, kStripOn, 0)[0] < 0.001f, "automação do canal: separação e mudo");
    check(is(moved(-1, kStripRoute + 2, 0.5f)[2], 0.05f), "automação do canal: o volume de uma ligação");
    check(is(moved(-1, kStripEqGain, 6)[0], 0.1f * std::pow(10.0f, 0.3f)), "automação do canal: o ganho de uma faixa do equalizador");
    check(is(moved(-1, kStripVolume, 1.25f, {}, Scale::Volume)[0], 0.19033f) && is(moved(-1, kStripRoute + 2, 1, {}, Scale::Volume)[2], 0.1f),
          "automação do canal: o volume pela posição do botão");
    const auto shelf = [](Desk& d) { d.e.setEq(1, {{{12, 90}, {0, 1500}, {0, 8000}}}); };
    check(is(moved(-1, kStripEqFrequency, 0, shelf, Scale::EqFrequency)[0], 0.1f * std::pow(10.0f, 0.6f)), "automação do canal: a frequência pela posição do botão");
    const auto louder = [](Desk& d) { d.e.setEffect(1, 7, std::make_unique<Gain>(3.0f)); };
    check(is(moved(7, kSlotMix, 0.5f, louder)[0], 0.2f) && is(moved(7, kSlotOn, 0, louder)[0], 0.1f) && is(moved(7, kSlotOn, 1, louder)[0], 0.3f),
          "automação de um efeito: a mistura e o botão dele");

    // a automação espera junto com o som que os plugins atrasam
    const auto cut = [](bool together) {
        Desk d([](int) { return 0.1f; });
        d.e.setInput(1, 0, 0, true);
        d.e.setEffect(1, 0, std::make_unique<Late>(4800));
        d.e.setLateAutomation(together);
        auto s = std::make_unique<Sequence>();
        s->length = 64;
        s->automation.push_back({1, -1, 0, 1, {{0, 1}, {2, 1}, {2, 0}, {64, 0}}}); // corta no passo 2: 12000 amostras a 120 BPM
        d.e.setTempo(120);
        d.e.setSequence(std::move(s));
        d.e.play();
        const auto out = d.run(24000).first;
        int last = 0;
        for (std::size_t i = 0; i < out.size(); ++i)
            if (out[i] > 0.05f) last = static_cast<int>(i);
        return last;
    };
    check(std::abs(cut(true) - 16800) < 400 && std::abs(cut(false) - 12000) < 400, "automação: espera o som atrasado pelos plugins, se pedido");
}

void testQuietStrips() {
    // canais fora de uso não custam nada, e voltam sem sujeira
    Desk d(tone(400, 0.2f));
    d.e.setInput(1, 0, 1, true);
    d.run(960);
    d.e.setInput(1, -1, -1, false);
    d.run(960);
    check(peakOf(d.run(960).first) == 0, "um canal que para de ouvir a placa cala");
    d.e.setInput(1, 0, 1, true);
    check(allFinite(d.run(960).first) && std::fabs(level(d.run(9600).first) - 20 * std::log10(0.2f / std::sqrt(2.0f))) < 0.05f, "e volta inteiro depois");
    Engine e(kRate);
    e.setChannel(0, onInsert(Instrument::Synth, 5));
    e.noteOn(0, 60, 0.8f);
    render(e, 4800, 256);
    bool sounding = true;
    for (int insert : {17, 499, 3, 500, 5}) { // o canal passeia pelo mixer com a nota soando
        e.setChannel(0, onInsert(Instrument::Synth, insert));
        render(e, 256, 256);
        e.takePeak(insert);
        const auto out = render(e, 2400, 256);
        sounding = sounding && peakOf(out) > 0.01f && e.takePeak(insert) > 0.01f && allFinite(out);
    }
    check(sounding, "um canal muda de insert tocando, até o 500");
    int refused = 0;
    refused += !e.setInsert(kStrips, 1, 0);
    refused += !e.setEffect(0, kSlots, makeEffect(EffectType::Reverb));
    refused += !e.setDelay(-1, 3);
    refused += !e.setRouteLevel(3, 77, 1);
    refused += !e.setCurrent(kInserts);
    check(refused == 5, "números fora do mixer são recusados");
}

void testStripMixer() {
    testLinks();
    testDelays();
    testEq();
    testOutputsAndCurrent();
    testPickups();
    testStripAutomation();
    testQuietStrips();
}

} // namespace
