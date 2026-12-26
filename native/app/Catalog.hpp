// Os instrumentos e efeitos por categoria. Todo menu que adiciona, insere ou troca um deles usa estas
// listas: ADICIONAR, o "+" do Channel Rack, o ▸ de cada espaço do mixer e o seletor de plugins.
#pragma once
#include "MenuBuilder.hpp"
#include "Prefs.hpp"
#include "Project.hpp"

namespace catalog {

/** O que a pessoa escolheu: um instrumento embutido, um plugin ou uma entrada de fora. */
struct Source {
    enum Kind { Builtin, Plugin, SampleFile, MidiOut, Microphone, MidiKeyboard };
    Kind kind = Builtin;
    zest::Instrument type = zest::Instrument::Sampler;
    int plugin = -1; // índice na lista de plugins encontrados
};
using Pick = std::function<void(const Source&)>;

struct Group {
    const char* name;
    std::vector<zest::Instrument> types;
};
inline const std::vector<Group>& instruments() {
    using I = zest::Instrument;
    static const std::vector<Group> groups = {
        {"Bateria", {I::Kick, I::Snare, I::Hat, I::Clap, I::Tom, I::Rim, I::Cowbell, I::Cymbal, I::Bass808}},
        {"Piano e teclas", {I::Grand, I::Organ}},
        {"Sampler", {I::Sampler}},
        {"Sintetizador", {I::Synth, I::FM, I::Pluck}}};
    return groups;
}

struct EffectGroup {
    const char* name;
    std::vector<zest::EffectType> types;
};
inline const std::vector<EffectGroup>& effects() {
    using E = zest::EffectType;
    static const std::vector<EffectGroup> groups = {
        {"Delay e reverb", {E::Delay, E::PingPong, E::Reverb, E::Convolution, E::TapeDelay}},
        {"Distorção", {E::Amp, E::Bitcrusher, E::Distortion, E::Saturator}},
        {"Dinâmica", {E::Compressor, E::DeEsser, E::Gate, E::Limiter, E::Maximizer, E::Multiband, E::Transient, E::VintageComp}},
        {"Filtro e equalizador", {E::AutoWah, E::DynamicEq, E::Filter, E::GraphicEq, E::Parametric, E::Vocoder}},
        {"Flanger, chorus e phaser", {E::Chorus, E::Flanger, E::Phaser, E::Vibrato}},
        {"Ganho e estéreo", {E::AutoPan, E::Phase, E::Tremolo, E::Utility}},
        {"Outros", {E::BeatRepeat, E::RingMod, E::TestTone, E::Tuner}}};
    return groups;
}

/** O jeito escolhido vale para todos estes menus: categorias com título, uma lista só ou um submenu por categoria. */
enum Order { Categories, Simple, Tree };
inline int order() { return prefs::number("lista.jeito", Categories); }
inline bool simple() { return order() == Simple; }
/** Uma categoria: o título e os itens logo abaixo, ou um submenu com eles. */
inline void group(MenuBuilder& m, const char* name, const std::function<void(MenuBuilder&)>& fill) {
    if (order() == Tree) return void(m.sub(juce::String::fromUTF8(name), fill));
    if (order() == Simple) m.line();
    else m.header(juce::String::fromUTF8(name));
    fill(m);
}
inline void fillOrder(MenuBuilder& m) {
    m.line()
        .radio("Categorias", order() == Categories, [] { prefs::set("lista.jeito", Categories); })
        .radio("Simples", order() == Simple, [] { prefs::set("lista.jeito", Simple); })
        .radio(juce::String::fromUTF8("Árvore"), order() == Tree, [] { prefs::set("lista.jeito", Tree); });
}

/** `more` abre a janela com todos os plugins; `plugins` são os nomes dos instrumentos de fora. */
inline void fillInstruments(MenuBuilder& m, const juce::StringArray& plugins, const Pick& pick, std::function<void()> more = {}) {
    if (more) m.pick(juce::String::fromUTF8("Mais plugins…"), true, "", std::move(more)).line();
    const auto builtin = [pick](MenuBuilder& to, zest::Instrument type) { to.item(instrumentName(type), [pick, type] { pick({Source::Builtin, type, -1}); }); };
    const auto file = [pick](MenuBuilder& to) { to.item(juce::String::fromUTF8("Arquivo de áudio…"), [pick] { pick({Source::SampleFile, {}, -1}); }); };
    if (simple()) {
        std::vector<zest::Instrument> all;
        for (const auto& g : instruments()) all.insert(all.end(), g.types.begin(), g.types.end());
        std::sort(all.begin(), all.end(), [](auto a, auto b) { return i18n::tr(instrumentName(a)).compareIgnoreCase(i18n::tr(instrumentName(b))) < 0; });
        for (const auto type : all) builtin(m, type);
        file(m);
    } else {
        for (const auto& g : instruments())
            group(m, g.name, [&g, builtin, file](MenuBuilder& to) {
                for (const auto type : g.types) builtin(to, type);
                if (g.types.front() == zest::Instrument::Sampler) file(to);
            });
    }
    group(m, "MIDI e entradas", [pick](MenuBuilder& to) {
        to.item(juce::String::fromUTF8("Saída MIDI"), [pick] { pick({Source::MidiOut, {}, -1}); })
            .item(juce::String::fromUTF8("Microfone ou entrada de áudio…"), [pick] { pick({Source::Microphone, {}, -1}); })
            .item(juce::String::fromUTF8("Teclado ou instrumento MIDI…"), [pick] { pick({Source::MidiKeyboard, {}, -1}); });
    });
    if (!plugins.isEmpty())
        group(m, "Plugins instalados", [plugins, pick](MenuBuilder& to) {
            for (int i = 0; i < juce::jmin(60, plugins.size()); ++i) to.item(plugins[i], [pick, i] { pick({Source::Plugin, zest::Instrument::External, i}); });
        });
    fillOrder(m);
}

/** `external` recebe o índice do plugin instalado. */
inline void fillEffects(MenuBuilder& m, const juce::StringArray& plugins, std::function<void(zest::EffectType)> pick, std::function<void(int)> external,
                        std::function<void()> more = {}) {
    if (more) m.pick(juce::String::fromUTF8("Mais plugins…"), true, "", std::move(more)).line();
    const auto builtin = [pick](MenuBuilder& to, zest::EffectType type) { to.item(juce::String::fromUTF8(zest::effectInfo(type).name), [pick, type] { pick(type); }); };
    if (simple()) {
        std::vector<zest::EffectType> all;
        for (const auto& g : effects()) all.insert(all.end(), g.types.begin(), g.types.end());
        std::sort(all.begin(), all.end(), [](auto a, auto b) { return juce::String(zest::effectInfo(a).name).compareIgnoreCase(zest::effectInfo(b).name) < 0; });
        for (const auto type : all) builtin(m, type);
    } else {
        for (const auto& g : effects())
            group(m, g.name, [&g, builtin](MenuBuilder& to) {
                for (const auto type : g.types) builtin(to, type);
            });
    }
    if (!plugins.isEmpty())
        group(m, "Plugins instalados", [plugins, external](MenuBuilder& to) {
            for (int i = 0; i < juce::jmin(60, plugins.size()); ++i) to.item(plugins[i], [external, i] { external(i); });
        });
    fillOrder(m);
}

} // namespace catalog
