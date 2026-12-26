// Piano roll: as notas do canal em foco no pattern atual. Em cima a miniatura e a régua, à esquerda o teclado e
// embaixo a faixa de controle, com um nível de cada nota. As ferramentas e os menus ficam no título da janela.
//
// O código está dividido em: PianoRoll.cpp (medidas, rolagem e o que mexe nas notas), PianoPaint.cpp (desenho),
// PianoMouse.cpp (mouse) e PianoMenu.cpp (título, menus e atalhos).
#pragma once
#include "Dialog.hpp"
#include "MenuBuilder.hpp"
#include "NameBox.hpp"
#include "NoteTools.hpp"
#include "Snap.hpp"
#include "TimeParts.hpp"
#include <bitset>
#include <optional>

class PianoRoll final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    enum class Tool { Draw, Paint, Drums, Delete, Mute, Slice, Select, Zoom, Playback };
    static constexpr int kTools = 9;
    /** As janelas de ferramentas. */
    enum class Box { Riff, Chords, Articulate, Quantize, Chop, Arpeggiate, Strum, Flam, Claw, Limit, Flip, Randomize, Levels, Lfo };

    explicit PianoRoll(Project& project);
    ~PianoRoll() override;

    std::function<void()> onCheckpoint; // antes de alterar o projeto
    std::function<void()> onNotesChanged;
    std::function<void(int, int)> onPreview; // canal, tecla
    std::function<void(float)> onSeek;       // passo
    std::function<bool()> typingActive;      // o teclado está tocando notas?
    std::function<void(int)> onChannel;      // trocar o canal em foco
    std::function<void(int)> onInstrument;   // abrir a janela de um canal
    std::function<void()> onPlay, onStop;    // tocar o pattern, e parar voltando ao começo
    std::function<void(const juce::String&)> onMessage;
    /** O que a janela principal empresta. */
    struct Host {
        DialogHost* dialogs = nullptr;
        NameBox* names = nullptr;
        juce::File folder; // onde ficam os modelos e as notas guardadas
        std::function<void(const juce::String& title, const juce::String& types, std::function<void(const juce::File&)>)> open;
        std::function<void(const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)>)> save;
        std::function<bool()> detached;
        std::function<void(bool)> detach;
        std::function<void()> purgeClips;
        std::function<void()> browse; // mostra a pasta das notas guardadas no browser
        std::function<void(int channel, const std::vector<int>& keys, float seconds)> hear; // toca um acorde
        std::function<bool()> playing;
        std::function<float()> position; // em passos, no pattern; -1 parado no começo
        std::function<void(std::function<bool(int key, bool down)>)> listen; // quem ouve o teclado antes do canal; `true`: a nota não toca
        std::function<juce::uint32()> edits;      // quantas mudanças o projeto já teve...
        std::function<void(juce::uint32)> backTo; // ...e a volta a esse ponto, quando uma prévia é desfeita
    } host;
    /** O que a grade faz quando a música sai da tela: 0 nada, 1 pula para a tela seguinte, 2 anda junto. */
    int follow = 0;

    // ---------------- título ----------------
    juce::Component& leftTools() { return left_; }
    juce::Component& rightTools() { return right_; }
    void showOptions(juce::Component* near);
    /** O ▸ depois do nome do canal, no título: a lista de canais, embaixo de `under`. */
    void showChannels(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed);
    /** A roda no nome troca de canal: só os que têm notas ou, com `all`, qualquer um. */
    void nextChannel(int by, bool all);
    void fillOptions(MenuBuilder& m);

    // ---------------- o que as outras partes do app usam ----------------
    /** Chame quando o projeto mudar por fora (desfazer, abrir) ou o canal trocar. */
    void refresh();
    /** O tamanho da grade em passos; nunca zero. */
    float snap() const;
    void setTool(Tool tool);
    Tool tool() const { return tool_; }
    /** Em que passo do pattern a música está. `song`: é a música que toca, e com `step` menor que zero o pattern não está nela agora. */
    void setPlayhead(float step, bool playing = true, bool song = false);
    /** Rola até o passo ficar perto do meio. */
    void showStep(float step);
    void openTool(Box which);
    const edit::Notes& clipboard() const { return clipboard_; }
    const edit::Selection& selection() const { return selection_; }
    void select(edit::Selection which);
    /** Pixel do começo daquele passo, no meio da linha da tecla (usado nos testes). */
    juce::Point<int> pointFor(float step, int key) const;
    /** O mesmo na faixa de controle, na altura do valor. */
    juce::Point<int> levelPoint(float step, float value) const;
    Project& project() { return project_; }

    // ---------------- para as janelas de ferramentas ----------------
    int channel() const { return project_.currentChannel; }
    edit::Notes& notes() { return project_.pattern().notes; }
    const edit::Notes& notes() const { return project_.pattern().notes; }
    tools::Place place() const;
    /** Troca as notas sem criar um passo no desfazer: é a prévia de uma ferramenta. */
    void preview(edit::Notes notes, edit::Selection chosen);
    /** `before` são as notas de antes da ferramenta: o que está na tela vira um passo só do desfazer. */
    void keep(edit::Notes before);
    /** As linhas vermelhas do ritmo que a janela Quantizar mostra. */
    void setGuides(std::function<std::vector<float>(float from, float to)> guides);
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void changed();
    /** O nível que a faixa de controle mostra; `kRepeatLevel` é a repetição. */
    int level() const { return level_; }
    static constexpr int kRepeatLevel = tools::kLevels;
    /** A tônica e a escala em uso: do menu ou descobertas; `scale` -1 quando não há. */
    struct Scale {
        int root = 0, scale = -1;
    };
    /** Num passo, ou no começo do que está à vista: um marcador de tom troca a escala dali para a frente. */
    Scale scale(float step = -1) const;
    /** Passa a encaixar as notas nesta escala. */
    void useScale(int root, int scale);
    /** A tecla da escala mais perto desta. */
    int inScale(int key) const;
    juce::String channelName() const { return project_.channels[static_cast<size_t>(channel())].name; }
    const Host& services() const { return host; }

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

    void readOptions();
    /** Todas as notas do canal à vista. */
    void zoomFar();

private:
    /** O carimbo: o que um clique põe. */
    enum Stamp { kOneNote, kChordDown, kChordUp, kOthers };
    bool automatic() const { return stamp_ == kChordDown || stamp_ == kChordUp; }

    // ---------------- opções ----------------
    /** O que está escolhido no menu Exibir; fica guardado nas preferências. */
    struct Options {
        int laneHeight = 139, contrast = 1, segments = 3, highlight = 1, root = 0, keyboard = 1, labels = 2;
        juce::Colour colour{0xff34444e}; // da grade
        bool laneHidden = false, swapped = false, invert = true, map = true, highMap = false, mapMarkers = true, keepLabels = true, shadow = false, rounded = false;
        bool precise = true, smoothScroll = true, helpers = true, chordName = false, ghosts = true, editGhosts = false, wave = false, whiteOnly = true, lengthInBox = true;
        bool snapScale = false, resizeLeft = false, wheelNudges = false, smoothLevels = false, mono = false, hearPlaying = false, hold = true, lasso = false;
        bool autoLocate = false, sameType = false;
        juce::Array<juce::var> hiddenGhosts; // o `id` dos canais que não aparecem
    } o_;
    /** Guarda, relê e redesenha. */
    void setOption(const char* pref, const juce::var& value);

    // ---------------- medidas ----------------
    static constexpr int kKeysWidth = 73, kRight = 21, kFlag = 18, kRowHeight = 18;
    static constexpr float kStepWidth = 24, kNarrowest = 3, kWidest = 192;
    struct Areas {
        juce::Rectangle<int> corner, map, left, right, size, ruler, flags, keys, grid, scroll, up, down, splitter, control, lane, zoom;
    };
    Areas areas() const;
    bool flagsShown() const;
    int laneHeight() const { return juce::jlimit(30, juce::jmax(30, getHeight() - 160), o_.laneHeight); }
    float xFor(float step) const { return kKeysWidth + (step - first_) * stepWidth_; }
    float stepAt(float x) const { return first_ + (x - kKeysWidth) / stepWidth_; }
    int yFor(int key) const;       // o alto da linha da tecla
    int keyAt(int y) const;
    float levelAt(int y) const;    // o valor naquela altura da faixa de controle
    float yOfLevel(float value) const;
    juce::Range<float> levelsSeen() const; // com o zoom da faixa, só um pedaço dela
    float seen() const;            // quantos passos cabem à vista
    float total() const;           // até onde dá para rolar
    void clampScroll();
    void centre();
    void zoomTo(float stepWidth, float x);
    void rowsTo(int height, int y);
    void showRange(float from, float to, int low, int high, float margin);
    void zoomOnSelection();

    // ---------------- encaixe ----------------
    float gridSize() const; // 0: livre
    /** O passo do encaixe mais perto; `down`: o começo da divisão em que ele está. */
    float snapped(float step, bool free, bool down = false) const;
    /** Quanto andar para `from` ir até perto de `to`, em passos inteiros do encaixe. */
    float snappedMove(float from, float to, bool free) const;
    bool bySnapLines() const;
    /** O destaque que vale num passo: o do último marcador de tom antes dele ou, sem nenhum, o do menu. Como em `Options::highlight`. */
    std::pair<int, int> highlightAt(float step) const;
    bool scaleSnap(float step = -1) const;
    int toScale(int key, float step = -1) const;

    // ---------------- notas ----------------
    edit::Selection targets() const { return tools::targets(notes(), selection_, channel()); }
    bool isChosen(size_t i) const { return i < chosen_.size() && chosen_[i] != 0; }
    int noteUnder(juce::Point<int> p) const;
    int ghostUnder(juce::Point<int> p) const;
    int chainUnder(juce::Point<int> p) const; // a nota que toca o fim desta, no ponto entre as duas
    /** Faz a mudança como um passo só do desfazer. */
    void edit(const std::function<void()>& how);
    void onTargets(const std::function<void(zest::Note&)>& how);
    /** O nível que a faixa mostra, de 0 a 1. */
    float laneValue(const zest::Note& note) const;
    void setLaneValue(zest::Note& note, float value) const;
    zest::Note fresh(float start, int key) const;
    void remember(const zest::Note& note);
    void hear(int key);
    void deleteNotes(const edit::Selection& which);
    void copyNotes();
    void pasteNotes();
    void duplicateNotes();
    void nudge(float steps, int keys);
    void rotateNotes(int by);
    void glueNotes();
    void legato();
    void quickQuantize(bool ends);
    void quickChop();
    void muteNotes(bool mute);
    void space(bool open, bool cut);
    void trim();
    /** As teclas de um acorde que combina com o que já toca; `down`: a clicada é a mais aguda. */
    std::vector<int> chordKeys(float start, int key, bool down) const;
    void chordForSelection();
    /** Sem nenhuma escala em uso, põe um marcador de tom no começo: o acorde automático precisa de um. */
    void giveKey();
    std::vector<zest::Note> stampNotes(float start, int key) const;
    void selectAll();
    void deselect();
    void selectTime(float from, float to);
    void selectTimeAround();
    void moveTime(int by);
    bool timeChosen() const { return to_ > from_ + 0.001f; }
    std::vector<zest::Note> ghosts() const;
    bool ghostShown(int channel) const;
    void gatherOutside();
    void locate();
    /** `ask`: a janela de importar aparece mesmo que não haja o que escolher. */
    void loadScore(const juce::File& file, bool ask = false);
    void takeScore(const edit::Notes& found, bool blend, const std::vector<zest::MeterChange>& meters);
    void saveScore(const juce::File& file);
    bool pasteMidi();
    void copyMidi();

    // ---------------- marcadores ----------------
    std::vector<Marker>& markers() { return project_.pattern().markers; }
    int markerUnder(juce::Point<int> p) const;
    void addMarker();
    void addMarkerAt(float step);
    void addSignature();
    /** `index`: o marcador que vira a mudança; -1: um novo. */
    void addSignatureAt(float step, int index);
    void autoMarker();
    /** Dentro do tempo escolhido: um no começo e outro no fim ou, com `bars`, um a cada tantos compassos. */
    void addMarkers(int bars);
    void addKey(int root, int highlight);
    void nameMarker(int index);
    void removeMarkers();
    /** Troca o trecho deste marcador com o de antes ou o de depois; os marcadores ficam onde estão. */
    void moveContent(int index, int by);
    juce::String markerText(const Marker& marker) const;
    juce::Point<int> nameSpot(float step) const;
    void markerMenu(int index);
    void loopMenu();
    /** Põe na ordem dos passos. */
    void putMarker(const Marker& marker);
    float markerPlace() const;
    juce::String freeName(const juce::String& usual, bool alone) const;

    // ---------------- desenho ----------------
    struct Inks;
    Inks inksFor(size_t note) const;
    bool holding() const;
    /** Um pedaço da grade de um tom só: os trechos alternados e o tempo escolhido mudam a cor. */
    struct Span {
        float from = 0, to = 0;
        bool odd = false, chosen = false;
        int root = 0, highlight = 1;
    };
    std::vector<Span> spans(float from, float to) const;
    float unit() const; // de quanto em quanto há uma linha fina; 0: nenhuma
    void paintCorner(juce::Graphics&, const Areas&);
    void paintMap(juce::Graphics&, const Areas&);
    void paintRuler(juce::Graphics&, const Areas&);
    void paintFlags(juce::Graphics&, const Areas&);
    void paintKeys(juce::Graphics&, const Areas&);
    void paintKey(juce::Graphics&, int key, juce::Rectangle<int> row, bool lit);
    void paintLines(juce::Graphics&, juce::Rectangle<int> area, bool keys);
    void paintGrid(juce::Graphics&, const Areas&);
    void paintNote(juce::Graphics&, const zest::Note&, const Inks&);
    void paintDetails(juce::Graphics&, const zest::Note&, const Inks&, juce::Rectangle<int> area);
    void paintOutside(juce::Graphics&);
    void paintRepeats(juce::Graphics&);
    void paintLane(juce::Graphics&, const Areas&);
    void paintStick(juce::Graphics&, const zest::Note&, const Inks&);
    void paintScroll(juce::Graphics&, const Areas&);
    void paintWave(juce::Graphics&, juce::Rectangle<int> grid);
    void paintGesture(juce::Graphics&, const Areas&);
    void paintPlayhead(juce::Graphics&, const Areas&);
    void paintGhostPanel(juce::Graphics&, const Areas&);
    juce::Rectangle<int> noteArea(const zest::Note& note) const;
    juce::Point<int> stretchHandle() const; // x < 0: não aparece
    bool sounding(int key) const;           // a tecla está acesa no teclado?
    juce::Rectangle<int> flagArea(size_t marker) const;
    juce::Rectangle<int> loopFlag() const;
    juce::String loopText() const;
    /** As bandeirinhas de um pedaço da miniatura: em que x da tela um passo fica nela. */
    float mapX(const Areas& a, float step) const;

    // ---------------- mouse ----------------
    enum class Drag { None, Move, Right, Left, Both, Stretch, Add, Paint, Drums, Erase, Mute, Slice, Box, Lasso, Zoom, Scrub, Pan, Level, Same, Straight, Usual,
                      Keys, Pitches, Rows, Lane, LaneZoom, Map, MapLeft, MapRight, Scroll, Seek, Time, Marker, Loop, Button };
    enum class Arrow { Left, Right, Up, Down };
    struct Gesture {
        Drag what = Drag::None;
        Arrow arrow = Arrow::Left;  // o botão de rolar que está apertado
        juce::Point<int> from, now;
        float step = 0, height = 0; // onde começou: o passo e a altura dentro de todas as teclas
        float value = 0;            // o nível, na faixa de controle; o tamanho de antes, ao puxar uma borda
        int key = 0;
        int note = -1;              // a nota pega
        edit::Notes before;         // todas as notas de antes
        edit::Selection moving, chosen; // as que andam e as que já estavam escolhidas
        bool started = false;       // já entrou no desfazer?
        bool copies = false, right = false;
        float by = 0;               // quanto já andou
        int keys = 0;
        float first = 0, top = 0;   // a rolagem de antes
        std::vector<float> painted; // onde o pincel já passou
        bool mute = false;          // o que o Silenciar faz nas notas por onde passa
        juce::Path path;
        juce::uint32 at = 0;        // quando começou, para o clique demorado
        bool held = false, still = true;
        juce::ModifierKeys mods;
    } drag_;
    void press(const juce::MouseEvent& e);
    void pressGrid(const juce::MouseEvent& e);
    void pressRight(const juce::MouseEvent& e);
    void pressEmpty(const juce::MouseEvent& e);
    void pressNote(const juce::MouseEvent& e, int note);
    void pressRuler(const juce::MouseEvent& e);
    void pressCorner(const juce::MouseEvent& e, const Areas& a);
    void pressKeys(const juce::MouseEvent& e);
    void pressMap(const juce::MouseEvent& e, const Areas& a);
    void pressLane(const juce::MouseEvent& e);
    void pressGhosts(juce::Point<int> p);
    void begin(Drag what);
    /** Antes da primeira mudança do gesto: guarda no desfazer. */
    void touch();
    void dragged(juce::Point<int> p, juce::ModifierKeys mods);
    void dragMove(juce::Point<int> p, juce::ModifierKeys mods);
    void dragResize(juce::Point<int> p, juce::ModifierKeys mods);
    void dragStretch(juce::Point<int> p, juce::ModifierKeys mods);
    void dragPaint(juce::Point<int> p, juce::ModifierKeys mods);
    /** O pincel com Shift, uma nota só por vez: a que já toca naquele tempo muda de altura; no vazio entra uma nova. */
    void followAt(juce::Point<int> p, bool free);
    void dragLevel(juce::Point<int> p);
    void dragBox();
    void dragMarker(juce::Point<int> p, juce::ModifierKeys mods);
    void sweep(juce::Point<int> p);
    void finish(juce::ModifierKeys mods);
    void scrub(juce::Point<int> p);
    void sliceAlong(juce::Line<float> line);
    void sliceNote(int note, float at, bool trim);
    /** A faca, em pixels: do ponto do clique até `p`, com as pontas nas linhas do encaixe. */
    juce::Line<float> sliceLine(juce::Point<int> p, bool free) const;
    /** Dá o nível às notas que começam entre dois pontos da faixa, ligando os dois com uma reta. */
    void drawLevels(juce::Point<int> a, juce::Point<int> b, bool nearest);
    void smoothLevels();
    void held();
    void scrollBy(Arrow way);
    void timerCallback() override;
    void hover(juce::Point<int> p);
    /** O laço mágico: dar uma volta com o mouse em torno das notas, sem clicar, escolhe elas. */
    void circle(juce::Point<int> p);
    int zoneAt(juce::Point<int> p) const; // o que acende debaixo do mouse; 0: nada
    juce::MouseCursor cursorAt(juce::Point<int> p) const;
    enum class Grip { None, Middle, Left, Right };
    Grip gripAt(int note, juce::Point<int> p) const; // em que parte da nota o mouse está
    void wheelLevel(juce::Point<int> p, float notches, bool fine);
    void wheelNudge(juce::Point<int> p, int by);
    /** Várias voltas seguidas da roda são uma mudança só no desfazer. */
    void wheelCheckpoint();
    juce::Rectangle<int> thumb(const Areas& a) const;
    juce::Range<float> mapView(const Areas& a) const; // o que está à vista, em pixels da miniatura

    // ---------------- título, menus e atalhos ----------------
    struct Strip final : juce::Component {
        std::function<void()> layout;
        void resized() override { if (layout) layout(); }
    };
    void makeTools();
    void updateTools();
    void fillFile(MenuBuilder& m);
    void fillEdit(MenuBuilder& m);
    void fillTools(MenuBuilder& m);
    void fillExtras(MenuBuilder& m);
    void fillStamp(MenuBuilder& m);
    void fillView(MenuBuilder& m);
    void fillSnap(MenuBuilder& m);
    void fillSelect(MenuBuilder& m);
    void fillGroup(MenuBuilder& m);
    void fillZoom(MenuBuilder& m);
    void fillMarkers(MenuBuilder& m);
    void fillLoop(MenuBuilder& m);
    void fillKeyboard(MenuBuilder& m);
    void fillLengths(MenuBuilder& m);
    void fillChannels(MenuBuilder& m);
    void fillLevels(MenuBuilder& m);
    void fillScales(MenuBuilder& m);
    void fillGhosts(MenuBuilder& m);
    void fillColours(MenuBuilder& m);
    void keyMenu(int key);
    void contextMenu();
    void colourMenu();
    void editColour(int index);
    void showLevels(juce::Component* near);
    void setLevel(int level);
    void setHighlight(int highlight, int root);
    void setSnapKind(snap::Kind kind);
    void setStamp(int stamp);
    void flipLane();
    void option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback);
    void noteBox(int note);
    juce::String laneText(float value) const;
    juce::String laneName(int level) const;
    void changeColour();
    void cutNotes();
    void deleteChosen();
    void pickNotes(tools::Pick what);
    void groupNotes(bool together);
    void discardLengths();
    void zoomBy(float times);
    void zoomSteps();
    void quickZoom(int which);
    void flipKeyboard();
    /** As 16 cores das notas num arquivo. */
    void savePalette(const juce::File& file);
    void loadPalette(const juce::File& file);
    /** Os nomes que a pessoa deu às teclas deste canal, num arquivo. */
    void saveKeyNames(const juce::File& file);
    void loadKeyNames(const juce::File& file);
    void nameKey(int key);
    void runScript(int which);
    juce::String keyLabel(int key) const;

    Project& project_;
    Strip left_, right_;
    juce::OwnedArray<ToolButton> buttons_;
    ToolButton menuTools_, menuSnap_, menuScale_, menuStamp_, loop_, ghosts_;

    Tool tool_ = Tool::Draw;
    snap::Kind snap_ = snap::Main;
    int level_ = tools::Velocity;
    int stamp_ = 0;               // um `Stamp` ou, daí para a frente, os que estão em PianoMenu.cpp
    int colour_ = 0;              // das notas novas
    bool porta_ = false, slide_ = false;
    int lastBox_ = -1, lastScript_ = -1; // as últimas janelas usadas, para abrir de novo
    bool levelsOpen_ = false;     // a lista do "Controle" está aberta
    zest::Note last_;             // a última nota mexida: as novas saem iguais a ela

    // o que está à vista
    float stepWidth_ = kStepWidth, first_ = 0;
    int row_ = kRowHeight;
    float top_ = 0;               // quantos pixels foram rolados para baixo
    float laneZoom_ = 1;
    bool needsCentre_ = true, zoomed_ = false;
    int shownChannel_ = -1, shownPattern_ = -1;
    size_t shownNotes_ = 0;
    struct View {
        float stepWidth = kStepWidth, first = 0, top = 0;
        int row = kRowHeight;
    } unzoomed_;

    edit::Selection selection_;
    std::vector<char> chosen_;
    mutable std::optional<Scale> detected_; // a escala descoberta pelas notas
    float from_ = 0, to_ = 0;     // o tempo escolhido na régua
    edit::Notes clipboard_;
    std::vector<zest::Note> outside_; // de outros patterns que tocam ao mesmo tempo na Playlist
    std::function<std::vector<float>(float, float)> guides_;

    float playhead_ = -1, start_ = 0; // tocando, onde está; parado, de onde vai tocar
    bool playing_ = false, song_ = false;
    timeline::Position position() const { return {song_, playing_, song_ && !playing_}; }
    juce::Range<float> column() const; // a da grade em que a posição está, sem o indicador preciso
    juce::Point<int> mouse_{-1, -1};
    int hovered_ = -1;
    juce::Rectangle<int> ghostPanel_;
    bool ghostList_ = false;
    juce::Image backdrop_;
    juce::String backdropFile_;
    std::shared_ptr<const zest::SampleData> wave_; // o áudio solto na grade
    int heard_ = -1;              // a tecla que o mouse está tocando
    std::vector<juce::Point<float>> trail_; // por onde o mouse passou, para o laço mágico
    juce::uint32 lastWheel_ = 0;  // várias voltas da roda são uma mudança só

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoRoll)
};

/** As 16 cores das notas: as de fábrica ou as que a pessoa escolheu. */
namespace noteColours {
juce::Colour get(int index);
void set(int index, juce::Colour colour);
/** Volta às de fábrica; `strong` são as de alto contraste. */
void reset(bool strong);
} // namespace noteColours
