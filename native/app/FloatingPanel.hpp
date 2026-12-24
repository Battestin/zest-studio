// Janela interna: arraste pela barra, redimensione pelas bordas, ✕ fecha, clique traz para frente.
//
// A barra tem, da esquerda para a direita: ▸ (menu de opções da janela), as ferramentas, o título,
// os controles da direita e os três botões (recolher, maximizar, fechar). A janela que não está na
// frente fica com a barra apagada.
#pragma once
#include "Icons.hpp"
#include "Theme.hpp"
#include "I18n.hpp"

class FloatingPanel final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kBar = 28, kFrame = 5; // altura da barra (cada janela pode ter a sua) e moldura

    FloatingPanel(const juce::String& title, juce::Component& content, int minWidth, int minHeight)
        : title_(title), content_(content) {
        constrainer_.setMinimumSize(minWidth, minHeight);
        constrainer_.setMinimumOnscreenAmounts(kBar, 80, kBar, 80);
        const auto button = [this](juce::TextButton& b, const char* icon, const char* name, const char* tip) {
            b.setButtonText(i18n::tr(juce::String::fromUTF8(name)));
            b.getProperties().set("icon", icon);
            b.getProperties().set("flat", true);
            b.setTooltip(i18n::tr(juce::String::fromUTF8(tip)));
            b.setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        };
        button(options_, "options", "Opções", "Opções da janela");
        button(minimise_, "minimise", "Recolher", "Recolher ou abrir de novo");
        button(maximise_, "maximise", "Maximizar", "Maximizar ou voltar ao tamanho normal");
        button(close_, "close", "Fechar", "Fechar (Esc)");
        options_.setVisible(false);
        options_.onClick = [] {};
        minimise_.onClick = [this] { setMinimised(!minimised_); };
        maximise_.onClick = [this] { setMaximised(!maximised_); };
        close_.onClick = [this] { setVisible(false); };
        border_.setBorderThickness(juce::BorderSize<int>(0, kFrame, kFrame, kFrame));
        addAndMakeVisible(content_);
        addAndMakeVisible(border_);
        addAndMakeVisible(corner_);
        setBroughtToFrontOnMouseClick(true);
    }
    ~FloatingPanel() override { setDetached(false); }

    void setTitle(const juce::String& title) {
        if (title == title_) return;
        title_ = title;
        repaint(0, 0, getWidth(), bar_);
    }
    const juce::String& title() const { return title_; }

    /** O ▸ da barra: `show` abre o menu de opções da janela. */
    void setOptions(std::function<void()> show, const char* hint = "Opções da janela") {
        options_.onClick = std::move(show);
        options_.setTooltip(i18n::tr(juce::String::fromUTF8(hint)));
        options_.setVisible(options_.onClick != nullptr);
        resized();
    }
    juce::Component& optionsButton() { return options_; }
    juce::Component& content() { return content_; }
    /** Quais botões a barra tem além do ✕. */
    void setButtons(bool minimise, bool maximise) {
        minimise_.setVisible(minimise);
        maximise_.setVisible(maximise);
        resized();
    }
    /** O alto-falante do título toca o que esta janela mostra; aceso enquanto toca. */
    std::function<void()> onPlay;
    juce::String playHint; // o que o painel de dicas diz do alto-falante
    juce::String getTooltip() override {
        const auto p = getMouseXYRelative();
        return onPlay && p.y < bar_ && p.x >= left_ && p.x < left_ + 18 ? i18n::tr(playHint) : juce::String();
    }
    void setPlaying(bool playing) {
        if (playing == playing_) return;
        playing_ = playing;
        repaint(0, 0, getWidth(), bar_);
    }
    /** Shift + roda no título (o rack troca de pattern por ali). */
    std::function<void(int)> onTitleWheel;
    /** Ajusta a largura pedida ao puxar a borda (o rack mostra passos inteiros). */
    void setSnapWidth(std::function<int(int)> snap) { constrainer_.snapWidth = std::move(snap); }
    /** Altura da barra, tamanho da letra do título e a cor do risco em volta do conteúdo. */
    void setBar(int height, float letter, juce::Colour edge) {
        bar_ = height;
        letter_ = letter;
        edge_ = edge;
        resized();
    }
    int bar() const { return bar_; }
    /** O conteúdo quer outro tamanho: a janela o abraça, sem sair do lugar. */
    void wrap(juce::Point<int> size) {
        if (minimised_) return;
        setSize(size.x + 2 * kFrame, bar_ + size.y + kFrame);
        resized();
    }
    /** Tamanho fixo e sem o alto-falante; o que está entre parênteses no título fica apagado. */
    void setPlain() {
        plain_ = true;
        border_.setVisible(false);
        corner_.setVisible(false);
        resized();
    }
    /** Botão direito no título. */
    std::function<void()> onTitleMenu;
    /** Altura do rodapé do conteúdo que tem a cor da moldura (o traço escuro termina antes dele). */
    void setFoot(int height) { foot_ = height; }
    /** Um clique no título (o piano roll troca de canal por ali). */
    std::function<void()> onTitle;

    /** Como nas teclas F: abre ou traz para frente; se já está na frente, fecha. */
    void toggle() {
        if (isVisible() && !minimised_ && isActive()) setVisible(false);
        else open();
    }
    void open() {
        setMinimised(false);
        setVisible(true);
        toFront(false);
        content_.grabKeyboardFocus();
    }

    /** Ferramentas à esquerda, depois do ▸. */
    void setLeftTools(juce::Component& tools) {
        leftTools_ = &tools;
        addAndMakeVisible(tools);
        resized();
    }
    /** Controles à direita, antes dos botões da janela. */
    void setTools(juce::Component& tools) {
        tools_ = &tools;
        addAndMakeVisible(tools);
        resized();
    }

    bool isMaximised() const { return maximised_; }
    bool isMinimised() const { return minimised_; }
    juce::Button& maximiseButton() { return maximise_; }
    /** Ocupa toda a área de trabalho; de novo, volta para onde estava. */
    void setMaximised(bool maximised) {
        if (maximised == maximised_) return;
        if (detached()) return;
        if (getParentComponent() == nullptr) return;
        if (maximised) setMinimised(false);
        maximised_ = maximised;
        corner_.setVisible(!maximised && !plain_);
        border_.setVisible(!maximised && !plain_);
        if (maximised) {
            restore_ = getBounds();
            toFront(false);
            parentSizeChanged();
        } else {
            setBounds(restore_);
        }
    }
    /** Recolhe a janela até sobrar só a barra, no pé da área de trabalho. */
    void setMinimised(bool minimised) {
        if (minimised == minimised_ || detached()) return;
        auto* parent = getParentComponent();
        if (parent == nullptr) return;
        if (minimised) {
            setMaximised(false);
            unfolded_ = getBounds();
            minimised_ = true;
            int x = 0; // ao lado das que já estão recolhidas
            for (auto* child : parent->getChildren())
                if (auto* other = dynamic_cast<FloatingPanel*>(child); other != nullptr && other != this && other->minimised_ && other->isVisible())
                    x = juce::jmax(x, other->getRight() + 2);
            setBounds(x, parent->getHeight() - bar_, 190, bar_);
        } else {
            minimised_ = false;
            setBounds(unfolded_);
        }
        content_.setVisible(!minimised_);
        corner_.setVisible(!minimised_ && !plain_);
        border_.setVisible(!minimised_ && !plain_);
        resized();
    }

    /** Solta da janela principal: vira uma janela própria, que pode ir para outro monitor. */
    void setDetached(bool detach) {
        if (detach == detached()) return;
        if (detach) {
            if (getParentComponent() == nullptr) return;
            setMaximised(false);
            setMinimised(false);
            home_ = getParentComponent();
            homeBounds_ = getBounds();
            const auto place = localAreaToGlobal(getLocalBounds());
            home_->removeChildComponent(this);
            setBounds(place);
            addToDesktop(juce::ComponentPeer::windowAppearsOnTaskbar | juce::ComponentPeer::windowHasMinimiseButton);
            setVisible(true);
            toFront(true);
        } else {
            removeFromDesktop();
            auto* home = home_.getComponent();
            home_ = nullptr;
            if (home == nullptr) return;
            home->addAndMakeVisible(this);
            setBounds(homeBounds_);
        }
        resized();
    }
    bool detached() const { return isOnDesktop(); }
    /** Teclas numa janela solta: ela não está dentro da principal, então repassa. */
    std::function<bool(const juce::KeyPress&)> onKey;
    std::function<bool(bool)> onKeyState;
    bool keyPressed(const juce::KeyPress& key) override { return detached() && onKey && onKey(key); }
    bool keyStateChanged(bool down) override { return detached() && onKeyState && onKeyState(down); }

    void parentSizeChanged() override {
        auto* parent = getParentComponent();
        if (parent == nullptr) return;
        if (maximised_) setBounds(parent->getLocalBounds());
        else if (minimised_) setTopLeftPosition(getX(), parent->getHeight() - bar_);
    }

    /** A janela da frente é a última visível na área de trabalho. */
    bool isActive() const {
        const auto* parent = getParentComponent();
        if (parent == nullptr) return true;
        for (int i = parent->getNumChildComponents() - 1; i >= 0; --i)
            if (parent->getChildComponent(i)->isVisible()) return parent->getChildComponent(i) == this;
        return false;
    }
    void broughtToFront() override { focusMoved(); }
    void visibilityChanged() override {
        focusMoved();
        if (onVisible) onVisible();
    }
    /** Abriu ou fechou (acende o botão dela na barra de cima). */
    std::function<void()> onVisible;

    void paint(juce::Graphics& g) override {
        const bool active = isActive();
        g.fillAll(theme::bar);
        g.setColour(juce::Colour(0xff454e53));
        g.fillRect(1, 1, getWidth() - 2, 1);
        if (!minimised_) {
            g.setColour(edge_);
            g.drawRect(kFrame - 1, bar_ - 1, getWidth() - 2 * kFrame + 2, getHeight() - bar_ - kFrame - foot_ + 2);
        }
        const auto area = titleArea();
        if (area.getWidth() < 24) return;
        const auto ink = juce::Colour(0xffd5dde2).withAlpha(active ? 1.0f : 0.5f);
        g.setFont(titleFont());
        if (plain_) {
            const int cut = title_.lastIndexOf(" (");
            const auto name = i18n::tr(cut > 0 ? title_.substring(0, cut) : title_);
            g.setColour(ink);
            g.drawText(name, area, juce::Justification::centredLeft, true);
            if (cut <= 0) return;
            g.setColour(ink.withMultipliedAlpha(0.6f));
            g.drawText(title_.substring(cut + 1), area.withTrimmedLeft(juce::roundToInt(juce::GlyphArrangement::getStringWidth(titleFont(), name)) + 3), juce::Justification::centredLeft, true);
            return;
        }
        theme::drawIcon(g, "title", area.withWidth(16).toFloat(), playing_ ? theme::accent : ink, 16.0f);
        g.setColour(ink);
        g.drawText(i18n::tr(title_), area.withTrimmedLeft(19), juce::Justification::centredLeft, true);
    }
    void paintOverChildren(juce::Graphics& g) override {
        g.setColour(theme::line);
        g.drawRect(getLocalBounds());
    }
    void resized() override {
        const int w = getWidth();
        const int middle = bar_ < 28 ? (bar_ - 20) / 2 : 4;
        const auto small = [middle](juce::Component& c, int x) { c.setBounds(x - 10, middle, 20, 20); };
        int right = w - 14;
        for (auto* b : {&close_, &maximise_, &minimise_})
            if (b->isVisible()) {
                small(*b, right);
                right -= 19;
            }
        small(options_, 16);
        int left = options_.isVisible() ? 28 : 10;
        if (leftTools_ != nullptr && leftTools_->getWidth() > 0) {
            leftTools_->setVisible(!minimised_);
            leftTools_->setTopLeftPosition(left, (bar_ - leftTools_->getHeight()) / 2);
            left += leftTools_->getWidth() + 5;
        }
        left_ = minimised_ ? (options_.isVisible() ? 28 : 10) : left;
        right_ = right + 5;
        if (tools_ != nullptr) {
            tools_->setVisible(!minimised_);
            tools_->setTopLeftPosition(right + 9 - tools_->getWidth(), (bar_ - tools_->getHeight()) / 2);
            if (!minimised_ && tools_->getWidth() > 0) right_ = tools_->getX() - 6;
        }
        if (auto* parent = getParentComponent()) parent->repaint();
        if (!minimised_) content_.setBounds(getLocalBounds().withTrimmedTop(bar_).withTrimmedLeft(kFrame).withTrimmedRight(kFrame).withTrimmedBottom(kFrame));
        border_.setBounds(getLocalBounds());
        corner_.setBounds(w - 12, getHeight() - 12, 12, 12);
        border_.toFront(false);
        corner_.toFront(false);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        dragging_ = e.y < bar_ && !maximised_ && !e.mods.isPopupMenu();
        if (e.eventComponent == this && e.y < bar_ && e.mods.isPopupMenu() && onTitleMenu) onTitleMenu();
        if (dragging_) dragger_.startDraggingComponent(this, e);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        // o ouvinte da janela principal também vê cliques dos filhos
        if (e.eventComponent != this || !e.mouseWasClicked() || e.mods.isPopupMenu() || !titleArea().contains(e.getPosition())) return;
        if (onPlay && e.x < left_ + 18) onPlay();
        else if (onTitle) onTitle();
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const float by = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? wheel.deltaX : wheel.deltaY; // com Shift, a roda pode vir de lado
        if (e.y < bar_ && e.mods.isShiftDown() && onTitleWheel && std::abs(by) > 0) onTitleWheel(by > 0 ? -1 : 1);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.eventComponent != this || e.y >= bar_) return;
        if (minimised_) setMinimised(false);
        else if (maximise_.isVisible()) setMaximised(!maximised_);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging_) dragger_.dragComponent(this, e, &constrainer_);
    }
    /** Menor tamanho útil (as disposições de janelas respeitam). */
    juce::Point<int> minimum() const { return {constrainer_.getMinimumWidth(), constrainer_.getMinimumHeight()}; }

private:
    juce::Rectangle<int> titleArea() const { return {left_, 0, juce::jmax(0, right_ - left_), bar_}; }
    /** Acende a barra da janela da frente e apaga a das outras. */
    void focusMoved() {
        auto* parent = getParentComponent();
        if (parent == nullptr) {
            shade();
            return;
        }
        for (auto* child : parent->getChildren())
            if (auto* panel = dynamic_cast<FloatingPanel*>(child)) panel->shade();
        parent->repaint();
    }
    void shade() {
        const float alpha = isActive() ? 1.0f : 0.55f;
        for (juce::Component* c : {static_cast<juce::Component*>(&options_), static_cast<juce::Component*>(&minimise_),
                                   static_cast<juce::Component*>(&maximise_), static_cast<juce::Component*>(&close_), leftTools_, tools_})
            if (c != nullptr) c->setAlpha(alpha);
        repaint(0, 0, getWidth(), bar_);
    }
    juce::Font titleFont() const { return theme::medium(letter_ * 0.905f); }
    juce::String title_;
    juce::Component& content_;
    juce::TextButton options_, minimise_, maximise_, close_;
    juce::Component *tools_ = nullptr, *leftTools_ = nullptr;
    juce::Component::SafePointer<juce::Component> home_;
    juce::Rectangle<int> restore_, unfolded_, homeBounds_;
    int left_ = 10, right_ = 100, foot_ = 0, bar_ = kBar;
    float letter_ = 12.5f;
    juce::Colour edge_{0xff242d32};
    bool maximised_ = false, minimised_ = false, playing_ = false, plain_ = false;
    struct Constrainer final : juce::ComponentBoundsConstrainer {
        std::function<int(int)> snapWidth;
        void checkBounds(juce::Rectangle<int>& bounds, const juce::Rectangle<int>& before, const juce::Rectangle<int>& limits, bool top, bool left, bool bottom,
                         bool right) override {
            juce::ComponentBoundsConstrainer::checkBounds(bounds, before, limits, top, left, bottom, right);
            if (!snapWidth || (!left && !right)) return;
            const int width = snapWidth(bounds.getWidth());
            if (left) bounds.setLeft(bounds.getRight() - width);
            else bounds.setWidth(width);
        }
    } constrainer_;
    juce::ResizableBorderComponent border_{this, &constrainer_};
    juce::ResizableCornerComponent corner_{this, &constrainer_};
    juce::ComponentDragger dragger_;
    bool dragging_ = false;
};
