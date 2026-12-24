#include "Project.hpp"
#include "ChannelParams.hpp"
#include <mutex>
#include "MixerSync.hpp"
#include "Lfo.hpp"
#include "SampleEdit.hpp"

namespace {
const char* const kDemoNames[] = {"Bumbo", "Palma", "Chimbal", "Caixa", "Baixo"};

// mesma ordem de zest::Instrument e zest::Wave; os mesmos nomes da versão web
const char* const kTypeKeys[zest::kInstruments] = {"kick", "snare", "hat", "clap", "synth", "bass808", "fm", "pluck", "sampler",
                                            "tom", "rim", "cowbell", "cymbal", "organ", "grand"};
const char* const kWaveKeys[5] = {"sawtooth", "square", "sine", "triangle", "table"};

/** Aceita o nome ("fm") ou o número usado até a versão 4. */
template <size_t N>
int readKey(const juce::var& v, const char* const (&keys)[N], int fallback) {
    if (v.isString()) {
        for (size_t i = 0; i < N; ++i)
            if (v.toString() == keys[i]) return static_cast<int>(i);
        return fallback;
    }
    return v.isVoid() ? fallback : juce::jlimit(0, static_cast<int>(N) - 1, static_cast<int>(v));
}

/** O áudio vai dentro do projeto, comprimido sem perdas (FLAC 24 bits) e em base64. */
juce::String encodeSampleNow(const zest::SampleData& sample) {
    juce::MemoryBlock block;
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream>(block, false);
        juce::FlacAudioFormat flac;
        auto writer = flac.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate(sample.rate)
                                                       .withNumChannels(2)
                                                       .withBitsPerSample(24));
        if (writer == nullptr) return {};
        const float* const channels[2] = {sample.left.data(), sample.right.data()};
        writer->writeFromFloatArrays(channels, 2, static_cast<int>(sample.left.size()));
    }
    return juce::Base64::toBase64(block.getData(), block.getSize());
}

/** Um sample nunca muda depois de carregado, então só precisa ser comprimido uma vez. */
juce::String encodeSample(const std::shared_ptr<const zest::SampleData>& sample) {
    static std::mutex mutex; // o salvamento automático grava em outra thread
    const std::lock_guard<std::mutex> lock(mutex);
    static std::vector<std::pair<std::weak_ptr<const zest::SampleData>, juce::String>> cache;
    cache.erase(std::remove_if(cache.begin(), cache.end(), [](const auto& e) { return e.first.expired(); }), cache.end());
    for (const auto& entry : cache)
        if (entry.first.lock() == sample) return entry.second;
    const auto text = encodeSampleNow(*sample);
    if (text.isNotEmpty()) cache.emplace_back(sample, text);
    return text;
}

constexpr juce::int64 kMaxProjectBytes = 1024 * 1024 * 1024;

std::shared_ptr<const zest::SampleData> readSample(std::unique_ptr<juce::AudioFormatReader> reader,
                                                   double maxSeconds = kMaxClipSeconds) {
    if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0
        || static_cast<double>(reader->lengthInSamples) > reader->sampleRate * maxSeconds)
        return nullptr;
    const int length = static_cast<int>(reader->lengthInSamples);
    juce::AudioBuffer<float> audio(2, length);
    if (!reader->read(&audio, 0, length, 0, true, true)) return nullptr;
    auto data = std::make_shared<zest::SampleData>();
    data->rate = static_cast<float>(reader->sampleRate);
    data->left.assign(audio.getReadPointer(0), audio.getReadPointer(0) + length);
    const int second = reader->numChannels > 1 ? 1 : 0; // arquivo mono toca dos dois lados
    data->right.assign(audio.getReadPointer(second), audio.getReadPointer(second) + length);
    return data;
}

std::shared_ptr<const zest::SampleData> decodeSample(const juce::String& text) {
    juce::MemoryOutputStream bytes;
    if (!juce::Base64::convertFromBase64(bytes, text)) return nullptr;
    juce::FlacAudioFormat flac;
    return readSample(std::unique_ptr<juce::AudioFormatReader>(
        flac.createReaderFor(new juce::MemoryInputStream(bytes.getData(), bytes.getDataSize(), true), true)));
}

float number(const juce::var& v, float low, float high) {
    return juce::jlimit(low, high, static_cast<float>(v));
}
float property(const juce::var& object, const char* name, float fallback, float low, float high) {
    return number(object.getProperty(name, fallback), low, high);
}
/** [início, duração, canal, tecla, velocity, silenciada?] */
bool readNotes(const juce::var& data, int channelCount, std::vector<zest::Note>& out) {
    if (!data.isArray() || data.size() > 8192) return false;
    for (int i = 0; i < data.size(); ++i) {
        const auto n = data[i];
        if (!n.isArray() || n.size() < 5) return false;
        zest::Note note{number(n[0], 0, kMaxSteps - 0.25f), number(n[1], 0.05f, kMaxSteps),
                        juce::jlimit(0, channelCount - 1, static_cast<int>(n[2])),
                        juce::jlimit(0, 127, static_cast<int>(n[3])), number(n[4], 0, 1),
                        n.size() > 5 && static_cast<bool>(n[5])};
        if (n.size() >= 9) {
            note.pan = number(n[6], -1, 1);
            note.chance = number(n[7], 0, 1);
            note.ratchet = juce::jlimit(1, 8, static_cast<int>(n[8]));
        }
        if (n.size() >= 12) {
            note.fine = number(n[9], -1, 1);
            note.group = juce::jlimit(0, 1 << 24, static_cast<int>(n[10]));
            note.colour = juce::jlimit(0, 15, static_cast<int>(n[11]));
        }
        if (n.size() >= 16) {
            note.release = number(n[12], 0, 1);
            note.modX = number(n[13], -1, 1);
            note.modY = number(n[14], -1, 1);
            note.slide = (static_cast<int>(n[15]) & 1) != 0;
            note.porta = (static_cast<int>(n[15]) & 2) != 0;
            note.step = (static_cast<int>(n[15]) & 4) != 0;
        }
        out.push_back(note);
    }
    return true;
}
/** Plugins gravados pelo nome ("reverb") e parâmetros por chave, para o formato aguentar mudanças. */
void readSlots(const juce::var& data, std::vector<PluginSlot>& out) {
    if (!data.isArray()) return;
    for (int i = 0; i < data.size() && static_cast<int>(out.size()) < zest::kSlots; ++i) {
        const auto key = data[i].getProperty("type", {}).toString();
        if (key == "external") {
            auto slot = makeSlot(zest::EffectType::External);
            slot.on = static_cast<bool>(data[i].getProperty("on", true));
            slot.mix = property(data[i], "mix", 1, 0, 1);
            slot.plugin = data[i].getProperty("plugin", {}).toString();
            slot.pluginName = data[i].getProperty("name", "Plugin").toString().substring(0, 128);
            slot.pluginState = data[i].getProperty("state", {}).toString();
            out.push_back(slot);
            continue;
        }
        for (int t = 0; t < zest::kEffectTypes; ++t) {
            const auto type = static_cast<zest::EffectType>(t);
            const auto& info = zest::effectInfo(type);
            if (key != info.key) continue; // tipo desconhecido é ignorado
            auto slot = makeSlot(type);
            if (const auto sound = data[i].getProperty("impulse", {}).toString(); sound.isNotEmpty()) {
                slot.impulse = decodeSample(sound);
                slot.impulseName = data[i].getProperty("impulseName", {}).toString().substring(0, 128);
            }
            slot.on = static_cast<bool>(data[i].getProperty("on", true));
            slot.sidechain = static_cast<int>(data[i].getProperty("sidechain", -1));
            slot.mix = property(data[i], "mix", 1, 0, 1);
            const auto params = data[i].getProperty("params", {});
            for (int p = 0; p < info.count; ++p)
                slot.params[static_cast<size_t>(p)] =
                    property(params, info.params[p].key, info.params[p].def, info.params[p].min, info.params[p].max);
            out.push_back(slot);
        }
    }
}
/** "data:audio/wav;base64,...." vira áudio. Nunca busca endereços externos. */
std::shared_ptr<const zest::SampleData> readDataUrl(const juce::String& url) {
    if (!url.startsWith("data:")) return nullptr;
    const auto marker = url.indexOf(";base64,");
    if (marker < 0) return nullptr;
    juce::MemoryOutputStream bytes;
    if (!juce::Base64::convertFromBase64(bytes, url.substring(marker + 8))) return nullptr;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return readSample(std::unique_ptr<juce::AudioFormatReader>(
        formats.createReaderFor(std::make_unique<juce::MemoryInputStream>(bytes.getMemoryBlock(), true))));
}

/** Os parâmetros de instrumento, presos às faixas aceitas. A versão web chama a ressonância de "res". */
void readInstrument(const juce::var& c, zest::Channel& k, const char* resonanceName) {
    k.wave = static_cast<zest::Wave>(readKey(c.getProperty("wave", {}), kWaveKeys, 0));
    k.detune = property(c, "detune", 8, 0, 50);
    k.ratio = property(c, "ratio", 2, 0.25f, 12);
    k.amount = property(c, "amount", 3, 0, 12);
    k.damping = property(c, "damping", 0.5f, 0, 1);
    k.drive = property(c, "drive", 0.3f, 0, 1);
    k.length = property(c, "length", 0.9f, 0.1f, 3);
    k.attack = property(c, "attack", 0.005f, 0.001f, 2);
    k.decay = property(c, "decay", 0.2f, 0.01f, 2);
    k.sustain = property(c, "sustain", 0.6f, 0, 1);
    k.release = property(c, "release", 0.15f, 0.005f, 3);
    k.cutoff = property(c, "cutoff", 5000, 40, 18000);
    k.resonance = property(c, resonanceName, 1, 0.1f, 20);
    k.sampleMode = static_cast<zest::SampleMode>(juce::roundToInt(property(c, "sampleMode", 0, 0, 4)));
    k.grainSize = property(c, "grainSize", 0.08f, 0.01f, 0.5f);
    k.grainPosition = property(c, "grainPosition", 0.2f, 0, 1);
    k.grainScan = property(c, "grainScan", 0.5f, 0, 2);
    k.unison = property(c, "unison", 1, 1, 7);
    k.noise = property(c, "noise", 0, 0, 1);
    k.shape = property(c, "shape", 0.5f, 0, 1);
    k.filterType = juce::roundToInt(property(c, "filterType", 0, 0, 2));
    k.filterEnvelope = property(c, "filterEnvelope", 0, -1, 1);
    k.lfoRate = property(c, "lfoRate", 4, 0.05f, 30);
    k.lfoDepth = property(c, "lfoDepth", 0, 0, 1);
    k.lfoTarget = juce::roundToInt(property(c, "lfoTarget", 0, 0, 4));
    k.h2 = property(c, "h2", 0.6f, 0, 1);
    k.h3 = property(c, "h3", 0.4f, 0, 1);
    k.h4 = property(c, "h4", 0.3f, 0, 1);
    k.h6 = property(c, "h6", 0.2f, 0, 1);
    k.sampleCutoff = property(c, "sampleCutoff", zest::kNoFilter, 40, zest::kNoFilter);
    k.loopStart = property(c, "loopStart", 0, 0, 1);
    k.loopEnd = property(c, "loopEnd", 1, 0, 1);
    k.zones = 0;
    if (const auto* list = c.getProperty("zones", {}).getArray())
        for (const auto& zone : *list)
            if (zone.isArray() && zone.size() >= 2 && k.zones < zest::kMaxZones) {
                k.zoneStart[k.zones] = number(zone[0], 0, 1);
                k.zoneRoot[k.zones++] = juce::jlimit(0, 127, static_cast<int>(zone[1]));
            }
    k.slices = 0;
    if (const auto* list = c.getProperty("slices", {}).getArray())
        for (const auto& v : *list)
            if (k.slices < zest::kMaxSlices) k.slice[k.slices++] = juce::jlimit(0.0f, 1.0f, static_cast<float>(v));
}

juce::uint32 readColour(const juce::String& text, juce::uint32 fallback) {
    if (!text.startsWithChar('#') || text.length() != 7) return fallback;
    return 0xff000000u | static_cast<juce::uint32>(text.substring(1).getHexValue32());
}

/**
 * Projeto da versão web: {project:{version:1,...}, samples:[{id,name,dataUrl}]}. Lá os canais e
 * patterns são ligados por id; aqui, pela posição.
 */
bool readWebProject(const juce::var& file, Project& next, juce::StringArray& lost) {
    const auto data = file.getProperty("project", {});
    const auto channelData = data.getProperty("channels", {}), patternData = data.getProperty("patterns", {}),
               mixerData = data.getProperty("mixer", {}), clipData = data.getProperty("clips", {}),
               mutedData = data.getProperty("mutedTracks", {}), samples = file.getProperty("samples", {});
    if (static_cast<int>(data.getProperty("version", 0)) != 1 || !channelData.isArray() || !patternData.isArray()
        || patternData.size() < 1 || patternData.size() > 999 || !mixerData.isArray())
        return false;

    next.tempo = property(data, "bpm", 128, 10, 522);
    next.swing = property(data, "swing", 0, 0, 1);
    next.pitch = juce::roundToInt(property(data, "masterPitch", 0, -12, 12));

    next.channels.clear();
    juce::StringArray channelIds;
    int missingSamples = 0;
    for (int i = 0; i < channelData.size() && i < zest::kMaxChannels; ++i) {
        const auto c = channelData[i];
        auto channel = makeChannel(static_cast<zest::Instrument>(readKey(c.getProperty("type", {}), kTypeKeys, 4)));
        channel.name = c.getProperty("name", "Canal").toString().substring(0, 64);
        channel.colour = readColour(c.getProperty("color", {}).toString(), channel.colour);
        channel.muted = static_cast<bool>(c.getProperty("mute", false));
        channel.config.volume = property(c, "vol", 0.8f, 0, 1);
        channel.config.pan = property(c, "pan", 0, -1, 1);
        channel.config.insert = juce::jlimit(0, zest::kInserts - 1, static_cast<int>(c.getProperty("insert", 0)));
        readInstrument(c.getProperty("params", {}), channel.config, "res");
        if (const auto id = c.getProperty("sampleId", {}).toString(); id.isNotEmpty()) {
            for (int s = 0; samples.isArray() && s < samples.size(); ++s) {
                if (samples[s].getProperty("id", {}).toString() != id) continue;
                channel.sample = readDataUrl(samples[s].getProperty("dataUrl", {}).toString());
                channel.sampleName = samples[s].getProperty("name", {}).toString().substring(0, 128);
                break;
            }
            if (channel.sample == nullptr) ++missingSamples;
        }
        channelIds.add(c.getProperty("id", {}).toString());
        next.channels.push_back(channel);
    }
    if (channelData.size() > zest::kMaxChannels) lost.add(juce::String(channelData.size() - zest::kMaxChannels) + " canais");
    if (missingSamples > 0)
        lost.add(juce::String(missingSamples) + juce::String::fromUTF8(" sample(s) ilegíveis ou com mais de 60 s"));
    if (next.channels.empty()) next.channels.push_back(makeChannel(zest::Instrument::Synth));

    next.patterns.clear();
    juce::StringArray patternIds;
    for (int i = 0; i < patternData.size(); ++i) {
        Pattern pattern;
        pattern.name = patternData[i].getProperty("name", "Pattern").toString().substring(0, 64);
        const auto byChannel = patternData[i].getProperty("notes", {});
        for (int c = 0; c < channelIds.size(); ++c) {
            if (channelIds[c].isEmpty()) continue;
            const auto list = byChannel.getProperty(juce::Identifier(channelIds[c]), {});
            for (int n = 0; list.isArray() && n < list.size() && pattern.notes.size() < 8192; ++n)
                pattern.notes.push_back({property(list[n], "start", 0, 0, kMaxSteps - 0.25f),
                                         property(list[n], "len", 1, 0.05f, kMaxSteps), c,
                                         juce::roundToInt(property(list[n], "key", 60, 0, 127)),
                                         property(list[n], "vel", 0.8f, 0, 1),
                                         static_cast<bool>(list[n].getProperty("mute", false))});
        }
        patternIds.add(patternData[i].getProperty("id", {}).toString());
        next.patterns.push_back(pattern);
    }

    next.clips.clear();
    for (int i = 0; clipData.isArray() && i < clipData.size() && next.clips.size() < 4096; ++i) {
        const auto c = clipData[i];
        const int pattern = patternIds.indexOf(c.getProperty("pattern", {}).toString());
        const int track = static_cast<int>(c.getProperty("track", 0));
        if (pattern < 0 || track < 0 || track >= kTracks) continue;
        const float start = property(c, "start", 0, 0, kMaxSongSteps - 1);
        next.clips.push_back({pattern, track, start, property(c, "len", 16, 1, kMaxSongSteps - start)});
    }
    for (int i = 0; mutedData.isArray() && i < mutedData.size(); ++i) {
        const int track = static_cast<int>(mutedData[i]);
        if (track >= 0 && track < kTracks) next.mutedTracks[static_cast<size_t>(track)] = true;
    }

    int unknownPlugins = 0;
    for (int i = 0; i < zest::kInserts; ++i) {
        auto& insert = next.inserts[static_cast<size_t>(i)];
        insert = {};
        insert.name = next.defaultInsertName(i);
        if (i >= mixerData.size()) continue;
        const auto m = mixerData[i];
        const auto name = m.getProperty("name", {}).toString().substring(0, 64);
        if (name.isNotEmpty() && name != "Insert " + juce::String(i)) insert.name = name;
        // na web o ganho do insert é vol × 1,25
        insert.volume = property(m, "vol", 0.8f, 0, 1) * 1.25f;
        insert.pan = property(m, "pan", 0, -1, 1);
        insert.muted = static_cast<bool>(m.getProperty("mute", false));
        const auto eq = m.getProperty("fx", {});
        insert.low = property(eq, "low", 0, -kMaxEqDb, kMaxEqDb);
        insert.mid = property(eq, "mid", 0, -kMaxEqDb, kMaxEqDb);
        insert.high = property(eq, "high", 0, -kMaxEqDb, kMaxEqDb);
        const auto slots = m.getProperty("slots", {});
        readSlots(slots, insert.slots);
        if (slots.isArray()) unknownPlugins += slots.size() - static_cast<int>(insert.slots.size());
    }
    if (unknownPlugins > 0) lost.add(juce::String(unknownPlugins) + " plugin(s)");
    next.currentPattern = next.currentChannel = 0;
    return true;
}
} // namespace

PluginSlot makeSlot(zest::EffectType type) {
    static int lastId = 0; // só a thread da interface cria plugins
    PluginSlot slot;
    slot.id = ++lastId;
    slot.type = type;
    const auto& info = zest::effectInfo(type);
    for (int p = 0; p < info.count; ++p) slot.params[static_cast<size_t>(p)] = info.params[p].def;
    return slot;
}

juce::String Project::defaultInsertName(int insert) const {
    if (insert == 0) return "Master";
    for (const auto& c : channels)
        if (c.config.insert == insert) return c.name;
    return "Insert " + juce::String(insert);
}

int defaultKey(const zest::Channel& channel) {
    using zest::Instrument;
    if (channel.type == Instrument::Bass808) return 36;
    const bool melodic = channel.type == Instrument::Synth || channel.type == Instrument::FM || channel.type == Instrument::Pluck
                         || channel.type == Instrument::Organ || channel.type == Instrument::Grand;
    return melodic ? 48 : 60;
}

juce::String instrumentName(zest::Instrument type) {
    const char* const names[zest::kInstruments] = {"Bumbo", "Caixa", "Chimbal", "Palma", "Zest Synth", "Zest 808",
                                                  "Zest FM", "Zest Pluck", "Sampler",
                                                  "Tom", "Aro", "Cowbell", "Prato", "Zest Organ", "Zest Grand"};
    return type == zest::Instrument::External ? juce::String("VST3") : juce::String(names[static_cast<int>(type)]);
}

ChannelData makeChannel(zest::Instrument type) {
    static int lastId = 0; // só a thread da interface cria canais
    ChannelData channel;
    channel.name = instrumentName(type);
    channel.config.type = type;
    channel.config.volume = kChannelVolume;
    channel.colour = 0;
    channel.id = ++lastId;
    return channel;
}

juce::Result loadSample(const juce::File& file, std::shared_ptr<const zest::SampleData>& out, double maxSeconds) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        return juce::Result::fail(juce::String::fromUTF8("Não foi possível ler \"") + file.getFileName()
                                  + juce::String::fromUTF8("\" como áudio."));
    if (static_cast<double>(reader->lengthInSamples) > reader->sampleRate * maxSeconds)
        return juce::Result::fail(juce::String::fromUTF8(maxSeconds > kMaxSampleSeconds ? "O áudio passa de 10 minutos."
                                                                                       : "O sample passa de 60 segundos. Para usar o áudio inteiro, solte-o na Playlist."));
    out = readSample(std::move(reader), maxSeconds);
    if (out == nullptr) return juce::Result::fail(juce::String::fromUTF8("O arquivo de áudio está vazio ou corrompido."));
    return juce::Result::ok();
}

juce::Result loadMultisample(const juce::Array<juce::File>& files, ChannelData& channel) {
    const auto no = [](const char* why) { return juce::Result::fail(juce::String::fromUTF8(why)); };
    if (files.size() < 2) return no("Escolha pelo menos dois arquivos.");
    if (files.size() > zest::kMaxZones) return no("São no máximo 32 arquivos.");
    std::vector<sample::Part> parts;
    double seconds = 0;
    int next = 60;
    for (const auto& file : files) {
        std::shared_ptr<const zest::SampleData> data;
        if (auto r = loadSample(file, data); r.failed()) return r;
        seconds += secondsOf(*data);
        if (seconds > kMaxClipSeconds) return no("Juntos, os arquivos passam de 10 minutos.");
        int root = sample::noteInName(file.getFileNameWithoutExtension().toStdString());
        if (root < 0) root = next++;
        parts.push_back({*data, root});
    }
    const auto joined = sample::combine(std::move(parts));
    channel.config.zones = static_cast<int>(joined.root.size());
    for (size_t i = 0; i < joined.root.size(); ++i) {
        channel.config.zoneStart[i] = joined.start[i];
        channel.config.zoneRoot[i] = joined.root[i];
    }
    if (channel.config.sampleMode == zest::SampleMode::Slices) channel.config.sampleMode = zest::SampleMode::Whole;
    channel.sample = std::make_shared<const zest::SampleData>(joined.data);
    channel.sampleName = juce::String(files.size()) + " arquivos";
    return juce::Result::ok();
}

float patternLength(const Pattern& pattern, int barSteps) {
    if (pattern.steps > 0) return juce::jmin(kMaxSteps, static_cast<float>(pattern.steps)); // tamanho escolhido
    float end = 0;
    for (const auto& n : pattern.notes) end = juce::jmax(end, n.start + n.length);
    const float bar = static_cast<float>(barSteps);
    const float bars = juce::jmax(1.0f, std::ceil(end / bar - 0.001f));
    return juce::jmin(kMaxSteps, bars * bar);
}

Project::Project() {
    const auto configs = zest::demoChannels();
    for (size_t i = 0; i < configs.size(); ++i) {
        auto channel = makeChannel(configs[i].type);
        channel.name = kDemoNames[i];
        channel.config = configs[i];
        channels.push_back(channel);
    }
    patterns.push_back({"Pattern 1", zest::demoSequence().notes});
    for (int bar = 0; bar < 4; ++bar) clips.push_back({0, 0, static_cast<float>(bar * kStepsPerBar), kStepsPerBar});
    for (int i = 0; i < zest::kInserts; ++i) inserts[static_cast<size_t>(i)].name = defaultInsertName(i);
    auto reverb = makeSlot(zest::EffectType::Reverb);
    reverb.params[0] = zest::kDemoReverbSize;
    reverb.params[1] = zest::kDemoReverbMix;
    inserts[zest::kDemoReverbInsert].slots.push_back(reverb);
}

zest::Routing Project::routing() const {
    zest::Routing r;
    for (int i = 1; i < zest::kInserts; ++i) {
        const int to = inserts[static_cast<size_t>(i)].output;
        if (to != 0 && !zest::wouldLoop(r, i, to)) r.output[static_cast<size_t>(i)] = to;
    }
    for (int i = 1; i < zest::kInserts; ++i) {
        const auto& sends = inserts[static_cast<size_t>(i)].sends;
        for (size_t k = 0; k < sends.size() && k < zest::kSends; ++k)
            if (!zest::wouldLoop(r, i, sends[k].to)) r.sends[static_cast<size_t>(i)][k] = {sends[k].to, sends[k].pre};
    }
    for (int i = 0; i < zest::kInserts; ++i) {
        const auto& slots = inserts[static_cast<size_t>(i)].slots;
        for (size_t k = 0; k < slots.size() && k < zest::kSlots; ++k) {
            const int source = slots[k].sidechain;
            if (source >= 0 && !zest::wouldLoop(r, source, i)) r.sidechain[static_cast<size_t>(i)][k] = source;
        }
    }
    for (size_t i = 1; i < zest::kInserts; ++i) r.silent[i] = inserts[i].silent;
    return r;
}

int Project::repairRouting() {
    const auto valid = routing();
    int removed = 0;
    for (int i = 0; i < zest::kInserts; ++i) {
        auto& insert = inserts[static_cast<size_t>(i)];
        if (insert.output != valid.output[static_cast<size_t>(i)]) {
            insert.output = 0;
            ++removed;
        }
        std::vector<MixerSend> kept;
        for (size_t k = 0; k < insert.sends.size(); ++k) {
            if (i > 0 && k < zest::kSends && valid.sends[static_cast<size_t>(i)][k].to >= 0) kept.push_back(insert.sends[k]);
            else ++removed;
        }
        insert.sends = kept;
        for (size_t k = 0; k < insert.slots.size() && k < zest::kSlots; ++k)
            if (insert.slots[k].sidechain != valid.sidechain[static_cast<size_t>(i)][k]) {
                insert.slots[k].sidechain = -1;
                ++removed;
            }
    }
    return removed;
}

zest::Channel Project::effectiveChannel(int index) const {
    const auto& data = channels[static_cast<size_t>(index)];
    auto channel = data.config;
    if (data.muted) channel.volume = 0;
    return channel;
}

float Project::songLength() const {
    float end = 0;
    for (const auto& c : clips) end = juce::jmax(end, c.start + clipLength(c));
    const float bar = static_cast<float>(barSteps());
    return juce::jmax(1.0f, std::ceil(end / bar - 0.001f)) * bar;
}

Project Project::blank() {
    Project p;
    p.patterns.resize(1);
    p.patterns[0].notes.clear();
    p.clips.clear();
    for (auto& insert : p.inserts) {
        insert.slots.clear();
        insert.sends.clear();
        insert.output = 0;
    }
    p.currentPattern = p.currentChannel = 0;
    p.meter = {};
    p.tempoChanges.clear();
    p.meterChanges.clear();
    p.loopOn = false;
    return p;
}

bool Project::onlySteps(const Pattern& p, int channel) const {
    for (const auto& n : p.notes)
        if (n.channel == channel && !isStep(n)) return false;
    return true;
}

int Project::loopPoint(const Pattern& p, int channel) const {
    for (const auto& [which, point] : p.loops)
        if (which == channel) return point;
    return p.loop == Pattern::LoopAll || onlySteps(p, channel) ? Pattern::NextBar : Pattern::DontLoop;
}

float Project::loopOf(const Pattern& p, int channel) const {
    if (p.loop == Pattern::NoLoop || (p.loop == Pattern::LoopSteps && !onlySteps(p, channel))) return 0;
    const int point = loopPoint(p, channel);
    if (point >= 0) return static_cast<float>(point);
    float end = 0; // depois da última nota, no próximo passo, tempo ou compasso
    for (const auto& n : p.notes)
        if (n.channel == channel) end = juce::jmax(end, n.start + n.length);
    const auto meter = meterOf(p);
    const auto unit = static_cast<float>(point == Pattern::NextStep ? 1 : point == Pattern::NextBeat ? meter.beatSteps() : meter.barSteps());
    return end <= 0 ? 0 : std::ceil(end / unit - 0.001f) * unit;
}

std::vector<zest::Note> Project::playedNotes(const Pattern& p) const {
    std::vector<zest::Note> out;
    const float length = lengthOf(p);
    std::vector<float> loops(channels.size(), 0.0f);
    if (p.loop != Pattern::NoLoop)
        for (size_t c = 0; c < loops.size(); ++c) loops[c] = loopOf(p, static_cast<int>(c));
    for (const auto& n : p.notes) {
        if (n.muted) continue;
        const float loop = n.channel >= 0 && n.channel < static_cast<int>(loops.size()) ? loops[static_cast<size_t>(n.channel)] : 0;
        if (loop <= 0) {
            out.push_back(n);
            continue;
        }
        if (n.start >= loop) continue; // depois do fim da volta
        for (float at = n.start; at < length && out.size() < 65536; at += loop) {
            out.push_back(n);
            out.back().start = at;
        }
    }
    return out;
}

/** As notas de uma camada tocam em cada canal dela. */
static void layers(const Project& project, std::vector<zest::Note>& notes) {
    const size_t count = project.channels.size();
    std::vector<std::vector<int>> children(count);
    bool any = false;
    for (size_t c = 0; c < count; ++c)
        if (!project.channels[c].muted)
            for (size_t k = 0; k < count; ++k)
                if (k != c && project.channels[k].layer.empty() // sem camada dentro de camada
                    && std::find(project.channels[c].layer.begin(), project.channels[c].layer.end(), project.channels[k].id) != project.channels[c].layer.end()) {
                    children[c].push_back(static_cast<int>(k));
                    any = true;
                }
    if (!any) return;
    const size_t written = notes.size();
    for (size_t i = 0; i < written; ++i)
        for (const int child : children[static_cast<size_t>(notes[i].channel)]) {
            auto copy = notes[i];
            copy.channel = child;
            notes.push_back(copy);
        }
}

/** Aplica o acorde e o arpejador de cada canal. */
static void noteEffects(const Project& project, std::vector<zest::Note>& notes, float length) {
    constexpr size_t kLimit = 65536;
    layers(project, notes);
    // ratchet: a nota vira várias curtas, uma atrás da outra
    const size_t before = notes.size();
    for (size_t i = 0; i < before; ++i) {
        const int times = notes[i].ratchet;
        if (times < 2) continue;
        const float each = notes[i].length / static_cast<float>(times);
        notes[i].length = each;
        notes[i].ratchet = 1;
        for (int k = 1; k < times && notes.size() < kLimit; ++k) {
            auto extra = notes[i];
            extra.start += each * static_cast<float>(k);
            if (extra.start < length) notes.push_back(extra);
        }
    }
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
        const auto& channel = project.channels[static_cast<size_t>(c)];
        const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, channel.chord)];
        if (chord.notes == 0 && channel.arp <= 0 && channel.echo <= 0 && channel.random <= 0 && channel.scaleLock < 0) continue;
        std::vector<zest::Note> mine, others;
        for (const auto& n : notes) (n.channel == c ? mine : others).push_back(n);
        const size_t written = mine.size();
        for (size_t i = 0; i < written; ++i)
            for (int k = 0; k < chord.notes && mine.size() < kLimit; ++k) {
                auto extra = mine[i];
                extra.key = juce::jmin(127, extra.key + chord.intervals[k]);
                mine.push_back(extra);
            }
        if (channel.arp > 0) { // as notas que começam juntas viram uma escada
            std::stable_sort(mine.begin(), mine.end(), [](const zest::Note& a, const zest::Note& b) {
                return a.start < b.start || (!(b.start < a.start) && a.key < b.key);
            });
            std::vector<zest::Note> run;
            for (size_t first = 0; first < mine.size();) {
                size_t last = first + 1;
                float end = mine[first].start + mine[first].length;
                while (last < mine.size() && mine[last].start - mine[first].start < 0.001f) {
                    end = juce::jmax(end, mine[last].start + mine[last].length);
                    ++last;
                }
                size_t turn = 0;
                for (float at = mine[first].start; at < juce::jmin(end, length) - 0.001f && run.size() < kLimit; at += channel.arp) {
                    auto n = mine[first + turn++ % (last - first)];
                    n.start = at;
                    n.length = juce::jmin(channel.arp, end - at);
                    run.push_back(n);
                }
                first = last;
            }
            mine = std::move(run);
        }
        const size_t sounding = mine.size();
        for (size_t i = 0; i < sounding; ++i)
            for (int k = 1; k <= channel.echo && mine.size() < kLimit; ++k) { // cada repetição mais fraca
                auto repeat = mine[i];
                repeat.start += channel.echoStep * static_cast<float>(k);
                repeat.velocity *= std::pow(0.65f, static_cast<float>(k));
                if (repeat.start < length) mine.push_back(repeat);
            }
        for (auto& n : mine) {
            if (channel.random > 0) { // sorteio fixo por posição e tecla: exportar dá o mesmo resultado que tocar
                auto seed = static_cast<juce::uint32>(juce::roundToInt(n.start * 100)) * 2654435761u
                            + static_cast<juce::uint32>(n.key) * 40503u;
                seed ^= seed >> 13;
                seed *= 1274126177u;
                const float roll = static_cast<float>(seed >> 8 & 0xffff) / 65535.0f;
                n.velocity = juce::jlimit(0.05f, 1.0f, n.velocity * (1 + channel.random * (roll - 0.5f) * 1.6f));
            }
            if (channel.scaleLock >= 0) { // desce até a nota mais próxima da escala
                static const int major[7] = {0, 2, 4, 5, 7, 9, 11}, minor[7] = {0, 2, 3, 5, 7, 8, 10};
                const int root = channel.scaleLock % 12;
                const int* scale = channel.scaleLock >= 12 ? minor : major;
                for (int tries = 0; tries < 12 && std::find(scale, scale + 7, (n.key - root + 120) % 12) == scale + 7; ++tries)
                    n.key = juce::jmax(0, n.key - 1);
            }
        }
        others.insert(others.end(), mine.begin(), mine.end());
        notes = std::move(others);
    }
}

namespace {
// a ordem é gravada nos arquivos: novos só no fim
float zest::Channel::*const kChannelParams[] = {
    &zest::Channel::attack, &zest::Channel::decay, &zest::Channel::sustain, &zest::Channel::release,
    &zest::Channel::cutoff, &zest::Channel::resonance, &zest::Channel::detune, &zest::Channel::unison,
    &zest::Channel::noise, &zest::Channel::filterEnvelope, &zest::Channel::lfoRate, &zest::Channel::lfoDepth,
    &zest::Channel::shape, &zest::Channel::ratio, &zest::Channel::amount, &zest::Channel::damping,
    &zest::Channel::drive, &zest::Channel::length, &zest::Channel::h2, &zest::Channel::h3,
    &zest::Channel::h4, &zest::Channel::h6, &zest::Channel::sampleCutoff, &zest::Channel::grainSize,
    &zest::Channel::grainPosition, &zest::Channel::grainScan};
}

float zest::Channel::*channelParamField(int index) {
    return index >= 0 && index < static_cast<int>(std::size(kChannelParams)) ? kChannelParams[index] : nullptr;
}

const AutomationLane* Project::laneWithId(int id) const {
    for (const auto& lane : automation)
        if (lane.id == id && id > 0) return &lane;
    return nullptr;
}

bool Project::addAutomationBlock(size_t index) {
    if (index >= automation.size() || clips.size() >= 4096) return false;
    auto& lane = automation[index];
    if (lane.points.empty() || lane.modulator != zest::Modulator::None) return false;
    float start = 0, length = 0;
    if (lane.id == 0) {
        int highest = 0;
        for (const auto& l : automation) highest = juce::jmax(highest, l.id);
        lane.id = highest + 1;
        start = barStart(lane.points.front().step);
        for (auto& p : lane.points) p.step -= start; // agora contam a partir do bloco
        const float bar = static_cast<float>(barSteps());
        length = juce::jmax(1.0f, std::ceil(lane.points.back().step / bar - 0.001f)) * bar;
    } else { // mais uma cópia, depois da última
        for (const auto& c : clips)
            if (c.automation == lane.id && c.start + c.length >= start + length) {
                start = c.start + c.length;
                length = c.length;
            }
        if (length <= 0) length = static_cast<float>(barSteps());
    }
    // a primeira pista sem nada nesse trecho
    int track = 0;
    for (; track < kTracks - 1; ++track) {
        bool busy = false;
        for (const auto& c : clips)
            busy = busy || (c.track == track && c.start < start + length && c.start + clipLength(c) > start);
        if (!busy) break;
    }
    Clip clip{0, track, start, length};
    clip.automation = lane.id;
    clips.push_back(clip);
    return true;
}

bool Project::aim(const AutomationLane& lane, zest::Automation& a) const {
    a = {};
    a.insert = lane.insert;
    a.param = lane.param;
    a.modulator = lane.modulator;
    a.period = lane.period;
    a.low = lane.low;
    a.high = lane.high;
    a.source = lane.source;
    if (lane.slot == kInstrumentSlot) {
        if (lane.insert < 0 || lane.insert >= static_cast<int>(channels.size())) return false;
        const auto& channel = channels[static_cast<size_t>(lane.insert)];
        a.slot = -2;
        if (lane.param == 0) {
            if (channel.muted) return false;
            a.rest = channel.config.volume;
        } else if (lane.param == 1) {
            a.rest = channel.config.pan;
        } else {
            a.field = channelParamField(lane.param - 2);
            if (a.field == nullptr) return false;
            a.rest = channel.config.*(a.field);
        }
        return true;
    }
    if (lane.insert < 0 || lane.insert >= zest::kInserts) return false;
    const auto& insert = inserts[static_cast<size_t>(lane.insert)];
    a.slot = -1;
    if (lane.slot == 0) {
        if (lane.param == 0 && insert.muted) return false; // mudo continua mudo
        a.rest = lane.param == 0 ? insert.volume : insert.pan;
        return true;
    }
    for (size_t i = 0; i < insert.slots.size(); ++i)
        if (insert.slots[i].id == lane.slot) {
            a.slot = static_cast<int>(i);
            a.rest = insert.slots[i].params[static_cast<size_t>(lane.param)];
            return true;
        }
    return false; // o plugin foi removido
}

int channelParamIndex(float zest::Channel::*field) {
    for (int i = 0; i < static_cast<int>(std::size(kChannelParams)); ++i)
        if (kChannelParams[i] == field) return i;
    return -1;
}

void Project::linkController(MidiLink link) {
    // um botão físico mexe numa coisa só; uma macro, em várias
    const bool macro = link.controller >= kFirstMacro;
    midiLinks.erase(std::remove_if(midiLinks.begin(), midiLinks.end(),
                                   [&](const MidiLink& l) { return (!macro && l.controller == link.controller) || l.sameKnob(link); }),
                    midiLinks.end());
    midiLinks.push_back(link);
}

bool Project::applyController(int controller, float value) {
    value = juce::jlimit(0.0f, 1.0f, value);
    bool changed = false;
    if (controller >= kFirstMacro && controller < kFirstMacro + kMacros)
        macros[static_cast<size_t>(controller - kFirstMacro)] = value;
    for (const auto& l : midiLinks)
        if (l.controller == controller) changed = applyLink(l, value) || changed;
    return changed;
}

bool Project::applyLink(const MidiLink& l, float value) {
        // o valor dentro da faixa escolhida; sem faixa, a faixa inteira do controle
        const auto in = [&](float low, float high) {
            if (!juce::exactlyEqual(l.low, l.high)) {
                low = l.low;
                high = l.high;
            }
            if (l.logarithmic && low > 0 && high > 0) return low * std::pow(high / low, value);
            return low + (high - low) * value;
        };
        const bool isChannel = l.channel >= 0 && l.channel < static_cast<int>(channels.size());
        const bool isInsert = l.channel >= 0 && l.channel < static_cast<int>(inserts.size());
        switch (l.target) {
            case MidiLink::MasterVolume: inserts[0].volume = juce::jlimit(0.0f, kMaxVolume, in(0, kMaxVolume)); return true;
            case MidiLink::Tempo: tempo = juce::jlimit(10.0f, 522.0f, std::round(in(60, 200))); return true;
            case MidiLink::MasterPitch: pitch = juce::jlimit(-12, 12, juce::roundToInt(in(-12, 12))); return true;
            case MidiLink::MasterSwing: swing = juce::jlimit(0.0f, 1.0f, in(0, 1)); return true;
            case MidiLink::ChannelVolume:
                if (!isChannel) return false;
                channels[static_cast<size_t>(l.channel)].config.volume = juce::jlimit(0.0f, 1.0f, in(0, 1));
                return true;
            case MidiLink::ChannelPan:
                if (!isChannel) return false;
                channels[static_cast<size_t>(l.channel)].config.pan = juce::jlimit(-1.0f, 1.0f, in(-1, 1));
                return true;
            case MidiLink::ChannelParam:
                if (!isChannel || l.extra < 0 || l.extra >= static_cast<int>(std::size(kChannelParams))
                    || juce::exactlyEqual(l.low, l.high))
                    return false;
                channels[static_cast<size_t>(l.channel)].config.*(kChannelParams[l.extra]) = in(0, 1);
                return true;
            case MidiLink::InsertVolume:
                if (!isInsert) return false;
                inserts[static_cast<size_t>(l.channel)].volume = juce::jlimit(0.0f, kMaxVolume, in(0, kMaxVolume));
                return true;
            case MidiLink::InsertPan:
                if (!isInsert) return false;
                inserts[static_cast<size_t>(l.channel)].pan = juce::jlimit(-1.0f, 1.0f, in(-1, 1));
                return true;
            case MidiLink::InsertEq: {
                if (!isInsert || l.extra < 0 || l.extra > 2) return false;
                auto& m = inserts[static_cast<size_t>(l.channel)];
                (l.extra == 0 ? m.low : l.extra == 1 ? m.mid : m.high) = juce::jlimit(-kMaxEqDb, kMaxEqDb, in(-kMaxEqDb, kMaxEqDb));
                return true;
            }
            case MidiLink::SendLevel: {
                if (!isInsert) return false;
                auto& sends = inserts[static_cast<size_t>(l.channel)].sends;
                if (l.extra < 0 || l.extra >= static_cast<int>(sends.size())) return false;
                sends[static_cast<size_t>(l.extra)].level = juce::jlimit(0.0f, kMaxVolume, in(0, 1));
                return true;
            }
            case MidiLink::Macro:
                if (l.channel < 0 || l.channel >= kMacros || l.controller >= kFirstMacro) return false;
                applyController(kFirstMacro + l.channel, value);
                return true;
            case MidiLink::EffectParam: {
                if (juce::exactlyEqual(l.low, l.high) || l.extra < 0 || l.extra >= zest::kMaxParams) return false;
                for (auto& m : inserts)
                    for (auto& slot : m.slots)
                        if (slot.id == l.channel) {
                            slot.params[static_cast<size_t>(l.extra)] = in(0, 1);
                            return true;
                        }
                return false; // o plugin foi removido
            }
            default: return false;
        }
    return false;
}

std::optional<float> Project::valueOf(const MidiLink& l) const {
    const bool isChannel = l.channel >= 0 && l.channel < static_cast<int>(channels.size());
    const bool isInsert = l.channel >= 0 && l.channel < static_cast<int>(inserts.size());
    switch (l.target) {
        case MidiLink::MasterVolume: return inserts[0].volume;
        case MidiLink::Tempo: return tempo;
        case MidiLink::MasterPitch: return static_cast<float>(pitch);
        case MidiLink::MasterSwing: return swing;
        case MidiLink::ChannelVolume:
        case MidiLink::ChannelPan:
        case MidiLink::ChannelParam: {
            if (!isChannel) return {};
            const auto& c = channels[static_cast<size_t>(l.channel)].config;
            if (l.target == MidiLink::ChannelVolume) return c.volume;
            if (l.target == MidiLink::ChannelPan) return c.pan;
            const auto field = channelParamField(l.extra);
            if (field == nullptr) return {};
            return c.*field;
        }
        case MidiLink::InsertVolume:
        case MidiLink::InsertPan:
        case MidiLink::InsertEq:
        case MidiLink::SendLevel: {
            if (!isInsert) return {};
            const auto& m = inserts[static_cast<size_t>(l.channel)];
            if (l.target == MidiLink::InsertVolume) return m.volume;
            if (l.target == MidiLink::InsertPan) return m.pan;
            if (l.target == MidiLink::InsertEq) return l.extra == 0 ? m.low : l.extra == 1 ? m.mid : m.high;
            if (l.extra < 0 || l.extra >= static_cast<int>(m.sends.size())) return {};
            return m.sends[static_cast<size_t>(l.extra)].level;
        }
        case MidiLink::Macro:
            if (l.channel < 0 || l.channel >= kMacros) return {};
            return macros[static_cast<size_t>(l.channel)];
        case MidiLink::EffectParam:
            if (l.extra < 0 || l.extra >= zest::kMaxParams) return {};
            for (const auto& m : inserts)
                for (const auto& slot : m.slots)
                    if (slot.id == l.channel) return slot.params[static_cast<size_t>(l.extra)];
            return {};
        default: return {};
    }
}

bool Project::laneFor(const MidiLink& l, AutomationLane& lane) const {
    if (!valueOf(l)) return false;
    lane = {};
    switch (l.target) {
        case MidiLink::MasterVolume: return true;
        case MidiLink::InsertVolume: lane.insert = l.channel; return true;
        case MidiLink::InsertPan: lane.insert = l.channel; lane.param = 1; return true;
        case MidiLink::ChannelVolume: lane.insert = l.channel; lane.slot = kInstrumentSlot; return true;
        case MidiLink::ChannelPan: lane.insert = l.channel; lane.slot = kInstrumentSlot; lane.param = 1; return true;
        case MidiLink::ChannelParam: lane.insert = l.channel; lane.slot = kInstrumentSlot; lane.param = l.extra + 2; return true;
        case MidiLink::EffectParam:
            for (int i = 0; i < zest::kInserts; ++i)
                for (const auto& slot : inserts[static_cast<size_t>(i)].slots)
                    if (slot.id == l.channel) {
                        lane.insert = i;
                        lane.slot = slot.id;
                        lane.param = l.extra;
                        return true;
                    }
            return false;
        default: return false;
    }
}

int Project::findLane(const AutomationLane& like) const {
    for (size_t i = 0; i < automation.size(); ++i)
        if (automation[i].insert == like.insert && automation[i].slot == like.slot && automation[i].param == like.param) return static_cast<int>(i);
    return -1;
}

/** Os pontos de uma linha em blocos, já nos lugares da música. Entre um bloco e outro o valor fica parado. */
static std::vector<zest::AutomationPoint> blockPoints(const Project& project, const AutomationLane& lane) {
    std::vector<const Clip*> blocks;
    bool any = false;
    for (const auto& c : project.clips) {
        if (c.automation != lane.id) continue;
        any = true;
        if (!c.muted && !project.trackMuted(c.track)) blocks.push_back(&c);
    }
    if (!any || lane.points.empty()) return lane.points; // sem blocos, a linha vale desde o começo
    std::sort(blocks.begin(), blocks.end(), [](const Clip* a, const Clip* b) { return a->start < b->start; });
    std::vector<zest::AutomationPoint> out;
    for (const auto* c : blocks) {
        if (!out.empty() && out.back().step < c->start - 0.001f) out.push_back({c->start - 0.001f, out.back().value});
        while (!out.empty() && out.back().step >= c->start) out.pop_back(); // blocos sobrepostos: vale o de depois
        out.push_back({c->start, lane.points.front().value});
        const zest::AutomationPoint* before = nullptr;
        for (const auto& p : lane.points) {
            if (p.step > c->length) { // o bloco acaba no meio de uma subida
                if (before != nullptr) {
                    const float part = (c->length - before->step) / (p.step - before->step);
                    out.push_back({c->start + c->length,
                                   before->value + (p.value - before->value) * zest::bendCurve(part, before->curve)});
                }
                break;
            }
            out.push_back({c->start + p.step, p.value, p.curve});
            before = &p;
        }
    }
    return out;
}

static zest::Sequence finish(const Project& project, zest::Sequence s) {
    noteEffects(project, s.notes, s.length);
    std::stable_sort(s.notes.begin(), s.notes.end(), [](const zest::Note& a, const zest::Note& b) { return a.start < b.start; });
    for (auto& n : s.notes) {
        if (project.swing > 0 && static_cast<int>(n.start) % 2 == 1) {
            const auto& channel = project.channels[static_cast<size_t>(n.channel)];
            const float late = project.swing * channel.swingMix * 0.5f;
            // o motor ignora notas que começam no fim do loop ou depois
            n.start = juce::jmin(n.start + late, s.length - 0.05f);
            if (channel.swingCut) n.length = juce::jmax(0.1f, n.length - late);
        }
        n.key = project.soundingKey(n.key);
    }
    for (const auto& lane : project.automation) {
        zest::Automation a;
        if (lane.modulator != zest::Modulator::None && project.aim(lane, a)) s.automation.push_back(std::move(a));
    }
    return s;
}

/**
 * Dois áudios do mesmo canal ou pista que se sobrepõem se emendam sozinhos: o primeiro sai
 * enquanto o segundo entra. Os blocos não mudam; só o que toca.
 */
static void crossfade(const Project& project, std::vector<zest::AudioRegion>& regions, const std::vector<int>& tracks) {
    for (size_t a = 0; a < regions.size(); ++a)
        for (size_t b = 0; b < regions.size(); ++b) {
            if (a == b || tracks[a] != tracks[b]) continue;
            auto &first = regions[a], &second = regions[b];
            const double startA = project.secondsAt(first.start, Mode::Song), startB = project.secondsAt(second.start, Mode::Song);
            const double overlap = startA + first.duration - startB;
            // só quando o segundo começa no meio do primeiro e termina depois dele
            if (!(startB > startA) || overlap <= 0.001 || startB + second.duration <= startA + first.duration) continue;
            first.fadeOut = juce::jmax(first.fadeOut, overlap);
            second.fadeIn = juce::jmax(second.fadeIn, overlap);
            first.curve = second.curve = zest::FadeCurve::Power;
        }
}

zest::Sequence Project::sequence(Mode mode) const {
    zest::Sequence s;
    s.meter = meter;
    if (mode == Mode::Pattern) {
        s.length = lengthOf(pattern());
        s.notes = playedNotes(pattern());
        return finish(*this, std::move(s));
    }
    s.length = songLength();
    s.tempo = tempoChanges;
    s.meters = meterChanges;
    if (loopOn) {
        s.loopStart = loopStart;
        s.loopEnd = loopEnd;
    }
    for (const auto& lane : automation) {
        zest::Automation a;
        if (lane.modulator != zest::Modulator::None || !aim(lane, a)) continue; // os moduladores entram em finish()
        a.points = lane.id > 0 ? blockPoints(*this, lane) : lane.points;
        if (!a.points.empty()) s.automation.push_back(std::move(a));
    }
    std::vector<int> tracks; // a pista de cada trecho de áudio, para as emendas
    for (const auto& clip : clips) {
        if (clip.muted || trackMuted(clip.track)) continue;
        if (clip.isAudio()) {
            if (clip.channel < static_cast<int>(channels.size()))
                if (const auto& sample = channels[static_cast<size_t>(clip.channel)].sample)
                    s.audio.push_back({clip.channel, clip.start, clip.offset, clipSeconds(clip), sample, clip.fadeIn, clip.fadeOut,
                                       clip.gain, clip.curve, clipSpeed(clip), clip.warp}),
                    tracks.push_back(clip.track);
            continue;
        }
        if (clip.isAutomation()) continue;
        const auto& source = patterns[static_cast<size_t>(clip.pattern)];
        const float loop = lengthOf(source);
        const auto played = playedNotes(source);
        for (float offset = 0; offset < clip.length; offset += loop)
            for (auto n : played) {
                if (offset + n.start >= clip.length) continue;
                n.start += clip.start + offset;
                s.notes.push_back(n);
            }
    }
    crossfade(*this, s.audio, tracks);
    return finish(*this, std::move(s));
}

zest::Sequence Project::layered(const std::vector<int>& which) const {
    zest::Sequence s;
    s.meter = meter;
    s.length = static_cast<float>(barSteps());
    const auto exists = [&](int i) { return i >= 0 && i < static_cast<int>(patterns.size()); };
    for (const int i : which)
        if (exists(i)) s.length = juce::jmax(s.length, lengthOf(patterns[static_cast<size_t>(i)]));
    for (const int i : which) {
        if (!exists(i)) continue;
        const auto& source = patterns[static_cast<size_t>(i)];
        const float loop = lengthOf(source);
        const auto played = playedNotes(source);
        for (float offset = 0; offset < s.length; offset += loop)
            for (auto n : played) {
                if (offset + n.start >= s.length) continue;
                n.start += offset;
                s.notes.push_back(n);
            }
        if (source.padAudio < 0 || source.padAudio >= static_cast<int>(channels.size())) continue;
        if (const auto& sample = channels[static_cast<size_t>(source.padAudio)].sample) {
            const double turn = loop * 60.0 / (tempo * 4.0); // segundos de uma volta
            const double own = secondsOf(*sample);
            // um loop com duração parecida é esticado para fechar junto; outro toca no tempo dele
            const double speed = own / turn > 0.5 && own / turn < 2 ? own / turn : 1.0;
            for (float offset = 0; offset < s.length; offset += loop) {
                zest::AudioRegion region{source.padAudio, offset, 0, juce::jmin(turn, own / speed), sample};
                region.speed = speed;
                s.audio.push_back(region);
            }
        }
    }
    return finish(*this, std::move(s));
}

void Project::sendMusic(zest::Engine& engine, Mode mode) const {
    ChannelSync().sync(*this, engine);
    engine.setTempo(tempo);
    engine.setSequence(std::make_unique<zest::Sequence>(sequence(mode)));
}

void Project::sendTo(zest::Engine& engine, Mode mode) const {
    sendMusic(engine, mode);
    MixerSync().sync(*this, engine);
}

juce::Result Project::save(const juce::File& file) const {
    juce::Array<juce::var> channelList, patternList, insertList;
    for (const auto& c : channels) {
        auto* o = new juce::DynamicObject();
        o->setProperty("name", c.name);
        if (c.config.type == zest::Instrument::External) {
            o->setProperty("type", "vst3");
            o->setProperty("plugin", c.plugin);
            o->setProperty("pluginName", c.pluginName);
            o->setProperty("pluginState", c.pluginState);
        } else {
            o->setProperty("type", kTypeKeys[static_cast<int>(c.config.type)]);
        }
        if (c.colour != 0) o->setProperty("colour", "#" + juce::String::toHexString(static_cast<int>(c.colour & 0xffffff)).paddedLeft('0', 6));
        o->setProperty("detune", c.config.detune);
        o->setProperty("ratio", c.config.ratio);
        o->setProperty("amount", c.config.amount);
        o->setProperty("damping", c.config.damping);
        o->setProperty("drive", c.config.drive);
        o->setProperty("length", c.config.length);
        if (c.sample) {
            auto* sample = new juce::DynamicObject();
            sample->setProperty("name", c.sampleName);
            const auto encoded = encodeSample(c.sample);
            // melhor não salvar do que gravar um projeto que depois não abre
            if (encoded.isEmpty())
                return juce::Result::fail(juce::String::fromUTF8("Não foi possível guardar o sample do canal \"") + c.name
                                          + juce::String::fromUTF8("\". O projeto não foi salvo."));
            sample->setProperty("flac", encoded);
            o->setProperty("sample", juce::var(sample));
        }
        o->setProperty("muted", c.muted);
        if (c.group.isNotEmpty()) o->setProperty("group", c.group);
        if (c.zipped) o->setProperty("zipped", true);
        if (c.lockMute) o->setProperty("lockMute", true);
        if (c.clip) o->setProperty("clip", true);
        if (c.config.cut) o->setProperty("cut", true);
        if (std::abs(c.config.tune) > 0) o->setProperty("tune", c.config.tune);
        if (c.swingMix < 1) o->setProperty("swingMix", c.swingMix);
        if (c.swingCut) o->setProperty("swingCut", true);
        if (c.receive.isNotEmpty()) o->setProperty("receive", c.receive);
        if (!c.layer.empty()) { // no arquivo, pela posição de cada canal
            juce::Array<juce::var> children;
            for (size_t k = 0; k < channels.size(); ++k)
                if (std::find(c.layer.begin(), c.layer.end(), channels[k].id) != c.layer.end()) children.add(static_cast<int>(k));
            o->setProperty("layer", children);
        }
        if (c.chord != 0) o->setProperty("chord", c.chord);
        if (c.scaleLock >= 0) o->setProperty("scaleLock", c.scaleLock);
        if (c.echo > 0) {
            o->setProperty("echo", c.echo);
            o->setProperty("echoStep", c.echoStep);
        }
        if (c.random > 0) o->setProperty("random", c.random);
        if (c.arp > 0) o->setProperty("arp", c.arp);
        o->setProperty("volume", c.config.volume);
        o->setProperty("pan", c.config.pan);
        o->setProperty("insert", c.config.insert);
        o->setProperty("wave", kWaveKeys[static_cast<int>(c.config.wave)]);
        o->setProperty("attack", c.config.attack);
        o->setProperty("decay", c.config.decay);
        o->setProperty("sustain", c.config.sustain);
        o->setProperty("release", c.config.release);
        o->setProperty("cutoff", c.config.cutoff);
        o->setProperty("resonance", c.config.resonance);
        // os controles que o instrumento tem e o arquivo de versões antigas não tinha
        o->setProperty("detune", c.config.detune);
        o->setProperty("ratio", c.config.ratio);
        o->setProperty("amount", c.config.amount);
        o->setProperty("damping", c.config.damping);
        o->setProperty("drive", c.config.drive);
        o->setProperty("length", c.config.length);
        if (c.config.type == zest::Instrument::Synth) {
            o->setProperty("unison", c.config.unison);
            o->setProperty("noise", c.config.noise);
            o->setProperty("shape", c.config.shape);
            o->setProperty("filterType", c.config.filterType);
            o->setProperty("filterEnvelope", c.config.filterEnvelope);
            o->setProperty("lfoRate", c.config.lfoRate);
            o->setProperty("lfoDepth", c.config.lfoDepth);
            o->setProperty("lfoTarget", c.config.lfoTarget);
        }
        if (c.config.type == zest::Instrument::Organ) {
            o->setProperty("h2", c.config.h2);
            o->setProperty("h3", c.config.h3);
            o->setProperty("h4", c.config.h4);
            o->setProperty("h6", c.config.h6);
        }
        if (c.config.type == zest::Instrument::Sampler) {
            o->setProperty("grainSize", c.config.grainSize);
            o->setProperty("grainPosition", c.config.grainPosition);
            o->setProperty("grainScan", c.config.grainScan);
            o->setProperty("sampleMode", static_cast<int>(c.config.sampleMode));
            o->setProperty("sampleCutoff", c.config.sampleCutoff);
            o->setProperty("loopStart", c.config.loopStart);
            o->setProperty("loopEnd", c.config.loopEnd);
            juce::Array<juce::var> zones;
            for (int i = 0; i < c.config.zones; ++i)
                zones.add(juce::var(juce::Array<juce::var>{c.config.zoneStart[i], c.config.zoneRoot[i]}));
            if (!zones.isEmpty()) o->setProperty("zones", zones);
            juce::Array<juce::var> slices;
            for (int i = 0; i < c.config.slices; ++i) slices.add(c.config.slice[i]);
            if (!slices.isEmpty()) o->setProperty("slices", slices);
        }
        channelList.add(juce::var(o));
    }
    for (const auto& p : patterns) {
        juce::Array<juce::var> notes;
        for (const auto& n : p.notes) {
            juce::Array<juce::var> item{n.start, n.length, n.channel, n.key, n.velocity, n.muted};
            const bool shaped = std::abs(n.release - 0.5f) > 0 || std::abs(n.modX) > 0 || std::abs(n.modY) > 0 || n.slide || n.porta || (n.step && !isStep([](zest::Note k) { k.step = false; return k; }(n)));
            const bool more = shaped || std::abs(n.fine) > 0 || n.group != 0 || n.colour != 0;
            if (more || std::abs(n.pan) > 0 || n.chance < 1 || n.ratchet > 1) item.addArray(juce::Array<juce::var>{n.pan, n.chance, n.ratchet});
            if (more) item.addArray(juce::Array<juce::var>{n.fine, n.group, n.colour});
            if (shaped) item.addArray(juce::Array<juce::var>{n.release, n.modX, n.modY, (n.slide ? 1 : 0) | (n.porta ? 2 : 0) | (n.step ? 4 : 0)});
            notes.add(item);
        }
        auto* o = new juce::DynamicObject();
        o->setProperty("name", p.name);
        o->setProperty("notes", notes);
        if (p.colour != 0) o->setProperty("colour", static_cast<juce::int64>(p.colour));
        if (p.numerator > 0) o->setProperty("meter", juce::Array<juce::var>{p.numerator, p.denominator});
        if (p.steps > 0) o->setProperty("steps", p.steps);
        if (p.loop != Pattern::NoLoop) {
            juce::Array<juce::var> list{p.loop};
            for (const auto& [channel, length] : p.loops) list.add(juce::Array<juce::var>{channel, length});
            o->setProperty("loop", list);
        }
        if (p.padGrid != 0 || p.padFollow != 0 || p.padTimes != 0 || p.padChance != 100 || p.padLegato || p.padAudio >= 0)
            o->setProperty("pad", juce::Array<juce::var>{p.padGrid, p.padFollow, p.padTimes, p.padChance, p.padLegato, p.padAudio});
        patternList.add(juce::var(o));
    }
    int used = strips; // os que o mixer mostra, e qualquer outro que ainda receba som
    for (const auto& c : channels) used = juce::jmax(used, c.config.insert);
    for (int i = 0; i <= juce::jmin(used, zest::kInserts - 1); ++i) {
        const auto& insert = inserts[static_cast<size_t>(i)];
        juce::Array<juce::var> slots;
        for (const auto& slot : insert.slots) {
            const auto& info = zest::effectInfo(slot.type);
            auto* params = new juce::DynamicObject();
            for (int p = 0; p < info.count; ++p) params->setProperty(info.params[p].key, slot.params[static_cast<size_t>(p)]);
            auto* o = new juce::DynamicObject();
            o->setProperty("type", info.key);
            o->setProperty("on", slot.on);
            if (slot.type == zest::EffectType::External) {
                o->setProperty("plugin", slot.plugin);
                o->setProperty("name", slot.pluginName);
                o->setProperty("state", slot.pluginState);
            }
            if (slot.impulse != nullptr) {
                o->setProperty("impulse", encodeSample(slot.impulse));
                o->setProperty("impulseName", slot.impulseName);
            }
            if (slot.sidechain >= 0) o->setProperty("sidechain", slot.sidechain);
            if (slot.mix < 1) o->setProperty("mix", slot.mix);
            o->setProperty("params", juce::var(params));
            slots.add(juce::var(o));
        }
        auto* o = new juce::DynamicObject();
        o->setProperty("name", insert.name);
        o->setProperty("volume", insert.volume);
        o->setProperty("pan", insert.pan);
        o->setProperty("muted", insert.muted);
        o->setProperty("eq", juce::Array<juce::var>{insert.low, insert.mid, insert.high});
        o->setProperty("slots", slots);
        juce::Array<juce::var> sends;
        for (const auto& send : insert.sends) sends.add(juce::Array<juce::var>{send.to, send.level, send.pre});
        if (insert.bus) o->setProperty("bus", true);
        if (insert.colour != 0) o->setProperty("colour", static_cast<juce::int64>(insert.colour));
        if (insert.divider) o->setProperty("divider", true);
        if (insert.invert || insert.swap || std::abs(insert.separation) > 0)
            o->setProperty("shape", juce::Array<juce::var>{insert.invert, insert.swap, insert.separation});
        o->setProperty("output", insert.output);
        o->setProperty("sends", sends);
        insertList.add(juce::var(o));
    }
    juce::Array<juce::var> clipList, mutedList;
    for (const auto& c : clips) {
        if (c.isAutomation()) {
            clipList.add(juce::Array<juce::var>{-2, c.track, c.start, c.length, c.automation, c.muted});
            continue;
        }
        auto item = c.isAudio() ? juce::Array<juce::var>{-1, c.track, c.start, c.channel, c.offset, c.duration, c.fadeIn, c.fadeOut}
                                : juce::Array<juce::var>{c.pattern, c.track, c.start, c.length};
        // os extras só entram quando precisa, para o arquivo continuar abrindo em versões antigas
        const bool shaped = c.isAudio() && (!juce::exactlyEqual(c.gain, 1.0f) || c.curve != zest::FadeCurve::Linear);
        const bool bent = c.isAudio() && (c.sourceBpm > 0 || !c.warp.empty() || c.take > 0);
        if (c.muted || shaped || bent) item.add(c.muted);
        if (shaped || bent) {
            item.add(c.gain);
            item.add(static_cast<int>(c.curve));
        }
        if (bent) {
            item.add(c.sourceBpm);
            juce::Array<juce::var> points;
            for (const auto& w : c.warp) {
                points.add(w.to);
                points.add(w.from);
            }
            item.add(points);
            if (c.take > 0) item.add(c.take);
        }
        clipList.add(item);
    }
    for (int t = 0; t < kTracks; ++t)
        if (mutedTracks[static_cast<size_t>(t)]) mutedList.add(t);

    auto* root = new juce::DynamicObject();
    root->setProperty("format", "zest-native");
    root->setProperty("version", 11);
    root->setProperty("strips", strips);
    juce::Array<juce::var> markerList;
    for (const auto& marker : markers) markerList.add(juce::Array<juce::var>{marker.step, marker.name});
    root->setProperty("markers", markerList);
    juce::Array<juce::var> laneList;
    for (const auto& lane : automation) {
        int position = -1; // o id do plugin muda a cada abertura; a posição não
        if (lane.slot > 0) {
            const auto& slots = inserts[static_cast<size_t>(lane.insert)].slots;
            for (size_t i = 0; i < slots.size(); ++i)
                if (slots[i].id == lane.slot) position = static_cast<int>(i);
        }
        if (lane.slot == kInstrumentSlot) position = -2;
        else if (lane.slot != 0 && position < 0) continue;
        juce::Array<juce::var> points;
        for (const auto& p : lane.points) {
            juce::Array<juce::var> point{p.step, p.value};
            if (!juce::exactlyEqual(p.curve, 0.0f)) point.add(p.curve);
            points.add(point);
        }
        juce::Array<juce::var> item{lane.insert, position, lane.param, juce::var(points)};
        if (lane.id > 0 || lane.modulator != zest::Modulator::None)
            item.add(juce::Array<juce::var>{lane.id, static_cast<int>(lane.modulator), lane.period, lane.low, lane.high, lane.source});
        laneList.add(item);
    }
    root->setProperty("automation", laneList);
    root->setProperty("meter", juce::Array<juce::var>{meter.numerator, meter.denominator});
    juce::Array<juce::var> tempoList;
    for (const auto& c : tempoChanges) {
        juce::Array<juce::var> item{c.step, c.bpm};
        if (c.ramp) item.add(true);
        tempoList.add(item);
    }
    root->setProperty("tempoMap", tempoList);
    juce::Array<juce::var> meterList;
    for (const auto& c : meterChanges) meterList.add(juce::Array<juce::var>{c.step, c.meter.numerator, c.meter.denominator});
    if (!meterList.isEmpty()) root->setProperty("meterMap", meterList);
    root->setProperty("loop", juce::Array<juce::var>{loopOn, loopStart, loopEnd});
    root->setProperty("click", juce::Array<juce::var>{clickSound, clickVolume});
    root->setProperty("swing", swing);
    if (!midiLinks.empty()) {
        juce::Array<juce::var> links;
        for (const auto& l : midiLinks)
            links.add(juce::Array<juce::var>{l.controller, l.target, l.channel, l.extra, l.low, l.high, l.logarithmic});
        root->setProperty("midiLinks", links);
        juce::Array<juce::var> positions;
        for (const float m : macros) positions.add(m);
        root->setProperty("macros", positions);
    }
    root->setProperty("pitch", pitch);
    root->setProperty("tempo", tempo);
    root->setProperty("currentPattern", currentPattern);
    root->setProperty("currentChannel", currentChannel);
    root->setProperty("inserts", insertList);
    root->setProperty("channels", channelList);
    if (!groups.isEmpty()) root->setProperty("groups", groups.joinIntoString("\n"));
    root->setProperty("patterns", patternList);
    juce::Array<juce::var> sceneList;
    for (const auto& scene : scenes) {
        juce::Array<juce::var> which;
        for (const int i : scene.patterns) which.add(i);
        sceneList.add(juce::Array<juce::var>{scene.name, which});
    }
    if (!sceneList.isEmpty()) root->setProperty("scenes", sceneList);
    root->setProperty("clips", clipList);
    root->setProperty("mutedTracks", mutedList);
    juce::Array<juce::var> trackList; // só as pistas que têm algo diferente
    for (int t = 0; t < kTracks; ++t) {
        const auto& info = tracks[static_cast<size_t>(t)];
        if (info.name.isEmpty() && info.colour == 0 && !info.grouped && info.height <= 0 && !info.locked) continue;
        juce::Array<juce::var> item{t, info.name, static_cast<juce::int64>(info.colour), info.grouped};
        if (info.height > 0 || info.locked) item.addArray(juce::Array<juce::var>{info.height, info.locked});
        trackList.add(item);
    }
    if (!trackList.isEmpty()) root->setProperty("tracks", trackList);
    {
        auto* about = new juce::DynamicObject();
        about->setProperty("title", info.title);
        about->setProperty("author", info.author);
        about->setProperty("genre", info.genre);
        about->setProperty("comments", info.comments);
        about->setProperty("link", info.link);
        about->setProperty("show", info.showOnOpen);
        about->setProperty("minutes", info.minutes);
        root->setProperty("info", juce::var(about));
    }

    // replaceWithText grava num arquivo temporário antes, então uma falha não destrói o anterior
    const auto text = juce::JSON::toString(juce::var(root));
    if (static_cast<juce::int64>(text.getNumBytesAsUTF8()) > kMaxProjectBytes) // não gravar o que depois não abre
        return juce::Result::fail(juce::String::fromUTF8("O projeto passou de 1 GB de áudio e não foi salvo."));
    if (!file.replaceWithText(text))
        return juce::Result::fail(juce::String::fromUTF8("Não foi possível salvar o arquivo."));
    return juce::Result::ok();
}

juce::Result Project::load(const juce::File& file, juce::String* warning) {
    const auto invalid = juce::Result::fail(juce::String::fromUTF8("Este arquivo não é um projeto válido do Zest Studio."));
    if (file.getSize() > kMaxProjectBytes) return invalid;
    juce::var data;
    if (juce::JSON::parse(file.loadFileAsString(), data).failed()) return invalid;
    if (data.getProperty("format", {}).toString() != "zest-native") {
        if (!data.getProperty("project", {}).isObject()) return invalid;
        Project web;
        juce::StringArray lost;
        if (!readWebProject(data, web, lost)) return invalid;
        if (warning != nullptr && !lost.isEmpty())
            *warning = juce::String::fromUTF8("Não foi possível trazer: ") + lost.joinIntoString(", ") + ".";
        *this = web;
        return juce::Result::ok();
    }
    const int version = static_cast<int>(data.getProperty("version", 0));
    if (version < 1 || version > 11) return invalid;
    // até a versão 3 o mixer só guardava os volumes
    const auto mixerData = data.getProperty(version >= 4 ? "inserts" : "volumes", {});
    if (!mixerData.isArray() || mixerData.size() > zest::kInserts) return invalid;

    Project next;
    next.clips.clear(); // o projeto novo vem com os clipes do demo
    next.strips = juce::jlimit(1, zest::kInserts - 1, static_cast<int>(data.getProperty("strips", juce::jmax(kFirstStrips, mixerData.size() - 1))));
    next.tempo = property(data, "tempo", 128, 10, 522);
    next.swing = property(data, "swing", 0, 0, 1);
    next.midiLinks.clear();
    next.macros = {};
    if (const auto positions = data.getProperty("macros", {}); positions.isArray())
        for (int k = 0; k < juce::jmin(kMacros, positions.size()); ++k) next.macros[static_cast<size_t>(k)] = number(positions[k], 0, 1);
    if (const auto links = data.getProperty("midiLinks", {}); links.isArray())
        for (int k = 0; k < juce::jmin(128, links.size()); ++k) {
            const auto item = links[k];
            if (!item.isArray() || item.size() < 3) continue;
            const int from = static_cast<int>(item[0]);
            MidiLink link{from >= kFirstMacro && from < kFirstMacro + kMacros ? from : juce::jlimit(0, 127, from),
                          juce::jlimit(0, MidiLink::kTargets - 1, static_cast<int>(item[1])),
                          juce::jmax(0, static_cast<int>(item[2]))};
            if (item.size() >= 7) {
                link.extra = juce::jlimit(0, 255, static_cast<int>(item[3]));
                link.low = number(item[4], -100000, 100000);
                link.high = number(item[5], -100000, 100000);
                link.logarithmic = static_cast<bool>(item[6]);
            }
            next.midiLinks.push_back(link);
        }
    next.pitch = juce::roundToInt(property(data, "pitch", 0, -12, 12));
    bool badTime = false;
    next.meter = {};
    next.tempoChanges.clear();
    next.loopOn = false;
    next.loopStart = next.loopEnd = 0;
    if (const auto m = data.getProperty("meter", {}); m.isArray() && m.size() == 2) {
        next.meter = {static_cast<int>(m[0]), static_cast<int>(m[1])};
        if (!next.meter.valid()) {
            next.meter = {};
            badTime = true;
        }
    }
    if (const auto map = data.getProperty("tempoMap", {}); map.isArray()) {
        for (int i = 0; i < map.size() && i < 1000; ++i)
            if (const auto c = map[i]; c.isArray() && c.size() >= 2)
                next.tempoChanges.push_back({number(c[0], 0, kMaxSongSteps), number(c[1], zest::kMinTempo, zest::kMaxTempo),
                                             c.size() > 2 && static_cast<bool>(c[2])});
        zest::cleanTempo(next.tempoChanges);
    }
    next.meterChanges.clear();
    if (const auto map = data.getProperty("meterMap", {}); map.isArray()) {
        for (int i = 0; i < map.size() && i < 1000; ++i)
            if (const auto c = map[i]; c.isArray() && c.size() == 3)
                next.meterChanges.push_back({number(c[0], 0, kMaxSongSteps), {static_cast<int>(c[1]), static_cast<int>(c[2])}});
        zest::cleanMeters(next.meterChanges);
    }
    if (const auto loop = data.getProperty("loop", {}); loop.isArray() && loop.size() == 3) {
        next.loopStart = number(loop[1], 0, kMaxSongSteps);
        next.loopEnd = number(loop[2], 0, kMaxSongSteps);
        next.loopOn = static_cast<bool>(loop[0]) && next.loopEnd - next.loopStart >= 1;
    }
    if (const auto about = data.getProperty("info", {}); about.isObject()) {
        const auto words = [&](const char* key, int most) { return about.getProperty(key, {}).toString().substring(0, most); };
        next.info = {words("title", 200), words("author", 200), words("genre", 100), words("comments", 8000), words("link", 400),
                     static_cast<bool>(about.getProperty("show", false)), juce::jmax(0.0, static_cast<double>(about.getProperty("minutes", 0)))};
    }
    if (const auto click = data.getProperty("click", {}); click.isArray() && click.size() == 2) {
        next.clickSound = juce::jlimit(0, zest::kClickSounds - 1, static_cast<int>(click[0]));
        next.clickVolume = juce::jlimit(0.0f, 1.0f, static_cast<float>(click[1]));
    }

    if (version == 1) { // 5 canais fixos e um único compasso
        const auto muted = data.getProperty("muted", {});
        if (!muted.isArray() || muted.size() != static_cast<int>(next.channels.size())) return invalid;
        for (size_t i = 0; i < next.channels.size(); ++i) next.channels[i].muted = static_cast<bool>(muted[static_cast<int>(i)]);
        next.pattern().notes.clear();
        if (!readNotes(data.getProperty("notes", {}), static_cast<int>(next.channels.size()), next.pattern().notes))
            return invalid;
    } else {
        const auto channelData = data.getProperty("channels", {}), patternData = data.getProperty("patterns", {});
        if (!channelData.isArray() || channelData.size() < 1 || channelData.size() > zest::kMaxChannels
            || !patternData.isArray() || patternData.size() < 1 || patternData.size() > 999)
            return invalid;
        next.channels.clear();
        next.groups = juce::StringArray::fromLines(data.getProperty("groups", {}).toString());
        next.groups.removeEmptyStrings();
        for (int i = 0; i < channelData.size(); ++i) {
            const auto c = channelData[i];
            const bool external = c.getProperty("type", {}).toString() == "vst3";
            auto channel = makeChannel(external ? zest::Instrument::External
                                                : static_cast<zest::Instrument>(readKey(c.getProperty("type", {}), kTypeKeys, 4)));
            if (external) {
                channel.plugin = c.getProperty("plugin", {}).toString();
                channel.pluginName = c.getProperty("pluginName", "Plugin").toString().substring(0, 128);
                channel.pluginState = c.getProperty("pluginState", {}).toString();
            }
            channel.name = c.getProperty("name", "Canal").toString().substring(0, 64);
            channel.colour = readColour(c.getProperty("colour", {}).toString(), channel.colour);
            channel.muted = static_cast<bool>(c.getProperty("muted", false));
            channel.group = c.getProperty("group", {}).toString().substring(0, 32);
            channel.zipped = static_cast<bool>(c.getProperty("zipped", false));
            channel.lockMute = static_cast<bool>(c.getProperty("lockMute", false));
            channel.clip = static_cast<bool>(c.getProperty("clip", false));
            channel.swingMix = property(c, "swingMix", 1, 0, 1);
            channel.swingCut = static_cast<bool>(c.getProperty("swingCut", false));
            channel.receive = c.getProperty("receive", {}).toString().substring(0, 256);
            channel.chord = juce::jlimit(0, kChordTypes - 1, static_cast<int>(c.getProperty("chord", 0)));
            channel.scaleLock = juce::roundToInt(property(c, "scaleLock", -1, -1, 23));
            channel.echo = juce::roundToInt(property(c, "echo", 0, 0, 8));
            channel.echoStep = property(c, "echoStep", 2, 0.25f, 16);
            channel.random = property(c, "random", 0, 0, 1);
            channel.arp = property(c, "arp", 0, 0, 16);
            auto& k = channel.config;
            k.volume = property(c, "volume", 0.8f, 0, 1);
            k.pan = property(c, "pan", 0, -1, 1);
            k.insert = juce::jlimit(0, zest::kInserts - 1, static_cast<int>(c.getProperty("insert", 0)));
            k.cut = static_cast<bool>(c.getProperty("cut", false));
            k.tune = property(c, "tune", 0, -48, 48);
            readInstrument(c, k, "resonance");
            if (const auto sample = c.getProperty("sample", {}); sample.isObject()) {
                channel.sample = decodeSample(sample.getProperty("flac", {}).toString());
                if (channel.sample == nullptr) return invalid;
                channel.sampleName = sample.getProperty("name", {}).toString().substring(0, 128);
            }
            next.channels.push_back(channel);
        }
        for (int i = 0; i < channelData.size(); ++i) // as camadas, agora que todos os canais existem
            if (const auto children = channelData[i].getProperty("layer", {}); children.isArray())
                for (const auto& child : *children.getArray())
                    if (const int at = child; at >= 0 && at < static_cast<int>(next.channels.size()) && at != i)
                        next.channels[static_cast<size_t>(i)].layer.push_back(next.channels[static_cast<size_t>(at)].id);
        next.patterns.clear();
        for (int i = 0; i < patternData.size(); ++i) {
            Pattern p;
            p.name = patternData[i].getProperty("name", "Pattern").toString().substring(0, 64);
            if (!readNotes(patternData[i].getProperty("notes", {}), static_cast<int>(next.channels.size()), p.notes))
                return invalid;
            p.colour = static_cast<juce::uint32>(static_cast<juce::int64>(patternData[i].getProperty("colour", 0)));
            if (const auto own = patternData[i].getProperty("meter", {}); own.isArray() && own.size() == 2) {
                zest::Meter m{static_cast<int>(own[0]), static_cast<int>(own[1])};
                if (m.valid())
                    p.numerator = m.numerator, p.denominator = m.denominator;
            }
            p.steps = juce::jlimit(0, static_cast<int>(kMaxSteps), static_cast<int>(patternData[i].getProperty("steps", 0)));
            if (const auto loop = patternData[i].getProperty("loop", {}); loop.isArray() && loop.size() > 0) {
                p.loop = juce::jlimit(0, 3, static_cast<int>(loop[0]));
                for (int k = 1; k < loop.size(); ++k)
                    if (loop[k].isArray() && loop[k].size() == 2)
                        p.loops.emplace_back(juce::jlimit(0, static_cast<int>(next.channels.size()) - 1, static_cast<int>(loop[k][0])),
                                             juce::jlimit<int>(Pattern::NextBar, static_cast<int>(kMaxSteps), static_cast<int>(loop[k][1])));
            }
            if (const auto pad = patternData[i].getProperty("pad", {}); pad.isArray() && pad.size() >= 6) {
                p.padGrid = juce::jlimit(0, 5, static_cast<int>(pad[0]));
                p.padFollow = juce::jlimit(0, 5, static_cast<int>(pad[1]));
                p.padTimes = juce::jlimit(0, 64, static_cast<int>(pad[2]));
                p.padChance = juce::jlimit(0, 100, static_cast<int>(pad[3]));
                p.padLegato = static_cast<bool>(pad[4]);
                p.padAudio = juce::jlimit(-1, static_cast<int>(next.channels.size()) - 1, static_cast<int>(pad[5]));
            }
            next.patterns.push_back(p);
        }
        next.scenes.clear();
        if (const auto list = data.getProperty("scenes", {}); list.isArray())
            for (int i = 0; i < juce::jmin(64, list.size()); ++i) {
                const auto item = list[i];
                if (!item.isArray() || item.size() < 2 || !item[1].isArray()) continue;
                Scene scene{item[0].toString().substring(0, 64), {}};
                for (int k = 0; k < item[1].size() && scene.patterns.size() < 128; ++k) {
                    const int which = static_cast<int>(item[1][k]);
                    if (which >= 0 && which < static_cast<int>(next.patterns.size())) scene.patterns.push_back(which);
                }
                if (!scene.patterns.empty()) next.scenes.push_back(scene);
            }
        next.currentPattern = juce::jlimit(0, static_cast<int>(next.patterns.size()) - 1,
                                           static_cast<int>(data.getProperty("currentPattern", 0)));
        next.currentChannel = juce::jlimit(0, static_cast<int>(next.channels.size()) - 1,
                                           static_cast<int>(data.getProperty("currentChannel", 0)));
    }
    int lostClips = 0;
    if (version >= 3) {
        const auto clipData = data.getProperty("clips", {}), mutedData = data.getProperty("mutedTracks", {});
        if (!clipData.isArray() || clipData.size() > 4096 || !mutedData.isArray()) return invalid;
        for (int i = 0; i < clipData.size(); ++i) {
            const auto c = clipData[i];
            if (version >= 9 && c.isArray() && (c.size() == 6 || c.size() == 8 || c.size() == 9 || c.size() == 11 || c.size() == 13 || c.size() == 14) && static_cast<int>(c[0]) == -1) { // áudio
                const int track = static_cast<int>(c[1]), channel = static_cast<int>(c[3]);
                if (track < 0 || track >= kTracks || channel < 0 || channel >= static_cast<int>(next.channels.size())
                    || next.channels[static_cast<size_t>(channel)].sample == nullptr) {
                    ++lostClips; // o resto do projeto continua abrindo
                    continue;
                }
                Clip clip{-1, track, number(c[2], 0, kMaxSongSteps - 1)};
                clip.channel = channel;
                clip.offset = juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>(c[4]));
                clip.duration = juce::jlimit(0.01, kMaxClipSeconds, static_cast<double>(c[5]));
                clip.muted = c.size() >= 9 && static_cast<bool>(c[8]);
                if (c.size() >= 11) {
                    clip.gain = number(c[9], 0, 4);
                    clip.curve = static_cast<zest::FadeCurve>(juce::jlimit(0, 2, static_cast<int>(c[10])));
                }
                if (c.size() == 14) clip.take = juce::jlimit(0, 100000, static_cast<int>(c[13]));
                if (c.size() >= 13) {
                    clip.sourceBpm = number(c[11], 0, 999);
                    if (const auto* points = c[12].getArray())
                        for (int i = 0; i + 1 < points->size() && clip.warp.size() < 2048; i += 2) {
                            const zest::WarpPoint w{juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>((*points)[i])),
                                                    juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>((*points)[i + 1]))};
                            if (clip.warp.empty() || w.to > clip.warp.back().to) clip.warp.push_back(w);
                        }
                }
                if (c.size() >= 8) {
                    clip.fadeIn = juce::jlimit(0.0, clip.duration, static_cast<double>(c[6]));
                    clip.fadeOut = juce::jlimit(0.0, clip.duration, static_cast<double>(c[7]));
                }
                next.clips.push_back(clip);
                continue;
            }
            if (c.isArray() && c.size() == 6 && static_cast<int>(c[0]) == -2) { // bloco de automação
                const int track = static_cast<int>(c[1]), lane = static_cast<int>(c[4]);
                if (track < 0 || track >= kTracks || lane <= 0) continue;
                const float start = number(c[2], 0, kMaxSongSteps - 1);
                Clip clip{0, track, start, number(c[3], 1, kMaxSongSteps - start)};
                clip.automation = lane;
                clip.muted = static_cast<bool>(c[5]);
                next.clips.push_back(clip);
                continue;
            }
            if (!c.isArray() || (c.size() != 4 && c.size() != 5)) return invalid;
            const int pattern = static_cast<int>(c[0]), track = static_cast<int>(c[1]);
            if (pattern < 0 || pattern >= static_cast<int>(next.patterns.size()) || track < 0 || track >= kTracks)
                return invalid;
            const float start = number(c[2], 0, kMaxSongSteps - 1);
            next.clips.push_back({pattern, track, start, number(c[3], 1, kMaxSongSteps - start)});
            next.clips.back().muted = c.size() == 5 && static_cast<bool>(c[4]);
        }
        const auto markerData = data.getProperty("markers", {});
        for (int i = 0; i < juce::jmin(256, markerData.size()); ++i)
            if (markerData[i].isArray() && markerData[i].size() == 2)
                next.markers.push_back({number(markerData[i][0], 0, kMaxSongSteps - 1), markerData[i][1].toString().substring(0, 32)});
        for (int i = 0; i < mutedData.size(); ++i) {
            const int track = static_cast<int>(mutedData[i]);
            if (track >= 0 && track < kTracks) next.mutedTracks[static_cast<size_t>(track)] = true;
        }
        next.tracks = {};
        next.soloTrack = -1;
        if (const auto list = data.getProperty("tracks", {}); list.isArray())
            for (int i = 0; i < juce::jmin(kTracks, list.size()); ++i) {
                const auto item = list[i];
                if (!item.isArray() || (item.size() != 4 && item.size() != 6)) continue;
                const int track = static_cast<int>(item[0]);
                if (track < 0 || track >= kTracks) continue;
                next.tracks[static_cast<size_t>(track)] = {item[1].toString().substring(0, 32),
                                                           static_cast<juce::uint32>(static_cast<juce::int64>(item[2])),
                                                           track > 0 && static_cast<bool>(item[3])};
                if (item.size() == 6) {
                    next.tracks[static_cast<size_t>(track)].height = number(item[4], 0, 400);
                    next.tracks[static_cast<size_t>(track)].locked = static_cast<bool>(item[5]);
                }
            }
    }
    if (version >= 4) {
        for (int i = 0; i < zest::kInserts; ++i) {
            auto& insert = next.inserts[static_cast<size_t>(i)];
            insert = {};
            insert.name = next.defaultInsertName(i);
            if (i >= mixerData.size()) continue;
            const auto m = mixerData[i];
            insert.name = m.getProperty("name", insert.name).toString().substring(0, 64);
            insert.volume = property(m, "volume", 1, 0, kMaxVolume);
            insert.pan = property(m, "pan", 0, -1, 1);
            insert.muted = static_cast<bool>(m.getProperty("muted", false));
            insert.colour = static_cast<juce::uint32>(static_cast<juce::int64>(m.getProperty("colour", 0)));
            insert.divider = i > 0 && static_cast<bool>(m.getProperty("divider", false));
            if (const auto shape = m.getProperty("shape", {}); shape.isArray() && shape.size() == 3) {
                insert.invert = static_cast<bool>(shape[0]);
                insert.swap = static_cast<bool>(shape[1]);
                insert.separation = number(shape[2], -1, 1);
            }
            const auto eq = m.getProperty("eq", {});
            if (eq.isArray() && eq.size() == 3) {
                insert.low = number(eq[0], -kMaxEqDb, kMaxEqDb);
                insert.mid = number(eq[1], -kMaxEqDb, kMaxEqDb);
                insert.high = number(eq[2], -kMaxEqDb, kMaxEqDb);
            }
            readSlots(m.getProperty("slots", {}), insert.slots);
            insert.output = static_cast<int>(m.getProperty("output", 0));
            insert.bus = static_cast<bool>(m.getProperty("bus", false));
            const auto sends = m.getProperty("sends", {});
            for (int k = 0; sends.isArray() && k < sends.size() && k < zest::kSends; ++k) {
                const auto s = sends[k];
                if (s.isArray() && s.size() == 3)
                    insert.sends.push_back({static_cast<int>(s[0]), number(s[1], 0, kMaxVolume), static_cast<bool>(s[2])});
            }
        }
    } else {
        // essas versões sempre tocavam com o reverb do demo no insert 2, que já está em `next`
        for (int i = 0; i < zest::kInserts; ++i) {
            auto& insert = next.inserts[static_cast<size_t>(i)];
            insert.name = next.defaultInsertName(i);
            if (i < mixerData.size()) insert.volume = number(mixerData[i], 0, kMaxVolume);
        }
    }
    {
        const auto laneData = data.getProperty("automation", {});
        for (int i = 0; i < juce::jmin(64, laneData.size()); ++i) {
            const auto item = laneData[i];
            if (!item.isArray() || (item.size() != 4 && item.size() != 5) || !item[3].isArray()) continue;
            const int insert = static_cast<int>(item[0]), position = static_cast<int>(item[1]), param = static_cast<int>(item[2]);
            AutomationLane lane{insert, 0, param, {}};
            // um arquivo mexido à mão não pode mandar um valor fora do alcance do controle
            float low = param == 0 ? 0.0f : -1.0f, high = param == 0 ? kMaxVolume : 1.0f;
            if (position == -2) { // um controle de instrumento
                if (insert < 0 || insert >= static_cast<int>(next.channels.size()) || param < 0) continue;
                lane.slot = kInstrumentSlot;
                if (param == 0) high = 1;
                if (param >= 2) {
                    const auto field = channelParamField(param - 2);
                    bool known = false;
                    for (const auto& k : kParams)
                        if (k.field == field && k.type == next.channels[static_cast<size_t>(insert)].config.type) {
                            low = k.low;
                            high = k.high;
                            known = true;
                        }
                    if (!known) continue;
                }
            } else {
                if (insert < 0 || insert >= zest::kInserts || param < 0 || param >= zest::kMaxParams) continue;
                const auto& slots = next.inserts[static_cast<size_t>(insert)].slots;
                if (position >= static_cast<int>(slots.size()) || (position < 0 && param > 1)) continue;
                if (position >= 0) {
                    const auto& info = zest::effectInfo(slots[static_cast<size_t>(position)].type);
                    if (param >= info.count) continue;
                    lane.slot = slots[static_cast<size_t>(position)].id;
                    low = info.params[param].min;
                    high = info.params[param].max;
                }
            }
            if (item.size() == 5 && item[4].isArray() && item[4].size() == 6) {
                lane.id = juce::jlimit(0, 100000, static_cast<int>(item[4][0]));
                lane.modulator = static_cast<zest::Modulator>(juce::jlimit(0, 6, static_cast<int>(item[4][1])));
                lane.period = number(item[4][2], 0.25f, 1024);
                lane.low = number(item[4][3], low, high);
                lane.high = number(item[4][4], low, high);
                lane.source = juce::jlimit(0, zest::kInserts - 1, static_cast<int>(item[4][5]));
            }
            float last = 0;
            for (int k = 0; k < juce::jmin(static_cast<int>(lfo::kMaxPoints), item[3].size()); ++k) {
                if (!item[3][k].isArray() || (item[3][k].size() != 2 && item[3][k].size() != 3)) continue;
                last = juce::jmax(last, number(item[3][k][0], 0, kMaxSongSteps));
                const float curve = item[3][k].size() == 3 ? number(item[3][k][2], -1, 1) : 0.0f;
                lane.points.push_back({last, number(item[3][k][1], low, high), curve});
            }
            if (!lane.points.empty() || lane.modulator != zest::Modulator::None) next.automation.push_back(std::move(lane));
        }
        // um bloco sem a linha dele não tem o que tocar
        next.clips.erase(std::remove_if(next.clips.begin(), next.clips.end(),
                                        [&](const Clip& c) { return c.isAutomation() && next.laneWithId(c.automation) == nullptr; }),
                         next.clips.end());
    }
    if (next.repairRouting() > 0 && warning != nullptr)
        *warning = juce::String::fromUTF8("Algumas ligações do mixer eram inválidas e foram removidas.");
    if (lostClips > 0 && warning != nullptr)
        *warning = juce::String::fromUTF8("Alguns blocos de áudio estavam sem o arquivo e foram removidos.");
    if (badTime && warning != nullptr)
        *warning = juce::String::fromUTF8("O compasso do arquivo era inválido; ficou em 4/4.");
    *this = next;
    return juce::Result::ok();
}
