// Edição da Playlist: blocos, pistas, marcadores e versões da música. Os números vêm do que o FL Studio faz na tela.
#include "../app/Arrange.hpp"
#include "../app/ChannelParams.hpp"
#include <cstdio>

void check(bool ok, const char* what);

using namespace arrange;

namespace {
bool near(double a, double b, double by = 0.004) { return std::abs(a - b) < by; }

/** 120 BPM: 8 passos por segundo. Uma escada: a nota do passo k é a tecla 40 + k. */
Project ladder(int steps = 32) {
    Project p = Project::blank();
    p.tempo = 120;
    p.patterns[0].notes.clear();
    for (int k = 0; k < steps; ++k) p.patterns[0].notes.push_back({static_cast<float>(k), 1, 0, 40 + k, 0.8f});
    p.clips = {fresh(p, {ClipSource::Pattern, 0}, 0, 0)};
    return p;
}
/** Um segundo de som de cada vez: no segundo s, o valor é (s + 1) / 10. */
std::shared_ptr<const zest::SampleData> stairs(int seconds) {
    auto d = std::make_shared<zest::SampleData>();
    d->rate = 1000;
    for (int i = 0; i < seconds * 1000; ++i) d->left.push_back(static_cast<float>(i / 1000 + 1) / 10);
    d->right = d->left;
    return d;
}
/** Um projeto com um áudio de `seconds` segundos na pista 0, a partir do passo `start`. */
Project withAudio(int seconds, float start = 0) {
    Project p = Project::blank();
    p.tempo = 120;
    addAudio(p, stairs(seconds), "som", 0, start);
    return p;
}
const zest::Note* heard(const zest::Sequence& s, float step) {
    for (const auto& n : s.notes)
        if (near(n.start, step)) return &n;
    return nullptr;
}
/** Que passo da escada toca em cada passo da música, a partir de `from`; -1: nada. */
std::vector<int> played(const Project& p, int from, int count) {
    const auto s = p.sequence(Mode::Song);
    std::vector<int> out;
    for (int i = 0; i < count; ++i) {
        const auto* n = heard(s, static_cast<float>(from + i));
        out.push_back(n == nullptr ? -1 : n->key - 40);
    }
    return out;
}
bool reopened(const Project& p, Project& back, const char* name) {
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name);
    const bool ok = p.save(file).wasOk() && back.load(file).wasOk();
    file.deleteFile();
    return ok;
}
Chosen firstOnes(size_t count) {
    Chosen out;
    for (size_t i = 0; i < count; ++i) out.push_back(i);
    return out;
}

void testEdges() {
    auto p = ladder();
    drag(p, edges(p, {0}, false, false), 4);
    check(near(p.clips[0].start, 4) && near(p.clips[0].length, 28) && played(p, 3, 3) == std::vector<int>({-1, 4, 5}), "bloco: cortar pela esquerda não anda com o conteúdo");
    drag(p, edges(p, {0}, false, false), -20);
    check(near(p.clips[0].start, 0) && near(p.clips[0].skip, 0), "bloco: a ponta esquerda para no começo do conteúdo");
    drag(p, edges(p, {0}, true, false), 32);
    check(near(p.clips[0].length, 64) && p.sequence(Mode::Song).notes.size() == 32, "bloco: maior que o pattern, o resto fica vazio");
    drag(p, edges(p, {0}, true, false), -100);
    check(near(p.clips[0].length, kShortest), "bloco: o menor tem um tique");

    p = withAudio(4, 8); // 32 passos
    drag(p, edges(p, {0}, true, false), 10);
    drag(p, edges(p, {0}, false, false), -4);
    check(near(p.clips[0].start, 8) && near(p.clipLength(p.clips[0]), 32), "áudio: nenhuma ponta passa do arquivo");
    drag(p, edges(p, {0}, false, false), 8);
    drag(p, edges(p, {0}, true, false), -8);
    check(near(p.clips[0].offset, 1) && near(p.clips[0].duration, 2) && near(p.clips[0].start, 16), "áudio: cortar pelas duas pontas");
    p.clips[0].reverse = true;
    drag(p, edges(p, {0}, false, false), 8);
    check(near(p.clips[0].offset, 1) && near(p.clips[0].duration, 1), "áudio invertido: a ponta esquerda corta o fim do arquivo");
    drag(p, edges(p, {0}, true, false), 100);
    check(near(p.clips[0].offset, 0) && near(p.clips[0].duration, 2), "áudio invertido: a direita vai até o começo dele");
    p.clips[0].reverse = false;
    drag(p, edges(p, {0}, true, false), 8, true);
    check(near(p.clips[0].stretch, 1.5) && near(p.clips[0].duration, 2) && near(p.clipLength(p.clips[0]), 24), "áudio: esticar muda a duração, não o trecho");
    drag(p, edges(p, {0}, false, false), 4, true);
    check(near(p.clips[0].stretch, 1.25) && near(p.clips[0].start, 28), "áudio: esticar pela esquerda mantém o fim no lugar");

    p = ladder();
    split(p, 0, 16);
    auto pair = edges(p, {0}, true, true);
    check(pair.size() == 2 && pair[1].clip == 1 && !pair[1].end, "com Shift, o vizinho encostado entra junto");
    drag(p, pair, 4);
    check(near(p.clips[0].length, 20) && near(p.clips[1].start, 20) && near(p.clips[1].skip, 20) && p.sequence(Mode::Song).notes.size() == 32,
          "a emenda anda e nada se perde");
    pair = edges(p, {1}, false, true);
    drag(p, pair, -40);
    check(near(p.clips[0].length, kShortest) && near(p.clips[1].start, kShortest), "a emenda para quando um dos dois acaba");
}

void testMoving() {
    auto p = ladder(16);
    add(p, fresh(p, {ClipSource::Pattern, 0}, 3, 32));
    auto origin = copy(p, all(p));
    move(p, all(p), origin, -10, -2);
    check(near(p.clips[0].start, 0) && near(p.clips[1].start, 32) && p.clips[0].track == 0 && p.clips[1].track == 3, "mover: o grupo para na borda sem se deformar");
    move(p, {1}, {origin[1]}, 8, 2);
    check(near(p.clips[1].start, 40) && p.clips[1].track == 5, "mover um bloco");
    move(p, {1}, {origin[1]}, 100000, 100000);
    check(near(p.clipEnd(p.clips[1]), kMaxSongSteps) && p.clips[1].track == kTracks - 1, "mover não sai da música");

    p = ladder();
    drag(p, edges(p, {0}, true, false), -16);
    slip(p, {0}, copy(p, {0}), -4);
    check(near(p.clips[0].start, 0) && near(p.clips[0].length, 16) && played(p, 0, 2) == std::vector<int>({4, 5}), "deslizar: o conteúdo anda e as pontas ficam");
    slip(p, {0}, copy(p, {0}), 40);
    check(near(p.clips[0].skip, 0), "deslizar para no começo do conteúdo");
    p = withAudio(4);
    drag(p, edges(p, {0}, true, false), -16);
    slip(p, {0}, copy(p, {0}), -8);
    check(near(p.clips[0].offset, 1), "deslizar um áudio");
    slip(p, {0}, copy(p, {0}), -80);
    check(near(p.clips[0].offset, 2), "o áudio para no fim do arquivo");

    p = ladder(16);
    p.clips[0].start = 5.2f;
    quantize(p, {0}, 4);
    check(near(p.clips[0].start, 4), "quantizar o começo");
}

void testCutting() {
    auto p = ladder();
    check(split(p, 0, 5.5f) && p.clips.size() == 2 && near(p.clips[1].skip, 5.5) && p.sequence(Mode::Song).notes.size() == 33, "cortar um pattern em qualquer lugar");
    p.playCut = false;
    check(p.sequence(Mode::Song).notes.size() == 32, "sem tocar as notas cortadas, a do corte não recomeça");
    check(!split(p, 0, 0) && !split(p, 0, 5.5f) && !split(p, 9, 2), "não corta na ponta nem fora da lista");

    p = withAudio(4);
    p.clips[0].in.seconds = 1.5;
    p.clips[0].out.seconds = 0.5;
    p.clips[0].gain = 0.5f;
    check(split(p, 0, 8) && near(p.clips[0].duration, 1) && near(p.clips[0].in.seconds, 1) && near(p.clips[0].out.seconds, 0) && near(p.clips[1].offset, 1)
              && near(p.clips[1].in.seconds, 0) && near(p.clips[1].out.seconds, 0.5) && near(p.clips[1].gain, 0.5),
          "cortar um áudio: cada parte fica com o fade da ponta dela");
    const auto s = p.sequence(Mode::Song);
    check(s.audio.size() == 2 && !s.audio[0].out.declick && !s.audio[1].in.declick && s.audio[1].out.declick, "no corte, o som continua sem emenda");
    p.clips[1].start = 9;
    check(p.sequence(Mode::Song).audio[1].in.declick, "separados, cada ponta volta a ser amaciada");
    p = withAudio(4);
    p.clips[0].reverse = true;
    split(p, 0, 8);
    check(near(p.clips[0].offset, 3) && near(p.clips[0].duration, 1) && near(p.clips[1].offset, 0) && near(p.clips[1].duration, 3) && !p.sequence(Mode::Song).audio[1].in.declick,
          "cortar um áudio invertido");

    p = ladder();
    add(p, fresh(p, {ClipSource::Pattern, 0}, 1, 0));
    add(p, fresh(p, {ClipSource::Pattern, 0}, 2, 64));
    const auto right = slice(p, all(p), [](int track) { return 8.0f + 8.0f * static_cast<float>(track); });
    check(right.size() == 2 && near(p.clips[right[0]].start, 8) && near(p.clips[right[1]].start, 16) && p.clips.size() == 5, "fatiar em diagonal corta cada pista no lugar dela");

    p = Project::blank();
    p.tempo = 120;
    auto wave = std::make_shared<zest::SampleData>();
    wave->rate = 10000;
    for (int i = 0; i < 20000; ++i) wave->left.push_back(std::sin(6.2831853f * 100 * static_cast<float>(i) / 10000 + 0.0001f));
    wave->right = wave->left;
    addAudio(p, wave, "seno", 0, 0);
    const float at = quietNear(p, p.clips[0], 4.01f); // 0,50125 s: o zero mais perto fica em 0,5 s
    check(near(at, 4, 0.002), "achar onde o som cruza o zero");
}

void testCopies() {
    auto p = ladder(16);
    add(p, fresh(p, {ClipSource::Pattern, 0}, 1, 8));
    group(p, all(p));
    const auto [from, to] = extent(p, all(p));
    const auto made = duplicate(p, all(p), to - from);
    check(near(to - from, 24) && made.size() == 2 && near(p.clips[made[0]].start, 24) && near(p.clips[made[1]].start, 32) && p.clips[made[0]].track == 0,
          "duplicar põe a cópia logo depois do fim");
    check(p.clips[0].group > 0 && p.clips[made[0]].group > 0 && p.clips[made[0]].group != p.clips[0].group && p.clips[made[0]].group == p.clips[made[1]].group,
          "as cópias formam o grupo delas");
    check(wholeGroups(p, {0}) == Chosen({0, 1}), "um bloco leva o grupo inteiro");
    ungroup(p, {1});
    check(p.clips[0].group == 0 && p.clips[made[0]].group > 0, "desagrupar");

    p = ladder(16);
    p.clips[0].start = 20;
    const auto held = copy(p, {0});
    const auto pasted = paste(p, held, 64);
    check(pasted.size() == 1 && near(p.clips[pasted[0]].start, 68), "colar mantém o lugar dentro do compasso");
    auto lost = held;
    lost[0].pattern = 7;
    check(paste(p, lost, 0).empty(), "colar um bloco cujo pattern não existe mais não faz nada");
    p.tracks[4].content = {ClipSource::Next, 0};
    add(p, fresh(p, {ClipSource::Pattern, 0}, 4, 0));
    check(p.tracks[4].content == ClipSource{ClipSource::Pattern, 0}, "uma pista presa fica com o primeiro conteúdo que entra");
}

void testSelecting() {
    auto p = ladder(16);
    p.clips.clear();
    for (const float at : {0.0f, 8.0f, 24.0f, 40.0f, 40.0f}) add(p, fresh(p, {ClipSource::Pattern, 0}, 0, at));
    add(p, fresh(p, {ClipSource::Pattern, 0}, 1, 0));
    p.clips[2].muted = true;
    check(overlapping(p, false) == Chosen({1, 4}) && overlapping(p, true) == Chosen({4}), "achar os sobrepostos e os empilhados");
    check(muted(p) == Chosen({2}) && inverted(p, {0, 1, 2, 3}) == Chosen({4, 5}) && similar(p, {ClipSource::Pattern, 0}).size() == 6, "achar os mudos, o contrário e os do mesmo conteúdo");
    check(within(p, 16, 24) == Chosen({1}), "achar os que tocam num trecho");
    check(clipAt(p, 10, 0) == 1 && clipAt(p, 4, 0) == 0 && clipAt(p, 4, 2) == -1 && clipAt(p, 41, 0) == 4, "sob o mouse, o que começa depois fica na frente");
    addAudio(p, stairs(4), "som", 0, 0);
    check(clipAt(p, 10, 0) == 1 && clipAt(p, 10, 0, ClipSource::Audio) == 6, "o tipo em foco fica na frente");
}

void testUnique() {
    auto p = ladder();
    split(p, 0, 16);
    add(p, fresh(p, {ClipSource::Pattern, 0}, 1, 0));
    p.patterns.push_back({"Outro", {}});
    p.arrangements.push_back({});
    p.arrangements[1].clips = {fresh(p, {ClipSource::Pattern, 1}, 0, 0)};
    check(makeUnique(p, {0, 1}) && p.patterns.size() == 3 && p.clips[0].pattern == 1 && p.clips[1].pattern == 1 && p.clips[2].pattern == 0 && p.currentPattern == 1,
          "tornar único: um pattern novo para os blocos escolhidos");
    check(p.patterns[1].name == p.patterns[0].name + " #2" && p.arrangements[1].clips[0].pattern == 2, "o pattern novo entra ao lado, e as outras versões da música acompanham");

    p = withAudio(2);
    const int channel = p.clips[0].channel;
    split(p, 0, 8);
    check(makeUnique(p, {1}) && p.clips[0].channel == channel && p.clips[1].channel == channel + 1 && p.channels[static_cast<size_t>(channel + 1)].name == "som #2",
          "tornar único: um canal novo para o áudio");

    p = ladder(16);
    const int volume = 0;
    p.automation.push_back({0, kInstrumentSlot, volume, {{0, 0.25f}, {16, 0.75f}}});
    p.addAutomationBlock(0);
    check(makeUnique(p, {1}) && p.automation.size() == 2 && p.clips[1].automation == p.automation[1].id && p.automation[1].slot == kNoSlot
              && near(p.automation[1].points[1].value, 0.75) && p.sequence(Mode::Song).automation.empty(),
          "a automação copiada não move nada até alguém ligar");
}

void testMerging() {
    auto p = ladder(16);
    p.patterns.push_back({"Baixo", {{0, 4, 1, 50, 0.8f}, {8, 4, 1, 52, 0.8f}}});
    p.patterns[0].name = "Bumbo";
    p.clips.clear();
    add(p, fresh(p, {ClipSource::Pattern, 0}, 2, 16));
    add(p, fresh(p, {ClipSource::Pattern, 1}, 3, 24));
    p.clips[1].muted = true;
    drag(p, edges(p, {0}, true, false), -8);
    auto twice = p;
    const auto one = merge(p, all(p), false, " (junto)");
    check(one.size() == 1 && p.clips.size() == 1 && near(p.clips[0].start, 16) && near(p.clips[0].length, 24) && p.clips[0].track == 2, "juntar: um bloco do primeiro ao último, na pista do primeiro");
    const auto& made = p.patterns[static_cast<size_t>(p.clips[0].pattern)];
    check(made.name == "Bumbo #2 (junto)" && p.currentPattern == p.clips[0].pattern && made.notes.size() == 10 && near(made.notes[8].start, 8) && made.notes[8].muted && !made.notes[0].muted,
          "juntar: as notas no lugar, e as de um bloco mudo continuam mudas");
    check(merge(p, {0}, false, "").empty(), "um bloco só não se junta");

    duplicate(twice, all(twice), 48);
    const auto both = merge(twice, {0, 1}, true, "");
    check(both.size() == 2 && twice.clips.size() == 2 && near(twice.clips[1].start, 64) && twice.clips[0].pattern == twice.clips[1].pattern, "juntar as repetições iguais");
    add(twice, fresh(twice, {ClipSource::Pattern, 0}, 9, 4000));
    check(merge(twice, all(twice), false, "").empty(), "não junta o que não cabe num pattern");
}

void testAutomationMerging() {
    Project p = Project::blank();
    p.channels[0].config.type = zest::Instrument::Synth;
    const int cutoff = channelParamIndex(fields::own<&zest::Channel::cutoff>) + 2;
    float low = 0, high = 0;
    p.rangeOf(AutomationLane{0, kInstrumentSlot, cutoff, {}}, low, high);
    p.automation = {{0, kInstrumentSlot, 0, {{0, 0}, {16, 1}}}, {0, kInstrumentSlot, cutoff, {{0, low}, {8, high}, {16, high}}}};
    p.addAutomationBlock(0);
    p.addAutomationBlock(1);
    p.clips[0].length = 8; // o volume vai até a metade e para
    p.clips[1].start = 16;
    p.clips[1].track = 1;
    const auto valueOf = [](const zest::Sequence& s, size_t which, float step) { return zest::valueAt(s.automation[which].points, step); };
    for (const auto links : {Links::First, Links::All, Links::None}) {
        auto q = p;
        const int at = mergeAutomation(q, {0, 1}, links);
        const auto s = q.sequence(Mode::Song);
        const bool made = at >= 0 && q.clips.size() == 1 && near(q.clips[0].length, 32) && q.automation.size() == 3;
        if (links == Links::None) {
            check(made && s.automation.empty() && q.automation[2].slot == kNoSlot, "juntar automações sem ligação nenhuma");
            continue;
        }
        check(made && s.automation.size() == (links == Links::All ? 2 : 1), "juntar automações com as ligações do primeiro ou de todos");
        if (!made || s.automation.empty()) return;
        check(near(valueOf(s, 0, 4), 0.25) && near(valueOf(s, 0, 7.99f), 0.5, 0.01) && near(valueOf(s, 0, 15), 0.5) && near(valueOf(s, 0, 20), 0.5) && near(valueOf(s, 0, 30), 1),
              "a linha juntada passa pelos mesmos valores e fica parada no vazio");
        if (links == Links::All) {
            check(near(valueOf(s, 1, 30), high) && near(valueOf(s, 1, 4), low + (high - low) * 0.25f, 0.5), "cada controle anda na faixa dele");
            Project back;
            check(reopened(q, back, "zest-juntas.zestproj") && back.automation.size() == 3 && back.automation[2].others.size() == 1
                      && back.sequence(Mode::Song).automation.size() == 2,
                  "os controles de uma linha juntada são salvos");
            auto less = back;
            rack::add(less, zest::Instrument::Kick);
            less.automation[2].others[0] = {5, kInstrumentSlot, 0};
            const int channels = static_cast<int>(less.channels.size());
            less.automation[2].others[0].insert = channels - 1;
            rack::remove(less, 0);
            check(less.automation.size() == 1 && less.automation[0].insert == channels - 2 && less.automation[0].others.empty(),
                  "sem o canal do primeiro controle, a linha continua movendo os outros");
        }
    }
    // um corte no meio de uma curva mantém o desenho
    p.automation = {{0, kInstrumentSlot, 0, {{0, 0, 0.6f}, {16, 1}}}, {0, kInstrumentSlot, cutoff, {{0, low}, {16, high}}}};
    p.clips.clear();
    p.addAutomationBlock(0);
    p.addAutomationBlock(1);
    p.clips[0].length = 10;
    p.clips[1].start = 16;
    const auto before = p.sequence(Mode::Song);
    mergeAutomation(p, {0, 1}, Links::First);
    const auto after = p.sequence(Mode::Song);
    bool same = true;
    for (float at = 0; at < 9.9f; at += 0.7f) same = same && near(valueOf(before, 0, at), valueOf(after, 0, at), 0.004);
    check(same, "cortar uma curva no meio não muda o desenho dela");
}

void testChops() {
    juce::Random random(3);
    const auto after = [&](size_t how) {
        auto p = ladder();
        chop(p, {0}, how, random);
        return p;
    };
    check(chops().size() == 31, "os 31 jeitos de fatiar");
    auto p = after(1);
    check(p.clips.size() == 8 && near(p.clips[3].start, 12) && near(p.clips[3].skip, 12) && p.sequence(Mode::Song).notes.size() == 32, "fatiar em tempos não muda o que toca");
    p = after(9); // volta de 1/8
    check(p.clips.size() == 16 && played(p, 0, 5) == std::vector<int>({0, 1, 0, 1, 0}), "repetir o começo do bloco");
    p = after(14); // marchando, 1/16
    check(p.clips.size() == 32 && played(p, 3, 6) == std::vector<int>({0, 4, 4, 4, 4, 8}), "marchar repete o começo de cada tempo");
    p = after(17); // marchando, 1/6
    check(p.clips.size() == 12 && near(p.clips[1].start, 8 / 3.0) && near(p.clips[1].skip, 0) && near(p.clips[3].start, 8) && near(p.clips[3].skip, 8), "1/6 fecha a cada dois tempos");
    p = after(26);
    check(played(p, 0, 16) == std::vector<int>({0, 1, 2, 3, 0, 1, 2, 3, 8, 9, 8, 9, 12, 12, 12, 12}) && played(p, 16, 2) == std::vector<int>({16, 17}), "gago 1");
    p = after(30);
    check(played(p, 0, 16) == std::vector<int>({0, 1, 0, 2, 3, 2, 6, 7, 6, 8, 9, 8, 12, 13, 12, 14}), "perdendo o passo");
    p = after(25);
    auto order = played(p, 0, 32);
    bool beats = true;
    for (size_t i = 0; i < 32; i += 4) beats = beats && order[i] % 4 == 0 && order[i + 3] == order[i] + 3;
    const bool moved = order != played(ladder(), 0, 32);
    std::sort(order.begin(), order.end());
    check(beats && moved && order.front() == 0 && order.back() == 31 && std::unique(order.begin(), order.end()) == order.end(), "embaralhar usa cada tempo uma vez");
    bool full = true;
    for (size_t how = 0; how < chops().size(); ++how) {
        p = after(how);
        float covered = 0;
        for (const auto& c : p.clips) covered += c.length;
        full = full && near(covered, 32, 0.05) && near(extent(p, all(p)).second, 32, 0.01);
    }
    check(full, "nenhum jeito deixa buraco nem passa do fim");
    p = ladder();
    drag(p, edges(p, {0}, true, false), -26); // seis passos
    chop(p, {0}, 21, random);
    check(p.sequence(Mode::Song).notes.size() == 6 && near(extent(p, all(p)).second, 6), "num bloco curto, só entra o que existe nele");
    p = ladder();
    p.clips[0].length = kMaxSongSteps;
    check(chop(p, {0}, 6, random).empty() && p.clips.size() == 1, "fatias demais: nada muda");

    p = withAudio(4);
    chop(p, {0}, 0, random);
    check(p.clips.size() == 2 && near(p.clips[1].offset, 2) && near(p.clips[1].start, 16), "fatiar um áudio em compassos");
    p.channels[static_cast<size_t>(p.clips[0].channel)].file.regions = {0.125f, 0.75f};
    p.clips = {fresh(p, sourceOf(p.clips[0]), 0, 0)};
    check(chopRegions(p, {0}).size() == 3 && near(p.clips[1].offset, 0.5) && near(p.clips[2].offset, 3) && near(p.clips[2].start, 24), "fatiar nos trechos marcados no arquivo");
    p.clips = {fresh(p, sourceOf(p.clips[0]), 0, 0)};
    p.clips[0].reverse = true;
    chopRegions(p, {0});
    check(p.clips.size() == 3 && near(p.clips[1].start, 8) && near(p.clips[0].offset, 3) && near(p.clips[1].offset, 0.5), "e de trás para a frente também");

    auto loop = std::make_shared<zest::SampleData>();
    loop->rate = 8000;
    loop->left.assign(16000, 0.0f);
    for (const size_t at : {size_t(0), size_t(4000), size_t(10000)})
        for (size_t i = 0; i < 1500; ++i) loop->left[at + i] = 0.8f * std::exp(-static_cast<float>(i) / 300.0f) * ((i / 4) % 2 ? 1.0f : -1.0f);
    loop->right = loop->left;
    p = Project::blank();
    p.tempo = 120;
    addAudio(p, loop, "loop", 0, 0);
    check(chopBeats(p, {0}, 0.5f).size() == 3 && near(p.clips[1].start, 4, 0.1) && near(p.clips[2].start, 10, 0.1), "fatiar onde começa cada batida");
}

void testTime() {
    auto p = ladder(16);
    for (const float at : {16.0f, 24.0f, 40.0f}) add(p, fresh(p, {ClipSource::Pattern, 0}, static_cast<int>(at) / 8, at));
    p.markers = {{0, "Um"}, {16, "Dois"}, {40, "Tres"}};
    p.tempoChanges = {{40, 90}};
    auto q = p;
    auto moved = insertSpace(q, 24, 32, false);
    check(moved == Chosen({2, 3}) && near(q.clips[2].start, 32) && near(q.clips[1].start, 16) && near(q.clips[1].length, 16) && near(q.markers[2].step, 48) && near(q.markers[1].step, 16)
              && near(q.tempoChanges[0].step, 48),
          "abrir espaço: o que começa ali anda, e o que passa por ali fica inteiro");
    q = p;
    moved = insertSpace(q, 24, 32, true);
    check(moved.size() == 3 && near(q.clips[1].length, 8) && near(q.clips.back().start, 32) && near(q.clips.back().skip, 8), "cortar e abrir espaço");
    q = p;
    moved = deleteSpace(q, 20, 44);
    const auto left = [&](int track) {
        std::vector<float> out;
        for (const auto& c : q.clips)
            if (c.track == track) out.insert(out.end(), {c.start, c.length, c.skip});
        return out;
    };
    check(left(2) == std::vector<float>({16, 4, 0}) && left(3).empty() && left(5) == std::vector<float>({20, 12, 4}) && moved.size() == 1 && q.markers.size() == 2
              && near(zest::tempoAt(q.tempo, q.tempoChanges, 30), 90) && near(zest::tempoAt(q.tempo, q.tempoChanges, 10), 120),
          "apagar um trecho corta nas pontas, puxa o resto e mantém o tempo dele");
    q = p;
    setMeter(q, 32, 0, {3, 4});
    deleteSpace(q, 24, 48);
    check(q.meterAt(30).meter.numerator == 3 && q.meterAt(20).meter.numerator == 4 && near(q.meterAt(30).start, 24), "o compasso do que vinha depois também é mantido");
    q = p;
    trim(q, 24, 48);
    check(near(extent(q, all(q)).first, 0) && near(extent(q, all(q)).second, 24) && q.clips.size() == 3 && q.markers.size() == 1 && q.markers[0].name == "Tres" && near(q.markers[0].step, 16),
          "deixar só o trecho, no começo da música");
    q = ladder();
    trimOutside(q, {0}, 8, 20);
    check(near(q.clips[0].start, 8) && near(q.clips[0].length, 12) && near(q.clips[0].skip, 8), "tirar de um bloco o que está fora do trecho");

    // o bloco que atravessa a divisa é cortado, e as duas partes trocam de lugar com os trechos
    q = ladder(16);
    q.clips[0].start = 12;
    q.markers = {{0, "A"}, {16, "B"}, {48, "C"}};
    q.tempoChanges = {{16, 90}};
    check(moveSection(q, 1, -1) && q.clips.size() == 2 && near(q.clips[0].start, 44) && near(q.clips[0].length, 4) && near(q.clips[1].start, 0) && near(q.clips[1].skip, 4)
              && q.markers[0].name == "B" && q.markers[1].name == "A" && near(q.markers[1].step, 32) && near(q.markers[2].step, 48) && near(q.tempoChanges[0].step, 0),
          "trocar um trecho de lugar com o vizinho");
    check(!moveSection(q, 0, -1) && !moveSection(q, 2, 1), "o primeiro e o último não têm com quem trocar");

    q = ladder(16);
    setMeter(q, 32, 64, {3, 4});
    check(q.markers.size() == 2 && q.meterAt(40).meter.numerator == 3 && q.meterAt(70).meter.numerator == 4 && q.sequence(Mode::Song).meters.size() == 2, "um compasso só num trecho: depois dele volta o de antes");
    put(q.markers, {32, "Ponte"});
    put(q.markers, {32, "Verso"});
    check(q.markers.size() == 3 && q.markers[1].name == "Verso", "dois nomes no mesmo lugar: vale o último");
}

void testTracks() {
    auto p = ladder(16);
    p.clips.clear();
    for (int t = 0; t < 6; ++t) add(p, fresh(p, {ClipSource::Pattern, 0}, t, static_cast<float>(t)));
    for (int t = 0; t < 6; ++t) p.tracks[static_cast<size_t>(t)].name = juce::String(t);
    p.tracks[2].grouped = p.tracks[3].grouped = true; // 1 comanda 2 e 3
    p.mutedTracks[4] = true;
    const auto names = [](const Project& q) {
        juce::String out;
        for (int t = 0; t < 9; ++t) out << (q.tracks[static_cast<size_t>(t)].grouped ? "+" : "") << (q.tracks[static_cast<size_t>(t)].name.isEmpty() ? "." : q.tracks[static_cast<size_t>(t)].name) << " ";
        return out.trim();
    };
    check(family(p, 3) == std::pair(1, 3) && family(p, 4) == std::pair(4, 4), "o grupo de uma pista");
    auto q = p;
    check(insertTrack(q, 2) && names(q) == "0 1 +. +2 +3 4 5 . ." && q.clips[2].track == 3 && q.mutedTracks[5] && !q.mutedTracks[4], "uma pista nova no meio de um grupo entra nele");
    q = p;
    add(q, fresh(q, {ClipSource::Pattern, 0}, kTracks - 1, 0));
    check(!insertTrack(q, 0) && q.clips.back().track == kTracks - 1, "sem lugar no fim, nada anda");
    q = p;
    deleteTracks(q, {1, 4});
    check(names(q) == "0 2 +3 5 . . . . ." && q.clips.size() == 4 && q.clips[3].track == 3 && !q.mutedTracks[4], "sem a que comandava, a primeira do grupo comanda");
    q = p;
    check(moveTrack(q, 1, 1) == 2 && names(q) == "0 4 1 +2 +3 5 . . ." && q.mutedTracks[1] && q.clips[1].track == 2, "a pista que comanda leva o grupo");
    q = p;
    check(moveTrack(q, 4, -1) == 1 && names(q) == "0 4 1 +2 +3 5 . . .", "uma pista sozinha pula o grupo");
    q = p;
    check(moveTrack(q, 3, -1) == 2 && names(q) == "0 1 +3 +2 4 5 . . ." && moveTrack(q, 2, -1) == 2 && moveTrack(q, 0, -1) == 0, "dentro do grupo, só até a borda dele");

    q = p;
    q.tracks[3].content = {ClipSource::Pattern, 0};
    check(cloneTracks(q, {3}, {}) == 4 && names(q) == "0 1 +2 +3 +3 4 5 . ." && q.patterns.size() == 2 && q.clips.size() == 7 && q.clips[6].track == 4 && q.clips[6].pattern == 1
              && q.clips[3].pattern == 0 && q.tracks[4].content.index == 1,
          "copiar uma pista: a cópia entra embaixo, com um pattern só dela");
    q = p;
    check(cloneTracks(q, {1}, {false, false, false}) == 4 && names(q) == "0 1 +2 +3 1 4 5 . ." && q.patterns.size() == 1, "a cópia de quem comanda vai depois do grupo");

    p.patterns.push_back({"Outro", {}});
    p.clips = {{1, 0, 0}, {0, 0, 16}, {0, 0, 32}, {1, 1, 0}, {0, 1, 16}};
    check(commonContent(p, 0) == ClipSource{ClipSource::Pattern, 0} && commonContent(p, 1) == ClipSource{ClipSource::Pattern, 1} && commonContent(p, 2).kind == ClipSource::Nothing,
          "o conteúdo mais comum da pista; no empate, o primeiro");

    p.tracks[5] = {"Voz", 0xff336699};
    p.tracks[5].mode = TrackInfo::Instrument;
    p.tracks[5].target = 2;
    p.channels[2].config.insert = 6;
    spread(p, 5);
    check(p.channels[2].name == "Voz" && p.inserts[6].name == "Voz" && p.inserts[6].colour == 0xff336699, "uma pista de instrumento dá o nome ao canal e ao mixer");
    setSource(p, {ClipSource::Audio, 2}, "Coro", 0xff112233);
    check(p.tracks[5].name == "Coro" && p.tracks[5].colour == 0xff112233, "e o contrário também");
    rack::remove(p, 0);
    check(p.tracks[5].target == 1, "ela segue o canal quando ele muda de lugar");
    rack::remove(p, 1);
    check(p.tracks[5].mode == TrackInfo::Free, "e fica livre quando ele sai");
}

void testVersions() {
    auto p = ladder(16);
    p.markers = {{0, "Verso"}};
    check(addArrangement(p, true) && p.arrangements.size() == 2 && p.currentArrangement == 1 && p.clips.size() == 1 && p.arrangementName(1) == "Arrangement #2", "copiar a versão da música");
    p.clips[0].start = 16;
    p.useArrangement(0);
    check(near(p.clips[0].start, 0) && near(p.arrangement(1).clips[0].start, 16), "cada versão tem os blocos dela");
    p.patterns.push_back({"Outro", {}});
    addArrangement(p, false);
    check(p.clips.empty() && p.arrangements.size() == 3, "uma versão vazia");
    p.useArrangement(0);
    Project back;
    check(reopened(p, back, "zest-versoes.zestproj") && back.arrangements.size() == 3 && back.currentArrangement == 0 && near(back.arrangement(1).clips[0].start, 16)
              && back.arrangementName(1) == "Arrangement #2" && back.markers.size() == 1,
          "as versões da música são salvas");
    patterns::remove(back, 0);
    check(back.clips.empty() && back.arrangement(1).clips.empty(), "apagar um pattern tira os blocos dele de todas as versões");

    auto q = p;
    bring(q, 1, 32, Blend::Merge);
    check(q.clips.size() == 2 && near(q.clips[1].start, 48) && q.markers.size() == 2 && near(q.markers[1].step, 32), "trazer outra versão por cima");
    q = p;
    q.clips[0].start = 40;
    bring(q, 1, 32, Blend::Insert);
    check(near(q.clips[0].start, 72) && near(q.clips[1].start, 48), "trazer abrindo espaço");
    q = p;
    bring(q, 1, 0, Blend::Replace);
    check(q.clips.size() == 1 && near(q.clips[0].start, 16), "trazer no lugar desta");
    q = p;
    q.useArrangement(1);
    removeArrangement(q);
    check(q.arrangements.size() == 2 && q.currentArrangement == 0 && near(q.clips[0].start, 0) && q.arrangement(1).clips.empty(), "apagar uma versão");
    removeArrangement(q);
    removeArrangement(q);
    check(q.arrangements.size() == 1 && q.clips.empty(), "a última só é esvaziada");

    History history;
    q = p;
    q.loopOn = true;
    q.loopStart = 8;
    q.loopEnd = 24;
    history.checkpoint(q);
    q.clips.clear();
    q.loopStart = 16;
    history.undo(q);
    check(q.clips.size() == 1 && q.loopOn && near(q.loopStart, 16), "desfazer não mexe no trecho escolhido");
}

/** Tudo o que um bloco, uma pista e uma linha guardam. */
void testSaving() {
    auto p = withAudio(4, 3);
    p.clips.push_back({0, 499, 20.5f, 7.25f});
    p.clips[1].skip = 1.5f;
    p.clips[1].group = 4;
    auto& a = p.clips[0];
    a.in = {0.4, true, zest::FadeCurve::Linear, -0.5f, ClipFade::Off};
    a.out = {0.2, false, zest::FadeCurve::Smooth, 0.25f, ClipFade::Automatic};
    a.pan = -0.5f;
    a.pitch = 3;
    a.reverse = true;
    a.stretch = 1.5f;
    a.gain = 2;
    a.offset = 0.5;
    a.duration = 3;
    p.tracks[499] = {juce::String::fromUTF8("Última"), 0xff00ff00, true, true, true, 1.5f, 80, {ClipSource::Pattern, 0}, TrackInfo::Audio, 9, true};
    p.automation.push_back({3, 0, 0, {{0, 0.5f, 0.25f, zest::Bend::Wave}, {8, 1}}});
    p.automation.back().id = 7;
    p.automation.back().name = "Volume";
    p.automation.back().colour = 0xff123456;
    p.autoCrossfade = p.playCut = false;
    p.loopOn = true;
    p.loopStart = 4;
    p.loopEnd = 12;
    Project back;
    const bool open = reopened(p, back, "zest-blocos.zestproj");
    check(open && back.clips.size() == 2, "o projeto volta com os blocos");
    if (!open || back.clips.size() != 2) return;
    const auto &b = back.clips[0], &m = back.clips[1];
    check(near(b.in.seconds, 0.4) && b.in.manual && b.in.curve == zest::FadeCurve::Linear && near(b.in.tension, -0.5) && b.in.declick == ClipFade::Off && near(b.out.seconds, 0.2)
              && !b.out.manual && b.out.declick == ClipFade::Automatic && near(b.pan, -0.5) && near(b.pitch, 3) && b.reverse && near(b.stretch, 1.5) && near(b.gain, 2) && near(b.offset, 0.5)
              && near(b.duration, 3),
          "fades, lado, tom, sentido e tamanho de um áudio são salvos");
    check(near(m.skip, 1.5) && m.group == 4 && near(m.length, 7.25) && m.track == 499, "o corte e o grupo de um bloco são salvos");
    const auto& t = back.tracks[499];
    check(t.name == juce::String::fromUTF8("Última") && t.grouped && t.collapsed && near(t.size, 1.5) && near(t.height, 80) && t.content == ClipSource{ClipSource::Pattern, 0} && t.mode == TrackInfo::Audio
              && t.target == 9,
          "o jeito de cada pista é salvo");
    check(back.automation.size() == 1 && back.automation[0].name == "Volume" && back.automation[0].colour == 0xff123456 && back.automation[0].points[0].bend == zest::Bend::Wave,
          "o nome, a cor e as curvas da automação são salvos");
    check(!back.autoCrossfade && !back.playCut && back.loopOn && near(back.loopStart, 4) && near(back.loopEnd, 12), "as opções da música são salvas");
}

/** Um projeto da versão 11: os blocos repetiam o pattern e o compasso tinha uma lista só dele. */
void testOlderFile() {
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-antigo.zestproj");
    auto p = ladder(16);
    p.save(file);
    auto data = juce::JSON::parse(file);
    auto* root = data.getDynamicObject();
    root->setProperty("version", 11);
    for (const char* key : {"arrangements", "currentArrangement", "autoCrossfade", "playCut"}) root->removeProperty(key);
    root->setProperty("clips", juce::JSON::parse("[[0,1,16,40,false],[0,2,0,8,true]]"));
    root->setProperty("mutedTracks", juce::JSON::parse("[3]"));
    root->setProperty("tracks", juce::JSON::parse("[[1,\"Bateria\",4281558681,false],[2,\"Eco\",0,true]]"));
    root->setProperty("markers", juce::JSON::parse("[[16,\"Verso\"]]"));
    root->setProperty("meterMap", juce::JSON::parse("[[32,3,4]]"));
    root->setProperty("tempoMap", juce::JSON::parse("[[32,90,false]]"));
    root->setProperty("loop", juce::JSON::parse("[true,16,32]"));
    file.replaceWithText(juce::JSON::toString(data));
    Project back;
    juce::String warning;
    const auto result = back.load(file, &warning);
    file.deleteFile();
    check(result.wasOk() && back.clips.size() == 4 && near(back.clips[0].start, 16) && near(back.clips[0].length, 16), "um projeto antigo abre");
    if (result.failed() || back.clips.size() != 4) return;
    check(back.sequence(Mode::Song).notes.size() == 40 && near(extent(back, all(back)).second, 56), "um bloco que repetia vira um para cada volta");
    check(back.mutedTracks[3] && back.trackName(1) == "Bateria" && back.tracks[2].grouped && back.loopOn && near(back.loopStart, 16) && back.meterAt(40).meter.numerator == 3
              && back.markers.size() == 2 && near(zest::tempoAt(back.tempo, back.tempoChanges, 33), 90),
          "pistas, marcadores, compassos e tempos antigos continuam no lugar");
}

void testAudioLayers() {
    Project p = Project::blank();
    p.tempo = 120;
    auto one = std::make_shared<zest::SampleData>();
    one->rate = 1000;
    one->left.assign(2001, 0.5f);
    one->right = one->left;
    check(addAudio(p, one, "a", 0, 0) >= 0 && addAudio(p, one, "b", 0, 8) >= 0, "dois áudios na mesma pista");
    auto s = p.sequence(Mode::Song);
    check(s.audio.size() == 2 && near(s.audio[0].out.seconds, 1, 0.01) && near(s.audio[1].in.seconds, 1, 0.01) && p.clips[0].out.seconds == 0,
          "áudios sobrepostos se emendam sozinhos, sem mudar os blocos");
    fade(p, p.clips[0], p.clips[0], 12, true);
    s = p.sequence(Mode::Song);
    check(p.clips[0].out.manual && near(s.audio[0].out.seconds, 0.5, 0.01), "um fade puxado com o mouse vale no lugar do automático");
    p.autoCrossfade = false;
    check(near(p.sequence(Mode::Song).audio[1].in.seconds, 0), "sem a emenda automática, os dois se somam");
    fade(p, p.clips[1], p.clips[1], 100, false);
    check(near(p.clips[1].in.seconds, 2, 0.01), "o fade não passa do bloco");
}
/** O símbolo escolhido: fica no projeto e anda junto da pista e do canal dela, como o nome e a cor. */
void testIcons() {
    Project p;
    p.channels[0].icon = "kick";
    p.tracks[2].icon = "guitar";
    p.insert(3).icon = "in";
    p.automation.push_back({3, 0, 0, {{0, 0.5f}, {8, 1}}});
    p.automation.back().id = 7;
    setIcon(p, {ClipSource::Automation, 7}, "points");
    check(iconOf(p, {ClipSource::Automation, 7}) == "points" && iconOf(p, {ClipSource::Audio, 0}) == "kick" && iconOf(p, {ClipSource::Pattern, 0}).isEmpty(), "símbolo: canais e automações têm, patterns não");
    const auto back = std::make_unique<Project>();
    check(reopened(p, *back, "zest-simbolos.zestproj") && back->channels[0].icon == "kick" && back->tracks[2].icon == "guitar" && back->insert(3).icon == "in" && iconOf(*back, {ClipSource::Automation, 7}) == "points", "símbolo: volta com o projeto");
    p.tracks[4].mode = TrackInfo::Audio, p.tracks[4].target = 3;
    gather(p);
    check(p.tracks[4].icon == "in", "símbolo: a pista de áudio mostra o do canal do mixer");
    p.tracks[4].icon = "out";
    spread(p, 4);
    check(p.insert(3).icon == "out", "símbolo: trocar na pista troca no mixer");
}
} // namespace

void testArrange() {
    testIcons();
    testEdges();
    testMoving();
    testCutting();
    testCopies();
    testSelecting();
    testUnique();
    testMerging();
    testAutomationMerging();
    testChops();
    testTime();
    testTracks();
    testVersions();
    testSaving();
    testOlderFile();
    testAudioLayers();
}
