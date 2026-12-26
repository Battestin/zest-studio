// Gravar som: um gravador por canal armado do mixer, o atraso que cada um desconta e onde as gravações entram.
#include "Ask.hpp"
#include "MainComponent.hpp"

using theme::utf8;

/** A música como vai para o motor. Gravando, ela não repete nem volta ao começo. */
zest::Sequence MainComponent::currentSequence() {
    if (player_.running() && mode_ == Mode::Song) { // no modo performance, só o que se ouve, e sem repetir
        auto clips = player_.song(project_);
        std::swap(project_.clips, clips);
        auto s = project_.sequence(mode_);
        std::swap(project_.clips, clips);
        s.length = kMaxSongSteps;
        s.loopStart = s.loopEnd = 0;
        s.jumps.clear();
        return s;
    }
    auto s = mode_ == Mode::Pattern && performance_.active() ? project_.layered(performance_.layers()) : project_.sequence(mode_);
    if (growing()) s.length = kMaxSteps;
    if (audioTake_ && !freeTake_ && mode_ == Mode::Song) {
        s.length = kMaxSongSteps;
        if (!takeLoop_) s.loopStart = s.loopEnd = 0; // com um trecho repetindo, cada volta é uma tentativa
    }
    return s;
}

std::vector<int> MainComponent::armed() const {
    std::vector<int> which;
    for (int i = 0; i < zest::kStrips; ++i)
        if (project_.insert(i).armed) which.push_back(i);
    return which;
}

/** Quantas amostras a gravação deste canal chega depois do que se ouve. */
int MainComponent::lateBy(int insert) const {
    const auto& m = project_.insert(insert);
    double late = m.inputDelay * sampleRate_;
    auto* device = deviceManager.getCurrentAudioDevice();
    // o que se canta junto chega atrasado pela saída e pela entrada
    if (m.hasInput() && device != nullptr && !testInput_ && prefs::flag("gravar.atraso", true))
        late += measuredLatency_ >= 0 && measuredOn_ == device->getName()
                    ? measuredLatency_ // medido nesta placa: mais certo do que o que ela informa
                    : device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();
    if (m.placeTakes && m.pickup != zest::Pickup::Input && engine_) late += engine_->latencyOf(insert);
    return juce::roundToInt(late);
}

/** Põe um gravador em cada canal. `free`: grava mesmo com a música parada. */
bool MainComponent::beginTakes(const std::vector<int>& which, bool free) {
    // na memória cabe um tanto: com muitos canais, cada um grava menos tempo
    const double most = juce::jmin(static_cast<double>(kMaxClipSeconds), 2.0e9 / (8 * sampleRate_ * static_cast<double>(which.size())));
    std::vector<std::unique_ptr<Take>> next;
    for (const int insert : which) {
        next.push_back(std::make_unique<Take>(insert));
        next.back()->recorder.start(sampleRate_, free ? 0 : lateBy(insert), most, which.size() > 8 ? 2 : 10);
    }
    takesOutside_ = std::any_of(which.begin(), which.end(), [this](int i) { return project_.insert(i).hasInput(); });
    {
        const juce::ScopedLock lock(engineLock_);
        const juce::ScopedLock audio(deviceManager.getAudioCallbackLock()); // todos começam no mesmo bloco, a partir desta posição
        if (!engine_) return false;
        takeStart_ = engine_->position();
        if (mixerDirty_) mixerDirty_ = !mixerSync_.sync(project_, *engine_); // a entrada recém-escolhida já vale
        takes_ = std::move(next);
        for (auto& take : takes_)
            if (!engine_->record(take->insert, take.get(), free && project_.insert(take->insert).hasInput() ? zest::Pickup::Input : project_.insert(take->insert).pickup, free)) {
                endTakes();
                return false;
            }
    }
    audioTake_ = taking_ = true;
    return true;
}

/** Encerra os gravadores e devolve o que cada um captou (nulo: nada). */
std::vector<MainComponent::Taken> MainComponent::endTakes() {
    audioTake_ = taking_ = false;
    {
        const juce::ScopedLock lock(engineLock_);
        const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
        for (auto& take : takes_) {
            take->recorder.stop();
            take->forgotten = engine_ == nullptr || engine_->record(take->insert, nullptr);
        }
    }
    std::vector<Taken> all;
    for (auto& take : takes_) {
        all.push_back({take->insert, take->recorder.finish(), take->recorder.dropped() > 0});
        leaving_.push_back(std::move(take)); // o motor ainda pode ter o endereço dele por um instante
    }
    takes_.clear();
    return all;
}

/** Apaga os gravadores que a thread de áudio já não conhece. */
void MainComponent::clearTakes() {
    if (leaving_.empty()) return;
    std::vector<std::unique_ptr<Take>> gone;
    const juce::ScopedLock lock(engineLock_);
    const juce::ScopedLock audio(deviceManager.getAudioCallbackLock());
    if (engine_ && !engine_->settled()) return;
    for (auto& take : leaving_)
        if (take->forgotten) gone.push_back(std::move(take));
    leaving_.erase(std::remove(leaving_.begin(), leaving_.end(), nullptr), leaving_.end());
}

/** Começa a gravar os canais armados. Falso: a música nem começa. `cue`: um marcador à frente, de onde o som vale. */
bool MainComponent::startTake(std::optional<float> cue) {
    const auto refuse = [this](const juce::Result& why) {
        record_ = false;
        updateTransportButtons();
        report(why, {});
        return false;
    };
    const auto which = armed();
    if (which.empty()) { // como no FL: só grava som quem está armado no mixer
        if (mode_ == Mode::Song) report(juce::Result::ok(), utf8("Nenhum canal do mixer está armado: só o que você mexer e tocar é gravado."));
        return true;
    }
    if (project_.channels.size() + which.size() > static_cast<size_t>(zest::kMaxChannels))
        return refuse(juce::Result::fail(utf8("O projeto está com todos os canais em uso; a gravação precisa de um livre.")));
    if (std::any_of(which.begin(), which.end(), [this](int i) { return project_.insert(i).hasInput(); }))
        if (const auto opened = openInput(); opened.failed()) return refuse(opened);
    const float here = playPosition();
    takePunch_ = cue.has_value() || (mode_ == Mode::Song && punch_ && project_.loopEnd - project_.loopStart >= 1);
    takeFrom_ = cue.value_or(project_.loopStart);
    takeTo_ = cue ? kMaxSongSteps : project_.loopEnd;
    takeLoop_ = mode_ == Mode::Song && !takePunch_ && project_.loopOn && here >= project_.loopStart - 0.01f && here < project_.loopEnd;
    if (!beginTakes(which, false)) return refuse(juce::Result::fail(utf8("Não foi possível começar a gravação. Tente de novo.")));
    const juce::ScopedLock lock(engineLock_);
    if (engine_) sequenceDirty_ = !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
    return true;
}

/** Guarda só o pedaço dentro do trecho marcado; vazio se a gravação não chegou nele. */
std::shared_ptr<const zest::SampleData> MainComponent::punched(const zest::SampleData& sound) const {
    const double begin = project_.secondsAt(takeStart_, mode_);
    auto part = sample::between(sound, project_.secondsAt(takeFrom_, mode_) - begin, project_.secondsAt(takeTo_, mode_) - begin);
    return part.left.empty() ? nullptr : std::make_shared<const zest::SampleData>(std::move(part));
}

/** Encerra a gravação: cada canal armado vira um canal de áudio, com os clipes dele a partir de onde começou. */
void MainComponent::finishTake() {
    auto all = endTakes();
    closeInput();
    sequenceDirty_ = true;
    if (std::exchange(freeTake_, false)) {
        finishFreeTake(all.empty() ? nullptr : std::move(all.front().sound), all.empty() ? 0 : all.front().insert);
        return;
    }
    if (prefs::flag("gravar.canais.desarma"))
        for (const auto& take : all) armInsert(take.insert, false);
    const bool failed = std::any_of(all.begin(), all.end(), [](const Taken& t) { return t.broken; });
    all.erase(std::remove_if(all.begin(), all.end(), [](const Taken& t) { return t.sound == nullptr; }), all.end());
    if (all.empty()) {
        report(juce::Result::ok(), utf8("Nada foi gravado."));
        return;
    }
    if (takePunch_) {
        for (auto& take : all) take.sound = punched(*take.sound);
        all.erase(std::remove_if(all.begin(), all.end(), [](const Taken& t) { return t.sound == nullptr; }), all.end());
        if (all.empty()) {
            report(juce::Result::ok(), utf8("A gravação não chegou ao trecho marcado; nada foi guardado."));
            return;
        }
    }
    keepTakes(all, failed);
}

void MainComponent::keepTakes(const std::vector<Taken>& all, bool failed) {
    const auto warning = failed ? " " + i18n::tr(utf8("Atenção: o computador não acompanhou e há falhas no áudio.")) : juce::String();
    if (!prefs::flag("gravar.clipe", true)) { // só o arquivo, sem canal nem clipe
        for (const auto& take : all)
            if (const auto saved = saveTake(take); saved.failed()) return report(saved, {});
        report(juce::Result::ok(), i18n::tr(utf8("Gravações guardadas: @, em #")).replace("@", juce::String(all.size())).replace("#", recordingsFolder().getFullPathName()) + warning);
        return;
    }
    Project next = project_;
    juce::String name;
    int clips = 0;
    for (const auto& take : all) {
        name = takeName(next, take.insert);
        int made = 0;
        if (mode_ == Mode::Pattern) { // no pattern, a gravação vira um canal, sem clipe na playlist
            made = arrange::addAudioChannel(next, take.sound, name) >= 0 ? 1 : 0;
            if (made > 0 && take.insert > 0 && take.insert < zest::kInserts) next.channels.back().config.insert = take.insert;
        } else {
            arrange::TakePlace place{takePunch_ ? juce::jmax(takeStart_, takeFrom_) : takeStart_, takeLoop_, project_.loopStart, project_.loopEnd,
                                     take.insert < zest::kInserts ? take.insert : 0, prefs::flag("gravar.grupos", true), {}};
            if (prefs::flag("gravar.nomes", true)) place.title = insertLabel(take.insert);
            made = arrange::addTakes(next, take.sound, name, place);
        }
        if (made == 0) break;
        clips += made;
    }
    if (clips == 0) return report(juce::Result::fail(utf8("Não há canal livre para guardar a gravação.")), {});
    checkpoint();
    project_ = std::move(next);
    channelListChanged();
    if (mode_ == Mode::Song) playlistPanel_.open();
    const auto what = all.size() == 1 ? name : i18n::tr(utf8("# gravações")).replace("#", juce::String(all.size()));
    auto text = i18n::tr(mode_ == Mode::Song ? "# na playlist." : "# no Channel rack.").replace("#", what);
    if (all.size() == 1 && clips > 1)
        text = i18n::tr(utf8("Tentativas na playlist: #. Para trocar a que toca: botão direito no ícone do clipe, Mais, Usar esta tentativa neste trecho.")).replace("#", juce::String(clips));
    report(juce::Result::ok(), text + warning);
}

/** "Voz 2" para o canal "Voz" do mixer; sem nome, "Gravação 2". */
juce::String MainComponent::takeName(const Project& project, int insert) const {
    const auto used = [&](const juce::String& name) { return std::any_of(project.channels.begin(), project.channels.end(), [&](const ChannelData& c) { return c.name == name; }); };
    const auto given = takeNames_.find(insert);
    if (given != takeNames_.end() && !used(given->second)) return given->second;
    const auto& own = project.insert(insert).name;
    const auto base = given != takeNames_.end() ? given->second : own.isEmpty() ? i18n::tr(utf8("Gravação")) : own;
    int number = 1;
    while (used(base + " " + juce::String(number))) ++number;
    return base + " " + juce::String(number);
}

juce::File MainComponent::recordingsFolder() const {
    const auto own = dataFolder();
    return own == juce::File() ? settingsFile("Gravados") : own.getChildFile("Gravados");
}

juce::Result MainComponent::saveTake(const Taken& take) {
    const auto folder = recordingsFolder();
    if (folder.createDirectory().failed()) return juce::Result::fail(utf8("Não foi possível criar a pasta."));
    const auto name = insertLabel(take.insert) + juce::Time::getCurrentTime().formatted(" %Y-%m-%d %H.%M.%S");
    return saveSound(*take.sound, folder.getNonexistentChildFile(juce::File::createLegalFileName(name), ".wav"), prefs::number("gravar.bits", 32));
}

/** Mixer › Gravação em disco: o que acontece com o que os canais armados gravam. */
void MainComponent::fillTakeOptions(MenuBuilder& m) {
    m.header(utf8("Opções¦gravação"));
    const auto option = [&m](const char* text, const char* key, bool fallback) { m.tick(utf8(text), prefs::flag(key, fallback), [key, fallback] { prefs::toggle(key, fallback); }); };
    option("Desarmar sozinho", "gravar.canais.desarma", false);
    option("Criar o clipe de áudio sozinho", "gravar.clipe", true);
    option("Compensar o atraso da entrada", "gravar.atraso", true);
    option("Dar nome às pistas da playlist", "gravar.nomes", true);
    option("Agrupar as tentativas gravadas em loop", "gravar.grupos", true);
    m.header("Formato¦gravação");
    const int bits = prefs::number("gravar.bits", 32);
    for (const auto& [value, text] : {std::pair{16, "16 bits, inteiro"}, {24, "24 bits, inteiro"}, {32, "32 bits, ponto flutuante"}})
        m.radio(text, bits == value, [v = value] { prefs::set("gravar.bits", v); });
}
