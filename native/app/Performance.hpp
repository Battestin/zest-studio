// Modo performance: um botão por pattern para disparar ao vivo. A troca espera a grade
// escolhida, vários patterns podem tocar juntos e cada um pode chamar o seguinte sozinho.
#pragma once
#include "Project.hpp"
#include "I18n.hpp"
#include "Look.hpp"

class Performance final : public juce::Component {
public:
    enum class Follow { Repeat, Next, Previous, Random, Stop };

    explicit Performance(Project& project) : project_(project) {
        const char* const grids[] = {"Na hora", "No próximo tempo", "No próximo compasso", "A cada 2 compassos", "A cada 4 compassos"};
        for (int i = 0; i < 5; ++i) quantize_.addItem(i18n::tr(theme::utf8(grids[i])), i + 1);
        quantize_.setSelectedId(3, juce::dontSendNotification);
        quantize_.setTooltip(i18n::tr("Quando a troca acontece"));
        const char* const follows[] = {"Repetir", "Ir para o próximo", "Ir para o anterior", "Sortear outro", "Parar"};
        for (int i = 0; i < 5; ++i) follow_.addItem(i18n::tr(theme::utf8(follows[i])), i + 1);
        follow_.setSelectedId(1, juce::dontSendNotification);
        follow_.setTooltip(i18n::tr("O que acontece sozinho depois das voltas"));
        for (const int n : {1, 2, 4, 8}) times_.addItem(i18n::tr(juce::String(n) + (n == 1 ? " volta" : " voltas")), n);
        times_.setSelectedId(2, juce::dontSendNotification);
        times_.setTooltip(i18n::tr("Depois de quantas voltas"));
        for (auto* box : {&quantize_, &follow_, &times_}) {
            box->setWantsKeyboardFocus(false);
            addAndMakeVisible(box);
        }
        pads_.setTooltip(i18n::tr(theme::utf8("As notas do controlador a partir do dó grave (36) apertam os botões, em ordem")));
        pads_.setWantsKeyboardFocus(false);
        addAndMakeVisible(pads_);
    }

    /** Os patterns pedidos mudaram: o app marca a troca no motor. */
    std::function<void()> onLaunch;
    std::function<void()> onCheckpoint, onEdited; // antes e depois de mudar o projeto

    static constexpr int kFirstPadNote = 36;
    bool padsFromController() const { return pads_.getToggleState(); }
    void setPadsFromController(bool on) { pads_.setToggleState(on, juce::dontSendNotification); }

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
        pressed_ = index;
        repaint();
        if (onLaunch) onLaunch();
    }

    /** Guarda o que está escolhido agora como uma cena. */
    void saveScene() {
        if (layers_.empty()) return;
        if (onCheckpoint) onCheckpoint();
        project_.scenes.push_back({"Cena " + juce::String(static_cast<int>(project_.scenes.size()) + 1), layers_});
        if (onEdited) onEdited();
        repaint();
    }
    void launchScene(int index) {
        if (index < 0 || index >= static_cast<int>(project_.scenes.size())) return;
        std::vector<int> which;
        for (const int i : project_.scenes[static_cast<size_t>(index)].patterns)
            if (i >= 0 && i < count()) which.push_back(i);
        if (which.empty()) return;
        layers_ = which;
        pressed_ = which.front();
        repaint();
        if (onLaunch) onLaunch();
    }
    /** O botão da cena `index`; o índice depois da última é o de salvar. */
    juce::Rectangle<int> sceneButton(int index) const { return {8 + index * 84, getHeight() - 46, 78, 22}; }
    /** A última troca pedida continua do mesmo ponto da volta? */
    bool legato() const { return pressed_ >= 0 && pressed_ < count() && pattern(pressed_).padLegato; }
    /** Chance, em %, de a ação automática acontecer. */
    int chance() const { return layers_.empty() ? 100 : pattern(layers_.front()).padChance; }

    /** Passos entre as chances de troca; 0 = na hora. */
    float grid() const {
        const float bar = static_cast<float>(project_.barSteps());
        const int own = pressed_ >= 0 && pressed_ < count() ? pattern(pressed_).padGrid : 0;
        switch (own != 0 ? own : quantize_.getSelectedId()) {
            case 1: return 0;
            case 2: return static_cast<float>(project_.meter.beatSteps());
            case 4: return bar * 2;
            case 5: return bar * 4;
            default: return bar;
        }
    }
    /** A regra do pattern que está tocando; sem regra própria, a geral. */
    Follow follow() const {
        const int own = layers_.empty() ? 0 : pattern(layers_.front()).padFollow;
        return static_cast<Follow>((own != 0 ? own : follow_.getSelectedId()) - 1);
    }
    int times() const {
        const int own = layers_.empty() ? 0 : pattern(layers_.front()).padTimes;
        return own != 0 ? own : times_.getSelectedId();
    }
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
            if (r.getBottom() > getHeight() - 50) break;
            const auto has = [i](const std::vector<int>& v) { return std::find(v.begin(), v.end(), i) != v.end(); };
            const bool on = has(sounding_);
            theme::drawBox(g, r.toFloat(), on ? theme::accent : theme::panel2, 5.0f);
            if (waiting_ && has(layers_) && !on) { // o próximo a entrar
                g.setColour(theme::accent);
                g.drawRoundedRectangle(r.toFloat().reduced(1.5f), 5.0f, 2.0f);
            }
            g.setColour(on ? theme::line : theme::text);
            g.setFont(theme::font(12, on));
            const auto& own = pattern(i);
            const bool special = own.padGrid || own.padFollow || own.padTimes || own.padChance != 100 || own.padLegato || own.padAudio >= 0;
            g.drawFittedText(i18n::tr(own.name + (special ? theme::utf8(" •") : juce::String())), r.reduced(8, 4), juce::Justification::centred, 2);
        }
        g.setFont(theme::font(11));
        for (int i = 0; i <= static_cast<int>(project_.scenes.size()); ++i) {
            const auto r = sceneButton(i);
            if (r.getRight() > getWidth()) break;
            const bool save = i == static_cast<int>(project_.scenes.size());
            const bool on = !save && project_.scenes[static_cast<size_t>(i)].patterns == sounding_;
            theme::drawBox(g, r.toFloat(), on ? theme::accent : theme::panel2, 4.0f);
            g.setColour(on ? theme::line : save ? theme::muted : theme::text);
            g.drawFittedText(i18n::tr(save ? theme::utf8("+ Cena") : project_.scenes[static_cast<size_t>(i)].name), r.reduced(4, 0),
                             juce::Justification::centred, 1);
        }
        g.setColour(theme::muted);
        g.setFont(theme::font(11));
        theme::drawText(g, i18n::tr(theme::utf8("Clique toca · Ctrl+clique junta · botão direito: regras do botão")), getLocalBounds().removeFromBottom(18).reduced(10, 0),
                   juce::Justification::centredLeft);
    }

    void resized() override {
        quantize_.setBounds(8, 8, 170, 24);
        follow_.setBounds(186, 8, 150, 24);
        times_.setBounds(344, 8, 100, 24);
        pads_.setBounds(450, 8, juce::jmax(0, getWidth() - 458), 24);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        for (int i = 0; i < count(); ++i)
            if (pad(i).contains(e.getPosition()) && pad(i).getBottom() <= getHeight() - 50) {
                if (e.mods.isPopupMenu()) padMenu(i).showMenuAsync(juce::PopupMenu::Options());
                else press(i, e.mods.isCtrlDown() || e.mods.isCommandDown());
                return;
            }
        for (int i = 0; i <= static_cast<int>(project_.scenes.size()); ++i) {
            if (!sceneButton(i).contains(e.getPosition())) continue;
            if (i == static_cast<int>(project_.scenes.size())) {
                saveScene();
            } else if (e.mods.isPopupMenu()) {
                juce::PopupMenu menu;
                menu.addItem(i18n::tr("Apagar esta cena"), [this, i] {
                    if (i >= static_cast<int>(project_.scenes.size())) return;
                    if (onCheckpoint) onCheckpoint();
                    project_.scenes.erase(project_.scenes.begin() + i);
                    if (onEdited) onEdited();
                    repaint();
                });
                menu.showMenuAsync(juce::PopupMenu::Options());
            } else {
                launchScene(i);
            }
            return;
        }
    }

    /** As regras próprias de um botão. */
    juce::PopupMenu padMenu(int index) {
        juce::PopupMenu menu;
        const auto& own = pattern(index);
        const auto text = [](const char* s) { return theme::utf8(s); };
        using Options = std::vector<std::pair<int, juce::String>>;
        const auto choose = [this, index](int Pattern::*field, const Options& options, int now) {
            juce::PopupMenu list;
            for (const auto& option : options)
                list.addItem(i18n::tr(option.second), true, option.first == now, [this, index, field, value = option.first] {
                    change(index, [&](Pattern& p) { p.*field = value; });
                });
            return list;
        };
        menu.addSectionHeader(i18n::tr(own.name));
        menu.addSubMenu(i18n::tr("Quando entra"), choose(&Pattern::padGrid,
                                               {{0, "Igual ao geral"}, {1, "Na hora"}, {2, text("No próximo tempo")},
                                                {3, text("No próximo compasso")}, {4, "A cada 2 compassos"}, {5, "A cada 4 compassos"}},
                                               own.padGrid));
        menu.addSubMenu(i18n::tr("Depois das voltas"), choose(&Pattern::padFollow,
                                                    {{0, "Igual ao geral"}, {1, "Repetir"}, {2, text("Ir para o próximo")},
                                                     {3, "Ir para o anterior"}, {4, "Sortear outro"}, {5, "Parar"}},
                                                    own.padFollow));
        menu.addSubMenu(i18n::tr("Quantas voltas"), choose(&Pattern::padTimes, {{0, "Igual ao geral"}, {1, "1"}, {2, "2"}, {4, "4"}, {8, "8"}},
                                                 own.padTimes));
        menu.addSubMenu(i18n::tr("Chance de acontecer"), choose(&Pattern::padChance, {{100, "Sempre"}, {75, "75%"}, {50, "50%"}, {25, "25%"}},
                                                      own.padChance));
        menu.addItem(i18n::tr(text("Entrar sem recomeçar (legato)")), true, own.padLegato, [this, index] {
            change(index, [](Pattern& p) { p.padLegato = !p.padLegato; });
        });
        Options sounds{{-1, "Nenhum"}};
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
            if (project_.channels[static_cast<size_t>(c)].sample != nullptr)
                sounds.push_back({c, project_.channels[static_cast<size_t>(c)].name});
        menu.addSubMenu(i18n::tr(text("Áudio em loop junto")), choose(&Pattern::padAudio, sounds, own.padAudio), sounds.size() > 1);
        return menu;
    }

private:
    int count() const { return static_cast<int>(project_.patterns.size()); }
    const Pattern& pattern(int i) const { return project_.patterns[static_cast<size_t>(i)]; }
    void change(int index, const std::function<void(Pattern&)>& how) {
        if (index >= count()) return;
        if (onCheckpoint) onCheckpoint();
        how(project_.patterns[static_cast<size_t>(index)]);
        repaint();
        if (onEdited) onEdited();
    }

    Project& project_;
    juce::ToggleButton pads_{i18n::tr("Pads no controlador")};
    int pressed_ = -1;
    juce::ComboBox quantize_, follow_, times_;
    std::vector<int> layers_, sounding_;
    bool waiting_ = false;
    juce::Random random_;
};
