// As letras, as cores dos menus e as caixas de pergunta.
#include "ui_helpers.hpp"
#include "../app/Ask.hpp"
#include "../app/ClipArt.hpp"
#include "../app/ColourWindow.hpp"
#include "../app/Look.hpp"
#include "../app/NameBox.hpp"
#include <set>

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
/** Os símbolos: nomes curtos únicos, todos com desenho e dentro da célula. */
void testSymbols() {
    std::set<juce::String> ids;
    int count = 0, empty = 0, outside = 0;
    for (const auto& group : symbols::all())
        for (const auto& one : group.list) {
            ++count;
            ids.insert(one.id);
            const auto drawn = symbols::draw(one);
            const auto box = drawn.fill.getBounds().getUnion(drawn.line.getBounds());
            if (box.isEmpty()) ++empty;
            if (box.getX() < -4.5f || box.getY() < -4.5f || box.getRight() > 40.5f || box.getBottom() > 40.5f) ++outside, std::printf("      fora: %s\n", one.id);
        }
    check(count == 137 && static_cast<int>(ids.size()) == count && empty == 0, "símbolos: 137, sem nome repetido e nenhum em branco");
    check(outside == 0, "símbolos: nenhum passa da célula dele");
    int missing = 0;
    for (const auto set : {ready::Set::Mixer, ready::Set::Pattern, ready::Set::Track})
        for (const auto& [names, size] : ready::namesOf(set))
            for (int i = 0; i < size; ++i)
                if (names[i].icon[0] != 0 && symbols::find(names[i].icon) == nullptr) ++missing;
    check(missing == 0 && symbols::find("nada") == nullptr, "nomes prontos: todos os símbolos deles existem");

    juce::String got = "?";
    const auto sheet = std::make_shared<SymbolPicker::Sheet>("guitar", [&](const juce::String& id) { got = id; });
    check(sheet->lit >= 0 && sheet->areaOf("guitar") == juce::Rectangle<int>(88, 16, 44, 44) && sheet->areaOf("71centre").getBottom() <= SymbolPicker::kHeight, "símbolos: o de agora já abre aceso, no lugar dele");
    SymbolPicker low(sheet, SymbolPicker::kHeight / 2, SymbolPicker::kHeight / 2);
    const auto place = sheet->areaOf("cold").getCentre().translated(0, -SymbolPicker::kHeight / 2);
    low.mouseMove(event(low, place, place, kLeft));
    check(low.getTooltip() == "Floco de neve", "símbolos: a dica diz o nome do que está embaixo do mouse");
    low.mouseUp(event(low, place, place, kLeft));
    check(got == "cold", "símbolos: o clique escolhe, também na parte de baixo da folha");
}

/** A caixa de renomear: nome, cor, símbolo, nomes prontos e os últimos usados. */
void testNameBox() {
    juce::Component desk;
    NameBox box;
    desk.setSize(800, 600);
    desk.addChildComponent(box);
    ready::Look got;
    int answers = 0;
    const auto open = [&](ready::Set set) {
        box.ask({100, 100}, {"Kick", "Nome", juce::Colour(), juce::String(), set}, [&](const juce::String& name, juce::Colour c, const juce::String& icon) { got = {name, c.getARGB(), icon}, ++answers; });
    };
    prefs::set("nomes.recentes", juce::var());
    open(ready::Set::Track);
    check(box.isVisible() && box.getWidth() == 251 && box.symbol().isEmpty(), "caixa do nome: abre com o nome de agora e sem símbolo");
    pick([&](MenuBuilder& m) { box.fillNames(m); }, "Violão");
    check(answers == 1 && !box.isVisible() && got.name == "Violão" && got.icon == "guitar" && juce::Colour(got.colour).withMultipliedBrightness(0.79f).getRed() == 0x92, "caixa do nome: um nome pronto vale na hora, com a cor e o símbolo dele");
    open(ready::Set::Mixer);
    box.editor().setText("Meu canal", false);
    box.close(true);
    const auto recent = ready::recent();
    check(answers == 2 && recent.size() == 2 && recent[0].name == "Meu canal" && recent[1].name == "Violão" && recent[1].icon == "guitar", "caixa do nome: os últimos usados ficam guardados, do mais novo ao mais antigo");
    open(ready::Set::Common);
    box.close(false);
    check(answers == 2 && ready::recent().size() == 2, "caixa do nome: desistir não muda nada");
    for (int i = 0; i < 14; ++i) ready::remember({"Nome " + juce::String(i), 0, {}});
    check(ready::recent().size() == ready::kRows, "caixa do nome: no máximo dez nomes guardados");
    open(ready::Set::Mixer);
    MenuBuilder mixer;
    box.fillNames(mixer);
    int columns = 1, items = 0;
    for (juce::PopupMenu::MenuItemIterator it(mixer.menu); it.next();) ++items, columns += it.getItem().shouldBreakAfter ? 1 : 0;
    check(items == 60 && columns == 6, "caixa do nome: no mixer, seis colunas de dez");
    box.close(false);
    prefs::set("nomes.recentes", juce::var());
}
/** A janela de cor: os números vêm de cliques nos mesmos pontos da do FL Studio. */
void testColourWindow() {
    using Spot = ColourWindow::Spot;
    const auto close = [](juce::Colour a, juce::uint32 b, int by = 2) {
        const juce::Colour c(b);
        return std::abs(a.getRed() - c.getRed()) <= by && std::abs(a.getGreen() - c.getGreen()) <= by && std::abs(a.getBlue() - c.getBlue()) <= by;
    };
    for (const char* key : {"cor.modo", "cor.degraus", "cor.seguras", "cor.recentes"}) prefs::set(key, juce::var());
    const auto before = tones::recent();
    juce::Colour got;
    int answers = 0;
    {
        ColourWindow w(juce::Colour(0xff915654), [&](juce::Colour c) { got = c, ++answers; });
        const auto at = [&w](Spot s) { click(w, ColourWindow::areaOf(s).getCentre(), kLeft); };
        check(w.colour() == juce::Colour(0xff915654) && close(w.safeColour(), 0xff994e4c), "cor: abre com a cor de agora e a versão segura dela ao lado");
        check(juce::roundToInt(w.tone().saturation) == 80 && juce::roundToInt(w.tone().light) == 108, "cor: a marca vai para o degrau mais perto");
        click(w, {148, 148}, kLeft); // a segunda volta da roda, no alto
        check(juce::roundToInt(w.tone().hue) == 0 && juce::roundToInt(w.tone().saturation) == 80, "cor: a roda anda em degraus");
        click(w, {148, 88}, kLeft);
        check(juce::roundToInt(w.tone().saturation) == 120, "cor: com a trava, a saturação para no limite seguro");
        click(w, {100, 197}, kLeft);
        check(juce::roundToInt(w.tone().hue) == 270, "cor: a esquerda da roda é o violeta");
        click(w, {312, 90}, kLeft);
        check(juce::roundToInt(w.tone().light) == 185, "cor: com a trava, o brilho também para no limite");
        at(Spot::Lock);
        check(juce::roundToInt(w.tone().light) == 120, "cor: soltar a trava devolve o brilho ao meio");
        at(Spot::Box);
        at(Spot::Snap);
        click(w, {150, 83}, kLeft);
        check(w.tone().saturation > 220 && w.tone().light > 119 && close(w.safeColour(), 0xff40b7bf, 6), "cor: sem a trava dá para passar do limite, e a amostra mostra a versão segura");
        at(Spot::Sample);
        check(juce::roundToInt(w.tone().saturation) == 120, "cor: clicar na amostra deixa a cor segura");
        at(Spot::Ready);
        click(w, {34, 76}, kLeft);
        check(close(w.colour(), 0xff90b559), "cor: as prontas começam no verde claro");
        check(w.hintAt({312, 90}) == "Cores prontas", "cor: no quadro das prontas não há barra de brilho");
        at(Spot::Dice);
        const auto t = tones::toneOf(w.colour());
        check(t.saturation > 35 && t.saturation < 125 && t.light > 58 && t.light < 187, "cor: o sorteio fica nas cores seguras");
        at(Spot::Plain);
        check(w.colour() == juce::Colour(tones::kPlain), "cor: D volta à cor padrão");
        at(Spot::Html);
        check(w.typing().isVisible() && w.typing().editor().getText() == "#485156", "cor: # abre o código para digitar");
        w.typing().editor().setText("#3a8", false);
        w.typing().close(true);
        check(w.colour() == juce::Colour(0xff33aa88), "cor: o código curto também vale");
        click(w, {30, 340}, kLeft);
        check(w.colour() == juce::Colour(before[0]) && answers == 0, "cor: uma já usada volta com um clique, e nada muda antes de aceitar");
        w.accept();
        check(answers == 1 && got == juce::Colour(before[0]), "cor: aceitar entrega a cor");
        click(w, {30, 340}, kLeft);
    }
    {
        ColourWindow w(juce::Colour(0xff123456), {});
        w.accept();
    }
    const auto after = tones::recent();
    check(after[0] == 0xff123456 && after[1] == before[0] && after[2] == before[1], "cor: a escolhida vai para o começo das usadas, sem repetir");
    check(tones::nameOf(juce::Colour(0xffbd9090)) == "Marrom rosado" && tones::nameOf(juce::Colours::black) == "Preto", "cor: cada cor tem um nome");
    for (const char* key : {"cor.modo", "cor.degraus", "cor.seguras", "cor.recentes"}) prefs::set(key, juce::var());
}
} // namespace

void testLook() {
    testColourWindow();
    testSymbols();
    testNameBox();
    testShortNames();
    testFittedFonts();
    testMenuTint();
    testBoxes();
}
