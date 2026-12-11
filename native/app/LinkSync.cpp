#include "LinkSync.hpp"

#if ZEST_LINK
#include <ableton/Link.hpp>

struct LinkSync::Session {
    ableton::Link link{120.0};
};

LinkSync::LinkSync() = default;
LinkSync::~LinkSync() = default;
bool LinkSync::available() { return true; }

void LinkSync::enable(bool on, double tempo) {
    if (!on) {
        session_.reset(); // desligado, nada fica na rede
        return;
    }
    if (session_ == nullptr) {
        session_ = std::make_unique<Session>();
        auto state = session_->link.captureAppSessionState();
        state.setTempo(tempo, session_->link.clock().micros());
        session_->link.commitAppSessionState(state);
        session_->link.enableStartStopSync(true);
        session_->link.enable(true);
    }
}
bool LinkSync::enabled() const { return session_ != nullptr; }
int LinkSync::peers() const { return session_ ? static_cast<int>(session_->link.numPeers()) : 0; }
double LinkSync::tempo() const { return session_ ? session_->link.captureAppSessionState().tempo() : 0.0; }
void LinkSync::setTempo(double bpm) {
    if (!session_) return;
    auto state = session_->link.captureAppSessionState();
    state.setTempo(bpm, session_->link.clock().micros());
    session_->link.commitAppSessionState(state);
}
bool LinkSync::playing() const { return session_ && session_->link.captureAppSessionState().isPlaying(); }
void LinkSync::setPlaying(bool playing) {
    if (!session_) return;
    auto state = session_->link.captureAppSessionState();
    state.setIsPlaying(playing, session_->link.clock().micros());
    session_->link.commitAppSessionState(state);
}
double LinkSync::secondsToNextBar() const {
    if (!session_) return 0;
    const auto state = session_->link.captureAppSessionState();
    const double phase = state.phaseAtTime(session_->link.clock().micros(), 4.0);
    return (4.0 - phase) * 60.0 / state.tempo();
}

#else

struct LinkSync::Session {};
LinkSync::LinkSync() = default;
LinkSync::~LinkSync() = default;
bool LinkSync::available() { return false; }
void LinkSync::enable(bool, double) {}
bool LinkSync::enabled() const { return false; }
int LinkSync::peers() const { return 0; }
double LinkSync::tempo() const { return 0; }
void LinkSync::setTempo(double) {}
bool LinkSync::playing() const { return false; }
void LinkSync::setPlaying(bool) {}
double LinkSync::secondsToNextBar() const { return 0; }

#endif
