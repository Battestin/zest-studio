// Idioma da interface. Os textos do programa são escritos em português; em inglês, cada um é trocado
// pelo seu par da tabela em I18n.cpp na hora de aparecer na tela. Texto sem par fica como está.
// Quando a mesma palavra tem mais de um sentido, "¦" e uma nota no fim separam os pares: "Tempo¦batida" aparece como
// "Tempo" em português e tem uma linha só dela na tabela.
// O idioma vem, nesta ordem: da variável ZEST_LANG, da escolha salva em OPÇÕES › Idioma, do sistema.
#pragma once
#include <juce_core/juce_core.h>
#include <type_traits>

namespace i18n {

enum class Lang { Portuguese, English };

/** O idioma em uso (decidido na primeira chamada). */
Lang current();
/** Fixa o idioma, ignorando a escolha salva (testes). */
void set(Lang lang);
/** "auto", "pt" ou "en": o que a pessoa escolheu no menu. */
juce::String choice();
void saveChoice(const juce::String& value);

/** Troca um texto em português pelo do idioma atual. */
juce::String lookup(const juce::String& portuguese);
/** O nome em inglês, qualquer que seja o idioma em uso. */
juce::String english(const juce::String& portuguese);
/** Existe uma linha da tabela só para este texto? */
bool known(const juce::String& portuguese);

inline juce::String tr(const juce::String& s) { return lookup(s); }
inline juce::String tr(const char* s) { return lookup(juce::String::fromUTF8(s)); }
/** Um texto da interface. Escrito direto entre aspas também vale, com os acentos certos. */
struct Text {
    Text(const juce::String& s) : value(s) {}
    Text(const char* s) : value(juce::String::fromUTF8(s)) {}
    juce::String value;
};
inline juce::String tr(const Text& s) { return lookup(s.value); }
/** Qualquer outra coisa (um número, por exemplo) passa direto. */
template <typename T, typename = std::enable_if_t<!std::is_convertible_v<T, juce::String> && !std::is_same_v<std::decay_t<T>, Text>>>
T&& tr(T&& value) { return std::forward<T>(value); }

} // namespace i18n
