// As ferramentas de notas do Piano roll. Os números esperados vêm de acordes simples, conferidos à mão.
#include "../app/NoteTools.hpp"
#include <cstdio>

void check(bool ok, const char* what);

using namespace tools;

namespace {
bool near(float a, float b, float by = 0.004f) { return std::abs(a - b) < by; }

/** "início tamanho tecla" de cada nota, em ordem de início e de altura. */
Notes sorted(Notes notes) {
    std::stable_sort(notes.begin(), notes.end(), [](const zest::Note& a, const zest::Note& b) {
        return std::abs(a.start - b.start) > 0.002f ? a.start < b.start : a.key < b.key;
    });
    return notes;
}
struct Want {
    float start, length;
    int key;
};
bool same(const Notes& notes, std::initializer_list<Want> wanted) {
    const auto s = sorted(notes);
    bool ok = s.size() == wanted.size();
    size_t i = 0;
    for (const auto& w : wanted) {
        if (i < s.size() && !(near(s[i].start, w.start) && near(s[i].length, w.length) && s[i].key == w.key)) ok = false;
        ++i;
    }
    if (!ok) {
        std::printf("   veio:");
        for (const auto& n : s) std::printf(" (%.3f %.3f %d)", n.start, n.length, n.key);
        std::printf("\n");
    }
    return ok;
}
void add(Notes& notes, float start, float length, std::initializer_list<int> keys, float velocity = kUsual) {
    for (const int key : keys) edit::add(notes, 0, start, length, key, velocity);
}
/** Dois acordes: um de três notas e outro de quatro. */
Notes chords() {
    Notes n;
    add(n, 0, 2, {60, 64, 67});
    add(n, 4, 2, {55, 60, 64, 67});
    return n;
}

void testArticulate() {
    Notes n;
    add(n, 0, 1, {60, 64});
    add(n, 4, 2, {62});
    add(n, 10, 2, {67});
    run(n, {}, {}, Articulate{});
    check(same(n, {{0, 4, 60}, {0, 4, 64}, {4, 6, 62}, {10, 6, 67}}), "articular: cada nota vai até a próxima, e a última até o fim do compasso");
    Articulate half;
    half.multiply = 0.5f;
    run(n, {}, {}, half);
    check(same(n, {{0, 2, 60}, {0, 2, 64}, {4, 3, 62}, {10, 3, 67}}), "articular: multiplicar encurta");
    Notes held;
    add(held, 0, 8, {48});
    add(held, 4, 4, {60});
    Articulate chop;
    chop.chop = chop.lengths = true;
    chop.gap = 2 * kTick;
    run(held, {}, {}, chop);
    check(same(held, {{0, 4 - 2 * kTick, 48}, {4, 4, 48}, {4, 4, 60}}), "articular: cortar acordes e deixar um espacinho entre as notas");
    Notes some;
    add(some, 0, 1, {60});
    add(some, 2, 1, {62});
    add(some, 8, 1, {64});
    auto alone = some;
    Articulate how;
    const auto left = run(alone, {0, 2}, {}, how);
    check(same(alone, {{0, 8, 60}, {2, 1, 62}, {8, 8, 64}}) && left.size() == 2, "articular: só com as escolhidas, a do meio não conta");
    how.alone = false;
    run(some, {0, 2}, {}, how);
    check(same(some, {{0, 2, 60}, {2, 1, 62}, {8, 8, 64}}), "articular: contando as vizinhas, para na próxima nota do canal");
}

void testQuantize() {
    Notes n;
    add(n, 0.2f, 1.1f, {60});
    add(n, 3.7f, 1, {62});
    Quantize all;
    all.start = all.length = 1;
    run(n, {}, {}, all);
    check(same(n, {{0, 1, 60}, {4, 1, 62}}), "quantizar: começo e fim vão para a grade");
    Notes half;
    add(half, 0.4f, 1, {60});
    Quantize mid;
    mid.ends = Quantize::LeaveLength;
    run(half, {}, {}, mid);
    check(same(half, {{0.2f, 1, 60}}), "quantizar: 50% anda metade do caminho e guarda o tamanho");
    Notes far;
    add(far, 1.5f, 1, {60});
    Place wide;
    wide.snap = 4;
    Quantize close = all;
    close.reach = 0.75f;
    close.ends = Quantize::LeaveLength;
    run(far, {}, wide, close);
    check(same(far, {{1.5f, 1, 60}}), "quantizar: a nota longe da linha não é puxada");
    Notes swung;
    add(swung, 1, 1, {60});
    Quantize groove = all;
    groove.groove = grooves()[4]; // swing leve de 1/16
    groove.ends = Quantize::LeaveLength;
    run(swung, {}, {}, groove);
    check(same(swung, {{1.08f, 1, 60}}), "quantizar: a segunda nota do par atrasa no swing");
    check(lines(groove, {}, 0, 16).size() >= 16 && near(lines(groove, {}, 0, 4)[1], 1.08f), "quantizar: as linhas do ritmo aparecem na grade");
    Notes loud;
    add(loud, 0, 1, {60}, 0.5f);
    Quantize levels = all;
    levels.groove = grooves()[11]; // samba, com força própria
    run(loud, {}, {}, levels);
    check(near(loud[0].velocity, 0.5f * 0.95f / kUsual), "quantizar: a força do modelo entra na proporção");
    Notes off;
    add(off, 1, 1, {60});
    add(off, 0, 1, {62});
    Quantize drop = all;
    drop.groove.notes = {{0, 1, 0, 60, kUsual}, {1, 1, 0, 60, 0}};
    const auto left = run(off, {0, 1}, {}, drop);
    check(off.size() == 1 && off[0].key == 62 && left.size() == 1 && left[0] == 0, "quantizar: força zero no modelo apaga a nota");
    Place none;
    none.snap = 0;
    Notes free;
    add(free, 0.3f, 1, {60});
    run(free, {}, none, all);
    check(same(free, {{0.3f, 1, 60}}), "quantizar: sem grade nada muda");
}

void testChop() {
    Notes n;
    add(n, 0.5f, 2.5f, {60});
    Chop how;
    how.pattern = cuts()[0];
    how.group = true;
    run(n, {}, {}, how);
    check(same(n, {{0.5f, 0.5f, 60}, {1, 1, 60}, {2, 1, 60}}) && n[0].group != 0 && n[0].group == n[2].group, "picar: corta de passo em passo, na grade");
    Notes own;
    add(own, 0.5f, 2.5f, {60});
    how.absolute = false;
    run(own, {}, {}, how);
    check(same(own, {{0.5f, 1, 60}, {1.5f, 1, 60}, {2.5f, 0.5f, 60}}), "picar: contando do começo da nota");
    Notes gate;
    add(gate, 0, 4, {60, 64});
    Chop doors;
    doors.pattern = cuts()[5]; // um passo soa, um cala
    doors.time = 0.5f;
    const auto left = run(gate, {0, 1}, {}, doors);
    check(gate.size() == 8 && left.size() == 8 && near(sorted(gate)[2].start, 1) && near(gate[0].length, 0.5f), "picar: o portão abre e fecha, duas vezes mais rápido");
    Notes quiet;
    add(quiet, 0, 2, {60}, 0.4f);
    Chop plain;
    plain.pattern = cuts()[0];
    run(quiet, {}, {}, plain);
    check(quiet.size() == 2 && near(quiet[0].velocity, 0.4f) && near(quiet[1].velocity, 0.4f), "picar: o modelo padrão não mexe na força");
}

void testArpeggiate() {
    Notes n;
    add(n, 0, 4, {60, 64, 67});
    add(n, 4, 4, {60, 62});
    add(n, 8, 6, {60, 64});
    const auto start = n;
    Arpeggiate how;
    how.pattern = arps()[0];
    run(n, {}, {}, how);
    check(same(n, {{0, 1, 60}, {1, 1, 64}, {2, 1, 67}, {3, 1, 60}, {4, 1, 62}, {5, 1, 60}, {6, 1, 60}, {7, 1, 62}, {8, 1, 60}, {9, 1, 60}, {10, 1, 64}, {11, 1, 60}, {12, 1, 60}, {13, 1, 64}}),
          "arpejar: o modelo segue sem recomeçar");
    n = start;
    how.sync = Arpeggiate::Block;
    how.way = Arpeggiate::Alternate;
    run(n, {}, {}, how);
    check(same(n, {{0, 1, 60}, {1, 1, 64}, {2, 1, 67}, {3, 1, 67}, {4, 1, 60}, {5, 1, 62}, {6, 1, 60}, {7, 1, 62}, {8, 1, 60}, {9, 1, 64}, {10, 1, 60}, {11, 1, 64}, {12, 1, 60}, {13, 1, 64}}),
          "arpejar: recomeça a cada bloco e alterna a ordem");
    n = start;
    how.way = Arpeggiate::Normal;
    how.sync = Arpeggiate::Time;
    how.range = 2;
    how.rangeWay = Arpeggiate::Alternate;
    how.gate = 0.5f;
    run(n, {}, {}, how);
    const auto s = sorted(n);
    check(s.size() == 14 && s[3].key == 72 && s[4].key == 74 && s[6].key == 72 && s[7].key == 74 && s[9].key == 60 && s[12].key == 60 && near(s[5].length, 0.5f),
          "arpejar: duas oitavas, indo e voltando, com as notas pela metade");
    Notes whole;
    add(whole, 0, 4, {60, 64});
    Arpeggiate hold;
    hold.pattern.notes = {{0, 1, 0, 61, kUsual}, {0, 1, 0, 59, kUsual}};
    hold.pattern.notes[1].colour = Size;
    auto bass = hold.pattern.notes[0];
    bass.key = 60;
    bass.colour = Whole;
    hold.pattern.notes.push_back(bass);
    run(whole, {}, {}, hold);
    check(same(whole, {{0, 4, 60}, {0, 1, 64}, {1, 1, 64}, {2, 1, 64}, {3, 1, 64}}), "arpejar: a nota azul do modelo fica inteira");
}

void testStrum() {
    auto n = chords();
    Strum how;
    how.time = 1;
    how.timeBend = 1;
    run(n, {}, {}, how);
    check(same(n, {{0, 2, 60}, {1, 2, 64}, {3, 2, 67}, {4, 2, 55}, {5, 2, 60}, {7, 2, 64}, {11, 2, 67}}), "dedilhar: a tensão dobra cada intervalo");
    n = chords();
    how.timeBend = -1;
    how.keepEnd = true;
    run(n, {}, {}, how);
    check(same(n, {{0, 2, 60}, {1, 1, 64}, {1.5f, 0.5f, 67}, {4, 2, 55}, {5, 1, 60}, {5.5f, 0.5f, 64}, {5.75f, 0.25f, 67}}), "dedilhar: guarda o fim das notas");
    n = chords();
    Strum up;
    up.time = 1;
    up.ahead = up.alternate = true;
    run(n, {}, {}, up);
    check(same(n, {{0, 2, 60}, {0, 2, 64}, {0, 2, 67}, {1, 2, 67}, {2, 2, 64}, {3, 2, 60}, {4, 2, 55}}), "dedilhar: adiantado e com o segundo acorde ao contrário");
    n = chords();
    Strum soft;
    soft.velocity = 1;
    run(n, {}, {}, soft);
    const auto a = sorted(n);
    check(near(a[0].velocity, kUsual) && near(a[1].velocity, kUsual - 0.24f) && near(a[2].velocity, kUsual - 0.48f), "dedilhar: cada nota mais fraca que a anterior");
    n = chords();
    soft.velocity = -1;
    run(n, {}, {}, soft);
    const auto b = sorted(n);
    check(near(b[2].velocity, kUsual) && near(b[0].velocity, kUsual - 0.48f), "dedilhar: ao contrário, a última é a mais forte");
}

void testFlam() {
    Place place;
    place.tempo = 150; // 100 ms = 1 passo
    Notes n;
    add(n, 0, 2, {60});
    add(n, 4, 2, {60});
    auto how = Flam{};
    how.time = -0.25f;
    auto a = n;
    run(a, {}, place, how);
    check(same(a, {{0, 0.25f, 60}, {0.25f, 2, 60}, {4, 0.25f, 60}, {4.25f, 2, 60}}) && sorted(a)[0].group == sorted(a)[1].group && sorted(a)[0].group != sorted(a)[2].group,
          "flam: a curta entra no começo e empurra a nota");
    how.before = true;
    a = n;
    run(a, {}, place, how);
    check(same(a, {{0, 2, 60}, {3.75f, 0.25f, 60}, {4, 2, 60}}) && near(sorted(a)[1].velocity, kUsual * 0.66f), "flam: antes da nota, sem passar do começo");
    Flam twice;
    twice.time = 1;
    twice.absolute = false;
    a = n;
    run(a, {}, place, twice);
    check(same(a, {{0, 2, 60}, {1, 2, 60}, {4, 2, 60}, {5, 2, 60}}), "flam: batida dupla, um passo depois");
}

void testClaw() {
    Notes n;
    for (int s = 0; s < 8; ++s) edit::add(n, 0, static_cast<float>(s), 1, 60 + s, kUsual);
    edit::add(n, 0, 0, 8, 48, kUsual);
    Claw how;
    how.stretch = false;
    auto a = n;
    run(a, {}, {}, how);
    check(same(a, {{0, 6, 48}, {0, 1, 61}, {1, 1, 62}, {2, 1, 63}, {3, 1, 65}, {4, 1, 66}, {5, 1, 67}}), "garra: some a primeira fatia de cada tempo e o resto se junta");
    how.stretch = true;
    how.trash = 4;
    a = n;
    run(a, {}, {}, how);
    const float w = 4 / 3.0f;
    check(same(a, {{0, 8, 48}, {0, w, 60}, {w, w, 61}, {2 * w, w, 62}, {4, w, 64}, {4 + w, w, 65}, {4 + 2 * w, w, 66}}), "garra: esticando, volta ao tamanho de antes");
    Claw rush;
    rush.of = 0;
    rush.bend = 1;
    a = n;
    run(a, {}, {}, rush);
    check(a.size() == 7, "garra: as notas que ficaram curtas demais somem");
    rush.clean = false;
    a = n;
    run(a, {}, {}, rush);
    const auto s = sorted(a);
    check(s.size() == 9 && s[1].length > s[2].length && s[2].length > s[3].length && near(s[5].start, 4), "garra: o tempo corre mais para o fim, sem sair do período");
}

void testLimitAndFlip() {
    Notes n;
    add(n, 0, 1, {48});
    add(n, 1, 1, {52});
    add(n, 2, 1, {71});
    add(n, 3, 1, {86});
    Limit how;
    how.low = 71;
    how.high = 74;
    auto a = n;
    run(a, {}, {}, how);
    check(a[0].key == 72 && a[1].key == 74 && a[2].key == 71 && a[3].key == 74, "limitar: anda de oitava em oitava e para na borda");
    how.wrap = true;
    how.transpose = -2;
    a = n;
    run(a, {}, {}, how);
    check(a[0].key == 70 && a[1].key == 69 && a[2].key == 69 && a[3].key == 72, "limitar: dá a volta e depois transpõe");
    Limit scale;
    for (int i = 0; i < zest::kArpChordCount; ++i)
        if (zest::kArpChords[i].group == 2 && zest::kArpChords[i].size == 7 && zest::kArpChords[i].notes[2] == 4 && zest::kArpChords[i].notes[3] == 5 && scale.scale == kNoScale) scale.scale = i;
    Notes chromatic;
    for (int k = 0; k < 4; ++k) edit::add(chromatic, 0, static_cast<float>(k), 1, k < 2 ? 61 : 66, kUsual);
    scale.snap = Limit::Alternate;
    run(chromatic, {}, {}, scale);
    check(chromatic[0].key == 62 && chromatic[1].key == 60 && chromatic[2].key == 67 && chromatic[3].key == 65, "limitar: na escala de dó maior, uma sobe e a outra desce");

    Notes f;
    add(f, 0, 4, {60, 67});
    add(f, 4, 2, {62});
    add(f, 10, 2, {64});
    auto b = f;
    run(b, {}, {}, Flip{});
    check(same(b, {{0, 2, 64}, {6, 2, 62}, {10, 4, 60}, {10, 4, 67}}), "virar: os começos ao contrário");
    Flip mirror;
    mirror.keepStarts = false;
    mirror.keys = true;
    b = f;
    run(b, {}, {}, mirror);
    check(same(b, {{0, 2, 63}, {6, 2, 65}, {8, 4, 60}, {8, 4, 67}}), "virar: espelho perfeito, no tempo e na altura");
}

void testLevels() {
    Scale how;
    how.centre = 1;
    how.multiply = 0.38f;
    check(near(scaled(0.16f, how), 0.681f) && near(scaled(0.92f, how), 0.97f), "níveis: multiplica a partir do centro");
    Scale tense;
    tense.bend = 1;
    check(near(scaled(0.16f, tense), 0.65f, 0.02f) && near(scaled(0.31f, tense), 0.87f, 0.02f), "níveis: a tensão levanta os fracos");
    tense.bend = -1;
    tense.offset = 0.62f;
    check(near(scaled(0.01f, tense), 0.62f, 0.01f) && near(scaled(0.84f, tense), 0.968f, 0.02f), "níveis: ao contrário, com deslocamento");
    Notes n;
    add(n, 0, 1, {60});
    add(n, 4, 1, {60});
    add(n, 8, 1, {60});
    add(n, 10, 1, {60});
    add(n, 16, 1, {60});
    Lfo wave;
    run(n, {}, {}, wave);
    check(near(n[0].velocity, 0.5f) && near(n[1].velocity, 0.75f) && near(n[2].velocity, 0.5f) && near(n[3].velocity, 0.323f) && near(n[4].velocity, kUsual),
          "LFO: uma volta no primeiro compasso, e o resto não muda");
    Place chosen;
    chosen.from = 16;
    chosen.to = 32;
    wave.level = Pan;
    wave.shape = Lfo::Square;
    wave.range = -0.5f;
    run(n, {}, chosen, wave);
    check(near(n[4].pan, -1) && near(n[0].pan, 0), "LFO: no pan, só no tempo escolhido");
    Lfo ends;
    ends.end = true;
    ends.value = 0;
    ends.endValue = 1;
    ends.range = ends.endRange = 0;
    check(near(waveAt(ends, 4, 16), 0.25f) && near(waveAt(ends, 16, 16), 1), "LFO: vai de um valor ao outro");
}

void testRandomize() {
    Notes n;
    add(n, 0, 1, {24});
    add(n, 20, 1, {24});
    edit::add(n, 1, 0, 1, 24);
    Randomize how;
    how.octave = 5;
    how.range = 2;
    how.glue = false;
    Place place;
    const auto chosen = run(n, {}, place, how);
    bool inside = true;
    for (const size_t i : chosen) inside = inside && n[i].key >= 60 && n[i].key < 84 && n[i].start < 16 && near(n[i].length, 1) && n[i].channel == 0;
    check(chosen.size() == 16 && inside && n.size() == 18, "sortear: uma nota por passo, na faixa pedida, no lugar das que havia");
    auto again = Notes{};
    run(again, {}, place, how);
    auto other = Notes{};
    how.seed = 2;
    run(other, {}, place, how);
    bool equal = again.size() == 16, different = false;
    for (size_t i = 0; i < 16 && equal; ++i) equal = again[i].key == n[chosen[i]].key, different = different || other[i].key != again[i].key;
    check(equal && different, "sortear: a mesma semente dá o mesmo resultado, e outra muda");
    how.population = 0.5f;
    how.stack = 3;
    how.scale = 3; // tríade maior
    how.root = 2;
    Notes few;
    run(few, {}, place, how);
    bool triad = true;
    for (const auto& note : few) triad = triad && ((note.key - 2) % 12 == 0 || (note.key - 2) % 12 == 4 || (note.key - 2) % 12 == 7);
    check(few.size() > 8 && few.size() < 40 && triad, "sortear: metade das notas, dentro do acorde de ré maior");
    Randomize levels;
    levels.pattern = false;
    levels.amount[Velocity] = 1;
    levels.bipolar = false;
    levels.reset = true;
    Notes v;
    add(v, 0, 1, {60}, 0.1f);
    add(v, 1, 1, {60}, 0.1f);
    run(v, {}, place, levels);
    check(v[0].velocity >= kUsual - 0.001f && !juce::exactlyEqual(v[0].velocity, 0.1f) && near(v[0].pan, 0), "sortear: só os níveis pedidos, a partir do valor de fábrica");
}

void testEdits() {
    Notes n;
    add(n, 0, 4, {60});
    add(n, 6, 1, {62});
    insertSpace(n, 0, 2, 6, true);
    check(same(n, {{0, 2, 60}, {6, 2, 60}, {10, 1, 62}}), "abrir espaço cortando a nota que atravessa");
    deleteSpace(n, 0, 1, 7);
    check(same(n, {{0, 1, 60}, {1, 1, 60}, {4, 1, 62}}), "tirar espaço junta as pontas");
    trim(n, 0, 0.5f, 1.5f);
    check(same(n, {{0, 0.5f, 60}, {0.5f, 0.5f, 60}}), "aparar deixa só o trecho, no começo");
    Notes r;
    add(r, 0, 1, {60});
    add(r, 15, 1, {62});
    rotate(r, {0, 1}, 1, 16);
    check(same(r, {{0, 1, 62}, {1, 1, 60}}), "girar dá a volta no compasso");
    group(r, {0, 1});
    check(r[0].group != 0 && r[0].group == r[1].group && wholeGroups(r, {0}).size() == 2, "agrupar, e escolher uma traz o grupo");
    ungroup(r, {0, 1});
    check(r[0].group == 0 && wholeGroups(r, {0}).size() == 1, "desagrupar");
    Notes p;
    add(p, 0, 2, {60});
    add(p, 0, 2, {60});
    add(p, 1, 2, {60});
    add(p, 4, 1, {62});
    p[3].colour = 5;
    p[3].muted = true;
    check(pick(p, {}, 0, Pick::Stacked).size() == 1 && pick(p, {}, 0, Pick::Overlapping).size() == 2, "escolher as empilhadas e as que se cruzam, menos a primeira");
    check(pick(p, {}, 0, Pick::Colour, 0, 5) == Selection{3} && pick(p, {}, 0, Pick::Muted) == Selection{3} && pick(p, {}, 0, Pick::Odd).size() == 2, "escolher por cor, mudas e ímpares");
    check(pick(p, {}, 0, Pick::One, 3).size() == 1 && pick(p, {0, 1}, 0, Pick::More, 3).size() == 3 && inverted(p, {0, 1}, 0).size() == 2, "escolher uma ao acaso, mais uma e inverter");
}

void testMotifs() {
    bool ok = true;
    for (const auto* list : {&grooves(), &cuts(), &arps()})
        for (const auto& m : *list) {
            ok = ok && m.name.isNotEmpty();
            for (const auto& n : m.notes) ok = ok && n.length > 0 && n.start >= 0 && n.start < m.length();
        }
    check(ok && near(arps()[0].length(), 3) && near(cuts()[0].length(), 1) && near(grooves()[1].length(), 16), "modelos prontos: tamanhos certos");
}
} // namespace

void testNoteTools() {
    testMotifs();
    testArticulate();
    testQuantize();
    testChop();
    testArpeggiate();
    testStrum();
    testFlam();
    testClaw();
    testLimitAndFlip();
    testLevels();
    testRandomize();
    testEdits();
}
