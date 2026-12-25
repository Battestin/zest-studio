// As letras, as cores dos menus e as caixas de pergunta.
#include "ui_helpers.hpp"
#include "../app/Ask.hpp"
#include "../app/ClipArt.hpp"
#include "../app/Look.hpp"

namespace {
/** Os nomes que não cabem, como o FL Studio os encurta: medidos em clipes e cabeçalhos dele. */
void testShortNames() {
    using theme::Line, theme::Lines;
    const auto large = theme::names(true), small = theme::names(false);
    const auto shows = [](const juce::Font& face, const char* name, float room, const char* expected) {
        const auto line = Lines::fit(face, name, room);
        return line.size() == Line(face, expected, Line::kLoose).size() && line.width() <= room + 0.6f;
    };
    check(shows(small, "Piano Chords Build", 80, "Piano Ch..ds Build") && shows(small, "Piano Chords Build", 32.5f, "Pia..ild"), "nomes: sem espaço, as letras saem do meio");
    check(shows(large, "Piano Chords Build", 80.3f, "Piano Ch..s Build") && shows(large, "Piano Chords Build", 32.5f, "Pia..ld"), "nomes: na letra grande também");
    check(shows(large, "Vocal Chops High", 80.3f, "Vocal C..ps High"), "nomes: e sobra a mesma quantidade que no original");
    const float whole = Line(large, "Snare Build", Line::kLoose).width();
    const auto squeezed = Lines::fit(large, "Snare Build", whole / 1.1f);
    check(squeezed.size() == 11 && std::abs(squeezed.width() - whole / 1.1f) < 0.6f, "nomes: passando até 13%, o nome inteiro aperta");
    check(Lines::fit(large, "Snare Build", whole + 1).size() == 11 && Lines::fit(large, "Snare Build", 2).size() == 0, "nomes: inteiro quando cabe, nada quando não cabe nem uma letra");
    const auto title = Lines::start(theme::titles(), "MA StaticShock Loop", 90);
    check(title.width() <= 90 && title.size() < 19 && title.size() > 5, "títulos: perdem o fim");
}

void testFittedFonts() {
    using theme::Faces;
    const auto name = [](Faces::Face face, float px) { return Faces::get(face, px)->getName(); };
    check(name(Faces::Sans, 11.2f) != name(Faces::Sans, 17.3f), "letras: os tamanhos da interface usam a cópia ajustada aos pixels");
    check(name(Faces::Sans, 17.3f) == name(Faces::Sans, 40) && name(Faces::Sans, 17.3f) == "Open Sans", "letras: os outros usam o desenho original");
    const auto wide = [](const juce::Font& f) { return juce::GlyphArrangement::getStringWidth(f, "Canal de efeitos"); };
    check(std::abs(wide(theme::font(11.2f)) / wide(theme::font(22.4f)) - 0.5f) < 0.02f, "letras: a cópia tem a largura do original");
    const auto accents = juce::String::fromUTF8("ãçéíõúÁÊÓ");
    check(juce::GlyphArrangement::getStringWidth(theme::font(11.2f), accents) > 35 && juce::GlyphArrangement::getStringWidth(theme::narrow(16.8f), accents) > 35 && juce::GlyphArrangement::getStringWidth(theme::names(true), accents) > 35,
          "letras: todas têm acentos");
}

void testMenuTint() {
    auto& tint = theme::menuTint();
    const auto usual = theme::menu;
    tint.colour = juce::Colour(0xff777a7c);
    check(theme::tinted(usual) == usual, "menus: o de um objeto cinza fica como os outros");
    tint.colour = juce::Colour(0xffb03030);
    const auto red = theme::tinted(usual);
    float h = 0, s = 0, l = 0, own = 0, light = 0;
    red.getHSL(h, s, l);
    usual.getHSL(own, own, light);
    check(red != usual && (h < 0.05f || h > 0.95f) && std::abs(l - light) < 0.01f && s <= 0.29f, "menus: o de um objeto colorido puxa para a cor dele, com a mesma claridade");
    tint.colour = {};
    check(theme::tinted(usual) == usual, "menus: sem objeto, a cor de sempre");
}

void testBoxes() {
    ask::Box::Shape shape;
    shape.title = "Apagar", shape.message = "Apagar o canal \"#\"?", shape.names = {"Kick"}, shape.buttons = {"Sim", "Todos", "Cancelar"}, shape.lamp = "Lembrar a minha escolha";
    const auto answers = [&](std::initializer_list<juce::KeyPress> keys) {
        ask::Box box(shape);
        int got = -5;
        box.onAnswer = [&](int button) { got = got == -5 ? button : -9; };
        for (const auto& key : keys) box.keyPressed(key);
        return got;
    };
    using K = juce::KeyPress;
    check(answers({K(K::returnKey)}) == 0 && answers({K(K::spaceKey)}) == 0, "pergunta: Enter e espaço apertam o botão aceso");
    check(answers({K(K::rightKey), K(K::returnKey)}) == 1 && answers({K(K::leftKey), K(K::returnKey)}) == 2 && answers({K(K::tabKey), K(K::tabKey), K(K::returnKey)}) == 2, "pergunta: setas e Tab mudam o aceso, em volta");
    check(answers({K('c', {}, 'c')}) == 2 && answers({K('t', {}, 't')}) == 1, "pergunta: a primeira letra escolhe");
    check(answers({K(K::escapeKey)}) == -1 && answers({K('x', {}, 'x')}) == -5, "pergunta: Esc fecha, e outra tecla não faz nada");
    check(answers({K(K::returnKey), K(K::escapeKey)}) == 0, "pergunta: só responde uma vez");

    ask::Box small(shape);
    shape.message = juce::String::repeatedString("palavra ", 40);
    ask::Box large(shape);
    check(large.getHeight() > small.getHeight() + 60 && large.getWidth() < 560, "pergunta: a mensagem comprida quebra em linhas e a caixa cresce");
    shape.fields = {{"Nome", "valor", {}}, {"Lado", "Direito", {"Esquerdo", "Direito"}}};
    ask::Box form(shape);
    check(form.values() == juce::StringArray({"valor", "1"}) && form.editor(0) != nullptr && form.editor(1) == nullptr, "pergunta: os campos começam com o valor de agora");
    form.createComponentSnapshot(form.getLocalBounds());
}
} // namespace

void testLook() {
    testShortNames();
    testFittedFonts();
    testMenuTint();
    testBoxes();
}
