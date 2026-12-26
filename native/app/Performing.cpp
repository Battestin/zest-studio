// O modo performance da Playlist, do lado do motor: começa e para com a música, manda cada disparo na hora e guarda o que
// foi tocado quando se está gravando. Quem decide o que toca é o live::Player.
#include "Ask.hpp"
#include "ClipWindows.hpp"
#include "MainComponent.hpp"

using theme::utf8;

/** A música vai começar: se o projeto está no modo performance, os clipes acesos já entram. */
void MainComponent::startPerforming() {
    if (mode_ != Mode::Song || !project_.performing || project_.songStart() <= 0) return;
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    clipsFrom_ = -1;
    player_.start(project_, engine_->position());
    playlist_.performingChanged();
}

void MainComponent::stopPerforming() {
    if (!player_.running()) return;
    if (clipsFrom_ >= 0) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) keepLaunches(engine_->position());
    }
    player_.stop();
    pads_.held.clear();
    sequenceDirty_ = true;
    playlist_.performingChanged();
}

/** A cada quadro: marca o que vem pela frente e liga ou desliga a gravação dos disparos. */
void MainComponent::followPerforming(float step) {
    if (!player_.running()) return;
    if (player_.advance(project_, step)) sequenceDirty_ = true;
    const bool recording = record_ && (recordKinds_ & kRecordClips) != 0;
    if (recording && clipsFrom_ < 0) clipsFrom_ = step;
    if (!recording && clipsFrom_ >= 0) keepLaunches(step);
    if (!recording) player_.forget(step - 64);
    playlist_.followLaunches();
}

/** O que foi disparado desde que a gravação ligou vira parte da música. */
void MainComponent::keepLaunches(float to) {
    const float from = std::exchange(clipsFrom_, -1.0f);
    if (to <= from) return;
    checkpoint();
    player_.keep(project_, from, to);
    sequenceDirty_ = true;
    playlist_.refresh();
    touched();
}

void MainComponent::sendSequence() {
    const juce::ScopedLock lock(engineLock_);
    if (!engine_) return;
    if (channelsDirty_) channelsDirty_ = !channelSync_.sync(project_, *engine_);
    sequenceDirty_ = channelsDirty_ || !engine_->setSequence(std::make_unique<zest::Sequence>(currentSequence()));
}

/** Um disparo: conta a partir de onde a música está agora, e o motor recebe a troca sem esperar o próximo quadro. */
void MainComponent::perform(const std::function<void(live::Player&, float now)>& how) {
    if (!player_.running()) return;
    float now = 0;
    {
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return;
        now = engine_->position();
    }
    how(player_, now);
    sendSequence();
    playlist_.repaint();
}

/** Cada oitava é uma pista, e cada nota dela, uma coluna; as últimas oito rolam as pistas e mudam o que as outras fazem. */
void MainComponent::playPad(int key, bool down) {
    if (key >= 120) {
        const int by = pads_.page ? 12 : 1;
        if (key == 125) pads_.scene = down;
        else if (key == 126) pads_.add = down;
        else if (key == 127) pads_.now = down;
        else if (!down) return;
        else if (key == 120) pads_.track = juce::jmax(0, pads_.track - by);
        else if (key == 121) pads_.track = juce::jmin(kTracks - 10, pads_.track + by);
        else if (key == 122) pads_.column = juce::jmax(0, pads_.column - by);
        else if (key == 123) pads_.column += by;
        else pads_.page = !pads_.page;
        return;
    }
    if (!down) {
        const auto held = pads_.held.find(key);
        if (held == pads_.held.end()) return;
        const auto tracks = std::move(held->second);
        pads_.held.erase(held);
        perform([this, &tracks](live::Player& player, float now) { player.release(project_, tracks, now); });
        return;
    }
    const int track = pads_.track + key / 12;
    auto which = live::inColumn(project_, pads_.column + key % 12);
    if (!pads_.scene && !pads_.add) which.erase(std::remove_if(which.begin(), which.end(), [this, track](size_t i) { return project_.clips[i].track != track; }), which.end());
    perform([&](live::Player& player, float now) {
        player.scene(project_, which, now, {playlist_.queueing(), pads_.now, pads_.scene && !pads_.add});
        pads_.held[key] = player.touched();
    });
}

/** Põe os marcadores que viram as colunas e o de começo, muda para a música e liga o modo performance. */
void MainComponent::prepareForPerformance() {
    ask::confirm(i18n::tr(utf8("O projeto vai ser ajustado para tocar ao vivo: os clipes vão para depois de uma área nova, no começo da playlist.")), {}, this, [this] {
        dialogs_.show(makeMarkersWindow([this](int count, float bars) {
            if (playing_) setPlaying(false);
            checkpoint();
            if (!live::prepare(project_, count, bars * static_cast<float>(project_.barSteps()), "Pad")) {
                undoOrRedo(false);
                return report(juce::Result::fail(utf8("Com esses marcadores a música passaria do tamanho máximo.")), {});
            }
            setMode(Mode::Song);
            playlist_.refresh();
            seek(0);
            sequenceDirty_ = true;
            touched();
            playlistPanel_.open();
        }));
    });
}
