// Modelos dos efeitos do mixer: os de fábrica e os que a pessoa guardou, um arquivo cada, separados por efeito.
#pragma once
#include "MixerModel.hpp"

namespace fxpresets {
constexpr auto kExtension = ".zesteffect";

struct Factory {
    zest::EffectType type;
    const char* name;
    std::vector<float> values; // um por parâmetro, na ordem da tabela de efeitos
};
inline const std::vector<Factory>& factory() {
    using T = zest::EffectType;
    static const std::vector<Factory> all{
        {T::Reverb, "Banheiro", {0.6f, 0.25f}},
        {T::Reverb, "Sala de ensaio", {1.1f, 0.22f}},
        {T::Reverb, "Palco", {2.4f, 0.32f}},
        {T::Reverb, "Catedral", {5.5f, 0.45f}},
        {T::Delay, "Colcheia", {2, 0.3f, 0.3f}},
        {T::Delay, "Colcheia pontuada", {3, 0.4f, 0.3f}},
        {T::Delay, "Semínima longa", {4, 0.6f, 0.35f}},
        {T::Delay, "Dobra curta", {1, 0.05f, 0.4f}},
        {T::PingPong, "Bem aberto", {3, 0.45f, 0.4f}},
        {T::PingPong, "Rápido", {2, 0.55f, 0.3f}},
        {T::Compressor, "Voz na frente", {-22, 3, 0.008f, 0.15f, 4}},
        {T::Compressor, "Bateria apertada", {-18, 6, 0.02f, 0.08f, 5}},
        {T::Compressor, "Cola do mix", {-14, 2, 0.03f, 0.25f, 1.5f}},
        {T::Compressor, "Baixo firme", {-26, 5, 0.015f, 0.2f, 5}},
        {T::Limiter, "Transparente", {2, -1}},
        {T::Limiter, "Volume alto", {8, -0.3f}},
        {T::Filter, "Telefone", {1, 700, 2.5f}},
        {T::Filter, "Debaixo d'água", {0, 420, 3}},
        {T::Filter, "Sem graves", {1, 180, 0.7f}},
        {T::Distortion, "Calor", {0.18f, 9000, 0.6f}},
        {T::Distortion, "Rasgado", {0.85f, 6000, 1}},
        {T::Bitcrusher, "Videogame antigo", {4, 1}},
        {T::Bitcrusher, "Só uma sujeira", {8, 0.4f}},
        {T::Chorus, "Suave", {0.6f, 0.35f, 0.4f}},
        {T::Chorus, "Largo", {1.1f, 0.8f, 0.6f}},
        {T::Flanger, "Avião a jato", {0.12f, 0.95f, 0.8f, 0.5f}},
        {T::Flanger, "Leve", {0.4f, 0.4f, 0.25f, 0.4f}},
        {T::Phaser, "Lento", {0.15f, 0.8f, 0.6f}},
        {T::Phaser, "Giratório", {2.5f, 0.6f, 0.7f}},
        {T::TapeDelay, "Fita gasta", {3, 0.55f, 0.8f, 2200, 0.35f}},
        {T::TapeDelay, "Dub", {4, 0.85f, 0.35f, 2800, 0.4f}},
        {T::Transient, "Mais estalo", {0.8f, -0.1f, -3}},
        {T::Transient, "Mais corpo", {-0.2f, 0.7f, -3}},
        {T::Amp, "Limpo", {6, 1, 1, -8}},
        {T::Amp, "Crunch", {20, 2, 2, -12}},
        {T::Amp, "Pesado", {33, 4, 3, -18}},
    };
    return all;
}

struct Preset {
    juce::String name;
    const Factory* made = nullptr;
    juce::File file;
};
inline juce::File folderOf(const PluginSlot& slot, const juce::File& root) {
    return root.getChildFile("efeitos").getChildFile(slot.type == zest::EffectType::External ? "plugin " + juce::File::createLegalFileName(slot.pluginName) : juce::String(zest::effectInfo(slot.type).key));
}
/** Os de fábrica primeiro, depois os da pessoa, em ordem alfabética. */
inline std::vector<Preset> list(const PluginSlot& slot, const juce::File& root) {
    std::vector<Preset> out;
    for (const auto& f : factory())
        if (f.type == slot.type) out.push_back({juce::String::fromUTF8(f.name), &f, {}});
    auto files = folderOf(slot, root).findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
    files.sort();
    for (const auto& file : files) out.push_back({file.getFileNameWithoutExtension(), nullptr, file});
    return out;
}
inline juce::Result save(const PluginSlot& slot, const juce::File& file) {
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(juce::JSON::toString(effectState(slot), true))) return juce::Result::fail(juce::String::fromUTF8("Não foi possível gravar o arquivo."));
    return juce::Result::ok();
}
inline juce::Result read(const juce::File& file, PluginSlot& out) {
    out = readEffect(juce::JSON::parse(file));
    return out.empty() ? juce::Result::fail(juce::String::fromUTF8("Este arquivo não é um modelo de efeito.")) : juce::Result::ok();
}
/** O som de `from` neste lugar do mixer: o nome, a cor, o volume do efeito e quem comanda continuam os de antes. */
inline void take(PluginSlot& slot, const PluginSlot& from) {
    if (from.type != slot.type) return;
    slot.params = from.params;
    if (from.impulse != nullptr) slot.impulse = from.impulse, slot.impulseName = from.impulseName;
}
inline void take(PluginSlot& slot, const Factory& made) {
    if (made.type != slot.type) return;
    for (size_t i = 0; i < made.values.size() && i < slot.params.size(); ++i) slot.params[i] = made.values[i];
}
} // namespace fxpresets
