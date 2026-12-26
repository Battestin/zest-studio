// O mouse no mixer: os controles dos canais, a escolha de canais, os divisores e as dicas.
#include "Mixer.hpp"
#include "Gestures.hpp"
#include "MixerInspector.hpp"
#include "Prefs.hpp"

using mixer::Part;
using theme::utf8;

/** Enquanto um dedo mexe, o gesto dele é o que vale. Sem a opção de vários toques, só o primeiro conta. */
class Mixer::Finger {
public:
    Finger(Mixer& mixer, const juce::MouseEvent& e) : mixer_(mixer), which_(e.source.getIndex()), valid(which_ == 0 || (mixer.o_.touch && e.source.isTouch())) {
        if (valid && which_ != 0) std::swap(mixer_.drag_, mixer_.fingers_[which_]);
    }
    ~Finger() {
        if (valid && which_ != 0) std::swap(mixer_.drag_, mixer_.fingers_[which_]);
    }

private:
    Mixer& mixer_;
    const int which_;

public:
    const bool valid;
};

MidiLink Mixer::controlAt(const Spot& s) const {
    MidiLink none;
    none.target = MidiLink::kTargets;
    if (s.place != Spot::Strip || s.insert == zest::kCurrent) return none;
    switch (s.part) {
        case Part::Fader: return linkOf(s.insert, zest::kStripVolume);
        case Part::Pan: return linkOf(s.insert, zest::kStripPan);
        case Part::Separation: return linkOf(s.insert, zest::kStripSeparation);
        case Part::Send:
            if (selected() != zest::kCurrent && s.insert != selected() && insertAt(selected()).routeTo(s.insert) != nullptr) return linkOf(selected(), zest::kStripRoute + s.insert);
            return none;
        default: return none;
    }
}

void Mixer::grab(const MidiLink& link, Drag what, juce::Point<int> from) {
    stopTimer();
    drag_ = {};
    drag_.what = what;
    drag_.link = link;
    drag_.from = from;
    drag_.value = project_.valueOf(link).value_or(0.0f);
    float low = 0, high = 1;
    project_.rangeOf(link, low, high);
    drag_.each = what == Drag::Fader ? 1.25f / static_cast<float>(juce::jmax(1, plan_.track.getHeight() - 1)) : (high - low) / 300;
    if (link.target == MidiLink::Strip)
        for (const int i : chosen_)
            if (i != link.channel)
                if (const auto now = project_.valueOf(linkOf(i, link.extra))) drag_.others[i] = *now;
}

void Mixer::touch() {
    if (drag_.started) return;
    drag_.started = true;
    checkpoint();
    if (host.grabbed) host.grabbed(drag_.link);
}

void Mixer::pull(juce::Point<int> p, juce::ModifierKeys mods) {
    if (drag_.what != Drag::Dial && drag_.what != Drag::Fader) return;
    const int by = drag_.from.y - p.y;
    if (by == 0 && !drag_.started) return;
    touch();
    setControl(drag_.link, drag_.value + static_cast<float>(by) * drag_.each * (mods.isCtrlDown() ? 0.2f : 1.0f));
}

void Mixer::release() {
    if (drag_.what == Drag::Glide) return; // ainda anda até o lugar do clique
    const bool any = drag_.started;
    drag_ = {};
    if (any && onChanged) onChanged();
}

/** O fader vai aos poucos até onde a pessoa clicou. */
void Mixer::timerCallback() {
    if (drag_.what != Drag::Glide) {
        stopTimer();
        return;
    }
    const float now = project_.valueOf(drag_.link).value_or(drag_.target), left = drag_.target - now;
    const bool end = std::abs(left) < 0.004f;
    setControl(drag_.link, end ? drag_.target : now + left * 0.3f);
    if (end) {
        stopTimer();
        drag_ = {};
    }
}

bool Mixer::freshWheel(int key) {
    const auto now = juce::Time::getMillisecondCounter();
    const bool fresh = key != wheelKey_ || now - wheeled_ > 400;
    wheelKey_ = key;
    wheeled_ = now;
    return fresh;
}

void Mixer::nudge(const MidiLink& link, bool up, juce::ModifierKeys mods) {
    const auto now = project_.valueOf(link);
    float low = 0, high = 1;
    if (!now || !project_.rangeOf(link, low, high)) return;
    if (freshWheel(link.target * 100000 + link.channel * 2000 + link.extra)) {
        checkpoint();
        if (host.grabbed) host.grabbed(link);
    }
    const float step = (high - low) / (mods.isCtrlDown() ? 160.0f : 32.0f);
    drag_ = {};
    setControl(link, juce::jlimit(low, high, *now + (up ? step : -step)));
}

void Mixer::nudgeDelay(int insert, bool input, bool up, juce::ModifierKeys mods) {
    if (freshWheel(-insert - (input ? 1000 : 1))) checkpoint();
    const double rate = host.sampleRate ? host.sampleRate() : 48000.0;
    const double step = mods.isCtrlDown() ? mods.isAltDown() ? 1 / rate : 0.001 : 0.01;
    auto& value = input ? insertAt(insert).inputDelay : insertAt(insert).delay;
    value = juce::jlimit(-static_cast<double>(zest::kMaxTrackDelay), static_cast<double>(zest::kMaxTrackDelay), value + (up ? step : -step));
    if (std::abs(value) < 1.0e-7) value = 0;
    if (onChanged) onChanged();
    repaintStrip(insert);
    inspector_->refreshValues();
}

void Mixer::showMenu(const std::function<void(MenuBuilder&)>& fill, juce::Point<int> at) {
    MenuBuilder m;
    fill(m);
    m.showAt(*this, at, [safe = self_](int) { if (safe != nullptr) safe->mouseExit(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0, 0, 0, 0, 0, safe.getComponent(), safe.getComponent(), {}, {}, {}, 1, false)); });
}

void Mixer::mouseDown(const juce::MouseEvent& e) {
    const Finger finger(*this, e);
    if (!finger.valid) return;
    grabKeyboardFocus();
    if (drag_.what == Drag::Glide) {
        stopTimer();
        drag_ = {};
    }
    const auto spot = spotAt(e.getPosition());
    if (e.mods.isPopupMenu()) pressRight(e, spot);
    else press(e, spot);
}

void Mixer::press(const juce::MouseEvent& e, const Spot& s) {
    const auto& mods = e.mods;
    if (s.place == Spot::LeftSplit || s.place == Spot::RightSplit) {
        drag_ = {};
        drag_.what = Drag::Splitter;
        drag_.spot = s;
        drag_.from = e.getPosition();
        drag_.aspect = o_.aspect;
        return;
    }
    if (s.place == Spot::Plus) {
        addAfter(1);
        return;
    }
    if (s.place != Spot::Strip) return;
    const int i = s.insert;
    if (mods.isMiddleButtonDown()) {
        if (!std::binary_search(chosen_.begin(), chosen_.end(), i)) select(i, false);
        nameTracks(e.getPosition());
        return;
    }
    if (mods.isCtrlDown() && mods.isShiftDown()) { // escolhe vários
        auto now = chosen_;
        const auto at = std::find(now.begin(), now.end(), i);
        const bool adds = at == now.end();
        if (adds) now.push_back(i);
        else if (now.size() > 1) now.erase(at);
        drag_ = {};
        drag_.what = Drag::Select;
        drag_.started = adds;
        choose(now);
        return;
    }
    auto& m = insertAt(i);
    const bool among = std::binary_search(chosen_.begin(), chosen_.end(), i);
    switch (s.part) {
        case Part::Lamp:
            if (mods.isShiftDown()) toggleLock(i);
            else if (mods.isAltDown()) solo({i}, true);
            else if (mods.isCtrlDown()) solo({i}, false);
            else toggleMute(i);
            return;
        case Part::Phase: edit([&] { m.invert = !m.invert; }); return;
        case Part::Swap: edit([&] { m.swap = !m.swap; }); return;
        case Part::Effects:
            if (among) toggleEffects();
            else edit([&] { m.effectsOn = !m.effectsOn; });
            return;
        case Part::Clock: showMenu([&](MenuBuilder& menu) { fillClock(menu, i); }, e.getPosition()); return;
        case Part::Arm:
            if (!among) select(i, false);
            if (host.arm) host.arm(i, !insertAt(i).armed);
            repaint();
            return;
        case Part::Caret: if (controlAt({i, Part::Send, Spot::Strip}).target != MidiLink::kTargets) toggleSend(i, false, false); return;
        case Part::Send:
            if (const auto link = controlAt(s); link.target != MidiLink::kTargets) {
                grab(link, Drag::Dial, e.getPosition());
                drag_.others.clear();
                if (mods.isAltDown()) {
                    touch();
                    setControl(link, defaultOf(link));
                }
            } else if (i != selected()) toggleSend(i, mods.isCtrlDown(), mods.isShiftDown());
            else select(i, false);
            return;
        case Part::List: {
            const auto row = static_cast<size_t>((e.y - plan_.list.getY()) / mixer::Plan::kRow);
            if (!among) select(i, false);
            const auto& slots = insertAt(i).slots;
            if (row < slots.size() && !slots[row].empty() && host.showEffect && host.effectOpen) host.showEffect(slots[row].id, !host.effectOpen(slots[row].id));
            return;
        }
        case Part::Pan: case Part::Separation: case Part::Fader: {
            if (!among) select(i, false);
            const auto link = controlAt(s);
            if (link.target == MidiLink::kTargets) return;
            const bool onCap = s.part != Part::Fader || std::abs(static_cast<float>(e.y) - plan_.capY(project_.valueOf(link).value_or(1.0f))) <= static_cast<float>(plan_.cap.y) / 2 + 1;
            grab(link, s.part == Part::Fader ? Drag::Fader : Drag::Dial, e.getPosition());
            if (mods.isAltDown()) {
                touch();
                setControl(link, defaultOf(link));
                drag_.value = defaultOf(link);
            } else if (!onCap) {
                touch();
                drag_.what = Drag::Glide;
                drag_.target = plan_.knobAt(static_cast<float>(e.y));
                startTimerHz(60);
            }
            return;
        }
        case Part::Head: case Part::Name: case Part::Meter: case Part::None: select(i, false); return;
    }
}

void Mixer::pressRight(const juce::MouseEvent& e, const Spot& s) {
    const auto at = e.getPosition();
    if (s.place == Spot::Plus) {
        showMenu([this](MenuBuilder& m) { fillAdd(m); }, at);
        return;
    }
    if (s.place != Spot::Strip) return;
    const int i = s.insert;
    if (s.part == Part::Lamp) {
        if (e.mods.isCtrlDown()) edit([&] { for (int k = 0; k <= project_.strips; ++k) insertAt(k).muted = false; });
        else solo({i}, e.mods.isAltDown());
        return;
    }
    if (s.part == Part::Effects) {
        if (!std::binary_search(chosen_.begin(), chosen_.end(), i)) select(i, false);
        openEffects();
        return;
    }
    if (s.part == Part::Arm) {
        if (host.nameTake) host.nameTake(i);
        return;
    }
    if (s.part == Part::Clock) {
        showMenu([&](MenuBuilder& m) { fillClock(m, i); }, at);
        return;
    }
    if ((s.part == Part::Send || s.part == Part::Caret) && i != selected() && selected() != zest::kCurrent && selected() != 0 && controlAt({i, Part::Send, Spot::Strip}).target == MidiLink::kTargets) {
        showMenu([&](MenuBuilder& m) { fillRouting(m, i); }, at);
        return;
    }
    if (const auto link = controlAt(s); link.target != MidiLink::kTargets && host.fillControl) {
        showMenu([&](MenuBuilder& m) { host.fillControl(m, link); }, at);
        return;
    }
    if (!std::binary_search(chosen_.begin(), chosen_.end(), i)) select(i, false);
    else if (selected() != i) { // o clicado passa a ser o principal
        project_.currentInsert = i;
        refresh();
        if (onSelect) onSelect();
    }
    showMenu([&](MenuBuilder& m) { fillStrip(m, i); }, at.translated(31, 0)); // ao lado do canal, sem cobrir o nome
}

void Mixer::mouseDrag(const juce::MouseEvent& e) {
    const Finger finger(*this, e);
    if (!finger.valid) return;
    if (drag_.what == Drag::Splitter) {
        const int by = e.y - drag_.from.y;
        if (std::abs(by) < 3 && !drag_.moved) return;
        drag_.moved = true;
        const float share = static_cast<float>(plan_.meter.getHeight() + plan_.track.getHeight() - 145);
        o_.aspect = juce::jlimit(0.0f, 1.0f, drag_.aspect + static_cast<float>(by) / juce::jmax(40.0f, share));
        measure();
        repaint();
        return;
    }
    if (drag_.what == Drag::Select) {
        const auto s = spotAt(e.getPosition());
        if (s.place != Spot::Strip) return;
        const bool there = std::binary_search(chosen_.begin(), chosen_.end(), s.insert);
        if (there == drag_.started) return;
        auto now = chosen_;
        if (drag_.started) now.push_back(s.insert);
        else if (now.size() > 1) now.erase(std::find(now.begin(), now.end(), s.insert));
        choose(now);
        return;
    }
    pull(e.getPosition(), e.mods);
}

void Mixer::mouseUp(const juce::MouseEvent& e) {
    const Finger finger(*this, e);
    if (!finger.valid) return;
    if (drag_.what == Drag::Splitter) {
        const auto gesture = drag_;
        drag_ = {};
        if (gesture.moved) prefs::set("mixer.proporcao", juce::roundToInt(o_.aspect * 1000));
        else if (gesture.spot.place == Spot::LeftSplit) setOption("mixer.painel.esquerda", !o_.leftOpen);
        else setOption("mixer.painel.direita", !o_.rightOpen);
        return;
    }
    release();
}

void Mixer::mouseMove(const juce::MouseEvent& e) {
    const auto now = spotAt(e.getPosition());
    if (now == hovered_) return;
    const auto before = hovered_;
    hovered_ = now;
    for (const auto& s : {before, now}) {
        if (s.place == Spot::Strip) repaintStrip(s.insert);
        else if (s.place == Spot::LeftSplit) repaint(areas_.leftSplit);
        else if (s.place == Spot::RightSplit) repaint(areas_.rightSplit);
        else if (s.place == Spot::Plus) repaint(areas_.plus);
    }
}
void Mixer::mouseExit(const juce::MouseEvent&) {
    hovered_ = {};
    repaint();
}

void Mixer::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto s = spotAt(e.getPosition());
    if (s.place != Spot::Strip || !e.mods.isLeftButtonDown() || e.mods.isCtrlDown()) return;
    if (s.part == Part::Name || s.part == Part::Head) nameTracks(e.getPosition());
}

void Mixer::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    const float turn = std::abs(wheel.deltaY) >= std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX;
    if (std::abs(turn) < 0.001f) return;
    const bool up = (turn > 0) != wheel.isReversed;
    const auto s = spotAt(e.getPosition());
    if (s.place == Spot::Strip && !e.mods.isShiftDown()) {
        if (const auto link = controlAt(s); link.target != MidiLink::kTargets) {
            nudge(link, up, e.mods);
            return;
        }
        if (s.part == Part::Clock) {
            nudgeDelay(s.insert, false, up, e.mods);
            return;
        }
    }
    if (s.place == Spot::Strip && e.mods.isShiftDown()) { // anda com o canal debaixo do mouse
        if (!std::binary_search(chosen_.begin(), chosen_.end(), s.insert)) select(s.insert, false);
        moveTracks(up ? -1 : 1);
        return;
    }
    const auto dock = areas_.left.contains(e.getPosition()) ? Dock::Left : areas_.right.contains(e.getPosition()) ? Dock::Right : Dock::Middle;
    rollBy(up ? -3 : 3, dock);
}

// ---------------- dicas ----------------

juce::String Mixer::controlText(const MidiLink& link) const {
    const auto now = project_.valueOf(link);
    if (!now) return {};
    return link.target == MidiLink::Strip ? stripText(link.extra, *now) : juce::String(juce::roundToInt(*now * 100)) + "%";
}

juce::String Mixer::getTooltip() {
    const auto p = getMouseXYRelative();
    const auto s = drag_.what == Drag::Dial || drag_.what == Drag::Fader ? hovered_ : spotAt(p);
    getProperties().set("menu", s.place == Spot::Strip || s.place == Spot::Plus);
    const auto link = drag_.what == Drag::Dial || drag_.what == Drag::Fader ? drag_.link : controlAt(s);
    if (link.target != MidiLink::kTargets) getProperties().set("midi", true);
    else getProperties().remove("midi");
    return hintFor(s, p);
}

juce::String Mixer::hintFor(const Spot& s, juce::Point<int> p) const {
    if (s.place == Spot::LeftSplit || s.place == Spot::RightSplit) return i18n::tr(utf8("Esconder o painel / proporção entre medidores e controles")) + "\tShift+Enter";
    if (s.place == Spot::Plus) return i18n::tr("Pôr um canal novo depois do escolhido");
    if (s.place != Spot::Strip) return {};
    const auto name = project_.insertName(s.insert);
    const auto& m = insertAt(s.insert);
    const auto with = [&](const char* what, int control) { return i18n::tr(what) + ": " + controlText(linkOf(s.insert, control)); };
    switch (s.part) {
        case Part::Meter: {
            const auto* c = columnOf(s.insert);
            if (c == nullptr) return name;
            const auto inside = planFor(s.insert).meter.reduced(2);
            const float gain = mixer::meterGain(juce::jlimit(0.0f, 1.0f, static_cast<float>(inside.getBottom() - p.y) / static_cast<float>(inside.getHeight())));
            return name + "\t" + (gain < 0.0001f ? juce::String("-INF") : juce::String(20 * std::log10(gain), 2)) + "dB " + juce::String(gain, 2);
        }
        case Part::Lamp: return i18n::tr(utf8("Mudo / só este"));
        case Part::Pan: return with("Pan", zest::kStripPan);
        case Part::Phase: return i18n::tr("Inverter a fase");
        case Part::Swap: return i18n::tr("Trocar os lados esquerdo e direito");
        case Part::Separation: return with(utf8("Separação estéreo").toRawUTF8(), zest::kStripSeparation);
        case Part::Fader: return with("Volume", zest::kStripVolume);
        case Part::Effects: return i18n::tr("Ligar os efeitos / abrir as janelas deles");
        case Part::Clock: return i18n::tr("Atraso do canal") + (std::abs(m.delay) > 1.0e-6 ? "\t" + juce::String(juce::roundToInt(m.delay * 1000)) + "ms " + i18n::tr("(manual)") : juce::String());
        case Part::Arm: return i18n::tr(utf8("Armar a gravação em disco"));
        case Part::Send: case Part::Caret: {
            if (s.insert == selected() || selected() == zest::kCurrent) return name;
            const auto mine = project_.insertName(selected());
            const auto link = controlAt({s.insert, Part::Send, Spot::Strip});
            if (s.part == Part::Send && link.target != MidiLink::kTargets) return i18n::tr("Para # : ").replace("# ", name) + controlText(link);
            const bool on = link.target != MidiLink::kTargets;
            return i18n::tr(on ? "Desligar o envio de @ para #" : "Ligar o envio de @ para #").replace("@", mine).replace("#", name) + (on ? "" : "\tCtrl/Shift");
        }
        case Part::List: {
            const int row = (p.y - plan_.list.getY()) / mixer::Plan::kRow;
            if (row >= 0 && row < static_cast<int>(m.slots.size()) && !m.slots[static_cast<size_t>(row)].empty()) return i18n::tr(slotName(m.slots[static_cast<size_t>(row)]));
            return i18n::tr("Lugar de efeito #").replace("#", juce::String(row + 1));
        }
        case Part::Head: case Part::Name: case Part::None: break;
    }
    return name;
}
