// O piano roll usado com o mouse e com o teclado, como uma pessoa usaria.
#include "ui_helpers.hpp"
#include "../app/ChannelWindow.hpp"
#include "../app/Controls.hpp"
#include "../app/PianoRoll.hpp"
#include "../app/Prefs.hpp"
#include "../app/Scales.hpp"

namespace {
using K = juce::KeyPress;
const juce::ModifierKeys kCtrl(juce::ModifierKeys::ctrlModifier), kShift(juce::ModifierKeys::shiftModifier), kAlt(juce::ModifierKeys::altModifier);
const juce::ModifierKeys kMiddle(juce::ModifierKeys::middleButtonModifier);

juce::ModifierKeys with(juce::ModifierKeys a, juce::ModifierKeys b) { return a.withFlags(b.getRawFlags()); }

/** Um piano roll do tamanho em que ele abre, num canal vazio. */
struct Bench {
    Project project;
    History history;
    std::unique_ptr<PianoRoll> made;
    std::vector<int> heard;
    std::vector<float> sought;
    juce::Component desk;
    NameBox names;
    int played = 0;

    Bench() {
        for (const char* key : {"piano.ajustar", "piano.laco", "piano.esquerda", "piano.roda", "piano.carimbo.um", "piano.canal.tipo"}) prefs::set(key, false);
        prefs::set("piano.realce", 1);
        prefs::set("piano.tonica", 0);
        prefs::set("piano.encaixe", static_cast<int>(snap::Main));
        snap::main() = snap::Line;
        project.pattern().notes.clear();
        project.currentChannel = 4;
        desk.setSize(1200, 900);
        made = std::make_unique<PianoRoll>(project);
        roll().onCheckpoint = [this] { history.checkpoint(project); };
        roll().onPreview = [this](int, int key) { heard.push_back(key); };
        roll().onSeek = [this](float step) { sought.push_back(step); };
        roll().onPlay = [this] { ++played; };
        roll().onChannel = [this](int c) {
            project.currentChannel = c;
            roll().refresh();
        };
        roll().host.names = &names;
        desk.addAndMakeVisible(roll());
        desk.addChildComponent(names);
        roll().setSize(974, 755);
        roll().refresh();
    }
    PianoRoll& roll() { return *made; }
    std::vector<zest::Note>& notes() { return project.pattern().notes; }
    std::vector<Marker>& markers() { return project.pattern().markers; }
    juce::Point<int> at(float step, int key) { return roll().pointFor(step, key); }
    bool press(int code, juce::ModifierKeys mods = {}) { return roll().keyPressed(K(code, mods, 0)); }
    void put(float start, int key, float length = 1, int channel = 4) {
        notes().push_back({start, length, channel, key});
        roll().refresh();
    }
    void clear() {
        notes().clear();
        markers().clear();
        project.pattern().loop = Pattern::NoLoop;
        roll().refresh();
        roll().setTool(PianoRoll::Tool::Draw);
    }
    bool choose(const char* item) {
        return pick([this](MenuBuilder& m) { roll().fillOptions(m); }, item);
    }
    void drag(std::vector<juce::Point<int>> path, juce::ModifierKeys mods = kLeft) {
        roll().mouseDown(event(roll(), path.front(), path.front(), mods));
        for (size_t i = 1; i < path.size(); ++i) roll().mouseDrag(event(roll(), path[i], path.front(), mods));
        roll().mouseUp(event(roll(), path.back(), path.front(), mods));
    }
    void wheel(juce::Point<int> p, float by, juce::ModifierKeys mods = {}) {
        juce::MouseWheelDetails w{};
        w.deltaY = by;
        roll().mouseWheelMove(event(roll(), p, p, mods), w);
    }
};

void testDrawing(Bench& b) {
    auto& notes = b.notes();
    click(b.roll(), b.at(2, 48));
    check(notes.size() == 1 && notes[0].channel == 4 && notes[0].key == 48 && near(notes[0].start, 2) && near(notes[0].length, 2), "lápis: um clique põe uma nota de dois passos");
    check(!b.heard.empty() && b.heard.back() == 48 && b.roll().selection().empty(), "a nota nova toca e não fica escolhida");
    dragTo(b.roll(), b.at(2.5f, 48), b.at(6.5f, 52));
    check(notes.size() == 1 && notes[0].key == 52 && near(notes[0].start, 6) && b.heard.back() == 52, "arrastar move a nota e toca a tecla nova");
    const auto edge = b.at(8, 52).translated(-5, 0);
    dragTo(b.roll(), edge, edge.translated(24 * 3, 0));
    check(near(notes[0].length, 5) && near(notes[0].start, 6), "a ponta direita muda o tamanho");
    click(b.roll(), b.at(0, 40));
    check(notes.size() == 2 && near(notes[1].length, 5), "a próxima nota sai do último tamanho");
    b.roll().mouseDown(event(b.roll(), b.at(20, 45), b.at(20, 45), kLeft));
    b.roll().mouseDrag(event(b.roll(), b.at(22, 47), b.at(20, 45), kLeft));
    check(notes.size() == 3 && near(notes[2].start, 22) && notes[2].key == 47, "com o botão ainda apertado, a nota nova anda junto");
    b.roll().mouseUp(event(b.roll(), b.at(22, 47), b.at(20, 45), kLeft));
    b.history.undo(b.project);
    b.roll().refresh();
    check(notes.size() == 2, "criar e arrastar é um passo só do desfazer");
    click(b.roll(), b.at(1, 40), kRight);
    check(notes.size() == 1, "o botão direito apaga");

    b.clear();
    b.put(4, 50, 2);
    b.drag({b.at(4.5f, 50), b.at(4.5f, 50).translated(8, 0)}, with(kLeft, kAlt));
    check(std::abs(notes[0].start - (4 + 8 / 24.0f)) < 0.03f, "Alt solta do encaixe, de tique em tique");
    b.clear();
    b.put(4, 50, 2);
    dragTo(b.roll(), b.at(4.5f, 50), b.at(8.5f, 53), with(kLeft, kShift));
    check(notes.size() == 2 && notes[0].key == 50 && near(notes[0].start, 4) && notes[1].key == 53 && near(notes[1].start, 8), "Shift e arrastar deixa a nota e leva uma cópia");
    b.clear();
    dragTo(b.roll(), b.at(4, 50), b.at(10, 50), with(kLeft, kShift));
    check(notes.size() == 1 && near(notes[0].length, 6), "Shift no vazio e arrastar dá o tamanho");
}

void testBrushes(Bench& b) {
    auto& notes = b.notes();
    b.clear();
    click(b.roll(), b.at(0, 60)); // a última nota fica com um passo
    dragTo(b.roll(), b.at(6, 60).translated(-5, 0), b.at(1, 60).translated(-5, 0));
    b.clear();
    b.put(4, 44, 1);
    b.press('B');
    dragTo(b.roll(), b.at(0, 44), b.at(8, 47));
    check(std::all_of(notes.begin(), notes.end(), [](const zest::Note& n) { return n.key == 44; }) && notes.size() > 2, "pincel: a fila fica na tecla do primeiro clique");
    int at4 = 0;
    for (const auto& n : notes) at4 += near(n.start, 4) ? 1 : 0;
    check(at4 == 1 && !b.roll().selection().empty(), "o pincel não cobre o que já existe e deixa a fila escolhida");
    b.clear();
    b.press('B');
    b.drag({b.at(0.5f, 50), b.at(1.5f, 51), b.at(2.5f, 52), b.at(3.5f, 53)}, with(kLeft, kShift));
    bool alone = notes.size() >= 2;
    for (size_t i = 0; i < notes.size(); ++i)
        for (size_t k = i + 1; k < notes.size(); ++k) alone = alone && !(notes[i].start < notes[k].start + notes[k].length - 0.01f && notes[k].start < notes[i].start + notes[i].length - 0.01f);
    check(alone, "pincel com Shift: uma nota por vez");
    b.clear();
    b.press('N');
    dragTo(b.roll(), b.at(0, 50), b.at(3.5f, 50));
    check(notes.size() == 4 && near(notes[1].length, 1), "pincel de bateria: uma nota em cada divisão");
    click(b.roll(), b.at(1.3f, 50));
    check(notes.size() == 4 && notes[1].muted, "com ele, clicar numa nota silencia");
    b.press('T');
    b.drag({b.at(0.5f, 50), b.at(3.5f, 50)});
    check(notes[0].muted && notes[1].muted && notes[2].muted && notes[3].muted, "a ferramenta de silenciar vale para todas por onde passa");
    b.press('D');
    b.drag({b.at(1.5f, 50), b.at(3.5f, 50)});
    check(notes.size() == 1, "a de excluir também");
    b.clear();
    b.put(0, 50, 4);
    b.press('C');
    dragTo(b.roll(), b.at(2, 51), b.at(2, 49));
    check(notes.size() == 2 && near(notes[0].length, 2) && near(notes[1].start, 2), "fatiar corta onde a linha passa");
    b.clear();
    b.put(0, 50, 4);
    b.press('C');
    click(b.roll(), b.at(1, 50), with(kLeft, kShift));
    check(notes.size() == 2 && near(notes[0].length, 1), "fatiar com Shift corta a nota na hora");
}

void testChoosing(Bench& b) {
    auto& notes = b.notes();
    b.clear();
    b.put(2, 50), b.put(4, 52), b.put(6, 54);
    b.press('E');
    dragTo(b.roll(), b.at(1, 55), b.at(5, 51).translated(-3, 0));
    check(b.roll().selection().size() == 1, "a caixa pega o que ela encosta");
    dragTo(b.roll(), b.at(1, 56), b.at(9, 48));
    check(b.roll().selection().size() == 3, "e todas, se couberem");
    b.press('P');
    dragTo(b.roll(), b.at(1, 53), b.at(5, 49), with(kLeft, kCtrl));
    check(b.roll().selection().size() == 2, "Ctrl escolhe com qualquer ferramenta");
    dragTo(b.roll(), b.at(5.9f, 55), b.at(9, 53), with(with(kLeft, kCtrl), kShift));
    check(b.roll().selection().size() == 3, "com Shift, soma");
    dragTo(b.roll(), b.at(2.5f, 50), b.at(3.5f, 51));
    check(near(notes[0].start, 3) && near(notes[1].start, 5) && near(notes[2].start, 7) && notes[2].key == 55, "as escolhidas andam juntas");
    // a alça à direita das escolhidas
    const auto handle = b.at(8, 53).translated(29, 0);
    dragTo(b.roll(), handle, handle.translated(5 * 24, 0));
    check(near(notes[0].start, 3) && near(notes[1].start, 7) && near(notes[2].length, 2), "a alça estica os começos e os tamanhos");
    click(b.roll(), b.at(16, 58), kRight);
    check(b.roll().selection().empty() && notes.size() == 3, "o direito no vazio tira a escolha");
    check(b.press('A', kCtrl) && b.roll().selection().size() == 3 && b.press('D', kCtrl) && b.roll().selection().empty(), "Ctrl+A e Ctrl+D");
    b.roll().select({0, 1});
    check(b.press('G', kShift) && notes[0].group != 0 && notes[0].group == notes[1].group && notes[2].group == 0, "Shift+G agrupa");
    b.roll().select({});
    dragTo(b.roll(), {b.at(notes[0].start, notes[0].key).translated(4, 0)}, {b.at(notes[0].start, notes[0].key).translated(28, 0)});
    check(near(notes[0].start, 4) && near(notes[1].start, 8), "o grupo anda inteiro");
    b.roll().select({0, 1});
    check(b.press('G', kAlt) && notes[0].group == 0, "Alt+G desagrupa");
    b.roll().select({0});
    check(b.press('I', kShift) && b.roll().selection() == edit::Selection({1, 2}), "Shift+I inverte a escolha");
}

void testKeys(Bench& b) {
    auto& notes = b.notes();
    b.clear();
    b.put(2, 50), b.put(4, 52);
    check(b.press('c', kCtrl) && b.press('v', kCtrl) && notes.size() == 4 && b.roll().selection().size() == 2, "Ctrl+C e Ctrl+V: as coladas ficam escolhidas");
    check(near(notes[2].start, 2), "sem rolar a tela, elas entram no mesmo lugar");
    check(b.press(K::upKey, kCtrl) && notes[2].key == 62 && notes[0].key == 50, "Ctrl+seta sobe uma oitava só as escolhidas");
    check(b.press(K::deleteKey) && notes.size() == 2, "Del apaga as escolhidas");
    check(b.press('b', kCtrl) && notes.size() == 4 && near(notes[2].start, 5) && near(notes[3].start, 7), "Ctrl+B põe a cópia depois do fim");
    check(b.press(K::rightKey, kShift) && near(notes[2].start, 6) && near(notes[0].start, 2), "Shift+seta anda um encaixe");
    check(b.press(K::downKey, kShift) && notes[2].key == 49, "e desce um semitom");
    check(b.press(K::rightKey, kAlt) && notes[2].start > 6 && notes[2].start < 6.1f, "Alt+seta anda um pixel");
    b.roll().select({});
    check(b.press(K::deleteKey) && notes.empty(), "sem escolha, Del vale para todas");
    b.put(0, 50, 3), b.put(4, 52, 0.5f);
    check(b.press('D', kShift) && near(notes[0].length, 1) && near(notes[1].length, 0.5f), "Shift+D encurta para o encaixe");
    check(b.press('L', kCtrl) && near(notes[0].length, 4), "Ctrl+L liga uma nota na outra");
    b.clear();
    b.put(0.4f, 50, 1.2f);
    check(b.press('Q', kShift) && near(notes[0].start, 0) && near(notes[0].length, 1.2f), "Shift+Q acerta só o começo");
    b.clear();
    b.put(0, 50, 4);
    check(b.press('U', kCtrl) && notes.size() == 4 && b.press('G', kCtrl) && notes.size() == 1 && near(notes[0].length, 4), "Ctrl+U pica e Ctrl+G cola");
    check(b.press('M', kAlt) && notes[0].muted && b.press('M', with(kShift, kAlt)) && !notes[0].muted, "Alt+M silencia e Shift+Alt+M reativa");
    check(!b.press(K::spaceKey) && !b.press('z', kCtrl) && !b.press(K::escapeKey), "Espaço, Ctrl+Z e Esc são da janela principal");
    b.roll().typingActive = [] { return true; };
    check(!b.press('B') && b.roll().tool() == PianoRoll::Tool::Draw && b.press('B', kShift) && b.roll().tool() == PianoRoll::Tool::Paint, "tocando pelo teclado, a letra é uma nota e Shift troca de ferramenta");
    b.roll().typingActive = nullptr;
}

void testStamps(Bench& b) {
    auto& notes = b.notes();
    b.clear();
    check(b.choose("Maior"), "o carimbo de acorde maior está no menu");
    click(b.roll(), b.at(0, 48));
    check(notes.size() == 3 && notes[0].key == 48 && notes[1].key == 52 && notes[2].key == 55 && notes[0].group != 0 && b.roll().selection().size() == 3, "o acorde entra agrupado e escolhido");
    prefs::set("piano.carimbo.um", true);
    b.choose("Rufo rápido crescente");
    b.clear();
    click(b.roll(), b.at(4, 50));
    check(notes.size() == 8 && near(notes[0].velocity, 36 / 127.0f) && near(notes[7].velocity, 100 / 127.0f) && near(notes[1].start, 4.125f), "o rufo cresce dentro do passo");
    click(b.roll(), b.at(8, 60));
    check(notes.size() == 9, "com \"Só uma vez\", o próximo clique põe uma nota só");
    prefs::set("piano.carimbo.um", false);
    b.clear();
    b.choose("Preencher a cada 4 passos");
    click(b.roll(), b.at(0, 50));
    check(notes.size() == 4 && near(notes[3].start, 12), "preencher vai até o fim do compasso");
    b.clear();
    b.choose("Acorde automático (de cima para baixo)");
    click(b.roll(), b.at(0, 60));
    int top = 0;
    for (const auto& n : notes) top = juce::jmax(top, n.key);
    check(notes.size() == 3 && top == 60 && b.roll().selection().empty(), "acorde automático: a tecla clicada é a mais aguda");
    check(b.markers().size() == 1 && b.markers()[0].kind == Marker::Key && b.markers()[0].b == 3 + scales::kMajor && b.roll().scale(0).scale == scales::kMajor, "sem escala, entra um marcador de tom em dó maior");
    b.press('N', kShift);
    b.clear();
    for (int beat = 0; beat < 4; ++beat) b.put(static_cast<float>(beat * 4), 72, 4);
    if (auto* stamp = hinted<ToolButton>(b.roll().leftTools(), "Carimbo")) stamp->onMenu();
    bool below = notes.size() == 4 + 4 * 3;
    for (size_t i = 4; i < notes.size(); ++i) below = below && notes[i].key < 72 && near(notes[i].length, 4);
    check(below, "o direito no carimbo põe um acorde por tempo embaixo da melodia");
}

void testRulerAndLane(Bench& b) {
    auto& notes = b.notes();
    auto& roll = b.roll();
    b.clear();
    const int ruler = 30;
    click(roll, {b.at(8, 48).x + 3, ruler});
    check(!b.sought.empty() && near(b.sought.back(), 8), "um clique na régua leva a música para lá");
    b.put(2, 50), b.put(9, 52), b.put(14, 53);
    dragTo(roll, {b.at(8, 48).x, ruler}, {b.at(12, 48).x, ruler}, with(kLeft, kCtrl));
    check(roll.selection() == edit::Selection({1}), "Ctrl na régua escolhe um tempo e as notas dele");
    check(b.press(K::rightKey, kCtrl) && roll.selection() == edit::Selection({2}), "Ctrl+seta passa para o tempo seguinte");
    b.press(K::leftKey, kCtrl);
    check(b.press(K::deleteKey, kCtrl) && notes.size() == 2 && near(notes[1].start, 10), "Ctrl+Del tira o tempo escolhido");
    check(b.press(K::insertKey, kCtrl) && near(notes[1].start, 14), "Ctrl+Ins abre o espaço");
    click(roll, {b.at(8, 48).x, ruler}, kRight);

    // a faixa de controle
    b.clear();
    b.put(2, 50), b.put(6, 52), b.put(10, 53);
    click(roll, {b.at(2, 50).x + 20, roll.levelPoint(2, 0.25f).y});
    check(std::abs(notes[0].velocity - 0.25f) < 0.01f && notes[1].velocity > 0.5f, "um clique na faixa muda a nota mais perto");
    b.drag({roll.levelPoint(2, 1), roll.levelPoint(6, 0.5f), roll.levelPoint(10, 0)});
    check(notes[0].velocity > 0.98f && std::abs(notes[1].velocity - 0.5f) < 0.02f && notes[2].velocity < 0.02f, "arrastar desenha os níveis");
    b.drag({roll.levelPoint(2, 0.01f), roll.levelPoint(10, 0.99f)}, kRight);
    check(notes[0].velocity < 0.02f && std::abs(notes[1].velocity - 0.5f) < 0.03f && notes[2].velocity > 0.95f, "o botão direito desenha uma reta");
    click(roll, roll.levelPoint(2, 0.4f), with(kLeft, kAlt));
    check(near(notes[0].velocity, tools::usualLevel(tools::Velocity)), "Alt volta ao valor de fábrica");
    check(b.choose("Pan da nota") && roll.level() == tools::Pan, "a faixa troca de nível pelo menu");
    click(roll, roll.levelPoint(6, 0.0f).translated(0, -1));
    check(notes[1].pan < -0.95f, "embaixo, o pan é a esquerda");
    check(b.press('F') && roll.level() == tools::Velocity, "F passa para o próximo nível");
}

void testView(Bench& b) {
    auto& roll = b.roll();
    b.clear();
    b.put(0, 48), b.put(4, 50);
    const auto beat = [&] { return b.at(4, 48).x - b.at(0, 48).x; };
    const juce::Point<int> middle(300, 300);
    const int before = beat();
    b.wheel(middle, 0.5f, kCtrl);
    check(beat() > before && beat() < before * 1.3f, "Ctrl+roda aumenta o zoom aos poucos");
    b.wheel(middle, -0.5f, kCtrl);
    check(std::abs(beat() - before) <= 1, "e volta");
    const int y = b.at(0, 48).y;
    b.wheel(middle, 0.5f);
    check(b.at(0, 48).y == y + 3 * 18, "a roda anda três linhas");
    b.wheel(middle, -0.5f);
    check(b.press('1', kShift) && beat() == 12 && b.press('3', kShift) && beat() == 96, "Shift+1 e Shift+3: 3 e 24 pixels por passo");
    check(b.press('!', kShift) && beat() == 12, "no Linux a mesma tecla chega como o sinal de cima");
    check(b.press('6', kShift) && beat() == 128 && roll.tool() == PianoRoll::Tool::Drums, "Shift+6: quadrados grandes e o pincel de bateria");
    b.press('P');
    b.press('3', kShift);
    b.press(K::pageUpKey);
    check(beat() > 100, "PgUp aproxima");
    b.press('3', kShift);

    click(roll, {20, b.at(0, 48).y});
    check(b.heard.back() == 48, "o teclado do lado toca a nota");
    const bool hidden = prefs::flag("piano.faixa.oculta");
    b.press(K::returnKey, kShift);
    check(prefs::flag("piano.faixa.oculta") != hidden && b.press(K::returnKey, kShift), "Shift+Enter esconde e mostra a faixa");

    // tocando: a linha verde, e a tecla que soa acesa
    b.sought.clear();
    roll.setPlayhead(4.5f);
    const auto shot = roll.createComponentSnapshot(roll.getLocalBounds(), true, 1);
    const auto line = shot.getPixelAt(b.at(4.5f, 48).x - 1, 100);
    const auto lit = shot.getPixelAt(30, b.at(0, 50).y), quiet = shot.getPixelAt(30, b.at(0, 48).y);
    check(line.getGreen() > 200 && line.getRed() < 190, "a linha de onde está tocando aparece no lugar");
    check(lit.getRed() > 200 && lit.getBlue() < 140 && quiet.getBlue() > 140, "a tecla que toca acende");
    roll.follow = 1;
    roll.setPlayhead(40);
    check(b.at(40, 48).x < 100 && b.at(40, 48).x >= 74, "com a rolagem automática, a grade pula para onde está tocando");
    roll.follow = 0;
    roll.setPlayhead(0, false);
    b.press('0', kShift);

    // a outra ferramenta: escutar por onde o mouse passa
    b.press('Y');
    b.sought.clear();
    b.drag({b.at(3, 50), b.at(5, 50)});
    check(b.played > 0 && !b.sought.empty() && std::abs(b.sought.back() - 5) < 0.1f, "a ferramenta de reproduzir toca de onde o mouse está");
    b.press('P');
}

void testMarkers(Bench& b) {
    auto& roll = b.roll();
    b.clear();
    b.put(0, 48), b.put(16, 50), b.put(18, 52);
    b.press('T', kCtrl);
    b.press('T', kCtrl);
    check(b.markers().size() == 2 && b.markers()[0].name == "Auto" && b.markers()[1].name == "Auto #2", "Ctrl+T põe marcadores com nome próprio");
    b.markers().clear();
    check(b.press('T', kAlt) && b.names.isVisible(), "Alt+T pede o nome");
    b.names.editor().setText("Refrao");
    b.names.close(true);
    check(b.markers().size() == 1 && b.markers()[0].name == "Refrao", "e o marcador entra com ele");
    b.markers().push_back({16, "Ponte"});
    b.markers().push_back({32, "Fim"});
    roll.refresh();
    check(b.notes()[0].start < 0.1f, "marcadores não mexem nas notas");
    // o clique numa etiqueta leva a música; arrastar muda de lugar
    const juce::Point<int> flag(b.at(16, 48).x + 6, 50);
    b.sought.clear();
    click(roll, flag);
    check(!b.sought.empty() && near(b.sought.back(), 16), "um clique no marcador leva a música para ele");
    dragTo(roll, flag, flag.translated(4 * 24, 0));
    check(near(b.markers()[1].step, 20), "arrastar muda o marcador de lugar");
    b.markers()[1].step = 16;
    // tom: dali para a frente a grade usa outra escala
    b.markers().push_back({16, {}, Marker::Key, 2, 3 + scales::kMinor});
    roll.refresh();
    check(roll.scale(0).scale < 0 && roll.scale(20).root == 2 && roll.scale(20).scale == scales::kMinor, "um marcador de tom vale dali para a frente");
    b.choose("Excluir");
    check(b.notes().empty(), "Editar › Excluir apaga as notas, não os marcadores");
    b.clear();
}

void testLoopAndGhosts(Bench& b) {
    auto& roll = b.roll();
    b.clear();
    b.put(0, 48), b.put(2, 50, 1, 0), b.put(3, 51, 1, 1);
    auto* loop = hinted<ToolButton>(roll.leftTools(), "Modo de repetição");
    check(loop != nullptr, "o botão da repetição está no título");
    if (loop != nullptr) loop->onClick();
    check(b.project.pattern().loop != Pattern::NoLoop, "ele liga a repetição por canal");
    if (loop != nullptr) loop->onClick();
    check(b.project.pattern().loop == Pattern::NoLoop, "e desliga");
    roll.nextChannel(1, false);
    check(b.project.currentChannel == 0, "a roda no nome passa para o próximo canal com notas");
    roll.nextChannel(1, true);
    roll.nextChannel(1, true);
    check(b.project.currentChannel == 2, "com Ctrl, passa por todos");
    b.project.currentChannel = 4;
    roll.refresh();
    b.roll().mouseDown(event(roll, b.at(2.5f, 50), b.at(2.5f, 50), kRight));
    b.roll().mouseUp(event(roll, b.at(2.5f, 50), b.at(2.5f, 50), kRight));
    check(b.notes().size() == 3, "o direito numa nota fantasma não apaga nada");
    b.choose("Fantasmas editáveis");
    click(roll, b.at(3.5f, 51), kRight);
    check(b.notes().size() == 2, "com \"Fantasmas editáveis\", apaga");
    b.choose("Fantasmas editáveis");
    b.clear();
}

void testMenus(Bench& b) {
    MenuBuilder m;
    b.clear();
    b.put(0, 48);
    b.roll().fillOptions(m);
    juce::StringArray first;
    int all = 0, off = 0;
    for (juce::PopupMenu::MenuItemIterator it(m.menu); it.next();)
        if (!it.getItem().isSeparator) first.add(it.getItem().text);
    for (juce::PopupMenu::MenuItemIterator it(m.menu, true); it.next();) {
        const auto& item = it.getItem();
        if (item.isSeparator || item.isSectionHeader || item.subMenu != nullptr) continue;
        ++all;
        if (!item.isEnabled) ++off;
    }
    const juce::StringArray wanted = juce::StringArray::fromLines(juce::String::fromUTF8("Arquivo\nEditar\nFerramentas\nCarimbo\nExibir\nEncaixe\nSelecionar\nGrupo\nZoom\nMarcadores de tempo\nCanal em foco\nControle em foco\n"
                                                                                        "Suavizar ao desenhar\nOuvir as notas durante a música\nCentralizar\nJanela solta"));
    check(first == wanted, "o menu de opções tem os mesmos itens, na mesma ordem");
    check(all > 300, "todos os submenus estão montados");
    check(off > 4 && off < 20, "o que precisa de um tempo escolhido fica apagado");
}

void testKeyNames(Bench& b) {
    b.clear();
    b.project.channels[4].keyNames[48] = "Bumbo";
    const juce::TemporaryFile file(".zestproj");
    auto copy = std::make_unique<Project>();
    check(b.project.save(file.getFile()).wasOk() && copy->load(file.getFile()).wasOk() && copy->channels[4].keyNames.count(48) == 1, "os nomes das teclas ficam no projeto");
}
} // namespace

void testPianoRoll() {
    auto bench = std::make_unique<Bench>();
    testDrawing(*bench);
    testBrushes(*bench);
    testChoosing(*bench);
    testKeys(*bench);
    testStamps(*bench);
    testRulerAndLane(*bench);
    testView(*bench);
    testMarkers(*bench);
    testLoopAndGhosts(*bench);
    testMenus(*bench);
    testKeyNames(*bench);
}
