// Janela principal: barra de transporte e as janelas internas.
//
// O estado do projeto fica aqui (thread da interface). O motor é só quem toca: quando a placa
// de som muda de taxa de amostragem, um motor novo é criado e o estado é reenviado.
#pragma once
#include "I18n.hpp"
#include "Inputs.hpp"
#include "Ask.hpp"
#include "CommandSearch.hpp"
#include "AudioLog.hpp"
#include "AutomationEditor.hpp"
#include "Catalog.hpp"
#include "Dialog.hpp"
#include "EffectWindow.hpp"
#include "Picker.hpp"
#include "TouchKeys.hpp"
#include "SampleEditor.hpp"
#include "Live.hpp"
#include "Performance.hpp"
#include "Macros.hpp"
#include "SyncSender.hpp"
#include "LinkSync.hpp"
#include "Latency.hpp"
#include "Analyzer.hpp"
#include "InterfaceScale.hpp"
#include "Vst.hpp"
#include "Capture.hpp"
#include <juce_audio_utils/juce_audio_utils.h>
#include <deque>
#include <map>
#include <set>
#include "Autosave.hpp"
#include "Browser.hpp"
#include "ChannelRack.hpp"
#include "ChannelWindow.hpp"
#include "Editing.hpp"
#include "FloatingPanel.hpp"
#include "Keys.hpp"
#include "Look.hpp"
#include "MidiWindow.hpp"
#include "Mixer.hpp"
#include "MixerInspector.hpp"
#include "MixerSync.hpp"
#include "PianoRoll.hpp"
#include "Playlist.hpp"
#include "TapTempo.hpp"
#include "MenuBuilder.hpp"
#include "NameBox.hpp"
#include "Prefs.hpp"
#include "EffectPresets.hpp"
#include "Presets.hpp"
#include "Snap.hpp"
#include "TopBar.hpp"
#include "Typing.hpp"

class RenderBox;
class SettingsSheet;
class Tapper;

class MainComponent final : public juce::AudioAppComponent,
                            public juce::FileDragAndDropTarget,
                            private juce::MenuBarModel,
                            private juce::Timer,
                            private juce::MidiInputCallback {
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo&) override;
    void releaseResources() override {}

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool isKeyDown) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

    /** A borda da janela, por onde ela é redimensionada. */
    static constexpr int kFrame = 6;

    void openPianoRoll(int channel);
    void showHelp();
    void setBrowserVisible(bool visible);
    /** Recupera o último projeto desta pasta e passa a guardar as mudanças nela. */
    void enableAutosave(const juce::File& folder);
    /** Grava agora o que estiver pendente. */
    void flushAutosave();
    /** Chama `close` quando for seguro fechar; antes, pergunta se há mudanças não salvas. */
    void requestClose(std::function<void()> close);
    void openChannel(int index);
    // arquivos soltos na janela: áudio vira um canal Sampler, .zestproj abre o projeto
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    // usados pelo --selftest
    bool isPlaying() const { return playing_; }
    bool pianoRollVisible() const { return pianoPanel_.isVisible(); }
    size_t noteCount() const { return project_.pattern().notes.size(); }
    bool playlistVisible() const { return playlistPanel_.isVisible(); }
    bool songMode() const { return mode_ == Mode::Song; }
    int patternCount() const { return static_cast<int>(project_.patterns.size()); }
    int currentPattern() const { return project_.currentPattern; }
    juce::String patternName() const { return project_.pattern().name; }
    void cloneTestPattern() { addPattern(true); }
    Mixer& mixer() { return mixer_; }
    void openMixer() { mixerPanel_.open(); }
    void openAutomation() { automationPanel_.open(); }
    AutomationEditor& automationEditor() { return automation_; }
    void openSampleEditor() {
        sampleEditor_.refresh();
        samplePanel_.open();
    }
    SampleEditor& sampleEditor() { return sampleEditor_; }
    void openPerformance() { performancePanel_.open(); }
    Performance& performance() { return performance_; }
    live::Player& livePlayer() { return player_; }
    void openAnalyzer() {
        refreshAnalyzer();
        analyzerPanel_.open();
    }
    Analyzer& analyzer() { return analyzer_; }
    void clickRackButtonForTest() { releaseTyping(); }
    void deleteChannelForTest(int index) { deleteChannel(index); }
    /** A janela já tem o tamanho certo: põe as de dentro onde estavam da última vez. */
    void windowReady() {
        if (!loadLayout("janelas.ultima")) arrangeWindows(0);
    }
    /** Os programas de fora marcados com "Abrir junto". */
    void openStartupTools();
    const Project& project() const { return project_; }
    /** Para o modo de foto montar um exemplo. */
    Project& editableProject() { return project_; }
    juce::MenuBarComponent& menuBar() { return menuBar_; }
    juce::Slider& tempoSlider() { return tempoSlider_; }
    Playlist& playlist() { return playlist_; }
    juce::Button& tapButton() { return tapButton_; }
    void tapTempo(double seconds);
    void openTempoTapper();
    NameBox& nameBox() { return nameBox_; }
    DialogHost& dialogs() { return dialogs_; }
    Picker& picker() { return picker_; }
    /** Os instrumentos e os efeitos em cartões. Com `put`, o efeito escolhido vai para ela em vez do canal atual do mixer. */
    void openPluginPicker(std::function<void(PluginSlot)> put = {});
    void openProjectPicker();
    RenderBox& openRenderBox(const juce::File& file);
    void setLoopRecordForTest(bool on) { setLoopRecord(on); }
    void setTempoChange(float step, float bpm);
    void askTempoChange(float step);
    void setMeter(int numerator, int denominator);
    /** Abre um projeto no lugar do atual, sem perguntar nada. */
    void openFile(const juce::File& file);
    bool countingIn() {
        const juce::ScopedLock lock(engineLock_);
        return engine_ && engine_->countingIn();
    }
    /** Escolhe um item pelo texto, como se fosse clicado no menu. */
    bool chooseMenuItemForTest(int menu, const juce::String& text) {
        auto popup = getMenuForIndex(menu, {});
        return chooseIn(popup, menu, text);
    }
    bool chooseIn(const juce::PopupMenu& popup, int menu, const juce::String& text) {
        // o item de cima tem preferência sobre o de um submenu com o mesmo nome
        for (juce::PopupMenu::MenuItemIterator it(popup); it.next();)
            if (it.getItem().text == text && it.getItem().itemID != 0 && it.getItem().subMenu == nullptr) {
                menuItemSelected(it.getItem().itemID, menu);
                return true;
            }
        for (juce::PopupMenu::MenuItemIterator it(popup); it.next();)
            if (it.getItem().subMenu != nullptr && chooseIn(*it.getItem().subMenu, menu, text)) return true;
        return false;
    }
    juce::StringArray menuNamesForTest() { return getMenuBarNames(); }
    /** Todos os textos de todos os menus e submenus (teste do idioma). */
    juce::StringArray allMenuTextsForTest() {
        juce::StringArray out;
        for (int m = 0; m < getMenuBarNames().size(); ++m) collectTexts(getMenuForIndex(m, {}), out);
        MenuBuilder windows; // e os das janelas
        rack_.fillOptions(windows);
        rack_.fillChannelMenu(windows, 0);
        pianoRoll_.fillOptions(windows);
        playlist_.fillOptions(windows);
        mixer_.fillOptions(windows);
        mixer_.inspector().fillSlot(windows, 0);
        fillPickup(windows, 1);
        fillInputs(windows, 1);
        collectTexts(windows.menu, out);
        return out;
    }
    static void collectTexts(const juce::PopupMenu& popup, juce::StringArray& out) {
        for (juce::PopupMenu::MenuItemIterator it(popup); it.next();) {
            if (it.getItem().text.isNotEmpty()) out.add(it.getItem().text);
            if (it.getItem().subMenu != nullptr) collectTexts(*it.getItem().subMenu, out);
        }
    }
    Dialog* helpWindow() { return help_.getComponent(); }
    Browser& browser() { return browser_; }
    bool browserVisible() const { return browser_.isVisible(); }
    FloatingPanel& rackPanel() { return rackPanel_; }
    bool rackVisible() const { return rackPanel_.isVisible(); }
    bool mixerVisible() const { return mixerPanel_.isVisible(); }
    juce::Rectangle<int> workspaceBounds() const { return workspace_.getLocalBounds(); }
    juce::String hintText() const { return hintPanel_.hint(); }
    bool recording() const { return record_; }
    bool takingAudio() const { return audioTake_; }
    void openSearch();
    CommandSearch& commandSearch() { return search_; }
    /** Como se a nota tivesse chegado de um teclado MIDI (usado nos testes). */
    void sendMidiForTest(const juce::MidiMessage& m) { handleIncomingMidiMessage(nullptr, m); }
    void followForTest(bool clock, bool timecode) {
        followClock_ = clock;
        followTimecode_ = timecode;
    }
    void toggleLinkForTest() { toggleLink(); }
    int linkPeersForTest() const { return link_.peers(); }
    void addMidiChannelForTest() { addSource({catalog::Source::MidiOut, zest::Instrument::External, -1}); }
    void undoForTest() { undoOrRedo(false); }
    void addInstrumentTrackForTest(int track) { addInstrumentTrack(track, makeChannel(zest::Instrument::Synth)); }
    int measuredLatencyForTest() const { return measuredLatency_; }
    void latencyMeasuredForTest(int samples) { latencyMeasured(samples); }
    float tempoForTest() const { return project_.tempo; }
    bool playingForTest() const { return playing_; }
    float lastNoteLength() const {
        const auto& notes = project_.patterns[static_cast<size_t>(project_.currentPattern)].notes;
        return notes.empty() ? 0.0f : notes.back().length;
    }
    void learnControllerForTest(const MidiLink& link) { learnLink(link); }
    /** A janela aberta de um efeito do mixer. */
    EffectView* effectView(int slot) {
        const auto found = effects_.find(slot);
        return found == effects_.end() ? nullptr : &found->second->view;
    }
    juce::PopupMenu knobMenuForTest(juce::Slider& s) { return knobMenu(s); }
    /** Nos testes: a "entrada" é um tom gerado aqui, sem abrir o microfone de ninguém. */
    void useTestInput() { testInput_ = true; }
    /** Ouvir a entrada junto com a música. Use fones: com caixas pode dar microfonia. */
    void setMonitoring(bool on);
    bool monitoring() const;
    /** Entradas de áudio que o sistema oferece agora. */
    juce::StringArray audioInputs();
    /** A entrada ligada (vazio se nenhuma). */
    juce::String liveInput() const;
    /** Liga uma entrada num canal do mixer (-1: o que fizer mais sentido) e arma o canal. Nome vazio desliga (-1: todas). */
    juce::Result chooseInput(const juce::String& device, int insert, std::array<int, 2> channels = {0, 1});
    void armInsert(int insert, bool on);
    /** Abre o mixer num canal livre, com a lista de entradas. */
    void addMicrophone();
    InputControl inputControl();
    /** O maior pico da entrada desde a última leitura. */
    float inputPeakForTest() { return juce::jmax(inputs_.takePeak(0), inputs_.takePeak(1)); }
    /** Se false (testes), a placa e o microfone escolhidos não são lidos nem gravados. */
    static inline bool rememberDevices = false;
    void setPunch(bool on) { punch_ = on; }
    const juce::CriticalSection& audioCallbackLockForTest() { return deviceManager.getAudioCallbackLock(); }
    /** Abre e fecha o microfone sem guardar nada. Vazio se deu certo, senão o motivo. */
    juce::String tryInput() {
        const auto result = openInput();
        if (result.failed()) return result.getErrorMessage();
        closeInput();
        return {};
    }
    bool typingOn() const { return typing_; }
    void typeForTest(bool on) { if (typing_ != on) toggleTyping(); }
    bool metronomeOn() const { return metronome_; }
    bool hasUnsavedChanges() const { return edits_ != savedEdits_; }
    bool askingToClose() const { return saveBox_ != nullptr; }
    void answerClose(int button) { if (saveBox_ != nullptr) saveBox_->answer(button); }
    void clickPlayForTest() { playButton_.onClick(); }
    void setMasterForTest(float volume, int pitch, float swing) {
        masterVolume_.setValue(volume, juce::sendNotificationSync);
        masterPitch_.setValue(pitch, juce::sendNotificationSync);
        masterSwing_.setValue(swing, juce::sendNotificationSync);
    }
    void newProjectForTest() { startNewProject(); }
    void toggleRecordForTest() { toggleRecord(); }
    void setSongMode(bool song) { setMode(song ? Mode::Song : Mode::Pattern); }
    void seekForTest(float step) { seek(step); }
    void setTempoForTest(double bpm) { tempoSlider_.setValue(bpm, juce::sendNotificationSync); }
    void disableAutosaveForTest() {
        if (autosave_) autosave_->wait();
        autosave_.reset();
    }
    ChannelRack& rackView() { return rack_; }
    void markRecordingForTest(float from, float to) {
        project_.markers.clear();
        if (from >= 0) project_.markers = {{from, {}, Marker::StartRecording}, {to, {}, Marker::StopRecording}};
    }
    void refreshMicrophoneForTest() { showInputLevels(); }
    void addTestStepsFor(int channel) {
        checkpoint();
        for (int s = 0; s < 16; s += 2) project_.pattern().notes.push_back({static_cast<float>(s), 1, channel, 60, 0.9f});
        notesChanged();
    }
    ChannelWindow& channelWindow() { return channelWindow_; }
    FloatingPanel& channelPanel() { return channelPanel_; }
    const MixerSync& mixerSync() const { return mixerSync_; }
    bool hasAudioDevice() const { return deviceManager.getCurrentAudioDevice() != nullptr; }
    float playPosition() {
        const juce::ScopedLock lock(engineLock_);
        return engine_ ? engine_->position() : 0.0f;
    }
    void choosePatternInBox(int index) { patternBox_.setSelectedId(index + 1, juce::sendNotificationSync); }
    void addTestNote() {
        checkpoint();
        project_.pattern().notes.push_back({1, 1, 0, 60, 0.5f});
        notesChanged();
    }

private:
    void timerCallback() override;
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int index, const juce::String&) override;
    void menuItemSelected(int id, int menu) override;
    bool closeFrontPanel();
    void updateHint();
    void refreshBrowser() { browser_.refresh(); }
    /** Clicar fora de um campo devolve o teclado aos atalhos. */
    void releaseTyping() {
        if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr && isShowing()) grabKeyboardFocus();
    }
    void sendState();
    // ---- canais (Channels.cpp) ----
    static constexpr const char* kAudioFiles = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
    void connectRack();
    void playFrom(Mode mode);
    void fitRack(int wider, bool now);
    bool placeChannel(ChannelData made, int at, bool replace);
    void addSource(const catalog::Source& source, int at = -1, bool replace = false);
    void makeSource(const catalog::Source& source, std::function<bool(ChannelData)> put);
    void addChannel(zest::Instrument type);
    static void nameMidiOut(ChannelData& channel, int midiChannel);
    void trackFor(int channel, int track);
    void linkToNewTrack(int channel);
    juce::Result readInto(ChannelData& channel, const juce::File& file);
    void loadIntoChannel(int index, const juce::File& file);
    /** Com `near`, o campo abre na barra daquela janela; senão, no canal dentro do rack. */
    void renameChannel(int channel, juce::Component* near = nullptr);
    void deleteChannel(int index);
    void closeInstrumentWindows();
    std::vector<Sounding> soundsOf(int channel, int key);
    std::vector<int> playersFor(const juce::String& source) const;
    // a janela do canal: uma por vez, e cada canal lembra onde a sua ficou
    void connectChannelWindow();
    void connectPianoRoll();
    void titlePianoRoll();
    bool channelOpen(int index) const { return channelPanel_.isVisible() && channelWindow_.shownId() == project_.channels[static_cast<size_t>(index)].id; }
    void titleChannel();
    void refreshChannelWindow();
    void fillWindowMenu(MenuBuilder& m);
    void fillAudioMenu(MenuBuilder& m);
    void fillNoteEffects(MenuBuilder& m);
    void fillPresets(MenuBuilder& m);
    void stepPreset(int by);
    void usePreset(int index, const presets::Preset& preset);
    void useState(int index, ChannelData state);
    void savePreset();
    void openAs(int index, zest::SampleMode mode);
    void copyAudio(int index);
    void pasteAudio(int index);
    void toFreeInsert(int index);
    bool channelKey(const juce::KeyPress& key);
    void refreshSounds();
    static juce::File presetFolder() { return settingsFile("presets"); }
    std::map<int, juce::Point<int>> channelSpots_; // pelo `id`
    std::map<int, juce::var> reserve_;              // a versão reserva de cada canal
    std::map<int, juce::uint32> turns_;            // quantas notas cada camada já tocou ao vivo
    juce::Random dice_;
    std::shared_ptr<const zest::SampleData> copiedSound_;
    juce::String copiedName_;
    float soundTempo_ = 0;
    juce::uint32 soundsAt_ = 0; // quando refazer os áudios que seguem o andamento; 0: em dia
    int channelsBefore_ = 0; // quantos havia antes da última mudança na lista
    void importSample(const juce::File& file);
    void loadImpulse(int slotId, const juce::File& file);
    void chooseMultisample();
    void chooseSample();
    /** Põe um arquivo de áudio na Playlist; `track` < 0 escolhe uma pista livre. */
    bool importAudio(const juce::File& file, float step, int track);
    void chooseAudio();
    /** `asked`: veio do menu, e o projeto aberto já foi salvo ou dispensado. Senão, foi solto ou aberto pelo Browser. */
    void openMidi(const juce::File& file, bool asked = false);
    void fillNewFrom(MenuBuilder& m);
    void takeMidi(const midi::Song& song, const midi::Pick& pick, const juce::String& name);
    void chooseMidi();
    void tempoChanged();
    void channelListChanged();
    void notesChanged();
    void checkpoint() {
        history_.checkpoint(project_);
        touched();
    }
    /** O projeto mudou: o salvamento automático roda quando a mão parar. */
    void touched() {
        ++edits_;
        lastEdit_ = juce::Time::getMillisecondCounter();
    }
    void markSaved();
    void pause();
    void toggleRecord();
    void pressRecord();
    void toggleTyping();
    void toggleMetronome();
    float recordedStart(float position) const;
    void releaseTypedKeys();
    void recordMove(const MidiLink& link, float value);
    MidiLink moving_; // o controle que está sendo gravado e até onde
    float movedAt_ = 0;
    juce::Component::SafePointer<juce::Slider> grabbed_; // o controle que está na mão agora
    static constexpr int kTypingInput = 0, kWindowInput = -1; // o teclado do computador e o da janela do canal, além dos canais MIDI 1 a 16
    // teclado MIDI: a nota dura enquanto a tecla está apertada
    void midiReceived(const juce::MidiMessage& message, const juce::String& source);
    /** `only`: toca esse canal do rack, no tom dele, em vez do escolhido. */
    void liveNoteOn(int midi, int pressed, float velocity, const juce::String& source, int only = -1);
    void liveNoteOff(int midi, int key, float release = -1);
    static constexpr int kFirstReservedNote = 48; // nos canais MIDI com função própria, a tecla do primeiro da lista
    bool playedReserved(int midi, int key, float velocity, bool down);
    /** Um botão do controlador e se ele já alcançou o valor da tela. */
    struct Hold {
        float last = -1;
        bool caught = false;
        juce::uint32 at = 0;
    };
    std::map<int, Hold> holds_;
    bool caught(int controller, float value);
    bool accepting_ = false; // a pessoa acabou de confirmar a ligação
    void useMidiInput(const juce::MidiDeviceInfo& device, bool on);
    void setMpe(bool on);
    struct HeldNote {
        int key = 0;
        std::vector<int> channels;                  // quem recebeu a nota
        std::vector<Sounding> sounding;             // tudo o que ela fez soar
        int pattern = -1;          // -1: não está sendo gravada
        float pressed = 0, start = 0, velocity = 0.8f;
        double since = 0; // a hora em que foi apertada, em segundos
    };
    std::map<std::pair<int, int>, HeldNote> held_;
    std::function<bool(int key, bool down)> keyTaker_; // uma janela que ouve o teclado antes dos canais
    bool mpe_ = false;
    // sincronismo com outros aparelhos
    SyncSender syncSender_;
    std::atomic<bool> followClock_{false}, followTimecode_{false};
    midisync::ClockIn clockIn_;       // só a thread do MIDI mexe
    midisync::TimecodeIn timecodeIn_; // idem
    juce::uint32 lastTimecode_ = 0; // 0: não está seguindo um timecode rodando
    void followTempo(double bpm);
    void followTimecode(double seconds);
    void toggleSend(bool clock, bool timecode);
    LinkSync link_;
    double linkTempo_ = 0;
    bool linkPlaying_ = false, appWasPlaying_ = false;
    void toggleLink();
    LatencyMeter latencyMeter_;
    int measuredLatency_ = -1; // em amostras; -1: usar o que a placa informa
    juce::String measuredOn_;  // com qual placa foi medido
    void measureLatency();
    void latencyMeasured(int samples);
    static juce::File latencyFile();
    bool addInstrumentTrack(int track, ChannelData made);
    void pollLink();
    void startNewProject(const juce::String& which = {});
    void projectReplaced();
    void updateTransportButtons();
    void refreshMasterControls();
    void undoOrRedo(bool redo, int times = 1);
    void selectChannel(int channel);
    void selectPattern(int index);
    void addPattern(bool clone);
    void stepPattern(int delta);
    void setMode(Mode mode);
    // ---- a Playlist (Song.cpp) ----
    void connectPlaylist();
    void titlePlaylist();
    // ---- o mixer (MixerWindow.cpp) ----
    void connectMixer();
    void titleMixer();
    void mixerChanged();
    /** Os canais do mixer mudaram de lugar ou de número. */
    void insertsMoved();
    void pickEffect(std::function<void(PluginSlot)> put);
    void renderInserts(const std::vector<int>& which);
    void openEditorFor(int insert, bool record);
    void showEffect(int slot, bool open);
    bool effectOpen(int slot) const;
    void closeEffectWindows();
    /** As janelas dos efeitos acompanham o projeto; a de um efeito apagado fecha. */
    void refreshEffects();
    void titleEffect(int slot);
    void autoMap(int insert, bool input);
    void nameTake(int insert);
    struct EffectWindow {
        EffectWindow(Project& project, int slot) : view(project, slot), panel("Efeito", view, 120, 80) {}
        EffectView view;
        FloatingPanel panel;
    };
    std::map<int, std::unique_ptr<EffectWindow>> effects_; // pelo id do efeito
    std::map<int, juce::Point<int>> effectSpots_;          // onde cada janela ficou
    std::map<int, PluginSlot> spareEffects_;               // a versão reserva de cada efeito
    // ---- modelos dos efeitos (EffectTools.cpp) ----
    PluginSlot* effectAt(int id, int* insert = nullptr);
    void fillEffectPresets(MenuBuilder& m, int id);
    void fillEffectSpare(MenuBuilder& m, int id);
    void useEffectPreset(int id, const fxpresets::Preset& preset);
    void stepEffectPreset(int id, int by);
    void saveEffectPreset(int id);
    std::optional<MidiLink> turning_;                      // o controle do mixer que está na mão
    void hearClip(int clip, float step);
    float heardFrom_ = 0; // onde a música estava antes de ouvir um clipe sozinho
    void dropOnPlaylist(const juce::StringArray& files, float step, int track, bool onHeader, int as = -1);
    void askSampleTempo(int channel);
    // ---- patterns (PatternTools.cpp) ----
    void showPatternMenu(juce::Component& target);
    void fillPatternMenu(MenuBuilder& m);
    void fillPatternActions(MenuBuilder& m, bool inPicker = false);
    void patternsChanged();
    void findEmptyPattern(bool first, bool naming);
    void renamePattern();
    void setPatternColour(juce::Colour colour);
    void insertPattern();
    void deletePattern();
    void movePattern(int delta);
    void askPatternMeter();
    void transposePattern(int semitones);
    void splitPattern();
    void patternToAudio(const juce::File& file, bool replace);
    // ---- menus (Menus.cpp) ----
    void fillFileMenu(MenuBuilder& m);
    void fillEditMenu(MenuBuilder& m);
    void fillAddMenu(MenuBuilder& m);
    void fillViewMenu(MenuBuilder& m);
    void fillOptionsMenu(MenuBuilder& m);
    void fillToolsMenu(MenuBuilder& m);
    void fillHelpMenu(MenuBuilder& m);
    void addEffect(zest::EffectType type);
    FloatingPanel* frontPanel() const;
    std::optional<keys::Place> frontPlace() const;
    void nameShortcuts();
    void nextWindow();
    void jumpBars(int direction);
    bool sendToFront(const juce::KeyPress& key);
    bool onlyMine_ = false; // a tecla veio de uma janela solta: as de dentro não respondem a ela
    // ---- arquivos (FileTools.cpp) ----
    static juce::File templatesFolder();
    static juce::String defaultTemplate();
    static juce::StringArray templateNames();
    static Project makeTemplate(const juce::String& which);
    void fillTemplates(MenuBuilder& m, std::function<void(const juce::String&)> pick);
    void whenSafe(std::function<void()> go);
    void newFromTemplate(const juce::String& which);
    void saveNewVersion();
    void saveToProjectFolder();
    void saveAsTemplate();
    int purgeUnusedAudio();
    void purgeAndSave();
    juce::StringArray recentFiles() const;
    void addRecent(const juce::File& file);
    void openRecent(int index);
    juce::File backupFolder() const;
    juce::Array<juce::File> backups() const;
    void writeBackup();
    void revertToBackup();
    juce::uint32 backedUpEdits_ = 0, lastBackup_ = 0;
    void chooseFile(const juce::String& title, const juce::File& start, const juce::String& types, bool folder, std::function<void(const juce::File&)> done);
    void chooseSave(const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)> done);
    void fillImportMenu(MenuBuilder& m);
    void fillExportMenu(MenuBuilder& m);
    void showExportMenu();
    void exportAs(const juce::String& extension);
    void runExport(const juce::String& name, std::function<juce::Result(const Project&, ExportWork&)> task, std::function<void(const juce::Result&)> done);
    void exportPackageAs();
    void exportStemsToFolder(bool byBus = false);
    void exportTracksToFolder(const juce::String& extension, bool groups, TrackSpan span = TrackSpan::Song);
    // ---- controles (Links.cpp) ----
    struct Control {
        MidiLink link;
        juce::String name;
        double value = 0, standard = 0;
        bool hasStandard = false;
        std::function<void(double)> set;
        double share = 0; // o mesmo valor, de 0 a 1
        std::function<void(double)> setShare;
        std::function<double()> readShare;       // a posição de agora
        std::function<void()> begin, end;        // antes e depois de um gesto comprido
        std::function<void(double share)> slide; // muda sem guardar o desfazer
        std::function<juce::String(double share)> written; // como a tela escreve o valor daquela posição
        std::vector<FineSlider::Choice> choices;
        bool aside = false;
    };
    /** A caixa para digitar o valor, junto do mouse. */
    void typeValue(const Control& control);
    /** O controle em tamanho grande, junto do mouse. */
    void enlarge(const Control& control);
    double copiedShare_ = -1; // "Copiar o valor" serve de um controle para qualquer outro
    juce::String nameOf(const MidiLink& link) const;
    Control controlOf(juce::Slider& slider);
    Control controlOf(const MidiLink& link);
    /** Os valores prontos do controle, a volta ao padrão e o resto do menu. */
    void fillControlMenu(MenuBuilder& m, const Control& control);
    void fillRemoteMenu(MenuBuilder& m, const Control& control);
    void startSongWith(const MidiLink& link, bool on);
    void createAutomationClip(const MidiLink& link);
    void knobGrabbed(juce::Slider& slider);
    void linkGrabbed(const MidiLink& link);
    std::vector<MidiLink> tweaked_; // os dois últimos controles mexidos
    bool multilink_ = false;
    void toggleMultilink();
    // ---- janelas (Windows.cpp) ----
    enum class SettingsTab { Midi, Audio, General, File, Theme, Project, Info, Debug, About };
    void openSettings(SettingsTab tab);
    // o que cada aba mostra (SettingsPages.cpp)
    void fillMidiSettings(SettingsSheet& s);
    void fillAudioSettings(SettingsSheet& s);
    void fillGeneralSettings(SettingsSheet& s);
    void fillFileSettings(SettingsSheet& s);
    void fillThemeSettings(SettingsSheet& s);
    void fillProjectSettings(SettingsSheet& s);
    void fillInfoSettings(SettingsSheet& s);
    void fillDebugSettings(SettingsSheet& s);
    void fillAboutSettings(SettingsSheet& s);
    void changeAudio(const juce::AudioDeviceManager::AudioDeviceSetup& setup);
    void chooseOutput(const juce::String& type, const juce::String& name);
    void applyAudioChoices();
    void shareCard();
    bool cardReleased_ = false;
    void openPluginManager();
    void openTutorial(int which);
    void showInBrowser(Browser::Tab tab, const juce::String& folder = {});
    void findInBrowser();
    // ---- o browser (Browsing.cpp) ----
    void connectBrowser();
    void followBrowser();
    static juce::File documentsFolder();
    void hearNode(const shelf::Node& node, float from, bool whole);
    void hush();
    std::optional<ChannelData> channelFrom(const shelf::Node& node);
    void putOnChannel(const shelf::Node& node, int at);
    void putOnMixer(const shelf::Node& node, int insert);
    void sendNode(const shelf::Node& node, Browser::Send how);
    void openNode(const shelf::Node& node);
    void showControl(const MidiLink& link);
    void backTo(int step);
    void dragNode(const shelf::Node& node, juce::Point<int> screen);
    void dropNode(const shelf::Node& node, juce::Point<int> screen);
    void refreshAnalyzer();
    std::vector<FloatingPanel*> panels();
    void closeWindows(bool all);
    void closePluginWindows();
    void alignChannelEditors();
    void arrangeWindows(int layout);
    void windowsIntoWorkspace();
    void saveLayout(const char* key);
    bool loadLayout(const char* key);
    void fillLayoutMenu(MenuBuilder& m);
    void fillBackgroundMenu(MenuBuilder& m);
    void refreshBackground();
    void chooseColour(juce::Colour now, std::function<void(juce::Colour)> done);
    void dialogClosed();
    void prepareForPerformance();
    // modo performance da Playlist (Performing.cpp)
    live::Player player_;
    float clipsFrom_ = -1; // os disparos estão sendo gravados desde aqui
    struct Pads {
        int track = 0, column = 0;    // a pista e a coluna da primeira nota
        bool page = false, scene = false, add = false, now = false;
        std::map<int, std::vector<int>> held; // o que cada nota apertada disparou
    } pads_;
    void startPerforming();
    void stopPerforming();
    void followPerforming(float step);
    void keepLaunches(float to);
    void perform(const std::function<void(live::Player&, float now)>& how);
    void sendSequence();
    /** Uma nota de controlador (ou do teclado do computador) no modo performance. */
    void playPad(int key, bool down);
    void setPluginsAbove(bool on);
    juce::Component::SafePointer<Tapper> tapper_;
    int tappedTempo_ = 0;
    std::atomic<bool> hushed_{false}; // o marcador de tempo calou a saída
    bool measuring_ = false;
    double costSince_ = 0;
    // ---- gravação e registros (Recording.cpp) ----
    void setBlend(bool on);
    void setLoopRecord(bool on);
    void setStepEdit(bool on);
    void panic();
    void cancelRecording();
    void finishFreeTake(std::shared_ptr<const zest::SampleData> sound, int insert);
    void openInEditor(std::shared_ptr<const zest::SampleData> sound, const juce::String& name, int insert = 0);
    void reportFull();
    void writeStep(int key, float velocity);
    void advanceStep(int direction);
    void logNote(int channel, int key, float velocity, double seconds);
    void dumpScoreLog(int minutes);
    void setAudioLog(bool on, int minutes);
    void dumpAudioLog();
    void saveClipboard(bool audio);
    struct LoggedNote {
        double at = 0, seconds = 0;
        int channel = 0, key = 60;
        float velocity = 0.8f;
    };
    std::deque<LoggedNote> scoreLog_;
    AudioLog audioLog_;
    bool blend_ = prefs::flag("gravar.mistura"), stepEdit_ = false, stepPending_ = false;
    bool startOnInput_ = false, waitingInput_ = false, freeTake_ = false;
    float stepAt_ = 0;
    std::unique_ptr<Project> beforeTake_; // como o projeto era quando a gravação começou
    /** Gravando notas sem "gravar em volta": o pattern cresce em vez de repetir. */
    bool growing() const { return playing_ && record_ && !loopRecord_ && mode_ == Mode::Pattern && (recordKinds_ & kRecordNotes) != 0 && !performance_.active(); }
    void blendNote(const zest::Note& note);
    void refreshPatternViews();
    // ---- barra de cima (Toolbar.cpp) ----
    void buildToolbar();
    void layoutToolbar();
    void paintToolbar(juce::Graphics& g);
    void updateToolbar();
    void refreshPanels(float step);
    void toggleToolbar();
    void setFollow(bool on);
    void applyFollow();
    void flipSnap();
    void showStopMenu();
    void showFollowMenu();
    void showChordMenu();
    void showRecordMenu();
    void showTypingMenu();
    void showPrecountMenu();
    void showMetronomeMenu();
    void showTempoMenu();
    void showClockMenu();
    void showMonitorMenu();
    void showCpuMenu();
    void showOneClickMenu();
    void fillOneClickMenu(MenuBuilder& m);
    void fillToolbarMenu(MenuBuilder& m);
    void fillKnobMenu(MenuBuilder& m, juce::Slider& slider);
    void openPluginMonitor();
    /** O que fazer com um clique no botão do microfone. */
    enum class OneClick { Editor, Playlist, Notes };
    void recordNow(OneClick what);
    enum RecordKind { kRecordAutomation = 1, kRecordNotes = 2, kRecordAudio = 4, kRecordClips = 8 };
    void setRecordKind(int kind) {
        recordKinds_ ^= kind;
        saveRecordKinds();
    }
    void saveRecordKinds() {
        prefs::set("gravar.tipos", recordKinds_ & ~kRecordClips);
        prefs::set("gravar.clipes", (recordKinds_ & kRecordClips) != 0);
    }
    void squeezePanels();
    void preview(int channel, int key, float velocity = 0.8f);
    void setPlaying(bool playing);
    void seek(float step);
    void setClickSound(int sound, float volume);
    void jumpToMarker(int direction);
    void showAudioSettings() { openSettings(SettingsTab::Audio); }
    void showMidiSettings() { openSettings(SettingsTab::Midi); }
    void openProject();
    /** Salva no arquivo do projeto; pergunta onde só na primeira vez ou com `asNew`. */
    void saveProject(std::function<void()> then = {}, bool asNew = false);
    void saveTo(const juce::File& file, std::function<void()> then);
    juce::File currentFile_;
    void refreshControls();
    void report(const juce::Result& result, const juce::String& success);

    Project project_;
    History history_;
    bool playing_ = false;
    bool record_ = false, typing_ = prefs::flag("teclado.ligado", true), metronome_ = false; // fora do projeto

    // ---- gravação dos canais armados (Takes.cpp) ----
    struct Taken {
        int insert = 0;
        std::shared_ptr<const zest::SampleData> sound; // nulo: nada foi captado
        bool broken = false;                           // o computador não acompanhou
    };
    std::vector<std::unique_ptr<Take>> takes_, leaving_; // as que estão gravando e as que o motor ainda pode ter na mão
    bool takeLoop_ = false;     // gravando com um trecho repetindo
    bool takesOutside_ = false; // alguma delas usa o microfone
    int borrowed_ = -1;         // o canal que ganhou a entrada só para uma gravação no editor
    bool countOnce_ = false;    // esta gravação começa com a contagem, mesmo com o botão dela desligado
    std::map<int, juce::String> takeNames_; // o nome que a pessoa deu à próxima gravação daquele canal
    std::vector<int> armed() const;
    int lateBy(int insert) const;
    bool beginTakes(const std::vector<int>& which, bool free);
    std::vector<Taken> endTakes();
    void clearTakes();
    std::shared_ptr<const zest::SampleData> punched(const zest::SampleData& sound) const;
    void keepTakes(const std::vector<Taken>& all, bool failed);
    juce::String takeName(const Project& project, int insert) const;
    juce::String insertLabel(int insert) const;
    juce::File recordingsFolder() const;
    juce::Result saveTake(const Taken& take);
    void fillTakeOptions(MenuBuilder& m);
    CommandSearch search_; // Alt+F1
    // teclado MIDI: chega na thread do MIDI e é repassado para a da interface
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override;
    void connectMidiKeyboards();
    std::optional<MidiLink> learning_; // controle esperando o próximo botão do controlador
    void learnController(int target);
    void learnLink(const MidiLink& link);
    /** Menu do botão direito num knob: ligar a um controlador, ajustar a faixa, desligar. */
    void showKnobMenu(juce::Slider& slider);
    juce::PopupMenu knobMenu(juce::Slider& slider);
    void controllerMoved(int controller, float value);
    juce::StringArray midiNames_;
    // criado na thread da interface; a do MIDI só copia
    juce::Component::SafePointer<MainComponent> self_;
    juce::uint32 midiCheck_ = 0, countedAt_ = 0; // de quando foi a última vez de cada um
    static int screenRate();
    void countWork();
    void keepBackup();
    /** Antes de abrir um plugin, que pode derrubar tudo. */
    void backupBeforeRisk();
    void openOutside(int index);
    juce::File dataFolder() const;
    void setDocumentsFolder(const juce::File& folder);
    bool audioTake_ = false, testInput_ = false;
    bool punch_ = false, takePunch_ = false; // gravar só dentro do trecho marcado
    float takeStart_ = 0, takeFrom_ = 0, takeTo_ = 0; // onde a gravação começou e, com takePunch_, o trecho que fica
    float cuesSeen_ = -1;                             // até onde os marcadores de gravação já agiram
    void setRecording(bool on);
    const std::vector<Marker>& recordMarkers() const { return mode_ == Mode::Song ? project_.markers : project_.pattern().markers; }
    void followRecordCues(float step);
    void prepareCue(float step);
    // ---- a placa de som (Sound.cpp) ----
    static constexpr int kMostPairs = 16; // de saídas
    juce::String inputDevice_; // a escolhida; vazio usa a padrão do sistema
    bool awake_ = false;       // a pessoa já ligou uma entrada neste projeto; antes disso o microfone não abre
    InputFeed inputs_;
    HowlGuard howl_;
    std::array<float, InputFeed::kMost> inputLevels_{}; // os últimos picos lidos pela interface
    std::array<zest::Engine::Peaks, zest::kStrips> levels_{};
    std::atomic<bool> taking_{false}, hearing_{false}; // gravando; alguma entrada passa pelo mixer
    std::atomic<int> inputChannels_{0}, outputChannels_{2};
    void playClick(const juce::AudioSourceChannelInfo& info);
    int readInputs(const juce::AudioBuffer<float>& buffer, int from, int frames);
    void playPart(juce::AudioBuffer<float>& buffer, int from, int frames);
    void countChannels();
    int cardChannels(bool inputs) const;
    void openOutputs();
    void chooseOutput(int insert, int pair);
    void fillOutputs(MenuBuilder& m, int insert);
    bool inputNeeded() const;
    void inputsChanged();
    int insertForInput() const;
    void setListen(int insert, MixerInsert::Listen listen);
    void stopHowl();
    float inputLevel(int insert) const;
    void showInputLevels();
    juce::StringArray channelNames(bool inputs) const;
    void fillInputs(MenuBuilder& m, int insert, std::function<void()> then = {});
    void fillPickup(MenuBuilder& m, int insert);
    struct DeviceSaver final : juce::ChangeListener {
        std::function<void()> save;
        void changeListenerCallback(juce::ChangeBroadcaster*) override { if (save) save(); }
    } deviceSaver_;
    void closeInput();
    void saveDevices();
    static juce::File settingsFile(const char* name);
    double testPhase_ = 0;
    juce::Result openInput();
    bool startTake(std::optional<float> cue = {});
    void finishTake();
    zest::Sequence currentSequence();
    std::map<int, std::vector<int>> heldKeys_; // tecla do computador apertada -> notas, para a repetição não tocar de novo
    juce::String noteHint_;                     // "Nota ligada: C5 / velocity: 100", no painel de dicas
    juce::uint32 noteHintUntil_ = 0;
    juce::uint32 midiSeen_ = 0; // quando chegou a última mensagem MIDI
    std::unique_ptr<Autosave> autosave_;
    juce::uint32 edits_ = 0, savedEdits_ = 0, autosavedEdits_ = 0, lastEdit_ = 0;
    juce::Component::SafePointer<ask::Box> saveBox_; // a pergunta "salvar antes?"
    Mode mode_ = Mode::Pattern; // fora do projeto: desfazer não troca o modo
    std::array<float, 2> placeOf_{}; // onde o pattern e a música estavam quando se trocou de modo
    bool sequenceDirty_ = false; // há notas que o motor ainda não recebeu
    bool mixerDirty_ = false;    // há mudanças no mixer que o motor ainda não recebeu
    MixerSync mixerSync_;
    bool channelsDirty_ = false;
    ChannelSync channelSync_;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::String message_;
    juce::uint32 messageUntil_ = 0;

    juce::CriticalSection engineLock_; // nunca é usado dentro do callback de áudio
    std::unique_ptr<zest::Engine> engine_;
    double sampleRate_ = 0;
    std::vector<float> spare_; // o lado direito, quando a placa só tem uma saída

    ToolButton playButton_{i18n::tr("Tocar")}, stopButton_{i18n::tr("Parar")}, undoButton_{i18n::tr("Desfazer")}, redoButton_{i18n::tr("Refazer")},
        rackButton_{"Channel rack"}, pianoButton_{"Piano roll"}, mixerButton_{"Mixer"}, saveButton_{"Salvar"}, exportButton_{"Exportar"},
        playlistButton_{"Playlist"}, patButton_{"PAT"}, songButton_{"SONG"}, nextButton_{"+"}, recordButton_{"Gravar"},
        metronomeButton_{juce::String::fromUTF8("Metrônomo")}, typingButton_{"Teclado"}, precountButton_{"Contagem"},
        loopRecordButton_{"Gravar em volta"}, followButton_{"Rolagem"}, oneClickButton_{"Microfone"}, patternMenuButton_{juce::String::fromUTF8("▸")},
        shiftButton_{"Shift"}, ctrlButton_{"Ctrl"}, altButton_{"Alt"}, commandButton_{"Buscar"}, minButton_{"Minimizar"}, maxButton_{"Maximizar"},
        closeButton_{"Fechar"}, browserButton_{"Browser"};
    juce::TextButton tapButton_{"TAP"};
    topbar::HintPanel hintPanel_;
    topbar::TimeDisplay clock_;
    topbar::ChordDisplay chord_;
    topbar::OutputFeed feed_;
    topbar::Monitor monitorView_{feed_};
    topbar::PeakMeter peaks_;
    topbar::CpuPanel cpuPanel_;
    topbar::StatusPanel statusPanel_;
    juce::ComboBox snapBox_;
    std::vector<juce::Rectangle<int>> seams_;
    juce::Rectangle<int> menuPanel_, magnet_;
    int panelTick_ = 0;
    juce::uint32 chordAt_ = 0; // quando o último acorde foi ouvido
    bool draggingWindow_ = false;
    juce::ComponentDragger windowDragger_;
    bool follow_ = false, loopRecord_ = false, keepSeek_ = false;
    float seekedAt_ = 0; // a última posição escolhida na régua
    int recordKinds_ = prefs::number("gravar.tipos", kRecordAutomation | kRecordNotes | kRecordAudio) | (prefs::flag("gravar.clipes", true) ? kRecordClips : 0);
    int typingRoot_ = 0, typingOctave_ = 4, typingLayout_ = typing::kPiano;
    TapTempo tap_;
    bool countIn_ = false; // como o metrônomo, não faz parte do projeto
    FineSlider masterVolume_, masterPitch_, masterSwing_;
    juce::MenuBarComponent menuBar_;
    // onde cada janela estava antes de ser apertada pelo browser, e como ficou
    std::vector<std::pair<FloatingPanel*, std::pair<juce::Rectangle<int>, juce::Rectangle<int>>>> squeezed_;
    std::array<std::vector<std::function<void()>>, 8> menuActions_;
    Browser browser_{project_};
    juce::uint32 browserEdits_ = 0, hearUntil_ = 0;
    bool browserAway_ = false; // escondido até o mouse chegar perto da borda
    struct NotePreview final : juce::Timer {
        std::function<void(const zest::Note&, float seconds)> play;
        void start(edit::Notes notes, double stepSeconds, double most);
        float place() const; // de 0 a 1, ou -1
        void timerCallback() override;

    private:
        edit::Notes notes_;
        size_t next_ = 0;
        double step_ = 0, length_ = 0, since_ = 0;
    } notePreview_;
    /** O nome do que está sendo arrastado do browser. */
    struct DragLabel final : juce::Component {
        DragLabel() { setInterceptsMouseClicks(false, false); }
        void show(const juce::String& icon, const juce::String& text) {
            icon_ = icon, text_ = text;
            setSize(juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::names(true), text)) + 30, 21);
            setVisible(true);
            toFront(false);
        }
        void paint(juce::Graphics& g) override {
            g.setColour(juce::Colour(0xe6383940));
            g.fillRoundedRectangle(getLocalBounds().toFloat(), 3);
            theme::drawIcon(g, icon_, juce::Rectangle<float>(4, 3, 15, 15), juce::Colour(0xffcf966a));
            g.setColour(juce::Colours::white);
            theme::drawWords(g, theme::names(true), text_, 23, 15);
        }

    private:
        juce::String icon_, text_;
    } dragLabel_;
    juce::Component::SafePointer<Dialog> help_;
    /** O nome do pattern: a roda e o arraste trocam de pattern; o botão direito abre as opções. */
    struct PatternBox final : juce::ComboBox {
        std::function<void()> onMenu;
        std::function<void(int)> onStep;
        void mouseDown(const juce::MouseEvent& e) override {
            from_ = e.y;
            moved_ = false;
            if (e.mods.isPopupMenu() && onMenu) onMenu();
        }
        void mouseDrag(const juce::MouseEvent& e) override {
            if (e.mods.isPopupMenu()) return;
            const int steps = (from_ - e.y) / 14;
            if (steps == 0) return;
            from_ -= steps * 14;
            moved_ = true;
            if (onStep) onStep(-steps);
        }
        void mouseUp(const juce::MouseEvent& e) override {
            if (!e.mods.isPopupMenu() && !moved_ && getLocalBounds().contains(e.getPosition())) showPopup();
        }
        void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
            if (onStep && std::abs(wheel.deltaY) > 0.01f) onStep(wheel.deltaY > 0 ? -1 : 1);
        }

    private:
        int from_ = 0;
        bool moved_ = false;
    };
    PatternBox patternBox_;
    TempoSlider tempoSlider_;
    /** A linha entre o browser e a área de trabalho. */
    struct Splitter final : juce::Component {
        std::function<void(int)> onMove; // nova largura do browser
        Splitter() { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); }
        void paint(juce::Graphics& g) override {
            g.fillAll(theme::panel2);
            g.setColour(theme::line);
            g.fillRect(getWidth() - 1, 0, 1, getHeight());
            g.setColour(juce::Colour(0xff2a3338));
            for (int i = -3; i <= 3; ++i) g.fillRect(getWidth() / 2 - 1, getHeight() / 2 + i * 3, 1, 1);
        }
        void mouseDown(const juce::MouseEvent&) override { start_ = getX(); }
        void mouseDrag(const juce::MouseEvent& e) override {
            if (onMove) onMove(start_ + e.getDistanceFromDragStartX() - MainComponent::kFrame);
        }

    private:
        int start_ = 0;
    } splitter_;
    int toolbarHeight_ = 88;
    bool tempoDragging_ = false, tempoSaved_ = false;

    /** O fundo onde ficam as janelas, com a marca do Zest apagada no meio. */
    struct Workspace final : juce::Component {
        juce::Image wallpaper;
        juce::Colour tint; // transparente: o padrão
        juce::Path mark;
        /** Outra janela veio para a frente: a barra dela acende e a da anterior apaga. */
        void childrenChanged() override { FloatingPanel::shadeAll(*this); }
        void paint(juce::Graphics& g) override {
            const float w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
            if (wallpaper.isValid()) {
                g.drawImageWithin(wallpaper, 0, 0, getWidth(), getHeight(), juce::RectanglePlacement::fillDestination);
                return;
            }
            const auto base = tint.isTransparent() ? juce::Colour(0xff5c626a) : tint;
            g.setGradientFill({base.brighter(0.09f), w * 0.5f, h * 0.5f, base, w * 0.5f, h * 0.5f + juce::jmin(w, h) * 0.5f, true});
            g.fillAll();
            if (mark.isEmpty()) return;
            const auto size = juce::jmin(w, h) * 0.32f;
            const auto place = mark.getTransformToScaleToFit(juce::Rectangle<float>(size, size).withCentre({w * 0.5f, h * 0.5f}), true);
            g.setColour(juce::Colours::white.withAlpha(0.10f));
            g.fillPath(mark, place.translated(0, 1.5f));
            g.setColour(base.darker(0.42f));
            g.fillPath(mark, place);
        }
    };
    Workspace workspace_;
    ChannelRack rack_{project_};
    ChannelWindow channelWindow_{project_};
    PianoRoll pianoRoll_{project_};
    Mixer mixer_{project_};
    AutomationEditor automation_{project_};
    SampleEditor sampleEditor_{project_};
    void sampleChanged(int channel, double before);
    Performance performance_{project_};
    Analyzer analyzer_;
    std::atomic<int> analyzed_{0}; // insert no analisador; 0 = Master
    void launchPerformance();
    void followPerformance(float step, bool waiting);
    int switchesWanted_ = 0;  // quando o motor chegar aqui, a troca pedida aconteceu
    bool followSkipped_ = false; // o sorteio da ação automática pediu para repetir
    float launchGrid_ = -1;   // grade imposta pela troca automática; -1 = a escolhida na tela
    float pendingGrid_ = 0, lastStep_ = 0;
    int loops_ = 0;
    bool wasWaiting_ = false;
    PluginLibrary plugins_{juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio")};
    juce::OwnedArray<PluginWindow> pluginWindows_;
    void connectPlugins();
    void scanPlugins();
    void openPluginWindow(int slotId);
    /** Guarda no projeto os ajustes feitos nas janelas dos plugins. */
    void capturePlugins();
    Playlist playlist_{project_};
    FloatingPanel rackPanel_{"Channel rack", rack_, 340, 135};
    FloatingPanel channelPanel_{"Canal", channelWindow_, 200, 60};
    FloatingPanel mixerPanel_{"Mixer", mixer_, 760, 300};
    FloatingPanel automationPanel_{juce::String::fromUTF8("Automação"), automation_, 460, 220};
    FloatingPanel samplePanel_{juce::String::fromUTF8("Editor de áudio"), sampleEditor_, 520, 220};
    FloatingPanel performancePanel_{"Performance", performance_, 460, 200};
    Macros macros_{project_};
    FloatingPanel macrosPanel_{"Macros", macros_, 360, 160};
    void linkMacro(MidiLink link, int macro);
    void controlsMoved(); // um controle mudou por MIDI ou macro: leva à tela e ao motor
    FloatingPanel analyzerPanel_{"Analisador", analyzer_, 380, 220};
    FloatingPanel pianoPanel_{"Piano roll", pianoRoll_, 620, 260};
    FloatingPanel playlistPanel_{"Playlist", playlist_, 420, 160};
    TouchKeys touchKeys_;
    FloatingPanel touchPanel_{"Controlador de toque", touchKeys_, 420, 150};
    Picker picker_;
    DialogHost settings_, dialogs_, colours_, knobs_; // a de cor pode abrir com outra ainda na tela
    NameBox nameBox_;
};
