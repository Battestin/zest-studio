// Exportação: WAV, FLAC, OGG e AIFF pelo JUCE; MP3 pelo FFmpeg; MIDI pelo JUCE.
#include <map>
#include <set>
#include "Project.hpp"

const std::array<ExportFormat, 6> kExportFormats{{
    {"wav", "WAV (sem perdas, 24 bits)"},
    {"mp3", "MP3"},
    {"flac", "FLAC (sem perdas, comprimido)"},
    {"ogg", "OGG Vorbis"},
    {"aiff", "AIFF (sem perdas, 24 bits)"},
    {"mid", "MIDI (só as notas)"},
}};

namespace {
constexpr double kRate = 48000; // dos áudios gerados para dentro do projeto

juce::Result fail(const char* message) { return juce::Result::fail(juce::String::fromUTF8(message)); }

/** Toca o projeto num motor próprio, sem placa de som, e devolve o áudio. */
juce::AudioBuffer<float> render(const Project& project, const zest::Sequence& sequence, int repeats, double rate = kRate,
                                ExportTail end = ExportTail::Leave) {
    // no heap: o motor é grande demais para a pilha de 1 MB do Windows
    const auto owner = std::make_unique<zest::Engine>(static_cast<float>(rate));
    auto& engine = *owner;
    project.sendTo(engine);
    auto whole = std::make_unique<zest::Sequence>(sequence);
    whole->loopStart = whole->loopEnd = 0; // exporta a música inteira, não o trecho repetido
    engine.setSequence(std::move(whole));
    engine.play();
    const int body = juce::roundToInt(repeats * zest::secondsAt(project.tempo, sequence.tempo, sequence.length) * rate);
    const int tail = end == ExportTail::Cut ? 0 : juce::roundToInt(2 * rate); // deixa o reverb terminar
    juce::AudioBuffer<float> audio(2, body + tail);
    auto run = [&](int from, int to) {
        for (int at = from; at < to; at += 256)
            engine.process(audio.getWritePointer(0, at), audio.getWritePointer(1, at), juce::jmin(256, to - at));
    };
    run(0, body);
    auto silence = std::make_unique<zest::Sequence>();
    silence->length = sequence.length;
    silence->tempo = sequence.tempo;
    engine.setSequence(std::move(silence));
    run(body, body + tail);
    if (end == ExportTail::Wrap) { // o fim que sobra soa junto com o começo: bom para loops
        for (int c = 0; c < 2; ++c)
            for (int from = body; from < body + tail; from += body)
                audio.addFrom(c, 0, audio, c, from, juce::jmin(body, body + tail - from));
        audio.setSize(2, body, true);
    }
    return audio;
}

/** Reduz para 16 bits com dithering TPDF, que troca distorção por um ruído muito baixo e constante. */
void ditherTo16Bits(juce::AudioBuffer<float>& audio) {
    juce::Random random(1);
    for (int c = 0; c < audio.getNumChannels(); ++c) {
        float* data = audio.getWritePointer(c);
        for (int i = 0; i < audio.getNumSamples(); ++i) {
            const float noise = random.nextFloat() - random.nextFloat();
            data[i] = juce::jlimit(-32768.0f, 32767.0f, std::round(data[i] * 32768.0f + noise)) / 32768.0f;
        }
    }
}

juce::Result writeAudio(const juce::AudioBuffer<float>& audio, const juce::File& file, juce::AudioFormat& format,
                        int bits, int quality, double rate) {
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return fail("Não foi possível criar o arquivo.");
    auto settings = juce::AudioFormatWriterOptions{}
                        .withSampleRate(rate)
                        .withNumChannels(2)
                        .withBitsPerSample(bits)
                        .withQualityOptionIndex(quality);
    if (bits == 32 && format.getFileExtensions().contains(".wav"))
        settings = settings.withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = format.createWriterFor(stream, settings);
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
        return fail("Falha ao gravar o áudio.");
    return juce::Result::ok();
}

/** O FFmpeg que veio junto com o app, ao lado do executável; senão, o do sistema. */
static juce::String ffmpegProgram() {
   #if JUCE_WINDOWS
    const char* file = "ffmpeg.exe";
   #else
    const char* file = "ffmpeg";
   #endif
    const auto here = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    // no .deb o programa fica em /usr/bin e o FFmpeg dele em /usr/lib/zest-studio; esse vale antes do
    // FFmpeg do sistema, que também mora em /usr/bin
    const auto packaged = here.getSiblingFile("lib").getChildFile("zest-studio").getChildFile(file);
    if (packaged.existsAsFile()) return packaged.getFullPathName();
    const auto bundled = here.getChildFile(file);
    return bundled.existsAsFile() ? bundled.getFullPathName() : juce::String("ffmpeg");
}

juce::Result writeMp3(const juce::AudioBuffer<float>& audio, const juce::File& file, int kbps, double rate) {
    const juce::TemporaryFile wav(".wav");
    juce::WavAudioFormat format;
    if (auto result = writeAudio(audio, wav.getFile(), format, 24, 0, rate); result.failed()) return result;
    juce::ChildProcess ffmpeg;
    // argumentos separados: o nome do arquivo nunca passa por um shell
    const juce::StringArray command{ffmpegProgram(), "-y", "-loglevel", "error", "-i", wav.getFile().getFullPathName(),
                                    "-codec:a", "libmp3lame", "-b:a", juce::String(kbps) + "k", "-f", "mp3", file.getFullPathName()};
    if (!ffmpeg.start(command)) return fail("O FFmpeg, que vem junto com o Zest Studio, não foi encontrado. Instale o app de novo.");
    ffmpeg.readAllProcessOutput();
    if (!ffmpeg.waitForProcessToFinish(60000) || ffmpeg.getExitCode() != 0 || file.getSize() == 0)
        return fail("O FFmpeg não conseguiu gerar o MP3.");
    return juce::Result::ok();
}

juce::Result writeMidi(const Project& project, const zest::Sequence& sequence, const juce::File& file, int repeats) {
    constexpr int kTicksPerQuarter = 960, kTicksPerStep = kTicksPerQuarter / 4;
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(kTicksPerQuarter);
    juce::MidiMessageSequence tempo;
    tempo.addEvent(juce::MidiMessage::timeSignatureMetaEvent(sequence.meter.numerator, sequence.meter.denominator), 0);
    auto tempoAt = [&](float bpm, double step) {
        tempo.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / bpm)), step * kTicksPerStep);
    };
    for (int r = 0; r < repeats; ++r) {
        if (r == 0 || !sequence.tempo.empty()) tempoAt(project.tempo, r * sequence.length);
        for (const auto& c : sequence.tempo)
            if (c.step < sequence.length) tempoAt(c.bpm, r * sequence.length + c.step);
    }
    midi.addTrack(tempo);

    const auto notes = project.afterEffects(sequence);
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
        // bateria vai no canal 10, com as notas do padrão General MIDI
        const auto type = project.channels[static_cast<size_t>(c)].config.type;
        const int drum = type == zest::Instrument::Kick    ? 36
                         : type == zest::Instrument::Snare ? 38
                         : type == zest::Instrument::Clap  ? 39
                         : type == zest::Instrument::Hat   ? 42
                                                           : 0; // os melódicos mantêm a tecla tocada
        const int midiChannel = drum != 0 ? 10 : 1;
        juce::MidiMessageSequence track;
        track.addEvent(juce::MidiMessage::textMetaEvent(3, project.channels[static_cast<size_t>(c)].name), 0);
        for (int r = 0; r < repeats; ++r) {
            for (const auto& n : notes) {
                if (n.channel != c) continue;
                const int key = drum != 0 ? drum : n.key;
                const double start = (r * sequence.length + n.start) * kTicksPerStep;
                const auto velocity = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(n.velocity * 127)));
                track.addEvent(juce::MidiMessage::noteOn(midiChannel, key, velocity), start);
                track.addEvent(juce::MidiMessage::noteOff(midiChannel, key), start + n.length * kTicksPerStep);
            }
        }
        track.updateMatchedPairs();
        midi.addTrack(track);
    }
    juce::FileOutputStream stream(file);
    if (!stream.openedOk() || !midi.writeTo(stream)) return fail("Não foi possível gravar o MIDI.");
    return juce::Result::ok();
}
juce::Result exportSequence(const Project& project, const zest::Sequence& sequence, const juce::File& file,
                            ExportOptions options) {
    // a música inteira toca uma vez; o pattern, `repeats` vezes
    const int repeats = options.mode == Mode::Song ? 1 : options.repeats;
    const auto type = file.getFileExtension().toLowerCase();
    // grava num temporário e só troca no fim: uma falha não estraga um arquivo existente
    const juce::TemporaryFile temp(file);
    const auto target = temp.getFile();
    auto result = fail("Formato não suportado.");

    if (type == ".mid") {
        result = writeMidi(project, sequence, target, repeats);
    } else if (type == ".wav" || type == ".aiff" || type == ".flac" || type == ".ogg" || type == ".mp3") {
        const double rate = options.rate;
        auto audio = render(project, sequence, repeats, rate, options.tail);
        // AIFF e FLAC vão até 24 bits aqui; 32 bits em ponto flutuante é só no WAV
        const int bits = options.bits == 16 ? 16 : options.bits == 32 && type == ".wav" ? 32 : 24;
        if (bits == 16 && (type == ".wav" || type == ".aiff" || type == ".flac")) ditherTo16Bits(audio);
        if (type == ".wav") {
            juce::WavAudioFormat format;
            result = writeAudio(audio, target, format, bits, 0, rate);
        } else if (type == ".aiff") {
            juce::AiffAudioFormat format;
            result = writeAudio(audio, target, format, bits, 0, rate);
        } else if (type == ".flac") {
            juce::FlacAudioFormat format;
            result = writeAudio(audio, target, format, bits, 5, rate);
        } else if (type == ".ogg") {
            juce::OggVorbisAudioFormat format;
            result = writeAudio(audio, target, format, 32, juce::jlimit(0, 10, options.quality), rate);
        } else {
            result = writeMp3(audio, target, options.kbps, rate);
        }
    }
    if (result.wasOk() && !temp.overwriteTargetFileWithTemporary()) result = fail("Não foi possível salvar o arquivo.");
    return result;
}
} // namespace

juce::Result exportProject(const Project& project, const juce::File& file, ExportOptions options) {
    return exportSequence(project, project.sequence(options.mode), file, options);
}

juce::Result saveSound(const zest::SampleData& sound, const juce::File& file) {
    juce::AudioBuffer<float> audio(2, static_cast<int>(sound.left.size()));
    audio.copyFrom(0, 0, sound.left.data(), audio.getNumSamples());
    audio.copyFrom(1, 0, sound.right.data(), audio.getNumSamples());
    juce::WavAudioFormat format;
    return writeAudio(audio, file, format, 24, 0, sound.rate);
}

juce::Result exportSamples(const Project& project, const juce::File& folder, juce::Array<juce::File>* written) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    for (size_t c = 0; c < project.channels.size(); ++c) {
        const auto& channel = project.channels[c];
        if (channel.sample == nullptr) continue;
        const auto file = folder.getChildFile(juce::String(static_cast<int>(c) + 1) + " - "
                                              + juce::File::createLegalFileName(channel.name) + ".wav");
        if (saveSound(*channel.sample, file).failed()) return fail("Não foi possível gravar um dos áudios do projeto.");
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

std::shared_ptr<const zest::SampleData> renderPattern(const Project& project, int index) {
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) return nullptr;
    // sem o Master: ele vai agir de novo quando o áudio tocar na música
    auto copy = std::make_unique<Project>(project);
    copy->currentPattern = index;
    copy->inserts[0].slots.clear();
    copy->inserts[0].volume = 1;
    copy->inserts[0].pan = copy->inserts[0].low = copy->inserts[0].mid = copy->inserts[0].high = 0;
    copy->inserts[0].muted = false;
    const auto audio = render(*copy, copy->sequence(Mode::Pattern), 1);
    int end = audio.getNumSamples(); // o silêncio do fim não faz falta
    const int body = juce::jmin(end, juce::roundToInt(zest::secondsAt(copy->tempo, {}, copy->lengthOf(copy->pattern())) * kRate));
    while (end > body && std::abs(audio.getSample(0, end - 1)) < 0.0002f && std::abs(audio.getSample(1, end - 1)) < 0.0002f) --end;
    auto sound = std::make_shared<zest::SampleData>();
    sound->rate = static_cast<float>(kRate);
    sound->left.assign(audio.getReadPointer(0), audio.getReadPointer(0) + end);
    sound->right.assign(audio.getReadPointer(1), audio.getReadPointer(1) + end);
    return sound;
}

juce::Result exportTracks(const Project& project, const juce::File& folder, const juce::String& extension, ExportOptions options, bool byGroup,
                          juce::Array<juce::File>* written) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    options.mode = Mode::Song;
    const float length = project.songLength();
    for (int t = 0; t < kTracks; ++t) {
        const auto leader = [&](int track) { return byGroup ? project.groupOf(track) : track; };
        if (leader(t) != t || project.trackMuted(t)) continue;
        bool used = false;
        for (const auto& clip : project.clips) used = used || (leader(clip.track) == t && !clip.muted);
        if (!used) continue;
        auto copy = std::make_unique<Project>(project);
        copy->soloTrack = -1;
        auto& clips = copy->clips;
        clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return !c.isAutomation() && leader(c.track) != t; }), clips.end());
        auto sequence = copy->sequence(Mode::Song);
        sequence.length = length; // todas do mesmo tamanho, para encaixar em outro programa
        const auto file = folder.getChildFile(juce::String(t + 1).paddedLeft('0', 2) + " - " + juce::File::createLegalFileName(project.trackName(t)) + "." + extension);
        if (auto result = exportSequence(*copy, sequence, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

juce::Result exportPackage(const Project& project, const juce::File& zip, Mode mode) {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getNonexistentChildFile("zest-pacote", "");
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta temporária.");
    struct Cleanup { // a pasta é nossa: apaga mesmo se algo falhar
        juce::File what;
        ~Cleanup() { what.deleteRecursively(); }
    } cleanup{folder};
    const auto name = juce::File::createLegalFileName(zip.getFileNameWithoutExtension());
    juce::ZipFile::Builder builder;
    const auto put = [&](const juce::File& file, const juce::String& inside) { builder.addFile(file, 9, inside); };

    const auto saved = folder.getChildFile(name + ".zestproj");
    Project copy = project;
    if (auto r = copy.save(saved); r.failed()) return r;
    put(saved, saved.getFileName());
    for (const auto* extension : {".wav", ".mid"}) {
        const auto file = folder.getChildFile(name + extension);
        if (auto r = exportProject(project, file, {4, 24, mode}); r.failed()) return r;
        put(file, file.getFileName());
    }
    juce::Array<juce::File> sounds;
    if (auto r = exportSamples(project, folder.getChildFile("audios"), &sounds); r.failed()) return r;
    for (const auto& file : sounds) put(file, "audios/" + file.getFileName());
    // grava num temporário e só troca no fim: uma falha não estraga um arquivo existente
    const juce::TemporaryFile temp(zip);
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk() || !builder.writeToStream(out, nullptr)) return fail("Não foi possível escrever o zip.");
    }
    if (!temp.overwriteTargetFileWithTemporary()) return fail("Não foi possível salvar o arquivo.");
    return juce::Result::ok();
}

namespace {
/**
 * Renderiza só os canais de `wanted`. Se algum plugin no caminho deles reage a outro canal do mixer
 * (sidechain), esse outro toca também, só para comandar, sem aparecer no arquivo.
 */
juce::Result renderStem(const Project& project, const zest::Sequence& full, std::set<int> wanted, const juce::File& file,
                        ExportOptions options) {
    const auto insertOf = [&](int c) {
        return juce::jlimit(0, zest::kInserts - 1, project.channels[static_cast<size_t>(c)].config.insert);
    };
    std::set<int> path;
    std::vector<int> open;
    for (const int c : wanted) open.push_back(insertOf(c));
    while (!open.empty()) {
        const int i = open.back();
        open.pop_back();
        if (!path.insert(i).second || i == 0) continue;
        const auto& m = project.inserts[static_cast<size_t>(i)];
        open.push_back(m.output);
        for (const auto& send : m.sends) open.push_back(send.to);
    }
    path.insert(0);
    Project copy = project;
    const int count = static_cast<int>(project.channels.size());
    for (const int i : path)
        for (const auto& slot : project.inserts[static_cast<size_t>(i)].slots) {
            const int key = slot.sidechain;
            if (key <= 0 || key >= zest::kInserts || path.count(key) != 0) continue;
            copy.inserts[static_cast<size_t>(key)].silent = true;
            for (int c = 0; c < count; ++c) { // quem toca nele, direto ou passando por outros
                int at = insertOf(c);
                for (int hops = 0; hops < zest::kInserts && at != 0 && at != key; ++hops)
                    at = project.inserts[static_cast<size_t>(at)].output;
                if (at == key) wanted.insert(c);
            }
        }
    zest::Sequence only = full; // mesmo tamanho, compasso e mudanças de tempo
    only.notes.clear();
    for (const auto& n : full.notes)
        if (wanted.count(n.channel) != 0) only.notes.push_back(n);
    only.audio.clear();
    for (const auto& region : full.audio)
        if (wanted.count(region.channel) != 0) only.audio.push_back(region);
    return exportSequence(copy, only, file, options);
}

bool plays(const zest::Sequence& sequence, int channel) {
    for (const auto& n : sequence.notes)
        if (n.channel == channel) return true;
    for (const auto& region : sequence.audio)
        if (region.channel == channel) return true;
    return false;
}
} // namespace

juce::Result exportStems(const Project& project, const juce::File& folder, ExportOptions options,
                         juce::Array<juce::File>* written) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    const auto full = project.sequence(options.mode);
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
        const auto& channel = project.channels[static_cast<size_t>(c)];
        if (!plays(full, c) || channel.muted) continue;
        const auto file = folder.getChildFile(juce::String(c + 1) + " - " + juce::File::createLegalFileName(channel.name) + ".wav");
        if (auto result = renderStem(project, full, {c}, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

juce::Result exportBusStems(const Project& project, const juce::File& folder, ExportOptions options,
                            juce::Array<juce::File>* written) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    const auto full = project.sequence(options.mode);
    std::map<int, std::set<int>> groups; // último canal do mixer antes do Master -> canais do rack
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
        if (!plays(full, c) || project.channels[static_cast<size_t>(c)].muted) continue;
        int at = juce::jlimit(0, zest::kInserts - 1, project.channels[static_cast<size_t>(c)].config.insert);
        for (int hops = 0; hops < zest::kInserts && at != 0 && project.inserts[static_cast<size_t>(at)].output != 0; ++hops)
            at = project.inserts[static_cast<size_t>(at)].output;
        groups[at].insert(c);
    }
    for (const auto& [insert, channels] : groups) {
        const auto name = insert == 0 ? juce::String("Direto no Master")
                                      : juce::String(insert) + " - " + project.inserts[static_cast<size_t>(insert)].name;
        const auto file = folder.getChildFile(juce::File::createLegalFileName(name) + ".wav");
        if (auto result = renderStem(project, full, channels, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}
