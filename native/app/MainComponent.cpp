#include "MainComponent.hpp"
#include "SilentAudio.hpp"
#include "I18n.hpp"
#include "Typing.hpp"

using theme::utf8;

MainComponent::MainComponent() {
    self_ = this;
    follow_ = prefs::flag("seguir");
    keepSeek_ = prefs::flag("lembrarPosicao");
    loopRecord_ = prefs::flag("gravar.volta");
    typingRoot_ = prefs::number("teclado.nota");
    typingOctave_ = juce::jlimit(0, 8, prefs::number("teclado.oitava", 4));
    typingLayout_ = juce::jlimit(0, static_cast<int>(typing::kLayouts.size()) - 1, prefs::number("teclado.disposicao"));
    snap::main() = static_cast<snap::Kind>(juce::jlimit<int>(snap::Line, snap::Bar, prefs::number("encaixe", snap::Line)));
    buildToolbar();
    addChildComponent(browserScroll_);
    browser_.onPattern = [this](int i) { selectPattern(i); };
    browser_.onAddInstrument = [this](zest::Instrument type) {
        const auto before = project_.channels.size();
        addChannel(type);
        if (project_.channels.size() > before)
            preview(project_.currentChannel,
                    defaultKey(project_.channels[static_cast<size_t>(project_.currentChannel)].config));
    };
    browser_.onAddEffect = [this](zest::EffectType type) { addEffect(type); };
    browser_.onPreviewChannel = [this](int c) { preview(c, defaultKey(project_.channels[static_cast<size_t>(c)].config)); };
    browser_.onImport = [this] { chooseSample(); };
    mixer_.onLoadImpulse = [this](int id) {
        chooseFile(utf8("Ambiente do reverb"), {}, "*.wav;*.aif;*.aiff;*.flac;*.ogg", false, [this, id](const juce::File& file) { loadImpulse(id, file); });
    };
    browser_.library().open(
        juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio/biblioteca.json"));
    browser_.onAuditionFile = [this](const juce::File& file) { auditionFile(file); };
    browser_.onImportFile = [this](const juce::File& file) {
        {
            const juce::ScopedLock lock(engineLock_);
            if (engine_) engine_->audition(nullptr);
        }
        importSample(file);
    };
    browser_.onChooseFolder = [this] {
        chooseFile(utf8("Sua pasta de áudios"), browser_.library().folder(), "", true, [this](const juce::File& folder) {
            browser_.library().setFolder(folder);
            browser_.refresh();
        });
    };
    browser_.refresh();
    FineSlider::midiMenu = [this](juce::Slider& slider) { showKnobMenu(slider); };
    FineSlider::grabbed = [this](juce::Slider& slider) { knobGrabbed(slider); };
    palette::choose() = [this](juce::Colour now, juce::Component* near, std::function<void(juce::Colour)> set) { chooseColour(now, near, std::move(set)); };
    tagMidi(masterVolume_, MidiLink::MasterVolume);
    tagMidi(masterPitch_, MidiLink::MasterPitch);
    tagMidi(masterSwing_, MidiLink::MasterSwing);
    tagMidi(tempoSlider_, MidiLink::Tempo);
    masterVolume_.setRange(0.0, kMaxVolume, 0.01);
    masterVolume_.textFromValueFunction = [](double v) { return "Volume " + juce::String(juce::roundToInt(v * 100)) + "%"; };
    masterVolume_.setDoubleClickReturnValue(true, 1.0);
    masterPitch_.setRange(-12, 12, 1);
    masterPitch_.textFromValueFunction = [](double v) { return "Pitch " + juce::String(juce::roundToInt(v)); };
    masterPitch_.setDoubleClickReturnValue(true, 0);
    masterSwing_.setRange(0.0, 1.0, 0.01);
    masterSwing_.textFromValueFunction = [](double v) { return "Swing " + juce::String(juce::roundToInt(v * 100)) + "%"; };
    masterSwing_.setDoubleClickReturnValue(true, 0);
    masterVolume_.onValueChange = [this] {
        project_.inserts[0].volume = static_cast<float>(masterVolume_.getValue());
        mixerDirty_ = true;
        mixer_.refresh();
        automation_.refresh();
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

    rack_.onCheckpoint = [this] { checkpoint(); };
    rack_.onNotesChanged = [this] { pianoRoll_.refresh(); notesChanged(); };
    rack_.onChannelsChanged = [this] { channelsDirty_ = true; touched(); };
    rack_.onOpenSettings = [this](int c) { openChannelSettings(c); };
    rack_.onAddChannel = [this](zest::Instrument type) { addChannel(type); };
    channelSettings_.onCheckpoint = [this] { checkpoint(); };
    channelSettings_.onChanged = [this] {
        channelsDirty_ = true;
        touched();
        channelPanel_.setTitle(utf8("Canal — ") + project_.channels[static_cast<size_t>(project_.currentChannel)].name);
        refreshBrowser();
        rack_.repaint();
        pianoRoll_.repaint();
    };
    channelSettings_.onPreview = [this] {
        preview(project_.currentChannel, defaultKey(project_.channels[static_cast<size_t>(project_.currentChannel)].config));
    };
    channelSettings_.onDelete = [this] { deleteChannel(project_.currentChannel); };
    channelSettings_.onDoneTyping = [this] { if (isShowing()) grabKeyboardFocus(); };
    rack_.onSelect = [this](int c) { selectChannel(c); };
    rack_.onOpenPianoRoll = [this](int c) { openPianoRoll(c); };
    rack_.onPreview = [this](int c) { preview(c, defaultKey(project_.channels[static_cast<size_t>(c)].config)); };
    pianoRoll_.onCheckpoint = [this] { checkpoint(); };
    pianoRoll_.onNotesChanged = [this] { notesChanged(); };
    pianoRoll_.onPreview = [this](int c, int key) { preview(c, key); };
    pianoRoll_.onSeek = [this](float step) { if (mode_ == Mode::Pattern) seek(step); };
    playlist_.onCheckpoint = [this] { checkpoint(); };
    playlist_.onChanged = [this] { sequenceDirty_ = true; touched(); };
    pianoRoll_.typingActive = [this] { return typing_; };
    playlist_.onPatternSelected = [this](int i) { selectPattern(i); };
    playlist_.onSeek = [this](float step) { if (mode_ == Mode::Song) seek(step); };
    analyzer_.onSource = [this](int insert) {
        const juce::ScopedLock lock(engineLock_);
        analyzed_ = insert;
        if (engine_) engine_->setTap(&analyzer_, insert == 0 ? -1 : insert);
    };
    analyzer_.getEq = [this] {
        const auto& m = project_.inserts[static_cast<size_t>(juce::jlimit(0, zest::kInserts - 1, analyzer_.source()))];
        return std::array<float, 3>{m.low, m.mid, m.high};
    };
    analyzer_.onEqStart = [this] { checkpoint(); };
    analyzer_.onEq = [this](int band, float db) {
        auto& m = project_.inserts[static_cast<size_t>(juce::jlimit(0, zest::kInserts - 1, analyzer_.source()))];
        (band == 0 ? m.low : band == 1 ? m.mid : m.high) = db;
        mixerDirty_ = true;
        mixer_.refresh();
        touched();
    };
    mixer_.onShowEq = [this](int insert) {
        refreshAnalyzer();
        analyzer_.choose(insert);
        analyzerPanel_.open();
    };
    playlist_.onClipMenu = [this](size_t clip) { showClipMenu(clip); };
    playlist_.onTrackMenu = [this](int track) { showTrackMenu(track); };
    playlist_.onRulerMenu = [this](float step) { showRulerMenu(step); };
    playlist_.onLoopMarked = [this] {
        if (mode_ == Mode::Pattern) report(juce::Result::ok(), utf8("Trecho marcado. A repetição vale no modo SONG."));
    };
    sampleEditor_.onCheckpoint = [this] { checkpoint(); };
    sampleEditor_.onSettings = [this] {
        channelsDirty_ = true;
        touched();
        channelSettings_.refresh();
    };
    sampleEditor_.onChanged = [this](int channel, double before) { sampleChanged(channel, before); };
    sampleEditor_.onMultisample = [this] { chooseMultisample(); };
    sampleEditor_.onPreview = [this] {
        preview(project_.currentChannel, defaultKey(project_.channels[static_cast<size_t>(project_.currentChannel)].config));
    };
    channelSettings_.onEditSample = [this] { openSampleEditor(); };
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
    mixer_.onCheckpoint = [this] { checkpoint(); };
    mixer_.onToggleMonitor = [this] { setMonitoring(!monitor_); };
    mixer_.inputs = inputControl();
    mixer_.onInput = [this](int insert, const juce::String& name) { chooseInput(name, insert); };
    mixer_.refresh();
    mixer_.isMonitoring = [this] { return monitor_.load(); };
    mixer_.onChanged = [this] {
        mixerDirty_ = true;
        // a automação guarda o valor de repouso dos controles, e os nomes aparecem na lista dela
        if (!project_.automation.empty()) sequenceDirty_ = true;
        automation_.refresh();
        refreshMasterControls();
        touched();
    };
    mixer_.onDoneTyping = [this] { if (isShowing()) grabKeyboardFocus(); };
    connectPlugins();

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
    touchKeys_.onDown = [this](int key, float velocity) { liveNoteOn(kTypingInput, key, velocity); };
    touchKeys_.onUp = [this](int key) { liveNoteOff(kTypingInput, key); };
    pianoPanel_.setTools(pianoRoll_.toolbar());
    channelPanel_.setBounds(720, 10, 370, 480);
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
    addChildComponent(dialogs_);
    nameBox_.onClosed = picker_.onClosed = [this] { if (isShowing()) grabKeyboardFocus(); };
    dialogs_.onClosed = [this] { dialogClosed(); };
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
            if (lines.size() >= 2) {
                inputDevice_ = lines[0];
                inputMode_ = juce::jlimit(0, 2, lines[1].getIntValue());
            }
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
    connectMidiKeyboards();
    startTimerHz(30);
}

MainComponent::~MainComponent() {
    FineSlider::midiMenu = nullptr;
    FineSlider::grabbed = nullptr;
    palette::choose() = nullptr;
    if (rememberDevices) saveLayout("janelas.ultima");
    dialogs_.onClosed = nullptr;
    dialogs_.close();
    stopTimer();
    deviceManager.removeMidiInputDeviceCallback({}, this);
    deviceManager.removeChangeListener(&deviceSaver_);
    menuBar_.setModel(nullptr);
    delete help_.getComponent();
    if (audioTake_) finishTake(); // fechar no meio da gravação não a joga fora
    capturePlugins();
    pluginWindows_.clear();
    flushAutosave();
    delete settings_.getComponent();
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
    rack_.externalInstruments = [this] { return plugins_.instrumentNames(); };
    rack_.onAddPlugin = [this](int index) { addPluginChannel(index); };
    rack_.onScanPlugins = [this] { scanPlugins(); };
    rack_.onAddMicrophone = [this] { addMicrophone(); };
    rack_.onStopMicrophone = [this] { chooseInput({}, 0); };
    rack_.onMidiKeyboard = [this] { showMidiSettings(); };
    rack_.fillAddList();
    channelSettings_.onOpenPlugin = [this] {
        openPluginWindow(PluginLibrary::channelKey(project_.channels[static_cast<size_t>(project_.currentChannel)]));
    };
    mixer_.externalPlugins = [this] { return plugins_.names(); };
    mixer_.externalSlot = [this](int index) { return plugins_.slotFor(index); };
    mixer_.onScanPlugins = [this] { scanPlugins(); };
    mixer_.onOpenPlugin = [this](int id) { openPluginWindow(id); };
    mixer_.onCapturePlugins = [this] { capturePlugins(); };
    mixer_.fillAddList();
}

void MainComponent::scanPlugins() {
    juce::MouseCursor::showWaitCursor();
    const int found = plugins_.scan();
    juce::MouseCursor::hideWaitCursor();
    mixer_.fillAddList();
    rack_.fillAddList();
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

void MainComponent::prepareToPlay(int blockSize, double sampleRate) {
    // O JUCE chama isto com o callback de áudio parado.
    const juce::ScopedLock lock(engineLock_);
    const auto room = static_cast<size_t>(juce::jmax(8192, blockSize * 2));
    inputL_.assign(room, 0.0f);
    inputR_.assign(room, 0.0f);
    auto* device = deviceManager.getCurrentAudioDevice();
    inputChannels_ = device != nullptr ? device->getActiveInputChannels().countNumberOfSetBits() : 0;
    if (engine_ && juce::exactlyEqual(sampleRate, sampleRate_)) return;
    // plugins VST3 só podem ser abertos na thread da interface
    const bool onInterface = juce::MessageManager::existsAndIsCurrentThread();
    if (onInterface && engine_) capturePlugins();
    if (!onInterface && engine_) { // e só fechados nela: o motor antigo é destruído lá
        std::shared_ptr<zest::Engine> old(std::move(engine_));
        juce::MessageManager::callAsync([old] {});
    }
    sampleRate_ = sampleRate;
    analyzer_.setSampleRate(sampleRate);
    audioLog_.prepare(prefs::flag("registro.audio", true), prefs::number("registro.minutos", 1), sampleRate);
    engine_ = std::make_unique<zest::Engine>(static_cast<float>(sampleRate));
    mixerSync_.reset();
    channelSync_.reset();
    engine_->setMetronome(metronome_);
    engine_->setTap(&analyzer_, analyzed_ == 0 ? -1 : analyzed_.load());
    engine_->setClickSound(project_.clickSound, project_.clickVolume);
    if (onInterface) sendState();
    else juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainComponent>(this)] {
        if (safe != nullptr) safe->sendState();
    });
}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& info) {
    auto& buffer = *info.buffer;
    if (!engine_ || buffer.getNumChannels() == 0) {
        info.clearActiveBufferRegion();
        return;
    }
    // gravando: copia a entrada antes que o motor escreva a música por cima
    const int frames = info.numSamples;
    if (latencyMeter_.running()) { // medindo o atraso: só o estalo sai
        const float* in = inputChannels_.load() > 0 ? buffer.getReadPointer(0, info.startSample) : nullptr;
        std::array<float, 256> click{};
        for (int done = 0; done < frames; done += static_cast<int>(click.size())) {
            const int n = juce::jmin(static_cast<int>(click.size()), frames - done);
            latencyMeter_.process(in != nullptr ? in + done : nullptr, click.data(), n);
            // a entrada deste pedaço já foi lida: agora a saída pode ir por cima
            for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.copyFrom(c, info.startSample + done, click.data(), n);
        }
        return;
    }
    const bool taking = recorder_.active() && frames <= static_cast<int>(inputL_.size());
    const bool listening = monitor_ && frames <= static_cast<int>(inputL_.size());
    const bool metering = inputChannels_.load() > 0 && frames <= static_cast<int>(inputL_.size());
    const int through = listening ? liveInsert_.load() : -1; // ouvindo pelos efeitos do canal armado
    if (taking || listening || metering) {
        const int inputs = testInput_ ? 0 : inputChannels_.load();
        if (testInput_) {
            for (int i = 0; i < frames; ++i, testPhase_ += 440.0 / sampleRate_)
                inputL_[static_cast<size_t>(i)] = 0.25f * static_cast<float>(std::sin(testPhase_ * juce::MathConstants<double>::twoPi));
            std::copy_n(inputL_.begin(), frames, inputR_.begin());
        } else if (inputs > 0) {
            const bool two = inputs > 1 && buffer.getNumChannels() > 1;
            const int mode = inputMode_.load();
            std::copy_n(buffer.getReadPointer(two && mode == 2 ? 1 : 0, info.startSample), frames, inputL_.begin());
            std::copy_n(buffer.getReadPointer(two && mode != 1 ? 1 : 0, info.startSample), frames, inputR_.begin());
            float peak = inputPeak_.load();
            for (int i = 0; i < frames; ++i)
                peak = juce::jmax(peak, std::abs(inputL_[static_cast<size_t>(i)]), std::abs(inputR_[static_cast<size_t>(i)]));
            inputPeak_ = peak;
        } else {
            std::fill_n(inputL_.begin(), frames, 0.0f);
            std::fill_n(inputR_.begin(), frames, 0.0f);
        }
    }
    auto keep = [&](int from) { // só o que chegou com a música andando
        if (freeTake_) from = 0; // gravando sem a música
        if (taking && from < frames) recorder_.push(inputL_.data() + from, inputR_.data() + from, frames - from);
    };
    syncSender_.heard(engine_->position()); // a posição no começo deste bloco
    if (buffer.getNumChannels() >= 2) {
        if (through > 0) engine_->setInput(inputL_.data(), inputR_.data(), through);
        engine_->process(buffer.getWritePointer(0, info.startSample), buffer.getWritePointer(1, info.startSample),
                         info.numSamples);
        for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear(c, info.startSample, info.numSamples);
        keep(engine_->songFrom());
        if (listening && through <= 0) {
            buffer.addFrom(0, info.startSample, inputL_.data(), frames);
            buffer.addFrom(1, info.startSample, inputR_.data(), frames);
        }
        if (hushed_)
            for (int c = 0; c < 2; ++c) buffer.clear(c, info.startSample, frames);
        feed_.push(buffer.getReadPointer(0, info.startSample), buffer.getReadPointer(1, info.startSample), frames);
        audioLog_.push(buffer.getReadPointer(0, info.startSample), buffer.getReadPointer(1, info.startSample), frames);
        if (analyzed_ == 0) // os outros inserts chegam direto do motor
            analyzer_.push(buffer.getReadPointer(0, info.startSample), buffer.getReadPointer(1, info.startSample), frames);
        return;
    }
    // saída mono: mistura os dois lados
    float* out = buffer.getWritePointer(0, info.startSample);
    int from = frames;
    for (int done = 0; done < info.numSamples;) {
        const int n = juce::jmin(static_cast<int>(spare_.size()), info.numSamples - done);
        if (through > 0) engine_->setInput(inputL_.data() + done, inputR_.data() + done, through);
        engine_->process(out + done, spare_.data(), n);
        if (from == frames && engine_->songFrom() < n) from = done + engine_->songFrom();
        for (int i = 0; i < n; ++i) out[done + i] = 0.5f * (out[done + i] + spare_[static_cast<size_t>(i)]);
        done += n;
    }
    keep(from);
    if (listening && through <= 0)
        for (int i = 0; i < frames; ++i) out[i] += 0.5f * (inputL_[static_cast<size_t>(i)] + inputR_[static_cast<size_t>(i)]);
    if (hushed_) std::fill_n(out, frames, 0.0f);
    feed_.push(out, out, frames);
    audioLog_.push(out, out, frames);
    if (analyzed_ == 0) analyzer_.push(out, out, frames);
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

/** Envia o projeto para o motor. */
void MainComponent::sendState() {
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    channelsDirty_ = !channelSync_.sync(project_, *engine_);
    engine_->setTempo(project_.tempo);
    engine_->setClickSound(project_.clickSound, project_.clickVolume);
    switchesWanted_ = 0; // motor novo: nenhuma troca esperando
    sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    mixerDirty_ = !mixerSync_.sync(project_, *engine_);
    if (playing_) engine_->play();
}

// ---------------- canais ----------------

void MainComponent::channelListChanged() {
    channelsDirty_ = sequenceDirty_ = true;
    refreshControls();
}

void MainComponent::addChannel(zest::Instrument type) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) return;
    checkpoint();
    rack::add(project_, type);
    channelListChanged();
}

void MainComponent::addPluginChannel(int index) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) return;
    checkpoint();
    rack::add(project_, zest::Instrument::External);
    plugins_.fillChannel(project_.channels.back(), index);
    channelListChanged();
}

void MainComponent::addMidiChannel(int midiChannel) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) return;
    checkpoint();
    rack::add(project_, zest::Instrument::External);
    auto& channel = project_.channels.back();
    channel.plugin = "midi:" + juce::String(midiChannel);
    channel.pluginName = utf8("Saída MIDI ") + juce::String(midiChannel);
    channel.name = channel.pluginName;
    channelListChanged();
}

/** Pista de instrumento: cria o canal, um pattern só dele e o bloco na pista. */
void MainComponent::addInstrumentTrack(int track, zest::Instrument type) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels || project_.patterns.size() >= 999) return;
    checkpoint();
    rack::add(project_, type);
    const auto name = instrumentName(type);
    project_.channels.back().name = name;
    Pattern pattern;
    pattern.name = name;
    project_.patterns.push_back(pattern);
    project_.currentPattern = static_cast<int>(project_.patterns.size()) - 1;
    project_.tracks[static_cast<size_t>(track)].name = name;
    float end = 0; // depois do que a pista já tem
    for (const auto& c : project_.clips)
        if (c.track == track) end = juce::jmax(end, c.start + project_.clipLength(c));
    project_.clips.push_back({project_.currentPattern, track, end, static_cast<float>(project_.barSteps())});
    channelListChanged();
    selectPattern(project_.currentPattern);
    playlist_.refresh();
    pianoPanel_.open();
    sequenceDirty_ = true;
}

void MainComponent::showTrackMenu(int track) {
    juce::PopupMenu menu;
    const juce::Component::SafePointer<MainComponent> self(this);
    const auto edit = [self](auto change) {
        if (self == nullptr) return;
        self->checkpoint();
        change(self->project_);
        self->playlist_.repaint();
        self->sequenceDirty_ = true;
        self->touched();
    };
    const auto t = static_cast<size_t>(track);
    menu.addSectionHeader(i18n::tr(project_.trackName(track)));
    menu.addItem(i18n::tr(utf8("Renomear…")), [self, track] { if (self != nullptr) self->askTrackName(track); });
    juce::PopupMenu colours;
    const char* const colourNames[] = {"Laranja", "Verde", "Azul", "Rosa", "Roxo", "Amarelo", "Turquesa", "Vermelho"};
    for (int i = 0; i < 8; ++i)
        colours.addItem(i18n::tr(colourNames[i]), [edit, t, i] { edit([&](Project& p) { p.tracks[t].colour = kChannelColours[i]; }); });
    colours.addItem(i18n::tr("Sem cor"), [edit, t] { edit([&](Project& p) { p.tracks[t].colour = 0; }); });
    menu.addSubMenu(i18n::tr("Cor"), colours);
    menu.addItem(i18n::tr(utf8("Solo (tocar só esta)")), true, project_.soloTrack == track, [self, track] {
        if (self == nullptr) return;
        self->project_.soloTrack = self->project_.soloTrack == track ? -1 : track;
        self->playlist_.repaint();
        self->sequenceDirty_ = true;
    });
    menu.addItem(i18n::tr(utf8("Juntar ao grupo da pista de cima")), track > 0, project_.tracks[t].grouped,
                 [edit, t] { edit([&](Project& p) { p.tracks[t].grouped = !p.tracks[t].grouped; }); });
    juce::PopupMenu instruments;
    for (const auto type : {zest::Instrument::Synth, zest::Instrument::FM, zest::Instrument::Pluck, zest::Instrument::Bass808,
                            zest::Instrument::Organ, zest::Instrument::Grand, zest::Instrument::Kick, zest::Instrument::Snare, zest::Instrument::Hat})
        instruments.addItem(i18n::tr(instrumentName(type)), [self, track, type] { if (self != nullptr) self->addInstrumentTrack(track, type); });
    menu.addSubMenu(i18n::tr("Novo instrumento nesta pista"), instruments);
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

void MainComponent::askTrackName(int track) {
    auto* window = new juce::AlertWindow(i18n::tr("Pista"), i18n::tr("Nome desta pista:"), juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("name", project_.tracks[static_cast<size_t>(track)].name);
    window->addButton(i18n::tr("OK"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton(i18n::tr("Cancelar"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
    const juce::Component::SafePointer<MainComponent> self(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([self, window, track](int result) {
        if (self == nullptr || result != 1) return;
        self->checkpoint();
        self->project_.tracks[static_cast<size_t>(track)].name = window->getTextEditorContents("name").trim().substring(0, 32);
        self->playlist_.repaint();
        self->touched();
    }), true);
}

void MainComponent::deleteChannel(int index) {
    if (project_.channels.size() <= 1) return;
    capturePlugins(); // os canais depois deste são reabertos com os ajustes atuais
    checkpoint();
    // os instrumentos depois deste também são reabertos: as janelas antigas não mandariam mais no som
    for (int i = pluginWindows_.size(); --i >= 0;)
        if (pluginWindows_[i]->slotId < 0) pluginWindows_.remove(i);
    rack::remove(project_, index);
    channelPanel_.setVisible(false);
    channelListChanged();
}

/** O áudio de um canal foi editado: os blocos dele na Playlist se ajustam à nova duração. */
void MainComponent::sampleChanged(int channel, double before) {
    const double after = secondsOf(*project_.channels[static_cast<size_t>(channel)].sample);
    for (auto& clip : project_.clips) {
        if (clip.channel != channel) continue;
        const bool wholeFile = clip.offset < 0.001 && std::abs(clip.duration - before) < 0.001;
        clip.offset = juce::jlimit(0.0, juce::jmax(0.0, after - 0.01), clip.offset);
        clip.duration = wholeFile ? after : juce::jmin(clip.duration, after - clip.offset);
        clip.fadeIn = juce::jmin(clip.fadeIn, clip.duration);
        clip.fadeOut = juce::jmin(clip.fadeOut, clip.duration - clip.fadeIn);
    }
    channelsDirty_ = sequenceDirty_ = true;
    touched();
    playlist_.repaint();
}

void MainComponent::importSample(const juce::File& file) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) {
        reportFull();
        return;
    }
    std::shared_ptr<const zest::SampleData> sample;
    const auto result = loadSample(file, sample);
    if (result.wasOk()) {
        checkpoint();
        rack::add(project_, zest::Instrument::Sampler);
        auto& channel = project_.channels.back();
        channel.name = file.getFileNameWithoutExtension().substring(0, 64);
        channel.sample = sample;
        channel.sampleName = file.getFileName();
        channelListChanged();
    }
    report(result, "Sample importado: " + file.getFileName());
}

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

void MainComponent::auditionFile(const juce::File& file) {
    std::shared_ptr<const zest::SampleData> sound;
    if (const auto result = loadSample(file, sound); result.failed()) {
        report(result, {});
        return;
    }
    // um loop (de um compasso para cima) toca esticado até o andamento da música
    const double seconds = secondsOf(*sound);
    if (seconds >= 1) {
        const float own = arrange::guessTempo(seconds, 4, project_.tempo);
        const double ratio = own / project_.tempo;
        if (ratio > 0.75 && ratio < 1.35)
            sound = std::make_shared<const zest::SampleData>(sample::stretch(*sound, ratio));
    }
    const juce::ScopedLock lock(engineLock_);
    if (engine_) engine_->audition(sound);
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

void MainComponent::importAudio(const juce::File& file, float step, int track) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) {
        reportFull();
        return;
    }
    std::shared_ptr<const zest::SampleData> sample;
    const auto result = loadSample(file, sample, kMaxClipSeconds);
    if (result.wasOk()) {
        checkpoint();
        if (track < 0) { // escolhe a primeira pista livre
            const double end = zest::stepAt(project_.tempo, project_.tempoChanges,
                                            project_.secondsAt(step, Mode::Song) + secondsOf(*sample));
            track = arrange::freeTrack(project_, step, static_cast<float>(end));
        }
        arrange::addAudio(project_, sample, file.getFileNameWithoutExtension(), track, step);
        channelListChanged();
        playlist_.refresh();
        playlistPanel_.open();
    }
    report(result, utf8(mode_ == Mode::Song ? "Áudio na Playlist: " : "Áudio na Playlist (toca no modo SONG): ")
                       + file.getFileName());
}

void MainComponent::openMidi(const juce::File& file) {
    Project next = project_;
    int notes = 0, left = 0;
    const auto result = importMidi(next, file, &notes, &left);
    if (result.wasOk()) {
        checkpoint();
        project_ = std::move(next);
        channelListChanged();
    }
    auto text = utf8("MIDI importado: ") + juce::String(notes) + utf8(" notas num pattern novo.");
    if (left > 0) text << " " << juce::String(left) << utf8(" não couberam.");
    report(result, text);
}

void MainComponent::chooseMidi() {
    chooser_ = std::make_unique<juce::FileChooser>("Importar MIDI", juce::File(), "*.mid;*.midi");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& chooser) {
                              if (chooser.getResult() != juce::File()) openMidi(chooser.getResult());
                          });
}

void MainComponent::chooseAudio() {
    chooser_ = std::make_unique<juce::FileChooser>(utf8("Áudio na Playlist"), juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this](const juce::FileChooser& chooser) {
                              const float bar = static_cast<float>(project_.barSteps());
                              const float at = mode_ == Mode::Song ? std::floor(playPosition() / bar) * bar : 0.0f;
                              for (const auto& file : chooser.getResults()) importAudio(file, at, -1);
                          });
}

void MainComponent::chooseSample() {
    chooser_ = std::make_unique<juce::FileChooser>("Importar sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this](const juce::FileChooser& chooser) {
                              for (const auto& file : chooser.getResults()) importSample(file);
                          });
}

void MainComponent::openChannelSettings(int channel) {
    selectChannel(channel);
    channelPanel_.open();
}

/** Soltar um áudio sobre a Playlist cria um bloco ali; em qualquer outro lugar, um canal de sampler. */
void MainComponent::filesDropped(const juce::StringArray& files, int x, int y) {
    float step = 0;
    int track = 0;
    auto* under = getComponentAt(x, y);
    const bool onPlaylist = under == &playlist_ && playlist_.locate(playlist_.getLocalPoint(this, juce::Point<int>(x, y)), step, track);
    for (const auto& path : files) {
        const juce::File file(path);
        if (file.hasFileExtension("zestproj;zest;json")) openFile(file);
        else if (file.hasFileExtension("mid;midi")) openMidi(file);
        else if (onPlaylist) importAudio(file, step, juce::jmin(kTracks - 1, track++));
        else importSample(file);
    }
}

/** O envio ao motor acontece no próximo tique, juntando várias mudanças em uma. */
void MainComponent::notesChanged() {
    touched();
    sequenceDirty_ = true;
    rack_.repaint();
    playlist_.repaint(); // os clipes mostram uma miniatura das notas
}

void MainComponent::undoOrRedo(bool redo) {
    if (!(redo ? history_.redo(project_) : history_.undo(project_))) return;
    touched();
    refreshControls();
    sendState();
}

void MainComponent::selectChannel(int channel) {
    project_.currentChannel = channel;
    pianoPanel_.setTitle(utf8("Piano roll — ") + project_.channels[static_cast<size_t>(channel)].name);
    channelPanel_.setTitle(utf8("Canal — ") + project_.channels[static_cast<size_t>(channel)].name);
    channelSettings_.refresh();
    pianoRoll_.refresh();
    rack_.repaint();
    sampleEditor_.refresh();
}

// ---------------- patterns e modo ----------------

void MainComponent::refreshPatternViews() {
    patternBox_.clear(juce::dontSendNotification);
    for (int i = 0; i < patternCount(); ++i)
        patternBox_.addItem(i18n::tr(project_.patterns[static_cast<size_t>(i)].name), i + 1);
    patternBox_.setSelectedId(project_.currentPattern + 1, juce::dontSendNotification);
    rackPanel_.setTitle(utf8("Channel Rack — ") + project_.pattern().name);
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
    refreshPatternViews();
    sequenceDirty_ = true;
}

void MainComponent::stepPattern(int delta) {
    const int target = project_.currentPattern + delta;
    if (target >= patternCount()) addPattern(false);
    else selectPattern(target);
}

void MainComponent::setMode(Mode mode) {
    if (audioTake_ && mode != mode_) pause();
    mode_ = mode;
    if (mode == Mode::Song) performance_.clear();
    patButton_.setToggleState(mode == Mode::Pattern, juce::dontSendNotification);
    songButton_.setToggleState(mode == Mode::Song, juce::dontSendNotification);
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    engine_->seek(0);
}

void MainComponent::openPianoRoll(int channel) {
    selectChannel(channel);
    pianoPanel_.open();
}

void MainComponent::preview(int channel, int key, float velocity) {
    const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, project_.channels[static_cast<size_t>(channel)].chord)];
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    engine_->trigger(channel, project_.soundingKey(key), velocity, 0.25f);
    for (int i = 0; i < chord.notes; ++i)
        engine_->trigger(channel, project_.soundingKey(juce::jmin(127, key + chord.intervals[i])), velocity, 0.25f);
}

void MainComponent::setPlaying(bool playing) {
    const bool starting = playing && !playing_;
    if (!playing && audioTake_) finishTake();
    if (starting && record_) {
        beforeTake_ = std::make_unique<Project>(project_);
        if (startOnInput_ && !waitingInput_ && mode_ == Mode::Pattern && (recordKinds_ & kRecordNotes) != 0) {
            waitingInput_ = true;
            report(juce::Result::ok(), utf8("A música começa com a primeira nota que você tocar."));
            return;
        }
        // no modo SONG, gravar é gravar o microfone; no PAT, as notas do teclado
        if (mode_ == Mode::Song && (recordKinds_ & kRecordAudio) != 0 && !startTake()) return;
    }
    waitingInput_ = false;
    if (starting && stepEdit_) setStepEdit(false);
    playing_ = playing;
    if (!playing && record_ && prefs::flag("gravar.desarma")) record_ = false;
    updateTransportButtons();
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    if (playing) {
        if (growing()) sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence())); // sem repetir, antes de começar
        engine_->play(record_ && countIn_ ? (prefs::flag("contagem.dois") ? 2 : 1) : 0);
    } else {
        engine_->stop();
        if (keepSeek_) engine_->seek(seekedAt_);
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
    playing_ = false;
    updateTransportButtons();
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    const float at = std::floor(engine_->position());
    engine_->stop();
    engine_->seek(at);
}

// ---------------- gravação do microfone ----------------

/** A música como vai para o motor. Gravando, ela não repete nem volta ao começo. */
zest::Sequence MainComponent::currentSequence() const {
    auto s = mode_ == Mode::Pattern && performance_.active() ? project_.layered(performance_.layers()) : project_.sequence(mode_);
    if (growing()) s.length = kMaxSteps;
    if (audioTake_ && !freeTake_) {
        s.length = kMaxSongSteps;
        if (!takeLoop_) s.loopStart = s.loopEnd = 0; // com um trecho repetindo, cada volta é uma tentativa
    }
    return s;
}

void MainComponent::setMonitoring(bool on) {
    if (on == monitor_) return;
    if (on && !testInput_ && !audioTake_)
        if (const auto opened = openInput(); opened.failed()) {
            report(opened, {});
            return;
        }
    monitor_ = on;
    if (!on && !testInput_ && !audioTake_) closeInput();
    report(juce::Result::ok(), utf8(on ? "Ouvindo a entrada. Use fones para não dar microfonia." : "Entrada desligada."));
}

juce::File MainComponent::settingsFile(const char* name) {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio").getChildFile(name);
}

void MainComponent::saveDevices() {
    if (!rememberDevices) return;
    settingsFile("audio.xml").getParentDirectory().createDirectory();
    if (const auto xml = deviceManager.createStateXml()) xml->writeTo(settingsFile("audio.xml"));
    settingsFile("entrada.txt").replaceWithText(inputDevice_ + "\n" + juce::String(inputMode_.load()));
}

juce::StringArray MainComponent::audioInputs() {
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (type == nullptr) return {};
    type->scanForDevices();
    const auto all = type->getDeviceNames(true);
    // o ALSA lista também conversores e plugins que não são microfone nenhum
    juce::StringArray useful;
    for (const auto& name : all)
        if (!(type->getTypeName() == "ALSA"
              && (name.startsWith("Rate Converter") || name.startsWith("Plugin ") || name.startsWith("Open Sound")
                  || name.startsWith("JACK Audio") || name.contains("USB Stream Output") || name.contains("sample snooping")
                  || name.startsWith("Discard all"))))
            useful.add(name);
    return useful.isEmpty() ? all : useful;
}

/** Liga a entrada de áudio, que fica desligada até alguém pedir. */
juce::Result MainComponent::openInput() {
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    auto* device = deviceManager.getCurrentAudioDevice();
    if (type == nullptr || device == nullptr)
        return juce::Result::fail(utf8("Não há placa de som aberta. Veja OPÇÕES > Configurações de áudio."));
    auto setup = deviceManager.getAudioDeviceSetup();
    if (!device->getActiveInputChannels().isZero() && (inputDevice_.isEmpty() || setup.inputDeviceName == inputDevice_))
        return juce::Result::ok();
    const auto names = type->getDeviceNames(true);
    if (names.isEmpty()) return juce::Result::fail(utf8("Nenhum microfone ou entrada de áudio foi encontrado."));
    const auto before = setup;
    if (names.contains(inputDevice_))
        setup.inputDeviceName = inputDevice_;
    else if (!names.contains(setup.inputDeviceName))
        setup.inputDeviceName = names[juce::jlimit(0, names.size() - 1, type->getDefaultDeviceIndex(true))];
    // sem isto o JUCE abre a entrada escolhida com zero canais, e nada chega
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange(0, 2, true);
    const auto error = deviceManager.setAudioDeviceSetup(setup, false);
    device = deviceManager.getCurrentAudioDevice();
    if (error.isNotEmpty() || device == nullptr || device->getActiveInputChannels().isZero()) {
        deviceManager.setAudioDeviceSetup(before, false); // a música continua tocando
        return juce::Result::fail(utf8("Não foi possível abrir o microfone. ") + error
                                  + utf8("\nEscolha outra entrada. No Windows, confira em Configurações > Privacidade > "
                                         "Microfone se aplicativos de área de trabalho podem usá-lo."));
    }
    inputChannels_ = device->getActiveInputChannels().countNumberOfSetBits();
    return juce::Result::ok();
}

/** Fecha o microfone, a não ser que alguma coisa ainda precise dele. */
void MainComponent::closeInput() {
    auto* device = deviceManager.getCurrentAudioDevice();
    if (testInput_ || monitor_ || audioTake_ || liveInput_ || device == nullptr || device->getActiveInputChannels().isZero())
        return;
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    deviceManager.setAudioDeviceSetup(setup, false);
    inputChannels_ = 0;
}

juce::Result MainComponent::chooseInput(const juce::String& name, int insert) {
    if (name.isEmpty()) {
        liveInput_ = false;
        monitor_ = false;
        if (insert > 0 && mixer_.armed() == insert) mixer_.arm(insert); // desarma
        closeInput();
        mixer_.refresh();
        return juce::Result::ok();
    }
    const auto previous = inputDevice_;
    const bool was = liveInput_;
    inputDevice_ = name;
    if (const auto opened = openInput(); opened.failed()) {
        inputDevice_ = previous;
        liveInput_ = was && openInput().wasOk();
        mixer_.refresh();
        report(opened, {});
        return opened;
    }
    liveInput_ = true;
    if (insert > 0 && mixer_.armed() != insert) mixer_.arm(insert);
    saveDevices();
    mixer_.refresh();
    report(juce::Result::ok(), utf8("Entrada ligada. Aperte gravar para registrar o que ela captar."));
    return juce::Result::ok();
}

InputControl MainComponent::inputControl() {
    InputControl c;
    c.devices = [this] { return audioInputs(); };
    c.current = [this] { return liveInput(); };
    c.pick = [this](const juce::String& name) { chooseInput(name, mixer_.armed()); };
    c.mode = [this] { return inputMode_.load(); };
    c.setMode = [this](int mode) {
        inputMode_ = mode;
        saveDevices();
    };
    c.monitoring = [this] { return monitoring(); };
    c.toggleMonitor = [this] { setMonitoring(!monitor_); };
    c.level = [this] { return inputLevel_; };
    return c;
}

void MainComponent::addMicrophone() {
    int insert = mixer_.armed();
    for (int i = 1; insert <= 0 && i <= project_.strips; ++i) { // o primeiro canal sem instrumento nem efeito
        bool used = !project_.inserts[static_cast<size_t>(i)].slots.empty();
        for (const auto& channel : project_.channels) used = used || channel.config.insert == i;
        if (!used) insert = i;
    }
    insert = juce::jmax(1, insert);
    mixerPanel_.open();
    mixer_.select(insert);
    updateToolbar();
    if (mixer_.isShowing()) mixer_.inputBox().showPopup();
}

juce::File MainComponent::latencyFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio/latencia.txt");
}

void MainComponent::measureLatency() {
    if (latencyMeter_.running() || audioTake_) return;
    setPlaying(false);
    if (!monitor_)
        if (const auto opened = openInput(); opened.failed()) {
            report(opened, {});
            return;
        }
    report(juce::Result::ok(), utf8("Medindo o atraso: um estalo vai tocar…"));
    const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
    latencyMeter_.start(sampleRate_);
}

void MainComponent::latencyMeasured(int samples) {
    auto* device = deviceManager.getCurrentAudioDevice();
    if (samples < 0 || device == nullptr) {
        report(juce::Result::fail(utf8("O estalo não voltou pela entrada. Ligue a saída na entrada com um cabo, ou "
                                       "aproxime o microfone da caixa de som, e tente de novo.")), {});
        return;
    }
    measuredLatency_ = samples;
    measuredOn_ = device->getName();
    const juce::ScopeGuard close{[this] { closeInput(); }};
    latencyFile().getParentDirectory().createDirectory();
    latencyFile().replaceWithText(juce::String(samples) + "\n" + measuredOn_);
    report(juce::Result::ok(), utf8("Atraso medido: ") + juce::String(samples * 1000.0 / sampleRate_, 1)
                                   + utf8(" ms. As próximas gravações já descontam isso."));
}

bool MainComponent::startTake() {
    auto refuse = [this](const juce::Result& why) {
        record_ = false;
        updateTransportButtons();
        report(why, {});
        return false;
    };
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels)
        return refuse(juce::Result::fail(utf8("O projeto está com todos os canais em uso; a gravação precisa de um livre.")));
    if (!testInput_ && !monitor_) // com o monitor ligado a entrada já está aberta
        if (const auto opened = openInput(); opened.failed()) return refuse(opened);
    auto* device = deviceManager.getCurrentAudioDevice();
    // o que se canta junto chega atrasado pela saída e pela entrada
    int latency = 0;
    if (device != nullptr && !testInput_)
        latency = measuredLatency_ >= 0 && measuredOn_ == device->getName()
                      ? measuredLatency_ // medido nesta placa: mais certo do que o que ela informa
                      : device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();
    takeStart_ = playPosition();
    takePunch_ = punch_ && project_.loopEnd - project_.loopStart >= 1;
    takeLoop_ = !takePunch_ && project_.loopOn && takeStart_ >= project_.loopStart - 0.01f && takeStart_ < project_.loopEnd;
    {
        const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
        recorder_.start(sampleRate_, latency, kMaxClipSeconds);
    }
    audioTake_ = true;
    const juce::ScopedLock lock(engineLock_);
    if (engine_) sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    return true;
}

/** Encerra a gravação e põe o que foi gravado na Playlist, a partir de onde começou. */
void MainComponent::finishTake() {
    audioTake_ = false;
    {
        const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
        recorder_.stop(); // juntar o áudio pode demorar: fica fora da trava
    }
    auto sound = recorder_.finish();
    if (!testInput_ && !monitor_) closeInput();
    if (std::exchange(freeTake_, false)) {
        finishFreeTake(std::move(sound));
        return;
    }
    float start = takeStart_;
    if (takePunch_ && sound != nullptr) { // guarda só o pedaço dentro do trecho marcado
        const double begin = project_.secondsAt(takeStart_, Mode::Song);
        auto part = sample::between(*sound, project_.secondsAt(project_.loopStart, Mode::Song) - begin,
                                    project_.secondsAt(project_.loopEnd, Mode::Song) - begin);
        if (part.left.empty()) {
            sequenceDirty_ = true;
            report(juce::Result::ok(), utf8("A gravação não chegou ao trecho marcado; nada foi guardado."));
            return;
        }
        sound = std::make_shared<const zest::SampleData>(std::move(part));
        start = juce::jmax(takeStart_, project_.loopStart);
    }
    sequenceDirty_ = true;
    if (sound == nullptr) {
        report(juce::Result::ok(), utf8("Nada foi gravado."));
        return;
    }
    const auto name = nextTakeName();
    Project next = project_;
    const int takes = arrange::addTakes(next, sound, name, start, takeLoop_, project_.loopStart, project_.loopEnd);
    if (takes == 0) {
        report(juce::Result::fail(utf8("Não há canal livre para guardar a gravação.")), {});
        return;
    }
    if (mixer_.armed() > 0) // a gravação sai pelo canal armado
        for (size_t i = project_.channels.size(); i < next.channels.size(); ++i) next.channels[i].config.insert = mixer_.armed();
    checkpoint();
    project_ = std::move(next);
    channelListChanged();
    playlist_.refresh();
    playlistPanel_.open();
    auto where = name + utf8(" na Playlist.");
    if (takes > 1)
        where = juce::String(takes) + utf8(" tentativas na Playlist. Dê duplo clique numa para usá-la no lugar das outras.");
    report(juce::Result::ok(), recorder_.dropped() > 0
                                   ? where + utf8(" Atenção: o computador não acompanhou e há falhas no áudio.")
                                   : where);
}

// ---------------- compasso, tempo e repetição ----------------

void MainComponent::setMeter(int numerator, int denominator) {
    if (project_.meter.numerator == numerator && project_.meter.denominator == denominator) return;
    checkpoint();
    project_.meter = {numerator, denominator};
    sequenceDirty_ = true;
    refreshControls();
}

void MainComponent::setTempoChange(float step, float bpm) {
    const float at = project_.barStart(juce::jmax(0.0f, step));
    const int found = tempoChangeIn(step);
    const bool ramp = found >= 0 && project_.tempoChanges[static_cast<size_t>(found)].ramp;
    checkpoint();
    project_.tempoChanges.push_back({at, bpm, ramp});
    zest::cleanTempo(project_.tempoChanges); // substitui a que já houvesse no mesmo ponto
    sequenceDirty_ = true;
    playlist_.repaint();
    report(juce::Result::ok(), mode_ == Mode::Song ? utf8("Mudança de tempo adicionada.")
                                                   : utf8("Mudança de tempo adicionada. Ela vale no modo SONG."));
}

/** A mudança que está no compasso daquele passo, ou -1. */
int MainComponent::tempoChangeIn(float step) const {
    const float from = project_.barStart(juce::jmax(0.0f, step));
    const float bar = static_cast<float>(project_.meterAt(from).meter.barSteps());
    for (int i = 0; i < static_cast<int>(project_.tempoChanges.size()); ++i) {
        const float at = project_.tempoChanges[static_cast<size_t>(i)].step;
        if (at >= from && at < from + bar) return i;
    }
    return -1;
}

void MainComponent::removeTempoChange(float step) {
    const int found = tempoChangeIn(step);
    if (found < 0) return;
    checkpoint();
    project_.tempoChanges.erase(project_.tempoChanges.begin() + found);
    sequenceDirty_ = true;
    playlist_.repaint();
}

void MainComponent::setMeterChange(float step, int numerator, int denominator) {
    const float at = project_.barStart(juce::jmax(0.0f, step));
    if (at <= 0) { // no começo da música é o compasso do projeto
        if (numerator > 0) setMeter(numerator, denominator);
        return;
    }
    checkpoint();
    auto& changes = project_.meterChanges;
    changes.erase(std::remove_if(changes.begin(), changes.end(), [at](const zest::MeterChange& c) { return std::abs(c.step - at) < 0.01f; }),
                  changes.end());
    if (numerator > 0) changes.push_back({at, {numerator, denominator}});
    zest::cleanMeters(changes);
    sequenceDirty_ = true;
    playlist_.repaint();
    touched();
}

void MainComponent::toggleTempoRamp(float step) {
    const int found = tempoChangeIn(step);
    if (found < 0 || found + 1 >= static_cast<int>(project_.tempoChanges.size())) return;
    checkpoint();
    auto& change = project_.tempoChanges[static_cast<size_t>(found)];
    change.ramp = !change.ramp;
    sequenceDirty_ = true;
    playlist_.repaint();
    touched();
}

void MainComponent::removeLoop() {
    if (!project_.loopOn) return;
    checkpoint();
    project_.loopOn = false;
    sequenceDirty_ = true;
    playlist_.repaint();
}

void MainComponent::askTempoChange(float step) {
    const int found = tempoChangeIn(step);
    const float now = found >= 0 ? project_.tempoChanges[static_cast<size_t>(found)].bpm : project_.tempo;
    const int bar = project_.barNumber(step);
    auto* window = new juce::AlertWindow(i18n::tr("Tempo no compasso " + juce::String(bar)), i18n::tr("BPM:"), juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("bpm", juce::String(juce::roundToInt(now)));
    window->addButton(i18n::tr("OK"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton(i18n::tr("Cancelar"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
    const juce::Component::SafePointer<MainComponent> self(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([self, window, step](int result) {
        if (self == nullptr || result != 1) return;
        const float bpm = window->getTextEditorContents("bpm").getFloatValue();
        if (bpm >= zest::kMinTempo && bpm <= zest::kMaxTempo) self->setTempoChange(step, bpm);
        else self->report(juce::Result::fail("Use um tempo entre 10 e 522 BPM."), {});
    }), true);
}

int MainComponent::markerIn(float step) const {
    const float start = project_.barStart(step), bar = static_cast<float>(project_.meterAt(start).meter.barSteps());
    for (size_t i = 0; i < project_.markers.size(); ++i)
        if (project_.markers[i].step >= start && project_.markers[i].step < start + bar) return static_cast<int>(i);
    return -1;
}

void MainComponent::setMarker(float step, const juce::String& name) {
    const int found = markerIn(step);
    if (found < 0 && (name.isEmpty() || project_.markers.size() >= 256)) return;
    checkpoint();
    if (found >= 0) project_.markers.erase(project_.markers.begin() + found);
    if (name.isNotEmpty()) project_.markers.push_back({project_.barStart(step), name});
    playlist_.refresh();
}

void MainComponent::askMarkerName(float step) {
    const int found = markerIn(step);
    auto* window = new juce::AlertWindow(i18n::tr("Marcador"), i18n::tr("Nome desta parte:"), juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("name", found >= 0 ? project_.markers[static_cast<size_t>(found)].name : juce::String());
    window->addButton(i18n::tr("OK"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton(i18n::tr("Cancelar"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
    const juce::Component::SafePointer<MainComponent> self(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([self, window, step](int result) {
        if (self == nullptr || result != 1) return;
        const auto name = window->getTextEditorContents("name").trim().substring(0, 64);
        if (name.isNotEmpty()) self->setMarker(step, name);
    }), true);
}

/** Leva o cursor ao marcador seguinte (ou anterior) da música. */
void MainComponent::jumpToMarker(int direction) {
    float now = 0;
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_ && mode_ == Mode::Song) now = engine_->position();
    }
    float target = -1;
    juce::String name;
    for (const auto& m : project_.markers) {
        // voltando, uma folga: senão, tocando, nunca sairia do marcador atual
        const bool ahead = direction > 0 ? m.step > now + 0.5f : m.step < now - 4.0f;
        const bool closer = target < 0 || (direction > 0 ? m.step < target : m.step > target);
        if (ahead && closer) {
            target = m.step;
            name = m.name;
        }
    }
    if (target < 0) {
        report(juce::Result::ok(), project_.markers.empty()
                                       ? utf8("Sem marcadores. Clique com o botão direito na régua da Playlist para criar um.")
                                       : utf8("Não há mais marcadores nessa direção."));
        return;
    }
    if (mode_ != Mode::Song) setMode(Mode::Song);
    seek(target);
    report(juce::Result::ok(), name);
}

/** Muda um bloco (se ele ainda existir), como um passo do desfazer. */
void MainComponent::editClip(size_t index, const std::function<void(Clip&)>& change) {
    if (index >= project_.clips.size()) return;
    checkpoint();
    change(project_.clips[index]);
    sequenceDirty_ = true;
    touched();
    playlist_.refresh();
}

void MainComponent::showClipMenu(size_t index) {
    if (index >= project_.clips.size()) return;
    const auto clip = project_.clips[index];
    const juce::Component::SafePointer<MainComponent> self(this);
    juce::PopupMenu menu, gain, curve;
    for (const int db : {12, 6, 3, 0, -3, -6, -12, -18}) {
        const float factor = std::pow(10.0f, static_cast<float>(db) / 20.0f);
        gain.addItem(i18n::tr((db > 0 ? "+" : "") + juce::String(db) + " dB"), true, std::abs(clip.gain - factor) < 0.01f, [self, index, factor] {
            if (self != nullptr) self->editClip(index, [factor](Clip& c) { c.gain = factor; });
        });
    }
    const char* const curves[] = {"Reta", "Suave", "Potência constante"};
    for (int i = 0; i < 3; ++i)
        curve.addItem(i18n::tr(utf8(curves[i])), true, static_cast<int>(clip.curve) == i, [self, index, i] {
            if (self != nullptr) self->editClip(index, [i](Clip& c) { c.curve = static_cast<zest::FadeCurve>(i); });
        });
    if (clip.take > 0) {
        menu.addItem(i18n::tr("Usar esta tentativa neste trecho"), [self, index] {
            if (self == nullptr) return;
            Project next = self->project_;
            if (!arrange::useTake(next, index)) return;
            self->checkpoint();
            self->project_ = std::move(next);
            self->sequenceDirty_ = true;
            self->touched();
            self->playlist_.refresh();
        });
        menu.addSeparator();
    }
    menu.addSubMenu(i18n::tr("Volume deste bloco"), gain);
    menu.addSubMenu(i18n::tr("Curva dos fades"), curve);
    juce::PopupMenu follow, align;
    if (const auto& sample = project_.channels[static_cast<size_t>(clip.channel)].sample) {
        const float guess = arrange::guessTempo(secondsOf(*sample), project_.barSteps() / 4, project_.tempo);
        const auto stretch = [self, index](float bpm) {
            return [self, index, bpm] {
                if (self != nullptr) self->editClip(index, [bpm](Clip& c) { c.sourceBpm = bpm; });
            };
        };
        follow.addItem(i18n::tr(utf8("É um loop de ") + juce::String(guess, 1) + " BPM: ajustar ao projeto"), true,
                       std::abs(clip.sourceBpm - guess) < 0.05f, stretch(guess));
        follow.addItem(i18n::tr(utf8("Foi gravado no BPM atual (") + juce::String(project_.tempo, 1) + ")"), true, false,
                       stretch(project_.tempo));
        follow.addItem(i18n::tr(utf8("Não acompanhar")), true, clip.sourceBpm <= 0, stretch(0));
    }
    for (const auto& [label, steps] : {std::pair<const char*, int>{"1/4", 4}, {"1/8", 2}, {"1/16", 1}})
        align.addItem(i18n::tr(juce::String("Na grade de ") + label), [self, index, steps = steps] {
            if (self != nullptr) self->alignClip(index, steps);
        });
    align.addItem(i18n::tr(utf8("Voltar ao original")), !clip.warp.empty(), false, [self, index] {
        if (self != nullptr) self->editClip(index, [](Clip& c) { c.warp.clear(); });
    });
    menu.addSubMenu(i18n::tr("Acompanhar o BPM"), follow);
    menu.addSubMenu(i18n::tr("Alinhar as batidas"), align);
    menu.addItem(i18n::tr(clip.muted ? "Voltar a tocar" : "Silenciar"), [self, index] {
        if (self != nullptr) self->editClip(index, [](Clip& c) { c.muted = !c.muted; });
    });
    menu.addSeparator();
    menu.addItem(i18n::tr(utf8("Juntar os áudios desta pista num só")), [self, track = clip.track] {
        if (self != nullptr) self->consolidateTrack(track);
    });
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

void MainComponent::alignClip(size_t index, int steps) {
    Project next = project_;
    if (arrange::quantizeAudio(next, index, steps) == 0) {
        report(juce::Result::fail(utf8("Não achei batidas para alinhar neste bloco.")), {});
        return;
    }
    checkpoint();
    project_ = std::move(next);
    sequenceDirty_ = true;
    touched();
    playlist_.refresh();
}

void MainComponent::consolidateTrack(int track) {
    Project next = project_;
    if (arrange::consolidate(next, track) < 0) {
        report(juce::Result::fail(utf8("Não deu para juntar: a pista não tem áudio, passa de 10 minutos, os canais têm pan ou efeitos diferentes, algum bloco está esticado, ou não há canal livre.")), {});
        return;
    }
    checkpoint();
    project_ = std::move(next);
    channelListChanged();
    touched();
}

void MainComponent::showRulerMenu(float step) {
    juce::PopupMenu menu;
    const juce::Component::SafePointer<MainComponent> self(this);
    menu.addItem(i18n::tr(utf8("Mudar o tempo aqui…")), [self, step] { if (self != nullptr) self->askTempoChange(step); });
    menu.addItem(i18n::tr(utf8("Remover mudança de tempo")), tempoChangeIn(step) >= 0, false,
                 [self, step] { if (self != nullptr) self->removeTempoChange(step); });
    const int found = tempoChangeIn(step);
    const bool hasNext = found >= 0 && found + 1 < static_cast<int>(project_.tempoChanges.size());
    menu.addItem(i18n::tr(utf8(hasNext || found < 0 ? "Acelerar ou frear aos poucos até a próxima mudança"
                                           : "Acelerar aos poucos (crie outra mudança depois desta)")),
                 hasNext, hasNext && project_.tempoChanges[static_cast<size_t>(found)].ramp,
                 [self, step] { if (self != nullptr) self->toggleTempoRamp(step); });
    juce::PopupMenu meters;
    for (const auto& m : {std::pair<int, int>{2, 4}, {3, 4}, {4, 4}, {5, 4}, {6, 8}, {7, 8}})
        meters.addItem(i18n::tr(juce::String(m.first) + "/" + juce::String(m.second)), [self, step, m] {
            if (self != nullptr) self->setMeterChange(step, m.first, m.second);
        });
    meters.addSeparator();
    const float barAt = project_.barStart(step);
    bool changed = false;
    for (const auto& c : project_.meterChanges) changed = changed || std::abs(c.step - barAt) < 0.01f;
    meters.addItem(i18n::tr(utf8("Tirar a mudança deste compasso")), changed, false,
                   [self, step] { if (self != nullptr) self->setMeterChange(step, 0, 4); });
    menu.addSubMenu(i18n::tr("Compasso a partir daqui"), meters);
    juce::PopupMenu names;
    for (const char* name : {"Intro", "Verso", "Pré-refrão", "Refrão", "Ponte", "Solo", "Drop", "Final"})
        names.addItem(i18n::tr(utf8(name)), [self, step, text = utf8(name)] { if (self != nullptr) self->setMarker(step, text); });
    names.addSeparator();
    names.addItem(i18n::tr(utf8("Outro nome…")), [self, step] { if (self != nullptr) self->askMarkerName(step); });
    menu.addSubMenu(i18n::tr(utf8("Marcar esta parte como")), names);
    menu.addItem(i18n::tr(utf8("Remover marcador")), markerIn(step) >= 0, false,
                 [self, step] { if (self != nullptr) self->setMarker(step, {}); });
    menu.addSeparator();
    menu.addItem(i18n::tr(utf8("Remover repetição")), project_.loopOn, false, [self] { if (self != nullptr) self->removeLoop(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

void MainComponent::tempoChanged() {
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setTempo(project_.tempo);
    }
    // o áudio não muda de velocidade: em passos, os blocos dele ficam maiores ou menores
    for (const auto& c : project_.clips)
        if (c.isAudio()) {
            sequenceDirty_ = true;
            playlist_.refresh();
            break;
        }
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

void MainComponent::toggleRecord() {
    record_ = !record_;
    sequenceDirty_ = true; // gravando notas, o pattern pode crescer em vez de repetir
    if (record_) {
        if (playing_) beforeTake_ = std::make_unique<Project>(project_);
        else if (prefs::flag("gravar.toca")) setPlaying(true);
        message_ = mode_ == Mode::Pattern ? utf8("Gravação armada: dê play e toque no teclado. No modo SONG grava o microfone.")
                   : playing_             ? utf8("Gravação armada: pare e aperte Tocar para gravar o microfone.")
                                          : utf8("Gravação armada: aperte Tocar para gravar o microfone. No modo PAT grava notas.");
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
    for (const auto& device : juce::MidiInput::getAvailableDevices()) {
        names.add(device.name);
        if (!midiNames_.contains(device.name) && !deviceManager.isMidiInputDeviceEnabled(device.identifier))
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
    if (learning_) {
        checkpoint();
        auto link = *learning_;
        link.controller = controller;
        project_.linkController(link);
        learning_.reset();
        message_ = utf8("Pronto: o botão ") + juce::String(controller) + utf8(" do controlador está ligado.");
        messageUntil_ = juce::Time::getMillisecondCounter() + 5000;
    }
    const bool changed = project_.applyController(controller, value);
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
    mixer_.refresh();
    rack_.refresh();
    channelSettings_.refresh();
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

void MainComponent::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) {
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
    juce::MessageManager::callAsync([safe = self_, message] {
        if (safe != nullptr) safe->midiReceived(message);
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

void MainComponent::chooseSyncPort() {
    juce::PopupMenu menu;
    menu.addSectionHeader(i18n::tr(utf8("Enviar o sincronismo por")));
    const juce::Component::SafePointer<MainComponent> self(this);
    const auto add = [&](const juce::String& name, const juce::String& identifier) {
        menu.addItem(i18n::tr(name), true, syncSender_.portName() == name, [self, identifier] {
            if (self != nullptr && !self->syncSender_.open(identifier))
                self->report(juce::Result::fail(utf8("Não consegui abrir essa porta.")), {});
        });
    };
#if !JUCE_WINDOWS
    add("Zest Studio", {});
#endif
    for (const auto& device : juce::MidiOutput::getAvailableDevices()) add(device.name, device.identifier);
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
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

void MainComponent::midiReceived(const juce::MidiMessage& message) {
    const int midi = juce::jlimit(1, 16, message.getChannel());
    const int key = message.getNoteNumber();
    if (message.isNoteOn()) {
        const int pad = key - Performance::kFirstPadNote;
        if (performance_.padsFromController() && pad >= 0 && pad < static_cast<int>(project_.patterns.size()))
            performance_.press(pad, false);
        else
            liveNoteOn(midi, key, message.getFloatVelocity());
        return;
    }
    if (message.isNoteOff()) {
        liveNoteOff(midi, key);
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
                if (controller == 64) engine_->sustainPedal(value >= 0.5f);
                if (controller == 1) engine_->modWheel(value);
                toPlugin();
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

void MainComponent::liveNoteOn(int midi, int key, float velocity) {
    liveNoteOff(midi, key);
    if (waitingInput_) setPlaying(true); // a primeira nota dá a largada
    const int channel = project_.currentChannel;
    HeldNote held;
    held.channel = channel;
    held.key = key;
    held.velocity = velocity;
    held.since = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, project_.channels[static_cast<size_t>(channel)].chord)];
    held.sounding.push_back(project_.soundingKey(key));
    for (int i = 0; i < chord.notes; ++i) held.sounding.push_back(project_.soundingKey(juce::jmin(127, key + chord.intervals[i])));
    float position = -1;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const int k : held.sounding) engine_->noteOn(channel, k, velocity, juce::jmax(1, midi));
        if (record_ && playing_ && mode_ == Mode::Pattern && (recordKinds_ & kRecordNotes) != 0 && !engine_->countingIn()) position = engine_->position();
    }
    if (position >= 0) { // grava; o tamanho certo vem quando a tecla for solta
        held.pattern = project_.currentPattern;
        held.pressed = position;
        held.start = recordedStart(position);
        checkpoint();
        project_.pattern().notes.push_back({held.start, 1, channel, key, velocity});
        pianoRoll_.refresh();
        notesChanged();
    } else if (stepEdit_ && !playing_) {
        writeStep(key, velocity);
    }
    held_[{midi, key}] = std::move(held);
}

void MainComponent::liveNoteOff(int midi, int key) {
    const auto found = held_.find({midi, key});
    if (found == held_.end()) return;
    const HeldNote held = std::move(found->second);
    held_.erase(found);
    logNote(held.channel, held.key, held.velocity, juce::Time::getMillisecondCounterHiRes() * 0.001 - held.since);
    if (stepPending_ && held_.empty()) advanceStep(1);
    float position = -1;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const int k : held.sounding) engine_->noteOff(k, juce::jmax(1, midi));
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
    for (auto& n : pattern.notes)
        if (n.channel == held.channel && n.key == held.key && std::abs(n.start - held.start) < 0.001f) {
            n.length = length;
            const auto written = n;
            blendNote(written);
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
        const int key = it->second;
        it = heldKeys_.erase(it);
        liveNoteOff(kTypingInput, key);
    }
}
bool MainComponent::keyStateChanged(bool) {
    releaseTypedKeys();
    return false;
}

void MainComponent::seek(float step) {
    seekedAt_ = step;
    const juce::ScopedLock lock(engineLock_);
    if (engine_) engine_->seek(step);
}

void MainComponent::timerCallback() {
    inputLevel_ = inputPeak_.exchange(0);
    liveInsert_ = mixer_.armed();
    mixer_.setInputLevel(inputLevel_);
    rack_.setMicrophone(liveInput_, inputLevel_);
    syncSender_.state(playing_, project_.tempo, project_.tempoChanges, mode_ == Mode::Song);
    if (int samples = 0; latencyMeter_.finished(samples)) {
        if (!monitor_) closeInput(); // fecha a entrada de novo
        latencyMeasured(samples);
    }
    pollLink();
    releaseTypedKeys();
    if (grabbed_ != nullptr) {
        if (!juce::Component::isMouseButtonDownAnywhere()) grabbed_ = nullptr;
        else recordMove(controlOf(*grabbed_).link, static_cast<float>(grabbed_->getValue()));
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
    if (++midiCheck_ >= 90) { // a cada 3 segundos
        midiCheck_ = 0;
        connectMidiKeyboards();
        if (!pluginWindows_.isEmpty()) capturePlugins(); // ajustes feitos nas janelas entram no projeto
    }
    // uma cópia de segurança a cada dez minutos, se algo mudou
    if (const auto now = juce::Time::getMillisecondCounter(); rememberDevices && now - lastBackup_ > 600000 && !playing_) {
        if (lastBackup_ != 0 && backedUpEdits_ != edits_) writeBackup();
        lastBackup_ = now;
        backedUpEdits_ = edits_;
    }
    if (audioTake_) {
        recorder_.drain();
        // chegou aos 10 minutos, ou trocaram a placa de som no meio
        if (recorder_.full() || !juce::exactlyEqual(recorder_.sampleRate(), sampleRate_)) {
            pause();
        } else {
            const int seconds = static_cast<int>(recorder_.seconds());
            message_ = utf8("● Gravando ") + juce::String(seconds / 60) + ":" + juce::String(seconds % 60).paddedLeft('0', 2)
                       + utf8(" · aperte Parar para terminar");
            messageUntil_ = juce::Time::getMillisecondCounter() + 500;
        }
    }
    float step = 0;
    bool waiting = false;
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
            step = engine_->position();
            for (int i = 0; i < zest::kInserts; ++i) mixer_.setLevel(i, engine_->takePeak(i));
        }
    }
    performance_.setWaiting(waiting);
    followPerformance(step, waiting);
    const int current = static_cast<int>(step);
    const bool inPattern = playing_ && mode_ == Mode::Pattern;
    rack_.setPlayhead(inPattern ? current : -1);
    pianoRoll_.setPlayhead(inPattern ? step : stepEdit_ ? stepAt_ : -1.0f);
    playlist_.setPlayhead(playing_ && mode_ == Mode::Song ? step : -1.0f);
    refreshPanels(step);
    updateHint();
    updateToolbar();
}

void MainComponent::openSettings(SettingsTab tab) { showSettings(tab == SettingsTab::Midi); }
void MainComponent::openPluginManager() { scanPlugins(); }
void MainComponent::refreshAnalyzer() {
    juce::StringArray names;
    for (int i = 1; i <= project_.strips; ++i) names.add(project_.inserts[static_cast<size_t>(i)].name);
    analyzer_.setInserts(names);
}
void MainComponent::showInBrowser(Browser::Tab, const juce::String&) { setBrowserVisible(true); }
void MainComponent::findInBrowser() { setBrowserVisible(true); }

/** Como no FL: áudio e MIDI ficam no menu OPÇÕES; a de MIDI liga as entradas e escolhe a saída. */
void MainComponent::showSettings(bool midi) {
    if (settings_ != nullptr) {
        if (settingsAreMidi_ == midi) {
            settings_->toFront(true);
            return;
        }
        delete settings_.getComponent();
    }
    settingsAreMidi_ = midi;
    auto* selector = midi ? new juce::AudioDeviceSelectorComponent(deviceManager, 0, 0, 0, 0, true, true, true, false)
                          : new juce::AudioDeviceSelectorComponent(deviceManager, 0, 0, 2, 2, false, false, true, false);
    selector->setSize(500, midi ? 300 : 320);
    juce::Component* content = selector;
    if (!midi) { // a entrada é escolhida aqui embaixo: a do JUCE abriria o microfone com zero canais
        struct AudioPage final : juce::Component {
            std::unique_ptr<juce::Component> output;
            InputSection input;
            AudioPage(juce::Component* o, InputControl control) : output(o), input(std::move(control)) {
                addAndMakeVisible(*output);
                addAndMakeVisible(input);
                setSize(500, 480);
            }
            void resized() override {
                auto r = getLocalBounds();
                input.setBounds(r.removeFromBottom(160));
                output->setBounds(r);
            }
        };
        content = new AudioPage(selector, inputControl());
    }
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content);
    options.dialogTitle = i18n::tr(utf8(midi ? "Configurações de MIDI" : "Configurações de áudio"));
    options.dialogBackgroundColour = theme::panel;
    options.useNativeTitleBar = true;
    settings_ = options.launchAsync();
}

// ---------------- arquivos ----------------

void MainComponent::report(const juce::Result& result, const juce::String& success) {
    message_ = result.wasOk() ? success : result.getErrorMessage();
    messageUntil_ = juce::Time::getMillisecondCounter() + 6000;
    if (result.failed())
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                         .withIconType(juce::MessageBoxIconType::WarningIcon)
                                         .withTitle(i18n::tr("Zest Studio"))
                                         .withMessage(i18n::tr(result.getErrorMessage()))
                                         .withButton(i18n::tr("OK"), 0),
                                     nullptr);
}

void MainComponent::refreshControls() {
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    refreshMasterControls();
    mixer_.refresh();
    automation_.refresh();
    rack_.refresh();
    rackScroll_.fit();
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
    if (warning.isNotEmpty())
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                         .withIconType(juce::MessageBoxIconType::InfoIcon)
                                         .withTitle(i18n::tr("Zest Studio"))
                                         .withMessage(i18n::tr(warning))
                                         .withButton(i18n::tr("OK"), 0),
                                     nullptr);
}

void MainComponent::projectReplaced() {
    history_.clear();
    performance_.clear();
    channelPanel_.setVisible(false);
    refreshControls();
    sendState();
}

void MainComponent::refreshMasterControls() {
    masterVolume_.setValue(project_.inserts[0].volume, juce::dontSendNotification);
    masterPitch_.setValue(project_.pitch, juce::dontSendNotification);
    masterSwing_.setValue(project_.swing, juce::dontSendNotification);
    for (auto* s : {&masterVolume_, &masterPitch_, &masterSwing_}) s->updateText();
}

// ---------------- novo projeto, salvamento automático e fechamento ----------------

void MainComponent::startNewProject(const juce::String& which) {
    setPlaying(false);
    currentFile_ = juce::File();
    project_ = makeTemplate(which.isEmpty() ? defaultTemplate() : which);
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
    if (!hasUnsavedChanges()) {
        close();
        return;
    }
    if (closeBox_ != nullptr) {
        closeBox_->toFront(true);
        return;
    }
    auto* box = new juce::AlertWindow(i18n::tr("Fechar o Zest Studio"), i18n::tr(autosave_ ? utf8("Há mudanças que não foram salvas em um arquivo seu. Se sair sem salvar, elas continuam no "
                         "salvamento automático e voltam na próxima vez.")
                  : utf8("Há mudanças que não foram salvas.")),
        juce::MessageBoxIconType::QuestionIcon, this);
    box->addButton(i18n::tr("Salvar e sair"), 1);
    box->addButton(i18n::tr("Sair sem salvar"), 2);
    box->addButton(i18n::tr("Cancelar"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
    closeBox_ = box;
    box->enterModalState(true, juce::ModalCallbackFunction::create(
                                   [safe = juce::Component::SafePointer<MainComponent>(this), close](int button) {
                                       if (safe == nullptr) return;
                                       safe->closeBox_ = nullptr;
                                       if (button == 1) safe->saveProject(close);
                                       else if (button == 2) close();
                                   }),
                         true);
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

bool MainComponent::keyPressed(const juce::KeyPress& key) {
    const auto mods = key.getModifiers();
    int code = key.getKeyCode();
    if (typing_)
        if (const int note = typedNote(key, typingLayout_, typingRoot_, typingOctave_); note >= 0) {
            if (heldKeys_.emplace(code, note).second) liveNoteOn(kTypingInput, note, 0.8f);
            return true;
        }
    if (sendToFront(key)) return true; // a janela da frente responde primeiro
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
        {'R', 0, [](M& m) { m.toggleRecord(); }},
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
        {K::returnKey, 0, [](M& m) { if (auto* p = m.frontPanel()) p->setMaximised(!p->isMaximised()); }},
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
    auto area = getLocalBounds().withTrimmedTop(toolbarHeight_ + 1).withTrimmedLeft(kFrame).withTrimmedRight(kFrame).withTrimmedBottom(kFrame);
    if (browserVisible()) {
        const int width = juce::jlimit(180, juce::jmax(180, area.getWidth() / 2), prefs::number("browser.largura", 362));
        browserScroll_.setBounds(area.removeFromLeft(width));
        splitter_.setBounds(area.removeFromLeft(8));
    }
    splitter_.setVisible(browserVisible());
    workspace_.setBounds(area);
    squeezePanels();
    search_.setBounds(getLocalBounds().withSizeKeepingCentre(juce::jmin(560, getWidth() - 40), 420).withY(toolbarHeight_ + 2));
    picker_.setBounds(getLocalBounds());
    dialogs_.setBounds(getLocalBounds());
    repaint();
}

// ---------------- menus, ajuda, browser e dicas ----------------

void MainComponent::showHelp() {
    if (help_ != nullptr) {
        help_->toFront(true);
        return;
    }
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(new Shortcuts());
    options.dialogTitle = i18n::tr("Atalhos");
    options.dialogBackgroundColour = theme::panel;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.componentToCentreAround = this;
    help_ = options.launchAsync(); // modal: o Espaço não toca enquanto está aberta
}

void MainComponent::setBrowserVisible(bool visible) {
    if (visible == browserScroll_.isVisible()) return;
    browserScroll_.setVisible(visible);
    browserButton_.setToggleState(visible, juce::dontSendNotification);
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
        if (before.isEmpty() || panel->isMaximised() || before.getRight() <= width) continue;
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
