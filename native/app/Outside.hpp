// Programas de fora que a pessoa pôs no menu FERRAMENTAS (Configurações › Arquivo).
#pragma once
#include "Prefs.hpp"
#include <vector>

namespace outside {
struct Tool {
    juce::String file, name;
    bool path = false, project = false, startup = false; // o que vai junto na abertura; abrir com o Zest
};
inline std::vector<Tool> all() {
    std::vector<Tool> out;
    if (const auto* list = prefs::get("programas").getArray())
        for (const auto& t : *list)
            out.push_back({t.getProperty("file", "").toString(), t.getProperty("name", "").toString(), static_cast<bool>(t.getProperty("path", false)),
                           static_cast<bool>(t.getProperty("project", false)), static_cast<bool>(t.getProperty("startup", false))});
    return out;
}
inline void save(const std::vector<Tool>& tools) {
    juce::Array<juce::var> list;
    for (const auto& t : tools) {
        auto o = std::make_unique<juce::DynamicObject>();
        o->setProperty("file", t.file);
        o->setProperty("name", t.name);
        o->setProperty("path", t.path);
        o->setProperty("project", t.project);
        o->setProperty("startup", t.startup);
        list.add(juce::var(o.release()));
    }
    prefs::set("programas", tools.empty() ? juce::var() : juce::var(list));
}
inline Tool at(int index) {
    const auto list = all();
    return juce::isPositiveAndBelow(index, static_cast<int>(list.size())) ? list[static_cast<size_t>(index)] : Tool{};
}
template <typename F>
void change(int index, F&& action) {
    auto list = all();
    if (!juce::isPositiveAndBelow(index, static_cast<int>(list.size()))) return;
    action(list[static_cast<size_t>(index)]);
    save(list);
}
} // namespace outside
