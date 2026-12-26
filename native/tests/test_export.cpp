// Gera um arquivo de cada formato e confere se o JUCE consegue lê-lo de volta.
// Uso: zest_export_test <pasta de saída>
#include "../app/MidiSong.hpp"
#include "../app/Arrange.hpp"
#include "../app/Autosave.hpp"
#include "../app/Project.hpp"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const juce::String& what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what.toRawUTF8());
    if (!ok) ++failures;
}

static float peakOfFile(const juce::File& file) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr) return -1;
    juce::AudioBuffer<float> audio(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio.getMagnitude(0, audio.getNumSamples());
}

static bool testMarkersAndFades(const juce::File& folder) {
    Project p;
    p.markers.push_back({16, juce::String::fromUTF8("Refrão")});
    p.inserts[1].slots.push_back(makeSlot(zest::EffectType::Reverb));
    const int reverb = p.inserts[1].slots.back().id;
    p.automation.push_back({0, 0, 0, {{0, 0.2f}, {32, 1.0f}}});
    p.automation.push_back({1, reverb, 0, {{4, 0.5f}}});
    auto sound = std::make_shared<zest::SampleData>();
    sound->rate = 48000;
    sound->left.assign(48000, 0.25f);
    sound->right = sound->left;
    arrange::addAudio(p, sound, "voz", 5, 0);
    p.clips.back().in.seconds = 0.25;
    p.clips.back().out.seconds = 0.125;
    const auto file = folder.getChildFile("marcadores.zestproj");
    Project back;
    const auto played = p.sequence(Mode::Song).automation;
    return played.size() == 2 && played[1].slot == static_cast<int>(p.inserts[1].slots.size()) - 1 && p.save(file).wasOk()
           && back.load(file).wasOk() && back.automation.size() == 2 && back.automation[0].points.size() == 2
           && back.automation[1].slot == back.inserts[1].slots.back().id && back.markers.size() == 1 && back.markers[0].step == 16
           && back.markers[0].name == p.markers[0].name && std::abs(back.clips.back().in.seconds - 0.25) < 1e-6
           && std::abs(back.clips.back().out.seconds - 0.125) < 1e-6;
}

/** O que a janela de exportar oferece: vários formatos de uma vez, mono, marcadores no WAV, sem o atraso, canais separados e desistir. */
void testRenderChoices(const juce::File& folder) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto open = [&](const juce::File& f) { return std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(f)); };
    const auto firstSound = [&](const juce::File& f) {
        const auto r = open(f);
        if (r == nullptr) return -1;
        juce::AudioBuffer<float> all(2, static_cast<int>(r->lengthInSamples));
        r->read(&all, 0, all.getNumSamples(), 0, true, true);
        for (int i = 0; i < all.getNumSamples(); ++i)
            if (std::abs(all.getSample(0, i)) > 1e-4f) return i;
        return -1;
    };
    Project p;
    ExportOptions o;
    o.repeats = 1, o.bits = 32;
    const auto at = [&](const char* name) { return folder.getChildFile(name); };
    const juce::Array<juce::File> many{at("varios.wav"), at("varios.flac"), at("varios.ogg"), at("varios.mid")};
    bool all = exportFiles(p, many, o).wasOk();
    for (const auto& f : many) all = all && f.getSize() > 100;
    check(all, "uma exportacao faz varios formatos");

    o.mode = Mode::Song;
    p.markers = {{16, "Refrão", Marker::Name}, {32, {}, Marker::Loop}};
    o.noteMarkers = true, o.tempoInfo = true, o.sides = ExportSides::Merged;
    check(exportProject(p, at("marcas.wav"), o).wasOk(), "exportar com marcadores");
    if (const auto r = open(at("marcas.wav"))) {
        const auto& m = r->metadataValues;
        const auto labelled = [&](const juce::String& name) {
            for (int i = 0; i < m.getValue("NumCueLabels", "0").getIntValue(); ++i)
                if (m.getValue("CueLabel" + juce::String(i) + "Text", {}) == name) return true;
            return false;
        };
        check(r->numChannels == 1 && m.getValue("NumCuePoints", "0").getIntValue() > 8 && labelled("Refrão"), "o WAV leva os marcadores e o comeco das notas, em mono");
        check(m.getValue("NumSampleLoops", "0") == "1" && std::abs(m.getValue("Loop0Start", "0").getDoubleValue() - p.secondsAt(32, Mode::Song) * 48000) < 2, "e o trecho que repete");
        check(std::abs(m.getValue(juce::WavAudioFormat::acidTempo, "0").getDoubleValue() - p.tempo) < 0.01, "e o tempo");
    } else {
        check(false, "abrir o WAV com marcadores");
    }

    Project late;
    ExportOptions plain;
    plain.repeats = 1;
    exportProject(late, at("reto.wav"), plain);
    late.inserts[0].slots.push_back(makeSlot(zest::EffectType::Maximizer));
    exportProject(late, at("sem-atraso.wav"), plain);
    plain.trimDelay = false;
    exportProject(late, at("com-atraso.wav"), plain);
    const int straight = firstSound(at("reto.wav")), trimmed = firstSound(at("sem-atraso.wav")), kept = firstSound(at("com-atraso.wav"));
    check(straight >= 0 && std::abs(trimmed - straight) < 20 && std::abs(kept - trimmed - 240) < 20, "o silencio do atraso dos plugins sai, ou fica se a pessoa quiser");

    Project mix;
    for (auto& c : mix.channels) c.config.insert = 0;
    mix.channels[0].config.insert = 1;
    mix.channels[1].config.insert = 2;
    mix.inserts[2].routes = {{5}};
    check(insertsInUse(mix, Mode::Pattern) == std::vector<int>({1, 2, 5}), "os canais do mixer com som, e so eles");
    mix.insert(zest::kCurrent).slots.push_back(makeSlot(zest::EffectType::Distortion));
    juce::Array<juce::File> stems;
    ExportWork work;
    plain.work = &work, plain.current = 1;
    const auto split = exportInserts(mix, {0, 1, zest::kCurrent}, at("separados"), plain, &stems);
    check(split.wasOk() && stems.size() == 3 && firstSound(stems[1]) >= 0 && firstSound(stems[2]) >= 0 && !stems[1].hasIdenticalContentTo(stems[2]) && work.progress() > 0.99,
          "o Atual sai com os efeitos dele, e o andamento chega ao fim");
    work.stop = true;
    check(exportProject(mix, at("desisti.wav"), plain).failed() && !at("desisti.wav").exists(), "desistir no meio nao deixa arquivo");
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(argv[1]));
    folder.createDirectory();
    const Project project;
    check(testMarkersAndFades(folder), "marcadores e fades voltam ao reabrir");

    testRenderChoices(folder);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const auto& f : kExportFormats) {
        const auto file = folder.getChildFile("demo." + juce::String(f.extension));
        const auto result = exportProject(project, file);
        check(result.wasOk() && file.getSize() > 0,
              juce::String(f.extension) + ": " + juce::String(file.getSize()) + " bytes " + result.getErrorMessage());
        if (juce::String(f.extension) == "mid") {
            juce::FileInputStream in(file);
            juce::MidiFile midi;
            int notes = 0;
            if (midi.readFrom(in))
                for (int t = 0; t < midi.getNumTracks(); ++t)
                    for (auto* e : *midi.getTrack(t))
                        if (e->message.isNoteOn()) ++notes;
            check(notes == 4 * static_cast<int>(project.sequence().notes.size()), "mid: " + juce::String(notes) + " notas");
        } else if (juce::String(f.extension) == "m4a") { // o JUCE não lê AAC: só a marca do formato e o tamanho
            juce::FileInputStream in(file);
            char head[12]{};
            check(in.read(head, 12) == 12 && juce::String(head + 4, 4) == "ftyp" && file.getSize() > 48000, "m4a: um arquivo de verdade");
        } else if (juce::String(f.extension) != "mp3") { // o MP3 é conferido com ffprobe
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
            bool ok = reader != nullptr && reader->numChannels == 2 && reader->lengthInSamples > 48000 * 7;
            float peak = 0;
            if (ok) {
                juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
                reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
                peak = audio.getMagnitude(0, audio.getNumSamples());
                ok = peak > 0.1f && peak <= 1.05f;
            }
            check(ok, juce::String(f.extension) + ": lido de volta, pico " + juce::String(peak, 2));
        }
    }

    auto read = [&](const juce::File& file, juce::AudioBuffer<float>& audio) {
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr) return 0;
        audio.setSize(2, static_cast<int>(reader->lengthInSamples));
        reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
        return static_cast<int>(reader->bitsPerSample);
    };

    // bit depth: 16 (com dithering), 24 e 32 em ponto flutuante
    juce::AudioBuffer<float> mix, other;
    const auto full = folder.getChildFile("mix32.wav");
    check(exportProject(project, full, {4, 32}).wasOk() && read(full, mix) == 32, "wav de 32 bits");
    for (int bits : {16, 24}) {
        const auto file = folder.getChildFile("mix" + juce::String(bits) + ".wav");
        bool ok = exportProject(project, file, {4, bits}).wasOk() && read(file, other) == bits
                  && other.getNumSamples() == mix.getNumSamples();
        float worst = 1;
        if (ok) {
            worst = 0;
            for (int i = 0; i < mix.getNumSamples(); ++i)
                worst = juce::jmax(worst, std::abs(mix.getSample(0, i) - other.getSample(0, i)));
        }
        check(ok && worst < (bits == 16 ? 3.0f / 32768.0f : 3.0f / 8388608.0f),
              "wav de " + juce::String(bits) + juce::String::fromUTF8(" bits, igual ao de 32 bits dentro da precisão"));
    }

    { // a exportação usa o mixer do projeto
        Project dry;
        dry.inserts[zest::kDemoReverbInsert].slots.clear();
        const auto file = folder.getChildFile("sem-reverb.wav");
        bool differs = false;
        if (exportProject(dry, file, {4, 32}).wasOk() && read(file, other) == 32 && other.getNumSamples() == mix.getNumSamples())
            for (int i = 0; i < mix.getNumSamples() && !differs; ++i)
                differs = std::abs(mix.getSample(0, i) - other.getSample(0, i)) > 0.01f;
        check(differs, juce::String::fromUTF8("tirar o reverb do mixer muda o arquivo exportado"));
    }

    // stems: a soma deles tem que dar a mixagem completa
    juce::Array<juce::File> stems;
    const bool exported = exportStems(project, folder.getChildFile("stems"), {4, 32}, &stems).wasOk();
    check(exported && stems.size() == 4, "stems: " + juce::String(stems.size()) + " arquivos (4 canais com notas)");
    juce::AudioBuffer<float> sum(2, mix.getNumSamples());
    sum.clear();
    bool sameLength = true;
    for (const auto& file : stems) {
        read(file, other);
        if (other.getNumSamples() != sum.getNumSamples()) { sameLength = false; continue; }
        for (int c = 0; c < 2; ++c) sum.addFrom(c, 0, other, c, 0, other.getNumSamples());
    }
    for (int c = 0; c < 2; ++c) sum.addFrom(c, 0, mix, c, 0, mix.getNumSamples(), -1.0f);
    const float difference = sum.getMagnitude(0, sum.getNumSamples());
    check(sameLength && difference < 0.001f, juce::String::fromUTF8("soma dos stems = mixagem (diferença ") + juce::String(difference, 6) + ")");

    // salvar e abrir o projeto
    Project changed;
    changed.tempo = 99;
    changed.channels[2].muted = true;
    changed.channels[4].name = "Meu baixo";
    changed.inserts[0].volume = 0.5f;
    {
        auto& m = changed.inserts[3];
        m.name = "Pratos";
        m.pan = -0.5f;
        m.muted = true;
        m.eq[0].gain = 3;
        m.eq[1] = {-6, 700, 0.6f};
        m.eq[2].gain = 9;
        m.slots = {makeSlot(zest::EffectType::Phaser), makeSlot(zest::EffectType::Delay)};
        m.slots[0].on = false;
        m.slots[1].params = {5, 0.5f, 0.7f};
        changed.inserts[zest::kDemoReverbInsert].slots.clear(); // o reverb do demo foi removido
    }
    changed.pattern().notes.push_back({40, 2, 4, 50, 0.5f, true}); // terceiro compasso, silenciada
    changed.patterns.push_back({juce::String::fromUTF8("Refrão"), {}});
    changed.clips = {{1, 3, 32, 24}};
    changed.mutedTracks[5] = true;
    const auto saved = folder.getChildFile("demo.zestproj");
    check(changed.save(saved).wasOk(), "projeto salvo");
    Project loaded;
    const bool opened = loaded.load(saved).wasOk();
    check(opened && juce::exactlyEqual(loaded.tempo, 99.0f) && loaded.channels[2].muted
              && loaded.channels[4].name == "Meu baixo" && juce::exactlyEqual(loaded.inserts[0].volume, 0.5f)
              && loaded.patterns.size() == 2 && loaded.pattern().notes.size() == changed.pattern().notes.size()
              && loaded.pattern().notes.back().muted && juce::exactlyEqual(patternLength(loaded.pattern()), 48.0f)
              && loaded.clips.size() == 1 && loaded.clips[0].pattern == 1 && loaded.clips[0].track == 3
              && juce::exactlyEqual(loaded.clips[0].start, 32.0f) && juce::exactlyEqual(loaded.clips[0].length, 24.0f)
              && loaded.mutedTracks[5] && !loaded.mutedTracks[0],
          "projeto reaberto com os mesmos dados");
    {
        const auto& m = loaded.inserts[3];
        check(m.name == "Pratos" && juce::exactlyEqual(m.pan, -0.5f) && m.muted
                  && m.eq == changed.inserts[3].eq && m.slots.size() == 2
                  && m.slots[0].type == zest::EffectType::Phaser && !m.slots[0].on
                  && m.slots[1].type == zest::EffectType::Delay && juce::exactlyEqual(m.slots[1].params[0], 5.0f)
                  && juce::exactlyEqual(m.slots[1].params[2], 0.7f) && loaded.inserts[zest::kDemoReverbInsert].slots.empty(),
              "mixer reaberto: pan, mudo, EQ, plugins; o reverb removido continua removido");
    }
    {
        const auto odd = folder.getChildFile("plugins.zestproj");
        auto data = juce::JSON::parse(saved.loadFileAsString());
        auto insert = data.getProperty("inserts", {})[3];
        insert.getDynamicObject()->setProperty("slots", juce::JSON::parse(
            "[{\"type\":\"inventado\"},{\"type\":\"delay\",\"params\":{\"time\":999,\"mix\":-5}}]"));
        odd.replaceWithText(juce::JSON::toString(data));
        Project other;
        check(other.load(odd).wasOk() && other.inserts[3].slots.size() == 2 && other.inserts[3].slots[0].empty()
                  && juce::exactlyEqual(other.inserts[3].slots[1].params[0], 16.0f)
                  && juce::exactlyEqual(other.inserts[3].slots[1].params[2], 0.0f),
              juce::String::fromUTF8("plugin desconhecido deixa o lugar vazio e valores fora da faixa são limitados"));
    }

    const auto old = folder.getChildFile("versao1.zestproj");
    old.replaceWithText("{\"format\":\"zest-native\",\"version\":1,\"tempo\":140,\"muted\":[false,true,false,false,false],"
                        "\"volumes\":[1,1,0.5,1,1,1],\"notes\":[[0,1,0,60,0.8],[4,2,4,40,0.7]]}");
    Project migrated;
    check(migrated.load(old).wasOk() && juce::exactlyEqual(migrated.tempo, 140.0f) && migrated.channels[1].muted
              && migrated.pattern().notes.size() == 2 && migrated.clips.empty()
              && juce::exactlyEqual(migrated.inserts[2].volume, 0.5f) && migrated.inserts[2].slots.size() == 1
              && migrated.inserts[2].slots[0].type == zest::EffectType::Reverb,
          juce::String::fromUTF8("projeto salvo na versão 1 ainda abre"));

    const auto older = folder.getChildFile("versao2.zestproj");
    {
        // um projeto salvo antes da Playlist: igual ao atual, sem clipes
        auto data = juce::JSON::parse(saved.loadFileAsString());
        data.getDynamicObject()->setProperty("version", 2);
        data.getDynamicObject()->removeProperty("inserts");
        data.getDynamicObject()->setProperty("volumes", juce::Array<juce::var>{1, 1, 1, 1});
        data.getDynamicObject()->removeProperty("clips");
        data.getDynamicObject()->removeProperty("mutedTracks");
        older.replaceWithText(juce::JSON::toString(data));
    }
    Project second;
    check(second.load(older).wasOk() && second.patterns.size() == 2 && second.clips.empty()
              && second.inserts[zest::kDemoReverbInsert].slots.size() == 1,
          juce::String::fromUTF8("projeto salvo na versão 2 ainda abre, com o reverb"));
    {
        auto data = juce::JSON::parse(older.loadFileAsString());
        data.getDynamicObject()->setProperty("version", 3);
        data.getDynamicObject()->setProperty("clips", juce::JSON::parse("[[0,0,0,16]]"));
        data.getDynamicObject()->setProperty("mutedTracks", juce::Array<juce::var>{});
        older.replaceWithText(juce::JSON::toString(data));
        Project third;
        check(third.load(older).wasOk() && third.clips.size() == 1 && third.inserts[zest::kDemoReverbInsert].slots.size() == 1,
              juce::String::fromUTF8("projeto salvo na versão 3 ainda abre, com o reverb"));
    }

    // música inteira: o demo no compasso 1 e de novo no compasso 3, com um compasso vazio no meio
    Project song;
    song.clips = {{0, 0, 0, 16}, {0, 1, 32, 16}};
    const double bar = 16 * 60.0 / song.tempo / 4;
    const auto songFile = folder.getChildFile("musica.wav");
    juce::AudioBuffer<float> music;
    const bool rendered = exportProject(song, songFile, {4, 32, Mode::Song}).wasOk() && read(songFile, music) == 32;
    const int expected = juce::roundToInt((3 * bar + 2) * 48000);
    check(rendered && std::abs(music.getNumSamples() - expected) <= 1, juce::String::fromUTF8("música: 3 compassos mais a cauda"));
    if (rendered) {
        const int perBar = juce::roundToInt(bar * 48000);
        // último quarto do compasso vazio, quando a cauda do primeiro já acabou
        const float gap = music.getMagnitude(perBar * 7 / 4, perBar / 4);
        const float third = music.getMagnitude(2 * perBar, perBar);
        check(third > 0.1f && gap < third / 4, juce::String::fromUTF8("música: silêncio no compasso vazio, som no terceiro"));
    }
    const auto songMidi = folder.getChildFile("musica.mid");
    int songNotes = 0;
    if (exportProject(song, songMidi, {4, 24, Mode::Song}).wasOk()) {
        juce::FileInputStream in(songMidi);
        juce::MidiFile midi;
        if (midi.readFrom(in))
            for (int t = 0; t < midi.getNumTracks(); ++t)
                for (auto* e : *midi.getTrack(t))
                    if (e->message.isNoteOn()) ++songNotes;
    }
    check(songNotes == 2 * static_cast<int>(song.sequence().notes.size()), juce::String::fromUTF8("música em MIDI: todas as notas, uma vez"));
    juce::Array<juce::File> songStems;
    check(exportStems(song, folder.getChildFile("stems-musica"), {4, 32, Mode::Song}, &songStems).wasOk() && songStems.size() == 4,
          juce::String::fromUTF8("música em stems: 4 arquivos"));

    { // instrumentos novos e sampler: salvar, abrir e exportar
        auto audio = std::make_shared<zest::SampleData>();
        audio->rate = 44100;
        for (int i = 0; i < 8000; ++i) {
            audio->left.push_back(0.5f * std::sin(i * 0.05f));
            audio->right.push_back(0.3f * std::sin(i * 0.07f));
        }
        const auto wav = folder.getChildFile("fonte.wav");
        {
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(wav);
            static_cast<juce::FileOutputStream*>(stream.get())->setPosition(0);
            static_cast<juce::FileOutputStream*>(stream.get())->truncate();
            juce::WavAudioFormat format;
            auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(44100).withNumChannels(2).withBitsPerSample(24));
            const float* const data[2] = {audio->left.data(), audio->right.data()};
            writer->writeFromFloatArrays(data, 2, 8000);
        }
        std::shared_ptr<const zest::SampleData> imported;
        check(loadSample(wav, imported).wasOk() && imported->left.size() == 8000 && juce::exactlyEqual(imported->rate, 44100.0f),
              "importar um WAV como sample");
        // os outros formatos oferecidos na importação (gerados pela própria exportação, acima)
        for (const char* extension : {"aiff", "flac", "ogg", "mp3"}) {
            std::shared_ptr<const zest::SampleData> loadedFile;
            const bool read48 = loadSample(folder.getChildFile("demo." + juce::String(extension)), loadedFile).wasOk()
                                && juce::exactlyEqual(loadedFile->rate, 48000.0f)
                                && std::abs(static_cast<int>(loadedFile->left.size()) - 456000) < 4800;
            check(read48, "importar " + juce::String(extension) + " como sample");
        }
        // taxas de amostragem comuns, em mono, sobrevivem a salvar e abrir
        for (const float rate : {8000.0f, 22050.0f, 24000.0f, 32000.0f, 88200.0f, 96000.0f, 192000.0f, 37800.0f}) {
            Project one;
            auto data = std::make_shared<zest::SampleData>();
            data->rate = rate;
            for (int i = 0; i < 1000; ++i) data->left.push_back(0.4f * std::sin(i * 0.1f));
            data->right = data->left;
            one.channels[0].config.type = zest::Instrument::Sampler;
            one.channels[0].sample = data;
            const auto path = folder.getChildFile("taxa.zestproj");
            Project again;
            check(one.save(path).wasOk() && again.load(path).wasOk() && again.channels[0].sample != nullptr
                      && juce::exactlyEqual(again.channels[0].sample->rate, rate)
                      && again.channels[0].sample->left.size() == 1000,
                  "sample de " + juce::String(rate, 0) + " Hz salvo e reaberto");
        }
        { // swing e pitch gerais
            Project p = Project::blank();
            check(p.pattern().notes.empty() && p.clips.empty() && p.patterns.size() == 1 && p.channels.size() == 5
                      && p.inserts[2].slots.empty(),
                  "projeto novo: canais prontos, sem notas, clipes nem plugins");
            p.pattern().notes = {{0, 1, 0, 60, 0.8f}, {1, 1, 0, 60, 0.8f}, {2, 1, 0, 60, 0.8f}, {15.8f, 0.2f, 0, 126, 0.8f}};
            p.swing = 1;
            p.pitch = 3;
            const auto s = p.sequence();
            check(juce::exactlyEqual(s.notes[0].start, 0.0f) && juce::exactlyEqual(s.notes[1].start, 1.5f)
                      && juce::exactlyEqual(s.notes[2].start, 2.0f),
                  "swing atrasa só os passos pares");
            check(s.notes[3].start < s.length && s.notes[3].start > 15.8f, "swing não empurra a última nota para fora do loop");
            check(s.notes[0].key == 63 && s.notes[3].key == 127 && p.soundingKey(48) == 51
                      && p.pattern().notes[0].key == 60,
                  "pitch geral muda o que soa, não o que está escrito");
            const auto path = folder.getChildFile("seis.zestproj");
            Project again;
            check(p.save(path).wasOk() && again.load(path).wasOk() && juce::exactlyEqual(again.swing, 1.0f) && again.pitch == 3,
                  "swing e pitch salvos no projeto");
        }
        { // salvamento automático
            const auto home = folder.getChildFile("auto");
            home.deleteRecursively();
            Autosave autosave(home);
            Project p, back;
            bool saved = true;
            juce::String problem;
            check(!autosave.restore(back, saved, problem) && problem.isEmpty(), "sem salvamento automático, nada a recuperar");
            p.tempo = 93;
            check(autosave.write(p, false).wasOk() && autosave.restore(back, saved, problem) && !saved
                      && juce::exactlyEqual(back.tempo, 93.0f),
                  "salvamento automático recupera o projeto (ainda não salvo)");
            p.tempo = 141;
            check(autosave.write(p, true).wasOk() && autosave.restore(back, saved, problem) && saved
                      && juce::exactlyEqual(back.tempo, 141.0f),
                  "regravar substitui o anterior e lembra que já foi salvo");
            check(home.getNumberOfChildFiles(juce::File::findFiles) == 2, "sem arquivos temporários sobrando");
            autosave.file().replaceWithText("{ quebrado");
            Project untouched;
            check(!autosave.restore(untouched, saved, problem) && problem.isNotEmpty() && !autosave.file().exists()
                      && home.getChildFile("autosave-com-problema.zestproj").loadFileAsString() == "{ quebrado",
                  "arquivo estragado é guardado de lado, não apagado");

            auto big = std::make_shared<zest::SampleData>();
            big->rate = 44100;
            juce::Random random(1);
            for (int i = 0; i < 44100 * 60; ++i) {
                big->left.push_back(random.nextFloat() * 0.5f - 0.25f);
                big->right.push_back(random.nextFloat() * 0.5f - 0.25f);
            }
            p.channels[0].config.type = zest::Instrument::Sampler;
            p.channels[0].sample = big;
            auto timed = [&] {
                const auto began = juce::Time::getMillisecondCounterHiRes();
                const bool ok = autosave.write(p, false).wasOk();
                return ok ? juce::Time::getMillisecondCounterHiRes() - began : -1.0;
            };
            const double first = timed(), second = timed();
            std::printf("      salvamento automático com sample de 60 s: %.0f ms na primeira vez, %.0f ms depois\n", first, second);
            check(first >= 0 && second >= 0 && second < first, "o sample só é comprimido uma vez");

            p.tempo = 77;
            const auto began = juce::Time::getMillisecondCounterHiRes();
            const bool started = autosave.start(p, false);
            const double blocked = juce::Time::getMillisecondCounterHiRes() - began;
            p.tempo = 200; // mudar enquanto grava não afeta a cópia
            autosave.wait();
            Project background;
            std::printf("      em segundo plano a tela espera %.1f ms\n", blocked);
            check(started && blocked < 50 && autosave.takeError().isEmpty() && autosave.restore(background, saved, problem)
                      && juce::exactlyEqual(background.tempo, 77.0f),
                  "salvamento em segundo plano não trava a tela");
        }
        { // compasso, mudanças de tempo e repetição
            Project p;
            p.meter = {6, 8};
            p.tempoChanges = {{24, 90}, {48, 150}};
            p.loopOn = true;
            p.loopStart = 12;
            p.loopEnd = 36;
            const auto path = folder.getChildFile("tempo.zestproj");
            Project again;
            juce::String warning;
            check(p.save(path).wasOk() && again.load(path, &warning).wasOk() && warning.isEmpty() && again.meter.numerator == 6
                      && again.meter.denominator == 8 && again.tempoChanges.size() == 2 && juce::exactlyEqual(again.tempoChanges[1].bpm, 150.0f)
                      && again.loopOn && juce::exactlyEqual(again.loopEnd, 36.0f),
                  "compasso, mudanças de tempo e repetição salvos");
            p.meter = {5, 3};
            check(p.save(path).wasOk() && again.load(path, &warning).wasOk() && warning.isNotEmpty() && again.meter.numerator == 4,
                  "compasso inválido abre como 4/4, com aviso");

            Project song; // 4 compassos a 128; a metade final a 64 leva o dobro
            song.loopOn = true;
            song.loopStart = 0;
            song.loopEnd = 16;
            song.tempoChanges = {{32, song.tempo / 2}};
            ExportOptions options;
            options.mode = Mode::Song;
            const auto wav = folder.getChildFile("tempo.wav");
            check(exportProject(song, wav, options).wasOk(), "exportar com mudança de tempo");
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(wav));
            const double expected = 96 * 15.0 / song.tempo + 2.0; // 32 passos normais + 32 pela metade + cauda
            check(reader != nullptr && std::abs(reader->lengthInSamples / reader->sampleRate - expected) < 0.01,
                  "a duração segue o mapa de tempo e ignora a repetição");

            const auto mid = folder.getChildFile("tempo.mid");
            song.meter = {3, 4};
            check(exportProject(song, mid, options).wasOk(), "MIDI com compasso e mudanças de tempo");
            juce::FileInputStream in(mid);
            juce::MidiFile midi;
            int tempos = 0, three = 0;
            if (midi.readFrom(in))
                for (int t = 0; t < midi.getNumTracks(); ++t)
                    for (const auto* event : *midi.getTrack(t)) {
                        if (event->message.isTempoMetaEvent()) ++tempos;
                        if (event->message.isTimeSignatureMetaEvent()) {
                            int numerator = 0, denominator = 0;
                            event->message.getTimeSignatureInfo(numerator, denominator);
                            if (numerator == 3 && denominator == 4) ++three;
                        }
                    }
            check(tempos == 2 && three == 1, "o MIDI leva a fórmula de compasso e as duas velocidades");
        }
        { // buses, sends e sidechain no arquivo e na exportação
            Project p;
            p.inserts[1].routes = {{5}};
            p.inserts[2].routes = {{0, 0.25f}, {7, 0.5f, true}};
            p.inserts[3].slots.push_back(makeSlot(zest::EffectType::Compressor));
            p.inserts[3].slots.back().sidechain = 1;
            const auto path = folder.getChildFile("rotas.zestproj");
            Project again;
            juce::String warning;
            check(p.save(path).wasOk() && again.load(path, &warning).wasOk() && warning.isEmpty() && again.inserts[1].routes == p.inserts[1].routes
                      && again.inserts[2].routes == p.inserts[2].routes && again.inserts[3].slots.back().sidechain == 1
                      && again.routing() == p.routing(),
                  "ligações e sidechain salvos no projeto");

            Project loop;
            loop.inserts[1].routes = {{2}};
            loop.inserts[2].routes = {{1}, {0, 0.5f}};
            loop.inserts[3].routes = {{zest::kInserts + 5}};
            loop.inserts[4].routes = {{0}, {4}};
            const auto broken = folder.getChildFile("ciclo.zestproj");
            Project fixed;
            check(loop.save(broken).wasOk() && fixed.load(broken, &warning).wasOk() && warning.isNotEmpty()
                      && fixed.inserts[1].routes == std::vector<zest::Route>{{2}} && fixed.inserts[2].routes == std::vector<zest::Route>{{0, 0.5f}}
                      && fixed.inserts[3].routeTo(zest::kInserts + 5) == nullptr && fixed.inserts[4].routes == std::vector<zest::Route>{{0}},
                  "projeto com ciclo abre, sem as ligações ruins e com aviso");

            Project muted;
            for (int i = 1; i <= 5; ++i) muted.insert(i).routes = {{8}}; // os cinco canais do demo
            muted.inserts[8].volume = 0;
            const auto quiet = folder.getChildFile("bus-mudo.wav");
            check(exportProject(muted, quiet).wasOk() && peakOfFile(quiet) < 1e-4f, "a exportação respeita o volume do bus");
            muted.inserts[8].volume = 1;
            check(exportProject(muted, quiet).wasOk() && peakOfFile(quiet) > 0.1f, "e o bus aberto soa");
        }
        { // projetos da versão web (arquivos gerados pelo próprio código dela)
            const auto fixtures = juce::File::getCurrentWorkingDirectory().getChildFile(__FILE__).getSiblingFile("fixtures");
            Project web;
            juce::String warning;
            const Project demo;
            check(web.load(fixtures.getChildFile("web-demo.zest"), &warning).wasOk() && warning.isEmpty(), "abre o demo da web");

            bool channels = web.channels.size() == demo.channels.size();
            for (size_t i = 0; channels && i < demo.channels.size(); ++i) {
                const auto &a = web.channels[i], &b = demo.channels[i];
                const auto &x = a.config, &y = b.config;
                auto near = [](float p, float q) { return std::abs(p - q) < 1e-4f; };
                channels = a.name == b.name && a.colour != 0 && x.type == y.type && x.insert == y.insert
                           && near(x.volume, y.volume) && near(x.pan, y.pan) && x.wave == y.wave && near(x.attack, y.attack)
                           && near(x.decay, y.decay) && near(x.sustain, y.sustain) && near(x.release, y.release)
                           && near(x.cutoff, y.cutoff) && near(x.resonance, y.resonance) && near(x.detune, y.detune);
                if (!channels) std::printf("      canal %d diferente\n", static_cast<int>(i));
            }
            check(channels, "demo da web: canais iguais aos do demo nativo");
            auto notes = [](const Project& p) {
                juce::StringArray list;
                for (const auto& n : p.pattern().notes)
                    list.add(juce::String(n.channel) + " " + juce::String(n.start) + " " + juce::String(n.length) + " "
                             + juce::String(n.key) + " " + juce::String(n.velocity, 3));
                list.sort(false);
                return list.joinIntoString(";");
            };
            check(notes(web) == notes(demo), "demo da web: mesmas notas");
            bool mixer = true;
            for (size_t i = 0; i < demo.inserts.size(); ++i) {
                const auto &a = web.inserts[i], &b = demo.inserts[i];
                const bool same = a.name == b.name && std::abs(a.volume - b.volume) < 1e-4f && a.slots.size() == b.slots.size();
                if (!same)
                    std::printf("      insert %d: %s %.3f x %s %.3f\n", static_cast<int>(i), a.name.toRawUTF8(), a.volume,
                                b.name.toRawUTF8(), b.volume);
                mixer = mixer && same;
            }
            check(mixer && web.clips.size() == demo.clips.size() && juce::exactlyEqual(web.tempo, demo.tempo),
                  "demo da web: mesmo mixer, clipes e andamento");
            const auto a = folder.getChildFile("da-web.wav"), b = folder.getChildFile("nativo.wav");
            check(exportProject(web, a).wasOk() && exportProject(demo, b).wasOk() && a.hasIdenticalContentTo(b),
                  "demo da web soa exatamente igual ao nativo");

            Project full;
            check(full.load(fixtures.getChildFile("web-completo.zest"), &warning).wasOk(), "abre um projeto da web completo");
            const auto& synth = full.channels[4];
            check(juce::exactlyEqual(full.tempo, 97.0f) && std::abs(full.swing - 0.35f) < 1e-4f && full.pitch == -3
                      && synth.colour == 0xff123456u && std::abs(synth.config.volume - 0.55f) < 1e-4f
                      && std::abs(synth.config.pan + 0.4f) < 1e-4f && synth.config.wave == zest::Wave::Triangle
                      && juce::exactlyEqual(synth.config.cutoff, 1234.0f) && juce::exactlyEqual(synth.config.resonance, 7.0f)
                      && full.channels[1].muted,
                  "web: andamento, swing, pitch e ajustes dos canais");
            const bool sample = full.channels.size() == 6 && full.channels[5].config.type == zest::Instrument::Sampler
                                && full.channels[5].sample != nullptr && full.channels[5].sample->left.size() == 8000
                                && juce::exactlyEqual(full.channels[5].sample->rate, 22050.0f)
                                && full.channels[5].sampleName == "apito.wav";
            check(sample, "web: o sample vem dentro do projeto");
            check(full.patterns.size() == 2 && full.patterns[1].notes.size() == 2 && full.patterns[1].notes[0].channel == 5
                      && full.patterns[1].notes[0].muted && full.clips.size() == 1 && full.clips[0].pattern == 1
                      && full.clips[0].track == 3 && full.mutedTracks[3],
                  "web: patterns, clipes e pista silenciada (referências soltas são ignoradas)");
            const auto& strip = full.inserts[3];
            const auto& slots = full.inserts[2].slots;
            check(strip.name == "Pratos" && std::abs(strip.volume - 0.5f) < 1e-4f && strip.muted
                      && juce::exactlyEqual(strip.eq[0].gain, 6.0f) && juce::exactlyEqual(strip.eq[1].gain, -3.0f) && slots.size() == 2
                      && !slots[0].on && juce::exactlyEqual(slots[0].params[0], 3.5f)
                      && slots[1].type == zest::EffectType::Delay && juce::exactlyEqual(slots[1].params[0], 6.0f),
                  "web: mixer, EQ e plugins com os parâmetros");
            check(warning.contains("1 plugin"), "web: avisa o que não pôde ser trazido");
            const auto converted = folder.getChildFile("convertido.zestproj");
            Project again;
            check(full.save(converted).wasOk() && again.load(converted).wasOk() && again.channels[5].sample != nullptr,
                  "o projeto convertido salva e reabre no formato nativo");
        }
        const auto text = folder.getChildFile("nota.txt");
        text.replaceWithText("isto nao e audio");
        std::shared_ptr<const zest::SampleData> nothing;
        check(loadSample(text, nothing).failed() && nothing == nullptr, juce::String::fromUTF8("arquivo que não é áudio é recusado"));

        Project band;
        auto sampler = makeChannel(zest::Instrument::Sampler);
        sampler.name = "Meu sample";
        sampler.sample = imported;
        sampler.sampleName = "fonte.wav";
        sampler.config.insert = 6;
        sampler.colour = 0xff123456;
        band.channels.push_back(sampler);
        auto fm = makeChannel(zest::Instrument::FM);
        fm.config.ratio = 3.5f;
        fm.config.amount = 7;
        fm.config.damping = 0.8f;
        fm.config.drive = 0.9f;
        fm.config.length = 2;
        fm.config.detune = 33;
        fm.config.wave = zest::Wave::Triangle;
        band.channels.push_back(fm);
        band.pattern().notes.push_back({0, 2, 5, 60, 0.8f});
        band.pattern().notes.push_back({8, 2, 6, 48, 0.8f});
        const auto file = folder.getChildFile("banda.zestproj");
        Project back;
        const bool ok = band.save(file).wasOk() && back.load(file).wasOk() && back.channels.size() == 7;
        check(ok, "projeto com sampler salvo e reaberto");
        if (ok) {
            const auto& s = back.channels[5];
            const auto& k = back.channels[6].config;
            float worst = 1;
            if (s.sample && s.sample->left.size() == 8000) {
                worst = 0;
                for (size_t i = 0; i < 8000; ++i)
                    worst = juce::jmax(worst, std::abs(s.sample->left[i] - imported->left[i]),
                                       std::abs(s.sample->right[i] - imported->right[i]));
            }
            check(s.config.type == zest::Instrument::Sampler && s.name == "Meu sample" && s.sampleName == "fonte.wav"
                      && s.colour == 0xff123456 && worst < 1e-5f,
                  juce::String::fromUTF8("o áudio do sample vai dentro do projeto"));
            check(k.type == zest::Instrument::FM && juce::exactlyEqual(k.ratio, 3.5f) && juce::exactlyEqual(k.amount, 7.0f)
                      && juce::exactlyEqual(k.damping, 0.8f) && juce::exactlyEqual(k.drive, 0.9f)
                      && juce::exactlyEqual(k.length, 2.0f) && juce::exactlyEqual(k.detune, 33.0f) && k.wave == zest::Wave::Triangle,
                  juce::String::fromUTF8("os ajustes dos instrumentos são guardados"));
        }
        juce::Array<juce::File> parts;
        const auto all = folder.getChildFile("banda.wav");
        juce::AudioBuffer<float> whole, part;
        const bool done = exportProject(band, all, {1, 32}).wasOk() && read(all, whole) == 32
                          && exportStems(band, folder.getChildFile("stems-banda"), {1, 32}, &parts).wasOk() && parts.size() == 6;
        float difference = 1, samplerPeak = 0;
        if (done) {
            juce::AudioBuffer<float> total(2, whole.getNumSamples());
            total.clear();
            for (const auto& f : parts) {
                read(f, part);
                if (f.getFileName().contains("Meu sample")) samplerPeak = part.getMagnitude(0, part.getNumSamples());
                for (int c = 0; c < 2; ++c) total.addFrom(c, 0, part, c, 0, juce::jmin(part.getNumSamples(), total.getNumSamples()));
            }
            for (int c = 0; c < 2; ++c) total.addFrom(c, 0, whole, c, 0, whole.getNumSamples(), -1.0f);
            difference = total.getMagnitude(0, total.getNumSamples());
        }
        check(done && samplerPeak > 0.05f && difference < 0.001f, juce::String::fromUTF8("o sampler sai na exportação e nos stems"));

        // um canal da versão 4 guardava tipo e onda como números
        auto data = juce::JSON::parse(file.loadFileAsString());
        data.getDynamicObject()->setProperty("version", 4);
        data.getDynamicObject()->setProperty("channels", juce::JSON::parse("[{\"name\":\"A\",\"type\":5,\"wave\":1}]"));
        data.getDynamicObject()->setProperty("patterns", juce::JSON::parse("[{\"name\":\"P\",\"notes\":[]}]"));
        for (const char* list : {"clips", "mutedTracks"}) data.getDynamicObject()->setProperty(list, juce::Array<juce::var>{});
        file.replaceWithText(juce::JSON::toString(data));
        Project old4;
        check(old4.load(file).wasOk() && old4.channels[0].config.type == zest::Instrument::Bass808
                  && old4.channels[0].config.wave == zest::Wave::Square && juce::exactlyEqual(old4.channels[0].config.length, 0.9f),
              juce::String::fromUTF8("projeto salvo na versão 4 ainda abre"));
    }

    // importar MIDI: o que o app exporta, ele traz de volta
    {
        const Project source;
        const auto file = folder.getChildFile("volta.mid");
        Project target = Project::blank();
        const size_t channels = target.channels.size(), patterns = target.patterns.size();
        int notes = 0, left = 0;
        const bool ok = exportProject(source, file, {1}).wasOk() && importMidi(target, file, &notes, &left).wasOk();
        check(ok && notes == static_cast<int>(source.pattern().notes.size()) && left == 0
                  && target.patterns.size() == patterns && target.pattern().notes.size() == static_cast<size_t>(notes)
                  && target.channels.size() > channels,
              juce::String::fromUTF8("MIDI exportado volta com as mesmas notas"));
        bool sameTimes = ok;
        for (const auto& n : source.pattern().notes) {
            bool found = false;
            for (const auto& m : target.pattern().notes) found = found || std::abs(m.start - n.start) < 0.01f;
            sameTimes = sameTimes && found;
        }
        check(sameTimes, juce::String::fromUTF8("as notas do MIDI ficam nos mesmos tempos"));
        const auto junk = folder.getChildFile("lixo.mid");
        junk.replaceWithText("isto nao e midi");
        check(importMidi(target, junk).failed() && target.patterns.size() == patterns,
              juce::String::fromUTF8("MIDI estragado é recusado sem mexer no projeto"));
    }

    // áudio na Playlist
    {
        auto tone = std::make_shared<zest::SampleData>();
        tone->rate = 48000;
        tone->left.assign(48000 * 3, 0.3f);
        tone->right = tone->left;
        Project song = Project::blank();
        song.tempo = 120;
        const int at = arrange::addAudio(song, tone, "Voz", 2, 16);
        check(at == 0 && song.channels.size() == 6 && std::abs(song.clipLength(song.clips[0]) - 24.0f) < 0.01f
                  && std::abs(song.songLength() - 48) < 0.01f,
              juce::String::fromUTF8("3 s de áudio a 120 BPM ocupam 24 passos"));
        song.tempo = 160;
        check(std::abs(song.clipLength(song.clips[0]) - 32.0f) < 0.01f && std::abs(song.songLength() - 48) < 0.01f,
              juce::String::fromUTF8("com o BPM maior o bloco cresce e o áudio toca inteiro"));
        song.tempo = 120;

        const auto wav = folder.getChildFile("com-audio.wav");
        juce::AudioBuffer<float> out;
        const bool exported = exportProject(song, wav, {1, 32, Mode::Song}).wasOk() && read(wav, out) == 32;
        auto level = [&](double second) {
            return out.getMagnitude(0, juce::roundToInt(second * 48000), 480);
        };
        check(exported && level(1.0) < 0.001f && level(2.1) > 0.05f && level(4.8) > 0.05f && level(5.2) < 0.001f,
              juce::String::fromUTF8("a exportação toca o áudio no lugar certo"));
        juce::Array<juce::File> parts;
        juce::AudioBuffer<float> part;
        check(exportStems(song, folder.getChildFile("stems-audio"), {1, 32, Mode::Song}, &parts).wasOk() && parts.size() == 1
                  && read(parts[0], part) == 32 && parts[0].getFileName().contains("Voz") && part.getMagnitude(0, part.getNumSamples()) > 0.05f,
              juce::String::fromUTF8("o áudio sai no stem do canal dele"));

        { // a música começa no marcador "início", e um marcador que faria pular ou voltar não vale na exportação
            Project begun = song;
            begun.markers = {{16, "", Marker::Start}, {32, "", Marker::MarkerSkip}, {40, ""}, {48, "", Marker::Loop}};
            check(exportProject(begun, wav, {1, 32, Mode::Song}).wasOk() && read(wav, out) == 32 && level(0.1) > 0.05f && level(2.8) > 0.05f && level(3.2) < 0.001f
                      && std::abs(out.getNumSamples() / 48000.0 - 6) < 0.1,
                  juce::String::fromUTF8("exportar a partir do marcador de início"));
        }
        { // os blocos escolhidos viram um áudio, com o mixer do canal deles e sem o Master
            Project both = song;
            arrange::addAudio(both, tone, "Coro", 3, 40);
            both.inserts[0].volume = 0.5f;
            both.channels[5].config.insert = 1;
            both.inserts[1].volume = 0.5f;
            both.mutedTracks[2] = true;
            const auto one = renderClips(both, {0}, 16), all = renderClips(both, {0, 1}, 0);
            const auto at = [](const auto& sound, double second) { return std::abs(sound->left[static_cast<size_t>(second * sound->rate)]); };
            check(one != nullptr && all != nullptr && std::abs(secondsOf(*one) - 3) < 0.05 && std::abs(secondsOf(*all) - 8) < 0.05 && at(one, 1) > 0.05f && at(all, 1) < 0.001f
                      && std::abs(at(all, 6) / at(all, 3) - 2) < 0.02f && std::abs(at(one, 1) - at(all, 3)) < 0.001f,
                  juce::String::fromUTF8("juntar blocos num áudio passa pelo mixer e deixa o Master de fora"));
            both.clips[0].muted = true;
            check(renderClips(both, {0}, 0) == nullptr, juce::String::fromUTF8("blocos mudos não viram áudio"));
        }

        arrange::drag(song, arrange::edges(song, {0}, false, false), 4);
        const auto file = folder.getChildFile("audio.zestproj");
        Project back;
        const bool loadedOk = song.save(file).wasOk() && back.load(file).wasOk() && back.clips.size() == 1;
        check(loadedOk && back.clips[0].isAudio() && back.clips[0].channel == 5 && back.clips[0].track == 2
                  && std::abs(back.clips[0].start - 20) < 0.01f && std::abs(back.clips[0].offset - 0.5) < 0.001
                  && std::abs(back.clips[0].duration - 2.5) < 0.001 && back.channels[5].sample != nullptr
                  && back.channels[5].sample->left.size() == tone->left.size(),
              juce::String::fromUTF8("o bloco de áudio é salvo e reaberto"));

        auto edited = juce::JSON::parse(file.loadFileAsString());
        edited.getProperty("arrangements", {})[0].getDynamicObject()->setProperty(
            "clips", juce::JSON::parse("[{\"track\":0,\"channel\":0,\"duration\":1},{\"track\":1,\"pattern\":0}]"));
        file.replaceWithText(juce::JSON::toString(edited));
        Project partial;
        juce::String note;
        check(partial.load(file, &note).wasOk() && partial.clips.size() == 1 && !partial.clips[0].isAudio() && note.isNotEmpty(),
              juce::String::fromUTF8("bloco de áudio sem arquivo não impede abrir o projeto"));

        arrange::add(song, arrange::fresh(song, {ClipSource::Pattern, 0}, 0, 0));
        rack::remove(song, 0);
        const bool renumbered = song.clips.size() == 2 && song.clips[0].channel == 4;
        rack::remove(song, 4);
        check(renumbered && song.clips.size() == 1 && !song.clips[0].isAudio(),
              juce::String::fromUTF8("remover o canal leva junto o bloco de áudio"));

        auto longer = std::make_shared<zest::SampleData>();
        longer->rate = 8000;
        longer->left.assign(8000 * 90, 0.1f);
        longer->right = longer->left;
        Project big = Project::blank();
        arrange::addAudio(big, longer, "Longo", 0, 0);
        Project again;
        check(big.save(file).wasOk() && again.load(file).wasOk() && again.channels.back().sample != nullptr
                  && again.channels.back().sample->left.size() == longer->left.size(),
              juce::String::fromUTF8("áudio com mais de 60 s é salvo e reaberto"));
    }

    const auto broken = folder.getChildFile("quebrado.zestproj");
    broken.replaceWithText("{\"format\":\"zest-native\",\"version\":1,\"notes\":5}");
    check(loaded.load(broken).failed() && juce::exactlyEqual(loaded.tempo, 99.0f),
          juce::String::fromUTF8("arquivo inválido é recusado sem mexer no projeto"));

    {
        Project room;
        auto slot = makeSlot(zest::EffectType::Convolution);
        auto sound = std::make_shared<zest::SampleData>();
        sound->rate = 8000;
        sound->left.assign(400, 0.1f);
        sound->right = sound->left;
        slot.impulse = sound;
        slot.impulseName = "sala";
        room.inserts[0].slots.push_back(slot);
        const auto saved = folder.getChildFile("sala.zestproj");
        Project again;
        check(room.save(saved).wasOk() && again.load(saved).wasOk() && !again.inserts[0].slots.empty()
                  && again.inserts[0].slots.back().impulse != nullptr && again.inserts[0].slots.back().impulseName == "sala",
              juce::String::fromUTF8("o ambiente do reverb vai dentro do projeto"));
    }
    {
        Project mix;
        mix.channels[0].config.insert = 1;
        mix.channels[1].config.insert = 2;
        mix.inserts[1].routes = {{5}};
        mix.inserts[2].routes = {{5}};
        juce::Array<juce::File> groups, each;
        check(exportBusStems(mix, folder.getChildFile("grupos"), {1, 32}, &groups).wasOk()
                  && exportStems(mix, folder.getChildFile("um-a-um"), {1, 32}, &each).wasOk() && groups.size() < each.size(),
              juce::String::fromUTF8("stems por grupo: o que passa pelo mesmo bus sai num arquivo só"));
    }
    {
        Project duck;
        duck.channels[0].config.insert = 1; // bumbo
        duck.channels[4].config.insert = 2; // baixo, abaixado pelo bumbo
        auto comp = makeSlot(zest::EffectType::Compressor);
        comp.params[0] = -60;
        comp.sidechain = 1;
        duck.inserts[2].slots.push_back(comp);
        Project plain = duck;
        plain.inserts[2].slots.back().sidechain = -1;
        const auto bassOf = [&](const Project& p, const char* where) {
            juce::Array<juce::File> files;
            exportStems(p, folder.getChildFile(where), {1, 32}, &files);
            for (const auto& f : files)
                if (f.getFileName().startsWith("5 ")) return f;
            return juce::File();
        };
        const auto with = bassOf(duck, "com-sidechain"), without = bassOf(plain, "sem-sidechain");
        check(with.existsAsFile() && without.existsAsFile() && !with.hasIdenticalContentTo(without),
              juce::String::fromUTF8("o stem sai com o efeito do sidechain"));
    }
    {
        Project pack;
        auto sound = std::make_shared<zest::SampleData>();
        sound->rate = 8000;
        sound->left.assign(800, 0.25f);
        sound->right = sound->left;
        pack.channels[0].sample = sound;
        const auto zip = folder.getChildFile("pacote.zip");
        check(exportPackage(pack, zip, Mode::Pattern).wasOk(), juce::String::fromUTF8("o pacote .zip é criado"));
        juce::ZipFile opened(zip);
        juce::StringArray inside;
        for (int i = 0; i < opened.getNumEntries(); ++i) inside.add(opened.getEntry(i)->filename);
        const bool complete = inside.contains("pacote.zestproj") && inside.contains("pacote.wav") && inside.contains("pacote.mid")
                              && inside.size() == 4 && inside.joinIntoString("|").contains("audios/");
        check(complete, juce::String::fromUTF8("o pacote tem projeto, música, MIDI e os áudios"));
        const auto out = folder.getChildFile("pacote-aberto");
        Project again;
        check(opened.uncompressTo(out).wasOk() && again.load(out.getChildFile("pacote.zestproj")).wasOk()
                  && again.channels[0].sample != nullptr,
              juce::String::fromUTF8("o projeto de dentro do pacote abre com o áudio"));
    }

    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
