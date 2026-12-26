// O browser visto pela janela principal: o que cada item faz ao ser clicado, mandado para um canal ou solto numa janela.
#include "MainComponent.hpp"
#include "Scores.hpp"

using theme::utf8;
using Kind = shelf::Kind;

// ---------------- a prévia ----------------

/** Toca as notas de um arquivo no canal escolhido, no andamento da música. */
void MainComponent::NotePreview::start(edit::Notes notes, double stepSeconds, double most) {
    stopTimer();
    notes_ = std::move(notes);
    std::sort(notes_.begin(), notes_.end(), [](const zest::Note& a, const zest::Note& b) { return a.start < b.start; });
    next_ = 0;
    step_ = stepSeconds;
    length_ = 0;
    for (const auto& n : notes_) length_ = juce::jmax(length_, (n.start + n.length) * step_);
    length_ = juce::jmin(length_, most);
    since_ = juce::Time::getMillisecondCounterHiRes();
    if (!notes_.empty()) startTimer(5);
}
float MainComponent::NotePreview::place() const {
    return isTimerRunning() && length_ > 0 ? static_cast<float>(juce::jlimit(0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - since_) * 0.001 / length_)) : -1.0f;
}
void MainComponent::NotePreview::timerCallback() {
    const double at = (juce::Time::getMillisecondCounterHiRes() - since_) * 0.001;
    for (; next_ < notes_.size() && notes_[next_].start * step_ <= at; ++next_) play(notes_[next_], static_cast<float>(notes_[next_].length * step_));
    if (at >= length_) stopTimer();
}

void MainComponent::hearNode(const shelf::Node& node, float from, bool whole) {
    hush();
    constexpr double most = 5; // sem "Ouvir o áudio inteiro", só o começo
    if (node.type() == shelf::Type::Midi || node.type() == shelf::Type::Score) {
        edit::Notes notes;
        if (const auto result = scores::load(node.file, project_.currentChannel, notes); result.failed()) return report(result, {});
        return notePreview_.start(std::move(notes), 15.0 / project_.tempo, whole ? 600 : 2 * most);
    }
    std::shared_ptr<const zest::SampleData> sound;
    if (node.kind == Kind::Sound) sound = project_.channels[static_cast<size_t>(node.value)].sample;
    else if (const auto result = loadSample(node.file, sound); result.failed()) return report(result, {});
    if (sound == nullptr) return;
    // um loop (de um compasso para cima) toca esticado até o andamento da música
    const double seconds = secondsOf(*sound);
    if (seconds >= 1 && node.kind == Kind::File) {
        const double ratio = arrange::guessTempo(seconds, 4, project_.tempo) / static_cast<double>(project_.tempo);
        if (ratio > 0.75 && ratio < 1.35 && seconds < 60) sound = std::make_shared<const zest::SampleData>(sample::stretch(*sound, ratio));
    }
    hearUntil_ = whole ? 0 : juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(most * 1000);
    const juce::ScopedLock lock(engineLock_);
    if (engine_) engine_->audition(sound, from);
}
void MainComponent::hush() {
    notePreview_.stopTimer();
    const juce::ScopedLock lock(engineLock_);
    if (engine_) engine_->audition(nullptr);
}

// ---------------- o que fazer com cada item ----------------

/** O canal que um modelo ou um instrumento do browser cria; sem nada quando não dá. */
std::optional<ChannelData> MainComponent::channelFrom(const shelf::Node& node) {
    if (node.kind == Kind::Instrument) return makeChannel(static_cast<zest::Instrument>(node.value));
    if (node.kind == Kind::PluginSynth) {
        auto made = makeChannel(zest::Instrument::External);
        backupBeforeRisk();
        plugins_.fillChannel(made, node.value);
        return made;
    }
    if (node.kind == Kind::Preset) {
        const auto& factory = presets::factory()[static_cast<size_t>(node.value)];
        auto made = makeChannel(factory.type);
        presets::take(made, factory);
        made.preset = utf8(factory.name);
        return made;
    }
    auto result = juce::Result::ok();
    if (node.kind == Kind::Sound) {
        const auto& from = project_.channels[static_cast<size_t>(node.value)];
        auto made = makeChannel(zest::Instrument::Sampler);
        setSound(made, from.source(), project_.tempo);
        made.sampleName = from.sampleName;
        made.name = from.sampleName.isNotEmpty() ? juce::File::createFileWithoutCheckingPath(from.sampleName).getFileNameWithoutExtension() : from.name;
        return made;
    }
    if (node.type() == shelf::Type::Sample) {
        auto made = makeChannel(zest::Instrument::Sampler);
        result = readInto(made, node.file);
        if (result.wasOk()) return made;
    } else if (node.file.hasFileExtension(juce::String(presets::kExtension).substring(1))) {
        ChannelData made;
        result = presets::read(node.file, made, project_.tempo);
        if (result.wasOk()) {
            made.preset = node.file.getFileNameWithoutExtension();
            return made;
        }
    }
    report(result, {});
    return {};
}

/** No canal `at`: o som de um arquivo, um modelo ou outro instrumento. */
void MainComponent::putOnChannel(const shelf::Node& node, int at) {
    if (at < 0 || at >= static_cast<int>(project_.channels.size())) return;
    const auto type = node.type();
    if (node.kind == Kind::File && type == shelf::Type::Sample) return loadIntoChannel(at, node.file);
    if (type == shelf::Type::Midi || type == shelf::Type::Score) {
        selectChannel(at);
        openPianoRoll(at);
        return pianoRoll_.filesDropped({node.file.getFullPathName()}, 0, 0);
    }
    auto made = channelFrom(node);
    if (!made) return;
    if (type == shelf::Type::Preset && made->config.type == project_.channels[static_cast<size_t>(at)].config.type) return useState(at, std::move(*made));
    placeChannel(std::move(*made), at, true);
}

void MainComponent::putOnMixer(const shelf::Node& node, int insert) {
    mixerPanel_.open();
    if (insert >= 0) mixer_.select(insert);
    if (node.kind == Kind::Effect) mixer_.addEffect(makeSlot(static_cast<zest::EffectType>(node.value)));
    else if (node.kind == Kind::PluginEffect) backupBeforeRisk(), mixer_.addEffect(plugins_.slotFor(node.value));
    else if (node.file.hasFileExtension("zestmix")) mixer_.openStateFile(node.file, mixer_.selected());
}

void MainComponent::sendNode(const shelf::Node& node, Browser::Send how) {
    using Send = Browser::Send;
    hush();
    const auto type = node.type();
    const bool effect = node.kind == Kind::Effect || node.kind == Kind::PluginEffect || node.file.hasFileExtension("zestmix");
    const auto onPlaylist = [&](int as) {
        const float step = mode_ == Mode::Song ? playPosition() : 0.0f;
        const int track = as == 0 ? -1 : arrange::emptyTrack(project_);
        if (node.kind == Kind::File) return dropOnPlaylist({node.file.getFullPathName()}, juce::jmax(0.0f, step), track, false, as);
        auto made = channelFrom(node); // um som que já é do projeto
        if (!made) return;
        if (as == 2) {
            addInstrumentTrack(track, std::move(*made));
            return;
        }
        checkpoint();
        arrange::addAudio(project_, made->sample, made->name, track < 0 ? arrange::emptyTrack(project_) : track, juce::jmax(0.0f, step));
        channelListChanged();
        playlistPanel_.open();
    };
    switch (how) {
        case Send::ToSelected:
            if (effect) return putOnMixer(node, -1);
            if (type == shelf::Type::Project || type == shelf::Type::Image || node.kind == Kind::Pattern) return openNode(node);
            return putOnChannel(node, project_.currentChannel);
        case Send::NewChannel:
        case Send::Sampler:
            if (auto made = channelFrom(node)) {
                rackPanel_.open();
                placeChannel(std::move(*made), -1, false);
            }
            return;
        case Send::Clip: return onPlaylist(0);
        case Send::AudioTrack: return onPlaylist(1);
        case Send::InstrumentTrack: return onPlaylist(2);
        case Send::Editor:
            if (auto made = channelFrom(node)) openInEditor(made->sample, made->name);
            return;
    }
}

/** O clique duplo. */
void MainComponent::openNode(const shelf::Node& node) {
    hush();
    switch (node.kind) {
        case Kind::Pattern:
            selectPattern(node.value);
            return openPianoRoll(project_.currentChannel);
        case Kind::Part:
            selectPattern(node.value);
            selectChannel(node.other);
            return openPianoRoll(node.other);
        case Kind::Channel:
            if (channelOpen(node.value)) channelPanel_.setVisible(false);
            else openChannel(node.value);
            return;
        case Kind::Slot: return showEffect(node.other, !effectOpen(node.other));
        case Kind::Remote: return showControl(project_.midiLinks[static_cast<size_t>(node.value)]);
        case Kind::Step: return backTo(node.value);
        case Kind::Instrument:
        case Kind::PluginSynth:
            sendNode(node, Browser::Send::NewChannel);
            return preview(project_.currentChannel, defaultKey(project_.channels[static_cast<size_t>(project_.currentChannel)].config));
        case Kind::Effect:
        case Kind::PluginEffect:
        case Kind::Preset: return sendNode(node, Browser::Send::ToSelected);
        case Kind::Sound: return openChannel(node.value);
        case Kind::File: break;
        case Kind::Folder:
        case Kind::Directory: return;
    }
    switch (node.type()) {
        case shelf::Type::Sample: return sendNode(node, Browser::Send::NewChannel);
        case shelf::Type::Midi: return openMidi(node.file);
        case shelf::Type::Project: return whenSafe([this, file = node.file] { openFile(file); });
        case shelf::Type::Image:
            prefs::set("playlist.imagem", node.file.getFullPathName());
            playlistPanel_.open();
            return playlist_.repaint();
        case shelf::Type::Preset:
        case shelf::Type::Score: return sendNode(node, Browser::Send::ToSelected);
        case shelf::Type::Envelope:
        case shelf::Type::Other: return node.file.revealToUser();
    }
}

/** Mostra a janela em que está o controle de uma ligação. */
void MainComponent::showControl(const MidiLink& link) {
    if (link.ofChannel() && link.channel < static_cast<int>(project_.channels.size())) return openChannel(link.channel);
    if (link.target == MidiLink::EffectParam) return showEffect(link.channel, true);
    if (link.target == MidiLink::Strip) {
        mixerPanel_.open();
        return mixer_.select(link.channel);
    }
    if (link.target == MidiLink::Macro) macrosPanel_.open();
}

// ---------------- o histórico ----------------

/** Volta (ou avança) até o momento número `step`, contado do mais antigo. */
void MainComponent::backTo(int step) {
    const int by = step - history_.past();
    if (by != 0) undoOrRedo(by > 0, std::abs(by));
}

// ---------------- arrastar para as janelas ----------------

/** O nome do item acompanha o mouse. */
void MainComponent::dragNode(const shelf::Node& node, juce::Point<int> screen) {
    dragLabel_.show(node.icon, i18n::tr(node.text));
    dragLabel_.setTopLeftPosition(getLocalPoint(nullptr, screen) + juce::Point<int>(12, 14));
}

void MainComponent::dropNode(const shelf::Node& node, juce::Point<int> screen) {
    dragLabel_.setVisible(false);
    auto* under = juce::Desktop::getInstance().findComponentAt(screen);
    const auto over = [&](const juce::Component& window) { return under != nullptr && (under == &window || window.isParentOf(under)); };
    if (under == nullptr || over(browser_)) return;
    const auto type = node.type();
    const bool effect = node.kind == Kind::Effect || node.kind == Kind::PluginEffect || node.file.hasFileExtension("zestmix");
    if (type == shelf::Type::Project) return openNode(node);
    if (over(mixerPanel_) && effect) return putOnMixer(node, over(mixer_) ? mixer_.insertUnder(mixer_.getLocalPoint(nullptr, screen)) : -1);
    if (over(playlistPanel_)) {
        const auto p = playlist_.getLocalPoint(nullptr, screen);
        if (node.kind == Kind::Pattern) return playlist_.putSource({ClipSource::Pattern, node.value}, p);
        if (node.kind == Kind::File && type != shelf::Type::Preset && type != shelf::Type::Score) return playlist_.filesDropped({node.file.getFullPathName()}, p.x, p.y);
        if (node.kind == Kind::Sound && project_.channels[static_cast<size_t>(node.value)].clip) return playlist_.putSource({ClipSource::Audio, node.value}, p);
        if (!effect)
            if (auto made = channelFrom(node)) addInstrumentTrack(playlist_.trackUnder(p), std::move(*made));
        return;
    }
    if (node.kind == Kind::Pattern) return selectPattern(node.value);
    if (over(pianoPanel_) && node.kind == Kind::File) return pianoRoll_.filesDropped({node.file.getFullPathName()}, 0, 0);
    if (effect) return putOnMixer(node, -1);
    if (over(channelPanel_)) return putOnChannel(node, channelWindow_.index());
    if (over(rack_))
        if (const int at = rack_.channelUnder(rack_.getLocalPoint(nullptr, screen).y); at >= 0) return putOnChannel(node, at);
    if (type == shelf::Type::Midi || type == shelf::Type::Score || type == shelf::Type::Image) return openNode(node);
    sendNode(node, Browser::Send::NewChannel);
}

// ---------------- ligação ----------------

/** As pastas em que a pessoa mexe ficam nos documentos dela; o resto, com as preferências. */
/** Vazio: volta para a de sempre. O que já está na pasta antiga continua lá. */
void MainComponent::setDocumentsFolder(const juce::File& folder) {
    prefs::set("pasta.usuario", folder == juce::File() ? juce::var() : juce::var(folder.getFullPathName()));
    auto& shelf = browser_.shelf();
    if (shelf.documents == juce::File()) return;
    shelf.documents = documentsFolder();
    for (const char* name : {"Projetos", "Renderizados", "Pacotes", "Impulsos"}) shelf.documents.getChildFile(name).createDirectory();
    refreshBrowser();
}
juce::File MainComponent::documentsFolder() {
    if (const auto own = prefs::text("pasta.usuario"); juce::File::isAbsolutePath(own)) return juce::File(own);
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Zest Studio");
}

void MainComponent::connectBrowser() {
    auto& shelf = browser_.shelf();
    if (rememberDevices) { // nos testes e nas fotos, nada do que é da pessoa aparece
        shelf.home = settingsFile("");
        shelf.documents = documentsFolder();
        for (const char* name : {"Projetos", "Renderizados", "Pacotes", "Impulsos"}) shelf.documents.getChildFile(name).createDirectory();
        for (const char* name : {"presets/mixer", "presets/notas", "Backup", "Copiados", "Gravados", "Modelos"}) shelf.home.getChildFile(name).createDirectory();
        browser_.library().open(settingsFile("biblioteca.json"));
    }
    shelf.synths = [this] { return plugins_.instrumentNames(); };
    shelf.effects = [this] { return plugins_.names(); };
    shelf.recent = [this] { return recentFiles(); };
    shelf.controlName = [this](const MidiLink& link) { return nameOf(link); };
    shelf.moments = [this] {
        std::vector<shelf::Shelf::Moment> out{{utf8("Último reinício"), history_.past() < 0, history_.past() == 0}};
        const auto states = history_.states(project_);
        for (size_t i = 1; i < states.size(); ++i)
            out.push_back({shelf::changeName(*states[i - 1], *states[i]), static_cast<int>(i) > history_.past(), static_cast<int>(i) == history_.past()});
        return out;
    };
    auto& host = browser_.host;
    host.dialogs = &dialogs_;
    host.names = &nameBox_;
    host.open = [this](const shelf::Node& n) { openNode(n); };
    host.pick = [this](const shelf::Node& n) {
        if (n.kind == Kind::Pattern) selectPattern(n.value);
        else if (n.kind == Kind::Channel || n.kind == Kind::Sound) selectChannel(n.value);
        else if (n.kind == Kind::Step) backTo(n.value);
        else if (n.kind == Kind::Part) {
            selectPattern(n.value);
            selectChannel(n.other);
        }
    };
    host.now = [this](const shelf::Node& n) {
        if (n.kind == Kind::Pattern) return n.value == project_.currentPattern;
        if (n.kind == Kind::Channel) return n.value < static_cast<int>(project_.channels.size()) && channelOpen(n.value);
        if (n.kind == Kind::Slot) return effectOpen(n.other);
        return n.kind == Kind::Step && n.other == 1;
    };
    host.hear = [this](const shelf::Node& n, float from, bool whole) { hearNode(n, from, whole); };
    host.hush = [this] { hush(); };
    host.heard = [this] {
        if (const float notes = notePreview_.place(); notes >= 0) return notes;
        if (hearUntil_ != 0 && juce::Time::getMillisecondCounter() > hearUntil_) {
            hearUntil_ = 0;
            hush();
        }
        const juce::ScopedLock lock(engineLock_);
        return engine_ ? engine_->auditionPlace() : -1.0f;
    };
    host.volume = [this](float level) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setAuditionGain(level);
    };
    host.send = [this](const shelf::Node& n, Browser::Send how) { sendNode(n, how); };
    host.drag = [this](const shelf::Node& n, juce::Point<int> p) { dragNode(n, p); };
    host.drop = [this](const shelf::Node& n, juce::Point<int> p) { dropNode(n, p); };
    host.sound = [this](const shelf::Node& n) { return project_.channels[static_cast<size_t>(n.value)].sample; };
    host.resetHistory = [this] {
        history_.clear();
        refreshBrowser();
        updateToolbar();
    };
    host.scanPlugins = [this] { scanPlugins(); };
    host.managePlugins = [this] { openPluginManager(); };
    host.clearRecent = [this] {
        prefs::set("recentes", juce::Array<juce::var>());
        refreshBrowser();
    };
    host.fillPattern = [this](MenuBuilder& m) {
        m.item(utf8("Renomear e colorir…"), [this] { renamePattern(); })
            .line()
            .item("Inserir um", [this] { insertPattern(); })
            .item("Clonar", [this] { addPattern(true); })
            .item("Excluir", [this] { deletePattern(); })
            .line()
            .item("Mover para cima", [this] { movePattern(-1); }, project_.currentPattern > 0)
            .item("Mover para baixo", [this] { movePattern(1); }, project_.currentPattern + 1 < patternCount())
            .line()
            .item("Separar por canal", [this] { splitPattern(); });
    };
    host.chooseFolder = [this] {
        openSettings(SettingsTab::File);
    };
    host.width = [this] { resized(); };
    host.message = [this](const juce::String& text) { report(juce::Result::ok(), text); };
    notePreview_.play = [this](const zest::Note& n, float seconds) {
        const auto sounds = soundsOf(project_.currentChannel, n.key);
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        for (const auto& s : sounds) engine_->trigger(s.channel, s.key, juce::jmin(1.0f, n.velocity * s.gain), seconds);
    };
    addChildComponent(dragLabel_);
    browser_.start();
}

void MainComponent::showInBrowser(Browser::Tab tab, const juce::String& folder) {
    setBrowserVisible(true);
    // os modelos e as notas guardadas são pastas do disco
    browser_.show(tab, tab == Browser::Tab::Presets && folder.isNotEmpty() ? "file:" + presetFolder().getChildFile(folder).getFullPathName() : folder);
}
void MainComponent::findInBrowser() {
    setBrowserVisible(true);
    browser_.find();
}

/** Uma vez por tique: o histórico aberto acompanha as mudanças, e o browser escondido aparece quando o mouse chega nele. */
void MainComponent::followBrowser() {
    if (!browser_.isVisible()) return;
    if (browserEdits_ != edits_ && !juce::Component::isMouseButtonDownAnywhere()) {
        browserEdits_ = edits_;
        browser_.refresh();
    }
    const bool hide = prefs::flag("browser.esconder");
    const auto mouse = getMouseXYRelative();
    const bool near = mouse.y > toolbarHeight_ && mouse.x < (browserAway_ ? 16 : splitter_.getRight() + 12);
    const bool away = hide && !near && !browser_.hasKeyboardFocus(true) && !juce::Component::isMouseButtonDownAnywhere() && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0;
    if (away == browserAway_) return;
    browserAway_ = away;
    resized();
}
