// Tap tempo: o BPM sai do intervalo entre os toques no botão.
#pragma once
#include <algorithm>
#include <deque>

class TapTempo {
public:
    /** Registra um toque no instante `seconds`. Devolve o BPM, ou 0 se ainda é o primeiro. */
    double tap(double seconds) {
        if (!times_.empty() && (seconds - times_.back() > 2.0 || seconds <= times_.back())) times_.clear();
        times_.push_back(seconds);
        while (times_.size() > 5) times_.pop_front(); // média dos últimos 4 intervalos
        if (times_.size() < 2) return 0;
        const double interval = (times_.back() - times_.front()) / static_cast<double>(times_.size() - 1);
        return std::clamp(60.0 / interval, 10.0, 522.0);
    }
    /** O último toque foi o segundo da série: é quando o tempo começa a mudar. */
    bool justStarted() const { return times_.size() == 2; }

private:
    std::deque<double> times_;
};
