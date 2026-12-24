// Edição de notas e desfazer/refazer.
#include "../app/Presets.hpp"
#include "../app/ChannelParams.hpp"
#include "../app/Editing.hpp"
#include "../app/MixerSync.hpp"
#include "../app/SampleEdit.hpp"
#include "../app/Lfo.hpp"
#include "../app/Analysis.hpp"
#include <cstdio>
#include <unordered_map>

static int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
    if (!ok) ++failures;
}
static bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

/** Uma senoide de 1 segundo, com 0,1 s de silêncio em cada ponta. */
static zest::SampleData tone(float hz) {
    zest::SampleData d;
    d.rate = 44100;
    d.left.assign(52920, 0.0f);
    for (size_t i = 0; i < 44100; ++i) d.left[4410 + i] = 0.5f * std::sin(6.2831853f * hz * static_cast<float>(i) / 44100.0f);
    d.right = d.left;
    return d;
}
/** Frequência medida contando as subidas pelo zero no meio do áudio. */
static float measured(const zest::SampleData& d) {
    const size_t from = d.left.size() / 4, to = d.left.size() * 3 / 4;
    int ups = 0;
    for (size_t i = from + 1; i < to; ++i) ups += d.left[i - 1] < 0 && d.left[i] >= 0;
    return static_cast<float>(ups) * d.rate / static_cast<float>(to - from);
}
static void testSampleEditing() {
    const auto d = tone(440);
    const auto twice = sample::reverse(sample::reverse(d, {100, 9000}), {100, 9000});
    check(twice.left == d.left && sample::reverse(d, {}).left.front() == d.left.back(), "áudio: inverter");
    check(std::abs(sample::peak(sample::normalise(d, {})) - 0.98f) < 0.001f, "áudio: normalizar");
    const auto faded = sample::fadeIn(d, {4410, 48510});
    check(std::abs(faded.left[4410]) < 1.0e-6f && sample::peak(faded, {4410, 6000}) < 0.05f && faded.left[40000] != 0, "áudio: fade");
    check(sample::crop(d, {100, 600}).left.size() == 500 && sample::remove(d, {100, 600}).left.size() == d.left.size() - 500
              && sample::peak(sample::silence(d, {0, 20000}), {0, 20000}) == 0,
          "áudio: recortar, apagar e silenciar um trecho");
    const auto trimmed = sample::trimSilence(d);
    check(std::abs(static_cast<int>(trimmed.left.size()) - 44100) < 100, "áudio: aparar o silêncio");
    for (const double ratio : {0.5, 1.5, 2.0}) {
        const auto s = sample::stretch(trimmed, ratio);
        check(std::abs(static_cast<double>(s.left.size()) - static_cast<double>(trimmed.left.size()) * ratio) < 2
                  && std::abs(measured(s) - 440) < 9 && sample::peak(s) < 0.56f && sample::peak(s) > 0.4f,
              "áudio: esticar muda a duração e mantém o tom");
    }
    const auto up = sample::pitch(trimmed, 12), down = sample::pitch(trimmed, -5);
    check(up.left.size() == trimmed.left.size() && std::abs(measured(up) - 880) < 18, "áudio: uma oitava acima, mesma duração");
    check(down.left.size() == trimmed.left.size() && std::abs(measured(down) - 329.6f) < 7, "áudio: cinco semitons abaixo");
    zest::SampleData tiny;
    tiny.left = tiny.right = {0.1f, 0.2f, 0.3f};
    check(sample::stretch(tiny, 2).left.size() == 3 && sample::pitch(tiny, 3).left.size() == 3 && sample::remove(tiny, {}).left.size() == 3
              && sample::trimSilence(tiny).left.size() == 3,
          "áudio: um som minúsculo não quebra nada");
}

static void testLayers() {
    Project p = Project::blank();
    p.patterns = {{"A", {{0, 1, 0, 60, 0.8f}}}, {"B", {{20, 1, 0, 62, 0.8f}}}, {"C", {{4, 1, 0, 64, 0.8f}}}};
    const auto one = p.layered({0});
    const auto both = p.layered({0, 1});
    check(one.length == 16 && one.notes.size() == 1 && both.length == 32 && both.notes.size() == 3,
          "performance: juntos, o pattern curto se repete até o fim do longo");
    check(p.layered({7, -1}).notes.empty() && p.layered({}).length == 16, "performance: pattern que não existe é ignorado");
}

static void testWaves() {
    bool ok = true;
    for (int s = 0; s < 5; ++s) {
        const auto points = lfo::wave(static_cast<lfo::Shape>(s), 16, 64, 0.2f, 0.8f);
        ok = ok && points.size() >= 8;
        for (size_t i = 0; i < points.size(); ++i)
            ok = ok && points[i].value >= 0.2f - 0.001f && points[i].value <= 0.8f + 0.001f && points[i].step <= 64
                 && (i == 0 || points[i].step >= points[i - 1].step);
    }
    check(ok, "ondas: dentro do alcance e em ordem");
    const auto sine = lfo::wave(lfo::Shape::Sine, 16, 64, 0, 1);
    check(near(sine[0].value, 0.5f) && near(sine[2].value, 1) && near(sine[6].value, 0) && near(sine.back().step, 64),
          "ondas: o seno sobe, desce e fecha no fim");
    check(lfo::wave(lfo::Shape::Square, 4, 16000, 0, 1).size() <= lfo::kMaxPoints && lfo::wave(lfo::Shape::Sine, 0, 64, 0, 1).empty(),
          "ondas: respeitam o limite de pontos");
}

static void testNoteEffects() {
    Project p = Project::blank();
    p.patterns = {{"A", {{0, 4, 0, 60, 0.8f}, {0, 4, 1, 40, 0.8f}}}};
    p.channels[0].chord = 1;
    auto s = p.sequence();
    int mine = 0;
    for (const auto& n : s.notes) mine += n.channel == 0;
    check(s.notes.size() == 4 && mine == 3, "efeito de nota: o acorde soma duas notas, só no canal dele");
    p.channels[0].config.arp.direction = zest::Arpeggio::Up;
    const auto heard = p.afterEffects(p.sequence());
    std::vector<int> keys;
    for (const auto& n : heard)
        if (n.channel == 0) keys.push_back(n.key);
    check(keys == std::vector<int>{60, 64, 67, 60} && heard.size() == 5 && p.patterns[0].notes.size() == 2 && near(heard.back().start, 3),
          "efeito de nota: o arpejo sobe o acorde sem mexer no que está escrito");

    p.linkController({7, MidiLink::ChannelVolume, 1});
    p.linkController({10, MidiLink::ChannelPan, 1});
    check(p.applyController(7, 0.5f) && near(p.channels[1].config.volume, zest::volumeGain(0.5f)) && p.applyController(10, 1.0f)
              && near(p.channels[1].config.pan, 1) && !p.applyController(99, 1),
          "MIDI: o botão ligado mexe no controle certo");
    p.linkController({7, MidiLink::Tempo, 0});
    check(p.midiLinks.size() == 2 && p.applyController(7, 0.5f) && near(p.tempo, 130), "MIDI: religar um botão troca o destino");
    rack::remove(p, 0);
    check(p.midiLinks.size() == 2 && p.midiLinks[0].channel == 0, "MIDI: apagar um canal acompanha as ligações");

    p.channels[0].chord = 2;
    p.channels[0].config.arp = {zest::Arpeggio::Bounce, 2, 0.5f, true, 3, 2, 7};
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-efeitos-de-nota.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.channels[0].chord == 2 && near(back.channels[0].config.arp.time, 2)
              && back.channels[0].config.arp.direction == zest::Arpeggio::Bounce && back.channels[0].config.arp.chord == 7
              && back.midiLinks.size() == 2 && back.midiLinks[1].controller == 7,
          "efeitos de nota e ligações MIDI são salvos no projeto");
    file.deleteFile();
}

static void testClipMute() {
    Project p = Project::blank();
    p.patterns = {{"A", {{0, 1, 0, 60, 0.8f}}}};
    p.clips = {{0, 0, 0, 16}, {0, 1, 16, 16}};
    p.clips[1].muted = true;
    check(p.sequence(Mode::Song).notes.size() == 1, "bloco silenciado não toca, os outros sim");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-bloco-mudo.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.clips.size() == 2 && !back.clips[0].muted && back.clips[1].muted,
          "bloco silenciado continua assim ao reabrir");
    file.deleteFile();
}

static void testMoreMagic() {
    edit::Notes chord{{0, 4, 0, 60, 0.8f}, {0, 4, 0, 64, 0.8f}, {0, 4, 0, 67, 0.8f}, {8, 1, 0, 50, 0.8f}};
    edit::invert(chord, {0, 1, 2, 3});
    check(chord[0].key == 72 && chord[1].key == 64 && chord[2].key == 67 && chord[3].key == 50,
          "inverter acorde: só a grave sobe, nota sozinha fica");
    edit::Notes line{{0, 1, 0, 60, 0.8f}, {1, 1, 0, 62, 0.8f}, {2, 1, 0, 67, 0.8f}};
    edit::mirror(line, {0, 1, 2});
    check(line[0].key == 67 && line[1].key == 65 && line[2].key == 60, "espelhar melodia");
    edit::Notes loose{{0, 3.7f, 0, 60, 0.8f}, {4, 0.2f, 0, 60, 0.8f}};
    edit::quantizeEnds(loose, {0, 1}, 1);
    check(near(loose[0].length, 4) && near(loose[1].length, 1), "quantizar o fim das notas");
}

static void testAnalysis() {
    std::vector<float> sine(2048), flipped(2048);
    for (int i = 0; i < 2048; ++i) { // 64 ciclos exatos
        sine[static_cast<size_t>(i)] = std::sin(6.2831853f * 64.0f * static_cast<float>(i) / 2048.0f);
        flipped[static_cast<size_t>(i)] = -sine[static_cast<size_t>(i)];
    }
    const auto bands = analysis::spectrum(sine.data(), 2048);
    size_t best = 0;
    for (size_t i = 0; i < bands.size(); ++i)
        if (bands[i] > bands[best]) best = i;
    check(best == 64 && std::abs(bands[64] - 1) < 0.02f && bands[200] < 0.001f, "analisador: o espectro acha a nota");
    check(std::abs(analysis::rms(sine.data(), 2048) - 0.7071f) < 0.001f && std::abs(analysis::decibels(1.0f)) < 0.001f,
          "analisador: volume RMS");
    check(analysis::correlation(sine.data(), sine.data(), 2048) > 0.999f
              && analysis::correlation(sine.data(), flipped.data(), 2048) < -0.999f,
          "analisador: correlação estéreo");
}

static void testClipShaping() {
    Project p = Project::blank();
    p.tempo = 120; // 8 passos por segundo
    auto one = std::make_shared<zest::SampleData>();
    one->rate = 1000;
    one->left.assign(2001, 0.5f);
    one->right = one->left;
    check(arrange::addAudio(p, one, "a", 0, 0) >= 0 && arrange::addAudio(p, one, "b", 0, 8) >= 0, "dois áudios na mesma pista");
    auto s = p.sequence(Mode::Song);
    check(s.audio.size() == 2 && std::abs(s.audio[0].fadeOut - 1) < 0.01 && std::abs(s.audio[1].fadeIn - 1) < 0.01
              && s.audio[0].curve == zest::FadeCurve::Power && p.clips[0].fadeOut == 0,
          "áudios sobrepostos se emendam sozinhos, sem mudar os blocos");
    p.clips[0].gain = 0.5f;
    p.clips[1].curve = zest::FadeCurve::Smooth;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-bloco-ganho.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && near(back.clips[0].gain, 0.5f)
              && back.clips[1].curve == zest::FadeCurve::Smooth,
          "volume e curva do bloco são salvos");
    file.deleteFile();
    p.clips[1].start = 32; // agora separados: 0-2 s e 4-6 s
    {
        Project other = p;
        other.channels[static_cast<size_t>(other.clips[1].channel)].config.insert = 7;
        other.inserts[7].low = 6;
        check(arrange::consolidate(other, 0) < 0 && other.clips.size() == 2, "não junta áudios com efeitos de mixer diferentes");
    }
    p.clips[1].curve = zest::FadeCurve::Linear;
    const int joined = arrange::consolidate(p, 0);
    check(joined >= 0 && p.clips.size() == 1 && std::abs(p.clips[0].duration - 6) < 0.01, "juntar deixa um bloco do começo ao fim");
    if (joined >= 0) {
        const auto& d = *p.channels[static_cast<size_t>(p.clips[0].channel)].sample;
        check(std::abs(d.left[500] - 0.25f) < 0.01f && std::abs(d.left[3000]) < 0.001f && std::abs(d.left[4500] - 0.5f) < 0.01f,
              "o áudio juntado mantém volumes e o silêncio entre eles");
    }
}

static void testSlicing() {
    sample::Data d;
    d.rate = 8000;
    d.left.assign(16000, 0.0f);
    for (const size_t at : {size_t(0), size_t(4000), size_t(10000)}) // três batidas
        for (size_t i = 0; i < 1500; ++i)
            d.left[at + i] = 0.8f * std::exp(-static_cast<float>(i) / 300.0f) * ((i / 4) % 2 ? 1.0f : -1.0f);
    d.right = d.left;
    const auto starts = sample::onsets(d);
    check(starts.size() == 3 && starts[0] == 0 && std::abs(static_cast<int>(starts[1]) - 4000) <= 80
              && std::abs(static_cast<int>(starts[2]) - 10000) <= 80,
          "fatiar acha o começo de cada som");
    Project p = Project::blank();
    auto& k = p.channels[0].config;
    k.type = zest::Instrument::Sampler;
    p.channels[0].sample = std::make_shared<const zest::SampleData>(d);
    k.sampleMode = zest::SampleMode::Slices;
    k.slices = 2;
    k.slice[1] = 0.25f;
    k.loopStart = 0.1f;
    k.sampleCutoff = 900;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-fatias.zestproj");
    Project back;
    const bool saved = p.save(file).wasOk() && back.load(file).wasOk();
    const auto& b = back.channels[0].config;
    check(saved && b.sampleMode == zest::SampleMode::Slices && b.slices == 2 && near(b.slice[1], 0.25f) && near(b.loopStart, 0.1f)
              && near(b.sampleCutoff, 900),
          "modo, fatias, loop e filtro do sampler são salvos");
    file.deleteFile();
}

static void testWarp() {
    Project p = Project::blank();
    p.tempo = 120;
    auto beats = std::make_shared<zest::SampleData>();
    beats->rate = 8000;
    beats->left.assign(16000, 0.0f); // 2 s; batidas um pouco fora de 0,5 / 1,0 / 1,5 s
    for (const size_t at : {size_t(0), size_t(4400), size_t(7700), size_t(12300)})
        for (size_t i = 0; i < 800; ++i)
            beats->left[at + i] = 0.8f * std::exp(-static_cast<float>(i) / 200.0f) * ((i / 4) % 2 ? 1.0f : -1.0f);
    beats->right = beats->left;
    const int clip = arrange::addAudio(p, beats, "loop", 0, 0);
    check(clip >= 0 && near(p.clipLength(p.clips[0]), 16), "o loop de 2 s ocupa um compasso a 120");
    check(near(arrange::guessTempo(2.0, 4, 128), 120), "o BPM do loop é adivinhado pela duração");
    check(arrange::quantizeAudio(p, 0, 4) == 3 && p.clips[0].warp.size() == 4
              && std::abs(p.clips[0].warp[1].to - 0.5) < 0.001 && std::abs(p.clips[0].warp[1].from - 0.55) < 0.02,
          "alinhar põe cada batida na grade");
    p.clips[0].sourceBpm = 120;
    p.tempo = 60;
    check(near(p.clipLength(p.clips[0]), 16) && std::abs(p.clipSeconds(p.clips[0]) - 4) < 0.001,
          "acompanhando o BPM, o bloco continua com um compasso");
    const auto s = p.sequence(Mode::Song);
    check(s.audio.size() == 1 && std::abs(s.audio[0].speed - 0.5) < 0.001 && std::abs(s.audio[0].duration - 4) < 0.001
              && s.audio[0].warp.size() == 4,
          "o motor recebe a velocidade e as batidas movidas");
    check(arrange::split(p, 0, 8) && std::abs(p.clips[0].duration - 1) < 0.001 && std::abs(p.clips[1].offset - 1) < 0.001,
          "cortar um bloco esticado corta no lugar certo");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-warp.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && near(back.clips[0].sourceBpm, 120) && back.clips[0].warp.size() == 4,
          "o BPM do bloco e as batidas movidas são salvos");
    file.deleteFile();
}

static void testTakes() {
    Project p = Project::blank();
    p.tempo = 120; // um compasso = 2 s
    auto voice = std::make_shared<zest::SampleData>();
    voice->rate = 1000;
    voice->left.assign(6500, 0.5f); // três voltas e um pedaço
    voice->right = voice->left;
    const int takes = arrange::addTakes(p, voice, "voz", 0, true, 0, 16);
    check(takes == 4 && p.clips.size() == 4, "gravar em loop separa cada volta");
    if (takes != 4) return;
    check(p.clips[2].muted == false && p.clips[0].muted && p.clips[1].muted && p.clips[3].muted
              && std::abs(p.clips[1].offset - 2) < 0.001 && p.clips[1].track != p.clips[2].track,
          "só a última volta completa toca, cada uma numa pista");
    // metade da primeira tentativa: corta e escolhe
    check(arrange::split(p, 0, 8) && arrange::useTake(p, 0), "dá para escolher um pedaço de uma tentativa");
    float playing = 0;
    int sounding = 0;
    for (const auto& c : p.clips)
        if (!c.muted && c.start < 8) {
            ++sounding;
            playing += p.clipLength(c);
        }
    bool restPlays = false;
    for (const auto& c : p.clips)
        restPlays = restPlays || (!c.muted && near(c.start, 8) && std::abs(c.offset - 5) < 0.001);
    check(sounding == 1 && near(playing, 8) && restPlays, "a montagem toca um pedaço de cada, sem sobrepor");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-takes.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.clips.size() == p.clips.size() && back.clips[0].take == p.clips[0].take,
          "as tentativas continuam juntas ao reabrir");
    file.deleteFile();
    Project once = Project::blank();
    check(arrange::addTakes(once, voice, "voz", 0, false, 0, 0) == 1 && once.clips[0].take == 0, "sem loop é uma gravação só");
}

static void testNoteExtras() {
    edit::Notes notes;
    for (const int key : {57, 60, 64}) edit::add(notes, 0, 0, 4, key);
    const auto all = edit::allOf(notes, 0);
    check(edit::chordName(notes, all) == juce::String::fromUTF8("Lá menor"), "o nome do acorde é reconhecido");
    int root = 0;
    bool minor = false;
    edit::Notes tune;
    float at = 0;
    for (const int key : {60, 62, 64, 65, 67, 69, 71, 72, 67, 60}) edit::add(tune, 0, at++, 1, key);
    check(edit::detectScale(tune, edit::allOf(tune, 0), root, minor) && root == 0 && !minor, "a escala de Dó maior é descoberta");
    edit::Notes pieces;
    edit::add(pieces, 0, 0, 2, 60);
    edit::add(pieces, 0, 3, 2, 60);
    edit::add(pieces, 0, 1, 1, 62);
    const auto joined = edit::glue(pieces, edit::allOf(pieces, 0));
    check(pieces.size() == 2 && joined.size() == 2 && near(pieces[joined[0]].length, 5), "colar junta as notas da mesma tecla");
    edit::Notes hit;
    edit::add(hit, 0, 4, 1, 38, 0.8f);
    edit::flam(hit, {0});
    check(hit.size() == 2 && near(hit[1].start, 3.75f) && near(hit[1].velocity, 0.4f), "flam põe uma batidinha antes");
    edit::Notes late;
    edit::add(late, 0, 4.4f, 1, 60);
    edit::quantizeBy(late, {0}, 1, 0.5f);
    check(near(late[0].start, 4.2f), "quantizar pela metade anda metade do caminho");
    Project p = Project::blank();
    edit::add(p.pattern().notes, 0, 0, 4, 60);
    p.pattern().notes[0].repeat = 1;
    p.pattern().notes[0].pan = -0.5f;
    p.pattern().notes[0].chance = 0.75f;
    const auto s = p.sequence(Mode::Pattern);
    check(s.notes.size() == 4 && near(s.notes[1].start, 1) && near(s.notes[3].length, 1), "a nota que repete toca de novo dentro dela");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-notas.zestproj");
    Project back;
    const bool ok = p.save(file).wasOk() && back.load(file).wasOk();
    const auto& n = back.pattern().notes;
    check(ok && n.size() == 1 && near(n[0].repeat, 1) && near(n[0].pan, -0.5f) && near(n[0].chance, 0.75f),
          "pan, chance e repetição são salvos");
    file.deleteFile();
}

static void testPatternMarkers() {
    Project p = Project::blank();
    auto& pattern = p.pattern();
    edit::add(pattern.notes, 0, 0, 1, 60);
    edit::add(pattern.notes, 0, 20, 5, 60);
    check(near(p.lengthOf(pattern), 32), "sem marcadores, o pattern vai até o fim do compasso");
    pattern.markers.push_back({16, "3/4", Marker::Signature, 3, 4});
    check(near(p.lengthOf(pattern), 28) && near(p.lengthOf({"", {}}), 16), "com o compasso 3/4 a partir do segundo, termina no fim de um compasso de 12 passos");
    const auto place = p.placeAt(29, Mode::Pattern);
    check(place.bar == 2 && near(place.step, 1) && place.meter.numerator == 3, "a posição conta os compassos com a mudança");
    pattern.markers.push_back({24, "", Marker::Length});
    pattern.markers.push_back({4, "Verso"});
    pattern.markers.push_back({8, "", Marker::Key, 2, 10});
    check(near(p.lengthOf(pattern), 24), "o marcador de tamanho manda no pattern");
    pattern.notes[1].repeat = 0.375f;
    p.markers.push_back({16, juce::String::fromUTF8("Refrão")});
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-marcas.zestproj");
    Project back;
    const bool ok = p.save(file).wasOk() && back.load(file).wasOk();
    const auto& m = back.pattern().markers;
    check(ok && m.size() == 4 && near(m[0].step, 4) && m[0].name == "Verso" && m[1].kind == Marker::Key && m[1].a == 2 && m[1].b == 10 && m[2].kind == Marker::Signature && m[2].a == 3
              && m[3].kind == Marker::Length && near(back.pattern().notes[1].repeat, 0.375f) && back.markers.size() == 1 && back.markers[0].kind == Marker::Name,
          "marcadores do pattern e a repetição são salvos");
    // antes, a nota guardava quantas vezes repetia
    const auto old = juce::JSON::parse(file.loadFileAsString());
    old.getProperty("patterns", {})[0].getDynamicObject()->setProperty(
        "notes", juce::Array<juce::var>{juce::Array<juce::var>{0, 1, 0, 60, 0.8}, juce::Array<juce::var>{20, 6, 0, 60, 0.8, false, 0, 1, 4}});
    file.replaceWithText(juce::JSON::toString(old));
    Project before;
    check(before.load(file).wasOk() && near(before.pattern().notes[1].repeat, 1.5f), "arquivo antigo: quatro vezes em seis passos vira uma repetição a cada passo e meio");
    file.deleteFile();
}

static void testChannelNoteEffects() {
    Project p = Project::blank();
    edit::add(p.pattern().notes, 0, 0, 1, 61); // Dó#
    auto& c = p.channels[0];
    c.scaleLock = 0; // Dó maior
    auto s = p.sequence(Mode::Pattern);
    check(s.notes.size() == 1 && s.notes[0].key == 60 && p.pattern().notes[0].key == 61,
          "travar na escala muda o som, não o que está escrito");
    c.scaleLock = -1;
    c.config.echo.feedback = 0.65f;
    c.config.echo.count = 3;
    c.config.echo.time = 2;
    const auto heard = p.afterEffects(p.sequence(Mode::Pattern));
    check(heard.size() == 4 && near(heard[3].start, 6) && heard[3].velocity < heard[1].velocity, "eco repete cada vez mais fraco");
    c.config.echo = {};
    c.random = 0.6f;
    for (int i = 1; i < 8; ++i) edit::add(p.pattern().notes, 0, static_cast<float>(i), 1, 60);
    s = p.sequence(Mode::Pattern);
    const auto again = p.sequence(Mode::Pattern);
    bool varies = false, same = s.notes.size() == again.notes.size();
    for (size_t i = 0; i < s.notes.size(); ++i) {
        varies = varies || std::abs(s.notes[i].velocity - s.notes[0].velocity) > 0.02f;
        same = same && near(s.notes[i].velocity, again.notes[i].velocity);
    }
    check(varies && same, "a variação aleatória muda as notas e se repete igual");
    c.config.echo.count = 2;
    c.scaleLock = 13;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-efeitos.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.channels[0].config.echo.count == 2 && back.channels[0].scaleLock == 13
              && near(back.channels[0].random, 0.6f),
          "os efeitos de notas do canal são salvos");
    file.deleteFile();
}

static void testLoudness() {
    // senoide de 1 kHz a -23 dBFS nos dois lados: a referência da norma dá -23 LUFS
    std::vector<float> v(48000 * 4);
    const float level = std::pow(10.0f, -23.0f / 20.0f);
    for (size_t i = 0; i < v.size(); ++i) v[i] = level * std::sin(6.2831853f * 1000.0f * static_cast<float>(i) / 48000.0f);
    analysis::Loudness meter;
    meter.prepare(48000);
    meter.add(v.data(), v.data(), static_cast<int>(v.size()));
    check(std::abs(meter.integrated() + 23) < 0.7f && std::abs(meter.momentary() + 23) < 0.7f, "LUFS: o tom de referência mede -23");
    std::vector<float> quiet(48000 * 4, 0.0f);
    meter.add(quiet.data(), quiet.data(), static_cast<int>(quiet.size()));
    check(std::abs(meter.integrated() + 23) < 1.0f && meter.momentary() < -60, "LUFS: o silêncio não abaixa a média da música");
}

static void testInstrumentSaving() {
    Project p = Project::blank();
    auto& k = p.channels[0].config;
    k.type = zest::Instrument::Synth;
    k.wave = zest::Wave::Table;
    k.unison = 5;
    k.lfoTarget = 4;
    k.lfoDepth = 0.7f;
    k.filterType = 2;
    k.detune = 33;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-synth.zestproj");
    Project back;
    const bool ok = p.save(file).wasOk() && back.load(file).wasOk();
    const auto& b = back.channels[0].config;
    check(ok && b.wave == zest::Wave::Table && near(b.unison, 5) && b.lfoTarget == 4 && b.filterType == 2 && near(b.detune, 33),
          "os controles novos do synth são salvos");
    file.deleteFile();
}

static void testVoicePitch() {
    // uma "voz": pulsos a 150 Hz passando por uma ressonância em 900 Hz (o formante)
    sample::Data d;
    d.rate = 24000;
    zest::Biquad throat;
    throat.set(zest::Biquad::Type::BandPass, 24000, 900, 6);
    for (int i = 0; i < 24000; ++i) d.left.push_back(throat.process(i % 160 == 0 ? 8.0f : 0.0f));
    d.right = d.left;
    const auto up = sample::voicePitch(d, 5); // 150 Hz -> 200 Hz
    const auto strength = [](const sample::Data& s, double hz) {
        double re = 0, im = 0;
        for (size_t i = 4000; i < 20000; ++i) {
            re += s.left[i] * std::cos(6.283185307 * hz * static_cast<double>(i) / s.rate);
            im += s.left[i] * std::sin(6.283185307 * hz * static_cast<double>(i) / s.rate);
        }
        return std::sqrt(re * re + im * im);
    };
    check(up.left.size() == d.left.size() && strength(up, 200) > strength(up, 150) * 4, "voz: o tom sobe e a duração fica");
    // o harmônico perto de 900 Hz continua o mais forte; mudar o tom do jeito comum o levaria a 1200
    check(strength(up, 1000) > strength(up, 1200) * 1.5 && strength(up, 800) > strength(up, 1200) * 1.5,
          "voz: o formante fica no lugar");
}

static void testMultisampleFiles() {
    check(sample::noteInName("Piano C5") == 60 && sample::noteInName("Bass_A#3_forte") == 46
              && sample::noteInName("Db4") == 49 && sample::noteInName("Kick 02") == -1,
          "multisample: a nota vem do nome do arquivo");
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("zest-multi", "");
    folder.createDirectory();
    const auto write = [&](const char* name, int frames) {
        const auto file = folder.getChildFile(name);
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        juce::WavAudioFormat format;
        const auto writer = format.createWriterFor(
            stream, juce::AudioFormatWriterOptions{}.withSampleRate(8000).withNumChannels(1).withBitsPerSample(16));
        juce::AudioBuffer<float> audio(1, frames);
        audio.clear();
        writer->writeFromAudioSampleBuffer(audio, 0, frames);
        return file;
    };
    juce::Array<juce::File> files{write("tom G5.wav", 300), write("tom C4.wav", 100)};
    Project p = Project::blank();
    p.channels[0].config.type = zest::Instrument::Sampler;
    const bool loaded = loadMultisample(files, p.channels[0]).wasOk();
    const auto& k = p.channels[0].config;
    check(loaded && k.zones == 2 && k.zoneRoot[0] == 48 && k.zoneRoot[1] == 67 && near(k.zoneStart[1], 0.25f),
          "multisample: os arquivos são emendados do grave ao agudo");
    const auto saved = folder.getChildFile("m.zestproj");
    Project back;
    check(p.save(saved).wasOk() && back.load(saved).wasOk() && back.channels[0].config.zones == 2
              && back.channels[0].config.zoneRoot[1] == 67,
          "multisample: é salvo no projeto");
    folder.deleteRecursively();
}

static void testAnyKnobLinks() {
    Project p = Project::blank();
    p.channels[1].config.type = zest::Instrument::Synth;
    MidiLink cutoff{20, MidiLink::ChannelParam, 1, channelParamIndex(fields::own<&zest::Channel::cutoff>), 200, 2000, false};
    p.linkController(cutoff);
    check(p.applyController(20, 0.5f) && near(p.channels[1].config.cutoff, 1100), "MIDI: um knob do instrumento respeita a faixa");
    MidiLink inverted = cutoff;
    inverted.low = 2000;
    inverted.high = 200;
    p.linkController(inverted);
    check(p.midiLinks.size() == 1 && p.applyController(20, 1.0f) && near(p.channels[1].config.cutoff, 200),
          "MIDI: faixa invertida funciona e religar não duplica");
    PluginSlot slot;
    slot.id = 77;
    p.inserts[2].slots.push_back(slot);
    p.linkController({21, MidiLink::EffectParam, 77, 1, 0, 10});
    p.linkController({22, MidiLink::InsertPan, 3});
    p.linkController({23, MidiLink::InsertEq, 3, 2});
    check(p.applyController(21, 0.3f) && near(p.inserts[2].slots[0].params[1], 3), "MIDI: um knob de efeito");
    check(p.applyController(22, 0.0f) && near(p.inserts[3].pan, -1) && p.applyController(23, 1.0f)
              && near(p.inserts[3].high, kMaxEqDb),
          "MIDI: pan e EQ do mixer");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-midi.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.midiLinks.size() == 4 && back.midiLinks[1].channel == 77
              && near(back.midiLinks[0].low, 2000),
          "MIDI: ligações e faixas são salvas");
    file.deleteFile();
    p.inserts[2].slots.clear();
    check(!p.applyController(21, 0.5f), "MIDI: o botão de um efeito removido não faz nada");
}

static void testPunch() {
    sample::Data d;
    d.rate = 1000;
    for (int i = 0; i < 4000; ++i) d.left.push_back(static_cast<float>(i));
    d.right = d.left;
    const auto part = sample::between(d, 1.0, 2.5);
    check(part.left.size() == 1500 && near(part.left.front(), 1000) && near(part.left.back(), 2499),
          "punch: guarda só o que está dentro do trecho");
    check(sample::between(d, 5, 6).left.empty() && sample::between(d, -2, -1).left.empty(),
          "punch: fora da gravação não sobra nada");
}

static void testPerformanceSaving() {
    Project p = Project::blank();
    auto sound = std::make_shared<zest::SampleData>();
    sound->rate = 1000;
    sound->left.assign(2000, 0.1f);
    sound->right = sound->left;
    p.tempo = 120;
    p.channels[1].sample = sound;
    p.patterns[0].padFollow = 4;
    p.patterns[0].padChance = 50;
    p.patterns[0].padLegato = true;
    p.patterns[0].padAudio = 1;
    p.scenes.push_back({"Refrao", {0}});
    const auto layered = p.layered({0});
    check(layered.audio.size() == 1 && near(static_cast<float>(layered.audio[0].duration), 2.0f),
          "performance: o áudio do botão toca junto, do tamanho de uma volta");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-perf.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.patterns[0].padFollow == 4 && back.patterns[0].padChance == 50
              && back.patterns[0].padLegato && back.patterns[0].padAudio == 1 && back.scenes.size() == 1
              && back.scenes[0].name == "Refrao",
          "performance: regras dos botões e cenas são salvas");
    file.deleteFile();
}

static void testTimeMapSaving() {
    Project p = Project::blank();
    p.tempoChanges = {{16, 90, true}, {48, 140}};
    p.meterChanges = {{32, {3, 4}}};
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-time.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.tempoChanges.size() == 2 && back.tempoChanges[0].ramp
              && !back.tempoChanges[1].ramp && back.meterChanges.size() == 1 && back.meterChanges[0].meter.numerator == 3
              && back.barNumber(44) == 4 && near(back.barStart(46), 44),
          "tempo e compasso no meio da música são salvos");
    file.deleteFile();
}

static void testAutomationBlocks() {
    Project p = Project::blank();
    const int cutoff = channelParamIndex(fields::own<&zest::Channel::cutoff>) + 2;
    p.channels[0] = p.channels[0];
    p.channels[0].config.type = zest::Instrument::Synth;
    p.automation.push_back({0, kInstrumentSlot, cutoff, {{32, 200, 0.5f}, {48, 4000}}});
    check(p.addAutomationBlock(0) && p.clips.size() == 1 && near(p.clips[0].start, 32) && near(p.clips[0].length, 16)
              && near(p.automation[0].points[0].step, 0),
          "automação vira um bloco no lugar onde estava");
    p.clips[0].start = 64;
    const auto moved = p.sequence(Mode::Song);
    check(moved.automation.size() == 1 && moved.automation[0].slot == -2 && moved.automation[0].field == fields::own<&zest::Channel::cutoff>
              && near(moved.automation[0].points.front().step, 64) && near(moved.automation[0].points.back().step, 80),
          "mover o bloco leva a automação junto");
    check(p.addAutomationBlock(0) && p.clips.size() == 2 && near(p.clips[1].start, 80), "mais um bloco entra depois do último");
    AutomationLane lfo{0, kInstrumentSlot, 0, {}};
    lfo.modulator = zest::Modulator::Triangle;
    lfo.low = 0.2f;
    lfo.high = 0.7f;
    p.automation.push_back(lfo);
    check(p.sequence(Mode::Pattern).automation.size() == 1, "o modulador vale também no modo Pattern");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-auto.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.automation.size() == 2 && back.clips.size() == 2
              && back.clips[0].isAutomation() && back.automation[0].id == p.automation[0].id
              && near(back.automation[0].points[0].curve, 0.5f) && back.automation[1].modulator == zest::Modulator::Triangle
              && near(back.automation[1].high, 0.7f),
          "blocos, curvas e moduladores são salvos");
    file.deleteFile();
    rack::add(back, zest::Instrument::Kick);
    check(rack::remove(back, 0) && back.automation.empty() && back.clips.empty(), "apagar o canal leva a automação dele junto");
}

static void testMacros() {
    Project p = Project::blank();
    MidiLink volume{kFirstMacro, MidiLink::MasterVolume};
    volume.low = 0.2f;
    volume.high = 0.8f;
    MidiLink pan{kFirstMacro, MidiLink::InsertPan, 1};
    p.linkController(volume);
    p.linkController(pan);
    check(p.midiLinks.size() == 2 && p.applyController(kFirstMacro, 1.0f) && near(p.inserts[0].volume, 0.8f)
              && near(p.inserts[1].pan, 1) && near(p.macros[0], 1),
          "uma macro mexe em vários controles de uma vez");
    p.linkController({21, MidiLink::Macro, 0}); // um botão físico no knob da macro
    check(p.applyController(21, 0.0f) && near(p.inserts[0].volume, 0.2f) && near(p.inserts[1].pan, -1),
          "um botão do controlador gira a macro");
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-macro.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.midiLinks.size() == 3 && back.midiLinks[0].controller == kFirstMacro
              && near(back.macros[0], 0),
          "as macros são salvas");
    file.deleteFile();
}

static void testTracks() {
    Project p = Project::blank();
    p.patterns[0].notes.push_back({0, 1, 0, 60, 0.8f});
    for (int t = 0; t < 3; ++t) p.clips.push_back({0, t, 0, 16});
    const auto notes = [&] { return p.sequence(Mode::Song).notes.size(); };
    p.tracks[1] = {"Bateria 2", 0, true};
    const auto all = notes();
    p.mutedTracks[0] = true;
    check(all == 3 && notes() == 1, "calar a pista que manda no grupo cala as do grupo");
    p.mutedTracks[0] = false;
    p.soloTrack = 2;
    check(notes() == 1, "solo toca só uma pista");
    p.soloTrack = 0;
    check(notes() == 2, "solo no grupo toca o grupo inteiro");
    p.soloTrack = -1;
    p.tracks[0] = {"Bateria", 0xffff9933, false};
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-tracks.zestproj");
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk() && back.trackName(0) == "Bateria" && back.tracks[0].colour == 0xffff9933
              && back.tracks[1].grouped && back.trackName(5) == "Track 6",
          "nome, cor e grupo das pistas são salvos");
    file.deleteFile();
}

static bool testMagic() {
    edit::Notes notes{{0, 4, 0, 60, 0.8f}, {8, 2, 0, 62, 0.8f}};
    const auto all = edit::chord(notes, {0}, {4, 7});
    bool ok = all.size() == 3 && notes.size() == 4 && notes[2].key == 64 && notes[3].key == 67;
    edit::chord(notes, {0}, {4, 7});
    ok = ok && notes.size() == 4; // não duplica
    edit::strum(notes, all);
    ok = ok && notes[0].start == 0 && notes[2].start > 0 && notes[3].start > notes[2].start
         && std::abs(notes[3].start + notes[3].length - 4) < 0.001f;
    edit::Notes line{{0, 1, 0, 60, 0.8f}, {4, 1, 0, 62, 0.8f}};
    edit::legato(line, {0, 1});
    ok = ok && line[0].length == 4 && line[1].length == 1;
    edit::Notes triad{{4, 4, 0, 67, 0.8f}, {4, 4, 0, 60, 0.8f}, {4, 4, 0, 64, 0.8f}, {12, 1, 0, 50, 0.8f}};
    const auto run = edit::arpeggiate(triad, {0, 1, 2, 3}, 1.0f);
    ok = ok && run.size() == 5 && triad.size() == 5 && triad[run[0]].key == 60 && triad[run[1]].key == 64
         && triad[run[2]].key == 67 && triad[run[3]].key == 60 && triad[run[3]].start == 7 && triad[run[4]].key == 50;
    // Dó maior são as teclas brancas; Lá menor usa as mesmas
    const bool white[12] = {true, false, true, false, true, true, false, true, false, true, false, true};
    for (int k = 0; k < 12; ++k) ok = ok && edit::inScale(60 + k, 0, false) == white[k] && edit::inScale(60 + k, 9, true) == white[k];
    edit::Notes off{{0, 1, 0, 61, 0.8f}, {1, 1, 0, 64, 0.8f}};
    edit::snapToScale(off, {0, 1}, 0, false);
    ok = ok && off[0].key == 60 && off[1].key == 64;
    edit::humanize(line, {0, 1}, 7);
    return ok && line[0].velocity != 0.8f && line[0].start >= 0 && std::abs(line[1].start - 4) < 0.07f;
}

/** Um WAV de 24 bits, com as anotações que o arquivo pode trazer. */
static bool writeWav(const juce::File& file, const zest::SampleData& d, const std::unordered_map<juce::String, juce::String>& notes = {}) {
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return false;
    juce::WavAudioFormat format;
    const auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(d.rate).withNumChannels(2).withBitsPerSample(24).withMetadataValues(notes));
    const float* const sides[2] = {d.left.data(), d.right.data()};
    return writer != nullptr && writer->writeFromFloatArrays(sides, 2, static_cast<int>(d.left.size()));
}

/** Tudo o que a janela do canal ajusta vai e volta do arquivo. */
static void testChannelSaving() {
    Project p = Project::blank();
    p.channels[0] = makeChannel(zest::Instrument::Sampler);
    auto& c = p.channels[0];
    c.sample = std::make_shared<const zest::SampleData>(tone(440));
    int count = 0;
    for (const auto& k : commonParams()) { // cada botão num lugar diferente
        const float part = 0.13f + 0.029f * static_cast<float>(++count % 27);
        k.field(c.config) = k.low + (k.high - k.low) * part;
    }
    auto& k = c.config;
    for (int t = 0; t < zest::kTargets; ++t) {
        k.envelopes[t].on = t % 2 == 0;
        k.envelopes[t].tempo = t > 2;
        k.lfos[t].shape = t % 3;
        k.lfos[t].global = t == 1;
    }
    k.filterType = 6;
    k.polyphony = 12;
    k.mono = true;
    k.cutGroup = 3;
    k.cutBy = 5;
    k.arp = {zest::Arpeggio::Random, k.arp.time, k.arp.gate, true, 4, 2, 30};
    k.echo.fat = true;
    k.echo.count = 7;
    k.root = 48;
    k.lowKey = 30;
    k.highKey = 90;
    k.loopOn = false;
    k.pingPong = true;
    k.declick = 4;
    c.pitchRange = 12;
    c.mainPitch = false;
    c.useMarkers = true;
    c.file.path = "/tmp/som.wav";
    c.file.bits = 24;
    c.file.markers = {0.25f, 0.5f};
    c.prep.reverse = c.prep.hall = true;
    c.prep.reverb = 0.3f;
    c.prep.from = 0.25f;
    c.prep.stretching = sample::Stretching::Voice;
    c.prep.steps = 8;
    prepareSound(c, p.tempo);
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-janela-do-canal.zestproj");
    Project back;
    const bool saved = p.save(file).wasOk() && back.load(file).wasOk();
    const auto& b = back.channels[0];
    bool same = saved;
    for (const auto& param : commonParams()) same = same && std::abs(valueIn(b.config, param.field) - valueIn(k, param.field)) < 0.001f * (param.high - param.low);
    check(same, "janela do canal: os botões de todas as páginas são salvos");
    bool switches = saved;
    for (int t = 0; t < zest::kTargets; ++t)
        switches = switches && b.config.envelopes[t].on == k.envelopes[t].on && b.config.envelopes[t].tempo == k.envelopes[t].tempo
                   && b.config.lfos[t].shape == k.lfos[t].shape && b.config.lfos[t].global == k.lfos[t].global;
    check(switches && b.config.filterType == 6 && b.config.polyphony == 12 && b.config.mono && b.config.cutGroup == 3 && b.config.cutBy == 5
              && b.config.arp.direction == zest::Arpeggio::Random && b.config.arp.slide && b.config.arp.range == 4 && b.config.arp.repeat == 2
              && b.config.arp.chord == 30 && b.config.echo.fat && b.config.echo.count == 7 && b.config.root == 48 && b.config.lowKey == 30
              && b.config.highKey == 90 && !b.config.loopOn && b.config.pingPong && b.config.declick == 4 && b.pitchRange == 12 && !b.mainPitch,
          "janela do canal: as luzes, listas e números são salvos");
    check(saved && b.prep.reverse && b.prep.hall && near(b.prep.reverb, 0.3f) && near(b.prep.from, 0.25f) && b.prep.stretching == sample::Stretching::Voice
              && b.useMarkers && b.file.path == "/tmp/som.wav" && b.file.bits == 24 && b.file.markers.size() == 2 && b.original != nullptr
              && b.original->left.size() == c.original->left.size() && b.sample->left.size() == c.sample->left.size(),
          "o projeto guarda o áudio original e refaz o preparo ao abrir");

    // só o caminho do arquivo
    const auto wav = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-no-disco.wav");
    Project light = Project::blank();
    light.channels[0] = makeChannel(zest::Instrument::Sampler);
    wav.deleteFile();
    const bool wrote = writeWav(wav, tone(300), {{"NumCuePoints", "2"}, {"Cue0Identifier", "1"}, {"Cue0Offset", "13230"}, {"Cue1Identifier", "2"}, {"Cue1Offset", "26460"},
                                                 {"NumSampleLoops", "1"}, {"Loop0Start", "5292"}, {"Loop0End", "10584"}});
    std::shared_ptr<const zest::SampleData> sound;
    SoundFile about;
    const bool read = loadSample(wav, sound, kMaxSampleSeconds, &about).wasOk();
    light.channels[0].file = about;
    light.channels[0].keepOnDisk = true;
    setSound(light.channels[0], sound, 120);
    const bool small = light.save(file).wasOk() && file.getSize() < 100000;
    const bool found = back.load(file).wasOk() && back.channels[0].sample != nullptr && back.channels[0].sample->left.size() == sound->left.size();
    wav.deleteFile();
    juce::String warning;
    const bool lost = back.load(file, &warning).wasOk() && back.channels[0].sample == nullptr && warning.isNotEmpty();
    check(wrote && read && about.markers.size() == 2 && std::abs(about.markers[0] - 0.25f) < 0.001f && std::abs(about.markers[1] - 0.5f) < 0.001f
              && std::abs(about.loopStart - 0.1f) < 0.001f && std::abs(about.loopEnd - 0.2f) < 0.001f,
          "as marcas e o loop que vêm no WAV são lidos");
    check(wrote && read && about.bits == 24 && small && found && lost, "áudio mantido no disco: o projeto guarda só o caminho e avisa se ele sumiu");
    file.deleteFile();
}

/** Um projeto da versão 11, de antes da janela do canal ter estas páginas. */
static void testOldChannels() {
    Project p = Project::blank();
    p.channels[0] = makeChannel(zest::Instrument::Sampler);
    p.channels[0].sample = std::make_shared<const zest::SampleData>(tone(440));
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-antigo.zestproj");
    const bool saved = p.save(file).wasOk();
    auto data = juce::JSON::parse(file.loadFileAsString());
    data.getDynamicObject()->setProperty("version", 11);
    auto* first = data["channels"][0].getDynamicObject();
    first->setProperty("sampleMode", 2);
    first->setProperty("loopStart", 0.25);
    first->setProperty("loopEnd", 0.5);
    first->setProperty("attack", 0.5);
    first->setProperty("sustain", 0.7);
    first->setProperty("release", 1.0);
    first->setProperty("cut", true);
    auto* second = data["channels"][1].getDynamicObject();
    second->setProperty("arp", 2);
    second->setProperty("echo", 3);
    second->setProperty("echoStep", 4);
    second->setProperty("cut", true);
    const auto lane = juce::JSON::parse("[[0, -2, 2, [[0, 0.5], [16, 0.5]]]]"); // o ataque do sampler, em segundos
    data.getDynamicObject()->setProperty("automation", lane);
    data.getDynamicObject()->setProperty("midiLinks", juce::JSON::parse("[[20, 4, 0, 3, 0.01, 1.0, true]]")); // a soltura
    file.replaceWithText(juce::JSON::toString(data));
    Project back;
    const bool opened = back.load(file).wasOk();
    const auto &a = back.channels[0].config, &b = back.channels[1].config;
    const auto& e = a.envelopes[static_cast<int>(zest::Target::Volume)];
    check(saved && opened && a.sampleMode == zest::SampleMode::Whole && a.loopOn && near(a.loopStart, 0.25f) && near(a.loopEnd, 0.5f) && e.on
              && std::abs(zest::knobSteps(e.attack) / zest::kFreeSteps - 0.5f) < 0.02f && near(e.sustain, 0.7f)
              && std::abs(zest::knobSteps(e.release) / zest::kFreeSteps - 1) < 0.02f,
          "projeto antigo: o modo loop do sampler vira loop com envelope de volume");
    check(opened && a.cutGroup == a.cutBy && b.cutGroup == b.cutBy && a.cutGroup > 0 && b.cutGroup > 0 && a.cutGroup != b.cutGroup
              && b.arp.direction == zest::Arpeggio::Up && near(b.arp.time, 2) && b.arp.chord == zest::Arpeggio::Auto && b.echo.count == 3
              && near(b.echo.time, 4) && near(b.echo.feedback, 0.65f),
          "projeto antigo: arpejo, eco e corte continuam iguais");
    const int attack = channelParamIndex(fields::envelope<1, &zest::Envelope::attack>), release = channelParamIndex(fields::envelope<1, &zest::Envelope::release>);
    check(opened && back.automation.size() == 1 && back.automation[0].param == attack + 2 && near(back.automation[0].points[0].value, e.attack)
              && back.midiLinks.size() == 1 && back.midiLinks[0].extra == release && near(back.midiLinks[0].high, e.release),
          "projeto antigo: automações e botões MIDI do envelope acompanham");
    file.deleteFile();
}

static void testPreparation() {
    const auto d = tone(440);
    sample::Preparation p;
    check(p.neutral() && sample::prepared(d, p, 120, 0, 0).left == d.left, "preparo do áudio: sem ajustes, nada muda");
    p.reverse = p.invert = true;
    const auto back = sample::prepared(d, p, 120, 0, 0);
    check(near(back.left[4411], -d.left[d.left.size() - 1 - 4411]), "preparo do áudio: ao contrário e invertido");
    p = {};
    p.noBias = p.normalise = true;
    auto off = d;
    for (auto* side : {&off.left, &off.right})
        for (float& v : *side) v = v * 0.2f + 0.3f;
    const auto even = sample::prepared(off, p, 120, 0, 0);
    double sum = 0;
    for (const float v : even.left) sum += v;
    check(std::abs(sum / static_cast<double>(even.left.size())) < 0.001 && std::abs(sample::peak(even) - 1) < 0.001f, "preparo do áudio: tirar o desvio e normalizar");
    p = {};
    p.from = 0.25f;
    p.to = 0.75f;
    p.fadeOut = 0.5f;
    const auto part = sample::prepared(d, p, 120, 0, 0);
    check(std::abs(static_cast<int>(part.left.size()) - 26460) < 4 && sample::peak(part, {24000, 26460}) < 0.01f && sample::peak(part, {0, 10000}) > 0.4f,
          "preparo do áudio: o pedaço escolhido, com saída suave");
    p = {};
    p.stretching = sample::Stretching::General;
    p.steps = 16; // 2 s a 120 BPM
    p.pitch = 12;
    const auto longer = sample::prepared(d, p, 120, 0, 0);
    check(std::abs(static_cast<double>(longer.left.size()) / longer.rate - 2) < 0.01 && std::abs(measured(longer) - 880) < 12, "esticar: um compasso inteiro, uma oitava acima");
    p.pitch = 0;
    p.stretching = sample::Stretching::SlicesMoved;
    sample::Data beats;
    beats.rate = 8000;
    beats.left.assign(16000, 0.0f);
    for (const size_t at : {size_t(0), size_t(4000), size_t(8000), size_t(12000)})
        for (size_t i = 0; i < 1500; ++i) beats.left[at + i] = 0.8f * std::exp(-static_cast<float>(i) / 300.0f) * ((i / 4) % 2 ? 1.0f : -1.0f);
    beats.right = beats.left;
    p.steps = 8;
    const auto moved = sample::prepared(beats, p, 120, 0, 0);
    check(moved.left.size() == 8000 && sample::peak(moved, {2000, 2100}) > 0.5f && sample::peak(moved, {1900, 1990}) < 0.05f, "esticar: as batidas mudam de lugar sem mudar de som");
    p = {};
    p.loopFade = 1;
    const auto ring = sample::prepared(d, p, 120, 0.5f, 0.9f);
    const auto from = static_cast<size_t>(0.5 * static_cast<double>(d.left.size())), to = static_cast<size_t>(static_cast<double>(d.left.size()) * 0.9f);
    check(std::abs(ring.left[to - 1] - d.left[from - 1]) < 0.02f, "loop emendado: o fim da volta chega no que vinha antes do começo");
    const auto up = sample::atRate(d, 48000);
    check(std::abs(static_cast<int>(up.left.size()) - 57600) <= 1 && std::abs(measured(up) - 440) < 3 && std::abs(sample::peak(up) - 0.5f) < 0.01f, "o áudio é convertido para a taxa do aparelho");

    // o que o motor faz enquanto toca
    Project project = Project::blank();
    project.tempo = 120;
    project.channels[0] = makeChannel(zest::Instrument::Sampler);
    auto& c = project.channels[0];
    setSound(c, std::make_shared<const zest::SampleData>(tone(440)), 120); // 1,2 s
    c.prep.steps = 4; // meio segundo
    const auto tape = project.effectiveChannel(0);
    c.prep.stretching = sample::Stretching::Live;
    const auto live = project.effectiveChannel(0);
    check(near(tape.speed, 2.4f) && near(tape.stretch, 0) && near(tape.fit, 120) && near(live.stretch, 0.5f / 1.2f) && near(live.speed, 1), "esticar em tempo real: a conta que vai para o motor");
    c.prep.stretching = sample::Stretching::General;
    prepareSound(c, 120);
    check(!outOfTempo(c, 120) && outOfTempo(c, 140) && c.original != nullptr && std::abs(secondsOf(*c.sample) - 0.5) < 0.01, "esticado para o andamento: outro BPM pede para refazer");
}

/** Um canal que é uma camada: cada nota dele toca nos canais escolhidos. */
static void testChannelLayers() {
    Project p = Project::blank();
    rack::add(p, zest::Instrument::Sampler);
    const int at = static_cast<int>(p.channels.size()) - 1;
    auto& layer = p.channels.back();
    layer.layering.on = true;
    layer.config.volume = 1;
    layer.layer = {p.channels[0].id, p.channels[2].id, p.channels[3].id};
    const auto played = [&](juce::uint32 turn = 0, juce::uint32 dice = 0, int key = 60) {
        std::vector<int> out;
        for (const auto& s : p.soundings(at, key, turn, dice)) out.push_back(s.channel);
        return out;
    };
    using Channels = std::vector<int>;
    check(rack::children(p, at) == Channels({0, 2, 3}) && played() == Channels({0, 2, 3}), "camada: uma nota toca todos os canais dela");
    layer.layering.mode = Layering::Sequential;
    check(played(0) == Channels({0}) && played(1) == Channels({2}) && played(2) == Channels({3}) && played(3) == Channels({0}), "camada: em sequência, um canal por nota");
    layer.layering.mode = Layering::Random;
    check(played(0, 1) == Channels({2}) && played(1, 1) == Channels({2}) && played(0, 2) == Channels({3}), "camada: o sorteio não depende da vez");
    layer.layering.mode = Layering::Crossfade;
    layer.layering.fade = 0.25f; // no meio entre os dois primeiros
    const auto mixed = p.soundings(at, 60, 0, 0);
    check(mixed.size() == 2 && mixed[0].channel == 0 && mixed[1].channel == 2 && std::abs(mixed[0].gain - 0.7071f) < 0.001f && std::abs(mixed[1].gain - 0.7071f) < 0.001f,
          "camada: a mistura passa de um canal para o outro com a mesma força");
    layer.layering.fade = 1;
    check(played() == Channels({3}), "camada: no fim da mistura, só o último canal");
    layer.layering.mode = Layering::All;
    layer.config.root = 48;
    layer.config.lowKey = 40;
    layer.config.highKey = 80;
    check(p.soundings(at, 50, 0, 0)[0].key == 62 && played(0, 0, 39).empty() && played(0, 0, 81).empty(), "camada: a nota base transpõe e a faixa de teclas filtra");
    p.pattern().notes = {{0, 1, at, 60, 0.8f}, {4, 1, 1, 60, 0.8f}}; // início, duração, canal, tecla e força
    const auto notes = p.sequence().notes;
    check(notes.size() == 4 && std::none_of(notes.begin(), notes.end(), [&](const zest::Note& n) { return n.channel == at; }), "camada: o motor só recebe as notas dos canais dela");

    // dividir o teclado entre os canais
    rack::splitChildren(p, at, true);
    check(p.channels[0].config.lowKey == 48 && p.channels[2].config.highKey == 49 && p.channels[3].config.root == 50 && played(0, 0, 60).size() == 3, "camada: uma tecla para cada canal");
    rack::splitChildren(p, at, false);
    check(p.channels[2].config.lowKey == 0 && p.channels[2].config.highKey == 127, "camada: todos de volta ao teclado inteiro");

    // guardar, abrir e apagar um dos canais
    layer.layering = {true, Layering::Crossfade, 0.4f};
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-camadas.zestproj");
    Project back;
    const bool opened = p.save(file).wasOk() && back.load(file).wasOk();
    file.deleteFile();
    check(opened && back.channels.back().isLayer() && back.channels.back().layering.mode == Layering::Crossfade && near(back.channels.back().layering.fade, 0.4f)
              && rack::children(back, at) == Channels({0, 2, 3}) && !back.channels[0].isLayer(),
          "camada: o projeto guarda os canais e o jeito de tocar");
    if (opened) rack::remove(back, {2});
    check(rack::children(back, at - 1) == Channels({0, 2}), "camada: apagar um canal só tira ele da camada");

    // corte
    p.channels[0].config.cutGroup = 1;
    rack::cutItself(p, 1);
    check(p.channels[1].config.cutGroup == 2 && p.channels[1].config.cutBy == 2, "cortar a si: usa um grupo que ninguém usa");
    rack::cutItself(p, 1);
    check(p.channels[1].config.cutGroup == 0 && p.channels[1].config.cutBy == 0, "cortar a si: de novo desfaz");
}

/** Os modelos de som, de fábrica e guardados em arquivo. */
static void testPresets() {
    using zest::Instrument;
    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("zest-modelos");
    root.deleteRecursively();
    bool sane = true;
    for (const auto& f : presets::factory()) { // nenhum passa dos limites dos botões
        auto c = makeChannel(f.type);
        const auto before = c.config;
        presets::take(c, f);
        bool differs = false;
        for (const auto& param : instrumentParams()) {
            if (!belongs(param, c.config)) continue;
            const float value = valueIn(c.config, param.field);
            sane = sane && value >= param.low - 0.0001f && value <= param.high + 0.0001f;
            differs = differs || !near(value, valueIn(before, param.field));
        }
        sane = sane && (differs || c.config.wave != before.wave) && near(c.config.volume, before.volume) && c.config.insert == before.insert;
    }
    check(sane, "modelos de fábrica: todos mudam o som e ficam dentro das faixas");
    auto one = makeChannel(Instrument::FM);
    one.name = "Meu sino";
    one.config.ratio = 2.5f;
    one.config.envelopes[4] = {true, false, 0, 0.3f};
    one.chord = 1;
    const auto kept = presets::folderOf(one, root).getChildFile(juce::String("Meu sino") + presets::kExtension);
    const bool saved = presets::save(one, kept).wasOk();
    const auto all = presets::list(one, root);
    check(saved && !all.empty() && all.front().made != nullptr && all.back().name == "Meu sino" && all.back().made == nullptr
              && presets::list(makeChannel(Instrument::Pluck), root).back().made != nullptr,
          "modelos guardados: cada tipo de canal tem a sua lista, os de fábrica primeiro");
    ChannelData read;
    auto other = makeChannel(Instrument::FM);
    other.id = 77;
    other.name = "Outro";
    other.colour = 0xff112233;
    other.config.insert = 9;
    const bool ok = presets::read(kept, read, 120).wasOk();
    presets::take(other, read);
    check(ok && near(other.config.ratio, 2.5f) && other.config.envelopes[4].on && near(other.config.envelopes[4].hold, one.config.envelopes[4].hold) && other.chord == 1
              && other.id == 77 && other.name == "Outro" && other.colour == 0xff112233 && other.config.insert == 9,
          "modelos guardados: trazem o som e deixam o nome, a cor e o canal do mixer");
    kept.replaceWithText("{\"nada\": 1");
    check(presets::read(kept, read, 120).failed(), "modelos guardados: um arquivo quebrado é recusado");
    root.deleteRecursively();
}

void testNoteTools();

int main() {
    testNoteTools();
    testPatternMarkers();
    testChannelSaving();
    testOldChannels();
    testPreparation();
    testChannelLayers();
    testPresets();
    testSampleEditing();
    testLayers();
    testWaves();
    testNoteEffects();
    testClipMute();
    testMoreMagic();
    testAnalysis();
    testLoudness();
    testClipShaping();
    testSlicing();
    testVoicePitch();
    testMultisampleFiles();
    testAnyKnobLinks();
    testPunch();
    testPerformanceSaving();
    testTimeMapSaving();
    testAutomationBlocks();
    testMacros();
    testTracks();
    testWarp();
    testTakes();
    testNoteExtras();
    testInstrumentSaving();
    testChannelNoteEffects();
    if (!testMagic()) {
        std::printf("FALHA  acordes, dedilhado, legato e humanizar\n");
        return 1;
    }
    std::printf("ok     acordes, dedilhado, legato e humanizar\n");
    using namespace edit;
    Notes notes;
    add(notes, 0, 0, 2, 60);
    add(notes, 0, 4, 2, 64);
    add(notes, 1, 0, 1, 60);

    check(noteAt(notes, 0, 1.5f, 60) == 0 && noteAt(notes, 0, 2.5f, 60) < 0 && noteAt(notes, 1, 0.5f, 60) == 2,
          "encontra a nota certa por canal, tempo e tecla");
    check(allOf(notes, 0).size() == 2, "seleciona só as notas do canal");

    move(notes, {0, 1}, copy(notes, {0, 1}), -10, 100);
    check(near(notes[0].start, 0) && near(notes[1].start, 4) && notes[1].key == kKeys - 1 && notes[0].key == kKeys - 5,
          "mover em grupo para na borda sem deformar o desenho");
    transpose(notes, {0, 1}, -200);
    check(notes[0].key == 0 && notes[1].key == 0, "transpor respeita o limite");

    resize(notes, {0}, copy(notes, {0}), -10, 0.5f);
    check(near(notes[0].length, 0.5f), "redimensionar respeita o mínimo");

    notes = {};
    add(notes, 0, 0, 4, 60);
    check(slice(notes, 0, 1) && notes.size() == 2 && near(notes[0].length, 1) && near(notes[1].start, 1) && near(notes[1].length, 3),
          "cortar divide a nota em duas");
    check(!slice(notes, 0, 0) && notes.size() == 2, "cortar na borda não faz nada");

    notes = {};
    add(notes, 0, 1.3f, 1, 60);
    quantize(notes, {0}, 1);
    check(near(notes[0].start, 1), "quantizar alinha o início ao snap");

    const auto copies = duplicate(notes, {0});
    check(copies.size() == 1 && notes.size() == 2 && near(notes[1].start, 2), "duplicar coloca a cópia logo depois");
    const auto pasted = paste(notes, copy(notes, {0, 1}), 3);
    check(pasted.size() == 2 && notes.size() == 4 && notes[3].channel == 3, "colar leva as notas para o canal atual");
    erase(notes, pasted);
    check(notes.size() == 2 && notes[1].channel == 0, "apagar remove só as selecionadas");
    check(overlaps(notes, 0, 60, 1.5f, 1) && !overlaps(notes, 0, 61, 1.5f, 1), "detecta sobreposição");

    Project project;
    History history;
    const auto before = project.pattern().notes.size();
    history.checkpoint(project);
    add(project.pattern().notes, 0, 20, 1, 60);
    check(near(patternLength(project.pattern()), 32), "o pattern cresce em compassos inteiros");
    project.currentChannel = 2;
    check(history.undo(project) && project.pattern().notes.size() == before && project.currentChannel == 2,
          "desfazer volta as notas e mantém o canal selecionado");
    check(history.redo(project) && project.pattern().notes.size() == before + 1, "refazer");
    check(!history.redo(project), "refazer sem histórico não faz nada");

    project.pattern().notes.back().muted = true;
    check(project.sequence().notes.size() == before && near(project.sequence().length, 32),
          "nota silenciada não vai para o motor, mas conta no tamanho");

    // Playlist e modo Song
    Project song;
    check(song.clips.size() == 4 && near(song.songLength(), 64), "o projeto novo tem 4 compassos na Playlist");
    song.clips.clear();
    check(near(song.songLength(), 16) && song.sequence(Mode::Song).notes.empty(), "Playlist vazia: um compasso de silêncio");

    song.patterns[0].notes = {{0, 1, 0, 60, 0.8f}, {12, 1, 0, 60, 0.8f}};
    song.clips = {{0, 0, 16, 40}};
    auto flat = song.sequence(Mode::Song);
    check(flat.notes.size() == 5 && near(flat.notes[0].start, 16) && near(flat.notes[4].start, 48) && near(flat.length, 64),
          "o clipe repete o pattern até o fim dele, e a música fecha o compasso");
    song.clips[0].length = 8;
    check(song.sequence(Mode::Song).notes.size() == 1, "clipe menor que o pattern corta as notas de fora");
    song.patterns[0].notes[0].muted = true;
    check(song.sequence(Mode::Song).notes.empty(), "nota silenciada não toca na música");
    song.patterns[0].notes[0].muted = false;
    song.mutedTracks[0] = true;
    check(song.sequence(Mode::Song).notes.empty(), "pista silenciada não toca");
    song.mutedTracks[0] = false;

    song.clips.clear();
    const auto first = arrange::insert(song, 37, 2);
    check(near(song.clips[first].start, 32) && near(song.clips[first].length, 16) && song.clips[first].track == 2,
          "inserir alinha o clipe no começo do compasso");
    check(arrange::clipAt(song, 40, 2) == 0 && arrange::clipAt(song, 40, 3) < 0 && arrange::clipAt(song, 48, 2) < 0,
          "encontra o clipe por tempo e pista");
    const auto origin = song.clips[0];
    arrange::move(song.clips[0], origin, -100, kTracks);
    check(near(song.clips[0].start, 0) && song.clips[0].track == kTracks - 1, "mover não sai da grade");
    arrange::resize(song, song.clips[0], origin, -100, 4);
    check(near(song.clips[0].length, 4), "redimensionar respeita o mínimo");
    arrange::erase(song.clips, 0);
    check(song.clips.empty(), "apagar clipe");

    History songHistory;
    song.patterns.push_back({"Refrão", {}});
    songHistory.checkpoint(song);
    arrange::insert(song, 0, 0);
    song.currentPattern = 1;
    check(songHistory.undo(song) && song.clips.empty() && song.currentPattern == 1,
          "desfazer um clipe não troca o pattern selecionado");

    // canais
    {
        Project p;
        History past;
        p.patterns.push_back({"Dois", {{0, 1, 0, 60, 0.8f}, {0, 1, 2, 60, 0.8f}, {4, 1, 4, 50, 0.8f}}});
        past.checkpoint(p);
        check(rack::add(p, zest::Instrument::FM) && p.channels.size() == 6 && p.currentChannel == 5
                  && p.channels[5].config.insert == 0 && p.channels[5].colour == 0
                  && p.channels[5].name == "Zest FM" && defaultKey(p.channels[5].config) == 48,
              "canal novo: no fim, saindo no Master, na cor padrão");
        auto audio = std::make_shared<zest::SampleData>();
        audio->left.assign(100, 0.5f);
        audio->right = audio->left;
        p.channels[2].sample = audio;
        const auto firstPattern = p.patterns[0].notes.size();
        past.checkpoint(p);
        p.currentChannel = 4;
        check(rack::remove(p, 2) && p.channels.size() == 5 && p.channels[2].name == "Caixa" && p.currentChannel == 3,
              "excluir canal mantém a seleção no mesmo instrumento");
        const auto& second = p.patterns[1].notes;
        check(p.patterns[0].notes.size() == firstPattern - 4 && second.size() == 2 && second[0].channel == 0
                  && second[1].channel == 3,
              "excluir leva as notas dele em todos os patterns e renumera as outras");
        check(past.undo(p) && p.channels.size() == 6 && p.patterns[0].notes.size() == firstPattern
                  && p.patterns[1].notes.size() == 3 && p.channels[2].sample == audio,
              "desfazer devolve o canal, as notas e o sample");
        while (rack::add(p, zest::Instrument::Kick)) {}
        check(p.channels.size() == zest::kMaxChannels, "no máximo 256 canais");
        Project one;
        while (one.channels.size() > 1) rack::remove(one, 0);
        check(!rack::remove(one, 0) && one.channels.size() == 1, "o último canal não pode ser excluído");
        Project band;
        rack::solo(band, 2);
        bool only = true;
        for (int i = 0; i < 5; ++i) only = only && band.channels[static_cast<size_t>(i)].muted == (i != 2);
        rack::solo(band, 2);
        bool all = true;
        for (const auto& c : band.channels) all = all && !c.muted;
        check(only && all, "solo liga só um; repetir liga todos");
    }

    // sincronização do mixer com o motor
    {
        using zest::EffectType;
        auto render = [](zest::Engine& e) {
            std::vector<float> out, l(256), r(256);
            e.play();
            for (int i = 0; i < 300; ++i) {
                e.process(l.data(), r.data(), 256);
                out.insert(out.end(), l.begin(), l.end());
                out.insert(out.end(), r.begin(), r.end());
            }
            return out;
        };
        Project p;
        zest::Engine live(48000);
        p.sendMusic(live);
        MixerSync sync;
        check(sync.sync(p, live) && sync.effectsSent() == 1, "envia o reverb do demo");
        check(sync.sync(p, live) && sync.effectsSent() == 1 && sync.paramsSent() == 0, "sem mudanças, não envia nada");

        auto& slots = p.inserts[1].slots;
        slots = {makeSlot(EffectType::Distortion), makeSlot(EffectType::Filter), makeSlot(EffectType::Tremolo)};
        sync.sync(p, live);
        const int created = sync.effectsSent();
        slots[1].params[1] = 600;
        sync.sync(p, live);
        check(sync.effectsSent() == created && sync.paramsSent() == 1, "mexer num knob envia só o parâmetro");

        std::swap(slots[0], slots[2]);
        sync.sync(p, live);
        std::swap(slots[1], slots[2]);
        sync.sync(p, live);
        check(sync.effectsSent() == created, "trocar a ordem não recria os efeitos");

        slots.erase(slots.begin());
        slots.insert(slots.begin() + 1, makeSlot(EffectType::Bitcrusher));
        p.inserts[1].pan = -0.4f;
        p.inserts[1].mid = 6;
        slots[0].on = false;
        sync.sync(p, live);
        check(sync.effectsSent() == created + 2, "remover e inserir mexe só nesses dois");

        // depois de tantas mudanças, o motor soa igual a um criado do zero com o mesmo projeto
        zest::Engine fresh(48000), replay(48000);
        p.sendTo(fresh);
        Project steps = p;
        MixerSync again;
        steps.sendMusic(replay);
        auto& other = steps.inserts[1].slots;
        const auto target = other;
        other = {target[2], target[0]};
        again.sync(steps, replay);
        other = {target[0], target[1], target[2]};
        again.sync(steps, replay);
        check(render(fresh) == render(replay), "o motor atualizado aos poucos soa igual a um novo");

        History undo;
        undo.checkpoint(p);
        const int before = sync.effectsSent();
        p.inserts[2].slots[0].params[1] = 0.9f;
        sync.sync(p, live);
        undo.undo(p);
        sync.sync(p, live);
        check(sync.effectsSent() == before, "desfazer um knob não recria o efeito");
    }

    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
