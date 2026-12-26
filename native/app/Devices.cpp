// O que as configurações de MIDI e de áudio mudam: aparelhos ligados, canais MIDI com função própria e a placa de som.
#include "MainComponent.hpp"

using theme::utf8;

// ---------------- entradas MIDI ----------------

/** Um aparelho desligado aqui continua desligado na próxima vez. */
void MainComponent::useMidiInput(const juce::MidiDeviceInfo& device, bool on) {
    deviceManager.setMidiInputDeviceEnabled(device.identifier, on);
    auto off = juce::StringArray::fromLines(prefs::text("midi.desligados"));
    off.removeEmptyStrings();
    if (on) off.removeString(device.name);
    else off.addIfNotAlreadyThere(device.name);
    prefs::set("midi.desligados", off.joinIntoString("\n"));
}

/** Um teclado MPE manda cada nota num canal; o deslize dela vale até quatro oitavas. */
void MainComponent::setMpe(bool on) {
    mpe_ = on;
    prefs::set("midi.mpe", on);
}

/** Algumas notas não tocam o canal escolhido: cada tecla de um canal MIDI reservado faz uma coisa. Verdadeiro se foi o caso. */
bool MainComponent::playedReserved(int midi, int key, float velocity, bool down) {
    const auto is = [midi](const char* pref) { return prefs::number(pref, 0) == midi; };
    const int place = key - kFirstReservedNote; // a primeira tecla é o primeiro da lista
    if (is("midi.omni")) {
        if (!down) liveNoteOff(midi, key);
        else if (juce::isPositiveAndBelow(place, static_cast<int>(project_.channels.size()))) liveNoteOn(midi, key, velocity, {}, place);
        return true;
    }
    if (is("midi.marcadores")) {
        if (!down || !juce::isPositiveAndBelow(place, static_cast<int>(project_.markers.size()))) return true;
        setMode(Mode::Song);
        playlist_.setPlayhead(playPosition(), playing_);
        playlist_.seekTo(project_.markers[static_cast<size_t>(place)].step);
        return true;
    }
    if (is("midi.performance")) {
        if (project_.performing) { // os clipes da Playlist; parada, os pads não fazem nada
            if (player_.running()) playPad(key, down);
            return true;
        }
        const int pad = key - Performance::kFirstPadNote;
        if (down && juce::isPositiveAndBelow(pad, static_cast<int>(project_.patterns.size()))) performance_.press(pad, false);
        return true;
    }
    if (is("midi.mudos")) {
        if (down == prefs::flag("midi.mudos.soltar") || !juce::isPositiveAndBelow(place, static_cast<int>(project_.channels.size()))) return true;
        auto& muted = project_.channels[static_cast<size_t>(place)].muted;
        muted = !muted;
        channelsDirty_ = true;
        rack_.refresh();
        refreshChannelWindow();
        touched();
        return true;
    }
    return false;
}

/** Com "pegar o controle", o botão do aparelho só passa a mandar depois de cruzar o valor que está na tela. */
bool MainComponent::caught(int controller, float value) {
    auto& hold = holds_[controller];
    const float before = std::exchange(hold.last, value);
    const auto now = juce::Time::getMillisecondCounter();
    const bool mine = hold.caught && now - hold.at < 2000; // na mão até agora
    hold.at = now;
    if (!prefs::flag("midi.pegar") || mine) return hold.caught = true;
    hold.caught = false;
    for (const auto& link : project_.midiLinks) {
        if (link.controller != controller) continue;
        const float wanted = static_cast<float>(controlOf(link).share);
        const bool crossed = before >= 0 && (before - wanted) * (value - wanted) <= 0;
        hold.caught = hold.caught || crossed || std::abs(value - wanted) < 1.5f / 127;
    }
    return hold.caught;
}

// ---------------- a placa de som ----------------

/** Troca a placa inteira ou só um detalhe dela. O microfone fica como está. */
void MainComponent::changeAudio(const juce::AudioDeviceManager::AudioDeviceSetup& setup) {
    setPlaying(false);
    if (const auto error = deviceManager.setAudioDeviceSetup(setup, true); error.isNotEmpty()) report(juce::Result::fail(error), {});
    countChannels();
}

/** Sem nome: desliga a placa. */
void MainComponent::chooseOutput(const juce::String& type, const juce::String& name) {
    if (name.isEmpty()) {
        setPlaying(false);
        deviceManager.closeAudioDevice();
        return;
    }
    if (deviceManager.getCurrentAudioDeviceType() != type) deviceManager.setCurrentAudioDeviceType(type, true);
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.outputDeviceName = name;
    setup.useDefaultOutputChannels = true;
    setup.sampleRate = 0; // o que a placa nova preferir
    setup.bufferSize = 0;
    changeAudio(setup);
}

/** As escolhas da página de áudio que o motor precisa saber. */
void MainComponent::applyAudioChoices() {
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    engine_->setQuality(prefs::number("audio.qualidade", 3));
    engine_->setTransport(prefs::flag("audio.cortadas", true), prefs::flag("audio.zerar"));
    engine_->setSideInserts(prefs::number("audio.previa", 0), prefs::number("audio.metronomo", 0));
}

/** Com "soltar a placa", outros programas podem usá-la enquanto o Zest está atrás deles e parado. */
void MainComponent::shareCard() {
    const bool away = prefs::flag("audio.soltar") && !juce::Process::isForegroundProcess() && !playing_ && !audioTake_ && !latencyMeter_.running();
    if (away && !cardReleased_ && deviceManager.getCurrentAudioDevice() != nullptr) {
        deviceManager.closeAudioDevice();
        cardReleased_ = true;
    } else if (!away && std::exchange(cardReleased_, false)) {
        deviceManager.restartLastAudioDevice();
    }
}
