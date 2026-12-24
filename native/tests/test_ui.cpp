// Cliques e teclas simulados no piano roll e no Channel Rack. Precisa de um ambiente gráfico.
#include "../app/I18n.hpp"
#include "../app/Analyzer.hpp"
#include "../app/AutomationEditor.hpp"
#include "../app/Browser.hpp"
#include "../app/ChannelRack.hpp"
#include "../app/CommandSearch.hpp"
#include "../app/FloatingPanel.hpp"
#include "../app/ChannelWindow.hpp"
#include "../app/Mixer.hpp"
#include "../app/PianoRoll.hpp"
#include "../app/Playlist.hpp"
#include "../app/Latency.hpp"
#include "../app/Recorder.hpp"
#include "../app/Sync.hpp"
#include "../app/TapTempo.hpp"
#include "../app/Typing.hpp"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
    if (!ok) ++failures;
}
static bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

static juce::MouseEvent event(juce::Component& c, juce::Point<int> at, juce::Point<int> down, juce::ModifierKeys mods) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods,
            juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY, &c, &c, now, down.toFloat(), now, 1, false};
}
const juce::ModifierKeys kLeft(juce::ModifierKeys::leftButtonModifier);
const juce::ModifierKeys kRight(juce::ModifierKeys::rightButtonModifier);

static void click(juce::Component& c, juce::Point<int> p, juce::ModifierKeys mods = kLeft) {
    c.mouseDown(event(c, p, p, mods));
    c.mouseUp(event(c, p, p, mods));
}
static void dragTo(juce::Component& c, juce::Point<int> from, juce::Point<int> to, juce::ModifierKeys mods = kLeft) {
    c.mouseDown(event(c, from, from, mods));
    c.mouseDrag(event(c, to, from, mods));
    c.mouseUp(event(c, to, from, mods));
}
/** Gira um knob como o mouse: segurar, passar pela metade e parar em `value`. */
static void turn(juce::Slider& s, double value) {
    if (s.onDragStart) s.onDragStart();
    s.setValue(value * 0.5, juce::sendNotificationSync);
    s.setValue(value, juce::sendNotificationSync);
    if (s.onDragEnd) s.onDragEnd();
}
/** As peças deste tipo à vista dentro de `root`, de cima para baixo na montagem. */
template <typename T>
static std::vector<T*> inside(juce::Component& root) {
    std::vector<T*> out;
    for (auto* child : root.getChildren()) {
        if (!child->isVisible()) continue;
        if (auto* found = dynamic_cast<T*>(child)) out.push_back(found);
        for (auto* deeper : inside<T>(*child)) out.push_back(deeper);
    }
    return out;
}
/** A peça que mostra este texto no painel de dicas (ou um que começa com ele). */
template <typename T>
static T* hinted(juce::Component& root, const char* text) {
    for (auto* found : inside<T>(root))
        if (found->getTooltip().startsWith(juce::String::fromUTF8(text))) return found;
    return nullptr;
}
/** Escolhe um item do menu pelo nome; falso se ele não existe ou está apagado. */
static bool pick(const std::function<void(MenuBuilder&)>& fill, const char* name) {
    MenuBuilder m;
    fill(m);
    for (juce::PopupMenu::MenuItemIterator it(m.menu, true); it.next();) {
        const auto& item = it.getItem();
        if (item.text != juce::String::fromUTF8(name) || !item.isEnabled || item.action == nullptr) continue;
        item.action();
        return true;
    }
    return false;
}

static bool testSync() {
    // um compasso a 120 BPM sai como Start + 96 pulsos + Stop
    midisync::ClockOut clock;
    std::vector<juce::MidiMessage> out;
    for (double step = 0; step < 15.99; step += 0.05) clock.advance(true, step, out);
    clock.advance(false, 16, out);
    int ticks = 0;
    for (const auto& m : out) ticks += m.isMidiClock() ? 1 : 0;
    if (out.empty() || !out.front().isMidiStart() || !out.back().isMidiStop() || ticks < 95 || ticks > 96) return false;
    midisync::ClockIn in;
    double bpm = 0;
    for (int i = 0; i < 60; ++i)
        if (const double found = in.tick(5.0 + i * (60.0 / 140.0 / 24.0)); found > 0) bpm = found;
    if (std::abs(bpm - 140) > 0.1) return false;
    // o timecode que sai é o mesmo que se lê de volta
    midisync::TimecodeOut send;
    midisync::TimecodeIn receive;
    out.clear();
    const double from = 3723.0; // 1 h 2 min 3 s
    for (double t = 0; t < 0.5; t += 0.002) send.advance(true, from + t, out);
    double read = -1, at = 0;
    for (const auto& m : out)
        if (m.isQuarterFrame() && receive.feed(m.getQuarterFrameSequenceNumber(), m.getQuarterFrameValue(), at)) read = at;
    return read > from + 0.3 && read < from + 0.65;
}

static bool testLatency() {
    // um "cabo" que devolve o estalo 700 amostras depois, com um pouco de ruído
    LatencyMeter meter;
    meter.start(48000);
    std::vector<float> cable(700, 0.0f);
    std::size_t read = 0;
    juce::Random noise(7);
    float out[128], in[128];
    int found = -2;
    for (int block = 0; block < 400 && found == -2; ++block) {
        for (int i = 0; i < 128; ++i) in[i] = cable[read + static_cast<std::size_t>(i)] * 0.5f + (noise.nextFloat() - 0.5f) * 0.002f;
        meter.process(in, out, 128);
        cable.insert(cable.end(), out, out + 128);
        read += 128;
        if (int samples = 0; meter.finished(samples)) found = samples;
    }
    return found == 700 && LatencyMeter::find(std::vector<float>(48000, 0.001f)) == -1;
}

static bool testReturn() {
    Project song = Project::blank();
    Mixer mixer(song);
    if (!mixer.createReturn(1) || song.inserts[1].sends.size() != 1) return false;
    const auto& back = song.inserts[static_cast<size_t>(song.inserts[1].sends[0].to)];
    if (back.name != "Retorno" || back.slots.size() != 1) return false;
    const auto& info = zest::effectInfo(back.slots[0].type);
    bool wet = false;
    for (int p = 0; p < info.count; ++p)
        if (juce::String(info.params[p].label) == "Mix") wet = back.slots[0].params[static_cast<size_t>(p)] == info.params[p].max;
    // o segundo canal usa o mesmo retorno; repetir no primeiro não faz nada
    return wet && mixer.createReturn(2) && song.inserts[2].sends[0].to == song.inserts[1].sends[0].to && !mixer.createReturn(1);
}

static bool testAutomationShapes() {
    Project song;
    AutomationEditor editor(song);
    editor.setSize(600, 300);
    click(editor, editor.pointFor(0, 0.2f), kLeft);
    click(editor, editor.pointFor(32, 0.8f), kLeft);
    const auto middle = editor.pointFor(16, 0.5f);
    dragTo(editor, middle, middle.translated(0, -40),
           juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier));
    if (song.automation.size() != 1 || song.automation[0].points.size() != 2) return false;
    if (song.automation[0].points[0].curve > -0.2f) return false; // subindo, empurrar para cima adianta a subida
    const size_t clips = song.clips.size();
    editor.blockButton().onClick();
    if (song.clips.size() != clips + 1 || !song.clips.back().isAutomation()) return false;
    editor.chooseModulator(3); // troca os pontos por um LFO
    if (song.automation.size() != 1 || song.automation[0].modulator != zest::Modulator::Triangle || song.clips.size() != clips)
        return false;
    editor.chooseInstrument(0, 0);
    editor.chooseModulator(101);
    if (song.automation.size() != 2 || song.automation[1].slot != kInstrumentSlot
        || song.automation[1].modulator != zest::Modulator::Follower || song.automation[1].source != 1)
        return false;
    editor.chooseModulator(1);
    return song.automation.size() == 1;
}

static bool testAutomationEditor() {
    Project song;
    AutomationEditor editor(song);
    editor.setSize(600, 260);
    int checkpoints = 0;
    editor.onCheckpoint = [&] { ++checkpoints; };
    click(editor, editor.pointFor(0, 0.2f), kLeft);
    click(editor, editor.pointFor(32, 0.8f), kLeft);
    if (song.automation.size() != 1 || song.automation[0].points.size() != 2) return false;
    dragTo(editor, editor.pointFor(32, 0.8f), editor.pointFor(32, 0.4f));
    const float moved = song.automation[0].points[1].value;
    click(editor, editor.pointFor(32, 0.4f), juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier));
    click(editor, editor.pointFor(0, 0.2f), juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier));
    return std::abs(moved - 0.4f * kMaxVolume) < 0.03f && song.automation.empty() && checkpoints == 5;
}

/** O teclado do computador: cada disposição conferida tecla a tecla com o FL aberto. */
static void testTyping() {
    const auto notes = [](juce::juce_wchar key, int layout, int root = 0) { return typedNotes(juce::KeyPress(static_cast<int>(key), 0, key), layout, root); };
    using V = std::vector<int>;
    check(notes('z', 3) == V{48} && notes('/', 3) == V{64} && notes('q', 3) == V{60} && notes(']', 3) == V{79}, "teclado: piano, de C4 a G6");
    check(notes('a', 3).empty() && notes(0xe7, 3) == V{63} && notes('z', 3, 2) == V{50}, "teclado: tecla muda, Ç e nota de baixo");
    check(typedNotes(juce::KeyPress('z', juce::ModifierKeys::shiftModifier, 0)).empty(), "teclado: com Shift não toca");
    check(notes('z', 1) == V{60} && notes('a', 1) == V{59} && notes('q', 1) == V{58} && notes('1', 1) == V{57} && notes('=', 1) == V{79}, "teclado: Janko");
    check(notes('z', 0) == V{37} && notes('v', 0) == V{54} && notes('b', 0) == V{76} && notes('8', 0) == V{91} && notes('9', 0).empty(), "teclado: pads de bateria");
    check(notes('z', 2) == V{36} && notes('g', 2) == V{28} && notes('1', 2) == V{0} && notes('n', 2) == V{84} && notes('0', 2) == V{52}, "teclado: modo performance");
    check(notes('z', 4) == V{60} && notes('a', 4) == V{68} && notes('8', 4) == V{91}, "teclado: fatias");
    check(notes('/', 5) == V{64} && notes('a', 5) == V{60} && notes('=', 5) == V{103}, "teclado: escala maior");
    check(notes('1', 6) == V({60, 64, 67}) && notes('7', 6) == V({71, 74, 77}), "teclado: maior + acordes");
    check(notes('z', 8) == V{36} && notes('a', 8) == V({55, 60, 64}) && notes('j', 8) == V({53, 59, 62}) && notes('q', 8) == V({60, 64, 67})
              && notes('3', 8) == V({64, 67, 71}),
          "teclado: mapa de acordes em maior");
    check(notes('a', 15) == V({55, 60, 63}) && notes('l', 15) == V({56, 62, 65}), "teclado: mapa de acordes em menor");
}

int main() {
    const juce::ScopedJuceInitialiser_GUI gui;
    i18n::set(i18n::Lang::Portuguese); // os testes procuram os textos em português
    testTyping();
    if (!testLatency()) {
        std::printf("FALHA  atraso da placa: mede o estalo que volta\n");
        return 1;
    }
    std::printf("ok     atraso da placa: mede o estalo que volta\n");
    if (!testReturn()) {
        std::printf("FALHA  mixer: retorno com reverb\n");
        return 1;
    }
    std::printf("ok     mixer: retorno com reverb\n");
    if (!testSync()) {
        std::printf("FALHA  sincronismo: MIDI Clock e timecode\n");
        return 1;
    }
    std::printf("ok     sincronismo: MIDI Clock e timecode\n");
    if (!testAutomationShapes()) {
        std::printf("FALHA  automação: curvar, virar bloco e usar moduladores\n");
        return 1;
    }
    std::printf("ok     automação: curvar, virar bloco e usar moduladores\n");
    if (!testAutomationEditor()) {
        std::printf("FALHA  automação: criar, mover e apagar pontos\n");
        return 1;
    }
    std::printf("ok     automação: criar, mover e apagar pontos\n");
    Project project;
    History history;
    project.pattern().notes.clear();
    project.currentChannel = 4;

    PianoRoll roll(project);
    roll.onCheckpoint = [&] { history.checkpoint(project); };
    roll.setSize(900, 440);
    roll.refresh();
    auto& notes = project.pattern().notes;
    const juce::ModifierKeys ctrl(juce::ModifierKeys::ctrlModifier);
    auto press = [&](int code, juce::ModifierKeys mods = {}) { return roll.keyPressed(juce::KeyPress(code, mods, 0)); };

    click(roll, roll.pointFor(2, 48));
    check(notes.size() == 1 && notes[0].channel == 4 && notes[0].key == 48 && near(notes[0].start, 2) && near(notes[0].length, 2),
          "lápis: clique cria uma nota");

    dragTo(roll, roll.pointFor(2.5f, 48), roll.pointFor(6.5f, 52));
    check(notes.size() == 1 && notes[0].key == 52 && near(notes[0].start, 6), "arrastar move a nota");

    auto edge = roll.pointFor(8, 52).translated(-4, 0);
    dragTo(roll, edge, edge.translated(28 * 3, 0));
    check(near(notes[0].length, 5), "arrastar a borda direita redimensiona");

    click(roll, roll.pointFor(0, 40));
    check(notes.size() == 2 && near(notes[1].length, 5), "a próxima nota usa o último tamanho");

    click(roll, roll.pointFor(1, 40), kRight);
    check(notes.size() == 1, "botão direito apaga");

    check(press('T') , "tecla T troca para a ferramenta mudo");
    click(roll, roll.pointFor(7, 52));
    check(notes[0].muted, "mudo silencia a nota");

    press('C');
    click(roll, roll.pointFor(8, 52));
    check(notes.size() == 2 && near(notes[0].length, 2) && near(notes[1].start, 8), "tesoura corta a nota");

    press('E');
    dragTo(roll, roll.pointFor(0, 58), roll.pointFor(15, 46));
    check(roll.selection().size() == 2, "seleção retangular pega as duas");

    press('P');
    check(press('c', ctrl) && press('v', ctrl) && notes.size() == 4, "Ctrl+C e Ctrl+V");
    check(press(juce::KeyPress::upKey, ctrl) && notes[2].key == 64, "Ctrl+seta sobe uma oitava");
    check(press(juce::KeyPress::deleteKey) && notes.size() == 2, "Delete apaga a seleção");

    const juce::ModifierKeys shift(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    dragTo(roll, roll.pointFor(6.5f, 52), roll.pointFor(6.5f, 57), shift);
    check(notes.size() == 3 && notes[2].key == 57 && notes[0].key == 52, "Shift+arrastar duplica");

    press('B');
    dragTo(roll, roll.pointFor(0, 44), roll.pointFor(12, 44));
    check(notes.size() >= 4, "pincel pinta várias notas");

    press('P');
    const auto count = notes.size();
    click(roll, roll.pointFor(20, 50));
    history.undo(project);
    roll.refresh();
    check(project.pattern().notes.size() == count, "desfazer remove a última nota");

    // clica na faixa de velocity, a 15 px do fundo (15 de 60 = 25%)
    click(roll, {roll.pointFor(0, 44).x - 1, roll.getHeight() - 15});
    bool softened = false;
    for (const auto& n : project.pattern().notes)
        if (near(n.start, 0)) softened = near(n.velocity, 0.25f);
    check(softened, "faixa de velocity muda a força");

    check(!press(juce::KeyPress::spaceKey) && !press('z', ctrl), "Espaço e Ctrl+Z passam para a janela principal");

    // zoom, teclado lateral, régua e cursor de reprodução
    auto beat = [&] { return roll.pointFor(4, 48).x - roll.pointFor(0, 48).x; };
    const int narrow = beat();
    juce::MouseWheelDetails wheel{};
    wheel.deltaY = 0.5f;
    const juce::Point<int> middle(300, 200);
    roll.mouseWheelMove(event(roll, middle, middle, ctrl), wheel);
    check(beat() > narrow, "Ctrl+roda aumenta o zoom");
    wheel.deltaY = -0.5f;
    roll.mouseWheelMove(event(roll, middle, middle, ctrl), wheel);
    roll.refresh();

    int heard = -1;
    float sought = -1;
    roll.onPreview = [&](int, int key) { heard = key; };
    roll.onSeek = [&](float step) { sought = step; };
    click(roll, {20, roll.pointFor(0, 48).y});
    check(heard == 48, "teclado lateral toca a nota");
    click(roll, {roll.pointFor(8, 48).x + 3, 10});
    check(near(sought, 8), "clique na régua muda a posição");

    roll.setPlayhead(3);
    const auto shot = roll.createComponentSnapshot(roll.getLocalBounds());
    const auto pixel = shot.getPixelAt(roll.pointFor(3, 48).x - 1, 40);
    check(pixel.getGreen() > 180 && pixel.getRed() < 180, "cursor de reprodução aparece na posição");

    // janelas internas
    juce::Component desk, body;
    desk.setSize(900, 600);
    juce::Component body2;
    FloatingPanel panel("Teste", body, 200, 100), other("Outra", body2, 200, 100);
    desk.addAndMakeVisible(panel);
    panel.setBounds(100, 100, 300, 200);
    dragTo(panel, {50, 10}, {80, 40});
    check(panel.getPosition() == juce::Point<int>(130, 130), "janela: arrastar pela barra move");
    juce::Component* corner = nullptr;
    for (auto* child : panel.getChildren())
        if (dynamic_cast<juce::ResizableCornerComponent*>(child) != nullptr) corner = child;
    dragTo(*corner, {8, 8}, {48, 38});
    check(panel.getWidth() == 340 && panel.getHeight() == 230, "janela: o canto redimensiona");
    for (auto* child : panel.getChildren())
        if (auto* button = dynamic_cast<juce::TextButton*>(child)) button->onClick();
    check(!panel.isVisible(), "janela: ✕ fecha");
    panel.toggle();
    check(panel.isVisible(), "janela: a tecla F reabre");
    panel.toggle();
    check(!panel.isVisible(), "janela: a tecla F fecha a que está na frente");
    desk.addAndMakeVisible(other);
    panel.setVisible(true);
    other.toFront(false);
    panel.toggle();
    check(panel.isVisible() && desk.getChildComponent(1) == &panel, "janela: a tecla F traz para a frente");

    // Playlist
    {
        Project song;
        song.clips.clear();
        song.patterns.push_back({"Pattern 2", {}});
        History past;
        Playlist list(song);
        int chosen = -1;
        float soughtSong = -1;
        list.onCheckpoint = [&] { past.checkpoint(song); };
        list.onPatternSelected = [&](int i) { chosen = i; song.currentPattern = i; list.refresh(); };
        list.onSeek = [&](float s) { soughtSong = s; };
        list.setSize(900, 320);
        auto& clips = song.clips;

        click(list, list.pointFor(20, 1));
        check(clips.size() == 1 && near(clips[0].start, 16) && clips[0].track == 1, "playlist: clique coloca o pattern no compasso");
        dragTo(list, list.pointFor(20, 1), list.pointFor(36, 3));
        check(clips.size() == 1 && near(clips[0].start, 32) && clips[0].track == 3, "playlist: arrastar move o clipe");
        const auto end = list.pointFor(48, 3).translated(-4, 0);
        dragTo(list, end, end.translated(7 * 16, 0));
        check(near(clips[0].length, 32), "playlist: a borda direita estica o clipe");
        const juce::ModifierKeys alt(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
        dragTo(list, list.pointFor(36, 3), list.pointFor(37, 3), alt);
        check(near(clips[0].start, 33), "playlist: com Alt move passo a passo");

        song.currentPattern = 1;
        click(list, list.pointFor(0, 0));
        check(clips.size() == 2 && clips[1].pattern == 1, "playlist: insere o pattern selecionado");
        int saved = 0;
        list.onCheckpoint = [&] { ++saved; past.checkpoint(song); };
        click(list, list.pointFor(40, 3));
        check(chosen == 0 && clips.size() == 2, "playlist: clicar num clipe seleciona o pattern dele");
        check(saved == 0, "playlist: só clicar não gasta um passo do desfazer");
        dragTo(list, list.pointFor(40, 3), list.pointFor(56, 3));
        check(near(clips[0].start, 49), "playlist: arrasta o clipe de outro pattern");
        click(list, list.pointFor(2, 0), kRight);
        check(clips.size() == 1, "playlist: botão direito apaga");
        past.undo(song);
        list.refresh();
        check(song.clips.size() == 2, "playlist: desfazer traz o clipe de volta");

        click(list, {20, list.pointFor(0, 2).y});
        check(song.mutedTracks[2], "playlist: clique no nome silencia a pista");
        click(list, {list.pointFor(24, 0).x + 3, 8});
        check(near(soughtSong, 24), "playlist: clique na régua muda a posição");
        check(!song.loopOn, "playlist: só clicar na régua não cria repetição");
        const int steps = saved;
        soughtSong = -1;
        dragTo(list, list.rulerPoint(18), list.rulerPoint(44));
        check(song.loopOn && near(song.loopStart, 16) && near(song.loopEnd, 48) && saved == steps + 1 && near(soughtSong, -1),
              "playlist: arrastar na régua marca compassos para repetir");
        {
            song.markers = {{32, "Parte"}};
            const juce::Point<int> flag{list.rulerPoint(32).x + 6, 16};
            const juce::Point<int> to{list.rulerPoint(48).x + 6, 16};
            dragTo(list, flag, to);
            check(song.markers.size() == 1 && near(song.markers[0].step, 48), "playlist: arrastar o marcador muda ele de lugar");
            song.markers.clear();
            list.setTrackHeight(60);
            check(list.pointFor(0, 1).y - list.pointFor(0, 0).y == 60, "playlist: a altura das pistas muda");
            list.setTrackHeight(34);
        }
        {
            Project beats = Project::blank();
            beats.tempo = 120;
            auto sound = std::make_shared<zest::SampleData>();
            sound->rate = 1000;
            sound->left.assign(4000, 0.1f);
            sound->right = sound->left;
            arrange::addAudio(beats, sound, "loop", 0, 0);
            beats.clips[0].warp = {{0, 0}, {1.0, 1.1}, {2.0, 2.0}};
            Playlist warped(beats);
            warped.setSize(900, 300);
            const auto from = warped.warpHandle(beats.clips[0], 1);
            dragTo(warped, from, {warped.rulerPoint(12).x, from.y});
            check(std::abs(beats.clips[0].warp[1].to - 1.5) < 0.1 && near(beats.clips[0].start, 0),
                  "playlist: arrastar um marcador de batida move só a batida");
            dragTo(warped, warped.warpHandle(beats.clips[0], 1), {warped.rulerPoint(60).x, from.y});
            check(beats.clips[0].warp[1].to < beats.clips[0].warp[2].to, "playlist: a batida não passa por cima da seguinte");
        }
        float asked = -1;
        list.onRulerMenu = [&](float step) { asked = step; };
        click(list, list.rulerPoint(33), kRight);
        check(asked > 32 && asked < 35, "playlist: botão direito na régua abre o menu");
        song.meter = {3, 4};
        dragTo(list, list.rulerPoint(13), list.rulerPoint(30));
        check(near(song.loopStart, 12) && near(song.loopEnd, 36), "playlist: em 3/4 o trecho segue o compasso");
        const size_t put = arrange::insert(song, 30, 7);
        check(near(song.clips[put].start, 24) && near(song.clips[put].length, 24), "playlist: o clipe novo segue o compasso");
        ChannelRack waltz(song);
        waltz.setSize(900, 300);
        check(waltz.group() == 4 && near(song.lengthOf(song.pattern()), 24), "rack em 3/4: tempos de 4 passos, compassos de 12");
        song.meter = {};
        song.loopOn = false;

        { // bloco de áudio
            auto tone = std::make_shared<zest::SampleData>();
            tone->rate = 48000;
            tone->left.assign(48000 * 4, 0.3f);
            tone->right = tone->left;
            song.tempo = 120; // 4 s = 32 passos
            const int at = arrange::addAudio(song, tone, "Voz", 4, 16);
            list.refresh();
            auto clip = [&] { return song.clips[static_cast<size_t>(at)]; };
            int chosen = 0;
            const auto keep = list.onPatternSelected;
            list.onPatternSelected = [&](int) { ++chosen; };
            juce::Image shot(juce::Image::ARGB, list.getWidth(), list.getHeight(), true);
            juce::Graphics graphics(shot);
            list.paint(graphics);
            const int count = static_cast<int>(song.clips.size());
            click(list, list.pointFor(30, 4));
            check(chosen == 0 && static_cast<int>(song.clips.size()) == count, "playlist: clicar no áudio não troca de pattern");
            dragTo(list, list.pointFor(30, 4), list.pointFor(34, 5));
            check(near(clip().start, 20) && clip().track == 5, "playlist: arrastar move o áudio");
            dragTo(list, list.pointFor(20, 5), list.pointFor(28, 5));
            check(near(clip().start, 28) && std::abs(clip().offset - 1) < 0.01 && std::abs(clip().duration - 3) < 0.01,
                  "playlist: arrastar a borda esquerda corta o começo");
            const auto end = list.pointFor(52, 5).translated(-4, 0);
            dragTo(list, end, end.translated(list.pointFor(44, 5).x - list.pointFor(52, 5).x, 0));
            check(near(clip().start, 28) && std::abs(clip().duration - 2) < 0.01, "playlist: arrastar a borda direita encurta o áudio");
            click(list, list.pointFor(32, 5), kRight);
            check(static_cast<int>(song.clips.size()) == count - 1, "playlist: botão direito apaga o áudio");
            past.undo(song);
            list.refresh();
            check(static_cast<int>(song.clips.size()) == count, "playlist: desfazer traz o áudio de volta");
            {
                const auto shift = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
                const auto whole = clip();
                click(list, list.pointFor(36, 5), shift);
                const auto& right = song.clips.back();
                check(static_cast<int>(song.clips.size()) == count + 1 && near(right.start, 36)
                          && std::abs(clip().duration + right.duration - whole.duration) < 0.001
                          && std::abs(right.offset - (whole.offset + clip().duration)) < 0.001,
                      "playlist: Shift+clique corta o áudio em dois, sem perder nada");
                past.undo(song);
                list.refresh();
                check(static_cast<int>(song.clips.size()) == count && std::abs(clip().duration - whole.duration) < 0.001,
                      "playlist: desfazer junta de novo");
            }
            {
                const auto whole = clip();
                const auto from = list.fadeHandle(whole, false);
                const auto length = list.pointFor(whole.start + song.clipLength(whole), 5).x - list.pointFor(whole.start, 5).x;
                dragTo(list, from, from.translated(length / 3, 0));
                check(clip().fadeIn > 0.05 && std::abs(clip().duration - whole.duration) < 0.001
                          && std::abs(clip().start - whole.start) < 0.001f,
                      "playlist: arrastar a bolinha cria o fade, sem mover o bloco");
                const auto to = list.fadeHandle(clip(), true);
                dragTo(list, to, to.translated(-length / 4, 0));
                check(clip().fadeOut > 0.05 && clip().fadeIn + clip().fadeOut <= clip().duration + 0.001,
                      "playlist: fade de saída");
                past.undo(song);
                past.undo(song);
                list.refresh();
                check(clip().fadeIn == 0 && clip().fadeOut == 0, "playlist: desfazer tira os fades");
            }
            float step = -1;
            int track = -1;
            check(list.locate(list.pointFor(35, 6), step, track) && near(step, 32) && track == 6 && !list.locate({10, 100}, step, track),
                  "playlist: saber onde um arquivo foi solto");
            list.onPatternSelected = keep;
        }

        const int before = list.pointFor(64, 0).x;
        juce::MouseWheelDetails turn{};
        turn.deltaY = 0.5f;
        list.mouseWheelMove(event(list, {300, 100}, {300, 100}, ctrl), turn);
        check(list.pointFor(64, 0).x != before, "playlist: Ctrl+roda dá zoom");
    }

    // Mixer
    {
        using zest::EffectType;
        Project song;
        History past;
        Mixer desk(song);
        int saved = 0, changes = 0;
        desk.onCheckpoint = [&] { ++saved; past.checkpoint(song); };
        desk.onChanged = [&] { ++changes; };
        desk.setSize(1070, 420);

        {
            auto& knob = desk.eqKnob(0).slider;
            auto moved = [&](juce::ModifierKeys mods) {
                knob.setValue(0, juce::dontSendNotification);
                dragTo(knob, {20, 40}, {20, 10}, mods);
                return std::abs(knob.getValue());
            };
            const double normal = moved(kLeft);
            const double fine = moved(juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier));
            check(fine > 0 && fine < normal / 3, "mixer: Ctrl deixa o ajuste do knob mais fino");
            knob.setValue(0, juce::dontSendNotification);
            song.inserts[0].low = 0;
            past.clear();
            saved = changes = 0;
        }
        click(desk.strip(3), {10, 8});
        check(desk.selected() == 3, "mixer: clicar na faixa seleciona o insert");
        turn(desk.strip(3).fader, 0.5);
        check(juce::exactlyEqual(song.inserts[3].volume, 0.5f) && saved == 1, "mixer: fader muda o volume, um desfazer por arraste");
        turn(desk.strip(3).pan, -0.6);
        check(std::abs(song.inserts[3].pan + 0.6f) < 0.01f && saved == 2, "mixer: knob de pan");
        desk.strip(3).mute.onClick();
        check(song.inserts[3].muted, "mixer: botão silencia o insert");

        desk.strip(3).mute.onClick();
        song.inserts[3].output = 5;
        desk.solo(3);
        check(!song.inserts[3].muted && !song.inserts[5].muted && song.inserts[2].muted && !song.inserts[0].muted,
              "mixer: solo deixa o insert e o bus dele");
        desk.solo(3);
        check(!song.inserts[2].muted && !song.inserts[4].muted, "mixer: solo de novo traz todos de volta");
        song.inserts[3].output = 0;
        desk.strip(3).mute.onClick();

        desk.nameEditor().setText("Pratos", false);
        desk.nameEditor().onReturnKey();
        check(song.inserts[3].name == "Pratos", "mixer: renomear insert");
        desk.nameEditor().setText("Metais", false);
        desk.select(4);
        check(song.inserts[3].name == "Metais" && song.inserts[4].name != "Metais",
              "mixer: trocar de insert guarda o nome no insert certo");
        desk.select(3);

        turn(desk.eqKnob(0).slider, 6);
        turn(desk.eqKnob(1).slider, -3);
        turn(desk.eqKnob(2).slider, 9);
        check(std::abs(song.inserts[3].low - 6) < 0.01f && std::abs(song.inserts[3].mid + 3) < 0.01f
                  && std::abs(song.inserts[3].high - 9) < 0.01f, "mixer: equalizador de 3 bandas");

        auto& slots = song.inserts[3].slots;
        desk.addBox().setSelectedId(static_cast<int>(EffectType::Delay) + 1, juce::sendNotificationSync);
        desk.addPlugin(EffectType::Chorus);
        check(slots.size() == 2 && desk.slotCount() == 2 && slots[0].type == EffectType::Delay, "mixer: adicionar plugins");
        check(desk.slotView(0).knobs.size() == 3, "mixer: o plugin novo abre com os controles");
        saved = 0;
        turn(desk.slotView(0).knobs[1]->slider, 0.6);
        check(std::abs(slots[0].params[1] - 0.6f) < 0.01f && saved == 1, "mixer: knob do plugin");
        desk.slotView(0).title.onClick();
        check(desk.slotView(0).knobs.isEmpty(), "mixer: clicar no nome recolhe os controles");
        desk.slotView(0).power.onClick();
        check(!slots[0].on, "mixer: desligar plugin");
        desk.slotView(0).down.onClick();
        check(slots[0].type == EffectType::Chorus && slots[1].type == EffectType::Delay, "mixer: mover para baixo");
        desk.slotView(1).up.onClick();
        check(slots[0].type == EffectType::Delay, "mixer: mover para cima");
        desk.slotView(0).remove.onClick();
        check(slots.size() == 1 && slots[0].type == EffectType::Chorus && desk.slotCount() == 1, "mixer: remover plugin");
        past.undo(song);
        desk.refresh();
        check(song.inserts[3].slots.size() == 2 && desk.slotCount() == 2, "mixer: desfazer traz o plugin de volta");
        for (int i = 0; i < 12; ++i) desk.addPlugin(EffectType::Tremolo);
        check(song.inserts[3].slots.size() == 10 && !desk.addBox().isEnabled(), "mixer: no máximo 10 plugins");
        check(changes > 0, "mixer: avisa a janela principal das mudanças");
    }

    // Channel Rack
    {
        Project fresh;
        fresh.pattern().notes.clear();
        ChannelRack rack(fresh);
        History past;
        int saved = 0, changes = 0, settingsFor = -1, opened = -1, heard = -1, shownAt = -1;
        rack.onCheckpoint = [&] { ++saved; past.checkpoint(fresh); };
        rack.onChannelsChanged = [&] { ++changes; };
        rack.onOpenSettings = [&](int c) { settingsFor = c; };
        rack.onOpenPianoRoll = [&](int c) { opened = c; };
        rack.onPreview = [&](int c) { heard = c; };
        rack.onShowNotes = [&](int, float step) { shownAt = juce::roundToInt(step); };
        rack.setSize(rack.preferredWidth(32), rack.preferredHeight());
        const auto notes = [&]() -> std::vector<zest::Note>& { return fresh.pattern().notes; };
        const juce::ModifierKeys ctrlClick(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier),
            shiftClick(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);

        click(rack, rack.cell(0, 0).getCentre());
        click(rack, rack.cell(0, 4).getCentre());
        check(notes().size() == 2 && fresh.isStep(notes()[0]), "rack: clicar liga passos");
        click(rack, rack.cell(0, 4).getCentre());
        check(notes().size() == 1, "rack: clicar de novo desliga");
        dragTo(rack, rack.cell(1, 0).getCentre(), rack.cell(1, 3).getCentre());
        check(notes().size() >= 3, "rack: arrastar pinta");
        click(rack, rack.cell(0, 0).getCentre(), kRight);
        check(std::none_of(notes().begin(), notes().end(), [](const zest::Note& n) { return n.channel == 0; }), "rack: o botão direito apaga o passo");

        saved = 0;
        turn(rack.panKnob(1), -0.5);
        turn(rack.volumeKnob(1), 0.3);
        check(near(fresh.channels[1].config.pan, -0.5f) && near(fresh.channels[1].config.volume, 0.3f) && saved == 2 && changes > 0,
              "rack: knobs de pan e volume, um desfazer por arraste");
        rack.insertBox(1).change(5);
        auto& box = rack.insertBox(1);
        dragTo(box, {10, 100}, {10, 85}); // cinco pixels por canal, para cima
        check(fresh.channels[1].config.insert == 8 && box.value() == 8, "rack: arrastar o número escolhe o canal do mixer");

        const auto led = [&](int c) { return rack.ledArea(c).getCentre(); };
        click(rack, led(2));
        check(fresh.channels[2].muted, "rack: a luz silencia o canal");
        click(rack, led(2));
        click(rack, led(2), ctrlClick);
        check(!fresh.channels[2].muted && fresh.channels[0].muted && fresh.channels[4].muted, "rack: Ctrl+clique faz solo");
        click(rack, led(2), ctrlClick);
        check(!fresh.channels[0].muted && !fresh.channels[4].muted, "rack: Ctrl+clique de novo desfaz o solo");
        click(rack, led(4), shiftClick);
        click(rack, led(2), ctrlClick);
        check(fresh.channels[4].lockMute && !fresh.channels[4].muted && fresh.channels[0].muted, "rack: o canal travado não entra no solo");
        click(rack, led(2), ctrlClick);
        click(rack, led(4), shiftClick);

        click(rack, rack.nameArea(3).getCentre());
        check(settingsFor == 3 && fresh.currentChannel == 3, "rack: clicar no nome abre a janela do canal");
        settingsFor = -1;
        click(rack, rack.nameArea(1).getCentre(), ctrlClick);
        check(heard == 1 && settingsFor == -1 && fresh.currentChannel == 1, "rack: Ctrl+clique no nome só toca");

        // seletores
        const auto spot = [&](int c) { return rack.selector(c).getCentre(); };
        click(rack, spot(0));
        click(rack, spot(2), kRight);
        check(rack::selected(fresh) == std::vector<int>({0, 2}), "rack: o botão direito no seletor soma à escolha");
        dragTo(rack, spot(1), spot(3));
        check(rack::selected(fresh) == std::vector<int>({1, 2, 3}), "rack: arrastar nos seletores escolhe vários");
        rack.mouseDoubleClick(event(rack, spot(0), spot(0), kLeft));
        check(rack::selected(fresh).size() == fresh.channels.size(), "rack: dois cliques no seletor escolhem todos");

        // teclado
        const auto key = [&](int code, int mods = 0) { return rack.keyPressed(juce::KeyPress(code, juce::ModifierKeys(mods), 0)); };
        const int alt = juce::ModifierKeys::altModifier, ctrl = juce::ModifierKeys::ctrlModifier, shift = juce::ModifierKeys::shiftModifier;
        click(rack, spot(1));
        key(juce::KeyPress::downKey);
        check(fresh.currentChannel == 2, "rack: a seta para baixo escolhe o próximo canal");
        key(juce::KeyPress::upKey);
        key('2');
        check(fresh.channels[1].muted && key('2') && !fresh.channels[1].muted, "rack: a tecla 2 silencia o segundo canal");
        notes().clear();
        click(rack, rack.cell(1, 1).getCentre());
        key(juce::KeyPress::rightKey, ctrl | shift);
        check(notes().size() == 1 && near(notes()[0].start, 2), "rack: Shift+Ctrl+seta gira os passos");
        key('c', ctrl);
        click(rack, spot(3));
        key('v', ctrl);
        check(notes().size() == 2 && notes().back().channel == 3 && near(notes().back().start, 2), "rack: copiar e colar as notas do canal");
        key('z', alt);
        check(fresh.channels[3].zipped && rack.preferredHeight() < rack.getHeight(), "rack: Alt+Z recolhe o canal");
        key('u', alt);
        check(!fresh.channels[3].zipped, "rack: Alt+U abre os recolhidos");
        const auto moved = fresh.channels[3].id;
        key(juce::KeyPress::upKey, alt);
        check(fresh.channels[2].id == moved && fresh.currentChannel == 2, "rack: Alt+seta muda o canal de lugar");

        // tamanho do pattern e a miniatura do piano roll
        rack.lengthBox().change(20);
        check(fresh.pattern().steps == 20 && near(fresh.lengthOf(fresh.pattern()), 20), "rack: o tamanho do pattern vai de passo em passo");
        rack.lengthBox().change(0);
        zest::Note tune{4, 3, 4, 67, 0.8f};
        notes().push_back(tune);
        rack.refresh();
        click(rack, rack.cell(4, 9).getCentre());
        check(opened == 4 && notes().size() == 3, "rack: clicar na miniatura abre o piano roll");
        click(rack, rack.cell(4, 16).getCentre(), kRight);
        check(shownAt > 6 && shownAt < 10, "rack: o botão direito na miniatura abre o piano roll naquele ponto");

        // editor de gráficos: uma barra por passo
        notes().clear();
        click(rack, rack.cell(0, 2).getCentre());
        rack.setGraph(true);
        auto* graph = rack.getChildComponent(rack.getNumChildComponents() - 1);
        click(*graph, {2 * 16 + 8, 54}); // a um quarto do alto
        check(notes().size() == 1 && std::abs(notes()[0].velocity - 0.75f) < 0.01f, "rack: o editor de gráficos muda a força do passo");
        rack.setGraph(false);
        check(!rack.graphOpen(), "rack: fechar o editor de gráficos");

        // canais novos
        const int count = static_cast<int>(fresh.channels.size());
        const auto second = fresh.channels[1].id;
        rack::add(fresh, zest::Instrument::FM, 1);
        rack.refresh();
        check(static_cast<int>(fresh.channels.size()) == count + 1 && fresh.channels[1].config.type == zest::Instrument::FM
                  && fresh.channels[1].config.insert == 0 && fresh.channels[2].id == second && rack.panKnob(1).getValue() == 0.0,
              "rack: inserir põe o canal novo no lugar do clicado");
        while (rack::add(fresh, zest::Instrument::Hat)) {}
        rack.refresh();
        check(fresh.channels.size() == zest::kMaxChannels && !rack.addButton().isEnabled(), "rack: para no limite de canais");
        rack.setSize(rack.getWidth(), 400);
        rack.selectOnly(100);
        check(rack.nameArea(100).getY() > 0 && rack.nameArea(100).getBottom() < 400, "rack: escolher um canal longe rola até ele");
    }

    // janela do canal
    {
        using Page = ChannelWindow::Page;
        Project song;
        History past;
        ChannelWindow window(song);
        int saved = 0, changed = 0, sounds = 0;
        window.onCheckpoint = [&] { ++saved; past.checkpoint(song); };
        window.onChanged = [&] { ++changed; };
        window.onSound = [&](double) { ++sounds; };
        window.onResize = [&] { window.setSize(window.preferredSize().x, window.preferredSize().y); };
        window.show(4); // o synth do baixo
        auto& synth = song.channels[4].config;
        const int plain = window.preferredSize().y;
        check(window.page() == Page::Plugin && window.instrumentPage().knobCount() == 13 && !window.detailed(), "canal: o synth abre nos controles dele, sem a faixa das abas");
        turn(window.instrumentPage().knob(4), 3000);
        check(std::abs(synth.cutoff - 3000) < 5 && saved == 1 && changed >= 1, "canal: girar um knob muda o som, com um desfazer só");
        auto* wave = hinted<parts::ListField>(window, "Forma de onda");
        check(wave != nullptr && pick(wave->fill, "Triangular") && synth.wave == zest::Wave::Triangle && wave->text() == "Triangular", "canal: escolher a forma de onda");
        auto* target = hinted<parts::ListField>(window, "O que o LFO");
        check(target != nullptr && pick(target->fill, "Filtro") && synth.lfoTarget == 1 && synth.lfoDepth > 0, "canal: ligar o LFO já deixa ele se ouvir");
        window.gear().onClick();
        check(window.detailed() && window.preferredSize().y == plain + ChannelWindow::kStrip && window.page() == Page::Plugin, "canal: a engrenagem mostra a faixa das abas");

        // as abas
        const auto tab = [&](int index) { click(window.tabs(), window.tabs().areaOf(index).getCentre()); };
        tab(1);
        check(window.page() == Page::Envelope && window.envelopePage().isVisible() && !window.instrumentPage().isVisible(), "canal: clicar na aba troca a página");
        auto& envelope = window.envelopePage();
        envelope.choose(4); // o pitch
        turn(*hinted<FineSlider>(envelope, "Tempo de ataque"), 0.4);
        turn(*hinted<FineSlider>(envelope, "Quantidade"), 0.5);
        check(near(synth.envelopes[4].attack, 0.4f) && synth.envelopes[4].on && near(synth.envelopes[4].amount, 0.5f) && !synth.envelopes[1].on, "canal: cada alvo tem o seu envelope, e mexer na quantidade o liga");
        envelope.choose(0);
        check(hinted<FineSlider>(envelope, "Tempo de queda") == nullptr && hinted<FineSlider>(envelope, "Velocidade") != nullptr, "canal: o pan só tem LFO");
        auto* kind = hinted<parts::ListField>(envelope, "Tipo de filtro");
        check(kind != nullptr && pick(kind->fill, "HP") && synth.filterType == static_cast<int>(zest::FilterKind::HighPass), "canal: escolher o tipo de filtro");
        window.show(0);
        window.show(4);
        check(window.page() == Page::Envelope && window.detailed(), "canal: cada canal volta à página em que estava");
        song.currentChannel = 2;
        window.refresh();
        check(window.index() == 4, "canal: escolher outro canal no rack não troca o desta janela");

        // funções diversas
        tab(2);
        auto& misc = window.miscPage();
        saved = 0;
        hinted<NumberBox>(misc, "Cortar qual grupo?")->change(3);
        hinted<NumberBox>(misc, "Quantas notas ao mesmo tempo")->change(6);
        check(synth.cutGroup == 3 && synth.cutBy == 0 && synth.polyphony == 6 && saved == 2, "canal: grupo de corte e número de vozes");
        const auto pressed = [&](const char* text) {
            for (auto* b : inside<juce::TextButton>(window))
                if (b->getButtonText() == juce::String::fromUTF8(text)) b->onClick();
        };
        pressed("Cortar a si");
        check(synth.cutBy == synth.cutGroup && synth.cutGroup > 0, "canal: Cortar a si usa o mesmo grupo dos dois lados");
        auto* mono = hinted<parts::Lamp>(misc, "Uma nota de cada vez");
        click(*mono, {4, 8});
        check(synth.mono && mono->on(), "canal: a luz Mono liga a voz única");
        auto* way = hinted<parts::ListField>(misc, "Acorde do arpejo");
        check(way != nullptr && pick(way->fill, "Auto (sustentar)") && synth.arp.chord == zest::Arpeggio::Sustain, "canal: escolher o acorde do arpejo");
        auto* time = hinted<FineSlider>(misc, "Tempo do arpejo");
        turn(*time, 2);
        check(near(synth.arp.time, 2) && time->hint().endsWith("2:00"), "canal: o tempo do arpejo aparece em passos");

        // a faixa de cima
        const auto dial = [&](const char* name) { return hinted<FineSlider>(window, name); };
        turn(*dial("Volume do canal"), 0.25);
        turn(*dial("Pitch do canal"), 1);
        auto* reach = hinted<NumberBox>(window, "Alcance do botão de pitch");
        reach->change(song.channels[4].pitchRange * 2);
        check(near(song.channels[4].config.volume, 0.25f) && near(synth.tune, 2) && near(static_cast<float>(dial("Pitch do canal")->getValue()), 2), "canal: dobrar o alcance dobra a afinação e o botão fica parado");
        hinted<NumberBox>(window, "Canal do mixer")->change(7);
        check(synth.insert == 7, "canal: o número escolhe o canal do mixer");
        auto* light = hinted<parts::Lamp>(window, "Mudo / solo");
        click(*light, {8, 8});
        check(song.channels[4].muted && !light->on(), "canal: a luz silencia");
        click(*light, {8, 8});

        // o teclado da nota base
        std::vector<int> keys;
        window.onKeyDown = [&](int k, float) { keys.push_back(k); };
        window.onKeyUp = [&](int k) { keys.push_back(-k); };
        auto& root = *inside<RootBox>(misc).front();
        root.refresh();
        click(root, root.spotOf(62));
        check(keys == std::vector<int>({62, -62}), "canal: clicar numa tecla toca o canal");
        click(root, root.spotOf(57), kRight);
        check(synth.root == 57 && keys.size() == 2, "canal: o botão direito numa tecla escolhe a nota base");
        dragTo(root, root.spotOf(48).withY(56), root.spotOf(60).withY(56));
        check(synth.lowKey == 48 && synth.highKey == 60, "canal: arrastar em cima do teclado escolhe a faixa de teclas");
        check(past.undo(song) && song.channels[4].config.highKey >= 127, "canal: a faixa inteira se desfaz de uma vez");
        window.refresh();

        // o áudio
        rack::add(song, zest::Instrument::Sampler);
        auto& sampler = song.channels.back();
        auto wav = std::make_shared<zest::SampleData>();
        wav->rate = 48000;
        for (int i = 0; i < 9600; ++i) wav->left.push_back(0.4f * std::sin(static_cast<float>(i) * 0.05f) * (1 - static_cast<float>(i) / 9600));
        wav->right = wav->left;
        setSound(sampler, wav, song.tempo);
        window.show(static_cast<int>(song.channels.size()) - 1);
        check(window.page() == Page::Sample && window.detailed() && !window.hides(), "canal: o sampler abre no áudio, sem engrenagem");
        auto& sample = window.samplePage();
        const float first = sampler.sample->left[100];
        click(*hinted<parts::Lamp>(sample, "Virar a onda"), {4, 8});
        check(sounds == 1 && near(sampler.sample->left[100], -first) && near(sampler.source()->left[100], first), "canal: inverter a fase refaz o áudio e guarda o original");
        const std::pair<zest::Instrument, int> kinds[] = {{zest::Instrument::FM, 4}, {zest::Instrument::Pluck, 2}, {zest::Instrument::Bass808, 2},
                                                          {zest::Instrument::Organ, 6}, {zest::Instrument::Kick, 0}};
        bool all = true;
        for (const auto& [type, count] : kinds) {
            rack::add(song, type);
            window.show(static_cast<int>(song.channels.size()) - 1);
            auto& page = window.instrumentPage();
            all = all && window.page() == Page::Plugin && page.knobCount() == count;
            for (int k = 0; k < page.knobCount(); ++k) turn(page.knob(k), page.knob(k).getMaximum());
        }
        check(all && near(song.channels[6].config.amount, 12) && near(song.channels[8].config.length, 3), "canal: FM, Pluck, 808 e órgão mostram os controles certos");
        window.show(5);
        song.channels[5].config.sampleMode = zest::SampleMode::Granular;
        window.refresh();
        window.open(Page::Plugin);
        check(window.instrumentPage().knobCount() == 7 && window.hides(), "canal: no modo granular o sampler tem controles próprios");

        // camadas
        rack::add(song, zest::Instrument::Sampler);
        const int layer = static_cast<int>(song.channels.size()) - 1;
        song.channels.back().layering.on = true;
        for (auto& c : song.channels) c.selected = false;
        song.channels[1].selected = song.channels[3].selected = true;
        window.show(layer);
        check(window.page() == Page::Misc && !window.miscPage().isVisible(), "canal: a camada só tem a página dela");
        pressed("Pôr na camada");
        check(rack::children(song, layer) == std::vector<int>({1, 3}), "canal: Pôr na camada pega os canais escolhidos");
        click(*hinted<parts::Lamp>(window, "Cada nota toca o canal seguinte"), {4, 8});
        check(song.channels[static_cast<size_t>(layer)].layering.mode == Layering::Sequential, "canal: tocar os canais da camada em sequência");
        rack::select(song, {0});
        pressed("Mostrar os canais");
        check(rack::selected(song) == std::vector<int>({1, 3}), "canal: Mostrar os canais escolhe no rack os da camada");

        // os modelos, na barra
        std::vector<int> steps;
        int menus = 0;
        window.show(4);
        window.presetBar().onStep = [&](int way) { steps.push_back(way); };
        window.presetBar().onMenu = [&] { ++menus; };
        auto& bar = window.presetBar();
        click(bar, {bar.getWidth() - 27, 10});
        click(bar, {bar.getWidth() - 12, 10});
        click(bar, {20, 10});
        check(steps == std::vector<int>({-1, 1}) && menus == 1, "canal: as setas passam pelos modelos e o nome abre a lista");
    }

    // saída, sends e sidechain pelo mixer
    {
        Project song;
        History past;
        Mixer mixer(song);
        mixer.onCheckpoint = [&] { past.checkpoint(song); };
        mixer.setSize(1080, 420);
        mixer.select(1);
        auto choose = [](juce::ComboBox& box, int id) { box.setSelectedId(id, juce::sendNotificationSync); };
        auto enabled = [](juce::ComboBox& box, int id) { return box.isItemEnabled(id); };
        choose(mixer.outputBox(), 5 + 1);
        check(song.inserts[1].output == 5, "mixer: escolher a saída");
        mixer.select(5);
        check(!enabled(mixer.outputBox(), 1 + 1) && enabled(mixer.outputBox(), 6 + 1),
              "mixer: saída que fecharia um ciclo fica desligada");
        check(!enabled(mixer.addSendBox(), 1 + 1), "mixer: send que fecharia um ciclo também");
        mixer.select(1);
        choose(mixer.addSendBox(), 7 + 1);
        check(song.inserts[1].sends.size() == 1 && song.inserts[1].sends[0].to == 7 && mixer.sendCount() == 1,
              "mixer: adicionar send");
        check(!enabled(mixer.addSendBox(), 7 + 1), "mixer: não repete o mesmo destino");
        auto& send = mixer.sendView(0);
        send.level.onDragStart();
        send.level.setValue(0.3, juce::sendNotificationSync);
        send.pre.onClick();
        check(std::abs(song.inserts[1].sends[0].level - 0.3f) < 0.01f && song.inserts[1].sends[0].pre,
              "mixer: volume do send e antes do fader");
        choose(mixer.sendView(0).destination, 8 + 1);
        check(song.inserts[1].sends[0].to == 8, "mixer: trocar o destino do send");
        past.undo(song);
        mixer.refresh();
        check(song.inserts[1].sends[0].to == 7, "mixer: desfazer");
        mixer.sendView(0).remove.onClick();
        check(song.inserts[1].sends.empty() && mixer.sendCount() == 0, "mixer: remover send");

        mixer.select(6);
        mixer.addPlugin(zest::EffectType::Compressor);
        auto* box = mixer.slotView(0).sidechain.get();
        check(box != nullptr, "mixer: o compressor tem a lista de sidechain");
        if (box != nullptr) choose(*box, 1 + 1);
        check(song.inserts[6].slots[0].sidechain == 1, "mixer: escolher o sidechain");
        mixer.select(1);
        check(mixer.outputBox().indexOfItemId(1 + 1) < 0, "mixer: o próprio insert nem aparece como saída");
        choose(*[&] { mixer.select(6); return mixer.slotView(0).sidechain.get(); }(), 1000);
        check(song.inserts[6].slots[0].sidechain == -1, "mixer: tirar o sidechain");
        mixer.select(0);
        check(!mixer.outputBox().isVisible() && mixer.sendCount() == 0, "mixer: o Master não tem saída nem sends");
    }

    // tap tempo
    {
        TapTempo tap;
        check(tap.tap(10.0) == 0, "tap tempo: um toque só não muda nada");
        double bpm = 0;
        for (int i = 1; i <= 6; ++i) bpm = tap.tap(10.0 + i * 0.5);
        check(std::abs(bpm - 120) < 0.01, "tap tempo: toques a cada meio segundo são 120 BPM");
        check(tap.tap(20.0) == 0 && std::abs(tap.tap(20.75) - 80) < 0.01 && tap.justStarted(),
              "tap tempo: depois de uma pausa, começa outra série");
    }

    // browser, com cliques de verdade
    {
        Project song;
        {
            const auto home = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("zest-lib", "");
            home.getChildFile("sons/sub").createDirectory();
            home.getChildFile("sons/bumbo.wav").replaceWithText("x");
            home.getChildFile("sons/sub/voz.wav").replaceWithText("x");
            home.getChildFile("sons/notas.txt").replaceWithText("x");
            const auto settings = home.getChildFile("biblioteca.json");
            Project mine = Project::blank();
            Browser shelf(mine);
            shelf.library().open(settings);
            shelf.library().setFolder(home.getChildFile("sons"));
            shelf.refresh();
            const auto count = [](const Browser& b, Browser::Kind kind) {
                return std::count_if(b.rows().begin(), b.rows().end(), [&](const Browser::Row& r) { return r.kind == kind; });
            };
            check(count(shelf, Browser::Kind::File) == 2, "browser: lista os áudios da pasta e das subpastas");
            const auto voice = "file:" + home.getChildFile("sons/sub/voz.wav").getFullPathName();
            shelf.library().toggleTag(voice, "Voz");
            shelf.library().toggleFavorite("fx:2");
            shelf.library().toggleFavorite(voice);
            shelf.setFilter("Voz");
            check(count(shelf, Browser::Kind::File) == 2, "browser: o filtro mostra a voz (em Favoritos e na pasta)");
            Browser again(mine);
            again.library().open(settings);
            again.refresh();
            check(again.library().isFavorite("fx:2") && again.library().tagsOf(voice).contains("Voz")
                      && again.rows()[0].kind == Browser::Kind::Folder && count(again, Browser::Kind::File) == 3,
                  "browser: favoritos e etiquetas continuam depois de fechar");
            home.deleteRecursively();
        }
        {
            const auto flat = Analyzer::eqResponse({0, 0, 0}, 48000);
            const auto boosted = Analyzer::eqResponse({12, 0, 0}, 48000);
            check(std::abs(flat[100]) < 0.1f && boosted[2] > 10 && std::abs(boosted[800]) < 1,
                  "EQ: a curva desenhada é a do equalizador");
            std::array<float, 3> gains{0, 0, 0};
            Analyzer view;
            view.setSize(500, 300);
            view.getEq = [&] { return gains; };
            view.onEq = [&](int band, float db) { gains[static_cast<size_t>(band)] = db; };
            const auto from = view.eqPoint(1).toInt();
            dragTo(view, from, from.translated(0, -40));
            check(gains[1] > 3 && near(gains[0], 0), "EQ: arrastar o ponto do meio muda só os médios");
        }
        Browser browser(song);
        int pattern = -1, imports = 0, previewed = -1;
        std::vector<int> instruments, effects;
        browser.onPattern = [&](int i) { pattern = i; browser.refresh(); }; // refaz a lista durante o clique
        browser.onAddInstrument = [&](zest::Instrument t) { instruments.push_back(static_cast<int>(t)); rack::add(song, t); browser.refresh(); };
        browser.onAddEffect = [&](zest::EffectType t) { effects.push_back(static_cast<int>(t)); };
        browser.onImport = [&] { ++imports; };
        browser.onPreviewChannel = [&](int c) { previewed = c; };
        browser.setSize(190, 900);
        auto clickRow = [&](Browser::Kind kind) {
            for (int i = 0; i < static_cast<int>(browser.rows().size()); ++i)
                if (browser.rows()[static_cast<size_t>(i)].kind == kind) {
                    click(browser, {60, 3 + i * Browser::kRow + 5});
                    return true;
                }
            return false;
        };
        clickRow(Browser::Kind::Pattern);
        clickRow(Browser::Kind::Instrument);
        clickRow(Browser::Kind::Effect);
        clickRow(Browser::Kind::Import);
        check(pattern == 0 && instruments.size() == 1 && effects.size() == 1 && imports == 1,
              "browser: pattern, instrumento, efeito e importar");
        check(!clickRow(Browser::Kind::Sample), "browser: sem samples, nenhum aparece");
        auto sample = std::make_shared<zest::SampleData>();
        sample->left = sample->right = {0.1f, 0.2f};
        song.channels[1].sample = sample;
        song.channels[1].sampleName = "palma.wav";
        browser.refresh();
        check(clickRow(Browser::Kind::Sample) && previewed == 1, "browser: clicar num sample toca");
        const auto open = browser.rows().size();
        click(browser, {60, 8}); // a pasta Patterns
        check(browser.rows().size() == open - 1, "browser: fechar uma pasta");
        click(browser, {60, 8});
        check(browser.rows().size() == open, "browser: abrir de novo");
    }
    // gravação: a "entrada" vale o número da amostra, para saber o que ficou
    {
        zest::Engine engine(48000);
        engine.setTempo(120);
        auto sequence = std::make_unique<zest::Sequence>();
        sequence->length = 64;
        engine.setSequence(std::move(sequence));
        Recorder recorder;
        recorder.start(48000, 500, 60);
        std::vector<float> in(256), left(256), right(256);
        long long frame = 0;
        auto run = [&](int blocks) {
            for (int b = 0; b < blocks; ++b) {
                for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(frame++) * 1.0e-6f;
                engine.process(left.data(), right.data(), 256);
                const int from = engine.songFrom();
                if (from < 256) recorder.push(in.data() + from, in.data() + from, 256 - from);
                recorder.drain();
            }
        };
        run(10); // parado: nada é gravado
        engine.play(true);
        const long long pressed = frame;
        run(600); // um compasso de contagem (96000 amostras) e mais um pouco
        const auto take = recorder.finish();
        const long long expected = pressed + 96000 + 500;
        check(take != nullptr && std::llabs(std::llround(take->left[0] * 1.0e6) - expected) <= 1,
              "gravação: começa depois da contagem, descontado o atraso da placa");
        check(take != nullptr && std::llabs(static_cast<long long>(take->left.size()) - (frame - expected)) <= 1
                  && std::llabs(std::llround(take->left.back() * 1.0e6) - (frame - 1)) <= 1,
              "gravação: nada se perde nem se repete");
        recorder.start(1000, 0, 2);
        std::vector<float> loud(300, 0.5f);
        for (int i = 0; i < 10; ++i) {
            recorder.push(loud.data(), loud.data(), 300);
            recorder.drain();
        }
        const bool full = recorder.full();
        const auto limited = recorder.finish();
        check(full && limited != nullptr && limited->left.size() == 2000 && recorder.dropped() == 0,
              "gravação: para no tamanho máximo");
        recorder.start(48000, 0, 60);
        check(recorder.finish() == nullptr, "gravação vazia não vira nada");
    }
    // busca de comandos
    {
        CommandSearch search;
        search.setSize(560, 420);
        int ran = 0, closed = 0;
        search.onClosed = [&] { ++closed; };
        search.open({{juce::String::fromUTF8("Exportar…"), "ARQUIVO", "Ctrl+R", [&] { ran = 1; }},
                     {"Compasso 3/4", juce::String::fromUTF8("OPÇÕES"), "", [&] { ran = 2; }},
                     {"Zest Reverb", "EFEITOS", "", [&] { ran = 3; }}});
        check(search.matches() == 3 && search.isVisible(), "busca: abre com todos os comandos");
        search.editor().setText("opcoes 3/4", true);
        search.editor().onTextChange();
        check(search.matches() == 1 && search.match(0) == "Compasso 3/4", "busca: acha sem acento, pelo menu e pelo nome");
        search.editor().onReturnKey();
        check(ran == 2 && closed == 1 && !search.isVisible(), "busca: Enter executa e fecha");
        search.open({});
        search.editor().onReturnKey();
        search.editor().onEscapeKey();
        check(ran == 2 && !search.isVisible(), "busca: Esc fecha sem fazer nada");
    }
    // janela interna
    {
        juce::Component workspace, inside;
        workspace.setSize(900, 600);
        FloatingPanel panel("Teste", inside, 200, 100);
        workspace.addAndMakeVisible(panel);
        panel.setBounds(20, 30, 400, 300);
        panel.maximiseButton().onClick();
        check(panel.getBounds() == workspace.getLocalBounds(), "janela: maximizar");
        workspace.setSize(700, 500);
        check(panel.getBounds() == workspace.getLocalBounds(), "janela: acompanha a área");
        panel.maximiseButton().onClick();
        check(panel.getBounds() == juce::Rectangle<int>(20, 30, 400, 300), "janela: restaurar");
    }

    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
