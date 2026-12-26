// Como os valores do projeto vão para o arquivo e voltam dele. Nada aqui confia no que está escrito: um
// arquivo mexido à mão não pode passar um número fora da faixa.
#pragma once
#include <juce_core/juce_core.h>
#include <memory>

namespace zest { struct SampleData; }

namespace fileio {

inline float number(const juce::var& v, float low, float high) { return juce::jlimit(low, high, static_cast<float>(v)); }
inline float property(const juce::var& object, const char* name, float fallback, float low, float high) {
    return number(object.getProperty(name, fallback), low, high);
}
/** Um item de uma lista salva; vazio se ela é mais curta (ler além do fim de um `var` quebra o programa). */
inline juce::var at(const juce::var& list, int i) { return i < list.size() ? list[i] : juce::var(); }

/** Um áudio dentro do projeto: comprimido sem perdas (FLAC 24 bits), em base64. */
juce::String encodeSample(const std::shared_ptr<const zest::SampleData>& sample);
std::shared_ptr<const zest::SampleData> decodeSample(const juce::String& text);

/** Um objeto do arquivo em que só entra o que não está no padrão. */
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
    void text(const char* key, const juce::String& value) {
        if (value.isNotEmpty()) object->setProperty(key, value);
    }
    void list(const char* key, const juce::Array<juce::var>& value) {
        if (!value.isEmpty()) object->setProperty(key, value);
    }
};

} // namespace fileio
