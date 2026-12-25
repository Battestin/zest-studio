#include "Project.hpp"
#include "ChannelParams.hpp"
#include "MixerSync.hpp"
#include "Lfo.hpp"
#include <mutex>
#include <set>
#include <type_traits>

namespace {
/** O envelope de volume de um canal novo solta em curva, não em linha reta. */
constexpr float kReleaseCurve = -0.79f;

/**
 * Os ajustes que não são botões de girar, cada um com o nome dele no arquivo e o maior valor que aceita.
 * `standard` é um canal novo do mesmo tipo.
 */
template <class C, class F>
void choicesOf(C& c, const zest::Channel& standard, F f) {
    static const char* const targets[zest::kTargets] = {"pan", "volume", "x", "y", "pitch"};
    for (int t = 0; t < zest::kTargets; ++t) {
        const juce::String name(targets[t]);
        const auto &envelope = standard.envelopes[t];
        const auto &lfo = standard.lfos[t];
        f(name + "Envelope", c.envelopes[t].on, envelope.on, 1);
        f(name + "EnvelopeTempo", c.envelopes[t].tempo, envelope.tempo, 1);
        f(name + "Lfo", c.lfos[t].shape, lfo.shape, 2);
        f(name + "LfoTempo", c.lfos[t].tempo, lfo.tempo, 1);
        f(name + "LfoGlobal", c.lfos[t].global, lfo.global, 1);
    }
    f("filterType", c.filterType, standard.filterType, zest::kFilterKinds - 1);
    f("polyphony", c.polyphony, standard.polyphony, 99);
    f("mono", c.mono, standard.mono, 1);
    f("porta", c.porta, standard.porta, 1);
    f("fullPorta", c.fullPorta, standard.fullPorta, 1);
    f("cutGroup", c.cutGroup, standard.cutGroup, 99);
    f("cutBy", c.cutBy, standard.cutBy, 99);
    f("arpDirection", c.arp.direction, standard.arp.direction, zest::Arpeggio::Random);
    f("arpSlide", c.arp.slide, standard.arp.slide, 1);
    f("arpRange", c.arp.range, standard.arp.range, 6);
    f("arpRepeat", c.arp.repeat, standard.arp.repeat, 6);
    f("arpChord", c.arp.chord, standard.arp.chord, zest::kArpChordCount - 1);
    f("echoes", c.echo.count, standard.echo.count, 10);
    f("echoPingPong", c.echo.pingPong, standard.echo.pingPong, 1);
    f("echoFat", c.echo.fat, standard.echo.fat, 1);
    f("root", c.root, standard.root, 127);
    f("lowKey", c.lowKey, standard.lowKey, 127);
    f("highKey", c.highKey, standard.highKey, 127);
    f("keyFirst", c.keyFirst, standard.keyFirst, 1);
    f("loopOn", c.loopOn, standard.loopOn, 1);
    f("pingPong", c.pingPong, standard.pingPong, 1);
    f("declick", c.declick, standard.declick, static_cast<int>(std::size(zest::kDeclicks)) - 1);
}

/** O mesmo para o preparo do áudio, com a menor e a maior posição de cada botão. */
template <class P, class F>
void preparationOf(P& p, F f) {
    const sample::Preparation standard;
    f("noBias", p.noBias, standard.noBias, 0, 1);
    f("normalise", p.normalise, standard.normalise, 0, 1);
    f("reverse", p.reverse, standard.reverse, 0, 1);
    f("invert", p.invert, standard.invert, 0, 1);
    f("fadeSides", p.fadeSides, standard.fadeSides, 0, 1);
    f("swap", p.swap, standard.swap, 0, 1);
    f("from", p.from, standard.from, 0, 1);
    f("to", p.to, standard.to, 0, 1);
    f("fadeIn", p.fadeIn, standard.fadeIn, 0, 1);
    f("fadeOut", p.fadeOut, standard.fadeOut, 0, 1);
    f("loopFade", p.loopFade, standard.loopFade, 0, 1);
    f("trim", p.trim, standard.trim, 0, 1);
    f("boost", p.boost, standard.boost, 0, 1);
    f("clip", p.clip, standard.clip, 0, 1);
    f("tilt", p.tilt, standard.tilt, -1, 1);
    f("ringMix", p.ringMix, standard.ringMix, 0, 1);
    f("ringRate", p.ringRate, standard.ringRate, 0, 1);
    f("cutoff", p.cutoff, standard.cutoff, 0, 1);
    f("resonance", p.resonance, standard.resonance, 0, 1);
    f("hall", p.hall, standard.hall, 0, 1);
    f("reverb", p.reverb, standard.reverb, 0, 1);
    f("sides", p.sides, standard.sides, -1, 1);
    f("pogo", p.pogo, standard.pogo, -1, 1);
    f("stretching", p.stretching, standard.stretching, 0, sample::kStretchings - 1);
    f("pitch", p.pitch, standard.pitch, -12, 12);
    f("multiply", p.multiply, standard.multiply, 0.25f, 4);
    f("steps", p.steps, standard.steps, 0, sample::kLongestSteps);
}

/** Lê um valor do tipo do próprio ajuste, preso à faixa dele. */
template <class T>
void readSetting(const juce::var& from, const juce::String& key, T& value, float low, float high) {
    const auto v = from.getProperty(juce::Identifier(key), {});
    if (v.isVoid()) return;
    const float number = juce::jlimit(low, high, static_cast<float>(v));
    if constexpr (std::is_same_v<T, float>) value = number;
    else if constexpr (std::is_same_v<T, bool>) value = number > 0.5f;
    else value = static_cast<T>(juce::roundToInt(number));
}
/** Guarda um ajuste, se ele não estiver no padrão. */
template <class T>
void writeSetting(juce::DynamicObject& to, const juce::String& key, const T& value, const T& standard) {
    if constexpr (std::is_same_v<T, float>) {
        if (!juce::exactlyEqual(value, standard)) to.setProperty(juce::Identifier(key), value);
    } else {
        if (value != standard) to.setProperty(juce::Identifier(key), static_cast<int>(value));
    }
}
} // namespace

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
/** Um item de uma lista salva; vazio se ela é mais curta (ler além do fim de um `var` quebra o programa). */
juce::var at(const juce::var& list, int i) {
    return i < list.size() ? list[i] : juce::var();
}
/** [passo, nome] ou, se for mais que um nome, [passo, nome, tipo, a, b]. */
juce::Array<juce::var> writeMarkers(const std::vector<Marker>& markers) {
    juce::Array<juce::var> list;
    for (const auto& m : markers) {
        juce::Array<juce::var> item{m.step, m.name};
        if (m.kind != Marker::Name) item.addArray(juce::Array<juce::var>{m.kind, m.a, m.b});
        list.add(item);
    }
    return list;
}
void readMarkers(const juce::var& data, float last, std::vector<Marker>& out) {
    for (int i = 0; i < juce::jmin(256, data.size()); ++i) {
        if (!data[i].isArray() || data[i].size() < 2) continue;
        Marker m{number(data[i][0], 0, last), data[i][1].toString().substring(0, 32)};
        if (data[i].size() >= 5) {
            m.kind = juce::jlimit<int>(Marker::Name, Marker::MarkerPause, static_cast<int>(data[i][2]));
            m.a = static_cast<int>(data[i][3]);
            m.b = static_cast<int>(data[i][4]);
            if (m.kind == Marker::Signature && !zest::Meter{m.a, m.b}.valid()) m.kind = Marker::Name;
            if (m.kind == Marker::Key) m.a = juce::jlimit(0, 11, m.a), m.b = juce::jlimit(0, 63, m.b);
        }
        out.push_back(m);
    }
    sortMarkers(out);
}
/** Pares de segundos: para onde vai e de onde vem. */
void readWarp(const juce::var& points, std::vector<zest::WarpPoint>& out) {
    for (int i = 0; i + 1 < points.size() && out.size() < 2048; i += 2) {
        const zest::WarpPoint w{juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>(points[i])), juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>(points[i + 1]))};
        if (out.empty() || w.to > out.back().to) out.push_back(w);
    }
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
    const int mode = juce::roundToInt(property(c, "sampleMode", 0, 0, 4)); // 1 e 2 eram "seguir a nota" e "repetir o loop"
    k.sampleMode = mode >= 3 ? static_cast<zest::SampleMode>(mode) : zest::SampleMode::Whole;
    k.grainSize = property(c, "grainSize", 0.08f, 0.01f, 0.5f);
    k.grainPosition = property(c, "grainPosition", 0.2f, 0, 1);
    k.grainScan = property(c, "grainScan", 0.5f, 0, 2);
    k.unison = property(c, "unison", 1, 1, 7);
    k.noise = property(c, "noise", 0, 0, 1);
    k.shape = property(c, "shape", 0.5f, 0, 1);
    k.filterEnvelope = property(c, "filterEnvelope", 0, -1, 1);
    k.lfoRate = property(c, "lfoRate", 4, 0.05f, 30);
    k.lfoDepth = property(c, "lfoDepth", 0, 0, 1);
    k.lfoTarget = juce::roundToInt(property(c, "lfoTarget", 0, 0, 4));
    k.h2 = property(c, "h2", 0.6f, 0, 1);
    k.h3 = property(c, "h3", 0.4f, 0, 1);
    k.h4 = property(c, "h4", 0.3f, 0, 1);
    k.h6 = property(c, "h6", 0.2f, 0, 1);
    k.sampleCutoff = property(c, "sampleCutoff", zest::kNoFilter, 40, zest::kNoFilter);
    k.loopStart = property(c, "loopStart", k.loopStart, 0, 1);
    k.loopEnd = property(c, "loopEnd", k.loopEnd, 0, 1);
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

/** Até a versão 11, um bloco maior que o pattern repetia o conteúdo. Agora cada volta é um bloco. */
void unroll(Project& project) {
    std::vector<Clip> out;
    for (auto c : project.clips) {
        const float loop = c.isPattern() ? project.lengthOf(project.patterns[static_cast<size_t>(c.pattern)]) : c.length;
        for (float left = c.length; left > 0.01f && out.size() < kMaxClips; left -= loop, c.start += loop) {
            c.length = juce::jmin(left, loop);
            out.push_back(c);
        }
    }
    project.clips = std::move(out);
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
    for (int i = 0; clipData.isArray() && i < clipData.size() && next.clips.size() < kMaxClips; ++i) {
        const auto c = clipData[i];
        const int pattern = patternIds.indexOf(c.getProperty("pattern", {}).toString());
        const int track = static_cast<int>(c.getProperty("track", 0));
        if (pattern < 0 || track < 0 || track >= kTracks) continue;
        const float start = property(c, "start", 0, 0, kMaxSongSteps - 1);
        next.clips.push_back({pattern, track, start, property(c, "len", 16, 1, kMaxSongSteps - start)});
    }
    unroll(next);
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

juce::String typeKey(zest::Instrument type) { return type == zest::Instrument::External ? "vst3" : kTypeKeys[static_cast<int>(type)]; }

zest::Channel standardConfig(zest::Instrument type) {
    zest::Channel config;
    config.type = type;
    config.volume = kChannelVolume;
    if (type != zest::Instrument::Synth) config.filterType = static_cast<int>(zest::FilterKind::Fast);
    config.envelopes[static_cast<int>(zest::Target::Volume)].releaseTension = kReleaseCurve;
    return config;
}

ChannelData makeChannel(zest::Instrument type) {
    static int lastId = 0; // só a thread da interface cria canais
    ChannelData channel;
    channel.name = instrumentName(type);
    channel.config = standardConfig(type);
    channel.colour = 0;
    channel.id = ++lastId;
    return channel;
}

/** As marcas e o loop que um WAV pode trazer. */
static void readMarks(const juce::AudioFormatReader& reader, SoundFile& about) {
    const auto& notes = reader.metadataValues;
    const auto at = [&](const juce::String& key) { return static_cast<float>(notes.getValue(key, "0").getDoubleValue() / static_cast<double>(juce::jmax<juce::int64>(1, reader.lengthInSamples))); };
    std::set<int> spans; // os pontos que marcam um trecho, e não só um lugar
    for (int i = 0; i < juce::jmin(256, notes.getValue("NumCueRegions", "0").getIntValue()); ++i)
        if (at("CueRegion" + juce::String(i) + "SampleLength") > 0) spans.insert(notes.getValue("CueRegion" + juce::String(i) + "Identifier", "-1").getIntValue());
    for (int i = 0; i < juce::jmin(256, notes.getValue("NumCuePoints", "0").getIntValue()); ++i) {
        const auto cue = "Cue" + juce::String(i);
        auto& list = spans.count(notes.getValue(cue + "Identifier", "-2").getIntValue()) > 0 ? about.regions : about.markers;
        list.push_back(juce::jlimit(0.0f, 1.0f, at(cue + "Offset")));
    }
    std::sort(about.regions.begin(), about.regions.end());
    std::sort(about.markers.begin(), about.markers.end());
    if (notes.getValue("NumSampleLoops", "0").getIntValue() > 0) {
        about.loopStart = juce::jlimit(0.0f, 1.0f, at("Loop0Start"));
        about.loopEnd = juce::jlimit(about.loopStart, 1.0f, at("Loop0End"));
    }
}

juce::Result loadSample(const juce::File& file, std::shared_ptr<const zest::SampleData>& out, double maxSeconds, SoundFile* about) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        return juce::Result::fail(juce::String::fromUTF8("Não foi possível ler \"") + file.getFileName()
                                  + juce::String::fromUTF8("\" como áudio."));
    if (static_cast<double>(reader->lengthInSamples) > reader->sampleRate * maxSeconds)
        return juce::Result::fail(juce::String::fromUTF8(maxSeconds > kMaxSampleSeconds ? "O áudio passa de 10 minutos."
                                                                                       : "O sample passa de 60 segundos. Para usar o áudio inteiro, solte-o na Playlist."));
    if (about != nullptr) {
        *about = {file.getFullPathName(), static_cast<int>(reader->bitsPerSample), {}, {}};
        readMarks(*reader, *about);
    }
    out = readSample(std::move(reader), maxSeconds);
    if (out == nullptr) return juce::Result::fail(juce::String::fromUTF8("O arquivo de áudio está vazio ou corrompido."));
    return juce::Result::ok();
}

void prepareSound(ChannelData& channel, float tempo) {
    const auto source = channel.source();
    if (source == nullptr) return;
    channel.preparedFor = tempo;
    channel.original = nullptr;
    channel.sample = source;
    const float rate = channel.resample ? deviceRate.load() : 0.0f;
    const bool converts = rate > 0 && std::abs(rate - source->rate) > 0.5f && secondsOf(*source) <= kMaxSampleSeconds;
    if (channel.prep.neutral() && !converts) return;
    std::vector<size_t> marks; // as batidas, se o arquivo as traz
    const auto& list = channel.useMarkers && !channel.file.markers.empty() ? channel.file.markers : channel.file.regions;
    if (channel.useMarkers || channel.useRegions)
        for (const float m : list) marks.push_back(static_cast<size_t>(static_cast<double>(m) * static_cast<double>(source->left.size())));
    auto made = channel.prep.neutral() ? *source : sample::prepared(*source, channel.prep, tempo, channel.config.loopStart, channel.config.loopEnd, marks);
    if (converts) made = sample::atRate(made, rate);
    if (made.left.size() < 2) return;
    channel.original = source;
    channel.sample = std::make_shared<const zest::SampleData>(std::move(made));
}

void setSound(ChannelData& channel, std::shared_ptr<const zest::SampleData> sound, float tempo) {
    channel.original = nullptr;
    channel.sample = std::move(sound);
    prepareSound(channel, tempo);
}

bool outOfTempo(const ChannelData& channel, float tempo) {
    return channel.sample != nullptr && !channel.prep.live() && channel.prep.steps > 0 && std::abs(channel.preparedFor - tempo) > 0.001f;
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
    channel.original = nullptr;
    channel.sample = std::make_shared<const zest::SampleData>(joined.data);
    channel.file = {};
    channel.sampleName = juce::String(files.size()) + " arquivos";
    return juce::Result::ok();
}

std::vector<zest::MeterChange> metersOf(const std::vector<Marker>& markers) {
    std::vector<zest::MeterChange> out;
    for (const auto& m : markers)
        if (m.kind == Marker::Signature) out.push_back({m.step, {m.a, m.b}});
    return out;
}

float patternLength(const Pattern& pattern, const zest::Meter& meter) {
    if (pattern.steps > 0) return juce::jmin(kMaxSteps, static_cast<float>(pattern.steps)); // tamanho escolhido
    for (const auto& m : pattern.markers)
        if (m.kind == Marker::Length && m.step >= 1) return juce::jmin(kMaxSteps, m.step);
    float end = 0;
    for (const auto& n : pattern.notes) end = juce::jmax(end, n.start + n.length);
    const auto s = meterIn(pattern.markers, meter, juce::jmax(0.0f, end - 0.001f));
    const auto bar = static_cast<float>(s.meter.barSteps()), from = static_cast<float>(s.start);
    const float whole = from + juce::jmax(1.0f, std::ceil((end - from) / bar - 0.001f)) * bar;
    return juce::jmin(kMaxSteps, juce::jmin(whole, static_cast<float>(s.end)));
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
    if (data.sample != nullptr && data.prep.live()) { // o esticar que o motor faz enquanto toca
        const auto& p = data.prep;
        const auto ratio = static_cast<float>(p.ratio(secondsOf(*data.sample), tempo)), pitched = std::pow(2.0f, p.pitch / 12);
        const bool tape = p.stretching == sample::Stretching::Tape;
        channel.speed = tape ? pitched / ratio : pitched;
        channel.stretch = tape ? 0 : ratio;
        channel.fit = p.steps > 0 ? tempo : 0;
    }
    return channel;
}

float Project::songLength() const {
    float end = 0;
    for (const auto& c : clips) end = juce::jmax(end, clipEnd(c));
    const float bar = static_cast<float>(barSteps());
    return juce::jmax(1.0f, std::ceil(end / bar - 0.001f)) * bar;
}

Project Project::blank() {
    Project p;
    p.patterns.resize(1);
    p.patterns[0].notes.clear();
    static_cast<Arrangement&>(p) = {};
    for (auto& insert : p.inserts) {
        insert.slots.clear();
        insert.sends.clear();
        insert.output = 0;
    }
    p.currentPattern = p.currentChannel = 0;
    p.meter = {};
    return p;
}

void Project::useArrangement(int i) {
    if (i == currentArrangement || i < 0 || i >= static_cast<int>(arrangements.size())) return;
    auto& here = static_cast<Arrangement&>(*this);
    std::swap(here, arrangements[static_cast<size_t>(currentArrangement)]);
    std::swap(here, arrangements[static_cast<size_t>(i)]);
    arrangements[static_cast<size_t>(i)] = {};
    currentArrangement = i;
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
    const auto signature = meterOf(p);
    const auto unit = static_cast<float>(point == Pattern::NextStep ? 1 : point == Pattern::NextBeat ? signature.beatSteps() : signature.barSteps());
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

std::vector<Sounding> Project::soundings(int channel, int key, juce::uint32 turn, juce::uint32 dice) const {
    const auto& data = channels[static_cast<size_t>(channel)];
    const auto& c = data.config;
    if (!data.isLayer()) return {{channel, key, 1, 0}};
    if (data.muted || key < c.lowKey || key > c.highKey) return {};
    std::vector<int> children;
    for (int k = 0; k < static_cast<int>(channels.size()); ++k)
        if (k != channel && !channels[static_cast<size_t>(k)].isLayer() // sem camada dentro de camada
            && std::find(data.layer.begin(), data.layer.end(), channels[static_cast<size_t>(k)].id) != data.layer.end())
            children.push_back(k);
    if (children.empty()) return {};
    const float shift = static_cast<float>(60 - c.root) + c.fine + c.tune;
    const int whole = juce::roundToInt(shift);
    const Sounding one{0, juce::jlimit(0, 127, key + whole), c.volume * zest::volumeGain(c.volumeOffset), shift - static_cast<float>(whole)};
    const auto of = [&](size_t which, float gain) {
        auto s = one;
        s.channel = children[which];
        s.gain *= gain;
        return s;
    };
    const auto count = children.size();
    if (data.layering.mode == Layering::Random) return {of(dice % count, 1)};
    if (data.layering.mode == Layering::Sequential) return {of(turn % count, 1)};
    if (data.layering.mode == Layering::Crossfade) {
        const float at = data.layering.fade * static_cast<float>(count - 1), part = (at - std::floor(at)) * juce::MathConstants<float>::halfPi;
        const auto low = static_cast<size_t>(at);
        if (part < 0.001f || low + 1 >= count) return {of(juce::jmin(low, count - 1), 1)};
        return {of(low, std::cos(part)), of(low + 1, std::sin(part))};
    }
    std::vector<Sounding> out;
    for (size_t i = 0; i < count; ++i) out.push_back(of(i, 1));
    return out;
}

/** Um número qualquer, sempre o mesmo para a mesma nota: exportar dá o mesmo resultado que tocar. */
static juce::uint32 diceOf(const zest::Note& n) {
    auto seed = static_cast<juce::uint32>(juce::roundToInt(n.start * 100)) * 2654435761u + static_cast<juce::uint32>(n.key) * 40503u;
    seed ^= seed >> 13;
    return seed * 1274126177u;
}

/** As notas de uma camada tocam nos canais dela, com os níveis dela. */
static void layers(const Project& project, std::vector<zest::Note>& notes) {
    std::vector<size_t> written;
    for (size_t i = 0; i < notes.size(); ++i)
        if (project.channels[static_cast<size_t>(notes[i].channel)].isLayer()) written.push_back(i);
    std::stable_sort(written.begin(), written.end(), [&](size_t a, size_t b) { return notes[a].start < notes[b].start; });
    std::vector<juce::uint32> turns(project.channels.size(), 0);
    for (const size_t i : written) {
        const auto note = notes[i];
        const auto& c = project.channels[static_cast<size_t>(note.channel)].config;
        for (const auto& s : project.soundings(note.channel, note.key, turns[static_cast<size_t>(note.channel)]++, diceOf(note) >> 8)) {
            auto copy = note;
            copy.channel = s.channel;
            copy.key = s.key;
            copy.velocity = juce::jlimit(0.0f, 1.0f, note.velocity * s.gain);
            copy.fine += s.fine;
            copy.pan = juce::jlimit(-1.0f, 1.0f, note.pan + c.pan + c.panOffset);
            copy.modX = juce::jlimit(-1.0f, 1.0f, note.modX + c.xOffset);
            copy.modY = juce::jlimit(-1.0f, 1.0f, note.modY + c.yOffset);
            notes.push_back(copy);
        }
    }
    if (!written.empty()) // a camada mesma não tem som
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const zest::Note& n) { return project.channels[static_cast<size_t>(n.channel)].isLayer(); }), notes.end());
}

constexpr size_t kMostPlayed = 65536; // quantas notas um pattern pode ter depois dos efeitos de nota

void expandRepeats(std::vector<zest::Note>& notes, float end) {
    // várias curtas, uma atrás da outra; a última fica do tamanho que sobrar
    const size_t before = notes.size();
    for (size_t i = 0; i < before; ++i) {
        const float each = notes[i].repeat, whole = notes[i].length;
        notes[i].repeat = 0;
        if (each < 0.01f || each > whole - 0.01f) continue;
        notes[i].length = each;
        for (int k = 1; notes.size() < kMostPlayed; ++k) {
            auto extra = notes[i];
            const float at = each * static_cast<float>(k);
            extra.start += at;
            extra.length = juce::jmin(each, whole - at);
            if (extra.length < 0.01f || extra.start >= end) break;
            notes.push_back(extra);
        }
    }
}

/** O que cada canal faz com as notas antes de elas tocarem; o arpejo e o eco ficam com o motor. */
static void noteEffects(const Project& project, std::vector<zest::Note>& notes, float length) {
    layers(project, notes);
    expandRepeats(notes, length);
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) {
        const auto& channel = project.channels[static_cast<size_t>(c)];
        const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, channel.chord)];
        if (chord.notes == 0 && channel.random <= 0 && channel.scaleLock < 0) continue;
        std::vector<zest::Note> mine, others;
        for (const auto& n : notes) (n.channel == c ? mine : others).push_back(n);
        const size_t written = mine.size();
        for (size_t i = 0; i < written; ++i)
            for (int k = 0; k < chord.notes && mine.size() < kMostPlayed; ++k) {
                auto extra = mine[i];
                extra.key = juce::jmin(127, extra.key + chord.intervals[k]);
                mine.push_back(extra);
            }
        for (auto& n : mine) {
            if (channel.random > 0) {
                const float roll = static_cast<float>(diceOf(n) >> 8 & 0xffff) / 65535.0f;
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
// a ordem é gravada nos arquivos; depois destes vêm os de commonParams()
constexpr zest::ChannelField kChannelParams[] = {
    fields::own<&zest::Channel::attack>, fields::own<&zest::Channel::decay>, fields::own<&zest::Channel::sustain>,
    fields::own<&zest::Channel::release>, fields::own<&zest::Channel::cutoff>, fields::own<&zest::Channel::resonance>,
    fields::own<&zest::Channel::detune>, fields::own<&zest::Channel::unison>, fields::own<&zest::Channel::noise>,
    fields::own<&zest::Channel::filterEnvelope>, fields::own<&zest::Channel::lfoRate>, fields::own<&zest::Channel::lfoDepth>,
    fields::own<&zest::Channel::shape>, fields::own<&zest::Channel::ratio>, fields::own<&zest::Channel::amount>,
    fields::own<&zest::Channel::damping>, fields::own<&zest::Channel::drive>, fields::own<&zest::Channel::length>,
    fields::own<&zest::Channel::h2>, fields::own<&zest::Channel::h3>, fields::own<&zest::Channel::h4>, fields::own<&zest::Channel::h6>,
    fields::own<&zest::Channel::sampleCutoff>, fields::own<&zest::Channel::grainSize>, fields::own<&zest::Channel::grainPosition>,
    fields::own<&zest::Channel::grainScan>};
constexpr int kOwnParams = static_cast<int>(std::size(kChannelParams));
}

zest::ChannelField channelParamField(int index) {
    if (index < 0) return nullptr;
    if (index < kOwnParams) return kChannelParams[index];
    const auto& common = commonParams();
    return index - kOwnParams < static_cast<int>(common.size()) ? common[static_cast<size_t>(index - kOwnParams)].field : nullptr;
}

int channelParamIndex(zest::ChannelField field) {
    for (int i = 0; i < kOwnParams; ++i)
        if (kChannelParams[i] == field) return i;
    const auto& common = commonParams();
    for (size_t i = 0; i < common.size(); ++i)
        if (common[i].field == field) return kOwnParams + static_cast<int>(i);
    return -1;
}

const Param* paramOf(const zest::Channel& c, zest::ChannelField field) {
    for (const auto& p : instrumentParams())
        if (p.field == field && belongs(p, c)) return &p;
    for (const auto& p : commonParams())
        if (p.field == field) return &p;
    return nullptr;
}

const AutomationLane* Project::laneWithId(int id) const {
    for (const auto& lane : automation)
        if (lane.id == id && id > 0) return &lane;
    return nullptr;
}

bool Project::addAutomationBlock(size_t index) {
    if (index >= automation.size() || clips.size() >= kMaxClips) return false;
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

bool Project::rangeOf(const AutomationLane& lane, float& low, float& high) const {
    low = 0;
    high = 1;
    if (lane.slot == kNoSlot) return true;
    if (lane.param < 0) return false;
    if (lane.slot == kInstrumentSlot) {
        if (lane.insert < 0 || lane.insert >= static_cast<int>(channels.size())) return false;
        if (lane.param == 1) low = -1;
        if (lane.param < 2) return true;
        const auto field = channelParamField(lane.param - 2);
        const auto* known = field == nullptr ? nullptr : paramOf(channels[static_cast<size_t>(lane.insert)].config, field);
        if (known == nullptr) return false;
        low = known->low;
        high = known->high;
        return true;
    }
    if (lane.insert < 0 || lane.insert >= zest::kInserts) return false;
    if (lane.slot == 0) {
        low = lane.param == 0 ? 0.0f : -1.0f;
        high = lane.param == 0 ? kMaxVolume : 1.0f;
        return lane.param < 2;
    }
    for (const auto& slot : inserts[static_cast<size_t>(lane.insert)].slots) {
        if (slot.id != lane.slot) continue;
        const auto& about = zest::effectInfo(slot.type);
        if (lane.param >= about.count) return false;
        low = about.params[lane.param].min;
        high = about.params[lane.param].max;
        return true;
    }
    return false;
}

void Project::retarget(AutomationLane& lane, const AutomationLane::Control& to) const {
    float low = 0, high = 1, from = 0, until = 1;
    rangeOf(lane, low, high);
    lane.aimAt(to);
    if (!rangeOf(lane, from, until) || !(high > low)) return;
    const auto convert = [&](float v) { return from + (until - from) * juce::jlimit(0.0f, 1.0f, (v - low) / (high - low)); };
    for (auto& p : lane.points) p.value = convert(p.value);
    lane.low = convert(lane.low);
    lane.high = convert(lane.high);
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
            a.rest = valueIn(channel.config, a.field);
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
                channels[static_cast<size_t>(l.channel)].config.volume = zest::volumeGain(juce::jlimit(0.0f, 1.0f, in(0, 1)));
                return true;
            case MidiLink::ChannelPan:
                if (!isChannel) return false;
                channels[static_cast<size_t>(l.channel)].config.pan = juce::jlimit(-1.0f, 1.0f, in(-1, 1));
                return true;
            case MidiLink::ChannelParam: {
                const auto field = channelParamField(l.extra);
                if (!isChannel || field == nullptr || juce::exactlyEqual(l.low, l.high)) return false;
                field(channels[static_cast<size_t>(l.channel)].config) = in(0, 1);
                return true;
            }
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
            return valueIn(c, field);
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

/** Os lugares da música em que uma linha toca. Falso se não toca em nenhum. */
static bool windowsOf(const Project& project, const AutomationLane& lane, std::vector<zest::AutomationWindow>& out) {
    if (lane.id <= 0) return true; // desenhada na janela Automação: vale na música toda
    for (const auto& c : project.clips)
        if (c.automation == lane.id && !project.silent(c)) out.push_back({c.start, c.length, c.skip});
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    return !out.empty();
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
        if (project.channels[static_cast<size_t>(n.channel)].mainPitch) n.key = project.soundingKey(n.key);
    }
    for (const auto& lane : project.automation) {
        zest::Automation a;
        if (lane.modulator != zest::Modulator::None && project.aim(lane, a)) s.automation.push_back(std::move(a));
    }
    return s;
}

std::vector<Project::Edges> Project::edges() const {
    struct Piece {
        size_t clip;
        double start, end;
    };
    std::vector<Edges> out(clips.size());
    std::map<int, std::vector<Piece>> tracksWithSound;
    for (size_t i = 0; i < clips.size(); ++i) {
        const auto& c = clips[i];
        if (!c.isAudio()) continue;
        out[i] = {c.in.seconds, c.out.seconds};
        const double start = secondsAt(c.start, Mode::Song);
        if (!c.muted) tracksWithSound[c.track].push_back({i, start, start + clipSeconds(c)});
    }
    for (auto& [track, pieces] : tracksWithSound) {
        std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.start < b.start; });
        for (size_t a = 0; a < pieces.size(); ++a)
            for (size_t b = a + 1; b < pieces.size() && pieces[b].start < pieces[a].end + 0.001; ++b) {
                const auto &first = clips[pieces[a].clip], &second = clips[pieces[b].clip];
                auto &leaving = out[pieces[a].clip], &entering = out[pieces[b].clip];
                const double overlap = pieces[a].end - pieces[b].start;
                if (std::abs(overlap) < 0.001) { // encostados: o segundo pode ser a continuação do primeiro
                    const auto &early = first.reverse ? second : first, &late = first.reverse ? first : second;
                    if (first.channel == second.channel && first.reverse == second.reverse && std::abs(early.offset + early.duration - late.offset) < 0.002)
                        leaving.goesOn = entering.comesFrom = true;
                    continue;
                }
                // só quando o segundo começa no meio do primeiro e termina depois dele
                if (!autoCrossfade || !(pieces[b].start > pieces[a].start) || pieces[b].end <= pieces[a].end) continue;
                if (!first.out.manual) leaving.out = juce::jmax(leaving.out, overlap);
                if (!second.in.manual) entering.in = juce::jmax(entering.in, overlap);
            }
    }
    return out;
}

/** O que os marcadores mudam no caminho da música. */
static void route(const Project& project, zest::Sequence& s) {
    s.restart = project.songStart();
    const auto& markers = project.markers;
    for (size_t i = 0; i < markers.size(); ++i) {
        const auto& m = markers[i];
        const bool last = i + 1 >= markers.size();
        if (m.kind == Marker::Loop) s.restart = m.step, s.length = juce::jmax(s.length, m.step);
        if (m.kind == Marker::MarkerPause && (i == 0 || markers[i - 1].kind != Marker::MarkerLoop)) s.jumps.push_back({m.step, -1});
        if (m.kind == Marker::MarkerLoop && !last) s.jumps.push_back({markers[i + 1].step, m.step});
        if (m.kind == Marker::MarkerSkip && !last) s.jumps.push_back({m.step, markers[i + 1].step});
    }
    std::stable_sort(s.jumps.begin(), s.jumps.end(), [](const zest::Jump& a, const zest::Jump& b) { return a.at < b.at; });
}

float Project::songStart() const {
    for (const auto& m : markers)
        if (m.kind == Marker::Start) return m.step;
    return 0;
}

std::vector<zest::Note> cutNotes(const std::vector<zest::Note>& notes, float skip, float length, bool cut) {
    std::vector<zest::Note> out;
    for (auto n : notes) {
        n.start -= skip;
        if (n.start > length - 0.001f) continue;
        if (n.start < -0.001f) { // começou antes do bloco
            if (!cut || n.start + n.length < 0.01f) continue;
            n.length += n.start;
            n.start = 0;
        }
        n.length = juce::jmin(n.length, length - n.start);
        out.push_back(n);
    }
    return out;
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
    s.meters = metersOf(markers);
    if (loopOn) {
        s.loopStart = loopStart;
        s.loopEnd = loopEnd;
        s.length = juce::jmax(s.length, loopEnd);
    }
    route(*this, s);
    for (const auto& lane : automation) {
        std::vector<zest::AutomationWindow> windows;
        if (lane.modulator != zest::Modulator::None || lane.points.empty() || !windowsOf(*this, lane, windows)) continue; // os moduladores entram em finish()
        const auto play = [&](const AutomationLane& line) {
            zest::Automation a;
            if (!aim(line, a)) return;
            a.points = line.points;
            a.windows = windows;
            s.automation.push_back(std::move(a));
        };
        play(lane);
        for (const auto& other : lane.others) {
            auto line = lane;
            retarget(line, other);
            play(line);
        }
    }
    const auto fades = edges();
    const auto fade = [](const ClipFade& f, double seconds, bool joined) {
        return zest::Fade{seconds, f.curve, f.tension, f.declick == ClipFade::On || (f.declick == ClipFade::Automatic && !joined)};
    };
    std::map<int, std::vector<zest::Note>> played;
    for (size_t i = 0; i < clips.size(); ++i) {
        const auto& clip = clips[i];
        if (clip.isAutomation() || silent(clip)) continue;
        if (clip.isAudio()) {
            if (clip.channel >= static_cast<int>(channels.size())) continue;
            const auto& sample = channels[static_cast<size_t>(clip.channel)].sample;
            if (sample == nullptr) continue;
            zest::AudioRegion region{clip.channel, clip.start, clip.offset, clipSeconds(clip), sample};
            region.in = fade(clip.in, fades[i].in, fades[i].comesFrom);
            region.out = fade(clip.out, fades[i].out, fades[i].goesOn);
            region.gain = clip.gain;
            region.pan = clip.pan;
            region.pitch = clip.pitch;
            region.reverse = clip.reverse;
            region.speed = clipSpeed(clip);
            region.warp = clip.warp;
            s.audio.push_back(std::move(region));
            continue;
        }
        const auto [notes, fresh] = played.try_emplace(clip.pattern);
        if (fresh) notes->second = playedNotes(patterns[static_cast<size_t>(clip.pattern)]);
        for (auto n : cutNotes(notes->second, clip.skip, clip.length, playCut)) {
            n.start += clip.start;
            s.notes.push_back(n);
        }
    }
    return finish(*this, std::move(s));
}

std::vector<zest::Note> Project::afterEffects(const zest::Sequence& sequence) const {
    const auto changes = [this](const zest::Note& n) {
        const auto& c = channels[static_cast<size_t>(n.channel)].config;
        return c.arp.direction != zest::Arpeggio::Off || c.echo.feedback > 0 || c.gate < zest::kLongestNote;
    };
    std::vector<zest::Note> out;
    auto part = std::make_unique<zest::Sequence>();
    for (const auto& n : sequence.notes) (changes(n) ? part->notes : out).push_back(n);
    if (part->notes.empty()) return out;
    // um motor mudo e com poucas amostras por segundo, só para contar o que tocaria
    constexpr int kRate = 8000;
    const auto engine = std::make_unique<zest::Engine>(static_cast<float>(kRate));
    for (size_t c = 0; c < channels.size(); ++c) {
        auto config = channels[c].config;
        config.type = zest::Instrument::Kick;
        config.volume = config.shift = 0;
        config.insert = 0;
        engine->setChannel(static_cast<int>(c), config);
    }
    engine->onNote = [&out](const zest::Note& n) { out.push_back(n); };
    part->length = sequence.length;
    part->tempo = sequence.tempo;
    const auto frames = static_cast<juce::int64>(zest::secondsAt(tempo, sequence.tempo, sequence.length) * kRate) - 2;
    engine->setTempo(tempo);
    engine->setSequence(std::move(part));
    engine->play();
    float left[256], right[256];
    for (juce::int64 at = 0; at < frames; at += 256) engine->process(left, right, static_cast<int>(juce::jmin<juce::int64>(256, frames - at)));
    std::stable_sort(out.begin(), out.end(), [](const zest::Note& a, const zest::Note& b) { return a.start < b.start; });
    return out;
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

/** [início, duração, canal, tecla, velocity, silenciada?] */
bool readNotes(const juce::var& data, int channels, std::vector<zest::Note>& out) {
    if (!data.isArray() || data.size() > 8192 || channels < 1) return false;
    for (int i = 0; i < data.size(); ++i) {
        const auto n = data[i];
        if (!n.isArray() || n.size() < 5) return false;
        zest::Note note{number(n[0], 0, kMaxSteps - 0.25f), number(n[1], 0.05f, kMaxSteps),
                        juce::jlimit(0, channels - 1, static_cast<int>(n[2])),
                        juce::jlimit(0, 127, static_cast<int>(n[3])), number(n[4], 0, 1),
                        n.size() > 5 && static_cast<bool>(n[5])};
        if (n.size() >= 9) {
            note.pan = number(n[6], -1, 1);
            note.chance = number(n[7], 0, 1);
            if (const int times = juce::jlimit(1, 8, static_cast<int>(n[8])); times > 1) note.repeat = note.length / static_cast<float>(times); // até a versão 12
        }
        if (n.size() >= 12) {
            note.fine = number(n[9], -zest::kMostFine, zest::kMostFine);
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
        if (n.size() >= 17) note.repeat = number(n[16], 0, 64);
        out.push_back(note);
    }
    return true;
}

juce::Array<juce::var> noteState(const zest::Note& n, bool step) {
    juce::Array<juce::var> item{n.start, n.length, n.channel, n.key, n.velocity, n.muted};
    const bool repeats = n.repeat > 0, shaped = repeats || std::abs(n.release - 0.5f) > 0 || std::abs(n.modX) > 0 || std::abs(n.modY) > 0 || n.slide || n.porta || step;
    const bool more = shaped || std::abs(n.fine) > 0 || n.group != 0 || n.colour != 0;
    if (more || std::abs(n.pan) > 0 || n.chance < 1) item.addArray(juce::Array<juce::var>{n.pan, n.chance, 1});
    if (more) item.addArray(juce::Array<juce::var>{n.fine, n.group, n.colour});
    if (shaped) item.addArray(juce::Array<juce::var>{n.release, n.modX, n.modY, (n.slide ? 1 : 0) | (n.porta ? 2 : 0) | (n.step ? 4 : 0)});
    if (repeats) item.add(n.repeat);
    return item;
}

juce::var channelState(const ChannelData& c) {
    auto* o = new juce::DynamicObject();
    const juce::var state(o);
    o->setProperty("name", c.name);
    o->setProperty("type", typeKey(c.config.type));
    if (c.preset.isNotEmpty()) o->setProperty("preset", c.preset);
    if (c.config.type == zest::Instrument::External) {
        o->setProperty("plugin", c.plugin);
        o->setProperty("pluginName", c.pluginName);
        o->setProperty("pluginState", c.pluginState);
    }
    if (c.colour != 0) o->setProperty("colour", "#" + juce::String::toHexString(static_cast<int>(c.colour & 0xffffff)).paddedLeft('0', 6));
    o->setProperty("detune", c.config.detune);
    o->setProperty("ratio", c.config.ratio);
    o->setProperty("amount", c.config.amount);
    o->setProperty("damping", c.config.damping);
    o->setProperty("drive", c.config.drive);
    o->setProperty("length", c.config.length);
    if (const auto& sound = c.source(); sound != nullptr) {
        auto* sample = new juce::DynamicObject();
        sample->setProperty("name", c.sampleName);
        if (c.file.path.isNotEmpty()) sample->setProperty("path", c.file.path);
        if (c.file.bits > 0) sample->setProperty("bits", c.file.bits);
        const auto list = [&](const char* key, const std::vector<float>& marks) {
            juce::Array<juce::var> out;
            for (const float m : marks) out.add(m);
            if (!out.isEmpty()) sample->setProperty(key, out);
        };
        list("regions", c.file.regions);
        list("markers", c.file.markers);
        if (c.keepOnDisk && juce::File::isAbsolutePath(c.file.path) && juce::File(c.file.path).existsAsFile()) {
            sample->setProperty("onDisk", true);
        } else {
            const auto encoded = encodeSample(sound);
            if (encoded.isEmpty()) return {};
            sample->setProperty("flac", encoded);
        }
        auto* prep = new juce::DynamicObject();
        const juce::var changes(prep);
        preparationOf(c.prep, [&](const char* key, const auto& value, const auto& standard, float, float) { writeSetting(*prep, key, value, standard); });
        if (prep->getProperties().size() > 0) sample->setProperty("prepare", changes);
        if (!c.resample) sample->setProperty("resample", false);
        if (!c.useRegions) sample->setProperty("useRegions", false);
        if (c.useMarkers) sample->setProperty("useMarkers", true);
        o->setProperty("sample", juce::var(sample));
    }
    o->setProperty("muted", c.muted);
    if (c.group.isNotEmpty()) o->setProperty("group", c.group);
    if (c.zipped) o->setProperty("zipped", true);
    if (c.lockMute) o->setProperty("lockMute", true);
    if (c.clip) o->setProperty("clip", true);
    const auto standard = standardConfig(c.config.type);
    choicesOf(c.config, standard, [o](const juce::String& key, const auto& value, const auto& usual, int) { writeSetting(*o, key, value, usual); });
    juce::Array<juce::var> knobs; // os botões da janela do canal que saíram do lugar: [número, valor]
    for (const auto& p : commonParams()) {
        const int index = channelParamIndex(p.field);
        if (const float value = valueIn(c.config, p.field); index >= kOwnParams && !juce::exactlyEqual(value, valueIn(standard, p.field)))
            knobs.add(juce::Array<juce::var>{index, value});
    }
    if (!knobs.isEmpty()) o->setProperty("knobs", knobs);
    if (c.pitchRange != 2) o->setProperty("pitchRange", c.pitchRange);
    if (!c.mainPitch) o->setProperty("mainPitch", false);
    if (c.swingMix < 1) o->setProperty("swingMix", c.swingMix);
    if (c.swingCut) o->setProperty("swingCut", true);
    if (c.receive.isNotEmpty()) o->setProperty("receive", c.receive);
    if (!c.keyNames.empty()) {
        juce::Array<juce::var> names;
        for (const auto& [key, name] : c.keyNames) names.add(juce::Array<juce::var>{key, name});
        o->setProperty("keyNames", names);
    }
    if (c.chord != 0) o->setProperty("chord", c.chord);
    if (c.scaleLock >= 0) o->setProperty("scaleLock", c.scaleLock);
    if (c.random > 0) o->setProperty("random", c.random);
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
    o->setProperty("sampleCutoff", c.config.sampleCutoff);
    if (c.config.type == zest::Instrument::Synth) {
        o->setProperty("unison", c.config.unison);
        o->setProperty("noise", c.config.noise);
        o->setProperty("shape", c.config.shape);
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
        juce::Array<juce::var> zones;
        for (int i = 0; i < c.config.zones; ++i)
            zones.add(juce::var(juce::Array<juce::var>{c.config.zoneStart[i], c.config.zoneRoot[i]}));
        if (!zones.isEmpty()) o->setProperty("zones", zones);
        juce::Array<juce::var> slices;
        for (int i = 0; i < c.config.slices; ++i) slices.add(c.config.slice[i]);
        if (!slices.isEmpty()) o->setProperty("slices", slices);
    }
    return state;
}

namespace {
/** Só o que não está no padrão vai para o arquivo. */
struct Differences {
    juce::DynamicObject* object = new juce::DynamicObject();
    juce::var state{object};
    void number(const char* key, double value, double usual) {
        if (!juce::exactlyEqual(value, usual)) object->setProperty(key, value);
    }
    void whole(const char* key, juce::int64 value, juce::int64 usual) {
        if (value != usual) object->setProperty(key, value);
    }
    void flag(const char* key, bool value) {
        if (value) object->setProperty(key, true);
    }
    void list(const char* key, const juce::Array<juce::var>& value) {
        if (!value.isEmpty()) object->setProperty(key, value);
    }
};

juce::var clipState(const Clip& c) {
    Differences d;
    d.object->setProperty(c.isAudio() ? "channel" : c.isAutomation() ? "automation" : "pattern", sourceOf(c).index);
    d.object->setProperty("track", c.track);
    d.object->setProperty("start", c.start);
    d.flag("muted", c.muted);
    d.whole("group", c.group, 0);
    if (!c.isAudio()) {
        d.object->setProperty("length", c.length);
        d.number("skip", c.skip, 0);
        return d.state;
    }
    d.number("offset", c.offset, 0);
    d.object->setProperty("duration", c.duration);
    const auto edge = [&d](const char* key, const ClipFade& f) {
        const ClipFade usual;
        if (f.seconds > 0 || f.manual || f.curve != usual.curve || std::abs(f.tension) > 0 || f.declick != usual.declick)
            d.object->setProperty(key, juce::Array<juce::var>{f.seconds, f.manual, static_cast<int>(f.curve), f.tension, f.declick});
    };
    edge("in", c.in);
    edge("out", c.out);
    d.number("gain", c.gain, 1);
    d.number("pan", c.pan, 0);
    d.number("pitch", c.pitch, 0);
    d.flag("reverse", c.reverse);
    d.number("stretch", c.stretch, 1);
    d.number("bpm", c.sourceBpm, 0);
    juce::Array<juce::var> points;
    for (const auto& w : c.warp) points.addArray(juce::Array<juce::var>{w.to, w.from});
    d.list("warp", points);
    d.whole("take", c.take, 0);
    return d.state;
}

juce::var trackState(int index, const TrackInfo& t, bool muted) {
    Differences d;
    if (t.name.isNotEmpty()) d.object->setProperty("name", t.name);
    d.whole("colour", t.colour, 0);
    d.flag("grouped", t.grouped);
    d.flag("collapsed", t.collapsed);
    d.flag("lockMute", t.lockMute);
    d.flag("ghosts", t.ghosts);
    d.number("size", t.size, 1);
    d.number("height", t.height, 0);
    if (t.content.kind != ClipSource::Nothing) d.object->setProperty("content", juce::Array<juce::var>{t.content.kind, t.content.index});
    if (t.mode != TrackInfo::Free) d.object->setProperty("mode", juce::Array<juce::var>{t.mode, t.target});
    d.flag("muted", muted);
    if (d.object->getProperties().isEmpty()) return {};
    d.object->setProperty("at", index);
    return d.state;
}

juce::var arrangementState(const Arrangement& a) {
    Differences d;
    if (a.versionName.isNotEmpty()) d.object->setProperty("name", a.versionName);
    juce::Array<juce::var> clips, tempo, tracks;
    for (const auto& c : a.clips) clips.add(clipState(c));
    for (const auto& c : a.tempoChanges) {
        juce::Array<juce::var> item{c.step, c.bpm};
        if (c.ramp) item.add(true);
        tempo.add(item);
    }
    for (int t = 0; t < kTracks; ++t)
        if (auto track = trackState(t, a.tracks[static_cast<size_t>(t)], a.mutedTracks[static_cast<size_t>(t)]); track.isObject()) tracks.add(track);
    d.list("clips", clips);
    d.list("markers", writeMarkers(a.markers));
    d.list("tempoMap", tempo);
    d.list("tracks", tracks);
    if (a.loopOn || a.loopEnd > 0) d.object->setProperty("loop", juce::Array<juce::var>{a.loopOn, a.loopStart, a.loopEnd});
    return d.state;
}
} // namespace

juce::Result Project::save(const juce::File& file) const {
    juce::Array<juce::var> channelList, patternList, insertList;
    for (const auto& c : channels) {
        const auto state = channelState(c);
        // melhor não salvar do que gravar um projeto que depois não abre
        if (!state.isObject())
            return juce::Result::fail(juce::String::fromUTF8("Não foi possível guardar o sample do canal \"") + c.name
                                      + juce::String::fromUTF8("\". O projeto não foi salvo."));
        auto* o = state.getDynamicObject();
        if (c.isLayer()) { // no arquivo, pela posição de cada canal
            juce::Array<juce::var> children;
            for (size_t k = 0; k < channels.size(); ++k)
                if (std::find(c.layer.begin(), c.layer.end(), channels[k].id) != c.layer.end()) children.add(static_cast<int>(k));
            o->setProperty("layer", children);
            if (c.layering.mode != Layering::All) o->setProperty("layerMode", c.layering.mode);
            if (c.layering.fade > 0) o->setProperty("layerFade", c.layering.fade);
        }
        channelList.add(state);
    }
    for (const auto& p : patterns) {
        juce::Array<juce::var> notes;
        for (const auto& n : p.notes) {
            auto plain = n; // que é um passo quase sempre se vê pelo tamanho e pela tecla
            plain.step = false;
            notes.add(noteState(n, n.step && !isStep(plain)));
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
        if (!p.markers.empty()) o->setProperty("markers", writeMarkers(p.markers));
        patternList.add(juce::var(o));
    }
    int used = strips; // os que o mixer mostra, e qualquer outro que ainda receba som
    for (const auto& c : channels) used = juce::jmax(used, c.config.insert);
    for (int i = 0; i <= juce::jmin(used, zest::kInserts - 1); ++i) {
        const auto& insert = inserts[static_cast<size_t>(i)];
        juce::Array<juce::var> slots;
        for (const auto& slot : insert.slots) {
            const auto& about = zest::effectInfo(slot.type);
            auto* params = new juce::DynamicObject();
            for (int p = 0; p < about.count; ++p) params->setProperty(about.params[p].key, slot.params[static_cast<size_t>(p)]);
            auto* o = new juce::DynamicObject();
            o->setProperty("type", about.key);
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
    auto* root = new juce::DynamicObject();
    root->setProperty("format", "zest-native");
    root->setProperty("version", kFileVersion);
    root->setProperty("strips", strips);
    juce::Array<juce::var> laneList;
    constexpr int kNowhere = -9;
    const auto placeOf = [this](const AutomationLane::Control& c) { // o id do plugin muda a cada abertura; a posição não
        if (c.slot <= 0) return c.slot == 0 ? -1 : c.slot == kInstrumentSlot ? -2 : -3;
        const auto& slots = inserts[static_cast<size_t>(c.insert)].slots;
        for (size_t i = 0; i < slots.size(); ++i)
            if (slots[i].id == c.slot) return static_cast<int>(i);
        return kNowhere;
    };
    for (const auto& lane : automation) {
        const int position = placeOf(lane.control());
        if (position == kNowhere) continue;
        juce::Array<juce::var> points;
        for (const auto& p : lane.points) {
            juce::Array<juce::var> point{p.step, p.value};
            if (!juce::exactlyEqual(p.curve, 0.0f) || p.bend != zest::Bend::Single) point.add(p.curve);
            if (p.bend != zest::Bend::Single) point.add(static_cast<int>(p.bend));
            points.add(point);
        }
        juce::Array<juce::var> item{lane.insert, position, lane.param, juce::var(points)};
        if (lane.id > 0 || lane.modulator != zest::Modulator::None)
            item.add(juce::Array<juce::var>{lane.id, static_cast<int>(lane.modulator), lane.period, lane.low, lane.high, lane.source, lane.name,
                                            static_cast<juce::int64>(lane.colour)});
        for (const auto& c : lane.others)
            if (const int where = placeOf(c); where != kNowhere && lane.id > 0) item.add(juce::Array<juce::var>{c.insert, where, c.param});
        laneList.add(item);
    }
    root->setProperty("automation", laneList);
    root->setProperty("meter", juce::Array<juce::var>{meter.numerator, meter.denominator});
    juce::Array<juce::var> versions;
    for (int i = 0; i < static_cast<int>(arrangements.size()); ++i) versions.add(arrangementState(arrangement(i)));
    root->setProperty("arrangements", versions);
    root->setProperty("currentArrangement", currentArrangement);
    if (!autoCrossfade) root->setProperty("autoCrossfade", false);
    if (!playCut) root->setProperty("playCut", false);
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

/** O áudio de um canal e o que foi feito com ele. Falso se não deu para ler. */
static bool readSound(const juce::var& data, ChannelData& channel, float tempo) {
    channel.file.path = data.getProperty("path", {}).toString().substring(0, 4096);
    channel.file.bits = juce::jlimit(0, 64, static_cast<int>(data.getProperty("bits", 0)));
    for (const auto& [key, list] : {std::pair<const char*, std::vector<float>*>{"regions", &channel.file.regions}, {"markers", &channel.file.markers}})
        if (const auto* marks = data.getProperty(key, {}).getArray())
            for (int i = 0; i < juce::jmin(256, marks->size()); ++i) list->push_back(number((*marks)[i], 0, 1));
    const auto prepare = data.getProperty("prepare", {});
    preparationOf(channel.prep, [&](const char* key, auto& value, const auto&, float low, float high) { readSetting(prepare, key, value, low, high); });
    channel.resample = static_cast<bool>(data.getProperty("resample", true));
    channel.useRegions = static_cast<bool>(data.getProperty("useRegions", true));
    channel.useMarkers = static_cast<bool>(data.getProperty("useMarkers", false));
    channel.keepOnDisk = static_cast<bool>(data.getProperty("onDisk", false));
    std::shared_ptr<const zest::SampleData> sound;
    if (!channel.keepOnDisk) sound = decodeSample(data.getProperty("flac", {}).toString());
    else if (juce::File::isAbsolutePath(channel.file.path)) loadSample(juce::File(channel.file.path), sound, kMaxClipSeconds);
    if (sound == nullptr) return false;
    setSound(channel, std::move(sound), tempo);
    return true;
}

/** Segundos de um envelope antigo na posição do botão novo. */
static float knobOf(float seconds) { return zest::stepsKnob(seconds * zest::kFreeSteps); }

/** Até a versão 11, o arpejo, o eco e o corte tinham menos ajustes, e o sampler tinha o envelope próprio. */
static void modernise(ChannelData& channel, const juce::var& c, int cutGroup) {
    auto& k = channel.config;
    if (static_cast<bool>(c.getProperty("cut", false))) k.cutGroup = k.cutBy = juce::jmin(99, cutGroup);
    if (const float step = property(c, "arp", 0, 0, 16); step > 0) {
        k.arp.direction = zest::Arpeggio::Up;
        k.arp.chord = zest::Arpeggio::Auto;
        k.arp.time = juce::jlimit(0.125f, zest::kLongestNote, step);
    }
    if (const int times = juce::roundToInt(property(c, "echo", 0, 0, 8)); times > 0) {
        k.echo.count = times;
        k.echo.feedback = 0.65f;
        k.echo.time = property(c, "echoStep", 2, 0.25f, 8);
    }
    const int mode = juce::roundToInt(property(c, "sampleMode", 0, 0, 4));
    if (k.type != zest::Instrument::Sampler) return;
    k.loopOn = mode == 2;
    if (!k.loopOn && k.loopStart <= 0 && k.loopEnd >= 1) { // nunca foi marcado
        k.loopEnd = 0;
        k.loopOn = true;
    }
    if (mode != 1 && mode != 2) return;
    auto& e = k.envelopes[static_cast<int>(zest::Target::Volume)];
    e.on = true;
    e.hold = 0;
    e.attack = knobOf(k.attack);
    e.decay = knobOf(k.decay * 2 / juce::jmax(0.05f, 1 - k.sustain));
    e.decayTension = -0.5f;
    e.sustain = k.sustain;
    e.release = knobOf(k.release);
}

/** O controle novo no lugar de um dos quatro do envelope antigo do sampler; `value` é convertido junto. */
static int envelopeParam(int param, std::initializer_list<float*> values) {
    using namespace fields;
    constexpr int kVolume = static_cast<int>(zest::Target::Volume);
    const zest::ChannelField to[] = {envelope<kVolume, &zest::Envelope::attack>, envelope<kVolume, &zest::Envelope::decay>,
                                     envelope<kVolume, &zest::Envelope::sustain>, envelope<kVolume, &zest::Envelope::release>};
    if (param != 2)
        for (float* v : values) *v = knobOf(param == 1 ? *v * 2 : *v);
    return channelParamIndex(to[param]);
}

bool readChannelState(const juce::var& c, ChannelData& channel, float tempo, int version, int cutGroup) {
    if (!c.isObject()) return false;
    const bool external = c.getProperty("type", {}).toString() == "vst3";
    channel = makeChannel(external ? zest::Instrument::External : static_cast<zest::Instrument>(readKey(c.getProperty("type", {}), kTypeKeys, 4)));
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
    channel.preset = c.getProperty("preset", {}).toString().substring(0, 128);
    const auto names = c.getProperty("keyNames", {});
    for (int i = 0; i < juce::jmin(128, names.size()); ++i)
        if (const auto name = names[i][1].toString().trim().substring(0, 32); name.isNotEmpty()) channel.keyNames[juce::jlimit(0, 127, static_cast<int>(names[i][0]))] = name;
    channel.chord = juce::jlimit(0, kChordTypes - 1, static_cast<int>(c.getProperty("chord", 0)));
    channel.scaleLock = juce::roundToInt(property(c, "scaleLock", -1, -1, 23));
    channel.random = property(c, "random", 0, 0, 1);
    auto& k = channel.config;
    k.volume = property(c, "volume", 0.8f, 0, 1);
    k.pan = property(c, "pan", 0, -1, 1);
    k.insert = juce::jlimit(0, zest::kInserts - 1, static_cast<int>(c.getProperty("insert", 0)));
    k.tune = property(c, "tune", 0, -48, 48);
    readInstrument(c, k, "resonance");
    choicesOf(k, k, [&c](const juce::String& key, auto& value, const auto&, int most) { readSetting(c, key, value, 0, static_cast<float>(most)); });
    if (const auto* knobs = c.getProperty("knobs", {}).getArray())
        for (const auto& knob : *knobs)
            if (knob.isArray() && knob.size() == 2)
                if (const auto field = channelParamField(static_cast<int>(knob[0])); field != nullptr)
                    if (const auto* p = paramOf(k, field)) field(k) = number(knob[1], p->low, p->high);
    channel.pitchRange = juce::jlimit(1, 48, static_cast<int>(c.getProperty("pitchRange", 2)));
    channel.mainPitch = static_cast<bool>(c.getProperty("mainPitch", true));
    if (version < 12) modernise(channel, c, cutGroup);
    if (const auto sample = c.getProperty("sample", {}); sample.isObject()) {
        channel.sampleName = sample.getProperty("name", {}).toString().substring(0, 128);
        if (!readSound(sample, channel, tempo) && !static_cast<bool>(sample.getProperty("onDisk", false))) return false;
    }
    return true;
}

namespace {
/** O bloco deste item, que aponta para algo do projeto; nada, se ele não serve. */
std::optional<Clip> readClip(const juce::var& c, const Project& project) {
    Clip clip;
    clip.track = static_cast<int>(c.getProperty("track", -1));
    if (clip.track < 0 || clip.track >= kTracks) return {};
    clip.start = property(c, "start", 0, 0, kMaxSongSteps - 1);
    clip.muted = static_cast<bool>(c.getProperty("muted", false));
    clip.group = juce::jlimit(0, 1 << 24, static_cast<int>(c.getProperty("group", 0)));
    if (!c.hasProperty("channel")) {
        clip.automation = juce::jmax(0, static_cast<int>(c.getProperty("automation", 0)));
        clip.pattern = static_cast<int>(c.getProperty("pattern", clip.isAutomation() ? 0 : -1));
        clip.length = property(c, "length", 16, kShortest, kMaxSongSteps - clip.start);
        clip.skip = property(c, "skip", 0, 0, kMaxSongSteps);
        if (clip.pattern < 0 || clip.pattern >= static_cast<int>(project.patterns.size())) return {};
        return clip;
    }
    clip.pattern = -1;
    clip.channel = static_cast<int>(c.getProperty("channel", -1));
    if (clip.channel < 0 || clip.channel >= static_cast<int>(project.channels.size())) return {};
    const auto& channel = project.channels[static_cast<size_t>(clip.channel)];
    if (channel.sample == nullptr && !channel.keepOnDisk) return {}; // um arquivo que está em outro lugar pode voltar
    const auto seconds = [](const juce::var& v, double low) { return juce::jlimit(low, kMaxClipSeconds, static_cast<double>(v)); };
    clip.offset = seconds(c.getProperty("offset", 0), 0);
    clip.duration = seconds(c.getProperty("duration", 0), 0.001);
    const auto edge = [&](const char* key, ClipFade& f) {
        const auto v = c.getProperty(key, {});
        if (!v.isArray() || v.size() != 5) return;
        f = {seconds(v[0], 0), static_cast<bool>(v[1]), static_cast<int>(v[2]) == 0 ? zest::FadeCurve::Linear : zest::FadeCurve::Smooth, number(v[3], -1, 1),
             juce::jlimit<int>(ClipFade::Automatic, ClipFade::On, static_cast<int>(v[4]))};
    };
    edge("in", clip.in);
    edge("out", clip.out);
    clip.gain = property(c, "gain", 1, 0, kMaxClipGain);
    clip.pan = property(c, "pan", 0, -1, 1);
    clip.pitch = property(c, "pitch", 0, -48, 48);
    clip.reverse = static_cast<bool>(c.getProperty("reverse", false));
    clip.stretch = property(c, "stretch", 1, 0.05f, 20);
    clip.sourceBpm = property(c, "bpm", 0, 0, 999);
    readWarp(c.getProperty("warp", {}), clip.warp);
    clip.take = juce::jlimit(0, 100000, static_cast<int>(c.getProperty("take", 0)));
    return clip;
}

void readTempoMap(const juce::var& map, std::vector<zest::TempoChange>& out) {
    for (int i = 0; i < juce::jmin(1000, map.size()); ++i)
        if (const auto c = map[i]; c.isArray() && c.size() >= 2)
            out.push_back({number(c[0], 0, kMaxSongSteps), number(c[1], zest::kMinTempo, zest::kMaxTempo), c.size() > 2 && static_cast<bool>(c[2])});
    zest::cleanTempo(out);
}
void readLoop(const juce::var& loop, Arrangement& a) {
    if (!loop.isArray() || loop.size() != 3) return;
    a.loopStart = number(loop[1], 0, kMaxSongSteps);
    a.loopEnd = number(loop[2], 0, kMaxSongSteps);
    a.loopOn = static_cast<bool>(loop[0]) && a.loopEnd > a.loopStart;
}

/** Uma versão da música. Devolve quantos blocos não puderam ser trazidos. */
int readArrangement(const juce::var& data, const Project& project, Arrangement& a) {
    int lost = 0;
    a.versionName = data.getProperty("name", {}).toString().substring(0, 64);
    const auto clips = data.getProperty("clips", {}), tracks = data.getProperty("tracks", {});
    for (int i = 0; i < juce::jmin(static_cast<int>(kMaxClips), clips.size()); ++i)
        if (const auto clip = readClip(clips[i], project)) a.clips.push_back(*clip);
        else ++lost;
    readMarkers(data.getProperty("markers", {}), kMaxSongSteps - 1, a.markers);
    readTempoMap(data.getProperty("tempoMap", {}), a.tempoChanges);
    readLoop(data.getProperty("loop", {}), a);
    for (int i = 0; i < juce::jmin(kTracks, tracks.size()); ++i) {
        const auto item = tracks[i];
        const int at = static_cast<int>(item.getProperty("at", -1));
        if (at < 0 || at >= kTracks) continue;
        auto& t = a.tracks[static_cast<size_t>(at)];
        t.name = item.getProperty("name", {}).toString().substring(0, 64);
        t.colour = static_cast<juce::uint32>(static_cast<juce::int64>(item.getProperty("colour", 0)));
        t.grouped = at > 0 && static_cast<bool>(item.getProperty("grouped", false));
        t.collapsed = static_cast<bool>(item.getProperty("collapsed", false));
        t.lockMute = static_cast<bool>(item.getProperty("lockMute", false));
        t.ghosts = static_cast<bool>(item.getProperty("ghosts", false));
        t.size = property(item, "size", 1, 0, 30);
        t.height = property(item, "height", 0, 0, 600);
        if (const auto content = item.getProperty("content", {}); content.isArray() && content.size() == 2)
            t.content = {juce::jlimit<int>(ClipSource::Nothing, ClipSource::Next, static_cast<int>(content[0])), juce::jmax(0, static_cast<int>(content[1]))};
        if (const auto mode = item.getProperty("mode", {}); mode.isArray() && mode.size() == 2) {
            t.mode = juce::jlimit<int>(TrackInfo::Free, TrackInfo::Instrument, static_cast<int>(mode[0]));
            t.target = juce::jlimit(0, t.mode == TrackInfo::Audio ? zest::kInserts - 1 : static_cast<int>(project.channels.size()) - 1, static_cast<int>(mode[1]));
        }
        a.mutedTracks[static_cast<size_t>(at)] = static_cast<bool>(item.getProperty("muted", false));
    }
    return lost;
}

/** Um fade como era até a versão 11: a mesma curva nas duas pontas, com a de potência constante entre elas. */
ClipFade olderFade(double seconds, int curve) {
    ClipFade f{seconds, seconds > 0};
    f.curve = curve == 1 ? zest::FadeCurve::Smooth : zest::FadeCurve::Linear;
    f.tension = curve == 2 ? 0.39f : 0.0f;
    return f;
}

/** A Playlist dos arquivos até a versão 11, em que o projeto tinha uma só. Falso se o arquivo está errado. */
bool readFirstArrangement(const juce::var& data, int version, Project& next, int& lost) {
    const auto clipData = data.getProperty("clips", {}), mutedData = data.getProperty("mutedTracks", {});
    if (!clipData.isArray() || clipData.size() > 4096 || !mutedData.isArray()) return false;
    for (const auto& c : *clipData.getArray()) {
        if (!c.isArray() || c.size() < 4) return false;
        const int kind = static_cast<int>(c[0]), track = static_cast<int>(c[1]), size = c.size();
        const bool audio = version >= 9 && kind == -1 && size >= 6, automation = size == 6 && kind == -2;
        if (track < 0 || track >= kTracks) {
            if (!audio && !automation) return false;
            ++lost;
            continue;
        }
        Clip clip{kind, track, number(c[2], 0, kMaxSongSteps - 1)};
        if (audio) {
            clip.channel = static_cast<int>(c[3]);
            if (clip.channel < 0 || clip.channel >= static_cast<int>(next.channels.size()) || next.channels[static_cast<size_t>(clip.channel)].sample == nullptr) {
                ++lost; // o resto do projeto continua abrindo
                continue;
            }
            clip.offset = juce::jlimit(0.0, kMaxClipSeconds, static_cast<double>(at(c, 4)));
            clip.duration = juce::jlimit(0.01, kMaxClipSeconds, static_cast<double>(at(c, 5)));
            clip.muted = static_cast<bool>(at(c, 8));
            const int curve = juce::jlimit(0, 2, static_cast<int>(at(c, 10)));
            clip.in = olderFade(juce::jlimit(0.0, clip.duration, static_cast<double>(at(c, 6))), curve);
            clip.out = olderFade(juce::jlimit(0.0, clip.duration, static_cast<double>(at(c, 7))), curve);
            if (size >= 11) clip.gain = number(at(c, 9), 0, 4);
            clip.sourceBpm = number(at(c, 11), 0, 999);
            readWarp(at(c, 12), clip.warp);
            clip.take = juce::jlimit(0, 100000, static_cast<int>(at(c, 13)));
        } else if (automation) {
            clip.pattern = 0;
            clip.length = number(c[3], 1, kMaxSongSteps - clip.start);
            clip.automation = static_cast<int>(at(c, 4));
            clip.muted = static_cast<bool>(at(c, 5));
            if (clip.automation <= 0) continue;
        } else {
            if (size > 5 || kind < 0 || kind >= static_cast<int>(next.patterns.size())) return false;
            clip.length = number(c[3], 1, kMaxSongSteps - clip.start);
            clip.muted = static_cast<bool>(at(c, 4));
        }
        next.clips.push_back(clip);
    }
    readMarkers(data.getProperty("markers", {}), kMaxSongSteps - 1, next.markers);
    if (const auto map = data.getProperty("meterMap", {}); map.isArray())
        for (int i = 0; i < juce::jmin(1000, map.size()); ++i)
            if (const auto c = map[i]; c.isArray() && c.size() == 3)
                if (const zest::Meter m{static_cast<int>(c[1]), static_cast<int>(c[2])}; m.valid())
                    next.markers.push_back({number(c[0], 0, kMaxSongSteps - 1), {}, Marker::Signature, m.numerator, m.denominator});
    sortMarkers(next.markers);
    readTempoMap(data.getProperty("tempoMap", {}), next.tempoChanges);
    readLoop(data.getProperty("loop", {}), next);
    for (const auto& item : *mutedData.getArray())
        if (const int track = item; track >= 0 && track < kTracks) next.mutedTracks[static_cast<size_t>(track)] = true;
    const auto list = data.getProperty("tracks", {});
    for (int i = 0; i < juce::jmin(kTracks, list.size()); ++i) {
        const auto item = list[i];
        const int track = static_cast<int>(at(item, 0));
        if (item.size() < 4 || track < 0 || track >= kTracks) continue;
        next.tracks[static_cast<size_t>(track)] = {item[1].toString().substring(0, 32), static_cast<juce::uint32>(static_cast<juce::int64>(item[2])),
                                                   track > 0 && static_cast<bool>(item[3])};
    }
    return true;
}
} // namespace

juce::Result Project::load(const juce::File& file, juce::String* warning) {
    juce::StringArray missing; // áudios que ficavam no disco e não estão mais lá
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
    if (version < 1 || version > kFileVersion) return invalid;
    // até a versão 3 o mixer só guardava os volumes
    const auto mixerData = data.getProperty(version >= 4 ? "inserts" : "volumes", {});
    if (!mixerData.isArray() || mixerData.size() > zest::kInserts) return invalid;

    Project next;
    static_cast<Arrangement&>(next) = {}; // o projeto novo vem com os clipes do demo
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
    next.autoCrossfade = static_cast<bool>(data.getProperty("autoCrossfade", true));
    next.playCut = static_cast<bool>(data.getProperty("playCut", true));
    if (const auto m = data.getProperty("meter", {}); m.isArray() && m.size() == 2) {
        next.meter = {static_cast<int>(m[0]), static_cast<int>(m[1])};
        if (!next.meter.valid()) {
            next.meter = {};
            badTime = true;
        }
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
        int cutGroups = 0;
        for (int i = 0; i < channelData.size(); ++i) {
            ChannelData channel;
            if (!readChannelState(channelData[i], channel, static_cast<float>(next.tempo), version, ++cutGroups)) return invalid;
            if (channel.keepOnDisk && channel.sample == nullptr) // o arquivo saiu do lugar: o canal continua, sem som
                missing.add(channel.sampleName.isNotEmpty() ? channel.sampleName : channel.file.path.replaceCharacter('\\', '/').fromLastOccurrenceOf("/", false, false));
            next.channels.push_back(channel);
        }
        for (int i = 0; i < channelData.size(); ++i) // as camadas, agora que todos os canais existem
            if (const auto children = channelData[i].getProperty("layer", {}); children.isArray()) {
                auto& c = next.channels[static_cast<size_t>(i)];
                c.layering.on = true;
                c.layering.mode = juce::jlimit(0, 3, static_cast<int>(channelData[i].getProperty("layerMode", 0)));
                c.layering.fade = property(channelData[i], "layerFade", 0, 0, 1);
                if (version < 12) c.config.volume = 1, c.config.pan = 0; // antes os níveis dela não valiam
                for (const auto& child : *children.getArray())
                    if (const int at = child; at >= 0 && at < static_cast<int>(next.channels.size()) && at != i) c.layer.push_back(next.channels[static_cast<size_t>(at)].id);
            }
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
            readMarkers(patternData[i].getProperty("markers", {}), kMaxSteps, p.markers);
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
    if (version >= 12) {
        const auto versions = data.getProperty("arrangements", {});
        if (!versions.isArray() || versions.size() < 1 || versions.size() > 99) return invalid;
        next.arrangements.clear();
        for (const auto& item : *versions.getArray()) lostClips += readArrangement(item, next, next.arrangements.emplace_back());
        next.currentArrangement = juce::jlimit(0, versions.size() - 1, static_cast<int>(data.getProperty("currentArrangement", 0)));
        std::swap(static_cast<Arrangement&>(next), next.arrangements[static_cast<size_t>(next.currentArrangement)]);
    } else if (version >= 3) {
        if (!readFirstArrangement(data, version, next, lostClips)) return invalid;
        unroll(next);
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
        // um controle salvo: [canal ou insert, posição do plugin (-1 mixer, -2 instrumento, -3 nenhum), parâmetro]
        const auto readControl = [&next](const juce::var& item, AutomationLane::Control& c) {
            const int position = static_cast<int>(item[1]);
            c = {static_cast<int>(item[0]), position == -2 ? kInstrumentSlot : position == -3 ? kNoSlot : 0, static_cast<int>(item[2])};
            if (position < 0) return true;
            if (c.insert < 0 || c.insert >= zest::kInserts) return false;
            const auto& slots = next.inserts[static_cast<size_t>(c.insert)].slots;
            if (position >= static_cast<int>(slots.size())) return false;
            c.slot = slots[static_cast<size_t>(position)].id;
            return true;
        };
        for (int i = 0; i < juce::jmin(static_cast<int>(kMaxLanes), laneData.size()); ++i) {
            const auto item = laneData[i];
            if (!item.isArray() || item.size() < 4 || !item[3].isArray()) continue;
            AutomationLane lane;
            AutomationLane::Control control;
            if (!readControl(item, control)) continue;
            lane.aimAt(control);
            // o envelope antigo do sampler vira o de volume; os valores são convertidos no fim
            bool older = false;
            if (version < 12 && lane.slot == kInstrumentSlot && lane.param >= 2 && lane.param < 6 && lane.insert >= 0 && lane.insert < static_cast<int>(next.channels.size())) {
                const auto& config = next.channels[static_cast<size_t>(lane.insert)].config;
                older = config.type == zest::Instrument::Sampler && config.sampleMode == zest::SampleMode::Whole;
            }
            // um arquivo mexido à mão não pode mandar um valor fora do alcance do controle
            float low = 0, high = lane.param == 4 ? 1.0f : 3.0f;
            if (!older && !next.rangeOf(lane, low, high)) continue;
            if (const auto extra = at(item, 4); extra.size() >= 6) {
                lane.id = juce::jlimit(0, 100000, static_cast<int>(extra[0]));
                lane.modulator = static_cast<zest::Modulator>(juce::jlimit(0, 6, static_cast<int>(extra[1])));
                lane.period = number(extra[2], 0.25f, 1024);
                lane.low = number(extra[3], low, high);
                lane.high = number(extra[4], low, high);
                lane.source = juce::jlimit(0, zest::kInserts - 1, static_cast<int>(extra[5]));
                lane.name = at(extra, 6).toString().substring(0, 64);
                lane.colour = static_cast<juce::uint32>(static_cast<juce::int64>(at(extra, 7)));
            }
            for (int k = 5; k < item.size() && lane.others.size() < kMaxOthers; ++k) {
                AutomationLane other;
                float from = 0, to = 1;
                if (!item[k].isArray() || item[k].size() != 3 || !readControl(item[k], control)) continue;
                other.aimAt(control);
                if (next.rangeOf(other, from, to)) lane.others.push_back(control);
            }
            float last = 0;
            for (int k = 0; k < juce::jmin(static_cast<int>(lfo::kMaxPoints), item[3].size()); ++k) {
                const auto point = item[3][k];
                if (!point.isArray() || point.size() < 2 || point.size() > 4) continue;
                last = juce::jmax(last, number(point[0], 0, kMaxSongSteps));
                lane.points.push_back({last, number(point[1], low, high), number(at(point, 2), -1, 1),
                                       static_cast<zest::Bend>(juce::jlimit(0, zest::kBends - 1, static_cast<int>(at(point, 3))))});
            }
            if (older) {
                const int param = lane.param - 2;
                for (auto& point : lane.points) envelopeParam(param, {&point.value});
                lane.param = envelopeParam(param, {&lane.low, &lane.high}) + 2;
            }
            if (!lane.points.empty() || lane.modulator != zest::Modulator::None) next.automation.push_back(std::move(lane));
        }
        // um bloco sem a linha dele não tem o que tocar
        next.eachArrangement([&](Arrangement& a) {
            a.clips.erase(std::remove_if(a.clips.begin(), a.clips.end(), [&](const Clip& c) { return c.isAutomation() && next.laneWithId(c.automation) == nullptr; }),
                          a.clips.end());
        });
    }
    if (version < 12)
        for (auto& l : next.midiLinks)
            if (l.target == MidiLink::ChannelParam && l.extra < 4 && l.channel < static_cast<int>(next.channels.size()))
                if (const auto& config = next.channels[static_cast<size_t>(l.channel)].config; config.type == zest::Instrument::Sampler && config.sampleMode == zest::SampleMode::Whole) {
                    l.extra = envelopeParam(l.extra, {&l.low, &l.high});
                    l.logarithmic = false;
                }
    if (next.repairRouting() > 0 && warning != nullptr)
        *warning = juce::String::fromUTF8("Algumas ligações do mixer eram inválidas e foram removidas.");
    if (lostClips > 0 && warning != nullptr)
        *warning = juce::String::fromUTF8("Alguns clipes de áudio estavam sem o arquivo e foram removidos.");
    if (badTime && warning != nullptr)
        *warning = juce::String::fromUTF8("O compasso do arquivo era inválido; ficou em 4/4.");
    if (!missing.isEmpty() && warning != nullptr)
        *warning = juce::String::fromUTF8("Não achei estes áudios no disco: ") + missing.joinIntoString(", ") + ".";
    *this = next;
    return juce::Result::ok();
}
