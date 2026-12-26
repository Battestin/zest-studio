// A Playlist usada com o mouse e com o teclado, como uma pessoa usaria. Os números vêm do que o FL Studio faz na tela.
#include "playlist_bench.hpp"

namespace {
using Tool = Playlist::Tool;
using Starts = std::vector<float>;
const auto kCtrlShift = with(kCtrl, kShift);

/** Os começos dos blocos de uma pista, em ordem. */
Starts startsOn(const Project& p, int t) {
    Starts out;
    for (const auto& c : p.clips)
        if (c.track == t) out.push_back(c.start);
    std::sort(out.begin(), out.end());
    return out;
}
bool same(const Starts& a, const Starts& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](float x, float y) { return near(x, y); });
}
int chosenCount(const Project& p) {
    return static_cast<int>(std::count_if(p.clips.begin(), p.clips.end(), [](const Clip& c) { return c.chosen; }));
}

void testPutting(Stage& s) {
    s.clear();
    click(s.roll(), s.body(5.5f, 0));
    check(s.clips().size() == 1 && near(s.clip(0).start, 5) && near(s.clip(0).length, 16) && s.clip(0).track == 0 && s.clip(0).chosen, "pincel: um clique põe o pattern no começo da divisão e ele fica escolhido");
    s.undo();
    check(s.clips().empty(), "pôr um bloco é um passo só do desfazer");

    s.put(16, 1);
    s.drag({s.body(0.5f, 1), s.body(20, 1), s.body(49.5f, 2)});
    check(same(startsOn(s.project, 1), {0, 16, 32, 48}) && startsOn(s.project, 2).empty() && chosenCount(s.project) == 3, "pincel: arrastar enche a pista do primeiro clique, um encostado no outro, sem cobrir o que já existe");
    s.clear();
    s.drag({s.body(40.5f, 1), s.body(2, 1)});
    check(same(startsOn(s.project, 1), {8, 24, 40}), "pincel: para a esquerda, a fila também encosta");

    s.clear();
    s.roll().setTool(Tool::Draw);
    s.put(16, 2);
    s.drag({s.body(2.5f, 1), s.body(12.5f, 2)});
    check(s.clips().size() == 2 && near(s.clip(1).start, 12) && s.clip(1).track == 2, "lápis: o bloco novo anda junto do mouse e pode cobrir outro");
    s.undo();
    check(s.clips().size() == 1, "criar e arrastar é um passo só do desfazer");
    s.clear();
    s.drag({s.body(0.5f, 0), s.body(40, 0)}, with(kLeft, kShift));
    check(s.clips().size() == 1, "pincel com Shift: vale o lápis");
    s.clear();
    s.roll().setTool(Tool::Draw);
    s.drag({s.body(0.5f, 0), s.body(40, 0)}, with(kLeft, kShift));
    check(s.clips().size() == 3, "lápis com Shift: vale o pincel");

    s.clear();
    click(s.roll(), s.body(3, 0).translated(7, 0), with(kLeft, kAlt));
    check(s.clips().size() == 1 && std::abs(s.clip(0).start - (3 + 8 / 12.0f)) < 0.05f, "Alt põe fora do encaixe");

    s.clear();
    s.put(0, 0);
    s.drag({s.body(15.8f, 0), s.body(7.8f, 0)});
    click(s.roll(), s.body(30.5f, 1));
    check(near(s.clip(0).length, 8) && s.clips().size() == 2 && near(s.clip(1).length, 8), "o próximo clique usa o tamanho do último bloco mexido");
    s.roll().choose({ClipSource::Pattern, 1});
    click(s.roll(), s.body(50.5f, 1));
    check(s.clips().size() == 3 && s.clip(2).pattern == 1 && near(s.clip(2).length, 16), "outro conteúdo tem o tamanho dele");

    s.clear();
    s.track(3).content = {ClipSource::Pattern, 1};
    s.roll().refresh();
    click(s.roll(), s.body(4.5f, 3));
    check(s.clips().size() == 1 && s.clip(0).pattern == 1, "uma pista presa a um conteúdo recebe o conteúdo dela");
}

void testMoving(Stage& s) {
    s.clear();
    s.put(1.25f, 0);
    s.drag({s.title(8, 0), s.title(13.3f, 2)});
    check(near(s.clip(0).start, 6.25f) && s.clip(0).track == 2, "mover: o bloco anda em divisões a partir de onde estava, e troca de pista");
    s.drag({s.body(8, 2), s.body(8, 2).translated(7, 0)}, with(kLeft, kAlt));
    check(std::abs(s.clip(0).start - (6.25f + 7 / 12.0f)) < 0.05f, "mover: Alt solta do encaixe");

    s.clear();
    s.put(0, 0);
    s.drag({s.title(4, 0), s.title(9, 2)}, kLeft, with(kLeft, kShift));
    check(near(s.clip(0).start, 5) && s.clip(0).track == 0 && s.clips().size() == 1, "mover: Shift apertado no caminho prende a pista");
    s.drag({s.title(8, 0), s.title(14, 2)}, kLeft, with(kLeft, kCtrl));
    check(near(s.clip(0).start, 5) && s.clip(0).track == 2, "mover: Ctrl apertado no caminho prende o tempo");

    s.clear();
    s.put(0, 0);
    s.drag({s.title(4, 0), s.title(24, 1)}, with(kLeft, kShift));
    check(s.clips().size() == 2 && near(s.clip(0).start, 0) && s.clip(0).track == 0 && near(s.clip(1).start, 20) && s.clip(1).track == 1, "Shift e arrastar deixa o bloco e leva uma cópia");
    s.undo();
    check(s.clips().size() == 1, "copiar arrastando é um passo só do desfazer");

    s.clear();
    s.put(0, 0), s.put(20, 1), s.put(40, 2);
    s.roll().select({0, 1});
    s.drag({s.title(24, 1), s.title(28, 2)});
    check(near(s.clip(0).start, 4) && s.clip(0).track == 1 && near(s.clip(1).start, 24) && s.clip(1).track == 2 && near(s.clip(2).start, 40), "os escolhidos andam juntos e os outros ficam");
    s.drag({s.title(8, 1), s.title(1, 0).translated(0, -20)});
    check(near(s.clip(0).start, 0) && near(s.clip(1).start, 20) && s.clip(0).track == 0, "nenhum passa do começo da música nem da primeira pista");
}

void testEdges(Stage& s) {
    s.clear();
    s.put(4, 0);
    s.drag({s.body(19.8f, 0), s.body(13.8f, 0)});
    check(near(s.clip(0).length, 10) && near(s.clip(0).start, 4), "a ponta direita muda o tamanho");
    s.drag({s.body(4.2f, 0), s.body(7.2f, 0)});
    check(near(s.clip(0).start, 7) && near(s.clip(0).skip, 3) && near(s.clip(0).length, 7), "a ponta esquerda corta o começo sem andar com as notas");
    s.drag({s.body(7.2f, 0), s.body(0.2f, 0)});
    check(near(s.clip(0).start, 4) && near(s.clip(0).skip, 0), "e para no começo do conteúdo");
    s.press(K::homeKey, with(kCtrl, kAlt));
    s.drag({s.body(4.2f, 0), s.body(7.2f, 0)});
    check(near(s.clip(0).start, 7) && near(s.clip(0).skip, 0), "Ctrl+Alt+Home desliga a ponta esquerda: ela passa a mover");
    s.press(K::homeKey, with(kCtrl, kAlt));

    s.clear();
    s.put(0, 0), s.put(12, 0);
    s.drag({s.body(12.2f, 0), s.body(16.2f, 0)}); // o segundo começa no passo 4 do conteúdo dele
    s.drag({s.body(15.8f, 0), s.body(13.8f, 0)}, with(kLeft, kShift));
    check(near(s.clip(0).length, 14) && near(s.clip(1).start, 14) && near(s.clip(1).skip, 2) && near(s.clip(1).length, 14), "Shift na emenda leva as pontas dos dois blocos juntas");
    s.clear();
    s.put(0, 0), s.put(0, 1);
    s.roll().select({0, 1});
    s.drag({s.body(15.8f, 0), s.body(9.8f, 0)});
    check(near(s.clip(0).length, 10) && near(s.clip(1).length, 10), "a ponta de um escolhido muda todos os escolhidos");
}

void testChoosing(Stage& s) {
    s.clear();
    s.put(0, 0), s.put(20, 0, 16, 1), s.put(0, 2), s.put(20, 2);
    click(s.roll(), s.body(4, 0), with(kLeft, kCtrl));
    check(s.roll().selected() == Playlist::Chosen{0}, "Ctrl e clique escolhe só ele");
    click(s.roll(), s.body(24, 2), with(kLeft, kCtrlShift));
    check(s.roll().selected() == Playlist::Chosen{0, 3}, "Ctrl+Shift e clique soma");
    click(s.roll(), s.body(4, 0), with(kLeft, kCtrlShift));
    check(s.roll().selected() == Playlist::Chosen{3}, "e tira quem já estava");
    s.drag({s.body(38, 3), s.body(24, 0)}, with(kLeft, kCtrl));
    check(s.roll().selected() == Playlist::Chosen{1, 3}, "Ctrl e arrastar: os blocos que a caixa encosta");
    s.drag({s.body(-0.1f + 17, 0), s.body(10, 1)}, with(kLeft, kCtrlShift));
    check(s.roll().selected() == Playlist::Chosen{0, 1, 3}, "Ctrl+Shift e arrastar soma a caixa aos que já estavam");
    click(s.roll(), s.body(18, 1), kRight);
    check(chosenCount(s.project) == 0 && s.clips().size() == 4, "o botão direito no vazio tira a escolha");

    s.roll().setTool(Tool::Select);
    s.drag({s.body(17, 1), s.body(2, 2)});
    check(s.roll().selected() == Playlist::Chosen{2}, "a ferramenta de escolher faz a caixa sem Ctrl");
    click(s.roll(), s.body(24, 0), kRight);
    check(s.clips().size() == 4, "e com ela o botão direito não apaga");
    s.drag({s.title(17, 0), s.title(40, 0), s.body(40, 1), s.body(17, 1), s.title(17, 0)}, with(kLeft, kAlt));
    check(s.roll().selected() == Playlist::Chosen{1}, "com Alt a escolha é à mão livre");

    s.press('A', kCtrl);
    check(chosenCount(s.project) == 4, "Ctrl+A escolhe tudo");
    s.press('D', kCtrl);
    check(chosenCount(s.project) == 0, "Ctrl+D solta tudo");
    s.roll().choose({ClipSource::Pattern, 0});
    s.press('C', kShift);
    check(s.roll().selected() == Playlist::Chosen{0, 2, 3}, "Shift+C escolhe os blocos do conteúdo escolhido");
    s.press('I', kShift);
    check(s.roll().selected() == Playlist::Chosen{1}, "Shift+I inverte");

    s.roll().select({0, 2});
    s.press('G', kShift);
    s.press('D', kCtrl);
    s.roll().setTool(Tool::Paint);
    s.drag({s.title(4, 0), s.title(6, 0)});
    check(s.clip(0).group != 0 && near(s.clip(0).start, 2) && near(s.clip(2).start, 2) && near(s.clip(3).start, 20), "Shift+G agrupa: um anda, o grupo anda");
    s.press('G', kAlt);
    check(s.clip(0).group == 0 && s.clip(2).group == 0, "Alt+G desfaz o grupo");
}

void testErasing(Stage& s) {
    s.clear();
    for (int i = 0; i < 4; ++i) s.put(static_cast<float>(i * 16), 0);
    click(s.roll(), s.body(20, 0), kRight);
    check(same(startsOn(s.project, 0), {0, 32, 48}), "o botão direito apaga o bloco");
    s.drag({s.body(4, 0), s.body(40, 0)}, kRight);
    check(same(startsOn(s.project, 0), {48}), "e, arrastando, os que o mouse atravessa");
    s.undo();
    check(s.clips().size() == 3, "apagar arrastando é um passo só do desfazer");
    s.press('D');
    click(s.roll(), s.body(4, 0));
    check(same(startsOn(s.project, 0), {32, 48}), "ferramenta de apagar");
    s.drag({s.body(20, 1), s.body(40, 0)}, with(kLeft, kShift));
    check(s.clips().size() == 2 && chosenCount(s.project) == 1, "com Shift ela faz a caixa de escolha");
    s.press(K::deleteKey);
    check(same(startsOn(s.project, 0), {48}), "Delete apaga os escolhidos");

    s.clear();
    s.put(0, 0), s.put(16, 0), s.put(32, 0);
    s.clip(1).muted = true;
    s.press('T');
    s.drag({s.body(4, 0), s.body(40, 0)});
    check(s.clip(0).muted && s.clip(1).muted && s.clip(2).muted, "mudo: todos os do caminho ficam como o primeiro");
    s.drag({s.body(4, 0), s.body(20, 0)});
    check(!s.clip(0).muted && !s.clip(1).muted && s.clip(2).muted, "mudo: de novo, voltam a tocar");
    s.roll().select({0});
    s.press('M', kAlt);
    check(s.clip(0).muted && !s.clip(1).muted, "Alt+M emudece os escolhidos");
    s.press('M', with(kShift, kAlt));
    check(!s.clip(0).muted, "Shift+Alt+M volta a tocar");
}

void testKnife(Stage& s) {
    s.clear();
    s.put(0, 0), s.put(0, 1), s.put(0, 2);
    s.press('C');
    s.drag({s.body(6.1f, 0), s.body(6.1f, 1)});
    check(same(startsOn(s.project, 0), {0, 6}) && same(startsOn(s.project, 1), {0, 6}) && same(startsOn(s.project, 2), {0}), "faca: corta as pistas por onde passou, no encaixe");
    const auto second = std::find_if(s.clips().begin(), s.clips().end(), [](const Clip& c) { return c.track == 0 && near(c.start, 6); });
    check(near(second->skip, 6) && near(second->length, 10), "faca: o segundo pedaço continua de onde o primeiro parou");
    s.undo();
    check(s.clips().size() == 3, "faca: um corte é um passo só do desfazer");
    s.roll().select({2});
    s.drag({s.body(6.1f, 0), s.body(6.1f, 2)});
    check(same(startsOn(s.project, 0), {0}) && same(startsOn(s.project, 2), {0, 6}), "faca: com blocos escolhidos no caminho, só eles são cortados");
    s.clear();
    s.put(0, 0), s.put(0, 1);
    s.press('C');
    s.drag({s.body(4, 0), s.body(12, 1)}, with(kLeft, kShift));
    const auto a = startsOn(s.project, 0), b = startsOn(s.project, 1);
    check(a.size() == 2 && b.size() == 2 && b[1] > a[1] + 2, "faca: com Shift ela inclina");
}

void testSlipping(Stage& s) {
    s.clear();
    s.put(4, 0);
    s.drag({s.body(4.2f, 0), s.body(8.2f, 0)});
    s.press('S');
    s.drag({s.body(12, 0), s.body(14, 0)});
    check(near(s.clip(0).start, 8) && near(s.clip(0).length, 12) && near(s.clip(0).skip, 2), "deslizar: as notas andam por dentro e as pontas ficam");
    s.drag({s.title(12, 0), s.title(15, 0)});
    check(near(s.clip(0).start, 11) && near(s.clip(0).skip, 2), "deslizar: pelo título o bloco anda");
}

void testZooming(Stage& s) {
    s.clear();
    s.put(0, 0);
    const auto wide = [&] { return static_cast<float>(s.roll().pointFor(20, 0).x - s.roll().pointFor(10, 0).x) / 10; };
    check(std::abs(wide() - 12) < 0.2f, "Shift+3: 12 pixels por passo");
    s.press('1', kShift);
    check(std::abs(wide() - 0.5f) < 0.11f, "Shift+1: meio pixel por passo");
    s.press('2', kShift);
    check(std::abs(wide() - 3) < 0.2f, "Shift+2: 3 pixels por passo");
    s.press('3', kShift);
    s.press(K::pageUpKey);
    check(std::abs(wide() - 14.04f) < 0.2f, "Page Up aumenta 17%");
    s.press(K::pageDownKey);
    check(std::abs(wide() - 12) < 0.2f, "Page Down volta");
    s.wheel(s.body(20, 0), 0.3f, kCtrl);
    check(std::abs(wide() - 12 * 1.165f) < 0.2f, "Ctrl e roda: 16,5% por volta");
    s.wheel(s.body(20, 0), -0.3f, kCtrl);

    const int tall = s.roll().pointFor(0, 1).y - s.roll().pointFor(0, 0).y;
    s.wheel(s.body(20, 0), 0.3f, kAlt);
    check(tall == 48 && s.roll().pointFor(0, 1).y - s.roll().pointFor(0, 0).y == 54, "Alt e roda: as pistas ficam 6 pixels mais altas");
    s.wheel(s.body(20, 0), -0.3f, kAlt);

    s.press('Z');
    s.roll().showStep(0);
    s.drag({s.body(8, 0), s.body(24, 0)});
    check(wide() > 40, "zoom: a caixa enche a tela");
    click(s.roll(), s.body(12, 0), kRight);
    check(std::abs(wide() - 12) < 0.2f, "zoom: o botão direito volta");
    click(s.roll(), s.body(12, 0), kRight);
    check(wide() > 40, "zoom: e vai de novo");
    s.press('3', kShift);
    s.wheel(s.body(20, 0), -0.3f);
    check(s.roll().pointFor(0, 0).y < s.roll().pointFor(0, 1).y - 40 && s.roll().pointFor(0, 1).y < 120, "a roda anda uma pista");
    s.wheel(s.body(20, 1), 0.3f);
    const int before = s.roll().pointFor(16, 0).x;
    s.wheel(s.body(20, 0), -0.3f, kShift);
    check(s.roll().pointFor(16, 0).x == before - 192, "Shift e roda anda um compasso");
    s.press(K::rightKey);
    check(s.roll().pointFor(16, 0).x == before - 204, "as setas andam uma divisão");
}
void testRuler(Stage& s) {
    s.clear();
    s.put(0, 0), s.put(16, 0), s.put(40, 1);
    const auto& p = s.project;
    click(s.roll(), s.roll().rulerPoint(20.3f));
    check(!s.sought.empty() && near(s.sought.back(), 20) && !p.loopOn, "régua: um clique leva a música para lá, no encaixe");
    s.drag({s.roll().rulerPoint(8), s.roll().rulerPoint(24)}, with(kLeft, kCtrl));
    check(p.loopOn && near(p.loopStart, 8) && near(p.loopEnd, 24) && near(s.sought.back(), 8), "régua: Ctrl e arrastar escolhe um tempo, e a música começa nele");
    check(s.roll().selected() == Playlist::Chosen{0, 1}, "e escolhe os blocos que tocam nele");
    click(s.roll(), s.roll().rulerPoint(30));
    check(near(s.sought.back(), 8) && p.loopOn, "régua: um clique fora do tempo escolhido volta ao começo dele");
    click(s.roll(), s.roll().rulerPoint(28), kRight);
    check(near(p.loopStart, 8) && near(p.loopEnd, 28), "régua: o botão direito leva a borda mais perto");
    click(s.roll(), s.roll().rulerPoint(4), kRight);
    check(near(p.loopStart, 4) && near(p.loopEnd, 28), "de um lado e do outro");
    s.press(K::rightKey, kCtrl);
    check(near(p.loopStart, 28) && near(p.loopEnd, 52), "Ctrl e seta: o tempo escolhido anda o tamanho dele");
    s.press('D', kCtrl);
    check(!p.loopOn, "Ctrl+D também solta o tempo");
    s.roll().select({1, 2});
    s.press(K::returnKey, kCtrl);
    check(p.loopOn && near(p.loopStart, 16) && near(p.loopEnd, 56), "Ctrl+Enter escolhe o tempo dos blocos escolhidos");
}

void testMarkers(Stage& s) {
    const std::vector<Marker> cues = {{4, {}, Marker::StartRecording}, {6, "A", Marker::Name}, {8, {}, Marker::StopRecording}};
    check(!recordCue(cues, 0, 3.9f) && recordCue(cues, 0, 4)->on && !recordCue(cues, 4, 7) && !recordCue(cues, 3, 9)->on, "marcador: ligar e desligar a gravacao valem quando a musica passa por eles");
    s.clear();
    s.put(0, 0), s.put(32, 0);
    auto& marks = s.project.markers;
    marks = {{0, "A", Marker::Name}, {32, "B", Marker::Name}};
    s.roll().refresh();
    const auto tag = [&](float step) { return s.roll().rulerPoint(step).translated(3, 18); };
    click(s.roll(), tag(32));
    check(!s.sought.empty() && near(s.sought.back(), 32), "marcador: um clique leva a música para ele");
    s.drag({tag(32), tag(40)});
    check(near(marks[1].step, 40) && marks[1].name == "B", "marcador: arrastar muda o lugar dele");
    s.twice(tag(0));
    check(s.project.loopOn && near(s.project.loopStart, 0) && near(s.project.loopEnd, 40), "marcador: dois cliques escolhem o tempo até o próximo");
    s.press('D', kCtrl);
    s.roll().jumpToMarker(1);
    check(near(s.sought.back(), 40), "o próximo marcador, a partir de onde a música está");
    s.press('T', kShift);
    s.press('T', kShift);
    check(std::count_if(marks.begin(), marks.end(), [](const Marker& m) { return m.kind == Marker::Loop && near(m.step, 40); }) == 1, "Shift+T põe o marcador de volta, um só");
    click(s.roll(), s.roll().rulerPoint(20));
    s.press('T', kCtrl);
    check(std::any_of(marks.begin(), marks.end(), [](const Marker& m) { return m.name.startsWith("Auto") && near(m.step, 20); }), "Ctrl+T põe um marcador automático onde a música está");
}

void testTracks(Stage& s) {
    s.clear();
    s.put(0, 1), s.put(20, 1), s.put(0, 2);
    const auto& muted = s.project.mutedTracks;
    const auto quiet = [&] { return std::count(muted.begin(), muted.end(), true); };
    click(s.roll(), s.lamp(1));
    check(muted[1] && quiet() == 1, "luz: um clique emudece a pista");
    click(s.roll(), s.lamp(1));
    check(quiet() == 0, "luz: outro clique volta a tocar");
    click(s.roll(), s.lamp(1), kRight);
    check(!muted[1] && muted[0] && muted[2], "luz: o botão direito deixa só ela tocando");
    click(s.roll(), s.lamp(1), with(kLeft, kCtrl));
    check(quiet() == 0, "luz: Ctrl e clique, de novo, voltam todas");
    click(s.roll(), s.lamp(2), with(kLeft, kShift));
    check(s.track(2).lockMute && quiet() == 0, "luz: Shift põe o cadeado");
    s.track(2) = {};

    click(s.roll(), s.head(1), with(kLeft, kCtrl));
    check(s.roll().selected() == Playlist::Chosen{0, 1}, "cabeçalho: Ctrl e clique escolhe tudo o que há na pista");
    s.track(4).mode = TrackInfo::Instrument;
    s.track(4).target = 3;
    s.twice(s.head(4));
    check(s.channels == std::vector<int>{3}, "cabeçalho: dois cliques numa pista de instrumento abrem o canal dela");
    s.track(4) = {};

    s.drag({s.divider(1), s.divider(1).translated(0, 16)});
    check(std::abs(s.track(1).size - 1.5f) < 0.02f && s.roll().pointFor(0, 2).y - s.roll().pointFor(0, 1).y == 56, "divisor: puxar para baixo deixa a pista mais alta");
    click(s.roll(), s.divider(1).translated(0, 8), with(kLeft, kAlt));
    check(near(s.track(1).size, 1), "divisor: Alt e clique volta ao tamanho normal");
    s.drag({s.divider(2), s.divider(2).translated(0, -82)});
    check(s.track(2).grouped && near(s.track(2).size, 1), "divisor: puxado para dentro da pista de cima, a pista entra no grupo dela");
    click(s.roll(), s.arrow(1));
    check(s.track(1).collapsed && s.roll().pointFor(0, 3).y - s.roll().pointFor(0, 1).y == 54, "seta: fecha o grupo, e a pista de dentro vira uma faixa de 6 pixels");
    click(s.roll(), s.arrow(1), kRight);
    check(!s.track(1).collapsed, "seta: o botão direito também abre");
    click(s.roll(), s.lamp(1), with(kLeft, kAlt));
    check(muted[1] && muted[2] && quiet() == 2, "luz: com Alt, o grupo inteiro");
    s.clear();
    s.put(0, 1), s.put(0, 2, 16, 1);
    s.track(1).name = "A";
    s.wheel(s.head(1), -0.3f, kShift);
    check(s.clip(0).track == 2 && s.clip(1).track == 1 && s.track(2).name == "A", "cabeçalho: Shift e roda troca a pista de lugar com a vizinha");
}

void testAudio(Stage& s) {
    s.clear();
    s.sound(2, 0, 0); // 16 passos
    s.focus(ClipSource::Audio);
    const auto grip = [&](float step, int x, int y) { return s.body(step, 0).translated(x, y); };
    s.drag({grip(0, 2, -11), grip(0, 26, -11)});
    check(s.clip(0).in.manual && std::abs(s.clip(0).in.seconds - 0.25) < 0.02 && !s.clip(0).out.manual, "fade: a alça do começo entra dois passos (um quarto de segundo)");
    s.drag({grip(16, -5, -11), grip(16, -53, -11)});
    check(s.clip(0).out.manual && std::abs(s.clip(0).out.seconds - 0.5) < 0.02, "fade: e a do fim, quatro");
    click(s.roll(), grip(2, 2, -11), with(kLeft, kAlt));
    check(!s.clip(0).in.manual, "fade: Alt e clique volta ao automático");
    s.undo();
    s.clip(0).in = {1.0, true};
    s.roll().refresh();
    s.drag({grip(4, 0, -1), grip(4, 0, -46)});
    check(std::abs(s.clip(0).in.tension - 0.4f) < 0.02f, "tensão do fade: 45 pixels para cima são 40%");
    s.drag({grip(8, 0, 11), grip(8, 0, -29)});
    check(std::abs(juce::Decibels::gainToDecibels(s.clip(0).gain) - 2) < 0.05f, "ganho: 40 pixels para cima são 2 dB");
    click(s.roll(), grip(8, 0, 11), with(kLeft, kAlt));
    check(near(s.clip(0).gain, 1), "ganho: Alt e clique volta a 0 dB");

    s.drag({s.body(15.8f, 0), s.body(24, 0)});
    check(near(s.project.clipLength(s.clip(0)), 16), "áudio: a ponta não passa do fim do arquivo");
    s.press('M', kShift);
    s.drag({s.body(15.8f, 0), s.body(31.8f, 0)});
    check(std::abs(s.project.clipLength(s.clip(0)) - 32) < 0.05f && std::abs(s.project.clipSpeed(s.clip(0)) - 0.5) < 0.01, "Shift+M: puxar a ponta estica o som, em vez de cortar");
    s.press('M', kShift);

    s.clear();
    s.sound(4, 0, 0);
    s.focus(ClipSource::Audio);
    s.press('F', kShift);
    s.drag({s.title(8, 0), s.title(12, 0)});
    const bool moved = near(s.clip(0).start, 4);
    s.drag({s.body(4, 0).translated(2, -11), s.body(4, 0).translated(26, -11)});
    check(moved && !s.clip(0).in.manual && s.clip(0).start + 0.01f > 4, "Shift+F esconde as alças: ali fica só a ponta do bloco");
    s.press('F', kShift);
}

void testAutomation(Stage& s) {
    s.clear();
    s.curve({{0, 0.2f, 0}, {8, 0.8f, 0}, {16, 0.5f, 0}}, 0, 0);
    s.focus(ClipSource::Automation);
    const auto points = [&]() -> std::vector<zest::AutomationPoint>& { return s.project.automation.back().points; };
    const auto spot = [&](float step, float value) { return s.body(step, 0).withY(s.body(0, 0).y - 15 + juce::roundToInt((1 - value / 1.25f) * 29)).translated(-1, 0); }; // a linha é de volume: de 0 a 125%
    s.drag({spot(8, 0.8f), spot(10, 0.8f)});
    check(near(points()[1].step, 10) && std::abs(points()[1].value - 0.8f) < 0.02f && near(points()[2].step, 18) && near(s.clip(0).length, 18), "ponto: anda no tempo, e os seguintes deslizam com ele até o fim do bloco");
    s.undo();
    click(s.roll(), {s.corner() + 60, 30});
    s.drag({spot(8, 0.8f), spot(20, 0.5f)});
    check(near(points()[1].step, 16) && near(points()[2].step, 16) && std::abs(points()[1].value - 0.5f) < 0.04f, "ponto: sem deslizar, ele para no vizinho");
    s.undo();
    click(s.roll(), {s.corner() + 60, 30});
    s.drag({spot(8, 0.8f), spot(12, 0.2f)}, kLeft, with(kLeft, kShift));
    check(near(points()[1].step, 12) && near(points()[1].value, 0.8f), "ponto: Shift prende o valor");
    s.undo();
    s.drag({spot(8, 0.8f), spot(12, 0.2f)}, kLeft, with(kLeft, kCtrl));
    check(near(points()[1].step, 8) && std::abs(points()[1].value - 0.2f) < 0.04f, "ponto: Ctrl prende o tempo");
    s.undo();

    click(s.roll(), spot(4, 0.9f), kRight);
    check(points().size() == 4 && near(points()[1].step, 4) && std::abs(points()[1].value - 0.9f) < 0.04f, "o botão direito põe um ponto");
    s.undo();
    click(s.roll(), spot(4, 0.9f), with(kRight, kShift));
    check(points().size() == 4 && std::abs(points()[1].value - 0.5f) < 0.02f, "com Shift, o ponto novo fica em cima da linha");
    s.undo();
    s.drag({spot(4, 0.5f), spot(4, 0.5f).translated(0, -40)});
    check(points().size() == 3 && std::abs(std::abs(points()[0].curve) - 0.2f) < 0.01f && zest::valueAt(points(), 4) > 0.55f, "tensão: 40 pixels para cima curvam 20%, e o meio do caminho sobe");
    const float middle = zest::valueAt(points(), 4);
    click(s.roll(), spot(4, middle), kRight);
    check(near(points()[0].curve, 0), "tensão: o botão direito volta à reta");

    s.drag({s.title(8, 0), s.title(10, 1)});
    check(near(s.clip(0).start, 2) && s.clip(0).track == 1, "automação: o bloco anda pelo título");
    s.undo();
    s.drag({spot(12, 0.1f), spot(14, 0.1f)});
    check(near(s.clip(0).start, 0) && points().size() == 3, "e pelo corpo ele não sai do lugar");

    click(s.roll(), {s.corner() + 20, 30});
    s.drag({spot(2, 0.5f), spot(6, 0.9f)});
    const auto drawn = std::count_if(points().begin(), points().end(), [](const auto& p) { return p.step > 1.9f && p.step < 6.1f; });
    check(drawn == 5, "em degraus: um ponto por divisão, por onde o mouse passa");
    click(s.roll(), {s.corner() + 20, 30});
}

/** Quantos pixels mudam no bloco quando a curva deixa de ser uma reta embaixo. */
void testCurvePainted(Stage& s) {
    s.clear();
    s.curve({{0, 0, 0}, {16, 0, 0}}, 0, 0);
    const juce::Rectangle<int> body(s.left() + 4, s.body(0, 0).y - 14, 180, 24);
    const auto flat = s.roll().createComponentSnapshot(body, true, 1);
    s.project.automation.back().points = {{0, 0, 0}, {8, 1, 0}, {16, 0, 0}};
    s.roll().refresh();
    const auto hill = s.roll().createComponentSnapshot(body, true, 1);
    int changed = 0;
    for (int y = 0; y < body.getHeight(); ++y)
        for (int x = 0; x < body.getWidth(); ++x) changed += flat.getPixelAt(x, y) != hill.getPixelAt(x, y) ? 1 : 0;
    check(changed > 1000, "automação: a curva aparece no bloco");
}

void testKeys(Stage& s) {
    s.clear();
    s.put(8, 1), s.put(0, 3);
    s.roll().select({0});
    s.press(K::rightKey, kShift);
    s.press(K::downKey, kShift);
    check(near(s.clip(0).start, 9) && s.clip(0).track == 2 && near(s.clip(1).start, 0), "Shift e setas andam uma divisão e uma pista");
    s.press('B', kCtrl);
    check(s.clips().size() == 3 && near(s.clip(2).start, 25) && s.roll().selected() == Playlist::Chosen{2}, "Ctrl+B põe a cópia logo depois, e ela fica escolhida");
    s.press('C', kCtrl);
    s.press('V', kCtrl);
    check(s.clips().size() == 4 && near(s.clip(3).start, 9) && s.clip(3).track == 2, "Ctrl+C e Ctrl+V colam no compasso que está à vista, no mesmo ponto dele");
    s.press('X', kCtrl);
    check(s.clips().size() == 3, "Ctrl+X tira");

    s.clear();
    s.put(1.3f, 0), s.put(24, 1);
    s.roll().select({0});
    s.press('Q', kShift);
    check(near(s.clip(0).start, 1), "Shift+Q leva para a divisão mais perto");
    s.drag({s.roll().rulerPoint(20), s.roll().rulerPoint(28)}, with(kLeft, kCtrl));
    s.press(K::insertKey, kCtrl);
    check(near(s.clip(1).start, 32), "Ctrl+Insert abre espaço no tempo escolhido");
    s.press(K::deleteKey, kCtrl);
    check(near(s.clip(1).start, 24), "Ctrl+Delete fecha");

    s.clear();
    s.put(0, 0), s.put(16, 1, 16, 1);
    s.press('G', kCtrl);
    check(s.clips().size() == 1 && s.project.patterns.size() == 3 && near(s.clip(0).length, 32), "Ctrl+G junta os blocos num pattern novo");

    s.clear();
    struct { char key; Tool tool; } const tools[] = {{'P', Tool::Draw}, {'B', Tool::Paint}, {'D', Tool::Delete}, {'T', Tool::Mute}, {'S', Tool::Slip}, {'C', Tool::Slice}, {'E', Tool::Select}, {'Z', Tool::Zoom}, {'Y', Tool::Playback}};
    check(std::all_of(std::begin(tools), std::end(tools), [&](const auto& t) { return s.press(t.key) && s.roll().tool() == t.tool; }), "as nove letras das ferramentas");
    s.roll().typingActive = [] { return true; };
    s.press('P');
    check(s.roll().tool() == Tool::Playback, "com o teclado tocando notas, as letras são notas");
    s.press('E', kShift);
    check(s.roll().tool() == Tool::Select, "e as ferramentas respondem com Shift");
    s.roll().typingActive = nullptr;
    s.wheel(s.body(20, 5), -0.3f, kRight);
    check(s.roll().tool() == Tool::Zoom, "a roda com o botão direito apertado troca de ferramenta");

    const int before = s.left();
    s.press('P', kAlt);
    check(s.left() < before - 100, "Alt+P esconde o seletor");
    s.press('P', kAlt);
    check(s.left() == before, "e mostra");
}

void testPicker(Stage& s) {
    s.clear();
    auto& picker = s.roll().picker();
    const int kick = s.sound(1, 0, 5);
    s.curve({{0, 0, 0}, {16, 1, 0}}, 0, 6);
    const ClipSource audio{ClipSource::Audio, s.clip(static_cast<size_t>(kick)).channel}, lane{ClipSource::Automation, s.project.automation.back().id};
    s.project.clips.clear();
    s.roll().refresh();
    click(picker, picker.pointOf({ClipSource::Pattern, 1}));
    check(s.roll().source() == ClipSource{ClipSource::Pattern, 1} && s.project.currentPattern == 1, "seletor: um clique escolhe o pattern, que passa a ser o atual");
    click(picker, picker.tabPoint(ClipSource::Audio));
    check(picker.kind() == ClipSource::Audio && picker.items() == std::vector<ClipSource>{audio} && s.roll().source() == ClipSource{ClipSource::Pattern, 1}, "seletor: a aba muda a lista, não o que está escolhido");
    click(picker, picker.pointOf(audio));
    click(s.roll(), s.body(8.5f, 0));
    check(s.clips().size() == 1 && s.clip(0).isAudio() && near(s.clip(0).start, 8), "seletor: e o clique na grade põe o áudio escolhido");
    click(picker, picker.tabPoint(ClipSource::Automation));
    click(picker, picker.pointOf(lane));
    click(s.roll(), s.body(32.5f, 0));
    check(s.clips().size() == 2 && s.clip(1).isAutomation() && s.clip(1).automation == lane.index, "seletor: ou a automação");
    check(s.roll().selected() == Playlist::Chosen{1}, "o bloco posto fica escolhido");
    click(s.roll(), s.title(12, 0));
    check(s.roll().source() == audio && picker.kind() == ClipSource::Audio, "um clique num bloco escolhe o conteúdo dele, e a lista vai para a aba dele");
    prefs::set("playlist.seletor.segue", false);
    click(s.roll(), s.title(36, 0));
    check(s.roll().source() == lane && picker.kind() == ClipSource::Audio, "sem \"Selecionar pela playlist\", a lista fica onde está");
    prefs::set("playlist.seletor.segue", true);
    s.roll().setTool(Tool::Paint);
}

void testPlayback(Stage& s) {
    s.clear();
    s.put(16, 0);
    s.press('Y');
    s.drag({s.body(4, 1), s.body(8, 1)});
    check(s.played == 1 && s.stopped == 1 && !s.sought.empty() && std::abs(s.sought.back() - 8) < 0.2f, "tocar: no vazio, a música toca de onde o mouse está enquanto o botão está apertado");
    click(s.roll(), s.body(20, 0));
    check(s.auditions.size() == 2 && s.auditions[0].first == 0 && std::abs(s.auditions[0].second - 20) < 0.2f && s.auditions[1].first == -1, "tocar: em cima de um bloco, só ele");
    s.roll().setTool(Tool::Paint);
    s.auditions.clear();
    click(s.roll(), s.body(20, 0), with(kRight, kAlt));
    check(s.auditions.size() == 2 && s.clips().size() == 1, "Alt e botão direito ouvem o bloco com qualquer ferramenta");
}

/** O modo performance com o mouse: a música toca a partir do passo 80 e as quatro colunas ficam antes dela. */
void testPerforming(Stage& s) {
    s.clear();
    check(live::prepare(s.project, 4, 16, "Pad"), "performance: a área é criada");
    for (const auto& [start, track] : {std::pair{0.0f, 0}, {16.0f, 0}, {16.0f, 1}}) {
        s.put(start, track);
        s.clips().back().muted = true;
    }
    live::Player player;
    float now = 80;
    s.roll().host.player = &player;
    s.roll().host.perform = [&](const std::function<void(live::Player&, float)>& how) { how(player, now); };
    player.start(s.project, now);
    s.roll().performingChanged();
    const auto heard = [&] { return std::pair{player.heard(0), player.heard(1)}; };

    click(s.roll(), s.body(4, 0));
    player.advance(s.project, now += 1);
    check(heard() == std::pair{0, -1} && !s.clip(0).muted, "performance: o clique dispara o clipe, que acende");
    click(s.roll(), s.roll().rulerPoint(20));
    player.advance(s.project, now += 1);
    check(heard() == std::pair{1, 2} && s.clip(0).muted, "performance: o clique na régua dispara a coluna inteira");
    click(s.roll(), s.body(20, 1), kRight);
    player.advance(s.project, now += 16);
    check(player.heard(1) == -1 && s.clip(2).muted, "performance: o botão direito para o clipe");
    check(s.clips().size() == 3 && s.sought.empty(), "performance: nenhum clique cria, apaga ou anda na música");
    player.stop();
    s.roll().performingChanged();
    s.roll().host.player = nullptr;
    s.roll().host.perform = nullptr;
    s.clear();
}

void testMarkerNames() {
    std::vector<Marker> list = {{0, "Marcador #1"}, {16, theme::utf8("Refrão")}, {32, {}}};
    timeline::setKind(list, 0, Marker::MarkerLoop);
    timeline::setKind(list, 1, Marker::MarkerLoop);
    timeline::setKind(list, 2, Marker::MarkerLoop);
    check(list[0].name == "Loop #1" && list[1].name == theme::utf8("Refrão") && list[2].name == "Loop #2", "marcador: o nome automático acompanha o que ele faz, e o escrito fica");
    timeline::setKind(list, 0, Marker::Loop);
    timeline::setKind(list, 2, Marker::Name, true);
    check(list[0].name == "Loop" && list[2].name == "Pad #1", "marcador: o que só pode haver um vai sem número");
}

void testOptions(Stage& s) {
    s.clear();
    i18n::set(i18n::Lang::English);
    MenuBuilder m;
    s.roll().fillOptions(m);
    juce::StringArray names;
    for (juce::PopupMenu::MenuItemIterator it(m.menu, false); it.next();)
        if (const auto& item = it.getItem(); item.text.isNotEmpty() && !item.isSectionHeader) names.add(item.text);
    i18n::set(i18n::Lang::Portuguese);
    const juce::StringArray fl{"Edit", "Tools", "View", "Snap", "Select", "Group", "Zoom", "Time markers", "Picker panel", "Current clip source", "Edit patterns in"};
    check(names.size() > fl.size() && std::equal(fl.begin(), fl.end(), names.begin()), "opções: os menus, na ordem do FL Studio");
    if (names.size() <= fl.size() || !std::equal(fl.begin(), fl.end(), names.begin())) std::printf("       %s\n", names.joinIntoString(", ").toRawUTF8());

    s.put(0, 0), s.sound(2, 0, 1), s.curve({{0, 0, 0}, {16, 1, 0}}, 0, 2);
    s.project.markers = {{0, "A", Marker::Name}, {16, {}, Marker::Loop}, {32, {}, Marker::Signature, 3, 4}};
    s.track(1).grouped = true;
    s.roll().refresh();
    for (int behind = 0; behind <= 6; ++behind) {
        prefs::set("playlist.fundo", behind);
        prefs::set("playlist.contraste", behind % 3);
        prefs::set("playlist.segmentos", behind % 5);
        s.press('F', kShift); // relê as opções
        s.focus(behind % 3 == 0 ? ClipSource::Audio : behind % 3 == 1 ? ClipSource::Automation : ClipSource::Pattern);
        s.press(behind % 2 == 0 ? K::pageUpKey : K::pageDownKey);
        s.roll().createComponentSnapshot(s.roll().getLocalBounds(), true, behind == 0 ? 1.5f : 1);
    }
    s.press('F', kShift);
    prefs::set("playlist.fundo", 2);
    prefs::set("playlist.contraste", 1);
    prefs::set("playlist.segmentos", 3);
    check(true, "a tela desenha com todos os fundos, contrastes e faixas");
}

void testHiddenKeys(Stage& b) {
    juce::StringArray dead;
    for (const auto& a : keys::hidden())
        if (a.place == keys::Place::Playlist && !b.press(a.usual.key, juce::ModifierKeys(((a.usual.mods & 1) != 0 ? 2 : 0) | ((a.usual.mods & 2) != 0 ? 1 : 0) | ((a.usual.mods & 4) != 0 ? 4 : 0)))) dead.add(a.path);
    check(dead.isEmpty(), ("todas as teclas da lista de atalhos funcionam " + dead.joinIntoString(", ")).toRawUTF8());
}
} // namespace

void testPlaylist() {
    Stage s;
    testPutting(s);
    testMoving(s);
    testEdges(s);
    testChoosing(s);
    testErasing(s);
    testKnife(s);
    testSlipping(s);
    testZooming(s);
    testRuler(s);
    testMarkers(s);
    testTracks(s);
    testAudio(s);
    testAutomation(s);
    testCurvePainted(s);
    testKeys(s);
    testPicker(s);
    testPlayback(s);
    testPerforming(s);
    testMarkerNames();
    testOptions(s);
    testHiddenKeys(s);
}
