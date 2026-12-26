// O menu do botão direito dos controles: automação, controlador MIDI, macro e valor. Também guarda
// quais foram os últimos controles mexidos (FERRAMENTAS › Último controle mexido).
#include "Ask.hpp"
#include "KnobWindow.hpp"
#include "MainComponent.hpp"

using theme::utf8;

/** O nome completo de um controle: onde ele está e o que ele muda. */
juce::String MainComponent::nameOf(const MidiLink& l) const {
    const auto channelName = [&](int i) { return i >= 0 && i < static_cast<int>(project_.channels.size()) ? project_.channels[static_cast<size_t>(i)].name : juce::String("?"); };
    const auto join = [](const juce::String& where, const juce::String& what) { return where + " - " + i18n::tr(what); };
    switch (l.target) {
        case MidiLink::Tempo: return i18n::tr("Tempo da música");
        case MidiLink::MasterPitch: return i18n::tr("Pitch geral");
        case MidiLink::MasterSwing: return i18n::tr("Swing geral");
        case MidiLink::ChannelVolume: return join(channelName(l.channel), "Volume do canal");
        case MidiLink::ChannelPan: return join(channelName(l.channel), "Pan do canal");
        case MidiLink::ChannelParam:
            if (l.channel >= 0 && l.channel < static_cast<int>(project_.channels.size()))
                if (const auto* p = paramOf(project_.channels[static_cast<size_t>(l.channel)].config, channelParamField(l.extra)); p != nullptr) {
                    const auto where = juce::String(p->part).isEmpty() ? channelName(l.channel) : join(channelName(l.channel), utf8(p->part));
                    return join(where, utf8(p->label));
                }
            return channelName(l.channel);
        case MidiLink::Strip: {
            if (l.channel < 0 || l.channel >= zest::kStrips) return "?";
            if (l.channel == 0 && l.extra == zest::kStripVolume) return i18n::tr("Volume geral");
            const auto name = project_.insertName(l.channel);
            if (l.extra >= zest::kStripRoute) return name + " - " + i18n::tr("Envio para #").replace("#", project_.insertName(juce::jlimit(0, zest::kInserts - 1, l.extra - zest::kStripRoute)));
            if (l.extra >= zest::kStripEqGain && l.extra < zest::kStripEqWidth + zest::kEqBands) {
                static constexpr std::array<const char*, 3> kWhat{"Ganho da faixa #", "Frequência da faixa #", "Largura da faixa #"};
                const int at = l.extra - zest::kStripEqGain;
                return name + " - " + i18n::tr(utf8(kWhat[static_cast<size_t>(at / zest::kEqBands)])).replace("#", juce::String(at % zest::kEqBands + 1));
            }
            return join(name, l.extra == zest::kStripPan ? juce::String("Pan") : l.extra == zest::kStripSeparation ? i18n::tr(utf8("Separação estéreo")) : juce::String("Volume"));
        }
        case MidiLink::Macro: return "Macro " + juce::String(l.channel + 1);
        case MidiLink::EffectParam:
            for (const auto& m : project_.inserts)
                for (const auto& slot : m.slots)
                    if (!slot.empty() && slot.id == l.channel) {
                        const auto& info = zest::effectInfo(slot.type);
                        const auto where = project_.insertName(static_cast<int>(&m - project_.inserts.data())) + " - " + slotName(slot);
                        if (l.extra == zest::kSlotMix) return join(where, i18n::tr(utf8("Nível da mistura")));
                        return l.extra >= 0 && l.extra < info.count ? join(where, utf8(info.params[l.extra].label)) : where;
                    }
            return "?";
        default: return "?";
    }
}

namespace {
/** Um valor como está escrito na tela: o número, a unidade e só a parte do texto que interessa. */
struct Reading {
    double number = 0;
    juce::String text, unit;
    bool good = false;
};

Reading readValue(juce::String s) {
    s = s.trim().replaceCharacter(',', '.');
    if (s == i18n::tr("Centro")) return {0, "0%", "%", true};
    if (s.contains("dB")) s = s.upToFirstOccurrenceOf("dB", true, false).fromLastOccurrenceOf("  ", false, false).trim(); // o volume mostra três números
    if (s.startsWith("-INF")) return {-200, "-INFdB", "dB", true};
    const bool left = s.endsWith(i18n::tr("esquerda"));
    if (left || s.endsWith(i18n::tr("direita"))) s = (left ? "-" : "") + s.upToFirstOccurrenceOf(" ", false, false);
    if (s.containsChar(':') && s.containsOnly("0123456789:")) { // passos:tiques, ou minutos:segundos:centésimos
        const auto parts = juce::StringArray::fromTokens(s, ":", {});
        const double first = parts[0].getDoubleValue(), second = parts[1].getDoubleValue();
        return {parts.size() > 2 ? first * 60 + second + parts[2].getDoubleValue() / 100 : first + second / 24, s, "S", true};
    }
    const auto digits = s.initialSectionContainingOnly("+-0123456789.");
    return {digits.getDoubleValue(), s, s.substring(digits.length()).trim(), digits.containsAnyOf("0123456789")};
}

/** O que a tela escreveria com o controle em `value`, sem mexer nele de verdade. */
juce::String writtenAt(FineSlider& s, double value) {
    if (s.written) return s.written(value);
    if (!s.hint) return {};
    const double now = s.getValue();
    s.setValue(value, juce::dontSendNotification);
    const auto text = s.hint();
    s.setValue(now, juce::dontSendNotification);
    return text.fromFirstOccurrenceOf(": ", false, false).upToFirstOccurrenceOf("\t", false, false);
}

/** O contrário: em que posição, de 0 a 1, o controle fica para a tela escrever `wanted`. */
double shareReading(const std::function<juce::String(double)>& written, double wanted) {
    const auto at = [&](double part) {
        const auto r = readValue(written(part));
        return r.good ? r.number : part < 0.5 ? -1.0e9 : 1.0e9; // sem número ("Sem limite"), só nas pontas
    };
    const bool falling = at(0) > at(1);
    const auto edge = [&](bool past) { // o primeiro ponto que chega lá, ou que já passou
        double low = 0, high = 1;
        for (int i = 0; i < 40; ++i) {
            const double middle = (low + high) / 2, there = falling ? -at(middle) : at(middle), goal = falling ? -wanted : wanted;
            (past ? there > goal : there >= goal) ? high = middle : low = middle;
        }
        return low;
    };
    const double from = edge(false), to = edge(true); // tudo entre os dois aparece igual
    return from < 1.0e-6 ? 0 : to > 1 - 1.0e-6 ? 1 : (from + to) / 2;
}
} // namespace

MainComponent::Control MainComponent::controlOf(juce::Slider& slider) {
    Control c;
    const auto tag = slider.getProperties()["midi"];
    if (tag.size() >= 3) c.link = {0, static_cast<int>(tag[0]), static_cast<int>(tag[1]), static_cast<int>(tag[2])};
    else c.link.target = -1; // um controle que não aceita ligação: só o valor
    if (c.link.target < 0 || !project_.rangeOf(c.link, c.link.low, c.link.high)) {
        c.link.low = static_cast<float>(slider.getMinimum());
        c.link.high = static_cast<float>(slider.getMaximum());
    }
    c.link.logarithmic = c.link.low > 0 && c.link.high / c.link.low > 50; // frequências e tempos
    c.value = slider.getValue();
    c.standard = slider.getDoubleClickReturnValue();
    c.hasStandard = slider.isDoubleClickReturnEnabled();
    const juce::Component::SafePointer<juce::Slider> safe(&slider);
    c.set = [safe](double v) { // como se a mão tivesse girado: guarda o desfazer
        if (safe == nullptr) return;
        const juce::Slider::ScopedDragNotification held(*safe);
        safe->setValue(v, juce::sendNotificationSync);
    };
    c.share = slider.valueToProportionOfLength(c.value);
    c.setShare = [set = c.set, safe](double part) { if (safe != nullptr) set(safe->proportionOfLengthToValue(juce::jlimit(0.0, 1.0, part))); };
    c.readShare = [safe, last = c.share] { return safe == nullptr ? last : safe->valueToProportionOfLength(safe->getValue()); };
    c.begin = [safe] { if (safe != nullptr && safe->onDragStart) safe->onDragStart(); };
    c.end = [safe] { if (safe != nullptr && safe->onDragEnd) safe->onDragEnd(); };
    c.slide = [safe](double part) { if (safe != nullptr) safe->setValue(safe->proportionOfLengthToValue(juce::jlimit(0.0, 1.0, part)), juce::sendNotificationSync); };
    if (auto* knob = dynamic_cast<FineSlider*>(&slider)) {
        if (knob->hint) c.name = knob->hint().upToFirstOccurrenceOf(":", false, false);
        c.choices = knob->choices;
        c.aside = knob->aside;
        c.written = [safe = juce::Component::SafePointer<FineSlider>(knob)](double part) {
            return safe == nullptr ? juce::String() : writtenAt(*safe, safe->proportionOfLengthToValue(juce::jlimit(0.0, 1.0, part)));
        };
    }
    if (c.name.isEmpty() && c.link.target >= 0) c.name = nameOf(c.link);
    return c;
}

/** O mesmo menu para um controle que pode nem estar na tela agora. */
MainComponent::Control MainComponent::controlOf(const MidiLink& wanted) {
    Control c;
    c.link = wanted;
    auto& link = c.link;
    if (project_.rangeOf(link, link.low, link.high)) link.logarithmic = link.low > 0 && link.high / link.low > 50;
    c.name = nameOf(link);
    c.value = project_.valueOf(link).value_or(0.0f);
    const auto partOf = [link](double v) {
        const double low = link.low, high = link.high;
        const double part = link.logarithmic && low > 0 && v > 0 ? std::log(v / low) / std::log(high / low) : high > low ? (v - low) / (high - low) : 0;
        return juce::jlimit(0.0, 1.0, part);
    };
    const auto valueAt = [link](double part) {
        const double low = link.low, high = link.high;
        return link.logarithmic && low > 0 ? low * std::pow(high / low, part) : low + (high - low) * part;
    };
    c.share = partOf(c.value);
    c.slide = [this, link](double part) { if (project_.applyLink(link, static_cast<float>(juce::jlimit(0.0, 1.0, part)))) controlsMoved(); };
    c.begin = [this] { checkpoint(); };
    c.setShare = [begin = c.begin, slide = c.slide](double part) { begin(); slide(part); };
    c.readShare = [this, link, partOf] { return partOf(project_.valueOf(link).value_or(0.0f)); };
    c.set = [setShare = c.setShare, partOf](double v) { setShare(partOf(v)); };
    if (link.target == MidiLink::Strip) {
        c.hasStandard = true;
        c.standard = link.extra >= zest::kStripRoute ? 1.0 : stripValue(MixerInsert{}, link.extra).value_or(0.0f);
        c.written = [valueAt, control = link.extra](double part) { return stripText(control, static_cast<float>(valueAt(part))); };
    } else if (link.target == MidiLink::EffectParam) {
        const PluginSlot* slot = nullptr;
        for (const auto& m : project_.inserts)
            if (const auto* s = m.slot(link.channel)) slot = s;
        if (slot == nullptr) return c;
        c.hasStandard = true;
        c.standard = slotValue(makeSlot(slot->type), link.extra).value_or(1.0f);
        const auto unit = link.extra >= zest::kSlotMix ? zest::Unit::Percent : zest::effectInfo(slot->type).params[link.extra].unit;
        c.written = [valueAt, unit](double part) { return i18n::tr(describe(unit, valueAt(part))); };
    }
    return c;
}

void MainComponent::typeValue(const Control& control) {
    std::vector<NameBox::Unit> units;
    Reading now;
    if (control.written) now = readValue(control.written(control.share));
    if (now.good) units.push_back({now.unit.isEmpty() ? juce::String("#") : now.unit, now.text});
    else units.push_back({control.link.target == MidiLink::Tempo ? "BPM" : "#", juce::String(control.value, 3)});
    units.push_back({"A", juce::String(juce::roundToInt(control.share * 10000) / 10000.0)}); // de 0 a 1, como na automação
    nameBox_.openValue(getMouseXYRelative() + juce::Point<int>(9 - 243, 9 - 50), i18n::tr("Valor de ") + control.name, std::move(units), [control, read = now.good](const juce::String& typed, int unit) {
        const auto wanted = readValue(typed);
        if (!wanted.good) return;
        if (unit == 1) control.setShare(wanted.number);
        else if (!read) control.set(juce::jlimit<double>(control.link.low, control.link.high, wanted.number));
        else control.setShare(shareReading(control.written, wanted.number));
    });
}

void MainComponent::enlarge(const Control& control) {
    KnobWindow::Target target;
    target.name = control.name;
    target.read = control.readShare;
    target.begin = control.begin;
    target.end = control.end;
    target.move = control.slide;
    target.text = control.written;
    target.menu = [this, control](juce::Component&) {
        MenuBuilder m;
        fillControlMenu(m, control);
        m.show();
    };
    auto& window = knobs_.show(std::make_unique<KnobWindow>(std::move(target), getMouseXYRelative()), false);
    window.setBounds(window.getBounds().withPosition(window.home()).constrainedWithin(getLocalBounds()));
}

void MainComponent::fillKnobMenu(MenuBuilder& m, juce::Slider& slider) { fillControlMenu(m, controlOf(slider)); }

void MainComponent::fillControlMenu(MenuBuilder& m, const Control& control) {
    const auto fill = [&](MenuBuilder& s) {
        for (const auto& choice : control.choices) {
            if (choice.name.isEmpty()) s.line();
            else s.item(choice.name, choice.action ? choice.action : [set = control.set, v = choice.value] { set(v); });
        }
    };
    if (!control.choices.empty() && control.aside) {
        fill(m);
        m.column();
    }
    if (control.hasStandard) m.item(utf8("Voltar ao padrão"), [set = control.set, v = control.standard] { set(v); });
    if (!control.choices.empty() && !control.aside) m.sub("Definir", fill);
    fillRemoteMenu(m, control);
}

/** Automação, controlador, macro e valor. */
void MainComponent::fillRemoteMenu(MenuBuilder& m, const Control& control) {
    const auto link = control.link;
    const auto values = [&] {
        m.item("Copiar o valor", [this, share = control.share] { copiedShare_ = share; })
            .item(i18n::tr("Colar o valor") + (copiedShare_ < 0 ? juce::String() : "  (" + juce::String(juce::roundToInt(copiedShare_ * 100)) + "%)"),
                  [set = control.setShare, share = copiedShare_] { set(share); }, copiedShare_ >= 0)
            .item(utf8("Digitar o valor…"), [this, control] { typeValue(control); });
        if (control.readShare && control.slide) m.item(utf8("Ajustar…"), [this, control] { enlarge(control); });
    };
    if (link.target < 0) { // só vale para o projeto parado: não tem automação nem controlador
        values();
        return;
    }
    AutomationLane lane;
    const bool automates = project_.laneFor(link, lane), tempo = link.target == MidiLink::Tempo;
    const int index = automates ? project_.findLane(lane) : -1;
    const bool drawn = index >= 0 && !project_.automation[static_cast<size_t>(index)].points.empty();
    m.header(utf8("Automação"))
        .item("Editar eventos", [this, lane, tempo] {
            if (tempo) {
                playlistPanel_.open();
                return;
            }
            automation_.choose(lane.insert, lane.slot, lane.param);
            automationPanel_.open();
        }, automates || tempo)
        .item(utf8("Começar a música com esta posição"), [this, link] { startSongWith(link, true); }, automates)
        .item(utf8("Apagar o valor inicial"), [this, link] { startSongWith(link, false); }, drawn)
        .line()
        .item(utf8("Criar clipe de automação"), [this, link, tempo] {
            if (tempo) askTempoChange(mode_ == Mode::Song ? playPosition() : 0.0f);
            else createAutomationClip(link);
        }, automates || tempo)
        .item(utf8("Editar o clipe de automação…"), [this, lane] {
            automation_.choose(lane.insert, lane.slot, lane.param);
            automationPanel_.open();
        }, drawn);

    const auto found = std::find_if(project_.midiLinks.begin(), project_.midiLinks.end(), [&](const MidiLink& l) { return l.sameKnob(link); });
    const bool linked = found != project_.midiLinks.end();
    m.header("Controle remoto");
    if (linked)
        m.item(found->controller >= kFirstMacro ? utf8("Controlado pela Macro ") + juce::String(found->controller - kFirstMacro + 1)
                                                : utf8("Ligado ao botão ") + juce::String(found->controller) + " do controlador", [] {}, false);
    m.item(utf8("Ligar ao controlador…"), [this, link] { learnLink(link); });
    if (link.target != MidiLink::Macro) // uma macro não controla outra
        m.sub("Controlar com a Macro", [&](MenuBuilder& s) {
            for (int i = 0; i < kMacros; ++i)
                s.radio("Macro " + juce::String(i + 1), linked && found->controller == kFirstMacro + i, [this, link, i] { linkMacro(link, i); });
        });
    if (linked) {
        // `change` mexe na ligação deste knob, se ela ainda existir
        const auto edit = [this, link](std::function<void(MidiLink&)> change) {
            checkpoint();
            for (auto& l : project_.midiLinks)
                if (l.sameKnob(link)) change(l);
            touched();
        };
        // uma ligação antiga, sem faixa, começa na faixa inteira do knob
        const auto fill = [link](MidiLink& l) {
            if (!juce::exactlyEqual(l.low, l.high)) return;
            l.low = link.low;
            l.high = link.high;
            l.logarithmic = link.logarithmic;
        };
        const auto now = project_.valueOf(link).value_or(static_cast<float>(control.value));
        m.sub(utf8("Faixa do botão"), [&](MenuBuilder& s) {
            s.item(utf8("Mínimo do botão = posição atual"), [edit, fill, now] { edit([&](MidiLink& l) { fill(l); l.low = now; }); })
                .item(utf8("Máximo do botão = posição atual"), [edit, fill, now] { edit([&](MidiLink& l) { fill(l); l.high = now; }); })
                .item("Usar a faixa inteira", [edit, link] {
                    edit([&](MidiLink& l) {
                        l.low = link.low;
                        l.high = link.high;
                        l.logarithmic = link.logarithmic;
                    });
                });
        });
        m.item(utf8("Desligar do controlador"), [this, link] {
            checkpoint();
            auto& links = project_.midiLinks;
            links.erase(std::remove_if(links.begin(), links.end(), [&](const MidiLink& l) { return l.sameKnob(link); }), links.end());
            macros_.refresh();
            touched();
        });
    }

    m.header("Valor");
    values();
}

juce::PopupMenu MainComponent::knobMenu(juce::Slider& slider) {
    MenuBuilder m;
    fillKnobMenu(m, slider);
    return std::move(m.menu);
}

void MainComponent::showKnobMenu(juce::Slider& slider) {
    MenuBuilder m;
    fillKnobMenu(m, slider);
    m.show();
}

/** Um ponto no começo da música, na linha daquele controle. */
void MainComponent::startSongWith(const MidiLink& link, bool on) {
    AutomationLane lane;
    if (!project_.laneFor(link, lane)) return;
    const int index = project_.findLane(lane);
    const bool usable = index >= 0 && project_.automation[static_cast<size_t>(index)].id == 0
                        && project_.automation[static_cast<size_t>(index)].modulator == zest::Modulator::None;
    if (on && !usable) { // sem linha, o valor de agora já é o do começo
        report(juce::Result::ok(), utf8("A música já começa com este valor."));
        return;
    }
    if (!usable) return;
    checkpoint();
    auto& points = project_.automation[static_cast<size_t>(index)].points;
    points.erase(std::remove_if(points.begin(), points.end(), [](const auto& p) { return p.step < 0.01f; }), points.end());
    if (on) points.insert(points.begin(), {0, project_.valueOf(link).value_or(0.0f)});
    if (points.empty()) project_.automation.erase(project_.automation.begin() + index);
    sequenceDirty_ = true;
    automation_.refresh();
    touched();
}

/** Um controle foi pego com o mouse: fica como o último mexido e, com Multilink, espera o controlador. */
void MainComponent::knobGrabbed(juce::Slider& slider) {
    const auto link = controlOf(slider).link;
    if (link.target < 0) return;
    grabbed_ = &slider;
    linkGrabbed(link);
}
void MainComponent::linkGrabbed(const MidiLink& grabbed) {
    const auto link = controlOf(grabbed).link; // com a faixa inteira dele
    if (tweaked_.empty() || !tweaked_.front().sameKnob(link)) tweaked_.insert(tweaked_.begin(), link);
    if (tweaked_.size() > 2) tweaked_.resize(2);
    if (multilink_) learnLink(link);
}
