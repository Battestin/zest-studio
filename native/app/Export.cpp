// Exportação: WAV, FLAC, OGG e AIFF pelo JUCE; MP3 pelo FFmpeg; MIDI pelo JUCE.
#include <map>
#include <set>
#include "MixerSync.hpp"
#include "Project.hpp"

const std::array<ExportFormat, 7> kExportFormats{{
    {"wav", "WAV (sem perdas, 24 bits)"},
    {"mp3", "MP3"},
    {"flac", "FLAC (sem perdas, comprimido)"},
    {"ogg", "OGG Vorbis"},
    {"aiff", "AIFF (sem perdas, 24 bits)"},
    {"m4a", "M4A (AAC)"},
    {"mid", "MIDI (só as notas)"},
}};

namespace {
constexpr double kRate = 48000; // dos áudios gerados para dentro do projeto

constexpr const char* kStopped = "Exportação cancelada.";
/** Quantas vezes a música vai tocar, para a barra de andamento. */
void expect(const ExportOptions& options, size_t passes) {
    if (options.work != nullptr) options.work->passes = juce::jmax(1, static_cast<int>(passes));
}
juce::Result fail(const char* message) { return juce::Result::fail(juce::String::fromUTF8(message)); }

/** Toca o projeto a partir de `start` num motor próprio, sem placa de som, e devolve o áudio. */
juce::AudioBuffer<float> render(const Project& project, const zest::Sequence& sequence, float start, int repeats, const ExportOptions& options = {}, int* leftIn = nullptr) {
    ExportWork alone;
    auto& work = options.work != nullptr ? *options.work : alone;
    const double rate = options.rate;
    const auto end = options.tail;
    // no heap: o motor é grande demais para a pilha de 1 MB do Windows
    auto owner = std::make_unique<zest::Engine>(static_cast<float>(rate));
    const juce::ScopeGuard closed{[&] { work.onMain([&] { owner.reset(); }); }};
    auto& engine = *owner;
    work.pass = 0;
    engine.setQuality(options.resampling);
    work.onMain([&] {
        const OfflinePlugins offline(options.pluginsAtBest);
        if (!options.allVoices) return project.sendTo(engine);
        const auto free = std::make_unique<Project>(project);
        for (auto& c : free->channels) c.config.polyphony = 0;
        free->sendTo(engine);
    });
    auto whole = std::make_unique<zest::Sequence>(sequence);
    whole->loopStart = whole->loopEnd = whole->restart = 0; // exporta a música inteira, em ordem: nem o trecho repetido nem os pulos dos marcadores
    whole->jumps.clear();
    engine.setSequence(std::move(whole));
    if (start > 0) engine.seek(start);
    engine.play();
    const double length = zest::secondsAt(project.tempo, sequence.tempo, sequence.length) - zest::secondsAt(project.tempo, sequence.tempo, start);
    const int body = juce::jmax(1, juce::roundToInt(repeats * length * rate));
    const int late = juce::jmax(0, engine.latencyOf(0)); // quanto os plugins atrasam o que sai do Master
    const int tail = (end == ExportTail::Cut ? 0 : juce::roundToInt(2 * rate)) + late; // deixa o reverb terminar
    juce::AudioBuffer<float> audio(2, body + tail);
    audio.clear();
    auto run = [&](int from, int to) {
        for (int at = from; at < to && !work.stop; at += 256) {
            engine.process(audio.getWritePointer(0, at), audio.getWritePointer(1, at), juce::jmin(256, to - at));
            work.pass = static_cast<double>(at) / (body + tail);
        }
    };
    run(0, body);
    auto silence = std::make_unique<zest::Sequence>();
    silence->length = sequence.length;
    silence->tempo = sequence.tempo;
    engine.setSequence(std::move(silence));
    run(body, body + tail);
    ++work.done;
    work.pass = 0;
    int size = body + tail;
    const bool trimmed = options.trimDelay || end == ExportTail::Wrap;
    if (leftIn != nullptr) *leftIn = trimmed ? 0 : late;
    if (late > 0 && trimmed) {
        size -= late;
        for (int c = 0; c < 2; ++c) std::copy(audio.getReadPointer(c) + late, audio.getReadPointer(c) + late + size, audio.getWritePointer(c));
    }
    if (end == ExportTail::Wrap) { // o fim que sobra soa junto com o começo: bom para loops
        for (int c = 0; c < 2; ++c)
            for (int from = body; from < size; from += body)
                audio.addFrom(c, 0, audio, c, from, juce::jmin(body, size - from));
        size = body;
    }
    audio.setSize(2, size, true);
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

using Notes = std::unordered_map<juce::String, juce::String>; // o que vai escrito no WAV, além do som

/** Os marcadores, o trecho que repete, o começo das notas e o tempo, como outros programas os leem de um WAV. */
Notes notesInside(const Project& project, const zest::Sequence& sequence, float start, int repeats, int late, int size, const ExportOptions& options) {
    Notes out;
    const auto put = [&out](const juce::String& key, const juce::String& value) { out[key] = value; };
    const bool song = options.mode == Mode::Song;
    const auto secondsTo = [&](double step) { return zest::secondsAt(project.tempo, sequence.tempo, step) - zest::secondsAt(project.tempo, sequence.tempo, start); };
    const double turn = secondsTo(sequence.length);
    const auto sampleAt = [&](double step, int r) { return juce::roundToInt((secondsTo(step) + r * turn) * options.rate) + late; };
    std::map<int, juce::String> cues; // a posição, em amostras, e o nome
    const auto& marks = song ? project.markers : project.pattern().markers;
    for (int r = 0; r < repeats; ++r) {
        if (options.noteMarkers) {
            for (const auto& n : sequence.notes) if (n.start >= start) cues.emplace(sampleAt(n.start, r), juce::String());
            for (const auto& a : sequence.audio) if (a.start >= start) cues.emplace(sampleAt(a.start, r), juce::String());
        }
        if (options.markers)
            for (const auto& m : marks)
                if (m.step >= start && m.step < sequence.length && m.kind != Marker::Signature && m.kind != Marker::Key) cues[sampleAt(m.step, r)] = m.name;
    }
    cues.erase(cues.lower_bound(size), cues.end());
    int at = 0, labels = 0;
    for (const auto& [sample, name] : cues) {
        const auto cue = "Cue" + juce::String(at), id = juce::String(at + 1);
        put(cue + "Identifier", id);
        put(cue + "Order", juce::String(sample));
        put(cue + "ChunkID", juce::String(0x61746164)); // "data"
        put(cue + "ChunkStart", "0");
        put(cue + "BlockStart", "0");
        put(cue + "Offset", juce::String(sample));
        if (name.isNotEmpty()) {
            put("CueLabel" + juce::String(labels) + "Identifier", id);
            put("CueLabel" + juce::String(labels++) + "Text", name);
        }
        ++at;
    }
    if (at > 0) put("NumCuePoints", juce::String(at));
    if (labels > 0) put("NumCueLabels", juce::String(labels));
    if (options.loops)
        for (const auto& m : marks) {
            if ((m.kind != Marker::Loop && m.kind != Marker::MarkerLoop) || m.step < start || m.step >= sequence.length) continue;
            double to = sequence.length;
            if (m.kind == Marker::MarkerLoop)
                for (const auto& next : marks)
                    if (next.step > m.step) to = juce::jmin(to, static_cast<double>(next.step));
            put("NumSampleLoops", "1");
            put("Loop0Identifier", "0");
            put("Loop0Type", "0");
            put("Loop0Start", juce::String(sampleAt(m.step, 0)));
            put("Loop0End", juce::String(juce::jmin(size, sampleAt(to, 0)) - 1));
            put("Loop0Fraction", "0");
            put("Loop0PlayCount", "0");
            break;
        }
    if (options.tempoInfo) {
        put(juce::WavAudioFormat::acidOneShot, "0");
        put(juce::WavAudioFormat::acidStretch, "1");
        put(juce::WavAudioFormat::acidBeats, juce::String(juce::roundToInt((sequence.length - start) * repeats / 4)));
        put(juce::WavAudioFormat::acidNumerator, juce::String(sequence.meter.numerator));
        put(juce::WavAudioFormat::acidDenominator, juce::String(sequence.meter.denominator));
        put(juce::WavAudioFormat::acidTempo, juce::String(zest::tempoAt(project.tempo, sequence.tempo, start)));
    }
    return out;
}

juce::Result writeAudio(const juce::AudioBuffer<float>& audio, const juce::File& file, juce::AudioFormat& format,
                        int bits, int quality, double rate, const Notes& inside = {}) {
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return fail("Não foi possível criar o arquivo.");
    auto settings = juce::AudioFormatWriterOptions{}
                        .withSampleRate(rate)
                        .withNumChannels(audio.getNumChannels())
                        .withBitsPerSample(bits)
                        .withMetadataValues(inside)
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

/** MP3 ou M4A (AAC), pelo FFmpeg. */
juce::Result writePacked(const juce::AudioBuffer<float>& audio, const juce::File& file, int kbps, double rate, bool m4a) {
    const juce::TemporaryFile wav(".wav");
    juce::WavAudioFormat format;
    if (auto result = writeAudio(audio, wav.getFile(), format, 24, 0, rate); result.failed()) return result;
    juce::ChildProcess ffmpeg;
    // argumentos separados: o nome do arquivo nunca passa por um shell
    const juce::StringArray command{ffmpegProgram(), "-y", "-loglevel", "error", "-i", wav.getFile().getFullPathName(),
                                    "-codec:a", m4a ? "aac" : "libmp3lame", "-b:a", juce::String(kbps) + "k", "-f", m4a ? "ipod" : "mp3", file.getFullPathName()};
    if (!ffmpeg.start(command)) return fail("O FFmpeg, que vem junto com o Zest Studio, não foi encontrado. Instale o app de novo.");
    ffmpeg.readAllProcessOutput();
    if (!ffmpeg.waitForProcessToFinish(60000) || ffmpeg.getExitCode() != 0 || file.getSize() == 0)
        return fail(m4a ? "O FFmpeg não conseguiu gerar o M4A." : "O FFmpeg não conseguiu gerar o MP3.");
    return juce::Result::ok();
}

juce::Result writeMidi(const Project& project, const zest::Sequence& sequence, float begin, const juce::File& file, int repeats) {
    constexpr int kTicksPerQuarter = 960, kTicksPerStep = kTicksPerQuarter / 4;
    const float length = sequence.length - begin;
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(kTicksPerQuarter);
    juce::MidiMessageSequence tempo;
    tempo.addEvent(juce::MidiMessage::timeSignatureMetaEvent(sequence.meter.numerator, sequence.meter.denominator), 0);
    auto tempoAt = [&](float bpm, double step) {
        tempo.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / bpm)), step * kTicksPerStep);
    };
    for (int r = 0; r < repeats; ++r) {
        if (r == 0 || !sequence.tempo.empty()) tempoAt(zest::tempoAt(project.tempo, sequence.tempo, begin), r * length);
        for (const auto& c : sequence.tempo)
            if (c.step > begin && c.step < sequence.length) tempoAt(c.bpm, r * length + c.step - begin);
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
                if (n.channel != c || n.start < begin - 0.001f) continue;
                const int key = drum != 0 ? drum : n.key;
                const double start = (r * length + juce::jmax(0.0f, n.start - begin)) * kTicksPerStep;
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
/** Escreve um dos formatos a partir do áudio já pronto. */
juce::Result writeSound(juce::AudioBuffer<float> audio, const juce::String& type, const juce::File& target, const ExportOptions& options, const Notes& inside) {
    const double rate = options.rate;
    // AIFF e FLAC vão até 24 bits aqui; 32 bits em ponto flutuante é só no WAV
    const int asked = type == ".flac" && options.flacBits > 0 ? options.flacBits : options.bits;
    const int bits = asked == 16 ? 16 : asked == 32 && type == ".wav" ? 32 : 24;
    if (type == ".wav" && options.sides != ExportSides::Stereo) {
        if (options.sides == ExportSides::Right) audio.copyFrom(0, 0, audio, 1, 0, audio.getNumSamples());
        if (options.sides == ExportSides::Merged) {
            audio.addFrom(0, 0, audio, 1, 0, audio.getNumSamples());
            audio.applyGain(0, 0, audio.getNumSamples(), 0.5f);
        }
        audio.setSize(1, audio.getNumSamples(), true);
    }
    if (bits == 16 && options.dither && (type == ".wav" || type == ".aiff" || type == ".flac")) ditherTo16Bits(audio);
    if (type == ".wav") {
        juce::WavAudioFormat format;
        return writeAudio(audio, target, format, bits, 0, rate, inside);
    }
    if (type == ".aiff") {
        juce::AiffAudioFormat format;
        return writeAudio(audio, target, format, bits, 0, rate);
    }
    if (type == ".flac") {
        juce::FlacAudioFormat format;
        return writeAudio(audio, target, format, bits, juce::jlimit(0, 8, options.flacEffort), rate);
    }
    if (type == ".ogg") {
        juce::OggVorbisAudioFormat format;
        return writeAudio(audio, target, format, 32, juce::jlimit(0, 10, options.quality), rate);
    }
    return writePacked(audio, target, options.kbps, rate, type == ".m4a");
}

juce::Result exportSequence(const Project& project, const zest::Sequence& sequence, const juce::Array<juce::File>& files,
                            ExportOptions options) {
    // a música inteira toca uma vez; o pattern, `repeats` vezes
    const int repeats = options.mode == Mode::Song ? 1 : options.repeats;
    const float start = options.from >= 0 ? options.from : options.mode == Mode::Song ? project.songStart() : 0;
    std::optional<juce::AudioBuffer<float>> audio;
    Notes inside;
    for (const auto& file : files) {
        const auto type = file.getFileExtension().toLowerCase();
        const bool midi = type == ".mid";
        if (!midi && !juce::StringArray{".wav", ".aiff", ".flac", ".ogg", ".mp3", ".m4a"}.contains(type)) return fail("Formato não suportado.");
        // grava num temporário e só troca no fim: uma falha não estraga um arquivo existente
        const juce::TemporaryFile temp(file);
        if (!midi && !audio) {
            int late = 0;
            audio = render(project, sequence, start, repeats, options, &late);
            inside = notesInside(project, sequence, start, repeats, late, audio->getNumSamples(), options);
        }
        if (options.work != nullptr && options.work->stop) return fail(kStopped);
        const auto result = midi ? writeMidi(project, sequence, start, temp.getFile(), repeats) : writeSound(*audio, type, temp.getFile(), options, inside);
        if (result.failed()) return result;
        if (!temp.overwriteTargetFileWithTemporary()) return fail("Não foi possível salvar o arquivo.");
    }
    return juce::Result::ok();
}
juce::Result exportSequence(const Project& project, const zest::Sequence& sequence, const juce::File& file, ExportOptions options) {
    return exportSequence(project, sequence, juce::Array<juce::File>{file}, options);
}
} // namespace

juce::Result exportProject(const Project& project, const juce::File& file, ExportOptions options) {
    return exportSequence(project, project.sequence(options.mode), file, options);
}

juce::Result exportFiles(const Project& project, const juce::Array<juce::File>& files, ExportOptions options) {
    return exportSequence(project, project.sequence(options.mode), files, options);
}

juce::Result saveSound(const zest::SampleData& sound, const juce::File& file, int bits) {
    juce::AudioBuffer<float> audio(2, static_cast<int>(sound.left.size()));
    audio.copyFrom(0, 0, sound.left.data(), audio.getNumSamples());
    audio.copyFrom(1, 0, sound.right.data(), audio.getNumSamples());
    juce::WavAudioFormat format;
    return writeAudio(audio, file, format, bits, 0, sound.rate);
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

namespace {
/** O som do projeto para dentro dele mesmo: sem o Master, que vai agir de novo quando o áudio tocar na música. */
std::shared_ptr<const zest::SampleData> renderInside(Project& copy, Mode mode, float start, float end) {
    copy.inserts[0] = Project::freshMixer().front();
    const auto sequence = copy.sequence(mode);
    const auto audio = render(copy, sequence, start, 1);
    int size = audio.getNumSamples(); // o silêncio do fim não faz falta
    const double length = zest::secondsAt(copy.tempo, sequence.tempo, end) - zest::secondsAt(copy.tempo, sequence.tempo, start);
    const int body = juce::jmin(size, juce::roundToInt(length * kRate));
    while (size > body && std::abs(audio.getSample(0, size - 1)) < 0.0002f && std::abs(audio.getSample(1, size - 1)) < 0.0002f) --size;
    auto sound = std::make_shared<zest::SampleData>();
    sound->rate = static_cast<float>(kRate);
    sound->left.assign(audio.getReadPointer(0), audio.getReadPointer(0) + size);
    sound->right.assign(audio.getReadPointer(1), audio.getReadPointer(1) + size);
    return sound;
}
} // namespace

std::shared_ptr<const zest::SampleData> renderPattern(const Project& project, int index) {
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) return nullptr;
    const auto copy = std::make_unique<Project>(project);
    copy->currentPattern = index;
    return renderInside(*copy, Mode::Pattern, 0, copy->lengthOf(copy->pattern()));
}

std::shared_ptr<const zest::SampleData> renderClips(const Project& project, const std::vector<size_t>& which, float start) {
    const auto copy = std::make_unique<Project>(project);
    copy->clips.clear();
    float end = 0;
    for (size_t i = 0; i < project.clips.size(); ++i) {
        const auto& c = project.clips[i];
        const bool chosen = !c.isAutomation() && std::find(which.begin(), which.end(), i) != which.end();
        if (chosen && !c.muted) end = juce::jmax(end, project.clipEnd(c));
        if (chosen || c.isAutomation()) copy->clips.push_back(c); // a automação mexe no som deles
    }
    if (end <= start) return nullptr;
    if (project.secondsAt(end, Mode::Song) - project.secondsAt(start, Mode::Song) > kMaxClipSeconds) return nullptr;
    copy->mutedTracks.fill(false);
    copy->soloClip = -1;
    copy->loopOn = false;
    copy->markers.erase(std::remove_if(copy->markers.begin(), copy->markers.end(), [](const Marker& m) { return m.kind != Marker::Signature; }), copy->markers.end());
    copy->clips.erase(std::remove_if(copy->clips.begin(), copy->clips.end(), [&](const Clip& c) { return c.start >= end; }), copy->clips.end());
    for (auto& c : copy->clips)
        if (c.isAutomation()) c.length = juce::jmin(c.length, end - c.start);
    return renderInside(*copy, Mode::Song, start, end);
}

juce::Result exportTracks(const Project& project, const juce::File& folder, const juce::String& extension, ExportOptions options, bool byGroup,
                          juce::Array<juce::File>* written, TrackSpan span) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    options.mode = Mode::Song;
    const bool cut = span == TrackSpan::Chosen && project.loopEnd > project.loopStart;
    const float length = cut ? project.loopEnd : project.songLength(); // todas acabam juntas, para encaixar em outro programa
    const auto leader = [&](int track) { return byGroup ? project.groupOf(track) : track; };
    std::map<int, float> starts; // cada pista com som e onde está o primeiro dela
    for (const auto& clip : project.clips) {
        if (clip.isAutomation() || clip.muted || project.trackMuted(clip.track) || clip.start >= length || (cut && project.clipEnd(clip) <= project.loopStart)) continue;
        const auto at = starts.emplace(leader(clip.track), clip.start).first;
        at->second = juce::jmin(at->second, clip.start);
    }
    expect(options, starts.size());
    for (const auto& found : starts) {
        const int t = found.first;
        const float first = found.second;
        options.from = cut ? project.loopStart : span == TrackSpan::Track ? first : -1.0f;
        auto copy = std::make_unique<Project>(project);
        copy->soloClip = -1;
        auto& clips = copy->clips;
        clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return !c.isAutomation() && leader(c.track) != t; }), clips.end());
        auto sequence = copy->sequence(Mode::Song);
        sequence.length = length;
        const auto file = folder.getChildFile(juce::String(t + 1).paddedLeft('0', 2) + " - " + juce::File::createLegalFileName(project.trackName(t)) + "." + extension);
        if (auto result = exportSequence(*copy, sequence, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

juce::Result exportPackage(const Project& project, const juce::File& zip, Mode mode, ExportWork* work) {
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
        ExportOptions options{4, 24, mode};
        options.work = work;
        if (auto r = exportProject(project, file, options); r.failed()) return r;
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
    std::set<int> path{0};
    std::vector<int> open;
    for (const int c : wanted) open.push_back(insertOf(c));
    while (!open.empty()) {
        const int i = open.back();
        open.pop_back();
        if (!path.insert(i).second) continue;
        for (const auto& route : project.insert(i).routes) open.push_back(route.to);
    }
    Project copy = project;
    const auto routing = project.routing();
    const int count = static_cast<int>(project.channels.size());
    for (const int i : path)
        for (const auto& slot : project.inserts[static_cast<size_t>(i)].slots) {
            const int key = slot.sidechain;
            if (key <= 0 || key >= zest::kInserts || path.count(key) != 0) continue;
            copy.insert(key).silent = true;
            const auto from = zest::feeders(routing, key); // quem toca nele, direto ou passando por outros
            for (int c = 0; c < count; ++c)
                if (from[static_cast<size_t>(insertOf(c))]) wanted.insert(c);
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
    std::vector<int> which;
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (plays(full, c) && !project.channels[static_cast<size_t>(c)].muted) which.push_back(c);
    expect(options, which.size());
    for (const int c : which) {
        const auto& channel = project.channels[static_cast<size_t>(c)];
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
        for (int hops = 0; hops < zest::kInserts && at != 0 && project.insert(at).routeTo(0) == nullptr && !project.insert(at).routes.empty(); ++hops)
            at = project.insert(at).routes.front().to;
        groups[at].insert(c);
    }
    expect(options, groups.size());
    for (const auto& [insert, channels] : groups) {
        const auto name = insert == 0 ? juce::String("Direto no Master")
                                      : juce::String(insert) + " - " + project.insertName(insert);
        const auto file = folder.getChildFile(juce::File::createLegalFileName(name) + ".wav");
        if (auto result = renderStem(project, full, channels, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

juce::Result exportInserts(const Project& project, const std::vector<int>& which, const juce::File& folder, ExportOptions options, juce::Array<juce::File>* written) {
    if (folder.createDirectory().failed()) return fail("Não foi possível criar a pasta.");
    const auto full = project.sequence(options.mode);
    const auto routing = project.routing();
    expect(options, which.size());
    for (const int wanted : which) {
        const bool current = wanted == zest::kCurrent; // o Atual: o canal escolhido, com os efeitos dele por cima
        const int i = current ? options.current : wanted;
        if (i < 0 || i >= zest::kInserts || (current && i == 0)) continue;
        auto copy = std::make_unique<Project>(project);
        auto sequence = full;
        if (i > 0) {
            const auto from = zest::feeders(routing, i); // quem toca nele, direto ou passando por outros
            for (int k = 1; k < zest::kInserts; ++k) {
                auto& routes = copy->insert(k).routes;
                if (k == i) routes = {zest::Route{}};
                else routes.erase(std::remove_if(routes.begin(), routes.end(), [&](const zest::Route& r) { return r.to != i && (r.to == 0 || !from[static_cast<size_t>(r.to)]); }), routes.end());
            }
            auto& master = copy->insert(0);
            const auto kept = master.name;
            master = current ? project.insert(zest::kCurrent) : MixerInsert{};
            master.name = kept;
            master.routes.clear();
            master.device = 0; // a saída do Master é o que vai para o arquivo
            const auto straight = [&](int channel) { return project.channels[static_cast<size_t>(channel)].config.insert == 0; };
            sequence.notes.erase(std::remove_if(sequence.notes.begin(), sequence.notes.end(), [&](const auto& n) { return straight(n.channel); }), sequence.notes.end());
            sequence.audio.erase(std::remove_if(sequence.audio.begin(), sequence.audio.end(), [&](const auto& r) { return straight(r.channel); }), sequence.audio.end());
            sequence.automation.erase(std::remove_if(sequence.automation.begin(), sequence.automation.end(), [](const auto& a) { return a.insert == 0 && a.slot >= 0; }), sequence.automation.end());
        }
        const auto file = folder.getChildFile(juce::File::createLegalFileName((current ? juce::String() : juce::String(i).paddedLeft('0', 2) + " - ") + project.insertName(wanted)) + ".wav");
        if (auto result = exportSequence(*copy, sequence, file, options); result.failed()) return result;
        if (written != nullptr) written->add(file);
    }
    return juce::Result::ok();
}

std::vector<int> insertsInUse(const Project& project, Mode mode) {
    const auto full = project.sequence(mode);
    const auto routing = project.routing();
    std::vector<int> out;
    for (int i = 1; i < zest::kInserts; ++i) {
        if (project.insert(i).muted) continue;
        const auto from = zest::feeders(routing, i);
        for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
            const auto& channel = project.channels[static_cast<size_t>(c)];
            const int home = juce::jlimit(0, zest::kInserts - 1, channel.config.insert);
            if (channel.muted || home == 0 || (home != i && !from[static_cast<size_t>(home)]) || !plays(full, c)) continue;
            out.push_back(i);
            break;
        }
    }
    return out;
}
