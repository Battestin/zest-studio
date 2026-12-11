// Automação: uma linha que muda um controle do mixer ao longo da música (só no modo SONG).
#pragma once
#include "Project.hpp"
#include "Lfo.hpp"
#include "Theme.hpp"

class AutomationEditor final : public juce::Component {
public:
    explicit AutomationEditor(Project& project) : project_(project) {
        target_.setWantsKeyboardFocus(false);
        target_.setTooltip(theme::utf8("Qual controle muda ao longo da música"));
        target_.onChange = [this] {
            const int i = target_.getSelectedId() - 1;
            if (i >= 0 && i < static_cast<int>(targets_.size())) chosen_ = targets_[static_cast<size_t>(i)].id;
            repaint();
        };
        addAndMakeVisible(target_);
        clear_.setButtonText("Apagar linha");
        clear_.setWantsKeyboardFocus(false);
        clear_.onClick = [this] {
            if (lane() < 0) return;
            if (onCheckpoint) onCheckpoint();
            project_.automation.erase(project_.automation.begin() + lane());
            changed();
        };
        addAndMakeVisible(clear_);
        shape_.setTextWhenNothingSelected("Gerar onda");
        const char* const shapes[] = {"Seno", "Triângulo", "Rampa", "Quadrada", "Aleatória"}; // ordem de lfo::Shape
        for (int i = 0; i < 5; ++i) shape_.addItem(theme::utf8(shapes[i]), i + 1);
        shape_.setWantsKeyboardFocus(false);
        shape_.setTooltip(theme::utf8("Cria um movimento que se repete (LFO) na música inteira, no lugar da linha atual"));
        shape_.onChange = [this] {
            const int id = shape_.getSelectedId();
            shape_.setSelectedId(0, juce::dontSendNotification);
            if (id > 0) generate(static_cast<lfo::Shape>(id - 1));
        };
        addAndMakeVisible(shape_);
        const char* const periods[] = {"a cada tempo", "a cada compasso", "a cada 2 compassos", "a cada 4 compassos", "a cada 8 compassos"};
        for (int i = 0; i < 5; ++i) period_.addItem(periods[i], i + 1);
        period_.setSelectedId(2, juce::dontSendNotification);
        period_.setWantsKeyboardFocus(false);
        period_.setTooltip(theme::utf8("De quanto em quanto tempo a onda gerada se repete"));
        addAndMakeVisible(period_);
        refresh();
    }

    std::function<void()> onCheckpoint, onChanged;

    juce::ComboBox& shapeBox() { return shape_; }

    /** Troca a linha do controle escolhido por uma onda repetida. */
    void generate(lfo::Shape shape) {
        int index = lane();
        if (index < 0 && project_.automation.size() >= 64) return;
        const float bar = static_cast<float>(project_.barSteps());
        const int chosen = period_.getSelectedId();
        const float period = chosen == 1 ? static_cast<float>(project_.meter.beatSteps())
                             : bar * static_cast<float>(chosen == 3 ? 2 : chosen == 4 ? 4 : chosen == 5 ? 8 : 1);
        const auto& t = target();
        // metade do alcance, em volta do valor atual: dá para ouvir sem estourar
        const float half = (t.max - t.min) * 0.25f;
        const float middle = juce::jlimit(t.min + half, t.max - half, t.now);
        if (onCheckpoint) onCheckpoint();
        if (index < 0) {
            project_.automation.push_back({chosen_.insert, chosen_.slot, chosen_.param, {}});
            index = static_cast<int>(project_.automation.size()) - 1;
        }
        project_.automation[static_cast<size_t>(index)].points = lfo::wave(shape, period, length(), middle - half, middle + half);
        changed();
    }

    /** Chame quando o projeto mudar: refaz a lista de controles. */
    void refresh() {
        targets_.clear();
        for (int i = 0; i < zest::kInserts; ++i) {
            const auto& insert = project_.inserts[static_cast<size_t>(i)];
            const auto where = i == 0 ? juce::String("Master") : juce::String(i) + " " + insert.name;
            targets_.push_back({{i, 0, 0}, where + theme::utf8(" · volume"), 0, kMaxVolume, insert.volume});
            targets_.push_back({{i, 0, 1}, where + theme::utf8(" · pan"), -1, 1, insert.pan});
            for (const auto& slot : insert.slots) {
                const auto& info = zest::effectInfo(slot.type);
                for (int p = 0; p < info.count; ++p)
                    targets_.push_back({{i, slot.id, p},
                                        where + theme::utf8(" · ") + info.name + theme::utf8(" · ") + theme::utf8(info.params[p].label),
                                        info.params[p].min, info.params[p].max, slot.params[static_cast<size_t>(p)]});
            }
        }
        target_.clear(juce::dontSendNotification);
        int selected = 0;
        for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
            const auto& t = targets_[static_cast<size_t>(i)];
            const bool used = find(t.id) >= 0;
            target_.addItem((used ? theme::utf8("● ") : juce::String()) + t.name, i + 1);
            if (t.id == chosen_) selected = i;
        }
        chosen_ = targets_[static_cast<size_t>(selected)].id;
        target_.setSelectedId(selected + 1, juce::dontSendNotification);
        clear_.setEnabled(lane() >= 0);
        repaint();
    }

    /** Pixel de um ponto (usado nos testes). `value` vai de 0 (embaixo) a 1 (em cima). */
    juce::Point<int> pointFor(float step, float value) const {
        const auto area = graph();
        return {area.getX() + juce::roundToInt(step / length() * static_cast<float>(area.getWidth())),
                area.getBottom() - juce::roundToInt(value * static_cast<float>(area.getHeight()))};
    }

    void resized() override {
        auto top = getLocalBounds().reduced(6).removeFromTop(24);
        clear_.setBounds(top.removeFromRight(110));
        top.removeFromRight(6);
        period_.setBounds(top.removeFromRight(140));
        top.removeFromRight(4);
        shape_.setBounds(top.removeFromRight(110));
        top.removeFromRight(6);
        target_.setBounds(top.removeFromLeft(juce::jmax(80, juce::jmin(360, top.getWidth()))));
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
                g.drawText(juce::String(n), x + 3, area.getBottom() + 1, 30, 12, juce::Justification::centredLeft);
            }
        }
        const int index = lane();
        if (index < 0) {
            g.setColour(theme::muted);
            g.setFont(theme::font(12));
            g.drawText(theme::utf8("Clique para criar o primeiro ponto. Arraste para mover; botão direito apaga. Vale no modo SONG."),
                       area, juce::Justification::centred, true);
            return;
        }
        const auto& points = project_.automation[static_cast<size_t>(index)].points;
        juce::Path line;
        line.startNewSubPath(static_cast<float>(area.getX()), screen(points.front()).y);
        for (const auto& p : points) line.lineTo(screen(p));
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
        dragging_ = -1;
        if (!graph().expanded(5).contains(e.getPosition())) return;
        int index = lane(), hit = -1;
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
            if (points.empty()) project_.automation.erase(project_.automation.begin() + index);
            changed();
            return;
        }
        if (hit < 0) {
            if (index >= 0 && project_.automation[static_cast<size_t>(index)].points.size() >= lfo::kMaxPoints) return;
            if (index < 0 && project_.automation.size() >= 64) return;
            if (onCheckpoint) onCheckpoint();
            if (index < 0) {
                project_.automation.push_back({chosen_.insert, chosen_.slot, chosen_.param, {}});
                index = static_cast<int>(project_.automation.size()) - 1;
            }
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
        if (dragging_ < 0 || index < 0) return;
        auto& points = project_.automation[static_cast<size_t>(index)].points;
        if (dragging_ >= static_cast<int>(points.size())) return;
        auto next = pointAt(e);
        // um ponto não passa por cima dos vizinhos
        if (dragging_ > 0) next.step = juce::jmax(next.step, points[static_cast<size_t>(dragging_ - 1)].step);
        if (dragging_ + 1 < static_cast<int>(points.size())) next.step = juce::jmin(next.step, points[static_cast<size_t>(dragging_ + 1)].step);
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
            if (a.insert == id.insert && a.slot == id.slot && a.param == id.param && !a.points.empty()) return static_cast<int>(i);
        }
        return -1;
    }
    int lane() const { return find(chosen_); }
    const Target& target() const {
        for (const auto& t : targets_)
            if (t.id == chosen_) return t;
        return targets_.front();
    }
    juce::Rectangle<int> graph() const { return getLocalBounds().reduced(8).withTrimmedTop(28).withTrimmedBottom(12); }
    float length() const { return juce::jmax(64.0f, project_.songLength()); }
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
    juce::ComboBox target_, shape_, period_;
    juce::TextButton clear_;
    std::vector<Target> targets_;
    Id chosen_;
    int dragging_ = -1;
    bool pending_ = false;
};
