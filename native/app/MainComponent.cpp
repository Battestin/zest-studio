#include "Logbook.hpp"
#include "SettingsWindow.hpp"
#include "MainComponent.hpp"
#include "ShortcutWindow.hpp"
#include "SilentAudio.hpp"
#include "I18n.hpp"
#include "Typing.hpp"

using theme::utf8;

MainComponent::MainComponent() {
    self_ = this;
    ask::home() = this;
    follow_ = prefs::flag("seguir");
    keepSeek_ = prefs::flag("lembrarPosicao");
    loopRecord_ = prefs::flag("gravar.volta");
    typingRoot_ = prefs::number("teclado.nota");
    typingOctave_ = juce::jlimit(0, 8, prefs::number("teclado.oitava", 4));
    typingLayout_ = juce::jlimit(0, static_cast<int>(typing::kLayouts.size()) - 1, prefs::number("teclado.disposicao", typing::kPiano));
    snap::main() = static_cast<snap::Kind>(juce::jlimit<int>(snap::Line, snap::Bar, prefs::number("encaixe", snap::Line)));
    buildToolbar();
    addChildComponent(browser_);
    connectBrowser();
    FineSlider::midiMenu = [this](juce::Slider& slider) { showKnobMenu(slider); };
    FineSlider::grabbed = [this](juce::Slider& slider) { knobGrabbed(slider); };
    palette::choose() = [this](juce::Colour now, juce::Component*, std::function<void(juce::Colour)> set) { chooseColour(now, std::move(set)); };
    tagMidi(masterVolume_, MidiLink::Strip, 0, zest::kStripVolume);
    tagMidi(masterPitch_, MidiLink::MasterPitch);
    tagMidi(masterSwing_, MidiLink::MasterSwing);
    tagMidi(tempoSlider_, MidiLink::Tempo);
    masterVolume_.setRange(0.0, 1.25, 0.01); // a posição do botão, como no mixer
    masterVolume_.textFromValueFunction = [](double v) { return "Volume " + juce::String(juce::roundToInt(v * 100)) + "%"; };
    masterVolume_.written = [](double v) { return volumeText(v, zest::volumeGain(static_cast<float>(v))); };
    masterVolume_.setDoubleClickReturnValue(true, 1.0);
    masterPitch_.setRange(-12, 12, 1);
    masterPitch_.textFromValueFunction = [](double v) { return "Pitch " + juce::String(juce::roundToInt(v)); };
    masterPitch_.setDoubleClickReturnValue(true, 0);
    masterSwing_.setRange(0.0, 1.0, 0.01);
    masterSwing_.textFromValueFunction = [](double v) { return "Swing " + juce::String(juce::roundToInt(v * 100)) + "%"; };
    masterSwing_.setDoubleClickReturnValue(true, 0);
    masterVolume_.onValueChange = [this] {
        setStripValue(project_.insert(0), zest::kStripVolume, static_cast<float>(masterVolume_.getValue()));
        mixerDirty_ = true;
        mixer_.valuesMoved();
        if (automationPanel_.isVisible()) automation_.refresh();
        touched();
    };
    masterPitch_.onValueChange = [this] {
        project_.pitch = juce::roundToInt(masterPitch_.getValue());
        sequenceDirty_ = true;
        touched();
    };
    masterSwing_.onValueChange = [this] {
        project_.swing = static_cast<float>(masterSwing_.getValue());
        sequenceDirty_ = true;
        touched();
    };
    refreshMasterControls();
    tapButton_.setWantsKeyboardFocus(false);
    tapButton_.setTooltip(i18n::tr(utf8("Tap tempo: clique no ritmo da música")));
    tapButton_.onClick = [this] { tapTempo(juce::Time::getMillisecondCounterHiRes() / 1000.0); };

    connectRack();
    connectChannelWindow();
    connectPianoRoll();
    connectPlaylist();
    nameShortcuts();
    analyzer_.onSource = [this](int insert) {
        const juce::ScopedLock lock(engineLock_);
        analyzed_ = insert;
        if (engine_) engine_->setTap(&analyzer_, insert == 0 ? -1 : insert);
    };
    const auto analyzed = [this]() -> MixerInsert& { return project_.insert(juce::jlimit(0, zest::kInserts - 1, analyzer_.source())); };
    analyzer_.getEq = [analyzed] { return analyzed().eq; };
    analyzer_.onEqStart = [this] { checkpoint(); };
    analyzer_.onEq = [this, analyzed](int band, const zest::EqBand& to) {
        analyzed().eq[static_cast<size_t>(band)] = to;
        mixerDirty_ = true;
        mixer_.refresh();
        touched();
    };
    sampleEditor_.onCheckpoint = [this] { checkpoint(); };
    sampleEditor_.onSettings = [this] {
        channelsDirty_ = true;
        touched();
        refreshChannelWindow();
    };
    sampleEditor_.onChanged = [this](int channel, double before) { sampleChanged(channel, before); };
    sampleEditor_.onMultisample = [this] { chooseMultisample(); };
    sampleEditor_.onPreview = [this] {
        preview(project_.currentChannel, defaultKey(project_.channels[static_cast<size_t>(project_.currentChannel)].config));
    };
    performance_.onLaunch = [this] { launchPerformance(); };
    performance_.onCheckpoint = [this] { checkpoint(); };
    performance_.onEdited = [this] {
        sequenceDirty_ = true;
        touched();
    };
    automation_.onCheckpoint = [this] { checkpoint(); };
    automation_.onChanged = [this] {
        sequenceDirty_ = true;
        touched();
        if (mode_ == Mode::Pattern) report(juce::Result::ok(), utf8("A automação toca no modo SONG."));
    };
    connectMixer();
    connectPlugins();
    project_.info.started = juce::Time::currentTimeMillis();

    addAndMakeVisible(workspace_);
    workspace_.addMouseListener(this, false);
    rackPanel_.addMouseListener(this, true);
    workspace_.addAndMakeVisible(rackPanel_);
    workspace_.addAndMakeVisible(playlistPanel_);
    workspace_.addChildComponent(mixerPanel_);
    workspace_.addChildComponent(automationPanel_);
    workspace_.addChildComponent(samplePanel_);
    workspace_.addChildComponent(performancePanel_);
    workspace_.addChildComponent(macrosPanel_);
    workspace_.addChildComponent(analyzerPanel_);
    workspace_.addChildComponent(pianoPanel_);
    workspace_.addChildComponent(channelPanel_);
    workspace_.addChildComponent(touchPanel_);
    workspace_.mark = theme::zestMark();
    refreshBackground();
    addAndMakeVisible(splitter_);
    splitter_.onMove = [this](int width) {
        prefs::set("browser.largura", juce::jlimit(180, 640, width));
        resized();
    };
    touchKeys_.onDown = [this](int key, float velocity) { liveNoteOn(kTypingInput, key, velocity, "typing"); };
    touchKeys_.onUp = [this](int key) { liveNoteOff(kTypingInput, key); };
    automationPanel_.setBounds(160, 130, 760, 300);
    samplePanel_.setBounds(180, 150, 720, 360);
    performancePanel_.setBounds(220, 170, 540, 280);
    macrosPanel_.setBounds(300, 200, 420, 170);
    macros_.onCheckpoint = [this] { checkpoint(); };
    macros_.onMacro = [this](int macro, float value) {
        if (project_.applyController(kFirstMacro + macro, value)) controlsMoved();
        else touched();
    };
    analyzerPanel_.setBounds(520, 120, 520, 320);
    touchPanel_.setBounds(160, 420, 760, 200);
    for (auto* panel : panels()) { // soltas da janela principal, elas não estão dentro dela para passar as teclas adiante
        panel->onKey = [this, panel](const juce::KeyPress& key) {
            const juce::ScopedValueSetter<bool> alone(onlyMine_, true);
            if (key != juce::KeyPress::escapeKey) return keyPressed(key);
            releaseTyping();
            panel->setVisible(false);
            return true;
        };
        panel->onKeyState = [this](bool down) { return keyStateChanged(down); };
    }
    selectChannel(project_.currentChannel);
    refreshPatternViews();

    setWantsKeyboardFocus(true);
    setSize(1280, 800);
    setBrowserVisible(true);
    arrangeWindows(0);
    updateTransportButtons();
    addChildComponent(search_);
    addChildComponent(nameBox_);
    addChildComponent(picker_);
    addChildComponent(settings_);
    addChildComponent(knobs_);
    addChildComponent(dialogs_);
    addChildComponent(colours_);
    nameBox_.onClosed = picker_.onClosed = [this] { if (isShowing()) grabKeyboardFocus(); };
    settings_.onClosed = [this] { if (isShowing()) grabKeyboardFocus(); };
    dialogs_.onClosed = [this] { dialogClosed(); };
    colours_.onClosed = [this] {
        if (nameBox().isVisible()) nameBox().resume();
        else if (auto* below = dialogs_.current()) below->grabKeyboardFocus();
        else if (isShowing()) grabKeyboardFocus();
    };
    search_.onClosed = [this] { if (isShowing()) grabKeyboardFocus(); };
    if (const auto saved = juce::StringArray::fromLines(latencyFile().loadFileAsString()); saved.size() >= 2) {
        measuredLatency_ = juce::jlimit(-1, 192000, saved[0].getIntValue());
        measuredOn_ = saved[1];
    }
    {
        std::unique_ptr<juce::XmlElement> saved;
        if (rememberDevices) {
            saved = juce::parseXML(settingsFile("audio.xml"));
            const auto lines = juce::StringArray::fromLines(settingsFile("entrada.txt").loadFileAsString());
            if (!lines.isEmpty()) inputDevice_ = lines[0];
        }
        if (silent::wanted()) { // testes sem som: a única placa é a de mentira
            deviceManager.addAudioDeviceType(std::make_unique<silent::Type>());
            deviceManager.setCurrentAudioDeviceType("Silent", false);
        }
        setAudioChannels(0, 2, saved.get());
        closeInput(); // o microfone nunca abre sozinho, mesmo que tenha ficado ligado da última vez
        deviceSaver_.save = [this] { saveDevices(); };
        deviceManager.addChangeListener(&deviceSaver_);
    }
    deviceManager.addMidiInputDeviceCallback({}, this);
    syncSender_.prefer(prefs::text("midi.porta"));
    syncSender_.setOffset(prefs::number("midi.sincronismo.atraso", 0));
    syncSender_.setRate(prefs::number("midi.sincronismo", 0));
    mpe_ = prefs::flag("midi.mpe");
    connectMidiKeyboards();
    startTimerHz(screenRate());
}

MainComponent::~MainComponent() {
    FineSlider::midiMenu = nullptr;
    FineSlider::grabbed = nullptr;
    palette::choose() = nullptr;
    if (rememberDevices) saveLayout("janelas.ultima");
    settings_.onClosed = dialogs_.onClosed = colours_.onClosed = nullptr;
    colours_.close();
    dialogs_.close();
    settings_.close();
    knobs_.close();
    stopTimer();
    deviceManager.removeMidiInputDeviceCallback({}, this);
    deviceManager.removeChangeListener(&deviceSaver_);
    menuBar_.setModel(nullptr);
    if (audioTake_) finishTake(); // fechar no meio da gravação não a joga fora
    capturePlugins();
    pluginWindows_.clear();
    flushAutosave();
    shutdownAudio();
    engine_.reset(); // os plugins fecham enquanto a biblioteca ainda existe
    makeExternalPlugin = nullptr;
    makeExternalInstrument = nullptr;
}

void MainComponent::connectPlugins() {
    makeExternalPlugin = [this](const PluginSlot& slot) {
        auto effect = plugins_.create(slot);
        if (effect == nullptr) {
            message_ = plugins_.lastError();
            messageUntil_ = juce::Time::getMillisecondCounter() + 8000;
        }
        return effect;
    };
    makeExternalInstrument = [this](const ChannelData& channel) -> std::unique_ptr<zest::Generator> {
        if (channel.plugin.startsWith("midi:")) {
            if (OfflinePlugins::active) return nullptr; // exportar não toca os aparelhos ligados
            if (!syncSender_.startNotes()) {
                message_ = utf8("Nenhuma porta MIDI de saída disponível.");
                messageUntil_ = juce::Time::getMillisecondCounter() + 8000;
            }
            return std::make_unique<MidiOutInstrument>(syncSender_, channel.plugin.substring(5).getIntValue());
        }
        auto instrument = plugins_.createInstrument(channel);
        if (instrument == nullptr) {
            message_ = plugins_.lastError();
            messageUntil_ = juce::Time::getMillisecondCounter() + 8000;
        }
        return instrument;
    };
}

void MainComponent::scanPlugins() {
    backupBeforeRisk();
    juce::MouseCursor::showWaitCursor();
    const int found = plugins_.scan();
    juce::MouseCursor::hideWaitCursor();
    message_ = found == 0 ? utf8("Nenhum plugin VST3 encontrado nas pastas padrão do sistema.")
                          : juce::String(found) + utf8(" plugins VST3 encontrados. Efeitos no mixer, instrumentos no Channel Rack.");
    messageUntil_ = juce::Time::getMillisecondCounter() + 8000;
}

void MainComponent::openPluginWindow(int slotId) {
    for (auto* window : pluginWindows_)
        if (window->slotId == slotId) {
            window->toFront(true);
            return;
        }
    auto instance = plugins_.instanceOf(slotId);
    if (instance == nullptr) {
        message_ = utf8("Esse plugin não está carregado. Confira se ele está instalado.");
        messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
        return;
    }
    auto* window = pluginWindows_.add(new PluginWindow(std::move(instance), slotId));
    // criados fora da lambda: o compilador do Windows se confunde com `this` lá dentro
    const juce::Component::SafePointer<MainComponent> safe(this);
    const juce::Component::SafePointer<PluginWindow> w(window);
    window->onClose = [safe, w] {
        juce::MessageManager::callAsync([safe, w] {
            if (safe == nullptr || w == nullptr) return;
            safe->capturePlugins();
            safe->pluginWindows_.removeObject(w.getComponent());
        });
    };
}

void MainComponent::capturePlugins() {
    if (plugins_.captureState(project_)) touched();
}

void MainComponent::setClickSound(int sound, float volume) {
    project_.clickSound = sound;
    project_.clickVolume = volume;
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setClickSound(sound, volume);
    }
    touched();
}

// ---------------- canais ----------------

void MainComponent::chooseMultisample() {
    const int index = project_.currentChannel;
    chooser_ = std::make_unique<juce::FileChooser>(utf8("Vários arquivos, um por nota"), juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this, index](const juce::FileChooser& chooser) {
                              const auto files = chooser.getResults();
                              if (files.isEmpty() || index >= static_cast<int>(project_.channels.size())) return;
                              auto changed = project_.channels[static_cast<size_t>(index)];
                              const auto result = loadMultisample(files, changed);
                              if (result.wasOk()) {
                                  checkpoint();
                                  project_.channels[static_cast<size_t>(index)] = std::move(changed);
                                  channelListChanged();
                                  sampleEditor_.refresh();
                              }
                              report(result, juce::String(files.size()) + " arquivos juntados");
                          });
}

void MainComponent::loadImpulse(int slotId, const juce::File& file) {
    std::shared_ptr<const zest::SampleData> sound;
    const auto result = loadSample(file, sound);
    if (result.wasOk())
        for (auto& insert : project_.inserts)
            for (auto& slot : insert.slots)
                if (slot.id == slotId && slot.type == zest::EffectType::Convolution) {
                    checkpoint();
                    slot.impulse = sound;
                    slot.impulseName = file.getFileNameWithoutExtension().substring(0, 64);
                    mixerDirty_ = true;
                    mixer_.refresh();
                    touched();
                }
    report(result, "Ambiente carregado: " + file.getFileName());
}

void MainComponent::openMidi(const juce::File& file, bool asked) {
    midi::Song song;
    if (const auto result = midi::read(file, false, song); result.failed()) return report(result, {});
    midi::Pick pick;
    pick.fresh = asked;
    const auto name = file.getFileNameWithoutExtension().substring(0, 64);
    if (!asked && !midi::asks(song, juce::ModifierKeys::getCurrentModifiersRealtime())) return takeMidi(song, pick, name);
    dialogs_.show(makeMidiWindow(song, pick, false, [safe = self_, song, file, name, asked](midi::Pick chosen) mutable {
        if (safe == nullptr) return;
        if (chosen.zero && midi::read(file, true, song).failed()) return;
        const auto go = [safe, song = std::move(song), chosen, name] { if (safe != nullptr) safe->takeMidi(song, chosen, name); };
        if (chosen.fresh && !asked) safe->whenSafe(go);
        else go();
    }));
}

void MainComponent::takeMidi(const midi::Song& song, const midi::Pick& pick, const juce::String& name) {
    Project next = pick.fresh ? Project::blank() : project_;
    int notes = 0, left = 0;
    const auto result = importMidi(next, song, pick, name, &notes, &left);
    if (result.wasOk() && pick.fresh) {
        setPlaying(false);
        currentFile_ = juce::File();
        next.info.started = juce::Time::currentTimeMillis();
        project_ = std::move(next);
        projectReplaced();
        touched();
    } else if (result.wasOk()) {
        checkpoint();
        project_ = std::move(next);
        channelListChanged();
        refreshControls();
    }
    if (result.wasOk()) rack_.showGroup(name);
    auto text = utf8("MIDI importado: ") + juce::String(notes) + utf8(" notas num pattern novo.");
    if (left > 0) text << " " << juce::String(left) << utf8(" não couberam.");
    report(result, text);
}

void MainComponent::chooseMidi() {
    whenSafe([this] {
        chooseFile(utf8("Importar arquivo MIDI"), juce::File(), "*.mid;*.midi", false, [safe = self_](const juce::File& file) { if (safe != nullptr) safe->openMidi(file, true); });
    });
}

/** A Playlist recebe o que é solto nela; em qualquer outro lugar, um áudio vira um canal de sampler. */
void MainComponent::filesDropped(const juce::StringArray& files, int x, int y) {
    if (getComponentAt(x, y) == &playlist_ && playlist_.isInterestedInFileDrag(files)) {
        const auto p = playlist_.getLocalPoint(this, juce::Point<int>(x, y));
        return playlist_.filesDropped(files, p.x, p.y);
    }
    for (const auto& path : files) {
        const juce::File file(path);
        if (file.hasFileExtension("zestproj;zest;json")) return whenSafe([this, file] { openFile(file); });
        else if (file.hasFileExtension("mid;midi")) openMidi(file);
        else importSample(file);
    }
}

/** O envio ao motor acontece no próximo tique, juntando várias mudanças em uma. */
void MainComponent::notesChanged() {
    touched();
    sequenceDirty_ = true;
    rack_.repaint();
    playlist_.refresh(); // os clipes mostram uma miniatura das notas
}

void MainComponent::undoOrRedo(bool redo, int times) {
    if (audioTake_) pause();
    if (!redo && !prefs::flag("desfazer.seguidos", true) && history_.canRedo()) redo = true; // desfazer vai e volta na última mudança
    std::vector<int> ready = armed();
    const int strips = project_.strips;
    if (!(redo ? history_.redo(project_) : history_.undo(project_))) return;
    while (--times > 0 && (redo ? history_.redo(project_) : history_.undo(project_))) {}
    if (project_.strips == strips) // armar um canal não é uma mudança do projeto: continua como estava
        for (int i = 0; i < zest::kStrips; ++i) project_.insert(i).armed = std::find(ready.begin(), ready.end(), i) != ready.end();
    touched();
    refreshControls();
    sendState();
    inputsChanged();
    if (prefs::flag("desfazer.mostrar")) showInBrowser(Browser::Tab::Project, "history");
}

// ---------------- patterns e modo ----------------

void MainComponent::refreshPatternViews() {
    patternBox_.clear(juce::dontSendNotification);
    for (int i = 0; i < patternCount(); ++i)
        patternBox_.addItem(i18n::tr(project_.patterns[static_cast<size_t>(i)].name), i + 1);
    patternBox_.setSelectedId(project_.currentPattern + 1, juce::dontSendNotification);
    refreshBrowser();
    pianoRoll_.refresh();
    rack_.repaint();
    playlist_.refresh();
    performance_.repaint();
}

void MainComponent::selectPattern(int index) {
    if (index < 0 || index >= patternCount() || index == project_.currentPattern) return;
    performance_.clear(); // escolher um pattern na lista sai do modo performance
    project_.currentPattern = index;
    if (prefs::flag("patterns.canal")) { // o primeiro canal que toca alguma coisa nele
        int first = static_cast<int>(project_.channels.size());
        for (const auto& n : project_.pattern().notes) first = juce::jmin(first, n.channel);
        if (first < static_cast<int>(project_.channels.size())) selectChannel(first);
    }
    refreshPatternViews();
    sequenceDirty_ = true;
}

void MainComponent::stepPattern(int delta) {
    const int target = project_.currentPattern + delta;
    if (target >= patternCount()) addPattern(false);
    else selectPattern(target);
}

/** O pattern e a música têm cada um a sua posição: trocar de um para o outro volta ao lugar em que ele estava. */
void MainComponent::setMode(Mode mode) {
    if (mode == mode_) return;
    if (audioTake_) pause();
    stopPerforming();
    placeOf_[static_cast<size_t>(mode_)] = playPosition();
    mode_ = mode;
    if (mode == Mode::Song) performance_.clear();
    patButton_.setToggleState(mode == Mode::Pattern, juce::dontSendNotification);
    songButton_.setToggleState(mode == Mode::Song, juce::dontSendNotification);
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    engine_->seek(placeOf_[static_cast<size_t>(mode)]);
    if (playing_ && mode == Mode::Song && project_.performing && project_.songStart() > 0) { // trocou com a música tocando
        if (engine_->position() < project_.songStart()) engine_->seek(project_.songStart());
        startPerforming();
    }
}

void MainComponent::setPlaying(bool playing) {
    const bool starting = playing && !playing_;
    if (!playing && audioTake_) finishTake();
    if (!playing) stopPerforming();
    if (starting) {
        if (mode_ == Mode::Song && project_.performing) {
            sendSequence(); // o motor só vai até o fim da música que ele conhece
            if (playPosition() < project_.songStart()) seek(project_.songStart()); // antes dele ficam só os clipes de disparar
        }
        const float here = playPosition();
        cuesSeen_ = here;
        if (const auto cue = recordCue(recordMarkers(), here - 0.01f, here); cue && cue->on != record_) record_ = cue->on;
    }
    if (starting && record_) {
        beforeTake_ = std::make_unique<Project>(project_);
        if (startOnInput_ && !waitingInput_ && mode_ == Mode::Pattern && (recordKinds_ & kRecordNotes) != 0) {
            waitingInput_ = true;
            report(juce::Result::ok(), utf8("A música começa com a primeira nota que você tocar."));
            return;
        }
        if ((recordKinds_ & kRecordAudio) != 0 && !startTake()) return;
    }
    waitingInput_ = false;
    if (starting && stepEdit_) setStepEdit(false);
    if (starting) startPerforming();
    playing_ = playing;
    if (!playing && record_ && prefs::flag("gravar.desarma")) record_ = false;
    updateTransportButtons();
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    if (playing) {
        if (growing() || player_.running()) sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence())); // sem repetir, antes de começar
        engine_->play(record_ && (std::exchange(countOnce_, false) || countIn_) ? (prefs::flag("contagem.dois") ? 2 : 1) : 0);
    } else {
        engine_->stop();
        if (prefs::flag("midi.calar", true)) syncSender_.quiet();
        if (keepSeek_) engine_->seek(seekedAt_);
        else if (mode_ == Mode::Song) engine_->seek(project_.songStart()); // o marcador de começo
        sequenceDirty_ = true;
    }
}

// ---------------- modo performance ----------------

void MainComponent::launchPerformance() {
    if (audioTake_) pause();
    if (mode_ != Mode::Pattern) setMode(Mode::Pattern);
    project_.currentPattern = performance_.layers().front(); // o rack e o piano roll mostram o que vai tocar
    refreshPatternViews();
    pendingGrid_ = playing_ ? (launchGrid_ >= 0 ? launchGrid_ : performance_.grid()) : 0.0f;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        switchesWanted_ = engine_->switches() + 1;
        sequenceDirty_ = !engine_->queueSequence(std::make_unique<zest::Sequence>(currentSequence()), pendingGrid_, performance_.legato());
    }
    performance_.setWaiting(playing_);
    wasWaiting_ = true;
    if (!playing_) setPlaying(true);
}

/** Conta as voltas e, na última, marca a troca automática para o fim dela. */
void MainComponent::followPerformance(float step, bool waiting) {
    if (!performance_.active() || !playing_ || mode_ != Mode::Pattern || waiting || wasWaiting_) {
        wasWaiting_ = waiting;
        loops_ = 0;
        lastStep_ = step;
        return;
    }
    if (step < lastStep_) {
        ++loops_;
        if (followSkipped_) loops_ = 0; // o sorteio disse para repetir: conta de novo
        followSkipped_ = false;
    }
    lastStep_ = step;
    const auto follow = performance_.follow();
    const bool stop = follow == Performance::Follow::Stop;
    if (follow == Performance::Follow::Repeat || followSkipped_ || loops_ < performance_.times() - (stop ? 0 : 1)) return;
    const bool happens = juce::Random::getSystemRandom().nextInt(100) < performance_.chance();
    if (stop) {
        loops_ = 0;
        if (happens) setPlaying(false);
    } else if (!happens) {
        followSkipped_ = true;
    } else {
        launchGrid_ = project_.layered(performance_.layers()).length;
        performance_.advance();
        launchGrid_ = -1;
    }
}

/** Para sem voltar ao começo. */
void MainComponent::pause() {
    if (audioTake_) finishTake();
    stopPerforming();
    playing_ = false;
    updateTransportButtons();
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    const float at = std::floor(engine_->position());
    engine_->stop();
    engine_->seek(at);
}

void MainComponent::updateTransportButtons() {
    playButton_.setButtonText(i18n::tr(playing_ ? "Pausar" : "Tocar"));
    playButton_.getProperties().set("icon", playing_ ? "pause" : "play");
    playButton_.repaint();
    recordButton_.setToggleState(record_, juce::dontSendNotification);
    metronomeButton_.setToggleState(metronome_, juce::dontSendNotification);
    typingButton_.setToggleState(typing_, juce::dontSendNotification);
    playButton_.setToggleState(playing_, juce::dontSendNotification);
    precountButton_.setToggleState(countIn_, juce::dontSendNotification);
    loopRecordButton_.setToggleState(loopRecord_, juce::dontSendNotification);
}

/** O botão e a tecla R: ao armar, pergunta o que gravar (até a pessoa pedir para não perguntar mais; com Shift, sempre). */
void MainComponent::pressRecord() {
    toggleRecord();
    if (!record_ || (!prefs::flag("gravar.pergunta", true) && !juce::ModifierKeys::currentModifiers.isShiftDown())) return;
    ask::Box::Shape s;
    s.title = i18n::tr(utf8("Gravação")), s.message = i18n::tr(utf8("O que você quer #?")) + "\n\n" + i18n::tr(utf8("A ajuda (F1) explica cada tipo de gravação.")) + "\n" + i18n::tr(utf8("O botão direito no botão de gravar abre o #."));
    s.names = {i18n::tr("gravar¦verbo"), i18n::tr(utf8("filtro de gravação"))};
    s.lamp = "Não mostrar mais isto", s.stacked = true;
    for (const char* name : {"Áudio, no editor de áudio", "Áudio, na playlist como um clipe de áudio", "Notas e automação", "Tudo¦gravar", "Quero mais ajuda"}) s.buttons.add(i18n::tr(utf8(name)));
    ask::open(s, this, [safe = self_](int choice, ask::Box& box) {
        if (safe == nullptr) return;
        if (choice >= 0 && box.remembered()) prefs::set("gravar.pergunta", false);
        const auto take = [&](int kinds) {
            safe->recordKinds_ = kinds | (safe->recordKinds_ & kRecordClips);
            safe->saveRecordKinds();
        };
        if (choice == 1) take(kRecordAudio);
        else if (choice == 2) take(kRecordNotes | kRecordAutomation);
        else if (choice == 3) take(kRecordNotes | kRecordAutomation | kRecordAudio);
        else if (safe->record_) safe->toggleRecord(); // nos outros, a música não grava
        if (choice == 0) safe->recordNow(OneClick::Editor);
        else if (choice == 1) safe->recordNow(OneClick::Playlist);
        else if (choice == 4) safe->showHelp();
    });
}
void MainComponent::toggleRecord() {
    record_ = !record_;
    sequenceDirty_ = true; // gravando notas, o pattern pode crescer em vez de repetir
    if (record_) {
        if (playing_) beforeTake_ = std::make_unique<Project>(project_);
        else if (prefs::flag("gravar.toca")) setPlaying(true);
        message_ = mode_ == Mode::Pattern ? utf8("Gravação armada: aperte Tocar e toque no teclado. O áudio entra pelos canais armados no mixer.")
                   : playing_             ? utf8("Gravação armada: para gravar áudio, pare e aperte Tocar.")
                                          : utf8("Gravação armada: aperte Tocar. O áudio entra pelos canais armados no mixer.");
        messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
    } else if (audioTake_) {
        finishTake(); // a música continua tocando
    }
    updateTransportButtons();
}

void MainComponent::toggleTyping() {
    typing_ = !typing_;
    prefs::set("teclado.ligado", typing_);
    releaseTypedKeys();
    updateTransportButtons();
}

void MainComponent::toggleMetronome() {
    metronome_ = !metronome_;
    updateTransportButtons();
    const juce::ScopedLock lock(engineLock_);
    if (engine_) engine_->setMetronome(metronome_);
}

/** Liga todo teclado MIDI conectado, inclusive os plugados com o app aberto. */
void MainComponent::connectMidiKeyboards() {
    juce::StringArray names;
    const auto off = juce::StringArray::fromLines(prefs::text("midi.desligados"));
    for (const auto& device : juce::MidiInput::getAvailableDevices()) {
        names.add(device.name);
        if (!midiNames_.contains(device.name) && !off.contains(device.name) && !deviceManager.isMidiInputDeviceEnabled(device.identifier))
            deviceManager.setMidiInputDeviceEnabled(device.identifier, true);
    }
    for (const auto& name : names) // avisa só quando aparece um novo
        if (!midiNames_.contains(name) && !name.containsIgnoreCase("through")) {
            message_ = utf8("Teclado MIDI conectado: ") + name;
            messageUntil_ = juce::Time::getMillisecondCounter() + 4000;
        }
    midiNames_ = names;
}

void MainComponent::learnController(int target) { learnLink({0, target, project_.currentChannel}); }

void MainComponent::learnLink(const MidiLink& link) {
    learning_ = link;
    message_ = utf8("Gire agora o botão do controlador MIDI que você quer usar.");
    messageUntil_ = juce::Time::getMillisecondCounter() + 15000;
}

void MainComponent::controllerMoved(int controller, float value) {
    if (learning_ && !accepting_ && !prefs::flag("midi.aceitar", true)) { // só depois que a pessoa confirma
        const auto link = std::exchange(learning_, std::nullopt);
        ask::confirm("O controle # do aparelho se mexeu. Ligar?", {juce::String(controller)}, nullptr, [this, link, controller, value] {
            learning_ = link;
            const juce::ScopedValueSetter<bool> accepted(accepting_, true);
            controllerMoved(controller, value);
        });
        return;
    }
    if (learning_) {
        checkpoint();
        auto link = *learning_;
        link.controller = controller;
        project_.linkController(link);
        learning_.reset();
        message_ = utf8("Pronto: o botão ") + juce::String(controller) + utf8(" do controlador está ligado.");
        messageUntil_ = juce::Time::getMillisecondCounter() + 5000;
    }
    const bool changed = caught(controller, value) && project_.applyController(controller, value);
    macros_.refresh();
    if (changed) controlsMoved();
}

void MainComponent::controlsMoved() {
    channelsDirty_ = mixerDirty_ = true;
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setTempo(project_.tempo);
    }
    sequenceDirty_ = true; // pitch, swing e automação entram na sequência
    refreshMasterControls();
    mixer_.valuesMoved();
    refreshEffects();
    rack_.refresh();
    refreshChannelWindow();
    touched();
}

void MainComponent::linkMacro(MidiLink link, int macro) {
    checkpoint();
    link.controller = kFirstMacro + macro;
    project_.linkController(link);
    macros_.refresh();
    macrosPanel_.open();
    touched();
}

void MainComponent::handleIncomingMidiMessage(juce::MidiInput* input, const juce::MidiMessage& message) {
    // relógio e timecode chegam o tempo todo: as contas são feitas aqui mesmo
    if (message.isMidiClock()) {
        if (!followClock_) return;
        const double at = message.getTimeStamp() > 0 ? message.getTimeStamp() : juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double bpm = clockIn_.tick(at);
        if (bpm > 0)
            juce::MessageManager::callAsync([safe = self_, bpm] {
                if (safe != nullptr) safe->followTempo(bpm);
            });
        return;
    }
    if (message.isMidiStart() || message.isMidiStop() || message.isMidiContinue()) {
        if (!followClock_) return;
        const bool start = message.isMidiStart(), play = !message.isMidiStop();
        juce::MessageManager::callAsync([safe = self_, start, play] {
            if (safe == nullptr) return;
            if (start) {
                safe->setPlaying(false);
                safe->seek(0);
            }
            safe->setPlaying(play);
        });
        return;
    }
    if (message.isQuarterFrame()) {
        double seconds = 0;
        if (followTimecode_ && timecodeIn_.feed(message.getQuarterFrameSequenceNumber(), message.getQuarterFrameValue(), seconds))
            juce::MessageManager::callAsync([safe = self_, seconds] {
                if (safe != nullptr) safe->followTimecode(seconds);
            });
        return;
    }
    // chega na thread do MIDI; a ordem das mensagens se mantém na thread da tela
    juce::MessageManager::callAsync([safe = self_, message, source = input != nullptr ? input->getName() : juce::String()] {
        if (safe != nullptr) safe->midiReceived(message, source);
    });
}

void MainComponent::followTempo(double bpm) {
    // arredonda para décimos e ignora a tremida normal do relógio
    const float next = juce::jlimit(zest::kMinTempo, zest::kMaxTempo, static_cast<float>(std::round(bpm * 10) / 10));
    if (std::abs(next - project_.tempo) < 0.35f) return;
    project_.tempo = next;
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    tempoChanged();
}

void MainComponent::followTimecode(double seconds) {
    if (!followTimecode_) return;
    lastTimecode_ = juce::jmax<juce::uint32>(1, juce::Time::getMillisecondCounter());
    seconds = juce::jmax(0.0, seconds + prefs::number("midi.externo.atraso", 0) * 0.001);
    if (mode_ != Mode::Song) setSongMode(true);
    const auto target = static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, seconds));
    float now = 0;
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) now = engine_->position();
    }
    // só pula quando se afastou de verdade, para não engasgar
    if (!playing_ || std::abs(now - target) > 2) seek(target);
    if (!playing_) setPlaying(true);
}

void MainComponent::toggleSend(bool clock, bool timecode) {
    if (!syncSender_.enable(clock, timecode)) {
        report(juce::Result::fail(utf8("Nenhuma porta MIDI de saída disponível.")), {});
        return;
    }
    if (clock || timecode) report(juce::Result::ok(), utf8("Enviando pela porta MIDI ") + syncSender_.portName() + ".");
}

void MainComponent::toggleLink() {
    link_.enable(!link_.enabled(), project_.tempo);
    linkTempo_ = project_.tempo;
    linkPlaying_ = link_.playing();
    appWasPlaying_ = playing_;
    if (link_.enabled()) report(juce::Result::ok(), utf8("Ableton Link ligado: o tempo e o play valem para a rede."));
}

/** Leva o que mudou na rede para o app, e o que mudou no app para a rede. */
void MainComponent::pollLink() {
    if (!link_.enabled()) return;
    const double tempo = link_.tempo();
    if (std::abs(tempo - linkTempo_) > 0.01) { // alguém mudou na rede
        linkTempo_ = tempo;
        project_.tempo = juce::jlimit(zest::kMinTempo, zest::kMaxTempo, static_cast<float>(tempo));
        tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
        tempoChanged();
    } else if (std::abs(project_.tempo - linkTempo_) > 0.01) {
        linkTempo_ = project_.tempo;
        link_.setTempo(linkTempo_);
    }
    const bool playing = link_.playing();
    if (playing != linkPlaying_) { // alguém deu play ou stop na rede
        linkPlaying_ = playing;
        if (playing && !playing_) // entra junto, no começo do próximo compasso
            juce::Timer::callAfterDelay(juce::roundToInt(link_.secondsToNextBar() * 1000), [safe = self_] {
                if (safe != nullptr && safe->linkPlaying_ && !safe->playing_) safe->setPlaying(true);
            });
        else if (!playing && playing_)
            setPlaying(false);
    } else if (playing_ != appWasPlaying_ && playing_ != linkPlaying_) { // o play ou stop foi aqui
        linkPlaying_ = playing_;
        link_.setPlaying(playing_);
    }
    appWasPlaying_ = playing_;
}

void MainComponent::midiReceived(const juce::MidiMessage& message, const juce::String& source) {
    // a luz do painel de dicas: laranja para o que o projeto usa, verde para o que ninguém usa
    const auto used = [this, &message] {
        if (!message.isController() || message.getControllerNumber() == 1 || message.getControllerNumber() == 64) return true;
        return std::any_of(project_.midiLinks.begin(), project_.midiLinks.end(), [&message](const MidiLink& link) { return link.controller == message.getControllerNumber(); });
    };
    hintPanel_.blink(juce::Colour(used() ? 0xffffa848 : 0xff8fdc5a));
    midiSeen_ = juce::Time::getMillisecondCounter();
    const int midi = juce::jlimit(1, 16, message.getChannel());
    const int key = message.getNoteNumber();
    if (message.isNoteOnOrOff() && playedReserved(midi, key, message.getFloatVelocity(), message.isNoteOn())) return;
    if (message.isNoteOn()) {
        const int pad = key - Performance::kFirstPadNote;
        if (performance_.padsFromController() && pad >= 0 && pad < static_cast<int>(project_.patterns.size()))
            performance_.press(pad, false);
        else
            liveNoteOn(midi, key, message.getFloatVelocity(), source);
        return;
    }
    if (message.isNoteOff()) {
        liveNoteOff(midi, key, message.getFloatVelocity());
        return;
    }
    const int channel = project_.currentChannel;
    const auto toPlugin = [this, channel, &message] {
        const auto* bytes = message.getRawData();
        engine_->pluginMidi(channel, bytes[0], bytes[1], message.getRawDataSize() > 2 ? bytes[2] : 0);
    };
    if (message.isController()) {
        const int controller = message.getControllerNumber();
        if (controller >= 120) {
            const juce::ScopedLock lock(engineLock_);
            if (engine_) engine_->allNotesOff();
            return;
        }
        const float value = static_cast<float>(message.getControllerValue()) / 127.0f;
        bool linked = learning_.has_value();
        for (const auto& link : project_.midiLinks) linked = linked || link.controller == controller;
        if (!linked) { // pedal e roda de modulação fazem o esperado, a não ser que você os ligue a um botão
            const juce::ScopedLock lock(engineLock_);
            if (engine_) {
                const bool pedal = controller == 64 && prefs::flag("midi.pedal", true); // segura as notas aqui; senão, é do plugin
                if (pedal) engine_->sustainPedal(value >= 0.5f);
                if (controller == 1) engine_->modWheel(value);
                if (!pedal) toPlugin();
            }
        }
        controllerMoved(controller, value);
        return;
    }
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    if (message.isPitchWheel()) {
        const float range = mpe_ && midi != 1 ? 48.0f : 2.0f;
        engine_->pitchBend(static_cast<float>(message.getPitchWheelValue() - 8192) / 8192.0f * range, midi);
        toPlugin();
    } else if (message.isChannelPressure()) {
        engine_->pressure(static_cast<float>(message.getChannelPressureValue()) / 127.0f, -1, midi);
        toPlugin();
    } else if (message.isAftertouch()) {
        engine_->pressure(static_cast<float>(message.getAfterTouchValue()) / 127.0f, project_.soundingKey(key), midi);
        toPlugin();
    }
}

/** Onde uma nota gravada começa: no tempo exato, no encaixe ou no passo mais próximo. */
float MainComponent::recordedStart(float position) const {
    const bool steps = prefs::flag("gravar.passos");
    const float grid = steps ? 1.0f : pianoRoll_.snap();
    float start = steps || prefs::flag("gravar.comeco") ? std::round(position / grid) * grid : position;
    if (!growing() && start >= project_.lengthOf(project_.pattern()) - 0.001f) start = 0; // arredondou para a próxima volta
    return start;
}

void MainComponent::liveNoteOn(int midi, int pressed, float velocity, const juce::String& source, int only) {
    liveNoteOff(midi, pressed);
    if (midi == kTypingInput && player_.running() && typing::kLayouts[static_cast<size_t>(typingLayout_)].scale == typing::Blocks) return playPad(pressed, true);
    if (keyTaker_ && midi != kWindowInput && keyTaker_(pressed, true)) return;
    const int snapped = prefs::number("piano.ajustar.midi", 0); // 1: tudo o que chega entra na escala; 2: só o teclado do computador
    const int key = only >= 0 ? project_.channels[static_cast<size_t>(only)].config.root : snapped == 1 || (snapped == 2 && source == "typing") ? pianoRoll_.inScale(pressed) : pressed;
    HeldNote held;
    held.channels = only >= 0 ? std::vector<int>{only} : playersFor(source);
    const int force = midi > 0 ? prefs::number("midi.velocidade", 1) : 1; // o que a força da tecla controla: nada, a nota, Mod X ou Mod Y
    const float mod = velocity;
    if (force != 1) velocity = 100 / 127.0f;
    if (held.channels.empty()) return; // o canal escolhido só ouve outro teclado
    if (waitingInput_) setPlaying(true); // a primeira nota dá a largada
    held.key = key;
    held.velocity = velocity;
    held.since = juce::Time::getMillisecondCounterHiRes() * 0.001;
    for (const int c : held.channels)
        for (const auto& sound : soundsOf(c, key)) held.sounding.push_back(sound);
    float position = -1;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const auto& s : held.sounding) engine_->noteOn(s.channel, s.key, juce::jmin(1.0f, velocity * s.gain), juce::jmax(1, midi), s.fine);
        if (record_ && playing_ && mode_ == Mode::Pattern && (recordKinds_ & kRecordNotes) != 0 && !engine_->countingIn()) position = engine_->position();
    }
    if (position >= 0) { // grava; o tamanho certo vem quando a tecla for solta
        held.pattern = project_.currentPattern;
        held.pressed = position;
        held.start = recordedStart(position);
        checkpoint();
        for (const int c : held.channels) {
            zest::Note note{held.start, 1, c, key, velocity};
            if (force == 2) note.modX = mod;
            if (force == 3) note.modY = mod;
            if (midi > 0 && project_.channels[static_cast<size_t>(c)].config.midiThrough) note.colour = juce::jlimit(1, 16, midi) - 1;
            project_.pattern().notes.push_back(note);
        }
        pianoRoll_.refresh();
        notesChanged();
    } else if (stepEdit_ && !playing_) {
        writeStep(key, velocity);
    }
    held_[{midi, pressed}] = std::move(held);
    if (midi != kWindowInput) {
        noteHint_ = i18n::tr("Nota ligada: ") + noteName(key) + " / velocity: " + juce::String(juce::roundToInt(velocity * 127));
        noteHintUntil_ = juce::Time::getMillisecondCounter() + 1500;
    }
}

void MainComponent::liveNoteOff(int midi, int key, float release) {
    if (midi == kTypingInput && pads_.held.count(key) != 0) return playPad(key, false);
    const auto found = held_.find({midi, key});
    if (keyTaker_ && midi != kWindowInput) keyTaker_(key, false);
    if (found == held_.end()) return;
    const HeldNote held = std::move(found->second);
    held_.erase(found);
    logNote(held.channels.front(), held.key, held.velocity, juce::Time::getMillisecondCounterHiRes() * 0.001 - held.since);
    if (stepPending_ && held_.empty()) advanceStep(1);
    float position = -1;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const auto& s : held.sounding) engine_->noteOff(s.key, juce::jmax(1, midi));
        if (held.pattern >= 0 && playing_) position = engine_->position();
    }
    if (position < 0 || held.pattern >= static_cast<int>(project_.patterns.size())) return;
    auto& pattern = project_.patterns[static_cast<size_t>(held.pattern)];
    float length = position - held.pressed;
    if (length < 0) length += project_.lengthOf(pattern); // o pattern deu a volta com a tecla apertada
    const float snap = pianoRoll_.snap();
    if (prefs::flag("gravar.passos")) length = 1;
    else if (prefs::flag("gravar.fim")) length = std::round((held.pressed + length) / snap) * snap - held.start;
    else if (!prefs::flag("gravar.duracao", true)) length = held.pressed + length - held.start; // o fim fica onde a tecla foi solta
    length = juce::jmax(prefs::flag("gravar.fim") ? snap : 0.1f, length);
    for (const int c : held.channels)
        for (auto& n : pattern.notes)
            if (n.channel == c && n.key == held.key && std::abs(n.start - held.start) < 0.001f) {
                n.length = length;
                if (release > 0 && prefs::number("midi.soltura", 1) == 1) n.release = release;
                const auto written = n;
                blendNote(written); // muda a lista: sai do laço de dentro
                break;
            }
    pianoRoll_.refresh();
    notesChanged();
}

/** Sem "misturar", a nota gravada apaga as que já estavam naquele pedaço do mesmo canal. */
void MainComponent::blendNote(const zest::Note& note) {
    const auto at = static_cast<size_t>(project_.currentPattern);
    if (blend_ || beforeTake_ == nullptr || at >= beforeTake_->patterns.size()) return;
    const auto& old = beforeTake_->patterns[at].notes;
    const auto same = [](float a, float b) { return std::abs(a - b) < 0.0001f; };
    auto& notes = project_.patterns[at].notes;
    notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const zest::Note& n) {
        if (n.channel != note.channel || n.start >= note.start + note.length || n.start + n.length <= note.start) return false;
        return std::any_of(old.begin(), old.end(), [&](const zest::Note& o) {
            return o.channel == n.channel && o.key == n.key && same(o.start, n.start) && same(o.length, n.length) && same(o.velocity, n.velocity);
        });
    }), notes.end());
}

/** As teclas-nota do computador que já foram soltas param de soar. */
void MainComponent::releaseTypedKeys() {
    for (auto it = heldKeys_.begin(); it != heldKeys_.end();) {
        if (juce::KeyPress::isKeyCurrentlyDown(it->first)) {
            ++it;
            continue;
        }
        const auto notes = std::move(it->second);
        it = heldKeys_.erase(it);
        for (const int key : notes) liveNoteOff(kTypingInput, key);
    }
}
bool MainComponent::keyStateChanged(bool) {
#if JUCE_LINUX
    // no X11, o Alt apertado depois do Shift chega como Meta, e o JUCE não o conta: Shift+Alt+T viraria Shift+T
    constexpr int kExtended = 0x10000000, kAltLeft = 0xe9;
    auto& held = juce::ModifierKeys::currentModifiers;
    held = juce::KeyPress::isKeyCurrentlyDown(kExtended | kAltLeft) ? held.withFlags(juce::ModifierKeys::altModifier) : held.withoutFlags(juce::ModifierKeys::altModifier);
#endif
    releaseTypedKeys();
    return false;
}

void MainComponent::seek(float step) {
    seekedAt_ = step;
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    if (sequenceDirty_ && !performance_.active()) { // o passo pode estar num trecho que o motor ainda não tem
        if (channelsDirty_) channelsDirty_ = !channelSync_.sync(project_, *engine_);
        if (!channelsDirty_) sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    }
    engine_->seek(step);
}

void MainComponent::timerCallback() {
    showInputLevels();
    clearTakes();
    followBrowser();
    if (howl_.takeHowl()) stopHowl();
    syncSender_.state(playing_, project_.tempo, project_.tempoChanges, mode_ == Mode::Song);
    if (int samples = 0; latencyMeter_.finished(samples)) {
        closeInput(); // se ninguém mais precisa dela
        latencyMeasured(samples);
    }
    pollLink();
    releaseTypedKeys();
    refreshSounds();
    if (grabbed_ != nullptr) {
        if (!juce::Component::isMouseButtonDownAnywhere()) grabbed_ = nullptr;
        else if (const auto link = controlOf(*grabbed_).link; link.target >= 0) recordMove(link, project_.valueOf(link).value_or(static_cast<float>(grabbed_->getValue())));
    }
    if (turning_) { // um controle do mixer parado na mão continua sendo gravado
        if (!juce::Component::isMouseButtonDownAnywhere()) turning_.reset();
        else if (const auto now = project_.valueOf(*turning_)) recordMove(*turning_, *now);
    }
    if (lastTimecode_ != 0 && juce::Time::getMillisecondCounter() - lastTimecode_ > 400) { // o timecode parou
        lastTimecode_ = 0;
        setPlaying(false);
    }
    if (autosavedEdits_ != edits_ && juce::Time::getMillisecondCounter() - lastEdit_ > 1000
        && !juce::Component::isMouseButtonDownAnywhere() && autosave_ && autosave_->start(project_, !hasUnsavedChanges()))
        autosavedEdits_ = edits_;
    if (autosave_) {
        const auto error = autosave_->takeError();
        if (error.isNotEmpty()) {
            message_ = utf8("Salvamento automático falhou: ") + error;
            messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
        }
    }
    shareCard();
    countWork();
    if (const auto now = juce::Time::getMillisecondCounter(); now - midiCheck_ >= 3000) {
        midiCheck_ = now;
        connectMidiKeyboards();
        if (settings_.isVisible()) if (auto* window = dynamic_cast<SettingsWindow*>(settings_.current())) window->sheet().sync(); // estado da placa e aparelhos novos
        if (!pluginWindows_.isEmpty()) capturePlugins(); // ajustes feitos nas janelas entram no projeto
    }
    keepBackup();
    if (audioTake_) {
        bool over = false; // não cabe mais, ou trocaram a placa de som no meio
        for (auto& take : takes_) {
            take->recorder.drain();
            over = over || take->recorder.full() || !juce::exactlyEqual(take->recorder.sampleRate(), sampleRate_);
        }
        if (over || takes_.empty()) {
            pause();
        } else {
            const int seconds = static_cast<int>(takes_.front()->recorder.seconds());
            message_ = utf8("● Gravando ") + juce::String(seconds / 60) + ":" + juce::String(seconds % 60).paddedLeft('0', 2)
                       + utf8(" · aperte Parar para terminar");
            messageUntil_ = juce::Time::getMillisecondCounter() + 500;
        }
    }
    float step = 0, heard = 0;
    bool waiting = false, stopped = false;
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) {
            waiting = performance_.active() && engine_->switches() < switchesWanted_;
            engine_->collectGarbage();
            if (channelsDirty_) channelsDirty_ = !channelSync_.sync(project_, *engine_);
            if (sequenceDirty_ && !channelsDirty_) {
                // com uma troca marcada, as edições entram junto com ela, não antes
                auto next = std::make_unique<zest::Sequence>(currentSequence());
                if (waiting ? engine_->queueSequence(std::move(next), pendingGrid_) : engine_->setSequence(std::move(next)))
                    sequenceDirty_ = false;
            }
            if (mixerDirty_) mixerDirty_ = !mixerSync_.sync(project_, *engine_);
            step = heard = engine_->position();
            if (playing_) step = juce::jmax(0.0f, step + static_cast<float>(prefs::number("audio.cursor", 0)) * 0.001f * project_.tempo / 15);
            for (int i = 0; i < zest::kStrips; ++i) levels_[static_cast<size_t>(i)] = engine_->takePeaks(i);
            stopped = engine_->pausedItself() && playing_;
        }
    }
    if (stopped) { // um marcador de pausa: a música fica ali, pronta para seguir
        if (audioTake_) finishTake();
        playing_ = false;
        updateTransportButtons();
    }
    if (playing_) followRecordCues(heard);
    followPerforming(heard);
    mixer_.setLevels(levels_);
    performance_.setWaiting(waiting);
    followPerformance(step, waiting);
    const int current = static_cast<int>(step);
    const bool inPattern = playing_ && mode_ == Mode::Pattern, inSong = mode_ == Mode::Song;
    rack_.setPlayhead(inPattern ? current : -1);
    rack_.setActivity([this](int c) { return engine_ != nullptr && engine_->sounding(c); });
    rackPanel_.setPlaying(inPattern);
    pianoPanel_.setPlaying(inPattern);
    playlistPanel_.setPlaying(playing_ && inSong);
    if (stepEdit_) pianoRoll_.setPlayhead(stepAt_, false);
    else pianoRoll_.setPlayhead(inSong ? arrange::patternStep(project_, project_.currentPattern, step) : step, playing_, inSong);
    playlist_.setPlayhead(inSong ? step : -1.0f, playing_);
    refreshPanels(step);
    updateHint();
    updateToolbar();
}

void MainComponent::openPluginManager() { scanPlugins(); }

/** Quantas vezes por segundo a tela anda. */
int MainComponent::screenRate() {
    static constexpr int kRates[] = {20, 30, 60};
    return kRates[juce::jlimit(0, 2, prefs::number("tela.ritmo", 1))];
}
/** O tempo de trabalho no projeto: só conta com a janela na frente e com alguém mexendo ou ouvindo. */
void MainComponent::countWork() {
    const auto now = juce::Time::getMillisecondCounter();
    const auto since = now - std::exchange(countedAt_, now);
    if (since < 5000 && (playing_ || now - lastEdit_ < 300000) && juce::Process::isForegroundProcess()) project_.info.minutes += since / 60000.0;
}
void MainComponent::refreshAnalyzer() {
    juce::StringArray names;
    for (int i = 1; i <= project_.strips; ++i) names.add(project_.insertName(i));
    analyzer_.setInserts(names);
}

// ---------------- arquivos ----------------

void MainComponent::report(const juce::Result& result, const juce::String& success) {
    message_ = result.wasOk() ? success : result.getErrorMessage();
    if (message_.isNotEmpty()) logbook::add(i18n::tr(message_));
    messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
    if (result.failed()) ask::notice("Zest Studio", i18n::tr(result.getErrorMessage()));
}

void MainComponent::refreshControls() {
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    refreshMasterControls();
    mixer_.refresh();
    automation_.refresh();
    refreshEffects();
    titleMixer();
    rack_.refresh();
    selectChannel(project_.currentChannel);
    refreshPatternViews();
}

void MainComponent::openProject() {
    whenSafe([this] {
        chooseFile("Abrir projeto", currentFile_, "*.zestproj;*.zest;*.json", false, [this](const juce::File& file) { openFile(file); });
    });
}

void MainComponent::openFile(const juce::File& file) {
    if (audioTake_) pause(); // a gravação em andamento fica no projeto atual
    juce::String warning;
    const auto result = project_.load(file, &warning);
    if (result.wasOk()) {
        // projetos da versão web são salvos num arquivo novo, sem mexer no original
        currentFile_ = file.hasFileExtension("zestproj") ? file : juce::File();
        projectReplaced();
        markSaved();
        addRecent(file);
        if (project_.info.showOnOpen) openSettings(SettingsTab::Info);
    }
    report(result, "Aberto: " + file.getFileName() + (warning.isEmpty() ? juce::String() : ". " + warning));
    // o que ficou de fora é importante demais para passar só na barra de dicas
    if (warning.isNotEmpty()) ask::notice("Problemas ao abrir o projeto", i18n::tr(warning));
}

void MainComponent::projectReplaced() {
    history_.clear();
    performance_.clear();
    placeOf_ = {};
    awake_ = false; // o microfone só abre de novo quando a pessoa pedir neste projeto
    takeNames_.clear();
    effectSpots_.clear();
    closeEffectWindows();
    playlist_.startOver();
    mixer_.startOver();
    channelPanel_.setVisible(false);
    refreshControls();
    sendState();
    inputsChanged();
    openOutputs();
}

void MainComponent::refreshMasterControls() {
    masterVolume_.setValue(stripValue(project_.insert(0), zest::kStripVolume).value_or(1.0f), juce::dontSendNotification);
    masterPitch_.setValue(project_.pitch, juce::dontSendNotification);
    masterSwing_.setValue(project_.swing, juce::dontSendNotification);
    for (auto* s : {&masterVolume_, &masterPitch_, &masterSwing_}) s->updateText();
}

// ---------------- novo projeto, salvamento automático e fechamento ----------------

void MainComponent::startNewProject(const juce::String& which) {
    setPlaying(false);
    currentFile_ = juce::File();
    project_ = makeTemplate(which.isEmpty() ? defaultTemplate() : which);
    project_.info.started = juce::Time::currentTimeMillis();
    project_.info.minutes = 0;
    if (!prefs::flag("projeto.emendas", true)) project_.autoCrossfade = false;
    project_.playCut = false; // como no FL, só quando a pessoa liga
    for (auto& insert : project_.inserts) insert.places = juce::jlimit(juce::jmax(1, static_cast<int>(insert.slots.size())), zest::kSlots, prefs::number("mixer.espacos", 10));
    projectReplaced();
    touched();
    savedEdits_ = edits_; // não há nada da pessoa para perder ainda
}

void MainComponent::markSaved() {
    savedEdits_ = edits_;
    if (autosave_) autosave_->write(project_, true);
    autosavedEdits_ = edits_;
}

void MainComponent::enableAutosave(const juce::File& folder) {
    autosave_ = std::make_unique<Autosave>(folder);
    bool matchesSavedFile = false;
    juce::String problem;
    if (autosave_->restore(project_, matchesSavedFile, problem)) {
        projectReplaced();
        if (!matchesSavedFile) touched();
        else savedEdits_ = edits_;
        message_ = utf8("Projeto recuperado de onde você parou.");
        messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
    } else if (problem.isNotEmpty()) {
        report(juce::Result::fail(problem), {});
    }
    autosavedEdits_ = edits_;
    // o que não foi salvo sempre volta; sem nada a perder, começa como a pessoa escolheu
    if (const int start = prefs::number("projeto.inicio", 2); start != 2 && !hasUnsavedChanges()) startNewProject(start == 0 ? "vazio" : "");
}

void MainComponent::flushAutosave() {
    if (!autosave_) return;
    autosave_->wait();
    if (autosavedEdits_ == edits_) return;
    autosavedEdits_ = edits_;
    const auto result = autosave_->write(project_, !hasUnsavedChanges());
    if (result.failed()) {
        message_ = utf8("Salvamento automático falhou: ") + result.getErrorMessage();
        messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
    }
}

void MainComponent::requestClose(std::function<void()> close) {
    releaseTyping(); // um nome ainda sendo digitado também conta como mudança
    flushAutosave();
    whenSafe(std::move(close));
}

void MainComponent::saveTo(const juce::File& file, std::function<void()> then) {
    capturePlugins();
    const auto result = project_.save(file);
    if (result.wasOk()) {
        currentFile_ = file;
        markSaved();
        addRecent(file);
    }
    report(result, "Salvo: " + file.getFileName());
    if (result.wasOk() && then) then();
}

void MainComponent::saveProject(std::function<void()> then, bool asNew) {
    if (!asNew && currentFile_.existsAsFile()) {
        saveTo(currentFile_, std::move(then));
        return;
    }
    const auto name = currentFile_ == juce::File() ? project_.info.title.isNotEmpty() ? project_.info.title : i18n::tr("sem nome") : currentFile_.getFileNameWithoutExtension();
    chooseSave("Salvar projeto", juce::File::createLegalFileName(name) + ".zestproj", "zestproj", [this, then](const juce::File& file) { saveTo(file, then); });
}

bool MainComponent::keyPressed(const juce::KeyPress& pressed) {
    if (typing_)
        if (const auto notes = typedNotes(pressed, typingLayout_, typingRoot_, typingOctave_); !notes.empty()) {
            if (heldKeys_.emplace(pressed.getKeyCode(), notes).second)
                for (const int note : notes) liveNoteOn(kTypingInput, note, 100 / 127.0f, "typing");
            return true;
        }
    if (!onlyMine_ && sendToFront(pressed)) return true; // a janela da frente responde primeiro
    if (keys::run(keys::Place::Global, pressed)) return true;
    // com as trocas da pessoa: as da janela da frente e as gerais
    const auto front = frontPlace();
    const auto key = keys::real(keys::Place::Global, front ? keys::real(*front, pressed) : pressed);
    if (!key.isValid()) return false;
    if (key != pressed && !onlyMine_ && sendToFront(key)) return true;
    const auto mods = key.getModifiers();
    int code = key.getKeyCode();
    if (stepEdit_ && !mods.isAnyModifierKeyDown() && (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)) {
        advanceStep(code == juce::KeyPress::rightKey ? 1 : -1);
        return true;
    }

    using K = juce::KeyPress;
    using M = MainComponent;
    enum { C = 1, S = 2, A = 4 };
    static const struct {
        int key, mods;
        void (*run)(M&);
    } shortcuts[] = {
        // arquivo e edição
        {'O', C, [](M& m) { m.openProject(); }},
        {'S', C, [](M& m) { m.saveProject(); }},
        {'S', C | S, [](M& m) { m.saveProject({}, true); }},
        {'N', C, [](M& m) { m.saveNewVersion(); }},
        {'R', C, [](M& m) { m.exportAs("wav"); }},
        {'R', C | S, [](M& m) { m.exportAs("mp3"); }},
        {'M', C | S, [](M& m) { m.exportAs("mid"); }},
        {'Z', C, [](M& m) { m.undoOrRedo(false); }},
        {'Z', C | A, [](M& m) { m.undoOrRedo(false); }},
        {'Z', C | S, [](M& m) { m.undoOrRedo(true); }},
        {'Y', C, [](M& m) { m.undoOrRedo(true); }},
        // transporte
        {K::spaceKey, 0, [](M& m) { m.setPlaying(!m.playing_); }},
        {K::spaceKey, C, [](M& m) { if (m.playing_) m.pause(); else m.setPlaying(true); }},
        {'L', 0, [](M& m) { m.setMode(m.mode_ == Mode::Pattern ? Mode::Song : Mode::Pattern); }},
        {'R', 0, [](M& m) { m.pressRecord(); }},
        {'H', C, [](M& m) { m.panic(); }},
        {'T', C, [](M& m) { m.toggleTyping(); }},
        {'M', C, [](M& m) { m.toggleMetronome(); }},
        {'P', C, [](M& m) { m.countIn_ = !m.countIn_; m.updateTransportButtons(); }},
        {'I', C, [](M& m) { m.startOnInput_ = !m.startOnInput_; }},
        {'B', C, [](M& m) { m.setBlend(!m.blend_); }},
        {'E', C, [](M& m) { m.setStepEdit(!m.stepEdit_); }},
        {'J', C, [](M& m) { m.toggleMultilink(); }},
        {'G', S | A, [](M&) { prefs::toggle("grupos", true); }},
        {K::numberPadDivide, 0, [](M& m) { m.jumpBars(-1); }},
        {K::numberPadMultiply, 0, [](M& m) { m.jumpBars(1); }},
        {K::numberPadMultiply, A, [](M& m) { m.jumpToMarker(1); }},
        {K::numberPadDivide, A, [](M& m) { m.jumpToMarker(-1); }},
        {K::numberPad0, 0, [](M& m) { m.seek(m.playPosition() + 4); }}, // segurada, anda depressa
        {K::homeKey, 0, [](M& m) { m.seek(0); }},
        {K::rightKey, A, [](M& m) { m.jumpToMarker(1); }},
        {K::leftKey, A, [](M& m) { m.jumpToMarker(-1); }},
        // patterns
        {K::F2Key, 0, [](M& m) { m.renamePattern(); }},
        {K::F4Key, 0, [](M& m) { m.findEmptyPattern(false, true); }},
        {K::F4Key, S, [](M& m) { m.findEmptyPattern(true, true); }},
        {K::F4Key, C, [](M& m) { m.findEmptyPattern(false, false); }},
        {K::numberPadAdd, 0, [](M& m) { m.stepPattern(1); }},
        {K::numberPadSubtract, 0, [](M& m) { m.stepPattern(-1); }},
        {K::insertKey, C | S, [](M& m) { m.insertPattern(); }},
        {'C', C | S, [](M& m) { m.addPattern(true); }},
        {K::deleteKey, C | S, [](M& m) { m.deletePattern(); }},
        {K::upKey, C | S, [](M& m) { m.movePattern(-1); }},
        {K::downKey, C | S, [](M& m) { m.movePattern(1); }},
        {'P', C | S, [](M& m) { m.showInBrowser(Browser::Tab::Project, "patterns"); }},
        // janelas
        {K::F1Key, 0, [](M& m) { m.showHelp(); }},
        {K::F1Key, A, [](M& m) { m.openSearch(); }},
        {'K', C, [](M& m) { m.openSearch(); }},
        {'F', C, [](M& m) { m.findInBrowser(); }},
        {K::F5Key, 0, [](M& m) { m.playlistPanel_.toggle(); }},
        {K::F5Key, C, [](M& m) { m.openTempoTapper(); }},
        {K::F6Key, 0, [](M& m) { m.rackPanel_.toggle(); }},
        {K::F7Key, 0, [](M& m) { m.pianoPanel_.toggle(); }},
        {K::F7Key, A, [](M& m) { m.touchPanel_.toggle(); }},
        {K::F8Key, 0, [](M& m) { m.openPluginPicker(); }},
        {K::F8Key, C, [](M& m) { m.openProjectPicker(); }},
        {K::F8Key, S, [](M& m) { m.showInBrowser(Browser::Tab::Plugins); }},
        {K::F8Key, A, [](M& m) { m.setBrowserVisible(!m.browserVisible()); }},
        {K::F9Key, 0, [](M& m) { m.mixerPanel_.toggle(); }},
        {K::F10Key, 0, [](M& m) { m.openSettings(SettingsTab::Midi); }},
        {K::F11Key, 0, [](M& m) { m.openSettings(SettingsTab::Info); }},
        {K::F11Key, C, [](M& m) { m.toggleToolbar(); }},
        {K::F12Key, 0, [](M& m) { m.closeWindows(true); }},
        {K::F12Key, C, [](M& m) { m.closeWindows(false); }},
        {K::F12Key, A, [](M& m) { m.closePluginWindows(); }},
        {K::F12Key, S, [](M& m) { m.alignChannelEditors(); }},
        {'H', C | S, [](M& m) { m.arrangeWindows(0); }},
        {K::tabKey, 0, [](M& m) { m.nextWindow(); }},
        {K::returnKey, C, [](M& m) { m.playlistPanel_.open(); }},
        {K::returnKey, 0, [](M& m) { if (auto* p = m.frontPanel()) p->setMaximised(!p->isMaximised()); }},
        {K::backspaceKey, 0, [](M& m) { m.flipSnap(); }},
        {K::returnKey, A, [](M& m) { m.maxButton_.onClick(); }},
    };
    if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
    const int held = (mods.isCtrlDown() || mods.isCommandDown() ? C : 0) | (mods.isShiftDown() ? S : 0) | (mods.isAltDown() ? A : 0);
    for (const auto& s : shortcuts)
        if (s.key == code && s.mods == held) {
            s.run(*this);
            return true;
        }
    if (code == K::escapeKey) return closeFrontPanel();
    if (held == A && code >= '0' && code <= '9') { // os projetos recentes
        openRecent(code == '0' ? 9 : code - '1');
        return true;
    }
    for (int n = 1; n <= 9; ++n)
        if (held == 0 && code == K::numberPad0 + n) {
            selectPattern(n - 1);
            return true;
        }
    const auto typed = key.getTextCharacter();
    if (held != C && held != A && (typed == '+' || typed == '=' || typed == '-')) {
        stepPattern(typed == '-' ? -1 : 1);
        return true;
    }
    return false;
}

/** Leva a música ao compasso seguinte ou ao anterior. */
void MainComponent::jumpBars(int direction) {
    const float now = playPosition();
    const float bar = static_cast<float>(mode_ == Mode::Song ? project_.meterAt(now).meter.barSteps() : project_.meterOf(project_.pattern()).barSteps());
    const float start = mode_ == Mode::Song ? project_.barStart(now) : std::floor(now / bar) * bar;
    seek(juce::jmax(0.0f, direction > 0 ? start + bar : now - start > 1 ? start : start - bar));
}

/** Traz para a frente a janela que está mais atrás. */
void MainComponent::nextWindow() {
    for (int i = 0; i < workspace_.getNumChildComponents(); ++i)
        if (auto* panel = dynamic_cast<FloatingPanel*>(workspace_.getChildComponent(i)); panel != nullptr && panel->isVisible()) {
            panel->toFront(false);
            panel->content().grabKeyboardFocus();
            return;
        }
}

void MainComponent::paint(juce::Graphics& g) { paintToolbar(g); }

/** Em cima, a barra; à esquerda, o browser com o divisor que se arrasta; o resto é a área de trabalho. */
void MainComponent::resized() {
    layoutToolbar();
    auto area = getLocalBounds().withTrimmedTop(toolbarHeight_).withTrimmedLeft(kFrame).withTrimmedRight(kFrame).withTrimmedBottom(kFrame);
    if (browserVisible()) {
        const auto& page = browser_.pages()[static_cast<size_t>(browser_.page())];
        const int wanted = page.ownWidth && page.width > 0 ? page.width : prefs::number("browser.largura", 362);
        browser_.setBounds(area.removeFromLeft(browserAway_ ? 0 : juce::jlimit(180, juce::jmax(180, area.getWidth() / 2), wanted)));
        splitter_.setBounds(area.removeFromLeft(8));
    }
    splitter_.setVisible(browserVisible());
    workspace_.setBounds(area);
    squeezePanels();
    search_.setBounds(getLocalBounds().withSizeKeepingCentre(juce::jmin(560, getWidth() - 40), 420).withY(toolbarHeight_ + 2));
    picker_.setBounds(getLocalBounds());
    settings_.setBounds(getLocalBounds());
    knobs_.setBounds(getLocalBounds());
    dialogs_.setBounds(getLocalBounds());
    colours_.setBounds(getLocalBounds());
    repaint();
}

// ---------------- menus, ajuda, browser e dicas ----------------

void MainComponent::showHelp() {
    if (help_ != nullptr) return help_->toFront(true);
    ShortcutHome home;
    home.open = [this](const juce::String& title, const juce::File& start, const juce::String& types, std::function<void(const juce::File&)> done) { chooseFile(title, start, types, false, std::move(done)); };
    home.save = [this](const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)> done) { chooseSave(title, name, extension, std::move(done)); };
    help_ = &dialogs_.show(makeShortcutWindow(std::move(home)));
}

void MainComponent::setBrowserVisible(bool visible) {
    if (visible == browser_.isVisible()) return;
    browser_.setVisible(visible);
    resized();
    updateToolbar();
    if (visible) {
        squeezePanels();
    } else { // devolve o tamanho a quem o usuário não mexeu
        for (const auto& s : squeezed_)
            if (!s.first->isMaximised() && s.first->getBounds() == s.second.second) s.first->setBounds(s.second.first);
        squeezed_.clear();
    }
}

/** Encolhe as janelas que ficaram passando da borda direita, lembrando como eram. */
void MainComponent::squeezePanels() {
    const int width = workspace_.getWidth();
    if (width <= 0) return;
    for (auto* panel : panels()) {
        const auto before = panel->getBounds();
        if (before.isEmpty() || panel->detached() || panel->isMaximised() || before.getRight() <= width) continue;
        auto after = before.withWidth(juce::jmin(before.getWidth(), width - 8));
        after.setX(juce::jmax(0, juce::jmin(after.getX(), width - after.getWidth())));
        panel->setBounds(after);
        bool known = false;
        for (auto& s : squeezed_)
            if (s.first == panel) {
                s.second.second = after;
                known = true;
            }
        if (!known) squeezed_.push_back({panel, {before, after}});
    }
}

/** Esc fecha a janela interna que está na frente. */
bool MainComponent::closeFrontPanel() {
    for (int i = workspace_.getNumChildComponents() - 1; i >= 0; --i) {
        auto* panel = dynamic_cast<FloatingPanel*>(workspace_.getChildComponent(i));
        if (panel == nullptr || !panel->isVisible()) continue;
        releaseTyping();
        panel->setVisible(false);
        if (isShowing()) grabKeyboardFocus();
        return true;
    }
    return false;
}
