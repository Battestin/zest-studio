// O encaixe (snap): para onde vão as bordas das notas e dos clipes. As mesmas opções na barra de cima,
// no piano roll e na playlist; "Principal" usa a da barra.
#pragma once
#include <array>
#include <cmath>

namespace snap {

/** `Events` e `Markers` são do piano roll: as bordas das outras notas e os marcadores. */
enum Kind { Main, Line, Cell, None, Step6, Step4, Step3, Step2, Step, Beat6, Beat4, Beat3, Beat2, Beat, Bar, Events, Markers };

struct Choice {
    Kind kind;
    const char* name;
};
inline constexpr std::array<Choice, 14> kChoices = {{{Line, "Linha"}, {Cell, "Célula"}, {None, "(nenhum)"}, {Step6, "1/6 de passo"},
                                                     {Step4, "1/4 de passo"}, {Step3, "1/3 de passo"}, {Step2, "1/2 passo"}, {Step, "Passo"},
                                                     {Beat6, "1/6 de tempo"}, {Beat4, "1/4 de tempo"}, {Beat3, "1/3 de tempo"}, {Beat2, "1/2 tempo"},
                                                     {Beat, "Tempo¦batida"}, {Bar, "Compasso"}}};

/** A opção da barra de cima. */
inline Kind& main() {
    static Kind kind = Line;
    return kind;
}
/** Tamanho em passos; 0 = livre. `pixels` por passo decide a grade visível no modo Linha. */
inline float size(Kind kind, float pixels, int beatSteps, int barSteps) {
    if (kind == Main) kind = main();
    const auto beat = static_cast<float>(beatSteps), bar = static_cast<float>(barSteps);
    switch (kind) {
        case None: return 0;
        case Step6: return 1.0f / 6;
        case Step4: return 0.25f;
        case Step3: return 1.0f / 3;
        case Step2: return 0.5f;
        case Step: return 1;
        case Beat6: return beat / 6;
        case Beat4: return beat / 4;
        case Beat3: return beat / 3;
        case Beat2: return beat / 2;
        case Beat: return beat;
        case Bar: return bar;
        case Main:
        case Line:
        case Cell:
        case Events:
        case Markers: break;
    }
    // a menor divisão que está desenhada na tela
    if (pixels >= 100) return 0.25f;
    if (pixels >= 6) return 1;
    if (pixels * beat >= 6) return beat;
    return bar;
}
/** "Célula" sempre cai no começo da divisão clicada; as outras, na linha mais próxima. */
inline float place(float step, float size, Kind kind) {
    if (size <= 0) return step;
    if (kind == Main) kind = main();
    return (kind == Cell ? std::floor(step / size + 0.0001f) : std::round(step / size)) * size;
}

} // namespace snap
