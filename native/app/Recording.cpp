// O que envolve gravar além do botão: um clique para gravar, passo a passo, registros do que foi
// tocado e do som que saiu, cancelar e parar tudo.
#include "Ask.hpp"
#include "MainComponent.hpp"

using theme::utf8;

void MainComponent::setBlend(bool on) {
    blend_ = on;
    prefs::set("gravar.mistura", on);
}
void MainComponent::setLoopRecord(bool on) {
    loopRecord_ = on;
    prefs::set("gravar.volta", on);
    updateTransportButtons();
    sequenceDirty_ = true;
}
void MainComponent::setStepEdit(bool on) {
    stepEdit_ = on;
    stepAt_ = 0;
    if (on) {
        if (playing_) setPlaying(false);
        pianoPanel_.open();
        report(juce::Result::ok(), utf8("Passo a passo: cada nota tocada entra e a posição anda. As setas do teclado andam sem escrever."));
    }
    updateTransportButtons();
}
void MainComponent::toggleMultilink() {
    multilink_ = !multilink_;
    if (!multilink_) learning_.reset();
    report(juce::Result::ok(), utf8(multilink_ ? "Mexa num controle do app e depois num botão do controlador; repita para ligar outros."
                                               : "Ligação em sequência terminada."));
}

/** Corta na hora tudo o que está soando, inclusive reverbs e delays. */
void MainComponent::panic() {
    if (playing_) setPlaying(false);
    held_.clear();
    const juce::ScopedLock lock(engineLock_);
    const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
    if (engine_) engine_->silence();
}

/** Desfaz o que entrou desde que esta gravação começou, e para. */
void MainComponent::cancelRecording() {
    if (audioTake_) {
        endTakes();
        freeTake_ = false;
        closeInput();
    }
    record_ = false;
    setPlaying(false);
    if (beforeTake_ != nullptr) {
        const auto before = std::move(beforeTake_);
        const int channel = project_.currentChannel, pattern = project_.currentPattern;
        checkpoint();
        project_ = *before;
        if (channel < static_cast<int>(project_.channels.size())) project_.currentChannel = channel;
        if (pattern < patternCount()) project_.currentPattern = pattern;
        refreshControls();
        sendState();
    }
    report(juce::Result::ok(), utf8("Gravação cancelada."));
}

/** Um clique: prepara o modo e a entrada e já começa a gravar. */
void MainComponent::recordNow(OneClick what) {
    if (playing_) setPlaying(false);
    if (what == OneClick::Notes) {
        setMode(Mode::Pattern);
        typing_ = true;
        recordKinds_ |= kRecordNotes;
        record_ = true;
        setPlaying(true);
        updateTransportButtons();
        report(juce::Result::ok(), utf8("Gravando notas no pattern: toque no teclado."));
        return;
    }
    recordKinds_ |= kRecordAudio;
    if (what == OneClick::Playlist) {
        const auto go = [this] {
            setMode(Mode::Song);
            record_ = countOnce_ = true;
            setPlaying(true);
        };
        if (!armed().empty()) return go();
        // ninguém está armado: escolher a entrada cria uma pista de áudio e já começa, depois da contagem
        if (!testInput_ && audioInputs().isEmpty()) return report(juce::Result::fail(utf8("Nenhum microfone ou entrada de áudio foi encontrado.")), {});
        const int insert = juce::jmax(1, rack::freeInsert(project_));
        MenuBuilder m;
        fillInputs(m, insert, [this, insert, go] {
            checkpoint();
            if (const int track = arrange::emptyTrack(project_); track >= 0) arrange::linkAudio(project_, track, insert);
            playlist_.refresh();
            go();
        });
        m.show(&oneClickButton_);
        return;
    }
    // no editor: grava sem tocar a música
    const int insert = insertForInput();
    if (const auto opened = openInput(); opened.failed()) return report(opened, {});
    if (!project_.insert(insert).hasInput()) { // só por esta gravação
        project_.insert(insert).input = {0, 1};
        borrowed_ = insert;
        mixerDirty_ = true;
    }
    if (beginTakes({insert}, true)) freeTake_ = true;
}

/** O áudio gravado sem música vira um canal de sampler e abre no editor. */
void MainComponent::finishFreeTake(std::shared_ptr<const zest::SampleData> sound, int insert) {
    if (const int borrowed = std::exchange(borrowed_, -1); borrowed >= 0) {
        project_.insert(borrowed).input = {-1, -1};
        inputsChanged();
    }
    if (sound == nullptr) {
        report(juce::Result::ok(), utf8("Nada foi gravado."));
        return;
    }
    openInEditor(std::move(sound), takeName(project_, insert), insert);
}
void MainComponent::openInEditor(std::shared_ptr<const zest::SampleData> sound, const juce::String& name, int insert) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) {
        reportFull();
        return;
    }
    checkpoint();
    rack::add(project_, zest::Instrument::Sampler);
    auto& channel = project_.channels.back();
    channel.name = name;
    channel.sample = std::move(sound);
    channel.sampleName = name + ".wav";
    if (insert > 0 && insert < zest::kInserts) channel.config.insert = insert;
    channelListChanged();
    openSampleEditor();
    report(juce::Result::ok(), name + utf8(" no editor de áudio."));
}
void MainComponent::reportFull() {
    report(juce::Result::fail(utf8("O projeto já tem ") + juce::String(zest::kMaxChannels) + utf8(" canais, o máximo.")), {});
}

// ---------------- marcadores que ligam e desligam a gravação ----------------

/** O botão de gravar, com a música tocando. */
void MainComponent::setRecording(bool on) {
    if (on == record_) return;
    record_ = on;
    sequenceDirty_ = true;
    if (on) beforeTake_ = std::make_unique<Project>(project_);
    else if (audioTake_) finishTake();
    updateTransportButtons();
}
/** Um pouco antes de um "Começar a gravar", os gravadores já ligam: o som guardado começa exatamente no marcador. */
void MainComponent::prepareCue(float step) {
    if (record_ || audioTake_ || (recordKinds_ & kRecordAudio) == 0 || armed().empty()) return;
    if (mode_ == Mode::Song && project_.loopOn) return; // cada volta do trecho é uma tentativa: começa na hora
    const float ahead = project_.tempo / 15 * 0.3f;
    const auto cue = recordCue(recordMarkers(), step, step + ahead);
    if (cue && cue->on) startTake(cue->step);
}
/** Os marcadores por onde a música passou desde a última vez. */
void MainComponent::followRecordCues(float step) {
    const float from = std::exchange(cuesSeen_, step);
    const bool jumped = step < from || step - from > project_.tempo / 15; // voltou ao começo ou a pessoa clicou em outro lugar
    if (jumped && audioTake_ && !record_) { // ainda esperava o marcador
        endTakes();
        closeInput();
        sequenceDirty_ = true;
    }
    if (const auto cue = recordCue(recordMarkers(), jumped ? step - 0.5f : from, step)) {
        if (!cue->on && audioTake_ && !takeLoop_) {
            takeTo_ = takePunch_ ? juce::jmin(takeTo_, cue->step) : cue->step;
            if (!std::exchange(takePunch_, true)) takeFrom_ = takeStart_;
        }
        if (cue->on && !record_ && !audioTake_ && (recordKinds_ & kRecordAudio) != 0 && !armed().empty() && !startTake()) return;
        setRecording(cue->on);
    }
    prepareCue(step);
}

// ---------------- passo a passo ----------------

/** Escreve a nota na posição de edição; a posição anda quando as teclas forem soltas. */
void MainComponent::writeStep(int key, float velocity) {
    checkpoint();
    const float length = pianoRoll_.snap();
    project_.pattern().notes.push_back({stepAt_, length, project_.currentChannel, key, velocity});
    stepPending_ = true;
    pianoRoll_.refresh();
    notesChanged();
}
void MainComponent::advanceStep(int direction) {
    stepPending_ = false;
    stepAt_ = juce::jlimit(0.0f, kMaxSteps - 1, stepAt_ + static_cast<float>(direction) * pianoRoll_.snap());
}

// ---------------- automação ----------------

/** Gravando no modo SONG, o movimento de um controle vira pontos na linha de automação dele. */
void MainComponent::recordMove(const MidiLink& link, float value) {
    if (!record_ || !playing_ || mode_ != Mode::Song || (recordKinds_ & kRecordAutomation) == 0) return;
    AutomationLane lane;
    if (!project_.laneFor(link, lane)) return;
    const float at = playPosition();
    const bool same = moving_.sameKnob(link) && at >= movedAt_;
    if (same && at - movedAt_ < 0.25f) return;
    int index = project_.findLane(lane);
    if (index >= 0 && (project_.automation[static_cast<size_t>(index)].id != 0 || project_.automation[static_cast<size_t>(index)].modulator != zest::Modulator::None)) return;
    if (!same) checkpoint(); // um movimento inteiro é um passo só do desfazer
    if (index < 0) {
        if (project_.automation.size() >= kMaxLanes) return;
        project_.automation.push_back(lane);
        index = static_cast<int>(project_.automation.size()) - 1;
    }
    auto& points = project_.automation[static_cast<size_t>(index)].points;
    const float from = same ? movedAt_ : at;
    points.erase(std::remove_if(points.begin(), points.end(), [&](const auto& p) { return p.step >= from - 0.001f && p.step <= at + 0.001f && !(same && p.step <= from + 0.001f); }),
                 points.end());
    const auto next = std::find_if(points.begin(), points.end(), [at](const auto& p) { return p.step > at; });
    points.insert(next, {at, value});
    moving_ = link;
    movedAt_ = at;
    sequenceDirty_ = true;
    automation_.refresh();
    touched();
}

// ---------------- registros ----------------

/** Cada nota tocada fica anotada com a hora, gravando ou não. */
void MainComponent::logNote(int channel, int key, float velocity, double seconds) {
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    while (!scoreLog_.empty() && now - scoreLog_.front().at > 30 * 60) scoreLog_.pop_front();
    scoreLog_.push_back({now, seconds, channel, key, velocity});
}
void MainComponent::dumpScoreLog(int minutes) {
    const double from = juce::Time::getMillisecondCounterHiRes() * 0.001 - minutes * 60;
    const auto first = std::find_if(scoreLog_.begin(), scoreLog_.end(), [from](const LoggedNote& n) { return n.at >= from; });
    if (first == scoreLog_.end()) {
        report(juce::Result::ok(), utf8("Nada foi tocado nesse tempo."));
        return;
    }
    checkpoint();
    const float perSecond = project_.tempo / 15.0f; // passos em cada segundo
    int left = 0;
    for (auto n = first; n != scoreLog_.end(); ++n) {
        const auto start = static_cast<float>(n->at - first->at) * perSecond;
        if (start >= kMaxSteps - 1 || n->channel >= static_cast<int>(project_.channels.size())) {
            ++left;
            continue;
        }
        const auto length = juce::jlimit(0.25f, kMaxSteps - start, static_cast<float>(n->seconds) * perSecond);
        project_.pattern().notes.push_back({start, length, n->channel, n->key, n->velocity});
    }
    pianoRoll_.refresh();
    notesChanged();
    pianoPanel_.open();
    auto text = utf8("Notas tocadas agora estão no pattern.");
    if (left > 0) text << " " << juce::String(left) << utf8(" não couberam.");
    report(juce::Result::ok(), text);
}

void MainComponent::setAudioLog(bool on, int minutes) {
    prefs::set("registro.audio", on);
    prefs::set("registro.minutos", minutes);
    const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
    audioLog_.prepare(on, minutes, sampleRate_);
}
void MainComponent::dumpAudioLog() {
    if (auto sound = audioLog_.dump()) openInEditor(std::move(sound), utf8("Registro ") + juce::Time::getCurrentTime().formatted("%H:%M"));
    else report(juce::Result::ok(), utf8("Nada foi tocado nesse tempo."));
}

/** O que foi copiado no editor de áudio ou no piano roll vira um arquivo que aparece no browser. */
void MainComponent::saveClipboard(bool audio) {
    const auto folder = settingsFile("Copiados");
    if (folder.createDirectory().failed()) {
        report(juce::Result::fail(utf8("Não foi possível criar a pasta.")), {});
        return;
    }
    const auto file = folder.getNonexistentChildFile(i18n::tr(utf8(audio ? "Áudio copiado" : "Notas copiadas")) + juce::Time::getCurrentTime().formatted(" %Y-%m-%d"),
                                                     audio ? ".wav" : ".mid");
    auto result = juce::Result::ok();
    if (audio) {
        result = saveSound(sampleEditor_.clipboard(), file);
    } else {
        auto copy = std::make_unique<Project>(project_);
        copy->pattern().notes = pianoRoll_.clipboard();
        copy->pattern().steps = 0;
        ExportOptions once;
        once.repeats = 1;
        result = exportProject(*copy, file, once);
    }
    report(result, "Salvo: " + file.getFileName());
    refreshBrowser();
}
