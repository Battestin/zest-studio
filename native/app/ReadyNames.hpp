// Os nomes prontos da caixa de renomear: cada um já traz a cor e o símbolo. E os últimos usados, que ficam guardados.
#pragma once
#include "I18n.hpp"
#include "Prefs.hpp"
#include <optional>
#include <vector>

namespace ready {

struct Look {
    juce::String name;
    juce::uint32 colour = 0;
    juce::String icon;
};
struct Name {
    const char* name;
    juce::uint32 colour; // como ela aparece
    const char* icon;
};
enum class Set { Common, Mixer, Pattern, Track }; // as colunas a mais de cada lugar
constexpr int kRows = 10;

inline constexpr Name kCommon[] = {
    {"Bateria¦nome", 0xff556592, "snare"}, {"Percussão¦nome", 0xff557692, "bongos"}, {"Baixo¦nome", 0xff925755, "bass"},
    {"Acordes¦nome", 0xff889257, "piano2"}, {"Hook¦nome", 0xff558892, "score"}, {"Arpejo¦nome", 0xff889257, "piano2"},
    {"Solista¦nome", 0xff926855, "treble"}, {"Pad¦nome", 0xff55928b, "sustain"}, {"Efeitos sonoros¦nome", 0xff925588, "fx"},
    {"Foley¦nome", 0xff7a5592, "nature"}, {"Bumbo¦nome", 0xff556592, "kick"}, {"Caixa¦nome", 0xff925755, "snare"}, {"Palma¦nome", 0xff559268, "good"},
    {"Chimbal¦nome", 0xff889257, "cymbal"}, {"Condução¦nome", 0xff926855, "cymbal"}, {"Ataque¦nome", 0xff7a5592, "cymbal"},
    {"Piano¦nome", 0xff559257, "piano2"}, {"Cordas¦nome", 0xff558892, "violin"}, {"Harpa¦nome", 0xff925588, "harp"},
    {"Guitarra¦nome", 0xff926855, "electric"}, {"Violão¦nome", 0xff927a55, "guitar"}, {"Metais¦nome", 0xff889257, "trumpet"},
    {"Sino¦nome", 0xff9eaa62, "bell"}, {"Órgão¦nome", 0xff559257, "organ"}, {"Vocal¦nome", 0xff925588, "speech"},
    {"Sintetizador¦nome", 0xff685592, "saw"}, {"Sample¦nome", 0xff925755, "decay"}, {"Loop¦nome", 0xff769255, "sliced"},
    {"Controle¦nome", 0xff558892, "knob"}, {"MIDI¦nome", 0xff575592, "midi"}};
inline constexpr Name kMixer[] = {
    {"Submix¦nome", 0xff925755, "join3"}, {"Mix da bateria¦nome", 0xff575592, "join3"}, {"Mix melódico¦nome", 0xff889255, "join3"},
    {"Pré-master¦nome", 0xff559257, "join3"}, {"Envio de reverb¦nome", 0xff55928b, "pluck"}, {"Envio de delay¦nome", 0xff926855, "decay"},
    {"Passa-altas¦nome", 0xffab6462, "highpass"}, {"Passa-baixas¦nome", 0xff6462ab, "lowpass"}, {"Mono¦nome", 0xff5e5d8a, "mono"},
    {"Estéreo¦nome", 0xff8a5e5d, "stereo2"}, {"Canal esquerdo¦nome", 0xff8a785d, "left"}, {"Canal direito¦nome", 0xff758a5d, "right"},
    {"Meio¦nome", 0xff5e5d8a, "mono"}, {"Lados¦nome", 0xff8a5e5d, "stereo2"}, {"Glitch¦nome", 0xff4c7f4d, "sliced"},
    {"Filtro¦nome", 0xff7f4d4c, "lowpass"}, {"Metrônomo¦nome", 0xff925588, "time"}, {"Prévia¦nome", 0xff685592, "speaker"},
    {"Entrada¦nome", 0xff889255, "in"}, {"Saída¦nome", 0xff559257, "out"}};
inline constexpr Name kPattern[] = {
    {"Introdução¦nome", 0xff556592, ""}, {"Refrão¦nome", 0xff557692, ""}, {"Verso¦nome", 0xff925755, ""}, {"Ponte¦nome", 0xff889257, ""},
    {"Final¦nome", 0xff558892, ""}, {"Quebra¦nome", 0xff398651, ""}, {"Drop¦nome", 0xff926855, ""}, {"Solo¦nome", 0xff55928b, ""},
    {"Estribilho¦nome", 0xff925588, ""}, {"Tema¦nome", 0xff7a5592, ""}};
inline constexpr Name kTrack[] = {
    {"Entrada gradual¦nome", 0xff556592, "points"}, {"Saída gradual¦nome", 0xff557692, "pluck"}, {"Gate¦nome", 0xff925755, "pulse"},
    {"Automação do filtro¦nome", 0xff4f9856, "lowpass"}, {"Recortes¦nome", 0xff4f8c98, "sliced"}, {"Camada¦nome", 0xff989150, "join2"},
    {"Drop¦nome", 0xff985250, "bass"}, {"Patterns¦nome", 0xff556592, "keys"}, {"Áudio¦nome", 0xff4f9856, "audiowave"},
    {"Automação¦nome", 0xff925755, "points"}};

/** As listas de um lugar: as que todos têm e as dele. */
inline std::vector<std::pair<const Name*, int>> namesOf(Set set) {
    std::vector<std::pair<const Name*, int>> out{{kCommon, static_cast<int>(std::size(kCommon))}};
    if (set == Set::Mixer) out.push_back({kMixer, static_cast<int>(std::size(kMixer))});
    if (set == Set::Pattern) out.push_back({kPattern, static_cast<int>(std::size(kPattern))});
    if (set == Set::Track) out.push_back({kTrack, static_cast<int>(std::size(kTrack))});
    return out;
}
/** As cores são guardadas inteiras e aparecem mais escuras: aqui, a que aparece vira a que se guarda. */
inline juce::uint32 stored(juce::uint32 seen) { return juce::Colour(seen).withMultipliedBrightness(1 / 0.79f).getARGB(); }

/** Os últimos nomes dados, do mais novo ao mais antigo. */
inline std::vector<Look> recent() {
    std::vector<Look> out;
    if (const auto* list = prefs::get("nomes.recentes", {}).getArray())
        for (const auto& one : *list)
            if (out.size() < static_cast<size_t>(kRows))
                out.push_back({one.getProperty("name", {}).toString(), static_cast<juce::uint32>(static_cast<juce::int64>(one.getProperty("colour", 0))), one.getProperty("icon", {}).toString()});
    return out;
}
inline void remember(const Look& look) {
    if (look.name.isEmpty()) return;
    juce::Array<juce::var> list;
    const auto add = [&list](const Look& one) {
        auto* o = new juce::DynamicObject();
        o->setProperty("name", one.name);
        o->setProperty("colour", static_cast<juce::int64>(one.colour));
        o->setProperty("icon", one.icon);
        list.add(o);
    };
    add(look);
    for (const auto& old : recent())
        if (old.name != look.name && list.size() < kRows) add(old);
    prefs::set("nomes.recentes", list);
}

} // namespace ready
