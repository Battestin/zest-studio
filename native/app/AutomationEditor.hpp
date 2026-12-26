// Automação: uma linha (ou um modulador) que muda um controle do mixer ou de um instrumento.
// Os pontos valem no modo SONG; os moduladores (LFO e seguidor de volume) valem sempre.
#pragma once
#include "Arrange.hpp"
#include "ChannelParams.hpp"
#include "I18n.hpp"
#include "Project.hpp"
#include "Lfo.hpp"
#include "Theme.hpp"

class AutomationEditor final : public juce::Component {
public:
    explicit AutomationEditor(Project& project) : project_(project) {
        target_.setWantsKeyboardFocus(false);
        target_.setTooltip(i18n::tr(theme::utf8("Qual controle muda ao longo da música")));
        target_.onChange = [this] {
            const int i = target_.getSelectedId() - 1;
            if (i < 0 || i >= static_cast<int>(targets_.size())) return;
            pick(targets_[static_cast<size_t>(i)].id);
        };
        addAndMakeVisible(target_);
        clear_.setButtonText(i18n::tr("Apagar linha"));
        clear_.setWantsKeyboardFocus(false);
        clear_.onClick = [this] {
            if (lane() < 0) return;
            if (onCheckpoint) onCheckpoint();
            removeLane(lane());
            changed();
        };
        addAndMakeVisible(clear_);
        modulator_.setWantsKeyboardFocus(false);
        modulator_.setTooltip(i18n::tr(theme::utf8("Como o controle se mexe: pelos seus pontos, por um LFO, ou seguindo o volume de um canal")));
        modulator_.onChange = [this] { chooseModulator(modulator_.getSelectedId()); };
        addAndMakeVisible(modulator_);
        block_.setButtonText(i18n::tr(theme::utf8("Clipe na playlist")));
        block_.setWantsKeyboardFocus(false);
        block_.setTooltip(i18n::tr(theme::utf8("Põe esta linha num clipe que dá para arrastar, copiar e apagar na playlist")));
        block_.onClick = [this] {
            const int index = lane();
            if (index < 0) return;
            if (onCheckpoint) onCheckpoint();
            project_.addAutomationBlock(static_cast<size_t>(index));
            changed();
        };
        addAndMakeVisible(block_);
        shape_.setTextWhenNothingSelected(i18n::tr("Gerar onda"));
        const char* const shapes[] = {"Seno", "Triângulo", "Rampa", "Quadrada", "Aleatória"}; // ordem de lfo::Shape
        for (int i = 0; i < 5; ++i) shape_.addItem(i18n::tr(theme::utf8(shapes[i])), i + 1);
        shape_.setWantsKeyboardFocus(false);
        shape_.setTooltip(i18n::tr(theme::utf8("Cria um movimento que se repete (LFO) na música inteira, no lugar da linha atual")));
        shape_.onChange = [this] {
            const int id = shape_.getSelectedId();
            shape_.setSelectedId(0, juce::dontSendNotification);
            if (id > 0) generate(static_cast<lfo::Shape>(id - 1));
        };
        addAndMakeVisible(shape_);
        const char* const periods[] = {"a cada tempo", "a cada compasso", "a cada 2 compassos", "a cada 4 compassos", "a cada 8 compassos"};
        for (int i = 0; i < 5; ++i) period_.addItem(i18n::tr(periods[i]), i + 1);
        period_.setSelectedId(2, juce::dontSendNotification);
        period_.setWantsKeyboardFocus(false);
        period_.setTooltip(i18n::tr(theme::utf8("De quanto em quanto tempo a onda ou o LFO se repete")));
        period_.onChange = [this] {
            const int index = lane();
            if (index < 0 || project_.automation[static_cast<size_t>(index)].modulator == zest::Modulator::None) return;
            if (onCheckpoint) onCheckpoint();
            project_.automation[static_cast<size_t>(index)].period = chosenPeriod();
            changed();
        };
        addAndMakeVisible(period_);
        refresh();
    }

    std::function<void()> onCheckpoint, onChanged;

    juce::ComboBox& shapeBox() { return shape_; }
    juce::ComboBox& modulatorBox() { return modulator_; }
    juce::Button& blockButton() { return block_; }
    /** Escolhe um controle de instrumento (0 = volume, 1 = pan, 2+ = controles). */
    void chooseInstrument(int channel, int param) {
        pick({channel, kInstrumentSlot, param});
    }

    /** Mostra a linha de qualquer controle. */
    void choose(int insert, int slot, int param) {
        pick({insert, slot, param});
    }

    /** Mostra uma linha que está em clipes, mesmo que outra mexa no mesmo controle. */
    void chooseLane(int id) {
        for (const auto& a : project_.automation)
            if (a.id == id && id > 0) {
                pick({a.insert, a.slot, a.param}, id);
                return;
            }
    }

    /** 1 = pontos; 2 a 6 = LFOs; 100 + n = seguir o volume do insert n. */
    void chooseModulator(int choice) {
        if (choice <= 0) return;
        int index = lane();
        if (index < 0 && (choice == 1 || project_.automation.size() >= kMaxLanes)) return;
        if (onCheckpoint) onCheckpoint();
        if (choice == 1) {
            removeLane(index);
            changed();
            return;
        }
        if (index >= 0) removeLane(index);
        const auto& t = target();
        const float half = (t.max - t.min) * 0.25f;
        const float middle = juce::jlimit(t.min + half, t.max - half, t.now);
        AutomationLane added;
        added.aimAt({chosen_.insert, chosen_.slot, chosen_.param});
        added.modulator = choice >= 100 ? zest::Modulator::Follower : static_cast<zest::Modulator>(choice - 1);
        added.source = choice >= 100 ? choice - 100 : 0;
        added.period = chosenPeriod();
        added.low = middle - half;
        added.high = middle + half;
        project_.automation.push_back(added);
        changed();
    }

    /** Troca a linha do controle escolhido por uma onda repetida. */
    void generate(lfo::Shape shape) {
        int index = lane();
        if (index < 0 && project_.automation.size() >= kMaxLanes) return;
        const float period = chosenPeriod();
        const auto& t = target();
        // metade do alcance, em volta do valor atual: dá para ouvir sem estourar
        const float half = (t.max - t.min) * 0.25f;
        const float middle = juce::jlimit(t.min + half, t.max - half, t.now);
        if (onCheckpoint) onCheckpoint();
        if (index >= 0 && project_.automation[static_cast<size_t>(index)].modulator != zest::Modulator::None) {
            removeLane(index);
            index = -1;
        }
        if (index < 0) {
            index = addLane();
        }
        project_.automation[static_cast<size_t>(index)].points = lfo::wave(shape, period, length(), middle - half, middle + half);
        changed();
    }

    /** Chame quando o projeto mudar: refaz a lista de controles. */
    void refresh() {
        targets_.clear();
        for (int i = 0; i <= project_.strips; ++i) {
            const auto& insert = project_.insert(i);
            const auto where = i == 0 ? project_.insertName(0) : juce::String(i) + " " + project_.insertName(i);
            const auto offer = [&](int control, const juce::String& what) {
                float low = 0, high = 1;
                if (const auto now = stripValue(insert, control); now && stripRange(control, low, high)) targets_.push_back({{i, 0, control}, where + theme::utf8(" · ") + what, low, high, *now});
            };
            offer(zest::kStripVolume, "Volume");
            offer(zest::kStripPan, i18n::tr("Pan"));
            offer(zest::kStripSeparation, i18n::tr(theme::utf8("Separação estéreo")));
            static constexpr std::array<const char*, 3> kBands{"Graves", "Médios", "Agudos"};
            for (int b = 0; b < 3; ++b) {
                const auto band = i18n::tr("Equalizador") + theme::utf8(" · ") + i18n::tr(theme::utf8(kBands[static_cast<size_t>(b)]));
                offer(zest::kStripEqGain + b, band);
                offer(zest::kStripEqFrequency + b, band + theme::utf8(" · ") + i18n::tr(theme::utf8("Frequência")));
                offer(zest::kStripEqWidth + b, band + theme::utf8(" · ") + i18n::tr("Largura"));
            }
            for (const auto& route : insert.routes) offer(zest::kStripRoute + route.to, i18n::tr("Envio para #").replace("#", project_.insertName(route.to)));
            for (const auto& slot : insert.slots) {
                if (slot.empty()) continue;
                targets_.push_back({{i, slot.id, zest::kSlotMix}, where + theme::utf8(" · ") + slotName(slot) + theme::utf8(" · ") + i18n::tr(theme::utf8("Nível da mistura")), 0, 1, slot.mix});
                const auto& info = zest::effectInfo(slot.type);
                for (int p = 0; p < info.count; ++p)
                    targets_.push_back({{i, slot.id, p},
                                        where + theme::utf8(" · ") + slotName(slot) + theme::utf8(" · ") + theme::utf8(info.params[p].label),
                                        info.params[p].min, info.params[p].max, slot.params[static_cast<size_t>(p)]});
            }
        }
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
            const auto& channel = project_.channels[static_cast<size_t>(c)];
            const auto where = theme::utf8("Instrumento ") + channel.name;
            targets_.push_back({{c, kInstrumentSlot, 0}, where + theme::utf8(" · Volume"), 0, 1, zest::volumeKnob(channel.config.volume)});
            targets_.push_back({{c, kInstrumentSlot, 1}, where + theme::utf8(" · ") + i18n::tr("Pan"), -1, 1, channel.config.pan});
            const auto offer = [&](const Param& p) {
                const auto part = juce::String(p.part).isEmpty() ? juce::String() : theme::utf8(p.part) + theme::utf8(" · ");
                targets_.push_back({{c, kInstrumentSlot, channelParamIndex(p.field) + 2}, where + theme::utf8(" · ") + part + theme::utf8(p.label), p.low, p.high,
                                    valueIn(channel.config, p.field)});
            };
            for (const auto& p : instrumentParams())
                if (belongs(p, channel.config)) offer(p);
            for (const auto& p : commonParams()) { // são muitos: só do canal escolhido e os que já têm uma linha
                const Id id{c, kInstrumentSlot, channelParamIndex(p.field) + 2};
                if (c == project_.currentChannel || find(id) >= 0 || id == chosen_) offer(p);
            }
        }
        if (chosen_.slot == kNoSlot && lane() >= 0) // um clipe que ainda não move nada
            targets_.push_back({chosen_, theme::utf8("(sem ligação) ") + project_.automation[static_cast<size_t>(lane())].name, 0, 1, 0});
        target_.clear(juce::dontSendNotification);
        int selected = 0;
        for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
            const auto& t = targets_[static_cast<size_t>(i)];
            const bool used = find(t.id) >= 0;
            target_.addItem(i18n::tr((used ? theme::utf8("● ") : juce::String()) + t.name), i + 1);
            if (t.id == chosen_) selected = i;
        }
        if (!(chosen_ == targets_[static_cast<size_t>(selected)].id)) lane_ = 0;
        chosen_ = targets_[static_cast<size_t>(selected)].id;
        target_.setSelectedId(selected + 1, juce::dontSendNotification);
        clear_.setEnabled(lane() >= 0);
        modulator_.clear(juce::dontSendNotification);
        modulator_.addItem(i18n::tr("Meus pontos"), 1);
        const char* const names[] = {"LFO seno", "LFO triângulo", "LFO rampa", "LFO quadrado", "LFO aleatório"};
        for (int i = 0; i < 5; ++i) modulator_.addItem(i18n::tr(theme::utf8(names[i])), i + 2);
        modulator_.addSeparator();
        modulator_.addItem(i18n::tr(theme::utf8("Seguir o volume do Master")), 100);
        for (int i = 1; i <= project_.strips; ++i)
            modulator_.addItem(i18n::tr("Seguir o volume de ") + juce::String(i) + " " + project_.insertName(i),
                               100 + i);
        const int index = lane();
        const AutomationLane* current = index >= 0 ? &project_.automation[static_cast<size_t>(index)] : nullptr;
        int choice = 1;
        if (current != nullptr && current->modulator != zest::Modulator::None)
            choice = current->modulator == zest::Modulator::Follower ? 100 + current->source : static_cast<int>(current->modulator) + 1;
        modulator_.setSelectedId(choice, juce::dontSendNotification);
        block_.setEnabled(current != nullptr && !current->points.empty());
        repaint();
    }

    /** Pixel de um ponto (usado nos testes). `value` vai de 0 (embaixo) a 1 (em cima). */
    juce::Point<int> pointFor(float step, float value) const {
        const auto area = graph();
        return {area.getX() + juce::roundToInt(step / length() * static_cast<float>(area.getWidth())),
                area.getBottom() - juce::roundToInt(value * static_cast<float>(area.getHeight()))};
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6);
        auto top = area.removeFromTop(24);
        clear_.setBounds(top.removeFromRight(110));
        top.removeFromRight(6);
        target_.setBounds(top.removeFromLeft(juce::jmax(80, juce::jmin(360, top.getWidth()))));
        area.removeFromTop(4);
        auto second = area.removeFromTop(24);
        const int each = juce::jmin(170, (second.getWidth() - 18) / 4);
        for (juce::Component* c : {static_cast<juce::Component*>(&modulator_), static_cast<juce::Component*>(&period_),
                                   static_cast<juce::Component*>(&shape_), static_cast<juce::Component*>(&block_)}) {
            c->setBounds(second.removeFromLeft(each));
            second.removeFromLeft(6);
        }
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        const auto area = graph();
        g.setColour(juce::Colour(0xff1b1f24));
        g.fillRect(area);
        const int bar = project_.barSteps();
        g.setFont(theme::font(10));
        for (int step = 0, n = 1; step <= static_cast<int>(length()); step += bar, ++n) {
            const int x = pointFor(static_cast<float>(step), 0).x;
            g.setColour(juce::Colours::white.withAlpha(0.1f));
            g.fillRect(x, area.getY(), 1, area.getHeight());
            if (area.getWidth() / juce::jmax(1.0f, length() / static_cast<float>(bar)) > 22 || n % 4 == 1) {
                g.setColour(theme::muted);
                theme::drawText(g, i18n::tr(juce::String(n)), x + 3, area.getBottom() + 1, 30, 12, juce::Justification::centredLeft);
            }
        }
        const int index = lane();
        if (index < 0) {
            g.setColour(theme::muted);
            g.setFont(theme::font(12));
            g.drawFittedText(i18n::tr(theme::utf8("Clique para criar o primeiro ponto. Arraste para mover; botão direito apaga. "
                                         "Com Shift, arraste entre dois pontos para curvar a linha. Os pontos valem no modo SONG.")),
                             area.reduced(20), juce::Justification::centred, 3);
            return;
        }
        const auto& current = project_.automation[static_cast<size_t>(index)];
        if (current.modulator != zest::Modulator::None) {
            paintModulator(g, current);
            return;
        }
        const auto& points = current.points;
        if (current.id > 0) {
            g.setColour(theme::muted);
            theme::drawText(g, i18n::tr(theme::utf8("Em clipes na playlist: o desenho conta a partir do começo de cada clipe")), area.reduced(6),
                       juce::Justification::topLeft);
        }
        juce::Path line;
        line.startNewSubPath(static_cast<float>(area.getX()), screen(points.front()).y);
        for (size_t i = 0; i < points.size(); ++i) {
            line.lineTo(screen(points[i]));
            if (i + 1 >= points.size()) continue;
            const auto& p = points[i];
            const auto& next = points[i + 1];
            if (p.bend == zest::Bend::Single && juce::exactlyEqual(p.curve, 0.0f)) continue;
            const int dots = juce::jlimit(24, 400, juce::roundToInt(screen(next).x - screen(p).x));
            for (int k = 1; k < dots; ++k) {
                const float part = static_cast<float>(k) / static_cast<float>(dots);
                line.lineTo(screen({p.step + (next.step - p.step) * part, p.value + (next.value - p.value) * zest::bent(part, p.curve, p.bend)}));
            }
        }
        line.lineTo(static_cast<float>(area.getRight()), screen(points.back()).y);
        g.setColour(theme::accent);
        g.strokePath(line, juce::PathStrokeType(2.0f));
        if (points.size() > 200) return; // numa onda densa, as bolinhas esconderiam a linha
        for (const auto& p : points) {
            const auto at = screen(p);
            g.fillEllipse(at.x - 4, at.y - 4, 8, 8);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        dragging_ = bending_ = -1;
        if (!graph().expanded(5).contains(e.getPosition())) return;
        int index = lane(), hit = -1;
        if (index >= 0 && project_.automation[static_cast<size_t>(index)].modulator != zest::Modulator::None) return;
        if (index >= 0 && e.mods.isShiftDown()) { // curvar o trecho debaixo do mouse
            const auto& points = project_.automation[static_cast<size_t>(index)].points;
            for (int i = 0; i + 1 < static_cast<int>(points.size()); ++i)
                if (e.position.x >= screen(points[static_cast<size_t>(i)]).x && e.position.x <= screen(points[static_cast<size_t>(i + 1)]).x)
                    bending_ = i;
            if (bending_ >= 0) {
                bendFrom_ = points[static_cast<size_t>(bending_)].curve;
                pending_ = true;
                return;
            }
        }
        if (index >= 0) {
            const auto& points = project_.automation[static_cast<size_t>(index)].points;
            for (int i = 0; i < static_cast<int>(points.size()); ++i)
                if (screen(points[static_cast<size_t>(i)]).getDistanceFrom(e.position) <= 7) hit = i;
        }
        if (e.mods.isRightButtonDown()) {
            if (hit < 0) return;
            if (onCheckpoint) onCheckpoint();
            auto& points = project_.automation[static_cast<size_t>(index)].points;
            points.erase(points.begin() + hit);
            if (points.empty()) removeLane(index);
            changed();
            return;
        }
        if (hit < 0) {
            if (index >= 0 && project_.automation[static_cast<size_t>(index)].points.size() >= lfo::kMaxPoints) return;
            if (index < 0 && project_.automation.size() >= kMaxLanes) return;
            if (onCheckpoint) onCheckpoint();
            if (index < 0) index = addLane();
            auto& points = project_.automation[static_cast<size_t>(index)].points;
            const auto added = pointAt(e);
            auto where = std::find_if(points.begin(), points.end(), [&](const auto& p) { return p.step > added.step; });
            hit = static_cast<int>(points.insert(where, added) - points.begin());
            changed();
            pending_ = false;
        } else {
            pending_ = true;
        }
        dragging_ = hit;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const int index = lane();
        if (bending_ >= 0 && index >= 0) {
            auto& points = project_.automation[static_cast<size_t>(index)].points;
            if (bending_ + 1 >= static_cast<int>(points.size())) return;
            if (pending_) {
                if (onCheckpoint) onCheckpoint();
                pending_ = false;
            }
            auto& from = project_.automation[static_cast<size_t>(index)].points[static_cast<size_t>(bending_)];
            // arrastar para cima sempre empurra a linha para cima, subindo ou descendo
            const float direction = points[static_cast<size_t>(bending_ + 1)].value >= from.value ? -1.0f : 1.0f;
            from.curve = juce::jlimit(-1.0f, 1.0f, bendFrom_ - direction * static_cast<float>(e.getDistanceFromDragStartY()) / 80.0f);
            changed();
            return;
        }
        if (dragging_ < 0 || index < 0) return;
        auto& points = project_.automation[static_cast<size_t>(index)].points;
        if (dragging_ >= static_cast<int>(points.size())) return;
        auto next = pointAt(e);
        // um ponto não passa por cima dos vizinhos
        if (dragging_ > 0) next.step = juce::jmax(next.step, points[static_cast<size_t>(dragging_ - 1)].step);
        if (dragging_ + 1 < static_cast<int>(points.size())) next.step = juce::jmin(next.step, points[static_cast<size_t>(dragging_ + 1)].step);
        next.curve = points[static_cast<size_t>(dragging_)].curve;
        next.bend = points[static_cast<size_t>(dragging_)].bend;
        if (pending_) {
            if (onCheckpoint) onCheckpoint();
            pending_ = false;
        }
        project_.automation[static_cast<size_t>(index)].points[static_cast<size_t>(dragging_)] = next;
        changed();
    }

private:
    struct Id {
        int insert = 0, slot = 0, param = 0;
        bool operator==(const Id& o) const { return insert == o.insert && slot == o.slot && param == o.param; }
    };
    struct Target {
        Id id;
        juce::String name;
        float min, max, now;
    };

    int find(Id id) const {
        for (size_t i = 0; i < project_.automation.size(); ++i) {
            const auto& a = project_.automation[i];
            if (a.insert == id.insert && a.slot == id.slot && a.param == id.param
                && (!a.points.empty() || a.modulator != zest::Modulator::None))
                return static_cast<int>(i);
        }
        return -1;
    }
    int lane() const {
        for (size_t i = 0; lane_ > 0 && i < project_.automation.size(); ++i)
            if (project_.automation[i].id == lane_) return static_cast<int>(i);
        return find(chosen_);
    }
    void pick(Id id, int lane = 0) {
        chosen_ = id;
        lane_ = lane;
        refresh();
    }
    /** Uma linha nova, da música inteira, para o controle escolhido. */
    int addLane() {
        AutomationLane added;
        added.aimAt({chosen_.insert, chosen_.slot, chosen_.param});
        project_.automation.push_back(std::move(added));
        return static_cast<int>(project_.automation.size()) - 1;
    }
    const Target& target() const {
        for (const auto& t : targets_)
            if (t.id == chosen_) return t;
        return targets_.front();
    }
    juce::Rectangle<int> graph() const { return getLocalBounds().reduced(8).withTrimmedTop(56).withTrimmedBottom(12); }
    float length() const {
        const int index = lane();
        if (index >= 0 && project_.automation[static_cast<size_t>(index)].id > 0) { // em clipes: até o ponto mais distante que algum mostra
            float longest = 0;
            project_.eachArrangement([&](const Arrangement& a) {
                for (const auto& c : a.clips)
                    if (c.automation == project_.automation[static_cast<size_t>(index)].id) longest = juce::jmax(longest, c.skip + c.length);
            });
            if (longest > 0) return longest;
        }
        return juce::jmax(64.0f, project_.songLength());
    }
    float chosenPeriod() const {
        const float bar = static_cast<float>(project_.barSteps());
        const int chosen = period_.getSelectedId();
        return chosen == 1 ? static_cast<float>(project_.meter.beatSteps())
                           : bar * static_cast<float>(chosen == 3 ? 2 : chosen == 4 ? 4 : chosen == 5 ? 8 : 1);
    }
    void removeLane(int index) {
        if (index >= 0 && index < static_cast<int>(project_.automation.size())) arrange::removeLane(project_, static_cast<size_t>(index));
    }
    void paintModulator(juce::Graphics& g, const AutomationLane& current) {
        const auto area = graph();
        const auto& t = target();
        const auto y = [&](float v) { return pointFor(0, (v - t.min) / (t.max - t.min)).y; };
        g.setColour(theme::accent.withAlpha(0.2f));
        g.fillRect(area.getX(), y(current.high), area.getWidth(), juce::jmax(1, y(current.low) - y(current.high)));
        g.setColour(theme::accent);
        g.setFont(theme::font(12));
        const bool follower = current.modulator == zest::Modulator::Follower;
        g.drawFittedText(i18n::tr(theme::utf8(follower ? "O controle sobe quando o canal escolhido fica mais alto. Vale sempre, nos dois modos."
                                              : "O LFO mexe o controle dentro da faixa colorida. Vale sempre, nos dois modos.")),
                         area.reduced(12), juce::Justification::centredTop, 2);
        if (follower) return;
        juce::Path wave;
        for (int x = 0; x <= area.getWidth(); x += 2) {
            const float at = static_cast<float>(x) / static_cast<float>(area.getWidth()) * length() / juce::jmax(0.25f, current.period);
            const float part = at - std::floor(at);
            const float v = current.modulator == zest::Modulator::Sine       ? 0.5f - 0.5f * std::cos(6.2831853f * part)
                            : current.modulator == zest::Modulator::Triangle ? (part < 0.5f ? part * 2 : 2 - part * 2)
                            : current.modulator == zest::Modulator::Ramp     ? part
                            : current.modulator == zest::Modulator::Square   ? (part < 0.5f ? 1.0f : 0.0f)
                                                                             : std::fmod(std::floor(at) * 0.618f, 1.0f);
            const auto py = static_cast<float>(y(current.low + (current.high - current.low) * v));
            if (x == 0) wave.startNewSubPath(static_cast<float>(area.getX()), py);
            else wave.lineTo(static_cast<float>(area.getX() + x), py);
        }
        g.strokePath(wave, juce::PathStrokeType(1.5f));
    }
    juce::Point<float> screen(const zest::AutomationPoint& p) const {
        const auto& t = target();
        return pointFor(p.step, (p.value - t.min) / (t.max - t.min)).toFloat();
    }
    zest::AutomationPoint pointAt(const juce::MouseEvent& e) const {
        const auto area = graph();
        const auto& t = target();
        float step = static_cast<float>(e.x - area.getX()) / static_cast<float>(area.getWidth()) * length();
        const float beat = static_cast<float>(project_.meter.beatSteps());
        if (!e.mods.isAltDown()) step = std::round(step / beat) * beat;
        const float height = static_cast<float>(area.getBottom() - e.y) / static_cast<float>(area.getHeight());
        return {juce::jlimit(0.0f, length(), step), t.min + juce::jlimit(0.0f, 1.0f, height) * (t.max - t.min)};
    }
    void changed() {
        refresh();
        if (onChanged) onChanged();
    }

    Project& project_;
    juce::ComboBox target_, shape_, period_, modulator_;
    juce::TextButton clear_, block_;
    int bending_ = -1;
    float bendFrom_ = 0;
    std::vector<Target> targets_;
    Id chosen_;
    int lane_ = 0; // a linha em clipes que se escolheu; 0: a do controle
    int dragging_ = -1;
    bool pending_ = false;
};
