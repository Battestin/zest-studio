// Modelos de som de um canal: os de fábrica dos instrumentos embutidos e os que a pessoa guardou, um arquivo cada.
#pragma once
#include "Project.hpp"

namespace presets {
constexpr auto kExtension = ".zestpreset";

struct Factory {
    zest::Instrument type;
    const char* name;
    void (*set)(zest::Channel&); // a partir dos ajustes padrão do instrumento
};
inline const std::vector<Factory>& factory() {
    using C = zest::Channel;
    using I = zest::Instrument;
    using zest::Wave;
    static const auto shape = [](C& c, float attack, float decay, float sustain, float release) { c.attack = attack, c.decay = decay, c.sustain = sustain, c.release = release; };
    static const std::vector<Factory> all{
        {I::Synth, "Baixo redondo", [](C& c) { c.wave = Wave::Triangle; c.cutoff = 1200; shape(c, 0.003f, 0.25f, 0.7f, 0.12f); }},
        {I::Synth, "Baixo ácido", [](C& c) { c.cutoff = 500; c.resonance = 9; c.filterEnvelope = 0.55f; shape(c, 0.002f, 0.22f, 0.2f, 0.08f); }},
        {I::Synth, "Solo serra", [](C& c) { c.cutoff = 9000; c.unison = 5; c.detune = 14; shape(c, 0.005f, 0.2f, 0.8f, 0.2f); }},
        {I::Synth, "Super serra", [](C& c) { c.cutoff = 14000; c.unison = 7; c.detune = 24; shape(c, 0.01f, 0.3f, 0.85f, 0.5f); }},
        {I::Synth, "Pad macio", [](C& c) { c.cutoff = 1800; c.unison = 5; c.detune = 12; c.lfoTarget = 1; c.lfoRate = 0.25f; c.lfoDepth = 0.25f; shape(c, 0.8f, 1, 0.8f, 1.4f); }},
        {I::Synth, "Pluck brilhante", [](C& c) { c.cutoff = 2500; c.filterEnvelope = 0.5f; c.unison = 3; c.detune = 8; shape(c, 0.001f, 0.18f, 0, 0.2f); }},
        {I::Synth, "Videogame", [](C& c) { c.wave = Wave::Square; c.cutoff = 16000; shape(c, 0.001f, 0.15f, 0.5f, 0.05f); }},
        {I::Synth, "Vento", [](C& c) { c.noise = 1; c.cutoff = 900; c.resonance = 6; c.lfoTarget = 1; c.lfoRate = 0.2f; c.lfoDepth = 0.5f; shape(c, 0.9f, 1, 0.8f, 1.5f); }},
        {I::FM, "Sino", [](C& c) { c.ratio = 3.5f; c.amount = 4; c.decay = 2; c.release = 2; }},
        {I::FM, "Piano elétrico", [](C& c) { c.ratio = 1; c.amount = 2; c.decay = 0.9f; c.release = 0.25f; }},
        {I::FM, "Baixo", [](C& c) { c.ratio = 0.5f; c.amount = 3.2f; c.decay = 0.35f; c.release = 0.08f; }},
        {I::FM, "Metal", [](C& c) { c.ratio = 5.4f; c.amount = 8; c.decay = 1.2f; c.release = 0.6f; }},
        {I::Pluck, "Violão", [](C& c) { c.damping = 0.35f; c.release = 0.3f; }},
        {I::Pluck, "Harpa", [](C& c) { c.damping = 0.15f; c.release = 0.8f; }},
        {I::Pluck, "Abafado", [](C& c) { c.damping = 0.8f; c.release = 0.1f; }},
        {I::Bass808, "Longo", [](C& c) { c.length = 2.4f; c.drive = 0.15f; }},
        {I::Bass808, "Curto", [](C& c) { c.length = 0.5f; c.drive = 0.1f; }},
        {I::Bass808, "Distorcido", [](C& c) { c.length = 1.4f; c.drive = 0.8f; }},
        {I::Organ, "Cheio", [](C& c) { c.h2 = 0.8f, c.h3 = 0.6f, c.h4 = 0.5f, c.h6 = 0.4f; }},
        {I::Organ, "Suave", [](C& c) { c.h2 = 0.4f, c.h3 = 0.1f, c.h4 = 0, c.h6 = 0; }},
        {I::Organ, "Percussivo", [](C& c) { c.h2 = 1, c.h3 = 0.9f, c.h4 = 0, c.h6 = 0; c.damping = 0.6f; }},
    };
    return all;
}

struct Preset {
    juce::String name;
    const Factory* made = nullptr; // de fábrica
    juce::File file;               // ou guardado pela pessoa
};

/** A pasta dos que a pessoa guardou para este tipo de canal (num plugin, a dele). */
inline juce::File folderOf(const ChannelData& c, const juce::File& root) {
    return root.getChildFile(c.config.type == zest::Instrument::External ? "plugin " + juce::File::createLegalFileName(c.pluginName) : typeKey(c.config.type));
}
/** Os de fábrica primeiro, depois os da pessoa, em ordem alfabética. */
inline std::vector<Preset> list(const ChannelData& c, const juce::File& root) {
    std::vector<Preset> out;
    for (const auto& f : factory())
        if (f.type == c.config.type) out.push_back({juce::String::fromUTF8(f.name), &f, {}});
    auto files = folderOf(c, root).findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
    files.sort();
    for (const auto& file : files) out.push_back({file.getFileNameWithoutExtension(), nullptr, file});
    return out;
}

/** Um canal guardado num arquivo. */
inline juce::Result save(const ChannelData& c, const juce::File& file) {
    const auto state = channelState(c);
    if (!state.isObject()) return juce::Result::fail(juce::String::fromUTF8("Não foi possível guardar o áudio deste canal."));
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(juce::JSON::toString(state, true))) return juce::Result::fail(juce::String::fromUTF8("Não foi possível gravar o arquivo."));
    return juce::Result::ok();
}

/** O som de `from` com o lugar de `c` no projeto: o nome, a cor, o canal do mixer e o resto do que é dele. */
inline void take(ChannelData& c, ChannelData from) {
    from.id = c.id;
    from.name = c.name;
    from.colour = c.colour;
    from.group = c.group;
    from.muted = c.muted;
    from.zipped = c.zipped;
    from.lockMute = c.lockMute;
    from.selected = c.selected;
    from.clip = c.clip;
    from.receive = c.receive;
    from.layering = c.layering;
    from.layer = c.layer;
    from.config.insert = c.config.insert;
    c = std::move(from);
}
/** Lê um modelo guardado; falha se o arquivo não é um canal. */
inline juce::Result read(const juce::File& file, ChannelData& out, float tempo) {
    if (readChannelState(juce::JSON::parse(file.loadFileAsString()), out, tempo)) return juce::Result::ok();
    return juce::Result::fail(juce::String::fromUTF8("Este arquivo não é um canal do Zest Studio."));
}
/** Os ajustes de fábrica, sem mexer no volume, no pan e no canal do mixer. */
inline void take(ChannelData& c, const Factory& f) {
    auto next = standardConfig(c.config.type);
    next.volume = c.config.volume;
    next.pan = c.config.pan;
    next.insert = c.config.insert;
    f.set(next);
    c.config = next;
}

} // namespace presets
