// Os canais vistos pela janela principal: criar, trocar, apagar, renomear, ouvir e mostrar nas outras janelas.
#include "Ask.hpp"
#include "MainComponent.hpp"

using theme::utf8;

// ---------------- o Channel Rack ----------------

void MainComponent::connectRack() {
    rack_.onCheckpoint = [this] { checkpoint(); };
    rack_.onNotesChanged = [this] {
        pianoRoll_.refresh();
        notesChanged();
    };
    rack_.onChannelsChanged = [this] {
        channelsDirty_ = sequenceDirty_ = true; // o mudo e o swing de um canal mudam a sequência
        refreshChannelWindow();
        pianoRoll_.repaint();
        playlist_.repaint();
        touched();
    };
    rack_.onReorder = [this] { closeInstrumentWindows(); };
    rack_.onStructure = [this] {
        channelListChanged();
    };
    rack_.onSelect = [this](int c) { selectChannel(c); };
    rack_.onOpenSettings = [this](int c) {
        if (channelOpen(c)) {
            channelPanel_.setVisible(false);
            const int key = PluginLibrary::channelKey(project_.channels[static_cast<size_t>(c)]);
            for (int i = pluginWindows_.size(); --i >= 0;) // a janela do plugin vai junto
                if (pluginWindows_[i]->slotId == key) {
                    capturePlugins();
                    pluginWindows_.remove(i);
                }
        } else {
            openChannel(c);
        }
        rack_.repaint();
    };
    rack_.isOpen = [this](int c) { return channelOpen(c); };
    rack_.onOpenPianoRoll = [this](int c) {
        if (pianoPanel_.isVisible() && project_.currentChannel == c) pianoPanel_.setVisible(false);
        else openPianoRoll(c);
    };
    rack_.onShowNotes = [this](int c, float step) {
        openPianoRoll(c);
        pianoRoll_.showStep(step);
    };
    rack_.onPreview = [this](int c) { preview(c, defaultKey(project_.channels[static_cast<size_t>(c)].config)); };
    rack_.onResizeWanted = [this](int wider) { fitRack(wider, false); };
    rack_.onFit = [this] { fitRack(0, true); };
    rack_.pluginNames = [this] { return plugins_.instrumentNames(); };
    rack_.keyboards = [this] { return midiNames_; };
    rack_.onAdd = [this](const catalog::Source& s, int at, bool replace) { addSource(s, at, replace); };
    rack_.onMorePlugins = [this] { openPluginPicker(); };
    rack_.onAddMicrophone = [this] { addMicrophone(); };
    rack_.onStopMicrophone = [this] { chooseInput({}, -1); };
    rack_.onMidiKeyboard = [this] { showMidiSettings(); };
    rack_.onPurgeClips = [this] {
        const int gone = purgeUnusedAudio();
        report(juce::Result::ok(), gone == 0 ? utf8("Todos os clipes de áudio estão em uso.") : utf8("Clipes de áudio tirados: ") + juce::String(gone));
    };
    rack_.onLoadSample = [this](int c) {
        chooseFile(utf8("Carregar um áudio"), {}, kAudioFiles, false, [this, c](const juce::File& file) { loadIntoChannel(c, file); });
    };
    rack_.onRename = [this](int c) { renameChannel(c); };
    rack_.onNewTrack = [this](int c) { linkToNewTrack(c); };
    rack_.onSelectInsert = [this](int insert) {
        mixerPanel_.open();
        mixer_.select(insert);
    };
    rack_.onBurnToNew = [this](int c) {
        checkpoint();
        auto next = project_.pattern();
        next.name = "Pattern " + juce::String(patternCount() + 1);
        next.notes = rack::take(project_, c);
        patterns::insert(project_, patternCount(), next);
        rack::burnEffects(project_, c);
        patternsChanged();
        channelListChanged();
    };
    rack_.fillStretch = [this](MenuBuilder& m, bool selected) { playlist_.fillStretchMenu(m, selected); };
    rack_.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };

    rackPanel_.setLeftTools(rack_.leftTools(), 28, 3);
    rackPanel_.setTools(rack_.tools());
    rackPanel_.setButtons(false, false);
    rackPanel_.setBar(30, 12.6f, juce::Colour(0xff353e43), 22); // a barra do rack é um pouco mais alta que a das outras janelas
    rackPanel_.setPlayInk(theme::kTitleLit, theme::kTitleLit, true);
    rackPanel_.setFrame(5, 6, 5);
    rackPanel_.setFoot(25);
    rackPanel_.setSnapWidth([this](int width) { return rackPanel_.across(rack_.snapWidth(width - rackPanel_.across(0))); });
    rackPanel_.setOptions([this] { rack_.showOptions(&rackPanel_.optionsButton()); }, "Opções dos canais");
    rackPanel_.onTitleWheel = [this](int by) { stepPattern(by); };
    rackPanel_.onPlay = [this] { playFrom(Mode::Pattern); };
    rackPanel_.playHint = "Tocar / pausar o pattern";
}

// ---------------- o piano roll ----------------

void MainComponent::connectPianoRoll() {
    pianoRoll_.onCheckpoint = [this] { checkpoint(); };
    pianoRoll_.onNotesChanged = [this] { notesChanged(); };
    pianoRoll_.onPreview = [this](int c, int key) { preview(c, key); };
    pianoRoll_.onSeek = [this](float step) { // na música, vai ao clipe do pattern
        if (mode_ == Mode::Song) step = arrange::songStep(project_, project_.currentPattern, step, playPosition());
        if (step >= 0) seek(step);
    };
    pianoRoll_.typingActive = [this] { return typing_; };
    pianoRoll_.onChannel = [this](int c) { selectChannel(c); };
    pianoRoll_.onInstrument = [this](int c) { openChannel(c); };
    pianoRoll_.onPlay = [this] { playFrom(Mode::Pattern); };
    pianoRoll_.onStop = [this] {
        setPlaying(false);
        seek(0);
    };
    pianoRoll_.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };

    // cada tipo de arquivo tem a sua pasta; o MIDI abre onde a pessoa guarda as músicas dela
    const auto folderOf = [](const juce::String& types) {
        const char* const name = types.contains("zcolors") ? "cores" : types.contains("zkeys") ? "teclas" : types.contains("zscore") ? "notas" : "";
        auto folder = *name == 0 ? juce::File() : presetFolder().getChildFile(name);
        if (folder != juce::File()) folder.createDirectory();
        return folder;
    };
    auto& host = pianoRoll_.host;
    host.dialogs = &dialogs_;
    host.names = &nameBox_;
    host.folder = presetFolder();
    host.open = [this, folderOf](const juce::String& title, const juce::String& types, std::function<void(const juce::File&)> done) { chooseFile(title, folderOf(types), types, false, std::move(done)); };
    host.save = [this, folderOf](const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)> done) {
        const auto file = juce::File::createLegalFileName(name) + "." + extension;
        const auto folder = folderOf(extension);
        chooseSave(title, folder == juce::File() ? file : folder.getChildFile(file).getFullPathName(), extension, std::move(done));
    };
    host.detached = [this] { return pianoPanel_.detached(); };
    host.detach = [this](bool detach) { pianoPanel_.setDetached(detach); };
    host.purgeClips = rack_.onPurgeClips;
    host.browse = [this] { showInBrowser(Browser::Tab::Presets, "notas"); };
    host.hear = [this](int channel, const std::vector<int>& keys, float seconds) {
        std::vector<Sounding> sounds;
        for (const int key : keys)
            for (const auto& s : soundsOf(channel, key)) sounds.push_back(s);
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const auto& s : sounds) engine_->trigger(s.channel, s.key, juce::jmin(1.0f, 0.8f * s.gain), seconds);
    };
    host.playing = [this] { return playing_ && mode_ == Mode::Pattern; };
    host.position = [this] { return mode_ == Mode::Pattern && (playing_ || playPosition() > 0) ? playPosition() : -1.0f; };
    host.listen = [this](std::function<bool(int, bool)> taker) { keyTaker_ = std::move(taker); };
    host.edits = [this] { return edits_; };
    host.backTo = [this](juce::uint32 edits) { edits_ = edits; };

    pianoPanel_.setBar(FloatingPanel::kBar, 12.6f, {});
    pianoPanel_.setLeftTools(pianoRoll_.leftTools());
    pianoPanel_.setTools(pianoRoll_.rightTools());
    pianoPanel_.setOptions([this] { pianoRoll_.showOptions(&pianoPanel_.optionsButton()); }, "Opções do piano roll");
    pianoPanel_.onPlay = pianoRoll_.onPlay;
    pianoPanel_.onStop = pianoRoll_.onStop;
    pianoPanel_.playHint = "Tocar / pausar o pattern";
    applyFollow();
}
/** O nome do canal no título; o ▸ depois dele troca de canal. */
void MainComponent::titlePianoRoll() {
    FloatingPanel::Part part;
    part.lead = "Piano roll - ";
    part.text = i18n::tr(project_.channels[static_cast<size_t>(project_.currentChannel)].name);
    part.hint = "Canal em foco";
    part.open = [this] {
        pianoPanel_.setOpenPart(0);
        pianoRoll_.showChannels(pianoPanel_, pianoPanel_.listArea(0), [this] { pianoPanel_.setOpenPart(-1); });
    };
    part.other = [this] { openChannel(project_.currentChannel); };
    part.wheel = [this](int by, bool all) { pianoRoll_.nextChannel(by, all); };
    pianoPanel_.setTitle(part.lead + part.text);
    pianoPanel_.setParts({std::move(part)});
}

/** O alto-falante de uma janela: toca o que ela mostra, ou para se já está tocando. */
void MainComponent::playFrom(Mode mode) {
    if (playing_ && mode_ == mode) {
        setPlaying(false);
        return;
    }
    setMode(mode);
    setPlaying(true);
}

/** A altura do rack acompanha as linhas e a largura cresce com o que aparece depois dos passos. */
void MainComponent::fitRack(int wider, bool now) {
    if (rackPanel_.isMaximised() || rackPanel_.isMinimised() || workspace_.getHeight() < 100) return;
    const int mode = prefs::number("rack.altura", 1);
    const auto area = rackPanel_.detached() ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt() : workspace_.getLocalBounds();
    auto r = rackPanel_.getBounds();
    r.setWidth(juce::jmax(rackPanel_.minimum().x, r.getWidth() + wider));
    const int whole = rackPanel_.down(rack_.preferredHeight());
    if (now || mode == 1) r.setHeight(juce::jmin(area.getHeight(), whole));
    else if (mode == 2) r.setBottom(area.getBottom());
    if (now || mode != 0 || wider != 0) rackPanel_.setBounds(r.constrainedWithin(area));
}

// ---------------- criar e trocar ----------------

/**
 * Põe `made` no fim da lista, no lugar do canal `at` (que desce) ou, com `replace`, no lugar do próprio canal: aí
 * as notas, o volume, o pan e o canal do mixer continuam. Abre a janela do canal novo.
 */
bool MainComponent::placeChannel(ChannelData made, int at, bool replace) {
    const int count = static_cast<int>(project_.channels.size());
    if (!replace && count >= zest::kMaxChannels) {
        reportFull();
        return false;
    }
    closeInstrumentWindows();
    checkpoint();
    if (replace) {
        auto& old = project_.channels[static_cast<size_t>(at)];
        made.config.insert = old.config.insert;
        made.config.volume = old.config.volume;
        made.config.pan = old.config.pan;
        made.muted = old.muted;
        made.colour = old.colour;
        made.group = old.group;
        made.receive = old.receive;
        for (auto& c : project_.channels) std::replace(c.layer.begin(), c.layer.end(), old.id, made.id); // continua nas camadas em que estava
        old = std::move(made);
        project_.currentChannel = at;
    } else {
        rack::add(project_, made.config.type, at);
        auto& fresh = project_.channels[static_cast<size_t>(project_.currentChannel)];
        const auto shown = rack_.groupShown(); // entra no grupo que está na tela
        fresh = std::move(made);
        fresh.group = shown;
        fresh.selected = true;
    }
    channelListChanged();
    if (rackPanel_.isVisible()) openChannel(project_.currentChannel);
    return true;
}

/** Faz o canal que uma linha do menu de instrumentos pede e o entrega a `put`; as entradas de som e de MIDI só abrem a sua janela. */
void MainComponent::makeSource(const catalog::Source& source, std::function<bool(ChannelData)> put) {
    using Kind = catalog::Source;
    auto made = makeChannel(source.kind == Kind::Builtin ? source.type : zest::Instrument::External);
    switch (source.kind) {
        case Kind::Builtin: break;
        case Kind::Plugin: backupBeforeRisk(); plugins_.fillChannel(made, source.plugin); break;
        case Kind::MidiOut: nameMidiOut(made, 1); break;
        case Kind::SampleFile:
            chooseFile(utf8("Carregar um áudio"), {}, kAudioFiles, false, [this, put](const juce::File& file) {
                auto sampler = makeChannel(zest::Instrument::Sampler);
                const auto result = readInto(sampler, file);
                if (result.failed() || !put(std::move(sampler))) report(result, {});
            });
            return;
        case Kind::Microphone: addMicrophone(); return;
        case Kind::MidiKeyboard: openSettings(SettingsTab::Midi); return;
    }
    put(std::move(made));
}
void MainComponent::addSource(const catalog::Source& source, int at, bool replace) {
    makeSource(source, [this, at, replace](ChannelData made) {
        rackPanel_.open();
        return placeChannel(std::move(made), at, replace);
    });
}

void MainComponent::addChannel(zest::Instrument type) { placeChannel(makeChannel(type), -1, false); }

void MainComponent::nameMidiOut(ChannelData& channel, int midiChannel) {
    channel.plugin = "midi:" + juce::String(midiChannel);
    channel.pluginName = utf8("Saída MIDI ") + juce::String(midiChannel);
    channel.name = channel.pluginName;
}

// ---------------- áudio nos canais ----------------

juce::Result MainComponent::readInto(ChannelData& channel, const juce::File& file) {
    std::shared_ptr<const zest::SampleData> sound;
    SoundFile about;
    const auto result = loadSample(file, sound, kMaxSampleSeconds, &about);
    if (result.failed()) return result;
    channel.name = file.getFileNameWithoutExtension().substring(0, 64);
    channel.sampleName = file.getFileName();
    channel.file = about;
    auto& k = channel.config;
    k.zones = 0;
    k.loopStart = about.loopStart; // o loop que o arquivo já traz
    k.loopEnd = about.loopEnd;
    if (about.root > 0 && prefs::flag("samples.nota", true)) k.root = about.root;
    if (k.sampleMode == zest::SampleMode::Slices) { // as fatias eram do áudio antigo
        const auto starts = sample::onsets(*sound, 0.5f, zest::kMaxSlices);
        k.slices = static_cast<int>(starts.size());
        for (size_t i = 0; i < starts.size(); ++i) k.slice[i] = static_cast<float>(starts[i]) / static_cast<float>(sound->left.size());
    }
    setSound(channel, std::move(sound), project_.tempo);
    auto recent = juce::StringArray::fromLines(prefs::get("sampler.historico").toString());
    recent.removeString(file.getFullPathName());
    recent.insert(0, file.getFullPathName());
    recent.removeEmptyStrings();
    recent.removeRange(20, recent.size());
    prefs::set("sampler.historico", recent.joinIntoString("\n"));
    return result;
}

void MainComponent::importSample(const juce::File& file) {
    auto sampler = makeChannel(zest::Instrument::Sampler);
    const auto result = readInto(sampler, file);
    if (result.wasOk() && !placeChannel(std::move(sampler), -1, false)) return;
    report(result, "Sample importado: " + file.getFileName());
}

/** Troca só o som do canal; o nome acompanha se ainda era o do arquivo antigo. */
void MainComponent::loadIntoChannel(int index, const juce::File& file) {
    if (index >= static_cast<int>(project_.channels.size())) return;
    auto& channel = project_.channels[static_cast<size_t>(index)];
    auto next = channel;
    const auto result = readInto(next, file);
    if (result.wasOk()) {
        checkpoint();
        const bool own = channel.sampleName.isNotEmpty() ? channel.name != juce::File::createFileWithoutCheckingPath(channel.sampleName).getFileNameWithoutExtension() : channel.name != instrumentName(channel.config.type);
        if (own || !prefs::flag("canais.nomes", true)) next.name = channel.name;
        const double before = channel.sample == nullptr ? 0 : secondsOf(*channel.sample);
        channel = std::move(next);
        sampleChanged(index, before);
        channelListChanged();
    }
    report(result, "Sample importado: " + file.getFileName());
}

void MainComponent::chooseSample() {
    chooser_ = std::make_unique<juce::FileChooser>(i18n::tr("Importar sample"), juce::File(), kAudioFiles);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this](const juce::FileChooser& chooser) {
                              for (const auto& file : chooser.getResults()) importSample(file);
                          });
}

/** Abre o mixer num canal livre, com a lista de entradas. */
void MainComponent::addMicrophone() {
    int insert = 0;
    for (int i = 1; insert == 0 && i <= project_.strips; ++i)
        if (project_.insert(i).hasInput()) insert = i;
    if (insert == 0) insert = juce::jmax(1, rack::freeInsert(project_));
    mixerPanel_.open();
    mixer_.select(insert);
    updateToolbar();
    if (!mixer_.isShowing()) return;
    MenuBuilder m;
    fillInputs(m, insert);
    m.showUnder(mixer_.inspector(), {8, 4, 180, 22});
}

// ---------------- escolher, renomear e apagar ----------------

void MainComponent::selectChannel(int channel) {
    const bool other = std::exchange(project_.currentChannel, channel) != channel;
    if (other && prefs::flag("canais.mixer", true)) // o canal do mixer por onde ele passa é escolhido junto
        if (const int insert = project_.channels[static_cast<size_t>(channel)].config.insert; insert > 0 && insert != mixer_.selected()) mixer_.select(insert);
    titlePianoRoll();
    refreshChannelWindow();
    pianoRoll_.refresh();
    if (other && pianoRoll_.isShowing() && prefs::flag("piano.aproximar")) pianoRoll_.zoomFar();
    rack_.repaint();
    sampleEditor_.refresh();
}

void MainComponent::openPianoRoll(int channel) {
    selectChannel(channel);
    pianoPanel_.open();
    if (prefs::flag("piano.aproximar")) pianoRoll_.zoomFar();
}

void MainComponent::renameChannel(int channel, juce::Component* near) {
    const auto& data = project_.channels[static_cast<size_t>(channel)];
    const int id = data.id;
    const auto spot = near != nullptr          ? getLocalPoint(near, juce::Point<int>(26, 26))
                      : rack_.isShowing()      ? getLocalArea(&rack_, rack_.nameArea(channel)).getBottomLeft().translated(0, 3)
                                               : juce::Point<int>(getWidth() / 2 - 125, getHeight() / 3);
    nameBox_.ask(spot, {i18n::tr(data.name), i18n::tr("Nome do canal nº @").replace("@", juce::String(channel + 1)), juce::Colour(data.colour), data.icon}, [this, id](const juce::String& name, juce::Colour colour, const juce::String& icon) {
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) { // a lista pode ter mudado com o campo aberto
            auto& changed = project_.channels[static_cast<size_t>(c)];
            if (changed.id != id) continue;
            checkpoint();
            if (name.isNotEmpty()) changed.name = name.substring(0, 64);
            changed.colour = colour.isTransparent() ? 0 : colour.getARGB();
            changed.icon = icon;
            arrange::gather(project_);
            channelsDirty_ = true;
            refreshControls();
        }
    });
}

void MainComponent::deleteChannel(int index) {
    if (project_.channels.size() <= 1) return;
    closeInstrumentWindows();
    checkpoint();
    rack::remove(project_, index);
    channelPanel_.setVisible(false);
    channelListChanged();
}

/** Os canais vão mudar de lugar: guarda os ajustes dos plugins e fecha as janelas deles, que não mandariam mais no som. */
void MainComponent::closeInstrumentWindows() {
    channelsBefore_ = static_cast<int>(project_.channels.size());
    capturePlugins();
    for (int i = pluginWindows_.size(); --i >= 0;)
        if (pluginWindows_[i]->slotId < 0) pluginWindows_.remove(i);
}

void MainComponent::channelListChanged() {
    channelsDirty_ = sequenceDirty_ = true;
    refreshControls();
}

// ---------------- ouvir ----------------

/** O que uma tecla faz soar: o canal ou os da camada dele, com o acorde de cada um e o pitch geral. */
std::vector<Sounding> MainComponent::soundsOf(int channel, int key) {
    std::vector<Sounding> out;
    const int id = project_.channels[static_cast<size_t>(channel)].id;
    for (auto s : project_.soundings(channel, key, turns_[id]++, static_cast<juce::uint32>(dice_.nextInt() & 0xffffff))) {
        const auto& data = project_.channels[static_cast<size_t>(s.channel)];
        const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, data.chord)];
        const int first = s.key;
        for (int i = -1; i < chord.notes; ++i) {
            s.key = juce::jmin(127, first + (i < 0 ? 0 : chord.intervals[i]));
            if (data.mainPitch) s.key = project_.soundingKey(s.key);
            out.push_back(s);
        }
    }
    return out;
}

void MainComponent::preview(int channel, int key, float velocity) {
    const auto sounds = soundsOf(channel, key);
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    for (const auto& s : sounds) engine_->trigger(s.channel, s.key, juce::jmin(1.0f, velocity * s.gain), 0.25f);
}

/** Os canais que um teclado toca: os que só ouvem a ele ou, se não há nenhum, o escolhido. */
std::vector<int> MainComponent::playersFor(const juce::String& source) const {
    if (source == "window") return {channelWindow_.index()}; // o teclado da janela toca o canal dela
    std::vector<int> out;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (source.isNotEmpty() && project_.channels[static_cast<size_t>(c)].receive == source) out.push_back(c);
    if (out.empty() && project_.channels[static_cast<size_t>(project_.currentChannel)].receive.isEmpty()) out.push_back(project_.currentChannel);
    return out;
}
