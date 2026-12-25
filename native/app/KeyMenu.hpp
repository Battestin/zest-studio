// O tom da música: a lista da tônica e das escalas, no piano roll e nos marcadores da Playlist.
#pragma once
#include "Controls.hpp"
#include "MenuBuilder.hpp"
#include "Scales.hpp"

/** `highlight`: 0 padrão, 1 as teclas pretas, 2 automática, 3 em diante uma escala. */
namespace keymenu {
inline juce::String tonic(int root) { return noteName(root).upToFirstOccurrenceOf("0", false, false); }
inline juce::String text(int root, int highlight) {
    const auto name = highlight >= 3 ? theme::utf8(scales::kScales[static_cast<size_t>(juce::jmin(highlight - 3, static_cast<int>(scales::kChromatic)))].name)
                                     : theme::utf8(highlight == 1 ? "Teclas pretas" : highlight == 2 ? "Automática" : "Padrão");
    return tonic(root) + " " + i18n::tr(name);
}
/** As duas colunas: a tônica, que só muda a escolha, e a escala, que chama `done`. */
inline void fill(MenuBuilder& m, std::shared_ptr<int> root, int highlight, bool automatic, const std::function<void(int root, int highlight)>& done) {
    m.header("Tônica");
    for (int k = 0; k < 12; ++k)
        m.stay(tonic(k), [root, k] { return *root == k; }, [root, k, highlight, done, automatic] {
            *root = k;
            if (automatic && highlight >= 3) done(k, highlight); // com uma escala já em uso, a troca aparece na hora
        });
    m.column().header("Escala");
    const auto put = [&](const char* name, int which) { m.tick(name, highlight == which, [root, which, done] { done(*root, which); }); };
    put("Padrão", 0);
    put("Teclas pretas", 1);
    if (automatic) put("Automática", 2);
    m.line();
    for (int i = 0; i < scales::kChromatic; ++i) put(scales::kScales[static_cast<size_t>(i)].name, 3 + i);
}
} // namespace keymenu
