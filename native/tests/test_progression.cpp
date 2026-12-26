// A progressão de acordes: nomes, teclas, sorteio e as notas que saem dela.
#include "../app/Progression.hpp"
#include "../app/Scales.hpp"
#include <algorithm>
#include <set>

void check(bool ok, const char* what);

void testProgression() {
    using namespace progression;
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.01f; };
    const auto twins = [](const edit::Notes& a, const edit::Notes& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const zest::Note& x, const zest::Note& y) { return x.key == y.key && x.start == y.start && x.length == y.length && x.velocity == y.velocity; });
    };
    const auto u8 = [](const char* t) { return juce::String::fromUTF8(t); };
    const harmony::Key c{0, scales::kMajor}, am{9, scales::kMinor}, eb{3, scales::kMajor};

    { // nomes
        Block b;
        check(nameOf(b, c, false) == "C" && nameOf(b, c, true) == "I", "acorde: dó maior é C e é I em dó");
        b.root = 9, b.notes = {0, 3, 7, 10};
        check(nameOf(b, c, false) == "Am 7" && nameOf(b, c, true) == "vi 7", "acorde: menor com sétima, pelos dois nomes");
        b.root = 10, b.notes = {0, 4, 7, 11};
        check(nameOf(b, eb, false) == u8("B♭ Δ") && nameOf(b, c, true) == u8("♭VII Δ"), "acorde: bemóis no tom com bemóis, e o sinal na frente do grau");
        b.root = 6, b.notes = {0, 4, 7}, b.fixedBass = 10;
        check(nameOf(b, {11, scales::kMajor}, false) == u8("F♯/A♯"), "acorde: o baixo trocado depois da barra");
        bool all = true;
        for (int root = 0; root < 12; ++root)
            for (const auto* name : {"", "m", "dim", "aug", "7", "maj7", "m7", "sus4", "m9", "add9", "13", "7b9", "mMaj7", "m7b5"})
                for (const bool relative : {false, true}) {
                    Block x;
                    const auto first = parse("C" + juce::String(name), c);
                    if (!first) { all = false; continue; }
                    x.root = root, x.notes = first->notes;
                    const auto again = parse(nameOf(x, eb, relative), eb);
                    all = all && again && again->root == root && again->notes == x.notes;
                }
        check(all, "acorde: ler o nome escrito devolve o mesmo acorde, nos dois jeitos");
        check(!parse("H", c) && !parse("Cxyz", c) && !parse("", c) && !parse("C/Q", c), "acorde: o que não é acorde não passa");
        const auto line = readLine("C, G | Am - F", c);
        check(line.size() == 4 && line[2].chord.root == 9 && line[2].chord.notes[1] == 3, "digitar: vírgula, barra, traço e espaço separam");
        const auto more = readLine("ii 7-V 7-I Δ-m-Maj7", c);
        check(more.empty(), "digitar: um pedaço errado não muda nada");
        const auto jazz = readLine(u8("ii 7-V 7-I Δ = . ?"), c);
        check(jazz.size() == 6 && jazz[0].chord.notes == std::vector<int>({0, 3, 7, 10}) && jazz[3].what == Word::Keep && jazz[4].what == Word::Repeat && jazz[5].what == Word::Draw, "digitar: graus com sétima e os sinais especiais");
        bool ready = true;
        for (const auto& p : kPresets) ready = ready && readLine(u8(p.name).upToFirstOccurrenceOf(":", false, false), p.minor ? am : c).size() >= 4;
        check(ready, "modelos: todos podem ser lidos");
    }
    { // teclas
        Block b;
        check(keysOf(b) == std::vector<int>({60, 64, 67}) && bassOf(b) == 36, "teclas: dó maior no meio e o baixo duas oitavas abaixo");
        b.turn = 1;
        check(keysOf(b) == std::vector<int>({64, 67, 72}), "teclas: primeira inversão");
        b.turn = 2;
        check(keysOf(b) == std::vector<int>({55, 60, 64}), "teclas: a segunda inversão não foge para cima");
        b.turn = 0, b.voicing = Voicing::Octave;
        check(keysOf(b) == std::vector<int>({60, 64, 67, 72}), "teclas: com a oitava");
        b.voicing = Voicing::Stacked;
        check(keysOf(b).size() == 6, "teclas: empilhado");
        b.voicing = Voicing::Open;
        check(keysOf(b) == std::vector<int>({60, 67, 76}), "teclas: aberto");
        b.voicing = Voicing::Block;
        Block f;
        f.root = 5;
        settle(f, keysOf(b));
        const auto keys = keysOf(f);
        check(std::abs(keys[0] - 60) + std::abs(keys[1] - 64) + std::abs(keys[2] - 67) < 8, "teclas: o acorde seguinte escolhe a inversão mais perto");
        setExtras(b, 2, c);
        check(b.notes == std::vector<int>({0, 4, 7, 11, 14}) && extrasOf(b) == 2, "teclas: duas notas a mais, do tom");
        setExtras(b, -1, c);
        check(b.notes == std::vector<int>({0, 7}), "teclas: tirar uma deixa só a quinta");
    }
    const auto made = [&](progression::Mode mode, float daring, const edit::Notes& notes, int count) {
        Song s;
        s.key = c;
        s.mode = mode;
        s.taste.setDaring(daring);
        Maker(s, notes, 0).setCount(count);
        Maker(s, notes, 0).run();
        return s;
    };
    { // sorteio
        int outside = 0, repeats = 0, wild = 0, rich = 0;
        std::set<int> roots;
        for (int i = 0; i < 40; ++i) {
            const auto calm = made(progression::Mode::Rework, 0, {}, 8), bold = made(progression::Mode::Rework, 1, {}, 8);
            for (size_t k = 0; k < calm.blocks.size(); ++k) {
                for (const int n : calm.blocks[k].notes) outside += scales::contains(scales::kMajor, 0, calm.blocks[k].root + n) ? 0 : 1;
                for (const int n : bold.blocks[k].notes) wild += scales::contains(scales::kMajor, 0, bold.blocks[k].root + n) ? 0 : 1;
                rich += bold.blocks[k].notes.size() > 3 ? 1 : 0;
                roots.insert(calm.blocks[k].root);
                if (k > 0) repeats += calm.blocks[k].same(calm.blocks[k - 1]) ? 1 : 0;
            }
        }
        check(outside == 0 && roots.size() >= 5 && repeats < 20, "sorteio: comum fica dentro do tom, varia e quase não repete");
        check(wild > 20 && rich > 100, "sorteio: ousado sai do tom e soma notas");
        auto s = made(progression::Mode::Rework, 0.4f, {}, 4);
        s.taste.fixed = true;
        auto twin = s;
        Maker(s, {}, 0).run();
        Maker(twin, {}, 0).run();
        bool same = true;
        for (size_t k = 0; k < 4; ++k) same = same && s.blocks[k].same(twin.blocks[k]);
        check(same, "sorteio: com a semente presa, sai igual");
        s.taste.fixed = false;
        s.blocks[2].locked = true;
        const auto kept = s.blocks[2];
        s.mode = progression::Mode::Fresh;
        for (int i = 0; i < 5; ++i) Maker(s, {}, 0).run();
        check(s.blocks[2].same(kept) && s.key.root == 0, "sorteio: o trancado não muda, nem o tom dele");
        const auto was = s.blocks[1];
        Maker(s, {}, 0).again(1);
        check(!s.blocks[1].same(was) && s.blocks[2].same(kept), "sorteio: refazer um só mexe nele");
        const auto others = Maker(s, {}, 0).others(1, 6);
        bool new6 = others.size() == 6;
        for (const auto& o : others) new6 = new6 && !o.same(s.blocks[1]);
        check(new6, "sorteio: seis alternativas diferentes do acorde de agora");
        const float end = s.end();
        const auto third = s.blocks[2];
        Maker(s, {}, 0).passing(2);
        check(s.blocks.size() == 5 && std::abs(s.end() - end) < 0.01f && s.blocks[3].same(third) && s.blocks[3].locked && std::abs(s.blocks[2].length - 8) < 0.01f, "sorteio: o acorde de passagem divide o bloco no meio");
    }
    { // analisar: a melodia pede dó, fá, sol, dó
        edit::Notes tune;
        const int keys[4][3] = {{60, 64, 67}, {65, 69, 72}, {67, 71, 74}, {60, 64, 67}};
        for (int bar = 0; bar < 4; ++bar)
            for (int i = 0; i < 3; ++i) {
                zest::Note n;
                n.key = keys[bar][i], n.start = static_cast<float>(bar * 16 + i * 5), n.length = 5;
                tune.push_back(n);
            }
        int right = 0;
        for (int i = 0; i < 20; ++i) {
            const auto s = made(progression::Mode::Analyse, 0.36f, tune, 4);
            right += (s.blocks[0].root == 0) + (s.blocks[1].root == 5) + (s.blocks[2].root == 7) + (s.blocks[3].root == 0);
        }
        check(right >= 70, "analisar: acha os acordes que a melodia pede");
        const auto key = keyOf(tune, 0);
        check(key && key->root == 0 && key->scale == scales::kMajor && !keyOf({}, 0), "analisar: descobre o tom");
    }
    { // notas
        tools::Place place;
        Song s;
        s.key = c;
        s.blocks.resize(2);
        s.blocks[1].start = 16, s.blocks[1].root = 7;
        zest::Note high, low, far, other;
        high.key = 65, high.start = 2, high.length = 2;
        low.key = 50, low.start = 2, low.length = 2;
        far.key = 65, far.start = 40, far.length = 2;
        other.key = 65, other.start = 2, other.length = 2, other.channel = 1;
        const edit::Notes before{high, low, far, other};
        std::vector<int> owner;
        auto out = render(s, before, place, &owner);
        check(out.size() == 12 && owner.size() == 12 && owner[0] == -1 && owner[4] == 0 && owner[11] == 1, "notas: quatro por acorde, junto das que já existiam");
        check(out[4].group != 0 && out[4].group == out[7].group && out[4].group != out[8].group, "notas: cada acorde é um grupo");
        s.others = Others::ReplaceAll;
        out = render(s, before, place);
        check(out.size() == 9 && out[0].channel == 1, "notas: trocar tudo só mexe neste canal");
        s.others = Others::ReplaceClashing;
        check(render(s, before, place).size() == 11, "notas: trocar as que batem tira só a que está no meio do acorde");
        s.others = Others::Snap;
        out = render(s, before, place);
        check((out[0].key == 64 || out[0].key == 67) && out[2].key == 65, "notas: encaixar leva a nota ao acorde daquele tempo");
        s.others = Others::Keep;
        s.main = false;
        check(render(s, {}, place).size() == 2, "notas: só o baixo");
        s.main = true;
        s.blocks[0].link = Link::Replace;
        out = render(s, before, place, &owner);
        check(out.size() == 8 && owner[0] == 0 && owner[1] == 0 && out[0].group == out[1].group, "notas: as de antes tocam no lugar das do acorde");
        s.blocks[0].link = Link::None;
        // execução
        for (int k = 0; k < kKinds; ++k) {
            const auto kind = static_cast<Kind>(k);
            bool fine = true, varied = false;
            for (const auto& p : patternsOf(kind)) {
                fine = fine && (kind == Kind::Humanize || juce::String(p.cells).length() == 16);
                for (const bool shaped : {false, true}) {
                    Groove g;
                    g.kind = kind, g.cells = p.cells, g.shaped = shaped || kind == Kind::Humanize, g.knobs = usualKnobs(kind);
                    for (auto& b : s.blocks) b.groove = g;
                    const auto notes = render(s, {}, place);
                    fine = fine && notes.size() >= 4 && twins(notes, render(s, {}, place));
                    for (const auto& n : notes) fine = fine && n.start >= 0 && n.start + n.length <= 32.01f && n.key >= 0 && n.key < 128 && n.length > 0;
                    varied = varied || notes.size() != 8 || kind == Kind::Humanize;
                }
            }
            check(fine && varied, k == 0 ? "execução: arpejo cabe no bloco e sai sempre igual" : k == 1 ? "execução: corte cabe no bloco" : k == 2 ? "execução: humanizar cabe no bloco" : "execução: baixo cabe no bloco");
        }
        Groove up;
        up.cells = patternsOf(Kind::Arp)[1].cells;
        s.blocks[0].groove = up;
        const auto played = render(s, {}, place);
        s.blocks[0].groove = {};
        check(learn(s.blocks[0], [&] { edit::Notes top; for (const auto& n : played) if (n.key >= 55) top.push_back(n); return top; }(), 0, Kind::Arp, 16) == up.cells, "execução: aprender devolve o mesmo desenho");
    }
    { // mudar os blocos
        Song s;
        for (int i = 0; i < 4; ++i) {
            Block b;
            b.root = i, b.start = static_cast<float>(16 * i);
            s.blocks.push_back(b);
        }
        auto t = s;
        slide(t, 1, 8);
        check(near(t.blocks[1].start, 24) && near(t.blocks[2].start, 40) && near(t.blocks[3].start, 56) && near(t.blocks[0].start, 0), "blocos: andar empurra os de depois");
        slide(t, 2, -20);
        check(near(t.blocks[2].start, 32) && near(t.blocks[1].start, 16) && near(t.blocks[0].start, 0), "blocos: voltar empurra os de antes, até o começo");
        t = s;
        resize(t, 0, 20, false);
        check(near(t.blocks[1].start, 20) && near(t.blocks[1].length, 16), "blocos: esticar empurra");
        t = s;
        resize(t, 0, 8, true);
        check(near(t.blocks[1].start, 8) && near(t.blocks[1].length, 24), "blocos: com Shift, o vizinho ocupa o lugar");
        t = s;
        swap(t, 0, 3);
        check(t.blocks[0].root == 3 && near(t.blocks[0].start, 0) && t.blocks[3].root == 0, "blocos: trocar de lugar");
        erase(t, 1);
        check(t.blocks.size() == 3 && near(t.blocks[1].start, 16) && near(t.end(), 48), "blocos: apagar fecha o espaço");
        Maker m(t, {}, 0);
        useRhythm(t, kRhythms[4].hits, m);
        check(near(t.blocks[1].start, 24) && near(t.blocks[1].length, 8), "ritmo: shuffle");
        m.setCount(8);
        for (auto& b : t.blocks) b.start = 0;
        useRhythm(t, kRhythms[0].hits, m);
        usePreset(t, u8("I-V-vi-IV: x"), false, m);
        check(t.blocks[1].root == 7 && t.blocks[6].root == 9 && t.blocks[7].root == 5, "modelo: repete a cada quatro acordes");
    }
}
