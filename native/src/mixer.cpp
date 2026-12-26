// O mixer do motor: ligações entre canais, compensação de atraso, efeitos, equalizador e saídas.
#include "zest/engine.hpp"
#include <chrono>
#include <utility>

namespace zest {
namespace {

std::size_t at(int i) { return static_cast<std::size_t>(i); }

bool isStrip(int insert) { return insert >= 0 && insert < kStrips; }
bool isSlot(int insert, int slot) { return isStrip(insert) && slot >= 0 && slot < kSlots; }

bool sounds(const EqCurve& eq) {
    for (const auto& band : eq)
        if (band.gain != 0) return true;
    return false;
}

} // namespace

// ---------------- controle ----------------

bool Engine::sendTo(Command::Type type, int insert, int slot, int key, float a, float b) {
    Command c{type};
    c.index = insert;
    c.slot = slot;
    c.key = key;
    c.a = a;
    c.b = b;
    return send(c);
}

bool Engine::setInsert(int insert, float volume, float pan) {
    return isStrip(insert) && sendTo(Command::Type::Insert, insert, 0, 0, std::clamp(volume, 0.0f, 4.0f), std::clamp(pan, -1.0f, 1.0f));
}
bool Engine::setEq(int insert, const EqCurve& eq) {
    if (!isStrip(insert)) return false;
    Command c{Command::Type::Eq};
    c.index = insert;
    c.eq = eq;
    for (auto& band : c.eq) {
        band.gain = std::clamp(band.gain, -kMaxEqDb, kMaxEqDb);
        band.frequency = std::clamp(band.frequency, kEqLowest, eqFrequency(1));
        band.width = std::clamp(band.width, 0.0f, 1.0f);
    }
    return send(c);
}
bool Engine::setEffect(int insert, int slot, std::unique_ptr<Effect> effect) {
    if (!isSlot(insert, slot)) return false;
    if (effect) effect->prepare(sampleRate_);
    Command c{Command::Type::Effect};
    c.index = insert;
    c.slot = slot;
    c.effect = effect.get();
    if (!send(c)) return false;
    known_[at(insert)].effects[at(slot)] = effect.release();
    known_[at(insert)].bypass[at(slot)] = false;
    replan();
    return true;
}
bool Engine::setEffectParam(int insert, int slot, int param, float value) {
    return isSlot(insert, slot) && sendTo(Command::Type::Param, insert, slot, param, value);
}
bool Engine::setEffectBypass(int insert, int slot, bool bypassed) {
    if (!isSlot(insert, slot) || !sendTo(Command::Type::Bypass, insert, slot, bypassed ? 1 : 0)) return false;
    known_[at(insert)].bypass[at(slot)] = bypassed;
    replan();
    return true;
}
bool Engine::setEffectsOn(int insert, bool on) {
    if (!isStrip(insert) || !sendTo(Command::Type::Chain, insert, 0, on ? 1 : 0)) return false;
    known_[at(insert)].chain = on;
    replan();
    return true;
}
bool Engine::setEffectMix(int insert, int slot, float mix) {
    return isSlot(insert, slot) && sendTo(Command::Type::Mix, insert, slot, 0, std::clamp(mix, 0.0f, 1.0f));
}
bool Engine::setShape(int insert, bool invert, bool swap, float separation) {
    return isStrip(insert) && sendTo(Command::Type::Shape, insert, invert ? 1 : 0, swap ? 1 : 0, std::clamp(separation, -1.0f, 1.0f));
}
bool Engine::moveEffect(int insert, int from, int to) {
    if (!isSlot(insert, from) || !isSlot(insert, to) || !sendTo(Command::Type::Move, insert, from, to)) return false;
    auto& known = known_[at(insert)];
    for (int i = from; i != to; i += to > from ? 1 : -1) {
        const int next = i + (to > from ? 1 : -1);
        std::swap(known.effects[at(i)], known.effects[at(next)]);
        std::swap(known.bypass[at(i)], known.bypass[at(next)]);
    }
    replan();
    return true;
}
bool Engine::setRouting(const Routing& routing) {
    std::vector<int> order;
    if (!routingOrder(routing, order)) return false;
    for (const auto& link : routing.links)
        if (!(link.level >= 0)) return false;
    auto before = std::exchange(routing_, routing);
    order_.swap(order);
    if (replan(true)) return true;
    routing_ = std::move(before);
    order_.swap(order);
    return false;
}
bool Engine::setRouteLevel(int from, int to, float level) {
    auto* link = const_cast<Routing::Link*>(routing_.find(from, to)); // o de `routing_`, que é nosso
    if (link == nullptr) return false;
    level = std::clamp(level, 0.0f, kMaxRoute);
    if (!sendTo(Command::Type::RouteLevel, from, to, 0, level)) return false;
    link->level = level;
    return true;
}
bool Engine::setMute(int insert, bool muted) { return isStrip(insert) && sendTo(Command::Type::Mute, insert, 0, muted ? 1 : 0); }
bool Engine::setCurrent(int insert) { return insert < kInserts && sendTo(Command::Type::Current, insert); }
bool Engine::setDelay(int insert, int samples, LatencyBypass bypass) {
    if (!isStrip(insert)) return false;
    const int most = static_cast<int>(kMaxTrackDelay * sampleRate_);
    auto& known = known_[at(insert)];
    const auto before = known;
    known.delay = std::clamp(samples, -most, most);
    known.live = bypass;
    if (replan(before.live != bypass)) return true;
    known = before;
    return false;
}
bool Engine::setCompensation(bool automatic) {
    const bool before = std::exchange(automatic_, automatic);
    if (replan()) return true;
    automatic_ = before;
    return false;
}
bool Engine::setLateAutomation(bool on) { return sendTo(Command::Type::LateAutomation, 0, 0, on ? 1 : 0); }
bool Engine::setRecording(bool on) { return sendTo(Command::Type::Recording, 0, 0, on ? 1 : 0); }
bool Engine::setDevice(int insert, int pair, bool together) {
    if (!isStrip(insert) || pair >= static_cast<int>(outLimit_.size()) || !sendTo(Command::Type::Device, insert, 0, pair)) return false;
    known_[at(insert)].device = pair;
    known_[at(insert)].together = together;
    replan();
    return true;
}
bool Engine::setInput(int insert, int left, int right, bool heard) {
    if (!isStrip(insert) || !sendTo(Command::Type::Input, insert, left, right, heard ? 1.0f : 0.0f)) return false;
    auto& known = known_[at(insert)];
    known.input = left >= 0 || right >= 0;
    replan();
    return true;
}
bool Engine::record(int insert, Tap* tap, Pickup where, bool always) {
    if (!isStrip(insert)) return false;
    Command c{Command::Type::Record};
    c.index = insert;
    c.slot = static_cast<int>(where);
    c.key = always ? 1 : 0;
    c.tap = tap;
    return watch(insert) && send(c);
}
void Engine::setTap(Tap* tap, int insert) {
    if (isStrip(insert)) watch(insert);
    tap_.store(tap, std::memory_order_release);
    tapInsert_.store(insert, std::memory_order_release);
}
/** Quem alguém ouve toca sempre, nem que seja silêncio. */
bool Engine::watch(int insert) {
    known_[at(insert)].watched = true;
    return replan();
}

/**
 * Compensação de atraso: se um caminho passa por um plugin que atrasa o som, os outros caminhos
 * que se juntam a ele esperam o mesmo tanto.
 */
Engine::Delays Engine::delaysNow() const {
    Delays d;
    // só entra na conta quem pode ter som: centenas de canais vazios gastariam memória e tempo à toa
    auto& used = d.used;
    used[0] = used[at(kCurrent)] = true;
    if (coming_ >= 0) used[at(coming_)] = true;
    for (const int insert : channelInsert_)
        if (insert >= 0) used[at(insert)] = true;
    for (const auto* side : {&auditionInsert_, &clickInsert_})
        if (const int insert = side->load(std::memory_order_relaxed); insert > 0 && insert < kInserts) used[at(insert)] = true;
    std::vector<std::vector<const Routing::Link*>> links(at(kStrips));
    for (const auto& link : routing_.links) links[at(link.from)].push_back(&link);
    std::vector<std::vector<const Routing::Key*>> keys(at(kStrips));
    for (const auto& key : routing_.keys) keys[at(key.insert)].push_back(&key);
    const auto silent = [this](int insert) { return std::find(routing_.silent.begin(), routing_.silent.end(), insert) != routing_.silent.end(); };
    const auto delayOf = [](const Known& k, int e) {
        return k.effects[at(e)] != nullptr && k.chain && !k.bypass[at(e)] ? std::max(0, k.effects[at(e)]->latency()) : 0;
    };
    for (const int i : order_) {
        const auto& known = known_[at(i)];
        used[at(i)] = used[at(i)] || known.input || known.watched;
        int before = 0; // o que os efeitos anteriores atrasam
        for (int e = 0; e < kSlots; ++e) {
            if (known.effects[at(e)] == nullptr) continue;
            used[at(i)] = true;
            for (const auto* key : keys[at(i)]) // o insert inteiro espera pelo sinal que comanda o plugin
                if (key->slot == e) d.arrives[at(i)] = std::max(d.arrives[at(i)], d.leaves[at(key->source)] - before);
            if (automatic_) before += delayOf(known, e);
        }
        d.leaves[at(i)] = d.arrives[at(i)] + before + std::max(0, -known.delay);
        if (!used[at(i)] || silent(i)) continue;
        for (const auto* link : links[at(i)]) {
            used[at(link->to)] = true;
            d.arrives[at(link->to)] = std::max(d.arrives[at(link->to)], d.leaves[at(i)]);
        }
    }
    using Wait = Delays::Wait;
    const auto wait = [&d](Wait::Kind kind, int insert, int other, int samples) {
        if (samples > 0) d.waits.push_back({kind, insert, other, samples});
    };
    for (int i = 0; i < kStrips; ++i) {
        if (!used[at(i)]) continue;
        const auto& known = known_[at(i)];
        wait(Wait::Direct, i, 0, d.arrives[at(i)]);
        wait(Wait::Late, i, 0, known.delay);
        int before = 0;
        for (int e = 0; e < kSlots; ++e) {
            const int own = delayOf(known, e);
            wait(Wait::Dry, i, e, own);
            for (const auto* key : keys[at(i)])
                if (key->slot == e) wait(Wait::Key, i, e, d.arrives[at(i)] + before - d.leaves[at(key->source)]);
            if (automatic_) before += own;
        }
        if (known.live == LatencyBypass::Always || silent(i)) continue;
        for (const auto* link : links[at(i)]) wait(Wait::Path, i, link->to, d.arrives[at(link->to)] - d.leaves[at(i)]);
        if (i != 0 && known.device >= 0 && known.together) wait(Wait::Device, i, 0, d.leaves[0] - d.leaves[at(i)]);
    }
    return d;
}

bool Engine::replan(bool routed) {
    auto now = delaysNow();
    const auto same = [](const Delays::Wait& a, const Delays::Wait& b) { return a.sameUse(b) && a.samples == b.samples; };
    if (!routed && !stale_ && now.leaves == delays_.leaves && now.arrives == delays_.arrives && now.used == delays_.used
        && std::equal(now.waits.begin(), now.waits.end(), delays_.waits.begin(), delays_.waits.end(), same))
        return true;
    auto plan = std::make_unique<Plan>();
    for (const int insert : order_)
        if (now.used[at(insert)]) plan->order.push_back(insert);
    plan->waits = now.waits;
    plan->lines.resize(now.waits.size());
    for (const int insert : routing_.silent) plan->strips[at(insert)].silent = true;
    for (int i = 0; i < kStrips; ++i) {
        auto& strip = plan->strips[at(i)];
        strip.arrives = now.arrives[at(i)];
        strip.live = known_[at(i)].live == LatencyBypass::Live;
    }
    for (const auto& link : routing_.links) {
        if (!now.used[at(link.from)]) continue;
        Plan::Path path;
        path.to = link.to;
        path.pre = link.pre;
        path.level.prepare(sampleRate_);
        path.level.snap(std::min(link.level, kMaxRoute));
        plan->strips[at(link.from)].paths.push_back(path);
    }
    for (const auto& key : routing_.keys) plan->strips[at(key.insert)].keys.push_back({key.slot, key.source});
    for (std::size_t w = 0; w < now.waits.size(); ++w) {
        const auto& wait = now.waits[w];
        auto& line = plan->lines[w];
        line.left.assign(at(wait.samples), 0.0f);
        line.right.assign(at(wait.samples), 0.0f);
        line.quiet = wait.samples;
        auto& strip = plan->strips[at(wait.insert)];
        switch (wait.kind) {
            case Delays::Wait::Direct: strip.direct = &line; break;
            case Delays::Wait::Late: strip.late = &line; break;
            case Delays::Wait::Device: strip.device = &line; break;
            case Delays::Wait::Dry: strip.dries.push_back({wait.other, &line}); break;
            case Delays::Wait::Key:
                for (auto& key : strip.keys)
                    if (key.slot == wait.other) key.line = &line;
                break;
            case Delays::Wait::Path:
                for (auto& path : strip.paths)
                    if (path.to == wait.other) path.line = &line;
                break;
        }
    }
    Command c{Command::Type::Plan};
    c.plan = plan.get();
    if (!send(c)) {
        stale_ = stale_ || !routed; // as ligações novas, quem pediu manda de novo
        return false;
    }
    plan.release();
    delays_ = std::move(now);
    stale_ = false;
    return true;
}

void Engine::collectGarbage() {
    sweep();
    replan(); // um plugin pode ter mudado de atraso, ou o último plano não coube na fila
}
void Engine::flush() {
    applyCommands();
    collectGarbage();
    applyCommands();
    sweep();
}

// ---------------- áudio ----------------

bool Engine::DelayLine::process(float* l, float* r, int frames, bool through) {
    bool arriving = false, leaving = false;
    for (int i = 0; i < frames && !arriving; ++i) arriving = l[i] != 0 || r[i] != 0;
    if (!arriving && empty()) return false;
    const int size = static_cast<int>(left.size());
    for (int i = 0; i < frames; ++i) {
        const float inL = l[i], inR = r[i];
        quiet = inL == 0 && inR == 0 ? std::min(quiet + 1, size) : 0;
        if (!through) {
            l[i] = left[at];
            r[i] = right[at];
            leaving = leaving || l[i] != 0 || r[i] != 0;
        }
        left[at] = inL;
        right[at] = inR;
        if (++at == left.size()) at = 0;
    }
    return through ? arriving : leaving;
}

/** Passa a usar as ligações novas; o que já estava andando continua de onde estava. */
void Engine::adopt(Plan* next) {
    if (plan_ != nullptr) {
        for (std::size_t i = 0; i < next->strips.size(); ++i)
            for (auto& path : next->strips[i].paths) {
                const Plan::Path* same = nullptr;
                for (const auto& old : plan_->strips[i].paths)
                    if (old.to == path.to) same = &old;
                if (started_) path.level.current = same != nullptr ? same->level.current : 0.0f; // uma ligação nova entra subindo
            }
        auto& old = plan_->waits;
        std::size_t from = 0;
        for (std::size_t w = 0; w < next->waits.size(); ++w) {
            const auto& wait = next->waits[w];
            while (from < old.size() && old[from].insert < wait.insert) ++from;
            for (std::size_t o = from; o < old.size() && old[o].insert == wait.insert; ++o)
                if (old[o].sameUse(wait) && old[o].samples == wait.samples) {
                    std::swap(next->lines[w], plan_->lines[o]);
                    break;
                }
        }
        Garbage g;
        g.plan = plan_;
        garbage_.push(g);
    }
    for (const int insert : next->order) {
        auto& s = strips_[at(insert)];
        if (s.turn != turn_) s.wake();
        s.turn = turn_ + 1;
    }
    ++turn_;
    plan_ = next;
    if (sequence_)
        for (auto& lane : sequence_->automation)
            if (lane.slot == -1 && lane.param >= kStripRoute) lane.isApplied = false;
}

double Engine::lateSteps(int insert, int slot) const {
    if (!lateAutomation_ || !isStrip(insert)) return 0;
    const auto& s = strips_[at(insert)];
    int samples = plan_->strips[at(insert)].arrives;
    if (s.running > 0)
        for (int e = 0; e < (slot < 0 ? kSlots : std::min(slot, kSlots)); ++e)
            if (s.effects[at(e)] != nullptr && !s.bypass[at(e)]) samples += std::max(0, s.effects[at(e)]->latency());
    return samples * stepsPerSample_;
}

void Engine::setStripControl(int insert, int control, float value, bool snap) {
    auto& s = strips_[at(insert)];
    if (control == kStripVolume || control == kStripPan) {
        (control == kStripVolume ? s.volume : s.pan) = value;
        panGains(s.volume, s.pan, s.left.target, s.right.target, flatPan_.load(std::memory_order_relaxed));
        if (snap) {
            s.left.snap(s.left.target);
            s.right.snap(s.right.target);
        }
    } else if (control == kStripSeparation) {
        s.separation.target = value;
        if (snap) s.separation.snap(value);
    } else if (control == kStripOn) {
        s.audible.target = value >= 0.5f ? 1.0f : 0.0f;
        if (snap) s.audible.snap(s.audible.target);
    } else if (control >= kStripRoute) {
        for (auto& path : plan_->strips[at(insert)].paths)
            if (path.to == control - kStripRoute) {
                path.level.target = std::clamp(value, 0.0f, kMaxRoute);
                if (snap) path.level.snap(path.level.target);
            }
    } else if (control >= kStripEqGain && control < kStripEqWidth + kEqBands) {
        const int which = control - kStripEqGain;
        auto& band = s.wanted[at(which % kEqBands)];
        if (which < kEqBands) band.gain = std::clamp(value, -kMaxEqDb, kMaxEqDb);
        else if (which < 2 * kEqBands) band.frequency = std::clamp(value, kEqLowest, eqFrequency(1));
        else band.width = std::clamp(value, 0.0f, 1.0f);
        tuneEq(s, snap);
    }
}

/** Leva o equalizador ao que foi pedido: na hora, com `snap`, ou deslizando. */
void Engine::tuneEq(Strip& s, bool snap) {
    for (int b = 0; b < kEqBands; ++b) {
        auto& now = s.eq[at(b)];
        const auto& to = s.wanted[at(b)];
        if (snap) now = to;
        else if (now.gain == 0) now = {0, to.frequency, to.width}; // uma faixa parada não se ouve andando
        if (snap || now.gain != 0)
            for (auto& side : s.filters) setBand(side[b], b, now, sampleRate_);
    }
    s.eqMoving = !(s.eq[0] == s.wanted[0] && s.eq[1] == s.wanted[1] && s.eq[2] == s.wanted[2]);
    s.eqOn = s.eqMoving || sounds(s.eq);
}

void Engine::runEq(Strip& s, float* l, float* r, int frames) {
    if (!s.eqOn) return;
    if (s.eqMoving) { // refaz os filtros um pouco mais perto do pedido a cada fatia
        const float part = 1 - std::exp(-static_cast<float>(frames) / (0.01f * sampleRate_));
        s.eqMoving = false;
        for (int b = 0; b < kEqBands; ++b) {
            auto& now = s.eq[at(b)];
            const auto& to = s.wanted[at(b)];
            if (now == to) continue;
            now.gain += (to.gain - now.gain) * part;
            now.frequency *= std::pow(to.frequency / now.frequency, part);
            now.width += (to.width - now.width) * part;
            const bool there = std::fabs(to.gain - now.gain) < 0.005f && std::fabs(to.frequency - now.frequency) < 0.001f * to.frequency
                               && std::fabs(to.width - now.width) < 0.0005f;
            if (there) now = to;
            else s.eqMoving = true;
            for (auto& side : s.filters) {
                setBand(side[b], b, now, sampleRate_);
                if (now.gain == 0) side[b].reset();
            }
        }
        s.eqOn = s.eqMoving || sounds(s.eq);
    }
    for (int b = 0; b < kEqBands; ++b) {
        if (s.eq[at(b)].gain == 0) continue;
        auto &left = s.filters[0][b], &right = s.filters[1][b];
        for (int i = 0; i < frames; ++i) {
            l[i] = left.process(l[i]);
            r[i] = right.process(r[i]);
        }
    }
}

void Engine::clearStrips() {
    for (const int index : plan_->order) {
        auto& s = strips_[at(index)];
        s.fed = false;
        if (!std::exchange(s.dirty, false)) continue;
        s.bufferL.fill(0); // inteiros: a fatia seguinte pode ser maior do que esta
        s.bufferR.fill(0);
    }
}

void Engine::capture(const Strip& s, Pickup where, const float* l, const float* r, int frames) {
    if (s.recorder == nullptr || s.pickup != where || (!rolling_ && !s.recordAlways)) return;
    const float *left = s.heard ? nullptr : input(s.inLeft), *right = s.heard ? nullptr : input(s.inRight);
    if (where == Pickup::Input || (left == nullptr && right == nullptr)) {
        s.recorder->push(l, r, frames);
        return;
    }
    std::array<float, kBlock> bothL, bothR;
    for (int i = 0; i < frames; ++i) {
        bothL[at(i)] = l[i] + (left != nullptr ? left[i] : 0);
        bothR[at(i)] = r[i] + (right != nullptr ? right[i] : 0);
    }
    s.recorder->push(bothL.data(), bothR.data(), frames);
}

/** O que a placa captou entra nos canais que a ouvem. */
void Engine::takeInputs(int frames) {
    for (const int index : plan_->order) {
        auto& s = strips_[at(index)];
        if (s.inLeft < 0 && s.inRight < 0 && s.recorder == nullptr) continue;
        const float *left = input(s.inLeft), *right = input(s.inRight);
        for (int i = 0; i < frames; ++i) {
            sendL_[at(i)] = left != nullptr ? left[i] : 0;
            sendR_[at(i)] = right != nullptr ? right[i] : 0;
        }
        capture(s, Pickup::Input, sendL_.data(), sendR_.data(), frames);
        if (!s.heard || (left == nullptr && right == nullptr)) continue;
        s.fed = true;
        for (int i = 0; i < frames; ++i) {
            s.bufferL[at(i)] += sendL_[at(i)];
            s.bufferR[at(i)] += sendR_[at(i)];
        }
    }
}

void Engine::runEffects(int index, float* l, float* r, int frames) {
    auto& s = strips_[at(index)];
    if (s.running == 0) return;
    const auto& plan = plan_->strips[at(index)];
    const bool timed = measuring_.load(std::memory_order_relaxed);
    for (int slot = 0; slot < kSlots; ++slot) {
        const auto e = at(slot);
        if (s.effects[e] == nullptr || s.bypass[e]) continue;
        auto& mix = s.mix[e];
        const bool blend = mix.target < 1 || mix.current < 0.9999f;
        if (blend) {
            std::copy_n(l, frames, dryL_.begin());
            std::copy_n(r, frames, dryR_.begin());
        }
        for (const auto& dry : plan.dries) // guarda sempre, para o som de antes já estar lá quando a mistura descer
            if (dry.slot == slot) {
                if (!blend) {
                    std::copy_n(l, frames, dryL_.begin());
                    std::copy_n(r, frames, dryR_.begin());
                }
                dry.line->process(dryL_.data(), dryR_.data(), frames);
            }
        const auto began = timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        const Plan::Key* key = nullptr;
        for (const auto& k : plan.keys)
            if (k.slot == slot) key = &k;
        if (key != nullptr) {
            const float* keyL = strips_[at(key->source)].bufferL.data();
            const float* keyR = strips_[at(key->source)].bufferR.data();
            if (key->line != nullptr) {
                std::copy_n(keyL, frames, keyL_.begin());
                std::copy_n(keyR, frames, keyR_.begin());
                key->line->process(keyL_.data(), keyR_.data(), frames);
                keyL = keyL_.data();
                keyR = keyR_.data();
            }
            s.effects[e]->processKeyed(l, r, keyL, keyR, frames);
        } else {
            s.effects[e]->process(l, r, frames);
        }
        if (timed) {
            const auto spent = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began).count();
            cost_[at(index)][e].fetch_add(static_cast<std::uint32_t>(spent), std::memory_order_relaxed);
        }
        if (blend)
            for (int i = 0; i < frames; ++i) {
                const float m = mix.next();
                l[i] = dryL_[at(i)] + (l[i] - dryL_[at(i)]) * m;
                r[i] = dryR_[at(i)] + (r[i] - dryR_[at(i)]) * m;
            }
    }
}

/** O som pronto do canal segue para os que o recebem e para as saídas da placa. */
void Engine::sendOut(int index, const float* l, const float* r, int frames) {
    auto& plan = plan_->strips[at(index)];
    const bool through = plan.live && (recording_ || !playing_);
    const auto waited = [&](DelayLine* line) { return line == nullptr || line->process(sendL_.data(), sendR_.data(), frames, through); };
    for (auto& path : plan.paths) {
        auto& level = path.level;
        const bool closed = level.target <= 0 && level.current < 1e-5f;
        if (closed) level.snap(0);
        if (closed && (path.line == nullptr || path.line->empty())) continue;
        const float *fromL = path.pre ? preL_.data() : l, *fromR = path.pre ? preR_.data() : r;
        if (std::fabs(level.target - level.current) < 1e-6f) {
            level.snap(level.target);
            for (int i = 0; i < frames; ++i) {
                sendL_[at(i)] = fromL[i] * level.current;
                sendR_[at(i)] = fromR[i] * level.current;
            }
        } else {
            for (int i = 0; i < frames; ++i) {
                const float gain = level.next();
                sendL_[at(i)] = fromL[i] * gain;
                sendR_[at(i)] = fromR[i] * gain;
            }
        }
        waited(path.line);
        auto& to = strips_[at(path.to)];
        to.fed = true;
        for (int i = 0; i < frames; ++i) {
            to.bufferL[at(i)] += sendL_[at(i)];
            to.bufferR[at(i)] += sendR_[at(i)];
        }
    }
    const int pair = strips_[at(index)].device;
    if (pair < 0 || pair >= std::max(1, outs_)) return;
    std::copy_n(l, frames, sendL_.begin());
    std::copy_n(r, frames, sendR_.begin());
    waited(plan.device);
    float *outL = pair == 0 ? mainL_ : out_[2 * pair] + offset_, *outR = pair == 0 ? mainR_ : out_[2 * pair + 1] + offset_;
    for (int i = 0; i < frames; ++i) {
        outL[i] += sendL_[at(i)];
        outR[i] += sendR_[at(i)];
    }
}

void Engine::mixStrip(int index, int frames) {
    auto& s = strips_[at(index)];
    const auto& plan = plan_->strips[at(index)];
    float *l = s.bufferL.data(), *r = s.bufferR.data();
    const auto waiting = [](const DelayLine* line) { return line != nullptr && !line->empty(); };
    bool busy = s.fed || s.eqMoving || s.running > 0 || (s.eqOn && s.ringing > 1e-7f) || waiting(plan.late) || waiting(plan.device);
    for (const auto& path : plan.paths) busy = busy || waiting(path.line);
    if (!busy) { // a maioria dos canais do mixer passa quase o tempo todo assim
        for (auto* fader : {&s.left, &s.right, &s.audible, &s.separation}) fader->snap(fader->target);
        for (auto& path : plan_->strips[at(index)].paths) path.level.snap(path.level.target);
        if (s.eqOn)
            for (auto& side : s.filters)
                for (auto& band : side) band.reset();
        stripLevel_[at(index)] = 0;
        if (s.recorder != nullptr && s.pickup != Pickup::Input) capture(s, s.pickup, l, r, frames);
        if (index != 0 && index == tapInsert_.load(std::memory_order_acquire))
            if (Tap* tap = tap_.load(std::memory_order_acquire)) tap->push(l, r, frames);
        return;
    }
    s.dirty = true;
    if (plan.late != nullptr) plan.late->process(l, r, frames);
    capture(s, Pickup::Mixed, l, r, frames);
    runEffects(index, l, r, frames);
    capture(s, Pickup::Effects, l, r, frames);
    if (s.swap)
        for (int i = 0; i < frames; ++i) std::swap(l[i], r[i]);
    if (s.invert)
        for (int i = 0; i < frames; ++i) l[i] = -l[i], r[i] = -r[i];
    if (s.separation.target != 0 || std::fabs(s.separation.current) > 0.0001f)
        for (int i = 0; i < frames; ++i) {
            const float middle = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f * (1 - s.separation.next());
            l[i] = middle + side;
            r[i] = middle - side;
        }
    runEq(s, l, r, frames);
    s.ringing = 0;
    if (s.eqOn)
        for (int i = 0; i < frames; ++i) s.ringing = std::max({s.ringing, std::fabs(l[i]), std::fabs(r[i])});
    capture(s, Pickup::Eq, l, r, frames);
    std::array<float, kBlock> audible;
    for (int i = 0; i < frames; ++i) {
        audible[at(i)] = s.audible.next();
        preL_[at(i)] = l[i] * audible[at(i)];
        preR_[at(i)] = r[i] * audible[at(i)];
        l[i] *= s.left.next();
        r[i] *= s.right.next();
    }
    capture(s, Pickup::Fader, l, r, frames);
    float peakL = 0, peakR = 0;
    for (int i = 0; i < frames; ++i) {
        l[i] *= audible[at(i)];
        r[i] *= audible[at(i)];
        peakL = std::max(peakL, std::fabs(l[i]));
        peakR = std::max(peakR, std::fabs(r[i]));
    }
    capture(s, Pickup::Track, l, r, frames);
    stripLevel_[at(index)] = std::max(peakL, peakR);
    auto& peaks = peaks_[at(index)];
    if (peakL > peaks[0].load(std::memory_order_relaxed)) peaks[0].store(peakL, std::memory_order_relaxed);
    if (peakR > peaks[1].load(std::memory_order_relaxed)) peaks[1].store(peakR, std::memory_order_relaxed);
    if (index == current_) {
        auto& copy = strips_[at(kCurrent)];
        copy.fed = true;
        std::copy_n(l, frames, copy.bufferL.begin());
        std::copy_n(r, frames, copy.bufferR.begin());
    }
    if (index == kCurrent) return;
    if (index != 0 && index == tapInsert_.load(std::memory_order_acquire))
        if (Tap* tap = tap_.load(std::memory_order_acquire)) tap->push(l, r, frames);
    if (!plan.silent) sendOut(index, l, r, frames);
}

void Engine::mixStrips(float* left, float* right, int frames) {
    mainL_ = left;
    mainR_ = right;
    std::fill_n(left, frames, 0.0f);
    std::fill_n(right, frames, 0.0f);
    takeInputs(frames);
    for (const int index : plan_->order) {
        auto& s = strips_[at(index)];
        auto* line = plan_->strips[at(index)].direct;
        if (line == nullptr || (!s.fed && line->empty())) continue;
        s.dirty = true;
        s.fed = line->process(s.bufferL.data(), s.bufferR.data(), frames);
    }
    for (const int index : plan_->order) mixStrip(index, frames); // cada um depois de tudo o que o alimenta

    // Limiter de proteção em cada par de saídas: ataque instantâneo, liberação suave, teto em 0,98.
    const float release = 1.0f - std::exp(-1.0f / (0.1f * sampleRate_));
    for (int pair = 0; pair < std::max(1, outs_); ++pair) {
        float *l = pair == 0 ? left : out_[2 * pair] + offset_, *r = pair == 0 ? right : out_[2 * pair + 1] + offset_;
        float& gain = outLimit_[at(pair)];
        for (int i = 0; i < frames; ++i) {
            const float level = std::max(std::fabs(l[i]), std::fabs(r[i]));
            const float wanted = level > 0.98f ? 0.98f / level : 1.0f;
            gain = wanted < gain ? wanted : gain + (wanted - gain) * release;
            l[i] *= gain;
            r[i] *= gain;
        }
        if (pair == 0 && gain < lowest_.load(std::memory_order_relaxed)) lowest_.store(gain, std::memory_order_relaxed);
    }
}

} // namespace zest
