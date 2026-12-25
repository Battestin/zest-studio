// A repetição de cada canal dentro do pattern: os mesmos menus no Channel Rack e no piano roll.
#pragma once
#include "Editing.hpp"
#include "MenuBuilder.hpp"
#include "Prefs.hpp"

namespace looping {
/** Faz a mudança como um passo só do desfazer. */
using Change = std::function<void(const std::function<void()>&)>;

/** O tipo que o botão liga: o último escolhido. */
inline int usual() { return prefs::number("rack.repetir", Pattern::LoopSteps); }
inline void toggle(Pattern& p) { p.loop = p.loop == Pattern::NoLoop ? usual() : static_cast<int>(Pattern::NoLoop); }

/** O botão direito no botão da repetição. `refresh`: só a tela muda. */
inline void fillKinds(MenuBuilder& m, Project& project, const Change& change, const std::function<void()>& refresh) {
    const auto text = [](const char* s) { return juce::String::fromUTF8(s); };
    const auto kind = [&](const char* name, int which) {
        m.radio(text(name), usual() == which, [&project, change, which] {
            prefs::set("rack.repetir", which);
            change([&] { project.pattern().loop = which; });
        });
    };
    m.header(text("Tipo de repetição"));
    kind("Repetir os canais de passos", Pattern::LoopSteps);
    kind("Repetir todos os canais", Pattern::LoopAll);
    kind("Repetição avançada", Pattern::LoopAdvanced);
    const bool on = project.pattern().loop != Pattern::NoLoop;
    m.header("Escrever no pattern")
        .item("Os canais escolhidos", [&project, change] { change([&] { rack::burnLoops(project, rack::selected(project)); }); }, on)
        .item("Todos os canais que repetem", [&project, change] {
            change([&] {
                std::vector<int> all;
                for (int c = 0; c < static_cast<int>(project.channels.size()); ++c) all.push_back(c);
                rack::burnLoops(project, all);
            });
        }, on);
    m.header(text("Opções")).tick(text("Sempre mostrar os controles avançados"), prefs::flag("rack.avancado"), [refresh] {
        prefs::toggle("rack.avancado");
        refresh();
    });
}

/** Onde a volta de um canal termina. */
inline void fillPoint(MenuBuilder& m, Project& project, int channel, const Change& change) {
    const auto text = [](const char* s) { return juce::String::fromUTF8(s); };
    const int now = project.loopPoint(project.pattern(), channel);
    const auto point = [&](const char* name, int which) {
        m.radio(text(name), now == which, [&project, change, channel, which] { change([&] { rack::setLoopPoint(project.pattern(), channel, which); }); });
    };
    m.header("Ponto de volta");
    point("Não repetir", Pattern::DontLoop);
    m.line();
    point("Passo", Pattern::NextStep);
    point("Tempo¦batida", Pattern::NextBeat);
    point("Compasso", Pattern::NextBar);
    m.line();
    const auto fixed = [&](const char* name, int unit) { // depois da última nota do pattern inteiro
        m.item(text(name), [&project, change, channel, unit] {
            float end = 1;
            for (const auto& n : project.pattern().notes) end = juce::jmax(end, n.start + n.length);
            change([&] { rack::setLoopPoint(project.pattern(), channel, juce::roundToInt(std::ceil(end / static_cast<float>(unit) - 0.001f)) * unit); });
        });
    };
    const auto meter = project.meterOf(project.pattern());
    fixed("Mudar para o próximo tempo", meter.beatSteps());
    fixed("Mudar para o próximo compasso", meter.barSteps());
    m.header("Ferramentas").item("Escrever no pattern", [&project, change, channel] { change([&] { rack::burnLoops(project, {channel}); }); }, project.loopOf(project.pattern(), channel) > 0);
}
} // namespace looping
