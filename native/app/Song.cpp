// A música vista pela janela principal: o que a Playlist pede ao resto do app, o que se solta nela, as pistas de
// instrumento, a automação dos controles, o andamento e os marcadores.
#include "Ask.hpp"
#include "MainComponent.hpp"

using theme::utf8;

void MainComponent::connectPlaylist() {
    playlist_.onCheckpoint = [this] { checkpoint(); };
    playlist_.onChanged = [this] {
        sequenceDirty_ = true;
        touched();
    };
    playlist_.onListChanged = [this] {
        mixerDirty_ = true;
        channelListChanged();
        touched();
    };
    playlist_.onPattern = [this](int i) { selectPattern(i); };
    playlist_.onChannel = [this](int c) { selectChannel(c); };
    playlist_.onSeek = [this](float step) {
        setMode(Mode::Song); // a régua da Playlist sempre leva a música
        seek(step);
    };
    playlist_.onPlay = [this] { playFrom(Mode::Song); };
    playlist_.onStop = [this] {
        setPlaying(false);
        seek(0);
    };
    playlist_.onTitle = [this] { titlePlaylist(); };
    playlist_.typingActive = [this] { return typing_; };
    playlist_.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };

    auto& host = playlist_.host;
    host.dialogs = &dialogs_;
    host.names = &nameBox_;
    host.open = [this](const juce::String& title, const juce::String& types, std::function<void(const juce::File&)> done) { chooseFile(title, {}, types, false, std::move(done)); };
    host.detached = [this] { return playlistPanel_.detached(); };
    host.detach = [this](bool detach) { playlistPanel_.setDetached(detach); };
    host.openChannel = [this](int channel) { openChannel(channel); };
    host.editSample = [this](int channel) {
        selectChannel(channel);
        openSampleEditor();
    };
    host.loadSample = rack_.onLoadSample;
    host.findTempo = [this](int channel) { askSampleTempo(channel); };
    host.automate = [this](int channel, bool pan) {
        MidiLink link;
        link.target = pan ? MidiLink::ChannelPan : MidiLink::ChannelVolume;
        link.channel = channel;
        createAutomationClip(link);
    };
    host.openLane = [this](int lane) {
        automation_.chooseLane(lane);
        automationPanel_.open();
    };
    host.player = &player_;
    host.perform = [this](const std::function<void(live::Player&, float)>& how) { perform(how); };
    host.prepare = [this] { prepareForPerformance(); };
    host.jump = [this](float at, float to) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->jumpWhen(at, to);
    };
    host.openPattern = [this](int pattern, int channel, float step, bool rack) {
        selectPattern(pattern);
        if (rack) {
            rackPanel_.open();
            return;
        }
        openPianoRoll(channel >= 0 ? channel : project_.currentChannel);
        pianoRoll_.showStep(step);
    };
    host.fillPattern = [this](MenuBuilder& m) { fillPatternActions(m, true); };
    host.findEmptyPattern = [this](bool first, bool naming) { findEmptyPattern(first, naming); };
    host.fillInstruments = [this](MenuBuilder& m, int track) {
        catalog::fillInstruments(m, plugins_.instrumentNames(), [this, track](const catalog::Source& source) {
            makeSource(source, [this, track](ChannelData made) { return addInstrumentTrack(track, std::move(made)); });
        }, [this] { openPluginPicker(); });
    };
    host.linkInstrument = [this](int track, int channel) {
        if (patternCount() >= 999) return;
        checkpoint();
        trackFor(channel, track);
    };
    host.hear = [this](std::shared_ptr<const zest::SampleData> sound) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->audition(std::move(sound));
    };
    host.audition = [this](int clip, float step) { hearClip(clip, step); };
    host.drop = [this](const juce::StringArray& files, float step, int track, bool onHeader) { dropOnPlaylist(files, step, track, onHeader); };
    host.purgeClips = rack_.onPurgeClips;
    host.exportTracks = [this](bool groups, int from) { exportTracksToFolder(prefs::text("exportar.ultimo", "wav"), groups, static_cast<TrackSpan>(from)); };
    host.renderPlugins = [this] { capturePlugins(); };
    host.pressInput = [this](int insert, int which) {
        if (which == 0) {
            MenuBuilder m;
            fillInputs(m, insert);
            m.show();
        } else if (which == 1) {
            MenuBuilder m;
            fillPickup(m, insert);
            m.show();
        } else {
            armInsert(insert, !project_.insert(insert).armed);
        }
        playlist_.repaint();
    };
    host.fillInputs = [this](MenuBuilder& m, int insert) { fillInputs(m, insert); };
    host.inputName = [this](int insert) { return mixer_.host.inputName(insert); };
    host.inputLit = [this](int insert, int which) { 
        const auto& m = project_.insert(insert);
        return which == 2 ? m.armed : awake_ && (which == 1 ? m.hears() : m.hasInput());
     };
    host.level = [this](int insert) { return mixer_.levelOf(insert); };

    playlistPanel_.setBar(FloatingPanel::kBar, 12.6f, {});
    playlistPanel_.setPlayInk(juce::Colour(0xffb4ea59), juce::Colour(0xffb4ea59));
    playlistPanel_.setLeftTools(playlist_.leftTools());
    playlistPanel_.setOptions([this] { playlist_.showOptions(&playlistPanel_.optionsButton()); }, "Opções da playlist");
    playlistPanel_.onPlay = playlist_.onPlay;
    playlistPanel_.onStop = playlist_.onStop;
    playlistPanel_.playHint = "Tocar / pausar a música";
}

/** "Playlist - versão ▸ conteúdo ▸". */
void MainComponent::titlePlaylist() {
    const auto part = [this](const char* lead, const juce::String& text, const char* hint, int which, auto list, auto turn) {
        FloatingPanel::Part p;
        p.lead = lead;
        p.text = text;
        p.hint = utf8(hint);
        p.open = [this, which, list] {
            playlistPanel_.setOpenPart(which);
            (playlist_.*list)(playlistPanel_, playlistPanel_.listArea(static_cast<size_t>(which)), [this] { playlistPanel_.setOpenPart(-1); });
        };
        p.other = p.open;
        p.wheel = [this, turn](int by, bool) { (playlist_.*turn)(by); };
        return p;
    };
    const auto name = project_.arrangementName(project_.currentArrangement);
    std::vector<FloatingPanel::Part> parts;
    parts.push_back(part("Playlist - ", name, "Arranjo atual", 0, &Playlist::showArrangements, &Playlist::nextArrangement));
    parts.push_back(part("", playlist_.sourceName(), "Fonte de clipes atual", 1, &Playlist::showSources, &Playlist::nextSource));
    if (player_.running()) return playlistPanel_.setTitle(i18n::tr("Performance")), playlistPanel_.setParts({});
    playlistPanel_.setTitle("Playlist - " + name);
    playlistPanel_.setParts(std::move(parts));
}

/** Toca a música a partir do passo só com este clipe e as automações; -1: chega, e volta ao que era. */
void MainComponent::hearClip(int clip, float step) {
    if (audioTake_ || (clip < 0 && project_.soloClip < 0)) return;
    const auto send = [this] {
        sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    };
    if (clip >= 0) {
        if (playing_) pause();
        setMode(Mode::Song);
        heardFrom_ = playPosition();
    }
    project_.soloClip = clip;
    playing_ = clip >= 0;
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    engine_->stop();
    send();
    engine_->seek(clip >= 0 ? step : heardFrom_);
    if (clip >= 0) engine_->play();
}

// ---------------- o que se solta na Playlist ----------------

/** O áudio entra como canal e, num clipe, em `track`; -1: a primeira pista livre. Falso se não deu. */
bool MainComponent::importAudio(const juce::File& file, float step, int track) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) {
        reportFull();
        return false;
    }
    std::shared_ptr<const zest::SampleData> sample;
    SoundFile about;
    const auto result = loadSample(file, sample, kMaxClipSeconds, &about);
    if (result.wasOk()) {
        checkpoint();
        if (track < 0) {
            const double end = zest::stepAt(project_.tempo, project_.tempoChanges, project_.secondsAt(step, Mode::Song) + secondsOf(*sample));
            track = arrange::freeTrack(project_, step, static_cast<float>(end));
        }
        const int added = arrange::addAudio(project_, sample, file.getFileNameWithoutExtension(), track, step);
        if (added >= 0 && about.tempo > 0 && prefs::flag("samples.andamento", true)) project_.clips[static_cast<size_t>(added)].sourceBpm = about.tempo; // acompanha a música
        channelListChanged();
        playlist_.chooseChannel(static_cast<int>(project_.channels.size()) - 1);
        playlistPanel_.open();
    }
    report(result, utf8(mode_ == Mode::Song ? "Áudio na playlist: " : "Áudio na playlist (toca no modo SONG): ") + file.getFileName());
    return result.wasOk();
}

void MainComponent::chooseAudio() {
    chooser_ = std::make_unique<juce::FileChooser>(i18n::tr(utf8("Áudio na playlist")), juce::File(), kAudioFiles);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this](const juce::FileChooser& chooser) {
                              const float at = mode_ == Mode::Song ? project_.barStart(playPosition()) : 0.0f;
                              for (const auto& file : chooser.getResults()) importAudio(file, at, -1);
                          });
}

/** Áudios viram clipes; nos cabeçalhos, também pistas de áudio ou de instrumento. MIDI vira um pattern e uma imagem vai para o fundo. */
void MainComponent::dropOnPlaylist(const juce::StringArray& files, float step, int track, bool onHeader, int as) {
    juce::Array<juce::File> sounds;
    for (const auto& path : files) {
        const juce::File file(path);
        if (file.hasFileExtension("mid;midi")) openMidi(file);
        else if (file.hasFileExtension("png;jpg;jpeg;gif")) prefs::set("playlist.imagem", file.getFullPathName());
        else if (file.hasFileExtension("wav;aif;aiff;flac;ogg;mp3")) sounds.add(file);
    }
    playlist_.repaint();
    if (sounds.isEmpty()) return;
    enum As { Clips, AudioTracks, InstrumentTracks, Ask };
    // cada um numa pista ou, com Shift, um depois do outro na mesma
    const auto put = [this, sounds, step, track, inRow = juce::ModifierKeys::currentModifiers.isShiftDown()](As how) {
        float at = step;
        int t = track;
        for (const auto& file : sounds) {
            if (how == InstrumentTracks) {
                auto sampler = makeChannel(zest::Instrument::Sampler);
                if (const auto result = readInto(sampler, file); result.failed()) report(result, {});
                else if (!addInstrumentTrack(t, std::move(sampler))) return;
            } else {
                if (!importAudio(file, at, t)) continue;
                const auto& made = project_.clips.back();
                if (inRow) at = project_.clipEnd(made);
                if (how == AudioTracks && project_.tracks[static_cast<size_t>(t)].mode != TrackInfo::Audio && arrange::linkAudio(project_, t, 0)) {
                    project_.tracks[static_cast<size_t>(t)].name = file.getFileNameWithoutExtension().substring(0, 64);
                    arrange::spread(project_, t);
                    playlist_.onListChanged();
                }
            }
            if (!inRow || how == InstrumentTracks) t = juce::jmin(kTracks - 1, t + 1);
        }
        if (prefs::flag("playlist.soltos")) playlist_.pickTracks(track, inRow ? track : t - 1);
    };
    const auto how = as >= 0 ? static_cast<As>(as) : onHeader ? static_cast<As>(juce::jlimit(0, 3, prefs::number("playlist.cabecalho", Ask))) : Clips;
    if (how != Ask) return put(how);
    MenuBuilder m;
    m.item("Clipes de áudio", [put] { put(Clips); })
        .item("Pistas de áudio", [put] { put(AudioTracks); })
        .item("Pistas de instrumento", [put] { put(InstrumentTracks); });
    m.show();
}

// ---------------- pistas de instrumento ----------------

/** `made` entra na lista, com um canal do mixer, um pattern e uma pista; `track` -1: a primeira vazia. */
bool MainComponent::addInstrumentTrack(int track, ChannelData made) {
    if (patternCount() >= 999 || !placeChannel(std::move(made), -1, false)) return false;
    trackFor(project_.currentChannel, track);
    openChannel(project_.currentChannel);
    return true;
}

/**
 * A pista passa a ser deste instrumento, com um pattern próprio e um clipe dele no fim do que ela já tem; o canal ganha
 * um lugar só dele no mixer. Se a pista já tinha nome, os outros ficam com o dela.
 */
void MainComponent::trackFor(int channel, int track) {
    if (track < 0) track = arrange::emptyTrack(project_);
    if (project_.channels[static_cast<size_t>(channel)].config.insert == 0) {
        rack::select(project_, {channel});
        rack::toFreeInserts(project_);
    }
    auto& info = project_.tracks[static_cast<size_t>(track)];
    info.mode = TrackInfo::Instrument;
    info.target = channel;
    if (info.name.isNotEmpty()) arrange::spread(project_, track);
    arrange::gather(project_);
    Pattern pattern;
    pattern.name = info.name;
    pattern.colour = info.colour;
    project_.patterns.push_back(pattern);
    project_.currentPattern = patternCount() - 1;
    info.content = {ClipSource::Pattern, project_.currentPattern};
    float end = 0;
    for (const auto& c : project_.clips)
        if (c.track == track) end = juce::jmax(end, project_.clipEnd(c));
    const int clip = arrange::add(project_, arrange::fresh(project_, info.content, track, end));
    mixerDirty_ = true;
    channelListChanged();
    playlist_.choose(info.content);
    if (clip >= 0) playlist_.select({static_cast<size_t>(clip)});
    playlist_.pickTracks(track, track);
    touched();
}

/** Menu do canal: uma pista vazia da Playlist passa a ser deste instrumento. */
void MainComponent::linkToNewTrack(int channel) {
    if (patternCount() >= 999) return;
    checkpoint();
    trackFor(channel, -1);
    playlistPanel_.open();
}

// ---------------- automação ----------------

/** Um clipe com o valor de agora, no tempo escolhido ou na música inteira, pronto para desenhar. */
void MainComponent::createAutomationClip(const MidiLink& link) {
    AutomationLane lane;
    if (!project_.laneFor(link, lane)) return;
    const int found = project_.findLane(lane);
    const bool whole = found >= 0 && project_.automation[static_cast<size_t>(found)].id == 0; // uma linha da música inteira: é ela que vai para o clipe
    if (whole && project_.automation[static_cast<size_t>(found)].modulator != zest::Modulator::None) {
        report(juce::Result::fail(utf8("Este controle já é movido por um LFO ou seguidor de volume. Apague a linha dele na janela Automação primeiro.")), {});
        return;
    }
    if (project_.clips.size() >= kMaxClips || (!whole && project_.automation.size() >= kMaxLanes)) return;
    checkpoint();
    int id = 0;
    if (whole) {
        project_.addAutomationBlock(static_cast<size_t>(found));
        id = project_.automation[static_cast<size_t>(found)].id;
    } else {
        const bool chosen = project_.loopEnd > project_.loopStart && project_.loopOn;
        // sem um trecho escolhido, começa no compasso em que a música está
        const float here = prefs::flag("automacao.cursor", true) && mode_ == Mode::Song ? project_.barStart(playPosition()) : 0.0f;
        const float from = chosen ? project_.loopStart : here, now = project_.valueOf(link).value_or(0.0f);
        const float to = chosen ? project_.loopEnd : juce::jmax(here + static_cast<float>(project_.barSteps()) * 4, project_.clips.empty() ? 0.0f : project_.songLength());
        lane.points = {{0, now, 0}, {to - from, now, 0}};
        lane.name = arrange::nextLaneName(project_, nameOf(link));
        id = arrange::addLane(project_, lane);
        arrange::add(project_, arrange::fresh(project_, {ClipSource::Automation, id}, arrange::freeTrack(project_, from, to), from));
    }
    sequenceDirty_ = true;
    touched();
    automation_.chooseLane(id);
    playlist_.refresh();
    playlist_.choose({ClipSource::Automation, id});
    playlistPanel_.open();
    report(juce::Result::ok(), utf8("Clipe de automação: ") + nameOf(link));
}

// ---------------- andamento, compasso e marcadores ----------------

void MainComponent::tempoChanged() {
    {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setTempo(project_.tempo);
    }
    // o áudio não muda de velocidade: em passos, os clipes dele ficam maiores ou menores
    if (std::none_of(project_.clips.begin(), project_.clips.end(), [](const Clip& c) { return c.isAudio(); })) return;
    sequenceDirty_ = true;
    playlist_.refresh();
}

void MainComponent::setMeter(int numerator, int denominator) {
    if (project_.meter.numerator == numerator && project_.meter.denominator == denominator) return;
    checkpoint();
    project_.meter = {numerator, denominator};
    sequenceDirty_ = true;
    refreshControls();
}

/** Outro andamento a partir do começo daquele compasso. */
void MainComponent::setTempoChange(float step, float bpm) {
    checkpoint();
    auto& list = project_.tempoChanges;
    const float at = project_.barStart(juce::jmax(0.0f, step));
    const auto old = std::find_if(list.begin(), list.end(), [at](const zest::TempoChange& c) { return std::abs(c.step - at) < 0.01f; });
    list.push_back({at, bpm, old != list.end() && old->ramp});
    zest::cleanTempo(list); // substitui a que já houvesse no mesmo ponto
    sequenceDirty_ = true;
    touched();
    playlist_.refresh();
    report(juce::Result::ok(), utf8(mode_ == Mode::Song ? "Mudança de tempo adicionada." : "Mudança de tempo adicionada. Ela vale no modo SONG."));
}
void MainComponent::askTempoChange(float step) {
    ask::number(i18n::tr("Tempo a partir do compasso ") + juce::String(project_.barNumber(step)), "BPM:", zest::tempoAt(project_.tempo, project_.tempoChanges, step), zest::kMinTempo, zest::kMaxTempo, 3,
                [this, step](double bpm) { setTempoChange(step, static_cast<float>(bpm)); });
}

/** Leva a posição ao marcador seguinte (ou anterior) da música. */
void MainComponent::jumpToMarker(int direction) {
    setMode(Mode::Song);
    playlist_.setPlayhead(playPosition(), playing_);
    playlist_.jumpToMarker(direction);
}

// ---------------- áudios que mudam de tamanho ----------------

/** O som de um canal, que durava `before` segundos, foi editado: os clipes dele se ajustam à nova duração. */
void MainComponent::sampleChanged(int channel, double before) {
    arrange::keepWhole(project_, channel, before);
    channelsDirty_ = sequenceDirty_ = true;
    touched();
    playlist_.refresh();
}

/** Pergunta o andamento do áudio, que passa a durar o mesmo número de tempos no da música. */
void MainComponent::askSampleTempo(int index) {
    const auto& now = project_.channels[static_cast<size_t>(index)];
    if (now.source() == nullptr) return;
    const double seconds = secondsOf(*now.source());
    ask::number(utf8("Andamento do áudio"), utf8("O áudio passa a durar o mesmo número de tempos no andamento da música. BPM dele:"), arrange::guessTempo(seconds, 4, project_.tempo), 20, 400, 2, [this, index, seconds](double bpm) {
        if (index >= static_cast<int>(project_.channels.size()) || project_.channels[static_cast<size_t>(index)].source() == nullptr) return;
        checkpoint();
        auto& channel = project_.channels[static_cast<size_t>(index)];
        const double before = secondsOf(*channel.sample);
        channel.prep.steps = juce::jmin(sample::kLongestSteps, static_cast<float>(seconds * bpm / 15));
        prepareSound(channel, project_.tempo);
        sampleChanged(index, before);
        refreshChannelWindow();
    });
}
