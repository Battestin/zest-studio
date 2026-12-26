// Uma Playlist montada sozinha, para usar com o mouse e o teclado de mentira.
#pragma once
#include "piano_bench.hpp"
#include "../app/Playlist.hpp"

/**
 * Uma Playlist do tamanho em que ela abre, com 12 pixels por passo, encaixe de um passo e 120 BPM (8 passos por segundo).
 * Há dois patterns de um compasso (16 passos), nenhum bloco, e cada pista tem 48 pixels: 15 de título e o resto de conteúdo.
 */
struct Stage {
    static constexpr float kPixels = 12;
    Project project;
    History history;
    std::unique_ptr<Playlist> made;
    juce::Component desk;
    NameBox names;
    DialogHost dialogs;
    std::vector<float> sought;
    std::vector<int> channels;      // os canais abertos
    std::vector<std::pair<int, float>> auditions;
    juce::String message;
    int played = 0, stopped = 0;

    Stage() {
        for (const char* key : {"playlist.passos", "playlist.zero", "playlist.esticar", "playlist.roda", "playlist.prender", "playlist.fades.encaixe", "playlist.fades.manuais",
                                "playlist.recolhidas", "playlist.seletor.direita", "playlist.seletor.vazios", "playlist.miniatura.alta"}) prefs::set(key, false);
        for (const char* key : {"playlist.fades", "playlist.deslizar", "playlist.esquerda", "playlist.seletor", "playlist.variantes", "playlist.miniatura"}) prefs::set(key, true);
        prefs::set("playlist.altura", 16);
        prefs::set("playlist.saltos", 0);
        prefs::set("playlist.encaixe", static_cast<int>(snap::Main));
        snap::main() = snap::Step;
        made = std::make_unique<Playlist>(project);
        roll().onCheckpoint = [this] { history.checkpoint(project); };
        roll().onSeek = [this](float step) { sought.push_back(step); };
        roll().onPlay = [this] { ++played; };
        roll().onStop = [this] { ++stopped; };
        roll().onPattern = [this](int i) { project.currentPattern = i; };
        roll().onChannel = [this](int i) { project.currentChannel = i; };
        roll().onMessage = [this](const juce::String& text) { message = text; };
        roll().host.names = &names;
        roll().host.dialogs = &dialogs;
        roll().host.openChannel = [this](int i) { channels.push_back(i); };
        roll().host.audition = [this](int clip, float step) { auditions.emplace_back(clip, step); };
        desk.setSize(1400, 1000);
        desk.addAndMakeVisible(roll());
        desk.addChildComponent(names);
        desk.addChildComponent(dialogs);
        dialogs.setBounds(desk.getLocalBounds());
        roll().setSize(1026, 958);
        clear();
    }
    Playlist& roll() { return *made; }
    std::vector<Clip>& clips() { return project.clips; }
    Clip& clip(size_t i) { return project.clips[i]; }
    TrackInfo& track(int t) { return project.tracks[static_cast<size_t>(t)]; }

    /** Tudo como no começo: nenhum bloco, nenhum marcador, o pincel na mão e o foco nos patterns. */
    void clear() {
        project = Project::blank();
        project.tempo = 120;
        project.patterns.resize(2);
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < 4; ++i) project.patterns[static_cast<size_t>(k)].notes.push_back({static_cast<float>(i * 4), 1, 0, 60 + 2 * k + i});
        roll().startOver();
        roll().refresh();
        roll().setTool(Playlist::Tool::Paint);
        roll().choose({ClipSource::Pattern, 0});
        press('3', kShift); // 12 pixels por passo
        prefs::set("playlist.altura", 16);
        press('F', kShift), press('F', kShift); // relê as opções
        focus(ClipSource::Pattern);
        roll().showStep(0);
        sought.clear(), channels.clear(), auditions.clear();
        message = {};
        played = stopped = 0;
    }
    /** Um clique no ícone do canto que põe este tipo na frente. */
    void focus(int kind) { click(roll(), {corner() + (kind == ClipSource::Audio ? 14 : kind == ClipSource::Automation ? 42 : 68), 10}); }
    int left() { return roll().pointFor(0, 0).x; }  // onde a grade começa, com ela no passo 0
    int corner() { return left() - 81; }            // onde começam os ícones do foco
    juce::Point<int> body(float step, int t) { return roll().pointFor(step, t); }
    juce::Point<int> title(float step, int t) { return roll().pointFor(step, t).translated(0, -24); }
    juce::Point<int> head(int t) { return {left() - 90, roll().pointFor(0, t).y}; }
    juce::Point<int> lamp(int t) { return {left() - 22, roll().pointFor(0, t).y + 7}; }
    juce::Point<int> arrow(int t) { return {left() - 38, roll().pointFor(0, t).y + 7}; }
    /** A linha entre esta pista e a de baixo. */
    juce::Point<int> divider(int t) { return {left() - 60, roll().pointFor(0, t).y + 16}; }

    int put(float start, int t, float length = 16, int pattern = 0) {
        auto c = arrange::fresh(project, {ClipSource::Pattern, pattern}, t, start);
        c.length = length;
        const int made = arrange::add(project, c);
        roll().refresh();
        return made;
    }
    /** Um áudio destes segundos numa pista. */
    int sound(double seconds, float start, int t) {
        auto data = std::make_shared<zest::SampleData>();
        data->rate = 1000;
        for (int i = 0; i < static_cast<int>(seconds * 1000); ++i) data->left.push_back(0.5f * std::sin(static_cast<float>(i) * 0.3f));
        data->right = data->left;
        const int made = arrange::addAudio(project, data, "som", t, start);
        roll().refresh();
        return made;
    }
    /** Uma linha de automação com estes pontos e o bloco dela. */
    int curve(std::vector<zest::AutomationPoint> points, float start, int t) {
        AutomationLane lane;
        lane.name = "curva";
        lane.points = std::move(points);
        const int made = arrange::add(project, arrange::fresh(project, {ClipSource::Automation, arrange::addLane(project, lane)}, t, start));
        roll().refresh();
        return made;
    }

    bool press(int code, juce::ModifierKeys mods = {}) { return roll().keyPressed(K(code, mods, 0)); }
    bool choose(const char* item) {
        return pick([this](MenuBuilder& m) { roll().fillOptions(m); }, item);
    }
    void drag(const std::vector<juce::Point<int>>& path, juce::ModifierKeys mods = kLeft) { drag(path, mods, mods); }
    /** Com umas teclas ao apertar e outras no resto do caminho. */
    void drag(const std::vector<juce::Point<int>>& path, juce::ModifierKeys first, juce::ModifierKeys then) {
        roll().mouseDown(event(roll(), path.front(), path.front(), first));
        for (size_t i = 1; i < path.size(); ++i) roll().mouseDrag(event(roll(), path[i], path.front(), then));
        roll().mouseUp(event(roll(), path.back(), path.front(), then));
    }
    void twice(juce::Point<int> p, juce::ModifierKeys mods = kLeft) {
        click(roll(), p, mods);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), p.toFloat(), mods, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                 juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &roll(), &roll(), now, p.toFloat(), now, 2, false);
        roll().mouseDown(e);
        roll().mouseDoubleClick(e);
        roll().mouseUp(e);
    }
    void wheel(juce::Point<int> p, float by, juce::ModifierKeys mods = {}) {
        juce::MouseWheelDetails w{};
        w.deltaY = by;
        roll().mouseWheelMove(event(roll(), p, p, mods), w);
    }
    void undo() {
        history.undo(project);
        roll().refresh();
    }
};
