// Modo performance: um botão por pattern para disparar ao vivo. A troca espera a grade
// escolhida, vários patterns podem tocar juntos e cada um pode chamar o seguinte sozinho.
#pragma once
#include "Project.hpp"
#include "Look.hpp"

class Performance final : public juce::Component {
public:
    enum class Follow { Repeat, Next, Previous, Random, Stop };

    explicit Performance(Project& project) : project_(project) {
        const char* const grids[] = {"Na hora", "No próximo tempo", "No próximo compasso", "A cada 2 compassos", "A cada 4 compassos"};
        for (int i = 0; i < 5; ++i) quantize_.addItem(theme::utf8(grids[i]), i + 1);
        quantize_.setSelectedId(3, juce::dontSendNotification);
        quantize_.setTooltip("Quando a troca acontece");
        const char* const follows[] = {"Repetir", "Ir para o próximo", "Ir para o anterior", "Sortear outro", "Parar"};
        for (int i = 0; i < 5; ++i) follow_.addItem(theme::utf8(follows[i]), i + 1);
        follow_.setSelectedId(1, juce::dontSendNotification);
        follow_.setTooltip("O que acontece sozinho depois das voltas");
        for (const int n : {1, 2, 4, 8}) times_.addItem(juce::String(n) + (n == 1 ? " volta" : " voltas"), n);
        times_.setSelectedId(2, juce::dontSendNotification);
        times_.setTooltip("Depois de quantas voltas");
        for (auto* box : {&quantize_, &follow_, &times_}) {
            box->setWantsKeyboardFocus(false);
            addAndMakeVisible(box);
        }
    }

    /** Os patterns pedidos mudaram: o app marca a troca no motor. */
    std::function<void()> onLaunch;

    /** Os patterns escolhidos, em ordem. Vazio: o modo performance não está em uso. */
    const std::vector<int>& layers() const { return layers_; }
    bool active() const { return !layers_.empty(); }
    /** Os que estão soando agora; enquanto uma troca espera, ainda são os anteriores. */
    const std::vector<int>& sounding() const { return sounding_; }
    void clear() {
        layers_.clear();
        sounding_.clear();
        waiting_ = false;
        repaint();
    }
    /** A troca pedida ainda não aconteceu (o botão fica só contornado). */
    void setWaiting(bool waiting) {
        if (waiting == waiting_ && (waiting || sounding_ == layers_)) return;
        waiting_ = waiting;
        if (!waiting) sounding_ = layers_;
        repaint();
    }
    bool waiting() const { return waiting_; }

    /** Toca só o pattern `index`; com `add`, junta ou tira dos que já tocam. */
    void press(int index, bool add) {
        if (index < 0 || index >= count()) return;
        const auto at = std::find(layers_.begin(), layers_.end(), index);
        if (!add) layers_ = {index};
        else if (at == layers_.end()) layers_.insert(std::lower_bound(layers_.begin(), layers_.end(), index), index);
        else if (layers_.size() > 1) layers_.erase(at);
        else return;
        repaint();
        if (onLaunch) onLaunch();
    }

    /** Passos entre as chances de troca; 0 = na hora. */
    float grid() const {
        const float bar = static_cast<float>(project_.barSteps());
        switch (quantize_.getSelectedId()) {
            case 1: return 0;
            case 2: return static_cast<float>(project_.meter.beatSteps());
            case 4: return bar * 2;
            case 5: return bar * 4;
            default: return bar;
        }
    }
    Follow follow() const { return static_cast<Follow>(follow_.getSelectedId() - 1); }
    int times() const { return times_.getSelectedId(); }
    void setFollow(Follow f, int times) {
        follow_.setSelectedId(static_cast<int>(f) + 1, juce::dontSendNotification);
        times_.setSelectedId(times, juce::dontSendNotification);
    }

    /** Vai para o pattern que vem depois, conforme a regra escolhida (não vale para Repeat e Stop). */
    void advance() {
        if (layers_.empty() || count() < 2) return;
        const int from = layers_.front();
        int next = from;
        if (follow() == Follow::Next) next = (from + 1) % count();
        else if (follow() == Follow::Previous) next = (from + count() - 1) % count();
        else if (follow() == Follow::Random) next = (from + 1 + random_.nextInt(count() - 1)) % count();
        else return;
        press(next, false);
    }

    juce::Rectangle<int> pad(int index) const {
        const int columns = juce::jmax(1, (getWidth() - 8) / 128);
        const int width = (getWidth() - 8) / columns;
        return {8 + (index % columns) * width, 40 + (index / columns) * 52, width - 8, 44};
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        for (int i = 0; i < count(); ++i) {
            const auto r = pad(i);
            if (r.getBottom() > getHeight() - 20) break;
            const auto has = [i](const std::vector<int>& v) { return std::find(v.begin(), v.end(), i) != v.end(); };
            const bool on = has(sounding_);
            theme::drawBox(g, r.toFloat(), on ? theme::accent : theme::panel2, 5.0f);
            if (waiting_ && has(layers_) && !on) { // o próximo a entrar
                g.setColour(theme::accent);
                g.drawRoundedRectangle(r.toFloat().reduced(1.5f), 5.0f, 2.0f);
            }
            g.setColour(on ? theme::line : theme::text);
            g.setFont(theme::font(12, on));
            g.drawFittedText(project_.patterns[static_cast<size_t>(i)].name, r.reduced(8, 4), juce::Justification::centred, 2);
        }
        g.setColour(theme::muted);
        g.setFont(theme::font(11));
        g.drawText(theme::utf8("Clique toca o pattern · Ctrl+clique junta ou tira"), getLocalBounds().removeFromBottom(18).reduced(10, 0),
                   juce::Justification::centredLeft);
    }

    void resized() override {
        quantize_.setBounds(8, 8, 170, 24);
        follow_.setBounds(186, 8, 150, 24);
        times_.setBounds(344, 8, 100, 24);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        for (int i = 0; i < count(); ++i)
            if (pad(i).contains(e.getPosition()) && pad(i).getBottom() <= getHeight() - 20) {
                press(i, e.mods.isCtrlDown() || e.mods.isCommandDown());
                return;
            }
    }

private:
    int count() const { return static_cast<int>(project_.patterns.size()); }

    Project& project_;
    juce::ComboBox quantize_, follow_, times_;
    std::vector<int> layers_, sounding_;
    bool waiting_ = false;
    juce::Random random_;
};
