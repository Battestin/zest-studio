// Mixer: 500 canais lado a lado, em oito disposições, com um painel preso de cada lado e o inspetor do canal escolhido.
//
// O código está dividido em: Mixer.cpp (medidas, rolagem e o que mexe no projeto), MixerPaint.cpp (desenho), MixerMouse.cpp
// (mouse e dicas), MixerMenu.cpp (menus, título e atalhos) e MixerInspector.cpp (entrada, efeitos, equalizador e saída).
#pragma once
#include <deque>
#include <map>
#include "Controls.hpp"
#include "Dialog.hpp"
#include "MenuBuilder.hpp"
#include "MixerArt.hpp"
#include "MixerTools.hpp"
#include "NameBox.hpp"

class MixerInspector;

class Mixer final : public juce::Component, public juce::TooltipClient, private juce::Timer {
public:
    using Chosen = mixer::Chosen;
    using Dock = MixerInsert::Dock;

    explicit Mixer(Project& project);
    ~Mixer() override;

    std::function<void()> onCheckpoint;      // antes de alterar o projeto
    std::function<void()> onChanged;         // o som ou a aparência dos canais mudou
    std::function<void()> onChannelsChanged; // canais entraram, saíram ou trocaram de lugar, ou o rack mudou
    std::function<void()> onSelect;          // outro canal foi escolhido
    std::function<void()> onTitle;           // o que o título da janela mostra mudou
    std::function<void(const juce::String&)> onMessage;
    /** O que a janela principal empresta. */
    struct Host {
        DialogHost* dialogs = nullptr;
        NameBox* names = nullptr;
        std::function<bool()> detached;
        std::function<void(bool)> detach;
        std::function<void(const juce::String& title, const juce::String& types, std::function<void(const juce::File&)>)> open;
        std::function<void(const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)>)> save;
        // um controle (MidiLink::Strip ou EffectParam): foi pego, andou, e o menu do botão direito dele
        std::function<void(const MidiLink&)> grabbed;
        std::function<void(const MidiLink&, float position)> moved;
        std::function<void(MenuBuilder&, const MidiLink&)> fillControl;
        // a placa de som e as gravações
        std::function<void(int insert, bool on)> arm;
        std::function<void(int insert)> nameTake; // arma e pergunta o nome da gravação
        std::function<void(MenuBuilder&, int insert)> fillInputs, fillPickup, fillOutputs;
        std::function<void(MenuBuilder&)> fillTakes;
        std::function<void(int insert, bool input)> autoMap;
        std::function<juce::String(int insert)> inputName, outputName; // vazio: nenhuma
        std::function<double(int insert)> latency; // o atraso que o motor põe sozinho, em segundos
        std::function<double()> sampleRate;
        std::function<void(const Chosen&)> render; // um arquivo por canal
        // efeitos
        std::function<void(MenuBuilder&, std::function<void(PluginSlot)>)> fillEffects;
        std::function<void(std::function<void(PluginSlot)>)> pickEffect; // a janela cheia
        std::function<void(int slot, bool open)> showEffect;
        std::function<bool(int slot)> effectOpen;
        std::function<void(MenuBuilder&, int slot)> fillPresets, fillSpare; // os modelos e a versão reserva de um efeito
        std::function<void(int slot)> savePreset, browsePresets;
        std::function<void()> namesShown; // mostrar ou não o nome do modelo mudou
        std::function<void(int insert)> showEq;
        std::function<void(int insert, bool record)> openEditor;
        std::function<void()> capture;     // pega o que está nas janelas dos plugins, antes de copiar ou salvar
        std::function<void()> beforeOrder; // os canais vão mudar de número
    } host;

    // ---------------- título ----------------
    juce::Component& titleTools() { return tools_; }
    /** O inspetor à esquerda leva o título para lá e as ferramentas para a direita. */
    bool toolsOnRight() const { return o_.inspector && o_.left; }
    /** Onde o título começa, a partir da esquerda do conteúdo. */
    int titleX() const;
    juce::String title() const;
    void fillOptions(MenuBuilder& m);
    /** O fio em volta do conteúdo, que muda de cor de painel para painel. */
    void paintRim(juce::Graphics& g, juce::Rectangle<int> around) const;

    // ---------------- o que as outras partes do app usam ----------------
    /** Chame quando o projeto mudar por fora (desfazer, abrir, canais novos). */
    void refresh();
    /** O projeto agora é outro. */
    void startOver();
    int selected() const { return project_.currentInsert; }
    /** Os escolhidos, em ordem; o principal está sempre entre eles. */
    const Chosen& chosen() const { return chosen_; }
    void select(int insert, bool show = true);
    void choose(const Chosen& which);
    /** Os níveis de agora, um por canal. */
    void setLevels(const std::array<zest::Engine::Peaks, zest::kStrips>& levels);
    float levelOf(int insert) const { return shown_[static_cast<size_t>(insert)].level(); }
    /** Um valor mudou sem ser por aqui (automação, controlador): só redesenha. */
    void valuesMoved();
    /** Põe um efeito no primeiro lugar vazio do canal escolhido e abre a janela dele. */
    /** O canal deste ponto, ou -1. */
    int insertUnder(juce::Point<int> p) const { return spotAt(p).insert; }
    void openStateFile(const juce::File& file, int at) { loadState(file, at); }
    bool addEffect(PluginSlot effect, bool open = true);
    void solo(bool feeding) { solo(chosen_, feeding); }
    /** Um canal com reverb que recebe uma cópia do escolhido, ou o que já existe. */
    bool createReturn(int insert);
    bool createSubmix(const juce::String& name, juce::uint32 colour);
    Project& project() { return project_; }
    MixerInspector& inspector() { return *inspector_; }
    /** O meio daquela parte de um canal à mostra (usado nos testes). */
    juce::Point<int> pointFor(int insert, mixer::Part part) const;
    juce::Rectangle<int> areaOf(int insert, mixer::Part part) const;
    /** `tinted`: com a cor do canal, como no botão direito. */
    void fillStrip(MenuBuilder& m, int insert, bool tinted = true);
    void fillRouting(MenuBuilder& m, int insert);
    void fillClock(MenuBuilder& m, int insert);
    void fillLayouts(MenuBuilder& m);
    void fillAdd(MenuBuilder& m);
    void setLayout(mixer::Layout layout) { setOption("mixer.disposicao", static_cast<int>(layout)); }
    mixer::Layout layout() const { return o_.layout; }

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    static MidiLink linkOf(int insert, int control);
    static MidiLink linkOf(const PluginSlot& slot, int control);
    /** Faz a mudança como um passo só do desfazer. `order`: os canais mudam de lugar ou de número. */
    void edit(const std::function<void()>& how, bool order = false);

private:
    friend class MixerInspector;

    // ---------------- opções ----------------
    struct Options {
        mixer::Layout layout = mixer::Layout::Wide;
        bool extra = true, waves = false, namesOnTop = false, cables = true, compactList = true, smallText = false;
        bool inspector = true, left = false, alternative = false, lines = true, inputLevels = true;
        bool leftOpen = true, rightOpen = true, equaliser = false, eqFaders = true, touch = false;
        int colour = 1;       // quanto da cor do canal passa para o corpo dele
        float aspect = 0.46f; // quanto da altura fica com os medidores
    } o_;
    void readOptions();
    void setOption(const char* pref, const juce::var& value);

    // ---------------- medidas ----------------
    static constexpr int kInspector = 220, kSplitter = 8, kDivider = 6;
    struct Column {
        int insert = 0, x = 0;
        bool divider = false; // a divisória ocupa os seis pixels antes dele
    };
    struct Areas {
        juce::Rectangle<int> left, leftSplit, middle, rightSplit, right, inspector, plus;
    } areas_;
    std::array<std::vector<Column>, 3> columns_; // os que aparecem, por painel (Dock)
    std::array<int, 3> first_{};                 // o primeiro à mostra em cada painel
    mixer::Plan plan_, current_;                 // de um canal comum e do atual
    ThinScroll scroll_{false};
    void measure();
    /** Os canais de um painel, com o Master e o Atual quando eles moram ali. */
    Chosen listOf(Dock dock) const;
    int widthOf(int insert) const { return insert == zest::kCurrent ? current_.width : plan_.width; }
    const mixer::Plan& planFor(int insert) const { return insert == zest::kCurrent ? current_ : plan_; }
    int widthOfList(const Chosen& list, size_t from) const;
    void place(Dock dock, juce::Rectangle<int> area);
    void rollBy(int by, Dock dock = Dock::Middle);
    /** Rola até o canal aparecer. */
    void reveal(int insert);
    const Column* columnOf(int insert) const;
    juce::Rectangle<int> areaOfDock(Dock dock) const { return dock == Dock::Left ? areas_.left : dock == Dock::Right ? areas_.right : areas_.middle; }
    juce::Rectangle<int> stripArea(const Column& column) const { return {column.x, 0, widthOf(column.insert), getHeight()}; }

    struct Spot {
        int insert = -1;
        mixer::Part part = mixer::Part::None;
        enum Place { Nowhere, Strip, LeftSplit, RightSplit, Plus, Space } place = Nowhere;
        bool operator==(const Spot& o) const { return insert == o.insert && part == o.part && place == o.place; }
        bool operator!=(const Spot& o) const { return !(*this == o); }
    };
    Spot spotAt(juce::Point<int> p) const;

    // ---------------- mexer no projeto ----------------
    MixerInsert& insertAt(int i) { return project_.insert(i); }
    const MixerInsert& insertAt(int i) const { return project_.inserts[static_cast<size_t>(i)]; }
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void armChosen(bool on);
    void changed(bool order = false);
    void onChosen(const std::function<void(MixerInsert&)>& how);
    void say(const juce::String& text) { if (onMessage) onMessage(text); }
    /** Muda um controle; os outros canais escolhidos andam o mesmo tanto. */
    void setControl(const MidiLink& link, float position);
    static float defaultOf(const MidiLink& link);
    juce::String controlText(const MidiLink& link) const;
    void solo(const Chosen& which, bool feeding);
    void toggleMute(int insert);
    void toggleLock(int insert);
    void toggleSend(int insert, bool only, bool key);
    void toggleEffects();
    void openEffects();
    void insertTracks(int at, int count, Dock dock);
    void addAfter(int count);
    void askCount(const juce::String& title, std::function<void(int)> done);
    void removeTracks();
    void trimTracks();
    void resetTracks();
    void moveTracks(int by);
    void nameTracks(juce::Point<int> near);
    void colourTracks(bool any);
    void drawTracks();
    void createGroup(bool sub, int bus);
    void linkTracks(int insert, bool into, mixer::Link how, bool only);
    void soloEffect(int place);
    void option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback);
    void fillView(MenuBuilder& m);
    void fillTrackRouting(MenuBuilder& m, int insert);
    void saveState();
    void openState(int at);
    void loadState(const juce::File& file, int at);
    void routeChannels(bool spread);
    void pickChannels(int insert);
    void dockTracks(Dock dock);
    void askDelay(int insert, bool input, int unit);

    // ---------------- desenho ----------------
    struct Shown { // o que o medidor mostra: desce devagar, e o pico fica um pouco
        float left = 0, right = 0, peak = 0;
        int held = 0;
        std::array<int, 3> rows{}; // em pixels, para só redesenhar o que mudou
        float level() const { return juce::jmax(left, right); }
    };
    std::array<Shown, zest::kStrips> shown_{};
    std::map<int, std::deque<float>> history_; // as ondas, só dos canais à mostra
    mixer::Tone toneOf(int insert) const;
    void paintStrip(juce::Graphics&, const Column&);
    void paintHead(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintName(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintMeter(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintScale(juce::Graphics&, juce::Rectangle<int> meter);
    void paintControls(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintFader(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintList(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintFoot(juce::Graphics&, const Column&, const mixer::Tone&);
    void paintCables(juce::Graphics&);
    void paintSplitter(juce::Graphics&, juce::Rectangle<int> area);
    void paintDivider(juce::Graphics&, int x);
    bool hot(int insert, mixer::Part part) const { return hovered_.insert == insert && hovered_.part == part; }
    void repaintStrip(int insert);

    // ---------------- mouse ----------------
    enum class Drag { None, Dial, Fader, Glide, Select, Splitter };
    struct Gesture {
        Drag what = Drag::None;
        MidiLink link;
        juce::Point<int> from;
        float value = 0, target = 0, aspect = 0; // o valor de antes e o que ele persegue
        std::map<int, float> others;             // o dos outros escolhidos
        float each = 0;                          // quanto o valor anda por pixel, para cima
        bool started = false, moved = false;
        Spot spot;
    } drag_;
    std::map<int, Gesture> fingers_; // com vários toques ligados, um gesto para cada dedo
    class Finger;
    Spot hovered_;
    void press(const juce::MouseEvent& e, const Spot& spot);
    void pressRight(const juce::MouseEvent& e, const Spot& spot);
    void grab(const MidiLink& link, Drag what, juce::Point<int> from);
    /** Antes da primeira mudança do gesto: guarda no desfazer. */
    void touch();
    void pull(juce::Point<int> p, juce::ModifierKeys mods);
    void release();
    /** Uma volta da roda em cima de um controle; várias seguidas são uma mudança só. */
    void nudge(const MidiLink& link, bool up, juce::ModifierKeys mods);
    /** O mesmo no atraso de um canal, em passos de 10 ms, 1 ms ou uma amostra. */
    void nudgeDelay(int insert, bool input, bool up, juce::ModifierKeys mods);
    juce::uint32 wheeled_ = 0;
    int wheelKey_ = 0;
    /** É a primeira volta desta sequência naquele controle? */
    bool freshWheel(int key);
    MidiLink controlAt(const Spot& spot) const; // `target` = kTargets: não é um controle de valor
    juce::String hintFor(const Spot& spot, juce::Point<int> p) const;
    void showMenu(const std::function<void(MenuBuilder&)>& fill, juce::Point<int> at);
    void timerCallback() override;

    // ---------------- título ----------------
    struct Tools;
    juce::Component tools_;
    std::unique_ptr<Tools> buttons_;
    void buildTools();
    void syncTools();

    Project& project_;
    Chosen chosen_{0};
    int anchor_ = 0;
    std::unique_ptr<MixerInspector> inspector_;
    juce::Component::SafePointer<Mixer> self_{this};
};
