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
        channelSettings_.refresh();
        pianoRoll_.repaint();
        playlist_.repaint();
        touched();
    };
    rack_.onReorder = [this] { closeInstrumentWindows(); };
    rack_.onStructure = [this] {
        if (static_cast<int>(project_.channels.size()) != channelsBefore_ && !channelStillOpen()) channelPanel_.setVisible(false);
        channelListChanged();
    };
    rack_.onSelect = [this](int c) { selectChannel(c); };
    rack_.onOpenSettings = [this](int c) {
        if (channelPanel_.isVisible() && openChannel_ == project_.channels[static_cast<size_t>(c)].id) channelPanel_.setVisible(false);
        else openChannelSettings(c);
        rack_.repaint();
    };
    rack_.isOpen = [this](int c) { return channelPanel_.isVisible() && openChannel_ == project_.channels[static_cast<size_t>(c)].id; };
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
    rack_.onStopMicrophone = [this] { chooseInput({}, 0); };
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
    rack_.fillStretch = [this](MenuBuilder& m, bool selected) { fillStretchMenu(m, selected); };
    rack_.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };

    rackPanel_.setLeftTools(rack_.leftTools());
    rackPanel_.setTools(rack_.tools());
    rackPanel_.setButtons(false, false);
    rackPanel_.setBar(30, 14.7f, juce::Colour(0xff323b40)); // a barra do rack é um pouco mais alta que a das outras janelas
    rackPanel_.setFoot(25);
    rackPanel_.setSnapWidth([this](int width) { return rack_.snapWidth(width - 2 * FloatingPanel::kFrame) + 2 * FloatingPanel::kFrame; });
    rackPanel_.setOptions([this] { rack_.showOptions(&rackPanel_.optionsButton()); }, "Opções dos canais");
    rackPanel_.onTitleWheel = [this](int by) { stepPattern(by); };
    rackPanel_.onPlay = [this] { playFrom(Mode::Pattern); };
    rackPanel_.playHint = "Tocar / pausar o pattern";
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
    const auto area = rackPanel_.detached() ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea : workspace_.getLocalBounds();
    auto r = rackPanel_.getBounds();
    r.setWidth(juce::jmax(rackPanel_.minimum().x, r.getWidth() + wider));
    const int whole = rackPanel_.bar() + FloatingPanel::kFrame + rack_.preferredHeight();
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
    if (rackPanel_.isVisible()) openChannelSettings(project_.currentChannel);
    return true;
}

void MainComponent::addSource(const catalog::Source& source, int at, bool replace) {
    using Kind = catalog::Source;
    auto made = makeChannel(source.kind == Kind::Builtin ? source.type : zest::Instrument::External);
    switch (source.kind) {
        case Kind::Builtin: break;
        case Kind::Plugin: plugins_.fillChannel(made, source.plugin); break;
        case Kind::MidiOut: nameMidiOut(made, 1); break;
        case Kind::SampleFile:
            chooseFile(utf8("Carregar um áudio"), {}, kAudioFiles, false, [this, at, replace](const juce::File& file) {
                auto sampler = makeChannel(zest::Instrument::Sampler);
                const auto result = readInto(sampler, file);
                if (result.failed() || !placeChannel(std::move(sampler), at, replace)) report(result, {});
            });
            return;
        case Kind::Microphone: addMicrophone(); return;
        case Kind::MidiKeyboard: openSettings(SettingsTab::Midi); return;
    }
    rackPanel_.open();
    placeChannel(std::move(made), at, replace);
}

void MainComponent::addChannel(zest::Instrument type) { placeChannel(makeChannel(type), -1, false); }

void MainComponent::nameMidiOut(ChannelData& channel, int midiChannel) {
    channel.plugin = "midi:" + juce::String(midiChannel);
    channel.pluginName = utf8("Saída MIDI ") + juce::String(midiChannel);
    channel.name = channel.pluginName;
}

/** Um instrumento, um pattern com o nome dele e um bloco no fim da pista. */
void MainComponent::addInstrumentTrack(int track, zest::Instrument type) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels || project_.patterns.size() >= 999) return;
    checkpoint();
    rack::add(project_, type);
    trackFor(project_.currentChannel, track, true);
}

/** Um pattern com o nome do canal e um bloco dele na pista; o canal ganha um canal próprio no mixer. */
void MainComponent::trackFor(int channel, int track, bool showNotes) {
    auto& data = project_.channels[static_cast<size_t>(channel)];
    Pattern pattern;
    pattern.name = data.name;
    pattern.colour = data.colour;
    project_.patterns.push_back(pattern);
    project_.currentPattern = static_cast<int>(project_.patterns.size()) - 1;
    project_.tracks[static_cast<size_t>(track)].name = data.name;
    if (data.config.insert == 0) {
        rack::select(project_, {channel});
        rack::toFreeInserts(project_);
    }
    float end = 0; // depois do que a pista já tem
    for (const auto& c : project_.clips)
        if (c.track == track) end = juce::jmax(end, c.start + project_.clipLength(c));
    project_.clips.push_back({project_.currentPattern, track, end, static_cast<float>(project_.barSteps())});
    channelListChanged();
    refreshPatternViews();
    if (showNotes) pianoPanel_.open();
}

/** Menu do canal: uma pista vazia da Playlist passa a ser deste instrumento. */
void MainComponent::linkToNewTrack(int channel) {
    if (project_.patterns.size() >= 999) return;
    int track = 0;
    const auto busy = [this](int t) {
        const auto& info = project_.tracks[static_cast<size_t>(t)];
        return info.name.isNotEmpty() || std::any_of(project_.clips.begin(), project_.clips.end(), [t](const Clip& c) { return c.track == t; });
    };
    while (track < kTracks - 1 && busy(track)) ++track;
    checkpoint();
    trackFor(channel, track, false);
    playlistPanel_.open();
}

// ---------------- áudio nos canais ----------------

juce::Result MainComponent::readInto(ChannelData& channel, const juce::File& file) {
    std::shared_ptr<const zest::SampleData> sample;
    const auto result = loadSample(file, sample);
    if (result.failed()) return result;
    channel.name = file.getFileNameWithoutExtension().substring(0, 64);
    channel.sample = sample;
    channel.sampleName = file.getFileName();
    channel.config.volume = 0.78f; // folga para somar os canais sem estourar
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
    auto next = project_.channels[static_cast<size_t>(index)];
    const auto result = readInto(next, file);
    if (result.wasOk()) {
        checkpoint();
        next.config.volume = project_.channels[static_cast<size_t>(index)].config.volume;
        project_.channels[static_cast<size_t>(index)] = std::move(next);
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

// ---------------- escolher, renomear e apagar ----------------

void MainComponent::selectChannel(int channel) {
    project_.currentChannel = channel;
    const auto& data = project_.channels[static_cast<size_t>(channel)];
    pianoPanel_.setTitle(utf8("Piano roll — ") + i18n::tr(data.name));
    if (channelPanel_.isVisible()) showChannel(channel); // a janela aberta passa a mostrar o canal escolhido
    channelSettings_.refresh();
    pianoRoll_.refresh();
    rack_.repaint();
    sampleEditor_.refresh();
}

void MainComponent::showChannel(int channel) {
    const auto& data = project_.channels[static_cast<size_t>(channel)];
    openChannel_ = data.id;
    channelPanel_.setTitle(i18n::tr(data.name));
}
bool MainComponent::channelStillOpen() const {
    return std::any_of(project_.channels.begin(), project_.channels.end(), [this](const ChannelData& c) { return c.id == openChannel_; });
}

void MainComponent::openChannelSettings(int channel) {
    selectChannel(channel);
    showChannel(channel);
    channelPanel_.open();
}
void MainComponent::openPianoRoll(int channel) {
    selectChannel(channel);
    pianoPanel_.open();
}

void MainComponent::renameChannel(int channel) {
    const auto& data = project_.channels[static_cast<size_t>(channel)];
    const int id = data.id;
    const auto spot = rack_.isShowing() ? getLocalArea(&rack_, rack_.nameArea(channel)).getBottomLeft().translated(0, 3) : juce::Point<int>(getWidth() / 2 - 125, getHeight() / 3);
    nameBox_.open(spot, i18n::tr(data.name), i18n::tr("Nome do canal"), data.colour == 0 ? juce::Colour() : juce::Colour(data.colour), [this, id](const juce::String& name, juce::Colour colour) {
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) { // a lista pode ter mudado com o campo aberto
            auto& changed = project_.channels[static_cast<size_t>(c)];
            if (changed.id != id) continue;
            checkpoint();
            changed.name = name.substring(0, 64);
            changed.colour = colour.isTransparent() ? 0 : colour.getARGB();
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
std::vector<std::pair<int, int>> MainComponent::soundsOf(int channel, int key) const {
    std::vector<int> players;
    for (const int id : project_.channels[static_cast<size_t>(channel)].layer)
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
            if (project_.channels[static_cast<size_t>(c)].id == id) players.push_back(c);
    if (players.empty()) players.push_back(channel);
    std::vector<std::pair<int, int>> out;
    for (const int c : players) {
        const auto& chord = kChords[juce::jlimit(0, kChordTypes - 1, project_.channels[static_cast<size_t>(c)].chord)];
        out.emplace_back(c, project_.soundingKey(key));
        for (int i = 0; i < chord.notes; ++i) out.emplace_back(c, project_.soundingKey(juce::jmin(127, key + chord.intervals[i])));
    }
    return out;
}

void MainComponent::preview(int channel, int key, float velocity) {
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    for (const auto& [c, k] : soundsOf(channel, key)) engine_->trigger(c, k, velocity, 0.25f);
}

/** Os canais que um teclado toca: os que só ouvem a ele ou, se não há nenhum, o escolhido. */
std::vector<int> MainComponent::playersFor(const juce::String& source) const {
    std::vector<int> out;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (source.isNotEmpty() && project_.channels[static_cast<size_t>(c)].receive == source) out.push_back(c);
    if (out.empty() && project_.channels[static_cast<size_t>(project_.currentChannel)].receive.isEmpty()) out.push_back(project_.currentChannel);
    return out;
}
