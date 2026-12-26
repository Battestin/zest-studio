// As letras, as cores dos menus e as caixas de pergunta.
#include "ui_helpers.hpp"
#include "../app/ShortcutWindow.hpp"
#include "../app/Keys.hpp"
#include "../app/Ask.hpp"
#include "../app/ClipArt.hpp"
#include "../app/ColourWindow.hpp"
#include "../app/KnobWindow.hpp"
#include "../app/Look.hpp"
#include "../app/MidiWindow.hpp"
#include "../app/ToolParts.hpp"
#include "../app/NameBox.hpp"
#include "../app/Outside.hpp"
#include "../app/SettingsWindow.hpp"
#include "../app/Skin.hpp"
#include "../app/Sync.hpp"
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
// ---- letras dos menus ----
void testMenuLetters() {
    std::printf("\nletras dos menus\n");
    auto& keys = theme::MenuKeys::get();
    const auto marked = [&](const char* name) {
        const auto text = juce::String::fromUTF8(name);
        const int at = keys.letterOf(text);
        return at < 0 ? juce::String() : text.substring(at, at + 1);
    };
    theme::Look look;
    juce::Component home;
    juce::LookAndFeel::setDefaultLookAndFeel(&look);
    home.setSize(300, 300);
    home.addToDesktop(juce::ComponentPeer::windowIsTemporary);
    home.setVisible(true);
    int kept = 0, flips = 0, choice = 0;
    const auto open = [&](bool extra) {
        MenuBuilder m;
        m.item("Salvar", [] {}).item("Salvar como…", [] {}).item("Abrir…", [] {}, false);
        m.tick("Metrônomo", true, [&] { ++flips; });
        m.line();
        m.radio("Só este", true, [&] { choice = 1; }).radio("Todos estes", false, [&] { choice = 2; });
        if (extra) m.stay("Informações do projeto", [&] { return kept > 0; }, [&] { ++kept; });
        m.showAt(home, {10, 10});
        auto& desktop = juce::Desktop::getInstance();
        for (int i = desktop.getNumComponents(); --i >= 0;) // no Windows, a sombra do menu é outra janela
            for (auto* child : desktop.getComponent(i)->getChildren())
                if (auto* handler = child->getAccessibilityHandler(); handler != nullptr && handler->getTitle() == "Salvar") return desktop.getComponent(i);
        return desktop.getComponent(0);
    };
    const auto close = [&] {
        juce::PopupMenu::dismissAllActiveMenus();
        juce::ModalComponentManager::getInstance()->cancelAllModalComponents();
    };
    auto* window = open(true);
    check(marked("Salvar") == "S" && marked("Salvar como…") == "c", "em portugues, os itens que tem letra ganham uma do nome deles, sem repetir");
    check(marked("Abrir…") == "A", "o item apagado tambem mostra a letra");
    check(marked("Metrônomo").isEmpty(), "os outros ficam sem marca");
    const auto name = juce::String::fromUTF8("Informações do projeto");
    check(keys.letterOf(name) == 0 && keys.choose(*window, 'i') && kept == 1, "a letra escolhe o item");
    check(!keys.choose(*window, 'a'), "o item apagado nao responde");
    check(!keys.keyPressed(juce::KeyPress('i', juce::ModifierKeys::ctrlModifier, 0), window), "com Ctrl, a letra continua sendo um atalho");

    const auto rows = [&](const char* text) -> juce::Component* {
        for (auto* child : window->getChildren())
            if (auto* handler = child->getAccessibilityHandler(); handler != nullptr && handler->getTitle() == juce::String::fromUTF8(text) && child->getNumChildComponents() > 0) return child->getChildComponent(0);
        return nullptr;
    };
    auto *tick = rows("Metrônomo"), *first = rows("Só este"), *second = rows("Todos estes");
    check(tick != nullptr && first != nullptr && second != nullptr, "vistos e bolinhas cuidam dos proprios cliques");
    if (tick != nullptr && second != nullptr) {
        click(*tick, {20, 8}, kRight);
        click(*tick, {20, 8}, kRight);
        click(*tick, {20, 8}, kRight);
        click(*second, {20, 8}, kRight);
        check(flips == 3 && choice == 2 && window->isShowing(), "o botao direito muda a opcao e deixa o menu aberto");
    }
    close();
    i18n::set(i18n::Lang::English);
    window = open(false);
    check(marked("Save") == "S" && marked("Save as…") == "a" && marked("Open…") == "O", "em ingles, as letras de sempre");
    close();
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    i18n::set(i18n::Lang::Portuguese);
}

// ---- teclas dos atalhos ----
void testShortcuts() {
    std::printf("\natalhos\n");
    using keys::Place;
    using M = juce::ModifierKeys;
    const auto text = [](const char* t) { return keys::textOf(keys::parse(t)); };
    check(text("Ctrl+Shift+S") == "Shift+Ctrl+S" && text("Alt+Num *") == "Alt+Num *" && text("F12") == "F12" && text("Ctrl+Click").isEmpty(), "o texto vira tecla e a tecla vira texto");
    const juce::KeyPress ctrlG('g', M::ctrlModifier, 0), altNine('9', M::altModifier, 0), ctrlU('u', M::ctrlModifier, 0);

    int ran = 0;
    keys::source(Place::Rack, [&ran](MenuBuilder& m) {
        m.keysOf(Place::Rack).item("Excluir", "Alt+Del", [] {}).sub("Editar", [&ran](MenuBuilder& s) { s.item("Copiar", "Ctrl+C", [] {}).item("Selecionar", [&ran] { ++ran; }); }).item("Meu pattern", [] {});
    });
    const auto all = keys::actions();
    const auto has = [&](const char* path) { return std::count_if(all.begin(), all.end(), [&](const auto& a) { return a.place == Place::Rack && a.path == path; }); };
    check(has("Edit > Copy") == 1 && has("Edit > Select") == 1 && has("Delete") == 1, "a lista tem as acoes do menu, com e sem tecla");
    check(has("Meu pattern") == 0, "nomes que a pessoa deu ficam de fora");

    keys::use({{"1|Ctrl+C", "Alt+9"}, {"1|>Edit > Select", "Ctrl+U"}});
    check(keys::comboOf(keys::real(Place::Rack, altNine)) == keys::parse("Ctrl+C"), "a tecla nova faz o que a antiga fazia");
    check(!keys::real(Place::Rack, juce::KeyPress('c', M::ctrlModifier, 0)).isValid(), "e a antiga fica livre");
    check(keys::real(Place::Mixer, altNine) == altNine && keys::real(Place::Rack, ctrlG) == ctrlG, "as outras janelas e teclas nao mudam");
    check(keys::run(Place::Rack, ctrlU) && ran == 1 && !keys::run(Place::Mixer, ctrlU), "uma acao sem tecla de fabrica ganha uma");
    check(keys::shown(Place::Rack, "Ctrl+C") == "Alt+9" && keys::shown(Place::Mixer, "Ctrl+C") == "Ctrl+C", "o menu mostra a tecla nova");
    {
        const keys::Usual usual;
        check(keys::real(Place::Rack, juce::KeyPress('c', M::ctrlModifier, 0)).isValid(), "o menu Editar continua mandando copiar");
    }
    keys::use({});

    // a janela
    auto window = makeShortcutWindow({});
    juce::Component* table = nullptr;
    for (auto* c : inside<juce::Component>(*window))
        if (c->getWidth() == 480) table = c;
    auto* search = inside<juce::TextEditor>(*window).front();
    juce::TextButton *apply = nullptr, *reset = nullptr;
    for (auto* b : inside<juce::TextButton>(*window)) {
        if (b->getButtonText() == "Aplicar") apply = b;
        if (b->getButtonText() == "Desfazer as trocas") reset = b;
    }
    check(table != nullptr && apply != nullptr && reset != nullptr && !reset->isEnabled(), "a janela abre sem trocas");
    search->setText("copiar channel", juce::sendNotificationSync);
    table->mouseDoubleClick(event(*table, {20, 10}, {20, 10}, kLeft));
    table->keyPressed(altNine);
    table->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
    check(reset->isEnabled() && keys::changes().empty(), "a troca espera o Aplicar");
    apply->onClick();
    check(keys::changes().size() == 1 && keys::changes().begin()->second == "Alt+9", "Aplicar passa a valer");
    window = nullptr;
    keys::use({});
    prefs::set("atalhos.modelo", {});
    prefs::set("atalhos.modelos", {});
    keys::source(Place::Rack, {});
}


/** Duas pistas (canais 1 e 2) e a bateria, com um compasso de espera e uma mudança de compasso. */
juce::MemoryBlock midiExample() {
    juce::MidiFile file;
    file.setTicksPerQuarterNote(96);
    using M = juce::MidiMessage;
    juce::MidiMessageSequence head, first, second, drums;
    head.addEvent(M::tempoMetaEvent(600000)); // 100 BPM
    head.addEvent(M::timeSignatureMetaEvent(3, 4));
    head.addEvent(M::timeSignatureMetaEvent(4, 4), 96 * 6);
    first.addEvent(M::textMetaEvent(3, "Baixo"));
    first.addEvent(M::programChange(1, 33));
    first.addEvent(M::noteOn(1, 40, 0.5f), 96 * 3), first.addEvent(M::noteOff(1, 40), 96 * 4);
    first.addEvent(M::noteOn(1, 43, juce::uint8{0}), 96 * 5);
    second.addEvent(M::noteOn(2, 60, 1.0f), 96 * 4), second.addEvent(M::noteOff(2, 60), 96 * 6);
    drums.addEvent(M::noteOn(10, 36, 1.0f), 96 * 3), drums.addEvent(M::noteOff(10, 36), 96 * 3 + 24);
    for (const auto* t : {&head, &first, &second, &drums}) file.addTrack(*t);
    juce::MemoryOutputStream bytes;
    file.writeTo(bytes, 1);
    return bytes.getMemoryBlock();
}

void testMidi() {
    std::printf("\nimportar midi\n");
    const auto bytes = midiExample();
    const auto read = [&](bool zero) {
        juce::MemoryInputStream stream(bytes, false);
        midi::Song song;
        check(midi::read(stream, zero, song).wasOk(), "o arquivo abre");
        return song;
    };
    const auto song = read(false);
    check(song.notes.size() == 3 && song.tracks.size() == 4 && song.tracks[1] == "Baixo" && song.used == 0x203 && song.mixed(), "le as notas, as pistas e os canais");
    check(near(song.tempo, 100) && song.meters.size() == 2 && song.programs[0] == 33 && song.programs[1] == -1, "e o andamento, os compassos e os instrumentos");
    check(near(song.notes[0].note.start, 12) && near(song.notes[0].note.length, 4), "tempos em passos");
    check(read(true).notes.size() == 4, "forca zero vira nota quando se pede");

    midi::Pick how;
    how.realign = true, how.track = 1;
    const auto one = midi::picked(song, how);
    check(one.notes.size() == 1 && near(one.notes[0].note.start, 0) && one.meters.size() == 2 && near(one.meters[1].step, 12), "so a pista escolhida, sem o silencio, com os compassos no lugar");
    how = {};
    how.channels = 0x2;
    check(midi::picked(song, how).notes.size() == 1 && midi::picked(song, how).notes[0].channel == 2, "so os canais escolhidos");

    auto fresh = Project::blank();
    int notes = 0, left = 0;
    check(importMidi(fresh, song, {}, "Musica", &notes, &left).wasOk() && notes == 3 && left == 0, "projeto novo recebe tudo");
    check(fresh.channels.size() == 3 && fresh.channels[0].name == "Baixo" && fresh.channels[0].group == "Musica" && fresh.channels[2].config.type == zest::Instrument::Kick, "um canal por pista, num grupo com o nome do arquivo");
    check(fresh.channels[0].config.insert == 1 && fresh.channels[1].config.insert == 2 && near(fresh.tempo, 100) && fresh.meter.numerator == 3, "cada um num canal do mixer, com o andamento e o compasso do arquivo");
    check(fresh.patterns.size() == 1 && fresh.pattern().name == "Musica" && fresh.pattern().markers.size() == 2, "o pattern vazio recebe as notas e os compassos");

    auto joined = fresh;
    how = {};
    how.fresh = false, how.perTrack = false, how.meters = false, how.mixer = false, how.target = midi::Pick::Out;
    check(importMidi(joined, song, how, "Outra").wasOk() && joined.patterns.size() == 2 && joined.patterns[0].notes.size() == 3 && joined.pattern().markers.empty(), "juntar cria outro pattern e nao mexe no que havia");
    check(joined.channels.size() == 6 && joined.channels[3].name == "Canal 1" && joined.channels[5].plugin == "midi:10" && joined.channels[3].config.insert == 0, "um canal por canal MIDI, na saida MIDI");
    how.channels = 0;
    check(importMidi(joined, song, how, "Nada").failed() && joined.channels.size() == 6, "sem notas escolhidas nada muda");

    using Mods = juce::ModifierKeys;
    midi::Song plain = song;
    plain.notes.resize(1);
    check(midi::asks(song, {}) && !midi::asks(plain, {}) && midi::asks(plain, Mods(Mods::altModifier)) && !midi::asks(song, Mods(Mods::shiftModifier)), "a janela aparece quando ha o que escolher; Alt sempre, Shift nunca");

    // a janela
    midi::Pick got;
    int accepted = 0;
    auto window = makeMidiWindow(song, {}, false, [&](midi::Pick p) { got = p, ++accepted; });
    juce::Component* cells = nullptr;
    for (auto* c : inside<juce::Component>(*window))
        if (c->getWidth() == 201 && c->getHeight() == 43) cells = c;
    check(cells != nullptr && inside<parts::Lamp>(*window).size() == 6 && inside<parts::ListField>(*window).size() == 2, "seis luzes e duas listas");
    dragTo(*cells, {10, 10}, {60, 10});
    click(*cells, {10, 30}, kRight);
    pick(inside<parts::ListField>(*window).front()->fill, "2. Baixo");
    for (auto* l : inside<parts::Lamp>(*window))
        if (l->getTooltip().startsWith("Tira o")) l->onClick();
    inside<juce::TextButton>(*window).back()->onClick();
    check(accepted == 1 && got.channels == (0xffffu & ~0x105u) && got.track == 1 && got.realign && got.fresh, "o que se marca na janela chega ao importar");
    auto score = makeMidiWindow(song, {}, true, {});
    check(inside<parts::Lamp>(*score).size() == 4 && inside<parts::ListField>(*score).size() == 1, "no piano roll ha menos escolhas");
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
/** A janela das configurações: abas, luzes, listas, números, quadros que dobram e tabelas. */
void testSettingsWindow() {
    for (const char* key : {"teste.luz", "teste.lista"}) prefs::set(key, juce::var());
    int number = 5, picked = -1, opened = -1, asked = -1, builds = 0, told = 0;
    parts::Lamp* lamp = nullptr;
    parts::Section* first = nullptr;
    parts::Section* second = nullptr;
    SettingsTable* table = nullptr;
    parts::ListField* list = nullptr;
    NumberBox* box = nullptr;
    std::vector<SettingsWindow::Tab> tabs = {
        {"MIDI", "Aparelhos MIDI de entrada e saída", "midi", 0xff3f9fff, 0, [&](SettingsSheet& s) {
             ++builds;
             first = &s.section("Tela", 120, true);
             lamp = &s.option(52, 39, "Cursor mais visível", "teste.luz", false, [&] { ++told; });
             list = &s.choice(42, 68, 120, "Suavidade do movimento", "teste.lista", 1, {"Menos suave", "Suave¦tela", "Ultrassuave"});
             box = &s.number(42, 97, 38, "Máximo", 1, 100, [&] { return number; }, [&](int v) { number = v; });
             second = &s.section("Avisos", 900, true);
         }},
        {"Arquivo", "Arquivos e pastas", "folder", 0xff3f9fff, 15, [&](SettingsSheet& s) {
             s.section("Outras pastas do browser", 400);
             table = &s.own<SettingsTable>("", std::vector<SettingsTable::Column>{{"Pasta", 300}, {"Nome no browser", 100}}, "folder");
             table->spare = 30;
             table->rows = [] { return std::vector<juce::StringArray>{{"/a", "A"}, {"/b", "B"}}; };
             table->onPick = [&](int row) { picked = row; };
             table->onIcon = [&](int row) { opened = row; };
             table->onMenu = [&](int row) { asked = row; };
             s.put(*table, {36, 27, 590, 200});
             s.follow([&] { table->refresh(); });
         }}};
    SettingsWindow w(std::move(tabs), 0, 2000);
    check(w.getWidth() == 668 && w.getHeight() == 901 && w.chosen() == 0 && builds == 1, "configurações: abre no tamanho da do FL Studio, na aba pedida");
    click(*lamp, lamp->getLocalBounds().getCentre(), kLeft);
    check(prefs::flag("teste.luz", false) && told == 1, "configurações: a luz guarda a escolha e avisa quem usa");
    pick(list->fill, "Ultrassuave");
    check(prefs::number("teste.lista", 1) == 2, "configurações: a lista guarda a escolha");
    w.sheet().sync();
    box->onChange(12);
    check(number == 12, "configurações: o número muda o valor de verdade");
    const int full = w.sheet().getHeight(), below = second->getY();
    click(*first, {5, 5}, kLeft);
    check(first->folded() && second->getY() == below - 99 && w.sheet().getHeight() == full - 99, "configurações: dobrar um quadro sobe os de baixo");
    click(*first, {5, 5}, kLeft);
    check(!first->folded() && second->getY() == below && w.sheet().getHeight() == full, "configurações: abrir de novo devolve o lugar");
    click(w, w.tabArea(1).getCentre(), kLeft);
    check(w.chosen() == 1 && w.tabArea(1).getX() == w.tabArea(0).getRight() + 15, "configurações: clicar na aba troca a página");
    click(*table, table->rowArea(1).getCentre(), kLeft);
    click(*table, table->rowArea(4).getPosition() + juce::Point<int>(8, 8), kLeft);
    click(*table, table->rowArea(0).getCentre(), kRight);
    check(picked == 1 && opened == 4 && asked == 0 && table->chosen() == 0, "configurações: na tabela, a linha, o desenho e o botão direito fazem coisas diferentes");
    SettingsWindow low({{"MIDI", "Geral", "gear", 0xffffffff, 0, [](SettingsSheet& s) { s.section("Tela", 700); }}}, 0, 500);
    check(low.getHeight() == 500 && low.sheet().getHeight() > 500 - 72, "configurações: numa tela baixa a página rola");
    for (const char* key : {"teste.luz", "teste.lista"}) prefs::set(key, juce::var());
}
void testThemes() {
    using skin::shown;
    const juce::Colour ground(0xff4d565c), words(0xffd3d9dd), clip(0xffc85a5a);
    check(shown(ground, {}) == ground, "temas: o padrão não muda cor nenhuma");
    const auto light = skin::kReady[1].mood;
    check(shown(ground, light).getPerceivedBrightness() > 0.6f && shown(words, light, true).getPerceivedBrightness() < 0.4f, "temas: no claro, o fundo clareia e as letras escurecem");
    bool readable = true;
    for (const auto& t : skin::kReady) {
        const float gap = std::abs(shown(ground, t.mood).getPerceivedBrightness() - shown(words, t.mood, true).getPerceivedBrightness());
        readable = readable && gap > 0.25f;
        const auto c = shown(clip, t.mood);
        readable = readable && std::abs(c.getHue() - clip.getHue()) < 0.02f; // a cor que a pessoa deu ao clipe continua a mesma
    }
    check(readable, "temas: em todos dá para ler, e as cores das pistas não mudam de tom");
    skin::Mood m{0.25f, -0.5f, 0.1f, 0.2f, -0.3f, true};
    check(skin::read(skin::written(m)) == m && !(skin::read(juce::var()) == m) && skin::read(juce::var()).plain(), "temas: guardar e abrir devolve os mesmos ajustes");
}
void testTimecodeRates() {
    using namespace midisync;
    const auto& drop = kRates[2];
    check(written(drop, 1799) == 1799 && written(drop, 1800) == 1802 && written(drop, 17981) == 17999 && written(drop, 17982) == 18000, "timecode: com pulos, some 0 e 1 a cada minuto, menos nos dez");
    check(written(kRates[1], 90000) == 90000, "timecode: sem pulos, conta tudo");
}
void testOutsideTools() {
    prefs::set("programas", juce::var());
    outside::save({{"/usr/bin/x", "X", true, false, true}, {"", "", false, false, false}});
    const auto list = outside::all();
    check(list.size() == 2 && list[0].name == "X" && list[0].path && !list[0].project && list[0].startup, "programas de fora: guardam o nome e o que vai junto");
    outside::change(0, [](outside::Tool& t) { t.project = true; });
    outside::change(9, [](outside::Tool& t) { t.project = true; });
    check(outside::at(0).project && outside::at(7).file.isEmpty(), "programas de fora: mudar um lugar que não existe não faz nada");
    prefs::set("programas", juce::var());
}
/** "Ajustar…": o controle grande, nas três formas. */
void testKnobWindow() {
    prefs::set("janela.botao", juce::var());
    double value = 0.5;
    int begins = 0, ends = 0;
    KnobWindow::Target target;
    target.name = "Volume";
    target.read = [&] { return value; };
    target.move = [&](double v) { value = v; };
    target.begin = [&] { ++begins; };
    target.end = [&] { ++ends; };
    KnobWindow window(std::move(target), {300, 300});
    check(window.shape() == KnobWindow::Knob && window.getWidth() == 161 && window.home() == juce::Point<int>(252, 192), "botão grande: abre com o botão perto do mouse");
    dragTo(window, {81, 120}, {81, 90});
    check(near(static_cast<float>(value), 0.56f) && begins == 1 && ends == 1, "botão grande: arrastar para cima aumenta, num gesto só");
    click(window, {81, 120});
    check(begins == 1 && ends == 1, "botão grande: só clicar não muda nada");
    dragTo(window, {81, 120}, {81, 90}, kLeft.withFlags(juce::ModifierKeys::ctrlModifier));
    check(near(static_cast<float>(value), 0.566f), "botão grande: com Ctrl anda dez vezes mais devagar");
    window.reshape(KnobWindow::Upright);
    click(window, {74, 120});
    check(window.getHeight() == 370 && near(static_cast<float>(value), (288.5f - 120) / 224), "fader grande: clicar no trilho leva a tampa até lá");
    window.reshape(KnobWindow::Across);
    dragTo(window, {60, 86}, {900, 86});
    check(near(static_cast<float>(value), 1), "fader deitado: não passa do fim");
}
} // namespace

void testLook() {
    testKnobWindow();
    testSettingsWindow();
    testThemes();
    testTimecodeRates();
    testOutsideTools();
    testColourWindow();
    testSymbols();
    testNameBox();
    testShortNames();
    testFittedFonts();
    testMenuTint();
    testMenuLetters();
    testShortcuts();
    testMidi();
    testBoxes();
}
