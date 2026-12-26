// Playlist: a música montada com blocos em 500 pistas. À esquerda (ou à direita) o seletor, com o que dá para pôr nela;
// em cima a miniatura, a régua e os marcadores. As ferramentas e os menus ficam no título da janela.
//
// O código está dividido em: Playlist.cpp (medidas, rolagem e o que mexe na música), PlaylistPaint.cpp (desenho),
// PlaylistMouse.cpp (mouse), PlaylistMenu.cpp (título, menus e atalhos) e ClipMenu.cpp (os menus dos blocos e das pistas).
#pragma once
#include <optional>
#include "Live.hpp"
#include "Arrange.hpp"
#include "ClipArt.hpp"
#include "ClipPicker.hpp"
#include "Dialog.hpp"
#include "MenuBuilder.hpp"
#include "NameBox.hpp"
#include "Snap.hpp"

class ClipProperties;

class Playlist final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    enum class Tool { Draw, Paint, Delete, Mute, Slip, Slice, Select, Zoom, Playback };
    static constexpr int kTools = 9;
    using Chosen = arrange::Chosen;

    explicit Playlist(Project& project);
    ~Playlist() override;

    std::function<void()> onCheckpoint;  // antes de alterar o projeto
    std::function<void()> onChanged;     // os blocos, as pistas ou os marcadores mudaram
    std::function<void()> onListChanged; // também os canais, os patterns ou o mixer
    std::function<void(int)> onPattern;  // trocar o pattern atual
    std::function<void(int)> onChannel;  // selecionar um canal
    std::function<void(float)> onSeek;   // passo
    std::function<void()> onPlay, onStop;
    std::function<void()> onTitle;       // o que o título da janela mostra mudou
    std::function<bool()> typingActive;  // o teclado está tocando notas?
    std::function<void(const juce::String&)> onMessage;
    /** O que a janela principal empresta. */
    struct Host {
        DialogHost* dialogs = nullptr;
        NameBox* names = nullptr;
        std::function<void(const juce::String& title, const juce::String& types, std::function<void(const juce::File&)>)> open;
        std::function<bool()> detached;
        std::function<void(bool)> detach;
        std::function<void(int channel)> openChannel;
        std::function<void(int channel)> editSample;
        std::function<void(int channel)> loadSample;
        std::function<void(int channel)> findTempo;           // pergunta o andamento do áudio dele
        std::function<void(int channel, bool pan)> automate;  // uma linha de automação para o pan ou o volume dele
        std::function<void(int lane)> openLane; // a janela da linha de automação com este `id`
        live::Player* player = nullptr; // o modo performance
        std::function<void(const std::function<void(live::Player&, float now)>&)> perform; // um disparo, a partir de onde a música está
        std::function<void()> prepare;
        std::function<void(float at, float to)> jump; // tocando: quando a música chegar em `at`, segue em `to`
        /** Abre o pattern no piano roll (de um canal, ou -1) ou no channel rack, naquele passo dele. */
        std::function<void(int pattern, int channel, float step, bool rack)> openPattern;
        std::function<void(MenuBuilder&)> fillPattern; // o menu do pattern atual
        std::function<void(bool first, bool naming)> findEmptyPattern;
        std::function<void(MenuBuilder&, int track)> fillInstruments; // cada um cria uma pista de instrumento
        std::function<void(int track, int channel)> linkInstrument;   // a pista passa a ser deste canal
        std::function<void(std::shared_ptr<const zest::SampleData>)> hear;
        /** Toca a música a partir do passo só com este bloco e as automações; -1: chega. */
        std::function<void(int clip, float step)> audition;
        std::function<void(const juce::StringArray& files, float step, int track, bool onHeader)> drop;
        std::function<void()> purgeClips;
        /** Um arquivo por pista ou por grupo: desde o começo da música (0), do que há na pista (1) ou só o trecho escolhido (2). */
        std::function<void(bool groups, int from)> exportTracks;
        std::function<void()> renderPlugins; // antes de virar áudio, pega o que está nas janelas dos plugins
        /** Os botões de uma pista de áudio: a entrada (0), ouvir (1) e gravar (2), no insert dela. */
        std::function<void(int insert, int which)> pressInput;
        std::function<void(MenuBuilder&, int insert)> fillInputs; // as entradas de áudio que ele pode gravar
        std::function<bool(int insert, int which)> inputLit;
        std::function<juce::String(int insert)> inputName; // vazio: nenhuma entrada
        std::function<float(int insert)> level; // de 0 a 1, para os cabeçalhos
    } host;
    /** O que a grade faz quando a música sai da tela: 0 nada, 1 pula para a tela seguinte, 2 anda junto. */
    int follow = 0;

    // ---------------- título ----------------
    juce::Component& leftTools() { return tools_; }
    void showOptions(juce::Component* near);
    void fillOptions(MenuBuilder& m);
    /** O ▸ depois do nome da versão, no título: a lista delas, embaixo de `under`. */
    void showArrangements(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed);
    /** O ▸ depois do nome do conteúdo escolhido. */
    void showSources(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed);
    void nextArrangement(int by);
    void nextSource(int by);
    /** O conteúdo que o próximo clique põe; Nothing se não há nenhum do tipo em foco. */
    ClipSource source() const;
    juce::String sourceName() const;

    // ---------------- o que as outras partes do app usam ----------------
    /** Chame quando o projeto mudar por fora (desfazer, abrir, notas novas). */
    void refresh();
    /** O projeto agora é outro: nada do anterior continua escolhido ou guardado para colar. */
    void startOver();
    /** O tamanho da grade em passos; nunca zero. */
    float snap() const;
    void setTool(Tool tool);
    Tool tool() const { return tool_; }
    /** Em que passo a música está; menos que zero: a Playlist não é o que vai tocar. */
    void setPlayhead(float step, bool playing = true);
    // ---------------- modo performance ----------------
    /** Tocando, com os clipes antes do marcador de começo prontos para disparar: nada se edita. */
    bool performing() const { return host.player != nullptr && host.player->running(); }
    /** Cada clipe disparado entra na fila da pista? */
    bool queueing() const { return queueing_; }
    void performingChanged();
    /** O que mudou desde o quadro anterior: o que cada pista toca e quanto já passou. */
    void followLaunches();
    /** A área de performance inteira na largura da grade. */
    void showZone();
    void switchPerforming();
    /** Rola até o passo ficar perto do meio. */
    void showStep(float step);
    /** O passo (no começo do compasso) e a pista de um ponto da grade. */
    bool locate(juce::Point<int> p, float& step, int& track) const;
    Chosen selected() const;
    void select(const Chosen& which);
    /** Escolhe um conteúdo, como um clique no seletor. */
    void choose(const ClipSource& source);
    /** Solta o conteúdo neste ponto, como se viesse do seletor. */
    void putSource(const ClipSource& source, juce::Point<int> p) { place(source, p, false); }
    int trackUnder(juce::Point<int> p) const { return trackAt(p.y); }
    /** Todos os blocos deste pattern. */
    void selectPattern(int pattern);
    void chooseChannel(int channel);
    /** Prende cada pista ao conteúdo que mais aparece nela, ou solta todas. */
    void lockTracks(bool lock);
    void resetEmptyTracks();
    /** As pistas de `from` a `to` ficam escolhidas. */
    void pickTracks(int from, int to);
    /** Como os áudios esticam: os dos blocos escolhidos ou todos. */
    void fillStretchMenu(MenuBuilder& m, bool onlyChosen);
    /** Leva a música ao marcador seguinte (ou anterior). */
    void jumpToMarker(int direction);
    /** Pixel do começo daquele passo, no meio da altura da pista (usado nos testes). */
    juce::Point<int> pointFor(float step, int track) const;
    juce::Point<int> rulerPoint(float step) const;
    ClipPicker& picker() { return picker_; }
    Project& project() { return project_; }

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify(const juce::MouseEvent&, float scale) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void seekTo(float step);

private:
    // ---------------- opções ----------------
    /** O que está escolhido nos menus; fica guardado nas preferências. */
    struct Options {
        enum Behind { Nothing, Plain, Cel, Glass, Aqua, Solid, Strong };
        enum Segments { NoSegments, Beats, Bars, FourBars, ByMarkers };
        int contrast = 1, segments = FourBars, behind = Cel, level = 16, headerDrop = 3, noteInk = 2, editIn = 2, jumps = 0, pickerWidth = 2;
        juce::Colour colour{0xff34444e}; // da grade
        bool invert = true, separators = true, keepLabels = true, content = true, shadow = true, hideCollapsed = false;
        bool showFades = true, showGain = true, gainScale = true, smoothScroll = true, precise = true;
        bool map = true, highMap = false, mapMarkers = true, audioControls = true, audioLevels = true, instrumentLevels = false;
        bool resizeLeft = true, wheelNudges = false, headerLocks = false, manualFades = false, snapFades = false, variants = true, selectDropped = false;
        bool fades = true, quiet = false, stretch = false, stepping = false, sliding = true;
        bool scrollTo = true, lasso = false, picker = true, pickerRight = false;
        bool clipProgress = true, trackProgress = true;
    } o_;
    void readOptions();
    /** Guarda, relê e redesenha. */
    void setOption(const char* pref, const juce::var& value);

    // ---------------- medidas ----------------
    static constexpr int kHeads = 109, kFlag = 18, kTitle = 15, kLow = 36, kFolded = 6;
    /** Até esta altura, um clipe é só o título, com o conteúdo atrás do nome. */
    int tileHeight() const { return project_.performing ? 2 * kLow : kLow; }
    static constexpr float kStepWidth = 3.75f, kNarrowest = 0.04f, kWidest = 192;
    static constexpr int kSizes[] = {33, 50, 100, 150, 200}; // as alturas de pista dos menus, em %
    struct Areas {
        juce::Rectangle<int> picker, splitter, add, box, map, left, right, size, ruler, flags, heads, gutter, grid, scroll, up, down;
    };
    Areas areas() const;
    bool flagsShown() const { return !project_.markers.empty() || !project_.tempoChanges.empty(); }
    float xFor(float step) const { return gridX_ + (step - first_) * stepWidth_; }
    float stepAt(float x) const { return first_ + (x - gridX_) / stepWidth_; }
    /** A altura de cada pista muda com o tamanho dela e com os grupos fechados: refaz a conta de onde cada uma começa. */
    void measure();
    /** Com `size` vezes a altura que o botão do canto escolhe. */
    int naturalHeight(int track) const;
    int heightOf(int track) const { return tops_[static_cast<size_t>(track) + 1] - tops_[static_cast<size_t>(track)]; }
    int yFor(int track) const { return gridY_ + tops_[static_cast<size_t>(track)] - top_; }
    int trackAt(int y) const;
    bool folded(int track) const; // recolhida no grupo dela
    juce::Range<int> tracksSeen(const Areas& a) const;
    float seen() const;  // quantos passos cabem à vista
    float total() const; // até onde dá para rolar
    void clampScroll();
    void zoomTo(float stepWidth, float x);
    void levelTo(int level, int y);
    void showRange(float from, float to, float margin);
    void showTracks(int from, int to);
    void showTrack(int track);
    void zoomFar();
    void flipZoom();
    void zoomOnSelection();
    void rollBy(int tracks);

    // ---------------- encaixe ----------------
    float gridSize(float step) const; // 0: livre
    /** O passo do encaixe mais perto; `down`: o começo da divisão em que ele está. */
    float snapped(float step, bool free, bool down = false) const;
    /** Quanto andar para `from` ir até perto de `to`. */
    float snappedMove(float from, float to, bool free) const;

    // ---------------- blocos ----------------
    std::vector<Clip>& clips() { return project_.clips; }
    const std::vector<Clip>& clips() const { return project_.clips; }
    /** O lugar do bloco na tela, da linha da pista até a sombra. */
    juce::Rectangle<int> areaOf(const Clip& clip) const;
    /** O bloco `b` é desenhado na frente do `a`, que vem antes dele na lista? */
    bool above(const Clip& a, const Clip& b) const;
    int clipUnder(juce::Point<int> p) const;
    bool anyChosen() const;
    /** Os escolhidos ou, sem nenhum, todos. */
    Chosen targets() const;
    /** Faz a mudança como um passo só do desfazer. */
    void edit(const std::function<void()>& how);
    /** O mesmo quando ela pode não dar certo: nada muda se devolve falso. */
    bool attempt(const std::function<bool(Project&)>& how, bool lists = false);
    void changed(bool lists = false);
    /** No meio de um gesto: as listas só são refeitas quando o botão sobe. */
    void changing();
    void onClips(const Chosen& which, const std::function<void(Clip&)>& how);
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    /** Um bloco novo, igual ao último mexido com o mesmo conteúdo. */
    Clip fresh(const ClipSource& source, float start, int track) const;
    /** O que um clique põe nesta pista: o que ela prende ou o escolhido no seletor. */
    ClipSource sourceFor(int track) const;
    void remember(const Clip& clip);
    void hear(const Chosen& which);
    void copyClips();
    void cutClips();
    void pasteClips();
    void duplicateClips();
    void deleteClips();
    void shiftClips(int bySnap, int tracks);
    void muteClips(bool mute);
    void quantizeClips();
    void groupClips(bool together);
    void uniqueClips(const Chosen& which);
    void uniqueSample(const Chosen& which);
    void mergeClips(const Chosen& which, bool similar);
    void mergeAutomation();
    /** Os blocos viram um áudio só, com os efeitos dos canais deles no mixer. */
    void consolidate(const Chosen& which, bool fromSongStart, bool keep);
    void consolidateTracks(bool fromSongStart);
    void pitchClips(int semitones);
    void reverseClips();
    void space(bool open, bool cut);
    void trim();
    void chopClips(const Chosen& which, size_t how);
    void crossfade(int clip, int other);

    // ---------------- tempo escolhido ----------------
    bool timeChosen() const { return project_.loopOn && project_.loopEnd > project_.loopStart + 0.001f; }
    void setTime(float from, float to);
    /** E os blocos que tocam nele. */
    void selectTime(float from, float to);
    void selectTimeAround();
    void moveTime(int by);
    void selectAll();
    void deselect();

    // ---------------- pistas ----------------
    TrackInfo& track(int t) { return project_.tracks[static_cast<size_t>(t)]; }
    const TrackInfo& track(int t) const { return project_.tracks[static_cast<size_t>(t)]; }
    std::vector<int> chosenTracks() const;
    bool trackChosen(int t) const { return track_ >= 0 && t >= juce::jmin(track_, trackEnd_) && t <= juce::jmax(track_, trackEnd_); }
    void chooseTrack(int t, bool extend = false);
    juce::String hintAt(bool& other);
    juce::String zoneHint(int zone, bool& other) const;
    void editTracks(const std::function<void(int)>& how);
    juce::String titleOf(int t) const;
    void toggleMute(int t, bool group);
    void toggleSolo(int t, bool group);
    void foldAll(bool fold);
    void moveTracks(int by);
    void nameTrack(int t);
    void setTrackSource(int t, const ClipSource& source);
    void autoName(int t);
    void nameClipsAsTrack(int t);
    void addAudioTrack();

    // ---------------- marcadores ----------------
    std::vector<Marker>& markers() { return project_.markers; }
    int markerUnder(juce::Point<int> p) const;
    int tempoUnder(juce::Point<int> p) const;
    void putMarker(const Marker& marker);
    void addMarkerAt(float step);
    void autoMarker();
    void addTwo();
    void addMarkers(int bars);
    void addJump();
    void addKey(int root, int highlight);
    void placeLoop() { placeLoopAt(markerPlace()); }
    void placeLoopAt(float step);
    void loopMarkers();
    void addSignatureAt(float step, float to, int index);
    void nameMarker(int index);
    void removeMarkers();
    void moveSection(int index, int by);
    juce::String markerText(const Marker& marker) const;
    juce::String freeName(const juce::String& usual, bool alone) const;
    float markerPlace() const;
    juce::Point<int> nameSpot(float step) const;
    void askTempo(float step, int index);
    /** Leva a música ao marcador seguinte ou ao anterior. */
    /** Leva a música para lá, na hora ou, tocando, na próxima linha da opção de quantizar os saltos. */

    // ---------------- desenho ----------------
    struct Ink;
    struct Canvas;
    const clipart::Notes& notesOf(int pattern) const;
    void paintMap(juce::Graphics&, const Areas&);
    void paintRuler(juce::Graphics&, const Areas&);
    void paintFlags(juce::Graphics&, const Areas&);
    void paintCorner(juce::Graphics&, const Areas&);
    void paintHeads(juce::Graphics&, const Areas&);
    void paintHead(juce::Graphics&, const Areas&, int track);
    void paintInputs(juce::Graphics&, int track);
    void paintProgress(juce::Graphics&, const Clip&, int index, juce::Rectangle<int> area);
    void paintClock(juce::Graphics&, juce::Rectangle<int> head, int track);
    juce::Rectangle<int> queueButton(const Areas& a) const { return juce::Rectangle<int>(a.box.getRight() - 28, a.box.getBottom() - 27, 19, 19); }
    void pressLive(const juce::MouseEvent& e, const Areas& a);
    void paintGrid(juce::Graphics&, const Areas&);
    using Spans = std::vector<juce::Range<int>>;
    Spans shadowsOf(const std::vector<int>& clipsOfTrack) const;
    void paintSeams(juce::Graphics&, const Canvas&, juce::Range<int> tracks, const std::vector<Spans>& shadows);
    void paintRims(juce::Graphics&, juce::Rectangle<int> r, juce::Rectangle<int> grid) const;
    void paintClip(juce::Graphics&, const Canvas&, const Clip&, int index);
    void paintBody(juce::Graphics&, const Canvas&, juce::Rectangle<int> body, int track, const Ink&);
    void paintTitle(juce::Graphics&, const Clip&, int index, juce::Rectangle<int> r, const Ink&);
    void paintNotes(juce::Graphics&, const Clip&, juce::Rectangle<int> r, const Ink&);
    void paintWave(juce::Graphics&, const Clip&, int index, juce::Rectangle<int> r, juce::Colour colour);
    void paintCurve(juce::Graphics&, const Clip&, juce::Rectangle<int> r, juce::Colour colour);
    static juce::String gainText(float gain);
    void paintHandles(juce::Graphics&, const Clip&, int index, juce::Rectangle<int> body, juce::Colour colour);
    void paintScroll(juce::Graphics&, const Areas&);
    void paintGesture(juce::Graphics&, const Areas&);
    void paintPlayhead(juce::Graphics&, const Areas&);
    void paintBorders(juce::Graphics&, const Areas&);
    Ink inkOf(const Clip& clip, int index, bool low) const;
    juce::Rectangle<int> flagArea(size_t marker) const;
    juce::Rectangle<int> tempoArea(size_t change) const;
    juce::String tempoText(size_t change) const;
    float mapX(const Areas& a, float step) const;
    juce::Range<float> mapView(const Areas& a) const;
    juce::Rectangle<int> thumb(const Areas& a) const;
    juce::Rectangle<int> bodyOf(const Clip& clip) const; // vazio numa pista baixa
    juce::Rectangle<int> lampOf(int track) const;
    juce::Rectangle<int> foldOf(int track) const; // vazio em quem não comanda um grupo
    /** Os botões de uma pista de áudio: a entrada, ouvir e gravar. */
    juce::Rectangle<int> inputOf(int track, int which) const;

    // ---------------- partes de um bloco ----------------
    enum class Part { None, Icon, Title, Body, Left, Right, FadeIn, FadeOut, TensionIn, TensionOut, Gain, Point, Bend, Warp };
    struct Spot {
        Part part = Part::None;
        int clip = -1, item = -1; // o ponto da automação ou a batida
        bool operator==(const Spot& o) const { return part == o.part && clip == o.clip && item == o.item; }
    };
    juce::String clipHint(const Spot& spot, float step, juce::Point<int> p);
    Spot spotAt(juce::Point<int> p) const;
    /** O grupo do bloco debaixo do mouse; 0: nenhum. */
    int groupUnder() const { return hovered_.clip >= 0 && hovered_.clip < static_cast<int>(clips().size()) ? clips()[static_cast<size_t>(hovered_.clip)].group : 0; }
    /** Onde fica uma alça de fade, a da tensão dele ou a do ganho. */
    std::optional<juce::Point<float>> handleOf(size_t clip, Part part) const;
    /** Um ponto da automação na tela; `between`: o do meio do caminho até o próximo. */
    juce::Point<float> pointOf(const Clip& clip, const AutomationLane& lane, size_t index, bool between) const;
    juce::Range<float> rangeOf(const AutomationLane& lane) const;
    AutomationLane* laneOf(const Clip& clip);
    const AutomationLane* laneOf(const Clip& clip) const;
    bool audioShown() const { return focus_ == ClipSource::Audio && o_.fades; }

    // ---------------- mouse ----------------
    enum class Drag { None, Move, Left, Right, Paint, Erase, Mute, Slip, Slice, Box, Lasso, Zoom, Scrub, Pan, Fade, Tension, Gain, Point, Bend, Steps, Warp, Rescale,
                      Map, MapLeft, MapRight, Scroll, Seek, Time, Marker, Tempo, Button, Level, TrackSize, Splitter, Carry, Hear, Launch };
    enum class Arrow { Left, Right, Up, Down };
    struct Gesture {
        Drag what = Drag::None;
        Arrow arrow = Arrow::Left;  // o botão de rolar que está apertado
        juce::Point<int> from, now;
        float step = 0;             // onde começou
        int height = 0, track = 0;  // e em que altura dentro de todas as pistas, e a pista
        float value = 0;            // o valor de antes
        float by = 0;               // quanto já andou, em passos e em pistas
        int lines = 0;
        int clip = -1, item = -1;   // o bloco pego e a parte dele; andando, o lugar dele entre os que andam
        Part part = Part::None;
        std::vector<Clip> before;   // como eram os que andam
        Chosen moving;
        std::vector<arrange::Edge> edges;
        std::vector<char> chosen;   // os que já estavam escolhidos
        AutomationLane lane;        // a linha de antes
        bool started = false;       // já entrou no desfazer?
        bool copies = false, right = false, adds = false, mute = false;
        float first = 0;            // a rolagem de antes
        int top = 0;
        std::vector<std::pair<int, int>> painted; // onde o pincel já passou
        juce::Path path;
        juce::uint32 at = 0;        // quando começou, para o clique demorado
        bool held = false, still = true;
        juce::ModifierKeys mods;
    } drag_;
    void press(const juce::MouseEvent& e);
    void pressGrid(const juce::MouseEvent& e);
    void pressRight(const juce::MouseEvent& e);
    void pressEmpty(const juce::MouseEvent& e, bool paint);
    void pressClip(const juce::MouseEvent& e, const Spot& spot);
    bool pressHandle(const juce::MouseEvent& e, const Spot& spot);
    void pressRuler(const juce::MouseEvent& e);
    void pressCorner(const juce::MouseEvent& e, const Areas& a);
    void pressHead(const juce::MouseEvent& e, const Areas& a);
    void pressMap(const juce::MouseEvent& e, const Areas& a);
    void begin(Drag what);
    /** Antes da primeira mudança do gesto: guarda no desfazer. */
    void touch();
    void dragged(juce::Point<int> p, juce::ModifierKeys mods);
    void dragMove(juce::Point<int> p, juce::ModifierKeys mods);
    void dragEdges(juce::Point<int> p, juce::ModifierKeys mods);
    void dragPaint(juce::Point<int> p, juce::ModifierKeys mods);
    void dragBox();
    void dragFade(juce::Point<int> p, juce::ModifierKeys mods);
    void dragPoint(juce::Point<int> p, juce::ModifierKeys mods);
    void dragWarp(juce::Point<int> p);
    void rescale(juce::Point<int> p, bool quarters);
    void dragSteps(juce::Point<int> p, juce::ModifierKeys mods);
    void dragMarker(juce::Point<int> p, juce::ModifierKeys mods);
    void dragTracks(juce::Point<int> p);
    void sweep(juce::Point<int> p);
    void finish(juce::ModifierKeys mods);
    void scrub(juce::Point<int> p);
    void sliceAlong(juce::Line<float> line, bool trimSmallest);
    juce::Line<float> sliceLine(juce::Point<int> p, juce::ModifierKeys mods) const;
    void held();
    void scrollBy(Arrow way);
    void timerCallback() override;
    void hover(juce::Point<int> p);
    void sliceHere();
    void circle(juce::Point<int> p);
    int zoneAt(juce::Point<int> p) const; // o que acende debaixo do mouse; 0: nada
    juce::MouseCursor cursorAt(juce::Point<int> p) const;
    /** Várias voltas seguidas da roda são uma mudança só no desfazer. */
    void wheelCheckpoint();
    /** O seletor: um conteúdo arrastado para a grade. */
    void carry(const juce::MouseEvent& e, const ClipSource& source);
    void place(const ClipSource& source, juce::Point<int> p, bool free);
    void selectWith(const Chosen& which, juce::ModifierKeys mods);
    /** Um ponto novo na automação, que já fica na mão. */
    void addPoint(int clip, juce::Point<int> p, bool keepLevel, bool free);
    void removePoint(int clip, int point);
    void holdPoint();
    /** O valor que uma altura do bloco de automação quer dizer. */
    float valueAt(const Clip& clip, const AutomationLane& lane, int y) const;
    /** Zera o que uma alça mexe. */
    void resetHandle(const Spot& spot);
    /** O mouse está na ponta direita do último bloco de uma escolha? */
    bool atLastEdge(const Spot& spot) const;

    // ---------------- título, menus e atalhos ----------------
    struct Strip final : juce::Component {
        std::function<void()> layout;
        void resized() override { if (layout) layout(); }
    };
    void makeTools();
    void updateTools();
    void option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback);
    void choice(MenuBuilder& m, const char* text, const char* pref, int now, std::initializer_list<const char*> names);
    void setFocus(int kind);
    void nextFocus();
    void fillEdit(MenuBuilder& m);
    void fillTools(MenuBuilder& m);
    void fillView(MenuBuilder& m);
    void fillSnap(MenuBuilder& m);
    void fillSelect(MenuBuilder& m);
    void fillGroup(MenuBuilder& m);
    void fillZoom(MenuBuilder& m);
    void fillMarkers(MenuBuilder& m);
    void fillPicker(MenuBuilder& m);
    void fillUnused(MenuBuilder& m);
    void fillSort(MenuBuilder& m, int kind);
    void fillSources(MenuBuilder& m, const std::vector<ClipSource>& list);
    std::vector<ClipSource> allSources();
    std::vector<ClipSource> sourcesOn(int track) const;
    void fillStretch(MenuBuilder& m, const std::vector<int>& channels);
    void fillMeters(MenuBuilder& m, const Chosen& which);
    void fillAdd(MenuBuilder& m);
    void markerMenu(int index, float step);
    void fillPlace(MenuBuilder& m, float step);
    void tempoMenu(int index);
    void trackMenu(int track);
    void clipMenu(int clip, juce::Rectangle<int> under);
    Chosen about(int clip) const;
    void fillClip(MenuBuilder& m, int clip, const char* open);
    void changeSource(const Chosen& which, const ClipSource& to);
    void fillPoints(MenuBuilder& m, int clip);
    void fillCurve(MenuBuilder& m, const ClipFade& fade, const std::function<std::function<void()>(std::function<void(ClipFade&)>)>& set, bool whole);
    int neighbour(int clip, bool out) const;
    void fillMode(MenuBuilder& m, int track);
    void fillLive(MenuBuilder& m, int track);
    void linkAudio(int insert);
    void removeTracks();
    void fillPattern(MenuBuilder& m, int clip);
    void fillAudio(MenuBuilder& m, int clip);
    void fillAutomation(MenuBuilder& m, int clip);
    void fillRegions(MenuBuilder& m, const Chosen& which);
    void fillChop(MenuBuilder& m, const Chosen& which);
    void fillFade(MenuBuilder& m, const Chosen& which, bool out);
    void handleMenu(const Spot& spot);
    void pointMenu(const Spot& spot);
    void sourceMenu(const ClipSource& source, juce::Component& near);
    void tabMenu(int kind, juce::Component& near);
    void focusMenu(int which);
    void setSnapKind(snap::Kind kind);
    void zoomBy(float times);
    void quickZoom(int which);
    void nameSource(const ClipSource& source, juce::Component* near);
    void iconMenu(MenuBuilder& m, const ClipSource& source, juce::Component* near);
    void setColourOf(const ClipSource& source, juce::Colour colour);
    void cloneSource(const ClipSource& source, bool links);
    void removeSource(const ClipSource& source);
    void selectUnused(int kind);
    void selectSource(const ClipSource& source);
    void sortSources(int kind, rack::Order by);
    void cloneWindow();
    void bringWindow();
    void clipWindow(const Chosen& which);
    void tellWindow();
    void nameArrangement();
    bool keyDown(const juce::KeyPress& key);
    void openSource(const Clip& clip, float step, bool other);
    /** Os canais dos blocos de áudio escolhidos, ou os de todos os áudios. */
    std::vector<int> audioChannels(bool onlyChosen) const;
    void onChannels(const std::vector<int>& which, const std::function<void(ChannelData&)>& how, bool scaled = false);

    Project& project_;
    Strip tools_;
    juce::OwnedArray<ToolButton> buttons_;
    ToolButton magnet_;
    ClipPicker picker_;

    Tool tool_ = Tool::Paint;
    snap::Kind snap_ = snap::Main;
    int focus_ = ClipSource::Pattern; // o tipo que fica na frente e que o mouse mexe por dentro
    int kind_ = ClipSource::Pattern;  // o tipo do conteúdo escolhido
    int audio_ = 0, automation_ = 0; // o `id` do canal e o da linha de automação escolhidos

    // o que está à vista
    float stepWidth_ = kStepWidth, first_ = 0;
    int top_ = 0;                          // quantos pixels foram rolados para baixo
    std::array<int, kTracks + 1> tops_{};  // onde cada pista começa
    int gridX_ = 0, gridY_ = 0, gridRight_ = 0;
    struct View {
        float stepWidth = kStepWidth, first = 0;
        int top = 0, level = 16;
    } unzoomed_;
    bool zoomed_ = false;
    bool painted_ = false; // o último clique pôs um bloco: o segundo de dois não abre ele

    int track_ = -1, trackEnd_ = -1; // as pistas escolhidas; -1: nenhuma
    std::vector<Clip> clipboard_, last_; // os últimos blocos mexidos, um de cada conteúdo
    /** A janela de propriedades aberta, os clipes que ela mostra e a escolha e a quantidade de quando isso foi decidido. */
    struct Properties {
        SafePointer<ClipProperties> window;
        Chosen shown, chosen;
        size_t count = 0;
    } properties_;
    std::optional<zest::AutomationPoint> copiedPoint_;
    std::optional<float> copiedValue_;
    std::vector<zest::AutomationPoint> copiedState_;
    mutable std::map<int, clipart::Notes> notes_; // refeitas quando algo muda
    std::vector<Project::Edges> edges_; // os fades como tocam

    float playhead_ = -1, start_ = 0; // tocando, onde está; parado, de onde vai tocar
    bool playing_ = false, song_ = false;
    bool telling_ = false; // avisando o app de uma mudança feita aqui
    timeline::Position position() const { return {true, playing_, false}; }
    juce::Range<float> column() const; // a da grade em que a posição está, sem o indicador preciso
    float thinnest() const; // de quanto em quanto há uma linha fina na grade; 0: nenhuma
    juce::Point<int> mouse_{-1, -1};
    Spot hovered_;
    int zone_ = 0;
    std::vector<juce::Point<float>> trail_; // por onde o mouse passou, para o laço mágico
    juce::uint32 lastWheel_ = 0;
    juce::Image backdrop_;
    juce::String backdropFile_;
    bool menuOpen_ = false; // o "+" aceso
    bool queueing_ = false;
    std::vector<int> launched_; // as pistas disparadas pelo botão do mouse que está apertado
    std::vector<std::pair<int, int>> shownLive_; // o que cada pista toca e quantos pixels dele já passaram, como estão na tela

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Playlist)
};
