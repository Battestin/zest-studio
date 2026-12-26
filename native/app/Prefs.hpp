// Escolhas da pessoa que valem para todos os projetos (barra de cima, browser, recentes...).
// Fica num arquivo JSON na pasta do app; nos testes, só na memória.
#pragma once
#include <juce_core/juce_core.h>

namespace prefs {

struct Store {
    juce::File file; // vazio: nada é lido nem gravado
    juce::DynamicObject::Ptr values = new juce::DynamicObject();
};
inline Store& store() {
    static Store s;
    return s;
}
inline void open(const juce::File& file) {
    auto& s = store();
    s.file = file;
    if (auto parsed = juce::JSON::parse(file.loadFileAsString()); parsed.getDynamicObject() != nullptr) s.values = parsed.getDynamicObject();
}
inline juce::var get(const char* key, const juce::var& fallback = {}) {
    const auto& values = store().values;
    return values->hasProperty(key) ? values->getProperty(key) : fallback;
}
inline bool flag(const char* key, bool fallback = false) { return static_cast<bool>(get(key, fallback)); }
inline int number(const char* key, int fallback = 0) { return static_cast<int>(get(key, fallback)); }
inline juce::String text(const char* key, const juce::String& fallback = {}) { return get(key, fallback).toString(); }
/** Um valor vazio apaga: volta a valer o padrão. */
inline void set(const char* key, const juce::var& value) {
    auto& s = store();
    if (s.values->hasProperty(key) ? s.values->getProperty(key) == value && !value.isVoid() : value.isVoid()) return;
    if (value.isVoid()) s.values->removeProperty(key);
    else s.values->setProperty(key, value);
    if (s.file == juce::File()) return;
    s.file.getParentDirectory().createDirectory();
    s.file.replaceWithText(juce::JSON::toString(juce::var(s.values.get())));
}
inline void toggle(const char* key, bool fallback = false) { set(key, !flag(key, fallback)); }

} // namespace prefs
