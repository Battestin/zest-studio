// Janela principal: barra de transporte e as janelas internas.
//
// O estado do projeto fica aqui (thread da interface). O motor é só quem toca: quando a placa
// de som muda de taxa de amostragem, um motor novo é criado e o estado é reenviado.
#pragma once
#include "I18n.hpp"
#include "Inputs.hpp"
#include "CommandSearch.hpp"
#include "AutomationEditor.hpp"
#include "SampleEditor.hpp"
#include "Performance.hpp"
#include "Macros.hpp"
#include "SyncSender.hpp"
#include "LinkSync.hpp"
#include "Latency.hpp"
#include "Analyzer.hpp"
#include "InterfaceScale.hpp"
#include "MixerSync.hpp"
#include "Vst.hpp"
#include "Recorder.hpp"
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>
#include <set>
#include "Autosave.hpp"
#include "Browser.hpp"
#include "ChannelRack.hpp"
#include "ChannelSettings.hpp"
#include "Editing.hpp"
#include "FloatingPanel.hpp"
#include "Help.hpp"
#include "Look.hpp"
#include "Mixer.hpp"
#include "MixerSync.hpp"
#include "PianoRoll.hpp"
#include "Playlist.hpp"
#include "TapTempo.hpp"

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
    void mouseDown(const juce::MouseEvent&) override { releaseTyping(); }

    void openPianoRoll(int channel);
    void showHelp();
    void setBrowserVisible(bool visible);
    /** Recupera o último projeto desta pasta e passa a guardar as mudanças nela. */
    void enableAutosave(const juce::File& folder);
    /** Grava agora o que estiver pendente. */
    void flushAutosave();
    /** Chama `close` quando for seguro fechar; antes, pergunta se há mudanças não salvas. */
    void requestClose(std::function<void()> close);
    void openChannelSettings(int channel);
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
    void openAnalyzer() {
        juce::StringArray names;
        for (size_t i = 1; i < project_.inserts.size(); ++i) names.add(project_.inserts[i].name);
        analyzer_.setInserts(names);
        analyzerPanel_.open();
    }
    Analyzer& analyzer() { return analyzer_; }
    void clickRackButtonForTest() { releaseTyping(); }
    const Project& project() const { return project_; }
    /** Para o modo de foto montar um exemplo. */
    Project& editableProject() { return project_; }
    juce::MenuBarComponent& menuBar() { return menuBar_; }
    juce::Slider& tempoSlider() { return tempoSlider_; }
    Playlist& playlist() { return playlist_; }
    juce::Button& tapButton() { return tapButton_; }
    void tapTempo(double seconds);
    void setTempoChange(float step, float bpm);
    /** Outro compasso a partir daquele ponto da música; numerador 0 tira a mudança. */
    void setMeterChange(float step, int numerator, int denominator);
    /** A mudança de tempo daquele compasso passa a ser gradual (ou volta a ser de uma vez). */
    void toggleTempoRamp(float step);
    void askTempoChange(float step);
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
        for (juce::PopupMenu::MenuItemIterator it(popup); it.next();) {
            if (it.getItem().subMenu != nullptr && chooseIn(*it.getItem().subMenu, menu, text)) return true;
            if (it.getItem().text == text && it.getItem().itemID != 0) {
                menuItemSelected(it.getItem().itemID, menu);
                return true;
            }
        }
        return false;
    }
    juce::StringArray menuNamesForTest() { return getMenuBarNames(); }
    /** Todos os textos de todos os menus e submenus (teste do idioma). */
    juce::StringArray allMenuTextsForTest() {
        juce::StringArray out;
        for (int m = 0; m < getMenuBarNames().size(); ++m) collectTexts(getMenuForIndex(m, {}), out);
        return out;
    }
    static void collectTexts(const juce::PopupMenu& popup, juce::StringArray& out) {
        for (juce::PopupMenu::MenuItemIterator it(popup); it.next();) {
            if (it.getItem().text.isNotEmpty()) out.add(it.getItem().text);
            if (it.getItem().subMenu != nullptr) collectTexts(*it.getItem().subMenu, out);
        }
    }
    juce::DialogWindow* helpWindow() { return help_.getComponent(); }
    Browser& browser() { return browser_; }
    bool browserVisible() const { return browserScroll_.isVisible(); }
    FloatingPanel& rackPanel() { return rackPanel_; }
    bool rackVisible() const { return rackPanel_.isVisible(); }
    bool mixerVisible() const { return mixerPanel_.isVisible(); }
    juce::Rectangle<int> workspaceBounds() const { return workspace_.getLocalBounds(); }
    juce::String hintText() const { return hint_.getText(); }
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
    void addMidiChannelForTest() { addMidiChannel(1); }
    void undoForTest() { undoOrRedo(false); }
    void addInstrumentTrackForTest(int track) { addInstrumentTrack(track, zest::Instrument::Synth); }
    int measuredLatencyForTest() const { return measuredLatency_; }
    void latencyMeasuredForTest(int samples) { latencyMeasured(samples); }
    float tempoForTest() const { return project_.tempo; }
    bool playingForTest() const { return playing_; }
    float lastNoteLength() const {
        const auto& notes = project_.patterns[static_cast<size_t>(project_.currentPattern)].notes;
        return notes.empty() ? 0.0f : notes.back().length;
    }
    void learnControllerForTest(int target) { learnController(target); }
    juce::PopupMenu knobMenuForTest(juce::Slider& s) { return knobMenu(s); }
    /** Nos testes: a "entrada" é um tom gerado aqui, sem abrir o microfone de ninguém. */
    void useTestInput() { testInput_ = true; }
    /** Ouvir a entrada junto com a música. Use fones: com caixas pode dar microfonia. */
    void setMonitoring(bool on);
    bool monitoring() const { return monitor_; }
    /** Entradas de áudio que o sistema oferece agora. */
    juce::StringArray audioInputs();
    /** A entrada ligada (vazio se nenhuma). */
    juce::String liveInput() const { return liveInput_ ? inputDevice_ : juce::String(); }
    /** Liga um microfone e, se `insert` > 0, arma aquele canal do mixer. Nome vazio desliga. */
    juce::Result chooseInput(const juce::String& device, int insert);
    /** Abre o mixer num canal livre, com a lista de entradas. */
    void addMicrophone();
    InputControl inputControl();
    float inputPeakForTest() { return inputPeak_.exchange(0); }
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
    bool metronomeOn() const { return metronome_; }
    bool hasUnsavedChanges() const { return edits_ != savedEdits_; }
    bool askingToClose() const { return closeBox_ != nullptr; }
    void answerClose(int button) { if (closeBox_ != nullptr) closeBox_->exitModalState(button); }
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
    void refreshMicrophoneForTest() { rack_.setMicrophone(liveInput_, inputLevel_); }
    void addTestStepsFor(int channel) {
        checkpoint();
        for (int s = 0; s < 16; s += 2) project_.pattern().notes.push_back({static_cast<float>(s), 1, channel, 60, 0.9f});
        notesChanged();
    }
    ChannelSettings& channelSettings() { return channelSettings_; }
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
    /** Clicar fora do campo de nome devolve o teclado aos atalhos. */
    void releaseTyping() {
        if (mixer_.nameEditor().hasKeyboardFocus(true)) mixer_.finishTyping();
        if (channelSettings_.nameEditor().hasKeyboardFocus(true)) channelSettings_.finishTyping();
    }
    void sendState();
    void addChannel(zest::Instrument type);
    void deleteChannel(int index);
    void importSample(const juce::File& file);
    /** Toca um arquivo do browser, no ritmo da música, sem criar canal. */
    void auditionFile(const juce::File& file);
    void loadImpulse(int slotId, const juce::File& file);
    void chooseMultisample();
    void chooseSample();
    /** Põe um arquivo de áudio na Playlist; `track` < 0 escolhe uma pista livre. */
    void importAudio(const juce::File& file, float step, int track);
    void chooseAudio();
    void openMidi(const juce::File& file);
    void chooseMidi();
    void tempoChanged();
    void channelListChanged();
    void openFile(const juce::File& file);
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
    void toggleTyping();
    void toggleMetronome();
    void playTyped(int key, float velocity = 0.8f);
    // teclado MIDI: a nota dura enquanto a tecla está apertada
    void midiReceived(const juce::MidiMessage& message);
    void liveNoteOn(int midi, int key, float velocity);
    void liveNoteOff(int midi, int key);
    struct HeldNote {
        int channel = 0, key = 0;
        std::vector<int> sounding; // com o acorde e o pitch do Master
        int pattern = -1;          // -1: não está sendo gravada
        float pressed = 0, start = 0;
    };
    std::map<std::pair<int, int>, HeldNote> held_;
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
    void chooseSyncPort();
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
    void addMidiChannel(int midiChannel);
    void addInstrumentTrack(int track, zest::Instrument type);
    void showTrackMenu(int track);
    void askTrackName(int track);
    void pollLink();
    void confirmNewProject();
    void startNewProject();
    void projectReplaced();
    void updateTransportButtons();
    void refreshMasterControls();
    void undoOrRedo(bool redo);
    void selectChannel(int channel);
    void selectPattern(int index);
    void addPattern(bool clone);
    void stepPattern(int delta);
    void renamePattern();
    void setMode(Mode mode);
    void refreshPatternViews();
    void updateToolbar();
    void squeezePanels();
    void setMeter(int numerator, int denominator);
    int tempoChangeIn(float step) const;
    void removeTempoChange(float step);
    void removeLoop();
    int markerIn(float step) const; // marcador no compasso daquele passo, ou -1
    void setMarker(float step, const juce::String& name); // nome vazio remove
    void showRulerMenu(float step);
    void preview(int channel, int key, float velocity = 0.8f);
    void setPlaying(bool playing);
    void seek(float step);
    void askMarkerName(float step);
    void showClipMenu(size_t index);
    void editClip(size_t index, const std::function<void(Clip&)>& change);
    void consolidateTrack(int track);
    void setClickSound(int sound, float volume);
    void alignClip(size_t index, int steps);
    void jumpToMarker(int direction);
    void showAudioSettings();
    void showMidiSettings();
    void showSettings(bool midi);
    void openProject();
    /** Salva no arquivo do projeto; pergunta onde só na primeira vez ou com `asNew`. */
    void saveProject(std::function<void()> then = {}, bool asNew = false);
    void saveTo(const juce::File& file, std::function<void()> then);
    juce::File currentFile_;
    void showExportMenu();
    void exportAs(const juce::String& extension, int bits);
    void exportStemsToFolder(bool byBus = false);
    void exportPackageAs();
    void refreshControls();
    void report(const juce::Result& result, const juce::String& success);

    Project project_;
    History history_;
    bool playing_ = false;
    bool record_ = false, typing_ = false, metronome_ = false; // fora do projeto

    // gravação do microfone (modo SONG)
    Recorder recorder_;
    bool takeLoop_ = false; // gravando com um trecho repetindo
    CommandSearch search_; // Ctrl+K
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
    int midiCheck_ = 0;
    bool audioTake_ = false, testInput_ = false;
    std::atomic<bool> monitor_{false};
    bool punch_ = false, takePunch_ = false; // gravar só dentro do trecho marcado
    float takeStart_ = 0;
    juce::String inputDevice_; // a escolhida; vazio usa a padrão do sistema
    bool liveInput_ = false;   // o microfone foi ligado num canal ou nas configurações
    std::atomic<int> inputMode_{0}, liveInsert_{-1};
    std::atomic<float> inputPeak_{0};
    float inputLevel_ = 0; // o último pico lido pela interface
    struct DeviceSaver final : juce::ChangeListener {
        std::function<void()> save;
        void changeListenerCallback(juce::ChangeBroadcaster*) override { if (save) save(); }
    } deviceSaver_;
    void closeInput();
    void saveDevices();
    static juce::File settingsFile(const char* name);
    std::vector<float> inputL_, inputR_; // cópia da entrada: o motor escreve por cima do buffer
    std::atomic<int> inputChannels_{0};
    double testPhase_ = 0;
    juce::Result openInput();
    bool startTake();
    void finishTake();
    zest::Sequence currentSequence() const;
    std::set<int> heldKeys_; // teclas-nota apertadas, para a repetição não tocar de novo
    std::unique_ptr<Autosave> autosave_;
    juce::uint32 edits_ = 0, savedEdits_ = 0, autosavedEdits_ = 0, lastEdit_ = 0;
    juce::Component::SafePointer<juce::AlertWindow> closeBox_;
    Mode mode_ = Mode::Pattern; // fora do projeto: desfazer não troca o modo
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
    std::array<float, 512> spare_{};

    juce::TextButton playButton_{i18n::tr("Tocar")}, stopButton_{i18n::tr("Parar")}, undoButton_{i18n::tr("Desfazer")}, redoButton_{i18n::tr("Refazer")},
        rackButton_{"Rack"}, pianoButton_{"Piano"}, mixerButton_{"Mixer"}, saveButton_{"Salvar"}, exportButton_{"WAV"},
        playlistButton_{"Playlist"}, patButton_{"PAT"}, songButton_{"SONG"},
        prevButton_{juce::String::fromUTF8("‹")}, nextButton_{"+"}, recordButton_{"Gravar"},
        metronomeButton_{juce::String::fromUTF8("Metrônomo")}, typingButton_{"Teclado"}, tapButton_{"TAP"};
    TapTempo tap_;
    bool countIn_ = false; // como o metrônomo, não faz parte do projeto
    FineSlider masterVolume_, masterPitch_, masterSwing_;
    juce::TextButton browserButton_{i18n::tr("Browser")};
    juce::MenuBarComponent menuBar_;
    // onde cada janela estava antes de ser apertada pelo browser, e como ficou
    std::vector<std::pair<FloatingPanel*, std::pair<juce::Rectangle<int>, juce::Rectangle<int>>>> squeezed_;
    juce::Label hint_;
    std::array<std::vector<std::function<void()>>, 8> menuActions_;
    Browser browser_{project_};
    BrowserScroll browserScroll_{browser_};
    juce::Component::SafePointer<juce::DialogWindow> help_;
    juce::ComboBox patternBox_;
    FineSlider tempoSlider_;
    juce::Label position_, status_;
    static constexpr int kBrowserWidth = 180;
    int toolbarHeight_ = 84;
    bool tempoDragging_ = false, tempoSaved_ = false;

    /** O fundo onde ficam as janelas, com a sombra de cada uma. */
    struct Workspace final : juce::Component {
        void paint(juce::Graphics& g) override {
            const float w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
            juce::ColourGradient gradient(juce::Colour(0xff2b353b), w * 0.7f, h * 0.3f, juce::Colour(0xff181c1f),
                                          w * 0.7f, h * 0.3f + juce::jmax(w, h) * 0.75f, true);
            g.setGradientFill(gradient);
            g.fillAll();
            const juce::DropShadow shadow(juce::Colours::black.withAlpha(0.5f), 24, {0, 8});
            for (auto* child : getChildren())
                if (child->isVisible()) shadow.drawForRectangle(g, child->getBounds());
        }
    };
    Workspace workspace_;
    ChannelRack rack_{project_};
    RackScroll rackScroll_{rack_};
    ChannelSettings channelSettings_{project_};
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
    void addPluginChannel(int index);
    void openPluginWindow(int slotId);
    /** Guarda no projeto os ajustes feitos nas janelas dos plugins. */
    void capturePlugins();
    Playlist playlist_{project_};
    FloatingPanel rackPanel_{"Channel Rack", rackScroll_, 560, 150};
    FloatingPanel channelPanel_{"Canal", channelSettings_, 320, 270};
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
    juce::TooltipWindow tooltips_{this};
    juce::Component::SafePointer<juce::DialogWindow> settings_;
    bool settingsAreMidi_ = false;
};
