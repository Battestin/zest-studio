// O som que passa pela placa: a thread de áudio, as entradas (o microfone) e os pares de saídas.
// O microfone nunca abre sozinho: só depois que a pessoa escolhe uma entrada, arma um canal ou manda gravar.
#include "MainComponent.hpp"

using theme::utf8;

// ---------------- a thread de áudio ----------------

void MainComponent::prepareToPlay(int blockSize, double sampleRate) {
    // O JUCE chama isto com o callback de áudio parado.
    const juce::ScopedLock lock(engineLock_);
    const int room = juce::jmax(8192, blockSize * 2);
    inputs_.prepare(room);
    spare_.assign(static_cast<size_t>(room), 0.0f);
    howl_.prepare(sampleRate);
    countChannels();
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
    applyAudioChoices();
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
    if (latencyMeter_.running()) return playClick(info);
    for (int done = 0; done < info.numSamples; done += inputs_.room())
        playPart(buffer, info.startSample + done, juce::jmin(inputs_.room(), info.numSamples - done));
}

/** Medindo o atraso: só o estalo sai. */
void MainComponent::playClick(const juce::AudioSourceChannelInfo& info) {
    auto& buffer = *info.buffer;
    const float* in = inputChannels_.load() > 0 ? buffer.getReadPointer(0, info.startSample) : nullptr;
    std::array<float, 256> click{};
    for (int done = 0; done < info.numSamples; done += static_cast<int>(click.size())) {
        const int n = juce::jmin(static_cast<int>(click.size()), info.numSamples - done);
        latencyMeter_.process(in != nullptr ? in + done : nullptr, click.data(), n);
        // a entrada deste pedaço já foi lida: agora a saída pode ir por cima
        for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.copyFrom(c, info.startSample + done, click.data(), n);
    }
}

/** Copia o que a placa captou, antes que o motor escreva a música por cima. Devolve quantos canais chegaram. */
int MainComponent::readInputs(const juce::AudioBuffer<float>& buffer, int from, int frames) {
    if (testInput_) {
        float* tone = inputs_.channel(0);
        for (int i = 0; i < frames; ++i, testPhase_ += 440.0 / sampleRate_)
            tone[i] = 0.25f * static_cast<float>(std::sin(testPhase_ * juce::MathConstants<double>::twoPi));
        std::copy_n(tone, frames, inputs_.channel(1));
        inputs_.finish(2, frames, 1);
        return 2;
    }
    const int count = juce::jmin(inputChannels_.load(), buffer.getNumChannels(), InputFeed::kMost);
    for (int c = 0; c < count; ++c) std::copy_n(buffer.getReadPointer(c, from), frames, inputs_.channel(c));
    // só pode dar microfonia o que sai nas caixas
    inputs_.finish(count, frames, hearing_.load() ? howl_.process(inputs_.at(0), count, frames, taking_.load()) : 1.0f);
    return count;
}

void MainComponent::playPart(juce::AudioBuffer<float>& buffer, int from, int frames) {
    engine_->hear(inputs_.at(0), readInputs(buffer, from, frames));
    const int channels = juce::jlimit(1, buffer.getNumChannels(), outputChannels_.load());
    const int pairs = juce::jlimit(1, kMostPairs, channels / 2);
    const bool mono = channels < 2;
    std::array<float*, 2 * kMostPairs> outs{};
    for (int c = 0; c < buffer.getNumChannels(); ++c) {
        if (c >= 2) buffer.clear(c, from, frames); // nos dois primeiros o motor escreve; nos outros, soma
        if (c < 2 * pairs) outs[static_cast<size_t>(c)] = buffer.getWritePointer(c, from);
    }
    if (mono) outs[1] = spare_.data();
    engine_->playTo(outs.data(), pairs);
    syncSender_.heard(engine_->position()); // a posição no começo deste bloco
    engine_->process(outs[0], outs[1], frames);
    if (mono) // uma saída só: os dois lados juntos
        for (int i = 0; i < frames; ++i) outs[0][i] = 0.5f * (outs[0][i] + outs[1][i]);
    if (hushed_)
        for (int c = 0; c < channels; ++c) buffer.clear(c, from, frames);
    const float *left = outs[0], *right = mono ? outs[0] : outs[1];
    feed_.push(left, right, frames);
    audioLog_.push(left, right, frames);
    if (analyzed_ == 0) analyzer_.push(left, right, frames); // os outros canais do mixer chegam direto do motor
}

void MainComponent::countChannels() {
    auto* device = deviceManager.getCurrentAudioDevice();
    inputChannels_ = device != nullptr ? device->getActiveInputChannels().countNumberOfSetBits() : 0;
    outputChannels_ = device != nullptr ? device->getActiveOutputChannels().countNumberOfSetBits() : 2;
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

// ---------------- a placa ----------------

juce::File MainComponent::settingsFile(const char* name) {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio").getChildFile(name);
}

void MainComponent::saveDevices() {
    if (!rememberDevices) return;
    settingsFile("audio.xml").getParentDirectory().createDirectory();
    if (const auto xml = deviceManager.createStateXml()) xml->writeTo(settingsFile("audio.xml"));
    settingsFile("entrada.txt").replaceWithText(inputDevice_);
}

/** Os canais da placa aberta que o mixer pode usar. Placas virtuais dizem ter centenas: delas, só o primeiro par. */
int MainComponent::cardChannels(bool inputs) const {
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr) return 0;
    const int all = (inputs ? device->getInputChannelNames() : device->getOutputChannelNames()).size();
    return all > InputFeed::kMost ? 2 : all;
}

/** Abre os pares de saídas que os canais do mixer usam, além do primeiro. */
void MainComponent::openOutputs() {
    int last = 0;
    for (const auto& m : project_.inserts) last = juce::jmax(last, m.device);
    const int wanted = juce::jmin(2 * (last + 1), cardChannels(false), 2 * kMostPairs);
    if (wanted <= outputChannels_.load()) return;
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.useDefaultOutputChannels = false;
    setup.outputChannels.clear();
    setup.outputChannels.setRange(0, wanted, true);
    deviceManager.setAudioDeviceSetup(setup, false);
    countChannels();
}

/** Este canal do mixer passa a sair por outro par da placa (-1: nenhum). */
void MainComponent::chooseOutput(int insert, int pair) {
    checkpoint();
    project_.insert(insert).device = pair;
    openOutputs();
    mixerDirty_ = true;
    mixer_.refresh();
}

void MainComponent::fillOutputs(MenuBuilder& m, int insert) {
    const int now = project_.insert(insert).device;
    const auto channels = channelNames(false);
    if (auto* device = deviceManager.getCurrentAudioDevice()) m.header(inputLabel(device->getName()) + " - " + i18n::tr(utf8("estéreo")));
    for (int c = 0; c + 1 < channels.size(); c += 2)
        m.radio(channels[c] + " - " + channels[c + 1], now == c / 2, [this, insert, c] { chooseOutput(insert, c / 2); });
    m.line();
    m.radio("(nenhuma)", now < 0, [this, insert] { chooseOutput(insert, -1); });
}

// ---------------- as entradas ----------------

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

/** Liga a entrada de áudio, com os canais que o mixer usa. */
juce::Result MainComponent::openInput() {
    if (testInput_) return juce::Result::ok();
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    auto* device = deviceManager.getCurrentAudioDevice();
    if (type == nullptr || device == nullptr)
        return juce::Result::fail(utf8("Não há placa de som aberta. Veja OPÇÕES > Configurações de áudio."));
    int last = 1;
    for (const auto& m : project_.inserts) last = juce::jmax(last, m.input[0], m.input[1]);
    last = juce::jmin(last, InputFeed::kMost - 1);
    auto setup = deviceManager.getAudioDeviceSetup();
    const auto active = device->getActiveInputChannels();
    const bool same = inputDevice_.isEmpty() || setup.inputDeviceName == inputDevice_;
    if (same && !active.isZero() && active.getHighestBit() >= juce::jmin(last, device->getInputChannelNames().size() - 1)) return juce::Result::ok();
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
    setup.inputChannels.setRange(0, last + 1, true);
    const auto error = deviceManager.setAudioDeviceSetup(setup, false);
    device = deviceManager.getCurrentAudioDevice();
    if (error.isNotEmpty() || device == nullptr || device->getActiveInputChannels().isZero()) {
        deviceManager.setAudioDeviceSetup(before, false); // a música continua tocando
        countChannels();
        return juce::Result::fail(i18n::tr(utf8("Não foi possível abrir o microfone. ")) + error
                                  + i18n::tr(utf8("\nEscolha outra entrada. No Windows, confira em Configurações > Privacidade > "
                                         "Microfone se aplicativos de área de trabalho podem usá-lo.")));
    }
    inputDevice_ = setup.inputDeviceName;
    countChannels();
    return juce::Result::ok();
}

/** Alguma coisa precisa do microfone aberto? */
bool MainComponent::inputNeeded() const {
    if (latencyMeter_.running() || (audioTake_ && takesOutside_)) return true;
    return awake_ && std::any_of(project_.inserts.begin(), project_.inserts.end(), [](const MixerInsert& m) { return m.hasInput(); });
}

/** Fecha o microfone, a não ser que alguma coisa ainda precise dele. */
void MainComponent::closeInput() {
    auto* device = deviceManager.getCurrentAudioDevice();
    if (testInput_ || inputNeeded() || device == nullptr || device->getActiveInputChannels().isZero()) return;
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    deviceManager.setAudioDeviceSetup(setup, false);
    countChannels();
}

/** Alguma entrada mudou: o motor, os medidores e os botões acompanham. */
void MainComponent::inputsChanged() {
    hearing_ = monitoring();
    howl_.release();
    mixerDirty_ = true;
    closeInput();
    touched();
    mixer_.refresh();
    playlist_.repaint();
}

bool MainComponent::monitoring() const {
    return awake_ && std::any_of(project_.inserts.begin(), project_.inserts.end(), [](const MixerInsert& m) { return m.hears(); });
}

juce::String MainComponent::liveInput() const {
    const bool live = awake_ && std::any_of(project_.inserts.begin(), project_.inserts.end(), [](const MixerInsert& m) { return m.hasInput(); });
    return live ? inputDevice_ : juce::String();
}

/** O canal que recebe uma entrada quando ninguém disse qual: o escolhido no mixer ou o primeiro livre. */
int MainComponent::insertForInput() const {
    for (int i = 1; i < zest::kInserts; ++i)
        if (project_.insert(i).hasInput()) return i;
    const int now = project_.currentInsert;
    return now > 0 && now < zest::kInserts ? now : juce::jmax(1, rack::freeInsert(project_));
}

juce::Result MainComponent::chooseInput(const juce::String& name, int insert, std::array<int, 2> channels) {
    if (name.isEmpty()) {
        for (int i = 0; i < zest::kStrips; ++i)
            if (auto& m = project_.insert(i); m.hasInput() && (insert < 0 || i == insert)) {
                m.input = {-1, -1};
                m.armed = false;
            }
        inputsChanged();
        return juce::Result::ok();
    }
    if (insert < 0) insert = insertForInput();
    auto& m = project_.insert(insert);
    const auto device = inputDevice_;
    const auto channelsBefore = m.input;
    const bool wasAwake = std::exchange(awake_, true);
    inputDevice_ = name;
    m.input = channels;
    if (const auto opened = openInput(); opened.failed()) {
        inputDevice_ = device;
        m.input = channelsBefore;
        awake_ = wasAwake;
        if (inputNeeded()) openInput(); // a de antes volta
        inputsChanged();
        report(opened, {});
        return opened;
    }
    if (!testInput_ && cardChannels(true) == 1) m.input = {0, 0};
    m.armed = true; // como no FL: escolher a entrada já deixa o canal pronto para gravar
    saveDevices();
    inputsChanged();
    report(juce::Result::ok(), utf8("Entrada ligada. Aperte gravar para registrar o que ela captar."));
    return juce::Result::ok();
}

/** Prepara o canal do mixer para gravar, ou não grava mais nele. */
void MainComponent::armInsert(int insert, bool on) {
    auto& m = project_.insert(insert);
    if (m.armed == on) return;
    m.armed = on;
    if (on && m.hasInput()) {
        const bool wasAwake = std::exchange(awake_, true);
        if (const auto opened = openInput(); opened.failed()) {
            m.armed = false;
            awake_ = wasAwake;
            report(opened, {});
        }
    }
    inputsChanged();
}

void MainComponent::setListen(int insert, MixerInsert::Listen listen) {
    auto& m = project_.insert(insert);
    m.listen = listen;
    if (m.hears() && !std::exchange(awake_, true))
        if (const auto opened = openInput(); opened.failed()) {
            awake_ = false;
            report(opened, {});
        }
    inputsChanged();
}

/** Ouvir junto com a música, ou calar, as entradas ligadas. */
void MainComponent::setMonitoring(bool on) {
    if (on == monitoring()) return;
    if (on && liveInput().isEmpty()) {
        const auto name = !inputDevice_.isEmpty() ? inputDevice_ : testInput_ ? juce::String("Teste") : audioInputs()[0];
        if (name.isEmpty()) return report(juce::Result::fail(utf8("Nenhum microfone ou entrada de áudio foi encontrado.")), {});
        if (chooseInput(name, -1).failed()) return;
    }
    for (int i = 0; i < zest::kStrips; ++i)
        if (auto& m = project_.insert(i); m.hasInput() && m.hears() != on)
            m.listen = !on ? MixerInsert::Listen::Off : m.armed ? MixerInsert::Listen::Armed : MixerInsert::Listen::On;
    inputsChanged();
    report(juce::Result::ok(), utf8(on ? "Ouvindo a entrada. Use fones para não dar microfonia." : "Entrada desligada."));
}

/** O som das caixas voltou pelo microfone e começou a apitar: a entrada continua, mas não sai mais nas caixas. */
void MainComponent::stopHowl() {
    for (int i = 0; i < zest::kStrips; ++i)
        if (auto& m = project_.insert(i); m.hears()) m.listen = MixerInsert::Listen::Off;
    inputsChanged();
    ask::notice("Microfonia", utf8("O som das caixas estava voltando pelo microfone. Ele continua ligado e gravando, mas parou de sair nas caixas.\n\n"
                                   "Use fones e ligue de novo em Ouvir a entrada."), this);
}

/** O maior pico recente do que entra por aquele canal do mixer. */
float MainComponent::inputLevel(int insert) const {
    float level = 0;
    for (const int c : project_.insert(insert).input)
        if (c >= 0 && c < InputFeed::kMost) level = juce::jmax(level, inputLevels_[static_cast<size_t>(c)]);
    return level;
}

/** Os nomes que a placa dá aos canais; os que só dizem "channel 1" ficam "Entrada 1". */
juce::StringArray MainComponent::channelNames(bool inputs) const {
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr) return {};
    auto names = inputs ? device->getInputChannelNames() : device->getOutputChannelNames();
    names.removeRange(cardChannels(inputs), names.size());
    for (int i = 0; i < names.size(); ++i)
        if (names[i].containsIgnoreCase("channel") || names[i].containsOnly("0123456789"))
            names.set(i, i18n::tr(utf8(inputs ? "Entrada" : "Saída")) + " " + juce::String(i + 1));
    return names;
}

/** As entradas da placa aberta, em pares e uma a uma, as outras placas e "(nenhuma)", como no FL. */
void MainComponent::fillInputs(MenuBuilder& m, int insert, std::function<void()> then) {
    const auto now = project_.insert(insert).input;
    const bool any = project_.insert(insert).hasInput();
    const auto open = deviceManager.getAudioDeviceSetup().inputDeviceName;
    const auto channels = inputChannels_.load() > 0 ? channelNames(true) : juce::StringArray(); // com a entrada fechada, ninguém sabe os canais dela
    const auto entry = [&](const juce::String& device, const juce::String& text, std::array<int, 2> which) {
        const bool on = any && device == inputDevice_ && (now == which || channels.isEmpty());
        m.radio(text, on, [this, insert, device, which, then] {
            if (chooseInput(device, insert, which).wasOk() && then) then();
        });
    };
    juce::StringArray others;
    for (const auto& name : audioInputs()) {
        if (name != open || channels.isEmpty()) {
            others.add(name);
            continue;
        }
        if (channels.size() > 1) m.header(inputLabel(name) + " - " + i18n::tr(utf8("estéreo")));
        for (int c = 0; c + 1 < channels.size(); c += 2) entry(name, channels[c] + " - " + channels[c + 1], {c, c + 1});
        m.header(inputLabel(name) + " - " + i18n::tr("mono"));
        for (int c = 0; c < channels.size(); ++c) entry(name, channels[c], {c, c});
    }
    if (!others.isEmpty()) m.header(channels.isEmpty() ? "Entradas de áudio" : "Outras placas");
    for (const auto& name : others) entry(name, inputLabel(name), {0, 1});
    m.line();
    m.radio("(nenhuma)", !any, [this, insert] { chooseInput({}, insert); });
}

/** De que ponto do canal a gravação é tirada, e quando a entrada dele é ouvida. */
void MainComponent::fillPickup(MenuBuilder& m, int insert) {
    static constexpr std::array<const char*, 6> kPlaces{"Só a entrada externa", "Entrada externa e do mixer", "Depois dos efeitos",
                                                        "Depois do equalizador", "Depois do volume e do pan", "Depois do canal"};
    const auto& now = project_.insert(insert);
    for (size_t i = 0; i < kPlaces.size(); ++i)
        m.radio(kPlaces[i], now.pickup == static_cast<zest::Pickup>(i), [this, insert, i] {
            project_.insert(insert).pickup = static_cast<zest::Pickup>(i);
            inputsChanged();
        });
    m.header("Ouvir a entrada externa");
    m.radio("Desligado¦entrada", now.listen == MixerInsert::Listen::Off, [this, insert] { setListen(insert, MixerInsert::Listen::Off); });
    m.radio("Quando armado", now.listen == MixerInsert::Listen::Armed, [this, insert] { setListen(insert, MixerInsert::Listen::Armed); });
    m.radio("Ligado¦entrada", now.listen == MixerInsert::Listen::On, [this, insert] { setListen(insert, MixerInsert::Listen::On); });
}

/** A página de áudio das configurações mexe na entrada que está ligada. */
InputControl MainComponent::inputControl() {
    const auto live = [this]() -> MixerInsert& { return project_.insert(insertForInput()); };
    InputControl c;
    c.devices = [this] { return audioInputs(); };
    c.current = [this] { return liveInput(); };
    c.pick = [this](const juce::String& name) { chooseInput(name, -1); };
    c.mode = [live] {
        const auto input = live().input;
        return input[0] != input[1] || input[0] < 0 ? 0 : input[0] == 0 ? 1 : 2;
    };
    c.setMode = [this, live](int mode) {
        if (!live().hasInput()) return;
        live().input = mode == 0 ? std::array{0, 1} : mode == 1 ? std::array{0, 0} : std::array{1, 1};
        inputsChanged();
    };
    c.monitoring = [this] { return monitoring(); };
    c.toggleMonitor = [this] { setMonitoring(!monitoring()); };
    c.level = [this] { return *std::max_element(inputLevels_.begin(), inputLevels_.end()); };
    return c;
}

// ---------------- o atraso da placa ----------------

juce::File MainComponent::latencyFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio/latencia.txt");
}

void MainComponent::measureLatency() {
    if (latencyMeter_.running() || audioTake_) return;
    setPlaying(false);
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
