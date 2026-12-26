#include "ToolWindow.hpp"

using theme::utf8;

namespace {

using Head = parts::Section::Head;

// ---------------- sorteios ----------------

bool chance(juce::Random& dice, float of) { return dice.nextFloat() < of; }
float between(juce::Random& dice, float low, float high) { return low + dice.nextFloat() * (high - low); }
int anySeed(juce::Random& dice) { return 1 + dice.nextInt(9999); }
/** Um dos prontos, menos o primeiro, que não faz nada de especial. */
const tools::Motif& anyOf(juce::Random& dice, const std::vector<tools::Motif>& ready) { return ready[static_cast<size_t>(1 + dice.nextInt(static_cast<int>(ready.size()) - 1))]; }
/** Quase sempre o tempo do modelo; às vezes a metade ou o dobro. */
float anyTime(juce::Random& dice) { return chance(dice, 0.7f) ? 1.0f : chance(dice, 0.5f) ? 0.5f : 2.0f; }
void shuffleLevels(juce::Random& dice, tools::Levels& levels) {
    for (auto& v : levels) v = between(dice, 0.5f, 1.0f);
}

/** Tamanho das notas: ligadas, separadas, curtas... */
class ArticulateWindow final : public Tool<tools::Articulate> {
public:
    explicit ArticulateWindow(const ToolHome& home) : Tool(home, "Piano roll - articulador", 215, 258) {
        auto& s = section("Opções", Head::Menu, 28, 215);
        s.onHead = [this, &s] { showReady(s); };
        s.label("Fator", 62, 73);
        dial(s, {86, 74}, kBig, kOrange, "Multiplicador do tamanho", percent(how_.multiply, 0.1));
        s.label("Espaço¦notas", 142, 73);
        turn(s, {166, 74}, "Espaço entre as notas", length(how_.gap, 0, 4), {-155, -78, 0, 78, 155});
        s.label("Variação", 62, 126);
        dial(s, {86, 127}, kSmall, kOrange, "Variação do tamanho", percent(how_.variation));
        s.label("Sorteio¦semente", 142, 126);
        seed(s, {146, 114}, how_.seed);
        lamp(&s, {21, 178}, "Cortar os acordes", how_.chop, false, "Corta o que ainda soa quando entra outra nota");
        lamp(&s, {21, 198}, "Usar os tamanhos", how_.lengths, false, "Conta a partir do tamanho que cada nota tem");
        if (page()) restore();
        begin();
    }
    void shuffle(juce::Random& dice) override {
        restore();
        how_.multiply = between(dice, 0.3f, 1.0f);
        if (chance(dice, 0.4f)) how_.gap = between(dice, 0.0f, 0.5f);
        if (chance(dice, 0.4f)) how_.variation = between(dice, 0.0f, 0.5f);
        how_.chop = chance(dice, 0.3f);
        how_.lengths = chance(dice, 0.6f);
        how_.seed = anySeed(dice);
        sync();
    }

private:
    /** Num riff as notas já saem do tamanho certo. */
    void restore() override {
        how_ = {};
        how_.lengths = page();
    }
    void showReady(Section& near) {
        struct Ready {
            const char* name;
            float multiply, gap;
            bool chop, lengths;
        };
        static constexpr Ready kReady[] = {{"Legato", 1, 0, false, false}, {"Portato", 0.75f, 0, false, false}, {"Staccato", 0.2f, 0, false, false},
                                           {"Garantir um espacinho entre as notas", 1, 2 * tools::kTick, false, true}, {"Só cortar os acordes", 1, 0, true, true}};
        MenuBuilder m;
        for (const auto& r : kReady) {
            if (r.lengths && !r.chop) m.line();
            m.item(r.name, [this, r] {
                how_.multiply = r.multiply, how_.gap = r.gap, how_.variation = 0, how_.chop = r.chop, how_.lengths = r.lengths;
                sync();
                update();
            });
        }
        m.showUnder(near, near.getLocalBounds().withHeight(Section::kHeader).withWidth(60));
    }
};

constexpr const char* kStrengths[tools::kLevels] = {"Quanto muda o pan", "Quanto muda a força", "Quanto muda a soltura", "Quanto muda o corte do filtro", "Quanto muda a ressonância do filtro", "Quanto muda a afinação fina"};

constexpr const char* kLevelNames[tools::kLevels] = {"Pan da nota¦knob", "Força da nota", "Soltura da nota", "Corte do filtro da nota", "Ressonância do filtro da nota", "Afinação fina da nota"};

class QuantizeWindow final : public Tool<tools::Quantize> {
public:
    explicit QuantizeWindow(const ToolHome& home) : Tool(home, "Piano roll - quantizador", 281, 309) {
        restore();
        motif("Ritmo¦modelo", 70, 219, how_.groove, tools::grooves(), "ritmos");
        auto& s = section("Intensidade¦quantizar", Head::Name, 63, 266, true);
        s.label("Começo¦nota", 67, 108);
        dial(s, {91, 109}, kBig, kOrange, "Quanto puxa o começo das notas", percent(how_.start));
        s.label("Sensibilidade", 206, 108);
        turn(s, {231, 109}, "Até que distância puxa", length(how_.reach, 0.25, 4), {-135.6, -77.5, 0, 77.5, 155}).getProperties().set("low", 0.25 / 4);
        s.label("Duração¦nota", 67, 156);
        dial(s, {91, 157}, kBig, kOrange, "Quanto puxa a duração das notas", percent(how_.length));
        list(s, {115, 145, 122, 24}, "O que fazer com o fim das notas", {"Manter a duração¦quantizar", "Manter o fim¦quantizar", "Quantizar a duração", "Quantizar o fim"}, how_.ends).pointed = true;
        s.label("Níveis", 47, 220);
        levels(s, 221, {69, 103, 137, 177, 211, 251}, how_.levels, false, kStrengths);
        begin();
    }
    void shuffle(juce::Random& dice) override {
        how_.groove = anyOf(dice, tools::grooves());
        how_.start = between(dice, 0.5f, 1.0f);
        how_.length = between(dice, 0.0f, 1.0f);
        how_.reach = between(dice, 0.75f, 2.0f);
        how_.ends = dice.nextInt(4);
        shuffleLevels(dice, how_.levels);
        sync();
    }

private:
    void restore() override {
        how_ = {};
        how_.groove = tools::grooves().front();
    }
    edit::Selection work(edit::Notes& notes) override {
        if (!page()) roll_.setGuides([how = how_, place = place_](float from, float to) { return tools::lines(how, place, from, to); });
        return Tool::work(notes);
    }
};

class ChopWindow final : public Tool<tools::Chop> {
public:
    explicit ChopWindow(const ToolHome& home, const std::vector<tools::Motif>& ready = tools::cuts(), const char* folder = "cortes") : Tool(home, "Piano roll - picador", 281, 296), ready_(ready) {
        restore();
        motif("Pattern", 59, 219, how_.pattern, ready_, folder);
        auto& s = section("Opções", Head::Name, 63, 253, true);
        s.label("Tempo x", 64, 107);
        turn(s, {88, 108}, "Multiplicador do tempo", times(how_.time), {-155, -103, -52, 0, 52, 103, 155});
        s.label("Níveis", 47, 162);
        levels(s, 163, {69, 103, 137, 177, 211, 251}, how_.levels, false, kStrengths);
        lamp(&s, {21, 215}, "Preso à grade", how_.absolute, false, "O desenho segue a grade, e não o começo de cada nota");
        lamp(&s, {23, 237}, "Agrupar as notas", how_.group, true);
        begin();
    }
    void shuffle(juce::Random& dice) override {
        how_.pattern = anyOf(dice, ready_);
        how_.time = anyTime(dice);
        shuffleLevels(dice, how_.levels);
        sync();
    }

private:
    void restore() override {
        how_ = {};
        how_.pattern = ready_.front();
    }
    const std::vector<tools::Motif>& ready_;
};

class ArpeggiateWindow final : public Tool<tools::Arpeggiate> {
public:
    explicit ArpeggiateWindow(const ToolHome& home) : Tool(home, "Piano roll - arpejador", 303, 331) {
        restore();
        motif("Pattern", 59, 241, how_.pattern, tools::arps(), "arpejos");
        const std::vector<const char*> ways{"Normal", "Virado", "Alternado"};
        auto& s = section("Opções", Head::Name, 63, 288, true);
        s.label("Pattern", 52, 104);
        list(s, {91, 93, 74, 24}, "Direção do desenho", ways, how_.way);
        s.label("Alcance¦oitavas", 52, 135);
        number(s, {57, 124}, "Alcance (oitavas)", 1, 6, how_.range);
        rangeWay_ = &list(s, {91, 124, 74, 24}, "Direção das oitavas", ways, how_.rangeWay);
        onSync([this] { rangeWay_->setEnabled(how_.range > 1); });
        s.label("Sync", 52, 166);
        list(s, {91, 155, 74, 24}, "Quando o desenho recomeça", {"Tempo", "Bloco", "Acorde"}, how_.sync);
        s.label("Tempo x", 242, 104);
        turn(s, {266, 105}, "Multiplicador do tempo", times(how_.time), {-155, -103, -52, 0, 52, 103, 155});
        s.label("Gate", 242, 166);
        turn(s, {266, 167}, "Gate", percent(how_.gate, 0.01), {-155, -116, -78, -39, 0, 39, 78, 116, 155});
        s.label("Níveis", 53, 222);
        levels(s, 222, {75, 109, 143, 183, 217, 257}, how_.levels, false, kStrengths);
        lamp(&s, {20, 272}, "Agrupar as notas", how_.group, true);
        begin();
    }
    void shuffle(juce::Random& dice) override {
        how_.pattern = anyOf(dice, tools::arps());
        how_.way = dice.nextInt(3);
        how_.range = 1 + dice.nextInt(2);
        how_.rangeWay = dice.nextInt(3);
        how_.sync = dice.nextInt(3);
        how_.time = anyTime(dice);
        how_.gate = between(dice, 0.4f, 1.0f);
        shuffleLevels(dice, how_.levels);
        sync();
    }

private:
    void restore() override {
        how_ = {};
        how_.pattern = tools::arps().front();
    }
    parts::ListField* rangeWay_ = nullptr;
};

class StrumWindow final : public Tool<tools::Strum> {
public:
    explicit StrumWindow(const ToolHome& home) : Tool(home, "Piano roll - dedilhador", 312, 219) {
        resetAt_ = {159, 183, 60, 29};
        acceptAt_ = {245, 183, 60, 29};
        const auto light = [this](Section& s, bool& value) {
            s.onHead = [this, &value] {
                value = !value;
                sync();
                update();
            };
            onSync([&s, &value] { s.setLight(value); });
        };
        auto& a = section("Começo", Head::Light, span(7, 152, 28, 211));
        a.label("Tempo", 58, 87);
        dial(a, {81, 88}, kTicked, kOrange, "Intensidade do começo", length(how_.time, -tools::kMostStrum, tools::kMostStrum), true);
        a.label("Força¦nota", 58, 133);
        dial(a, {81, 134}, kTicked, kOrange, "Intensidade da força", percent(how_.velocity, -1), true);
        tension(a, {121, 88}, "Tensão do começo", how_.timeBend, how_.time);
        tension(a, {121, 134}, "Tensão da força", how_.velocityBend, how_.velocity);
        lamp(&a, {21, 174}, "Manter o fim", how_.keepEnd);
        lamp(&a, {21, 194}, "Terminar na batida", how_.ahead, false, "O acorde termina de entrar onde ele começava");
        auto& b = section("Fim¦nota", Head::Light, span(159, 304, 28, 121));
        b.label("Tempo", 210, 87);
        dial(b, {233, 88}, kTicked, kOrange, "Intensidade do fim", length(how_.endTime, -tools::kMostStrum, tools::kMostStrum), true);
        tension(b, {274, 88}, "Tensão do fim", how_.endBend, how_.endTime);
        lamp(nullptr, {173, 142}, "Cortar os acordes", how_.chop, false, "Corta o que ainda soa quando entra outra nota");
        lamp(nullptr, {173, 162}, "Alternar a direção", how_.alternate);
        light(a, how_.start);
        light(b, how_.end);
        begin();
    }

private:
    /** Sem intensidade, a tensão não faz diferença: fica apagada. */
    void tension(Section& where, Spot at, const char* hint, float& value, const float& strength) {
        auto& s = dial(where, at, kTicked, kLime, hint, percent(value, -1), true);
        const auto follow = [&s, &strength] {
            if (std::abs(strength) < 0.001f) s.getProperties().set("faded", true);
            else s.getProperties().remove("faded");
            s.repaint();
        };
        onSync(follow);
        tensions_.push_back(follow);
    }
    edit::Selection work(edit::Notes& notes) override {
        for (const auto& follow : tensions_) follow();
        return Tool::work(notes);
    }
    std::vector<std::function<void()>> tensions_;
};

class FlamWindow final : public Tool<tools::Flam> {
public:
    explicit FlamWindow(const ToolHome& home) : Tool(home, "Piano roll - flam", 198, 241) {
        auto& s = section("Opções", Head::Menu, 28, 198);
        s.onHead = [this, &s] { showReady(s); };
        s.label("Tempo", 58, 73);
        auto time = percent(how_.time, -1);
        time.text = [this](double v) { return how_.absolute ? juce::String(juce::roundToInt(v * 100)) + " ms" : (v < 0 ? "-" : "") + lengthText(std::abs(v)); };
        dial(s, {82, 74}, kBig, kOrange, "Distância da batida", time, true).getProperties().remove("tick");
        lamp(&s, {122, 64}, "Absoluto", how_.absolute, false, "Conta a distância em milissegundos, e não em passos");
        lamp(&s, {122, 84}, "Antes", how_.before, false, "A batida entra antes da nota");
        s.label("Força¦nota", 58, 126);
        dial(s, {82, 127}, kSmall, kLevelInks[tools::Velocity], "Força da batida", percent(how_.velocity));
        lamp(&s, {20, 182}, "Agrupar as notas", how_.group, true);
        begin();
    }

private:
    void showReady(Section& near) {
        struct Ready {
            const char* name;
            float time;
            bool absolute, before;
        };
        static constexpr Ready kReady[] = {{"Flam", -0.33f, true, false}, {"Flam adiantado", -0.33f, true, true}, {"Batida dupla", 1, false, false}, {"Batida dupla adiantada", -1, false, true}};
        MenuBuilder m;
        for (const auto& r : kReady)
            m.item(r.name, [this, r] {
                how_.time = r.time, how_.absolute = r.absolute, how_.before = r.before;
                sync();
                update();
            });
        m.showUnder(near, near.getLocalBounds().withHeight(Section::kHeader).withWidth(60));
    }
};

class ClawWindow final : public Tool<tools::Claw> {
public:
    explicit ClawWindow(const ToolHome& home) : Tool(home, "Piano roll - garra", 172, 245) {
        auto& s = section("", Head::None, 28, 202);
        s.label("Período", 75, 50);
        auto& period = field(s, {81, 39, 74, 24}, "A cada quanto tempo");
        period.fill = [this](MenuBuilder& m) {
            for (const int beats : {1, 2, 4, 8, 16}) m.radio(beatsText(beats), std::abs(how_.period - static_cast<float>(beats) * place_.beat) < 0.01f, [this, beats] { change([&] { how_.period = static_cast<float>(beats) * place_.beat; }); });
        };
        onSync([this, &period] { period.setText(beatsText(juce::roundToInt(how_.period / place_.beat))); });
        s.label("Tirar a cada", 75, 81);
        auto& trash = field(s, {81, 70, 74, 24}, "Que pedaço do período sai");
        trash.fill = [this](MenuBuilder& m) {
            for (const int of : {4, 3, 2}) {
                for (int k = 1; k <= of; ++k) m.radio(sliceText(k, of), how_.of == of && how_.trash == k, [this, k, of] { change([&] { how_.trash = k, how_.of = of; }); });
                m.line();
            }
            m.radio("(nenhum)", how_.of == 0, [this] { change([this] { how_.of = 0; }); });
        };
        onSync([this, &trash] { trash.setText(how_.of == 0 ? juce::String("(nenhum)") : sliceText(how_.trash, how_.of)); });
        s.label("Curvar", 75, 124);
        dial(s, {96, 125}, kSmall, kOrange, "Distorção do tempo", percent(how_.bend, -1), true);
        lamp(&s, {21, 164}, "Esticar para compensar", how_.stretch);
        lamp(&s, {23, 186}, "Tirar as notas curtas", how_.clean, true);
        begin();
    }

private:
    static juce::String beatsText(int beats) { return beats == 1 ? juce::String(utf8("Tempo¦batida")) : juce::String(beats) + " tempos"; }
    static juce::String sliceText(int k, int of) { return juce::String(k) + "/" + juce::String(of); }
    void change(const std::function<void()>& how) {
        how();
        sync();
        update();
    }
    parts::ListField& field(Section& s, Area area, const char* hint) {
        auto& f = own<parts::ListField>(hint);
        put(&s, f, area);
        return f;
    }
    void restore() override {
        how_ = {};
        how_.period = place_.beat;
    }
};

class LimitWindow final : public Tool<tools::Limit> {
public:
    explicit LimitWindow(const ToolHome& home) : Tool(home, "Piano roll - limitador / transpositor", 432, 295) {
        auto& s = section("Prender numa escala", Head::Name, 28, 115, true);
        s.label("Tom/escala¦janela", 70, 66);
        keys(s, 55, how_.root, how_.scale);
        s.label("Encaixar", 71, 97);
        list(s, {78, 86, 74, 24}, "Para onde vai uma nota fora da escala", {"Acima", "Abaixo", "Alternado"}, how_.snap);
        auto& range = section("Faixa do teclado", Head::Name, 122, 252, true);
        lamp(&range, {21, 156}, "Dar a volta no alto / embaixo", how_.wrap, false, "Uma nota acima da faixa volta por baixo, e uma abaixo volta por cima");
        put(&range, keys_, {8, 171, 416, 64});
        put(&range, scroll_, {8, 236, 416, 15});
        keys_.onRange = [this](int low, int high) {
            how_.low = low, how_.high = high;
            sync();
            update();
        };
        keys_.onRoot = [this](int key) {
            how_.transpose = key - 60;
            sync();
            update();
        };
        scroll_.ink = juce::Colour(0xff42464d);
        scroll_.arrows = juce::Colour(0xff41464d);
        scroll_.inset = 7.5f;
        scroll_.fixed = 22;
        scroll_.setRange(parts::RangeKeys::kWhites * parts::RangeKeys::kWhite, 416, 7 * parts::RangeKeys::kWhite);
        scroll_.setStart(keys_.start);
        scroll_.onMove = [this] {
            keys_.start = juce::roundToInt(scroll_.start());
            keys_.repaint();
        };
        measure();
        onSync([this, &range] {
            keys_.low = how_.low, keys_.high = how_.high, keys_.root = 60 + how_.transpose;
            keys_.repaint();
            const auto moved = how_.transpose == 0 ? juce::String() : " (" + juce::String(how_.transpose > 0 ? "+" : "") + juce::String(how_.transpose) + ")";
            if (page()) range.setDetail("  / " + i18n::tr("transpor"));
            else range.setDetail("  (" + noteName(how_.low) + ".." + noteName(how_.high) + ") / " + i18n::tr("transpor") + moved);
        });
        begin();
    }
    void shuffle(juce::Random& dice) override {
        restore();
        how_.transpose = dice.nextInt(12) - 5;
        how_.snap = dice.nextInt(3);
        how_.wrap = chance(dice, 0.5f);
        sync();
    }

private:
    /** A faixa começa do tamanho das notas que existem. */
    void measure() {
        how_.low = 127, how_.high = 0, how_.transpose = 0;
        for (const size_t i : tools::targets(before_, chosen_, place_.channel)) {
            how_.low = juce::jmin(how_.low, before_[i].key);
            how_.high = juce::jmax(how_.high, before_[i].key);
        }
        if (page() || how_.low > how_.high) how_.low = 0, how_.high = 127;
    }
    void restore() override {
        how_ = {};
        measure();
    }
    void begin() {
        const int low = how_.low, high = how_.high;
        Tool::begin();
        if (page()) return;
        how_.low = low, how_.high = high, how_.transpose = 0; // da outra vez eram outras notas
        sync();
        update();
    }
    parts::RangeKeys keys_;
    ThinScroll scroll_{false};
};

class FlipWindow final : public Tool<tools::Flip> {
public:
    explicit FlipWindow(const ToolHome& home) : Tool(home, "Piano roll - virar", 162, 160) {
        auto& s = section("", Head::None, 28, 117);
        lamp(&s, {21, 45}, "Virar na horizontal", how_.time, false, "A última nota passa a ser a primeira");
        auto& starts = lamp(&s, {126, 60}, "Manter os começos", how_.keepStarts, true, "Manter os começos", true);
        onSync([this, &starts] { // só vale para quem vira no tempo
            starts.setAlpha(how_.time ? 1.0f : 0.4f);
            starts.setInterceptsMouseClicks(how_.time, false);
        });
        lamp(&s, {21, 100}, "Virar na vertical", how_.keys, false, "O grave vira agudo");
        if (page()) restore();
        begin();
    }
    void shuffle(juce::Random& dice) override {
        how_.time = chance(dice, 0.5f);
        how_.keepStarts = chance(dice, 0.7f);
        how_.keys = chance(dice, 0.25f);
        sync();
    }

private:
    void restore() override {
        how_ = {};
        how_.time = !page();
    }
};

class RandomizeWindow final : public Tool<tools::Randomize> {
public:
    explicit RandomizeWindow(const ToolHome& home) : Tool(home, "Piano roll - sorteador", 281, 439) {
        auto& s = section("Pattern", Head::Light, 28, 264, true);
        s.label("Oitava", 71, 64);
        number(s, {80, 53}, "Oitava mais grave", 0, 9, how_.octave);
        s.label("Alcance¦oitavas", 193, 64);
        number(s, {202, 53}, "Alcance (oitavas)", 1, 6, how_.range);
        s.label("Tom/escala¦janela", 71, 94);
        keys(s, 83, how_.root, how_.scale);
        s.label("Tamanho¦nota", 71, 142);
        turn(s, {95, 143}, "Tamanho das notas", percent(how_.length, 0, 3), {-155, -103.3, -51.7, 0, 51.7, 103.3, 155}, -51.7);
        s.label("Variação", 193, 142);
        turn(s, {217, 143}, "Variação do tamanho das notas", percent(how_.variation, -1), {-155, -103, -52, 0, 52, 103, 155}, 0);
        s.label("Ocupação", 71, 188);
        dial(s, {95, 188}, kBig, kOrange, "Chance de cada nota sair", percent(how_.population));
        s.label("Empilhar", 193, 188);
        number(s, {202, 176}, "No máximo quantas notas juntas", 1, 6, how_.stack);
        lamp(&s, {20, 230}, "Sortear o portamento", how_.porta, true);
        lamp(&s, {20, 248}, "Colar notas iguais", how_.glue, true, "Notas iguais, uma logo depois da outra, viram uma só");
        s.label("Sorteio¦semente", 223, 239);
        seed(s, {227, 227}, how_.seed);
        auto& l = section("Níveis", Head::Light, 271, 396, true);
        l.label("Níveis", 47, 314);
        levels(l, 315, {69, 103, 137, 177, 211, 251}, how_.amount, true, kLevelNames);
        lamp(&l, {20, 362}, "Voltar ao padrão antes", how_.reset, true, "Põe os níveis no valor de fábrica antes de sortear");
        lamp(&l, {20, 380}, "Para os dois lados", how_.bipolar, true, "Sorteia para cima e para baixo do valor de agora");
        l.label("Sorteio¦semente", 223, 371);
        seed(l, {227, 358}, how_.levelSeed);
        light(s, how_.pattern);
        light(l, how_.levels);
        begin();
    }

private:
    void light(Section& s, bool& value) {
        s.onHead = [this, &value] {
            value = !value;
            sync();
            update();
        };
        onSync([&s, &value] { s.setLight(value); });
    }
};

/** O passo "Níveis" da máquina de riffs: só os níveis do sorteador. */
class RiffLevels final : public Tool<tools::Randomize> {
public:
    explicit RiffLevels(const ToolHome& home) : Tool(home, "", 281, 162) {
        restore();
        auto& s = section("Opções", Head::Name, 28, 153);
        s.label("Níveis", 47, 71);
        levels(s, 72, {69, 103, 137, 177, 211, 251}, how_.amount, true, kLevelNames);
        lamp(&s, {20, 119}, "Voltar ao padrão antes", how_.reset, true, "Põe os níveis no valor de fábrica antes de sortear");
        lamp(&s, {20, 137}, "Para os dois lados", how_.bipolar, true, "Sorteia para cima e para baixo do valor de agora");
        s.label("Sorteio¦semente", 223, 128);
        seed(s, {227, 116}, how_.levelSeed);
        begin();
    }
    void shuffle(juce::Random& dice) override {
        restore();
        for (auto& v : how_.amount) v = between(dice, -0.6f, 0.6f);
        how_.amount[tools::Fine] = 0; // desafinar por sorteio quase nunca é o que se quer
        how_.levelSeed = anySeed(dice);
        sync();
    }

private:
    void restore() override {
        how_ = {};
        how_.pattern = false;
    }
};

/** Quem mexe no nível que a faixa de controle está mostrando. */
int laneOf(const PianoRoll& roll) { return roll.level() < tools::kLevels ? roll.level() : static_cast<int>(tools::Velocity); }

class LevelsWindow final : public Tool<tools::Scale> {
public:
    explicit LevelsWindow(const ToolHome& home) : Tool(home, "Piano roll - níveis", 172, 277) {
        auto& s = section("", Head::None, 28, 234);
        const auto middle = juce::Justification::centred;
        s.label("Centro¦nível", 38, 40, middle);
        s.label("Fator", 86, 40, middle);
        s.label("Somar", 134, 40, middle);
        fader(s, 38, 63, 135, 4, "Centro¦nível", percent(how_.centre), 0).getProperties().set("half", true);
        fader(s, 86, 63, 207, 16, "Multiplicador", percent(how_.multiply, -2, 2), 1);
        fader(s, 134, 63, 207, 8, "Somar", percent(how_.offset, -1), 0);
        dial(s, {38, 191}, kTicked, kOrange, "Tensão", percent(how_.bend, -1), true);
        s.label("Tensão", 38, 221, middle);
        begin();
    }

private:
    edit::Selection work(edit::Notes& notes) override {
        how_.level = laneOf(roll_);
        return Tool::work(notes);
    }
};

class LfoWindow final : public Tool<tools::Lfo> {
public:
    explicit LfoWindow(const ToolHome& home) : Tool(home, "Piano roll - LFO", 212, 322) {
        auto& a = section("Começo", Head::Name, span(7, 102, 28, 197));
        wave(a, 0, how_.value, how_.range, how_.speed, "Valor no começo", "Amplitude no começo", "Velocidade no começo");
        auto& b = section("Fim¦nota", Head::Light, span(109, 204, 28, 197));
        wave(b, 102, how_.endValue, how_.endRange, how_.endSpeed, "Valor no fim", "Amplitude no fim", "Velocidade no fim");
        b.label("log", 136, 181, juce::Justification::centredRight, true);
        lamp(&b, {144, 181}, "", how_.smooth, true, "Aceleração em passos iguais / em proporção");
        b.onHead = [this] {
            how_.end = !how_.end;
            sync();
            update();
        };
        onSync([this, &b] { b.setLight(how_.end); });
        auto& s = section("Forma", Head::Name, 204, 280);
        auto& shape = own<parts::ListField>("Forma da onda");
        static constexpr const char* kIcons[] = {"sine", "triangle", "square"};
        static constexpr const char* kNames[] = {"Senoide", "Triângulo", "Quadrada"};
        shape.fill = [this](MenuBuilder& m) {
            for (int i = 0; i < 3; ++i)
                m.picture(kIcons[i], kNames[i], how_.shape == i, [this, i] {
                    how_.shape = i;
                    sync();
                    update();
                });
        };
        put(&s, shape, {14, 230, 56, 36});
        onSync([this, &shape] {
            shape.icon = kIcons[how_.shape];
            shape.repaint();
        });
        s.label("Fase", 129, 247);
        auto phase = percent(how_.phase, -0.5, 0.5);
        phase.text = [](double v) { return juce::String(juce::roundToInt(v * 360)) + utf8("°"); };
        auto& k = turn(s, {157, 248}, "Fase", phase, {0, 22.5, 45, 67.5, 90, 112.5, 135, 157.5, 180, 202.5, 225, 247.5, 270, 292.5, 315, 337.5}, 0, kLime);
        k.getProperties().set("round", true);
        k.getProperties().set("size", 29);
        k.setBounds(k.getBounds().withSizeKeepingCentre(58, 58));
        begin();
    }

private:
    void wave(Section& s, int right, float& value, float& range, float& speed, const char* valueHint, const char* rangeHint, const char* speedHint) {
        s.label("Valor", 48 + right, 71);
        dial(s, {73 + right, 72}, kBig, kOrange, valueHint, percent(value));
        s.label("Faixa¦onda", 48 + right, 119);
        dial(s, {73 + right, 120}, kBig, kOrange, rangeHint, percent(range, -1), true).getProperties().remove("tick");
        s.label("Veloc.", 48 + right, 167);
        // de 512 passos por volta até meio passo; cada marca é o dobro da velocidade
        const auto stepsAt = [](double turn) { return 512 * std::exp2(-turn); };
        Value v{[&speed] { return std::log2(512.0 / speed); }, [&speed, stepsAt](double x) { speed = static_cast<float>(stepsAt(x)); }, [stepsAt](double x) { return lengthText(stepsAt(x)); }, 0, 10};
        auto& k = turn(s, {73 + right, 168}, speedHint, v, {-155, -124, -93, -62, -31, 0, 31, 62, 93, 124, 155}, 0, kLime);
        k.getProperties().set("size", 24.0);
        for (int i = 9; i >= 0; --i) k.choices.push_back({juce::String(juce::roundToInt(stepsAt(i))) + (i == 9 ? " passo" : " passos"), static_cast<double>(i), {}});
    }
    edit::Selection work(edit::Notes& notes) override {
        how_.level = laneOf(roll_);
        return Tool::work(notes);
    }
};

} // namespace

std::unique_ptr<ToolWindow> makeRiffPage(const ToolHome& home, int step) {
    switch (step) {
        case 0: return std::make_unique<ChopWindow>(home, tools::paths(), "progressoes");
        case 1: return std::make_unique<ChopWindow>(home, tools::stacks(), "acordes");
        case 2: return std::make_unique<ArpeggiateWindow>(home);
        case 3: return std::make_unique<FlipWindow>(home);
        case 4: return std::make_unique<RiffLevels>(home);
        case 5: return std::make_unique<ArticulateWindow>(home);
        case 6: return std::make_unique<QuantizeWindow>(home);
        default: return std::make_unique<LimitWindow>(home);
    }
}

std::unique_ptr<Dialog> makeToolWindow(PianoRoll& roll, PianoRoll::Box which) {
    using Box = PianoRoll::Box;
    switch (which) {
        case Box::Articulate: return std::make_unique<ArticulateWindow>(roll);
        case Box::Quantize: return std::make_unique<QuantizeWindow>(roll);
        case Box::Chop: return std::make_unique<ChopWindow>(roll);
        case Box::Arpeggiate: return std::make_unique<ArpeggiateWindow>(roll);
        case Box::Strum: return std::make_unique<StrumWindow>(roll);
        case Box::Flam: return std::make_unique<FlamWindow>(roll);
        case Box::Claw: return std::make_unique<ClawWindow>(roll);
        case Box::Limit: return std::make_unique<LimitWindow>(roll);
        case Box::Flip: return std::make_unique<FlipWindow>(roll);
        case Box::Randomize: return std::make_unique<RandomizeWindow>(roll);
        case Box::Levels: return std::make_unique<LevelsWindow>(roll);
        case Box::Lfo: return std::make_unique<LfoWindow>(roll);
        case Box::Riff: return makeRiffWindow(roll);
        case Box::Chords: return makeChordWindow(roll);
    }
    return nullptr;
}
