// Janela interna: arraste pela barra, redimensione pelas bordas, ✕ fecha, clique traz para frente.
//
// A barra tem, da esquerda para a direita: ▸ (menu de opções da janela), as ferramentas, o título,
// os controles da direita e os três botões (recolher, maximizar, fechar). A janela que não está na
// frente fica com a barra apagada.
#pragma once
#include "Icons.hpp"
#include "Look.hpp"
#include "Theme.hpp"
#include "I18n.hpp"

class FloatingPanel final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kBar = 28, kFrame = 6; // altura da barra (cada janela pode ter a sua) e moldura: o traço de fora e a borda

    FloatingPanel(const juce::String& title, juce::Component& content, int minWidth, int minHeight)
        : title_(title), content_(content) {
        constrainer_.setMinimumSize(minWidth, minHeight);
        constrainer_.setMinimumOnscreenAmounts(kBar, 80, kBar, 80);
        const auto button = [this](juce::TextButton& b, const char* icon, const char* name, const char* tip) {
            b.setButtonText(i18n::tr(juce::String::fromUTF8(name)));
            b.getProperties().set("icon", icon);
            b.getProperties().set("flat", true);
            b.getProperties().set("glow", true);
            b.getProperties().set("iconsize", &b == &options_ ? 13.0f : 16.0f);
            b.getProperties().set("tint", static_cast<juce::int64>(&b == &minimise_ || &b == &maximise_ ? 0xff37bcff : 0xffff9c35));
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
        border_.setBorderThickness(frame_);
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
    /** O título em partes: cada uma tem um nome, que abre uma lista (o ▸ depois dele também). */
    struct Part {
        juce::String lead; // o começo que não é o nome ("Playlist - ")
        juce::String text, hint;
        std::function<void()> open;                 // a lista
        std::function<void()> other;                // o botão direito em cima do nome
        std::function<void(int by, bool all)> wheel; // a roda; com Ctrl, `all`
    };
    void setParts(std::vector<Part> parts) {
        parts_ = std::move(parts);
        repaint(0, 0, getWidth(), bar_);
    }
    /** A lista de uma parte abre embaixo deste retângulo, um pouco antes do nome. */
    juce::Rectangle<int> listArea(size_t part) const { return partArea(part).withHeight(bar_ - 1).translated(-3, 0); }
    /** O nome fica aceso enquanto a lista da parte está aberta; -1: nenhuma. */
    void setOpenPart(int part) {
        openPart_ = part;
        repaint(0, 0, getWidth(), bar_);
    }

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
    /** O botão direito no alto-falante: para e volta ao começo. */
    std::function<void()> onStop;
    juce::String playHint; // o que o painel de dicas diz do alto-falante
    juce::String getTooltip() override {
        const auto p = getMouseXYRelative();
        if (p.y >= bar_) return {};
        if (onPlay && playArea().contains(p)) return i18n::tr(playHint);
        const int part = partUnder(p);
        return part >= 0 ? i18n::tr(parts_[static_cast<size_t>(part)].hint) : juce::String();
    }
    void setPlaying(bool playing) {
        if (playing == playing_) return;
        playing_ = playing;
        repaint(0, 0, getWidth(), bar_);
    }
    /** A cor do alto-falante enquanto toca e a do círculo em volta dele; com `whole`, ele acende inteiro só de passar o mouse. */
    void setPlayInk(juce::Colour playing, juce::Colour halo, bool whole = false) {
        playInk_ = playing;
        halo_ = halo;
        wholeHalo_ = whole;
    }
    /** Shift + roda no título (o rack troca de pattern por ali). */
    std::function<void(int)> onTitleWheel;
    /** Ajusta a largura pedida ao puxar a borda (o rack mostra passos inteiros). */
    void setSnapWidth(std::function<int(int)> snap) { constrainer_.snapWidth = std::move(snap); }
    /** Altura da barra, tamanho da letra do título, a cor do risco em volta do conteúdo e onde o título começa depois do alto-falante. */
    void setBar(int height, float letter, juce::Colour edge, int textFrom = 24) {
        bar_ = height;
        letter_ = letter;
        edge_ = edge;
        textFrom_ = textFrom;
        resized();
    }
    int bar() const { return bar_; }
    /** A moldura em volta do conteúdo, contando o traço de fora (e o risco em volta do conteúdo, quando há). */
    void setFrame(int left, int right, int foot) {
        frame_ = {0, left, foot, right};
        border_.setBorderThickness(frame_);
        resized();
    }
    const juce::BorderSize<int>& frame() const { return frame_; }
    /** A largura que a janela tem com o conteúdo desta largura, e a altura. */
    int across(int content) const { return content + frame_.getLeftAndRight(); }
    int down(int content) const { return bar_ + content + frame_.getBottom(); }
    /** O conteúdo quer outro tamanho: a janela o abraça, sem sair do lugar. */
    void wrap(juce::Point<int> size) {
        if (minimised_) return;
        setSize(across(size.x), down(size.y));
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

    /** Ferramentas à esquerda, depois do ▸, e o espaço até o alto-falante. */
    void setLeftTools(juce::Component& tools, int from = 26, int gap = 12) {
        if (tools_ == &tools) tools_ = nullptr;
        leftTools_ = &tools;
        toolsFrom_ = from;
        gap_ = gap;
        addAndMakeVisible(tools);
        resized();
    }
    /** Controles à direita, antes dos botões da janela. */
    void setTools(juce::Component& tools) {
        tools_ = &tools;
        addAndMakeVisible(tools);
        resized();
    }

    /** O mesmo grupo de ferramentas da esquerda, agora do lado direito; `gap`: até os botões da janela. */
    void setRightTools(juce::Component& tools, int gap) {
        if (leftTools_ == &tools) leftTools_ = nullptr;
        toolsGap_ = gap;
        setTools(tools);
    }
    /** O título escrito a partir daqui, contando do conteúdo, e sem o alto-falante; -1: no lugar de sempre. */
    void setTitleAt(int x) {
        if (x == titleAt_) return;
        titleAt_ = x;
        repaint(0, 0, getWidth(), bar_);
    }
    /** Desenha o fio em volta do conteúdo, quando ele não é de uma cor só. */
    std::function<void(juce::Graphics&, juce::Rectangle<int>)> paintRim;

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
            theme::samePainter(*this);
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

    /** Acende a barra da janela da frente e apaga a das outras. */
    static void shadeAll(juce::Component& desk) {
        for (auto* child : desk.getChildren())
            if (auto* panel = dynamic_cast<FloatingPanel*>(child)) panel->shade();
        desk.repaint();
    }
    /** A janela da frente é a última visível na área de trabalho. */
    bool isActive() const {
        const auto* parent = getParentComponent();
        if (parent == nullptr) return true;
        for (int i = parent->getNumChildComponents() - 1; i >= 0; --i)
            if (parent->getChildComponent(i)->isVisible()) return parent->getChildComponent(i) == this;
        return false;
    }
    void visibilityChanged() override {
        focusMoved();
        if (onVisible) onVisible();
    }
    /** Abriu ou fechou (acende o botão dela na barra de cima). */
    std::function<void()> onVisible;

    void paint(juce::Graphics& g) override {
        const bool active = isActive();
        g.fillAll(theme::ground(content_)); // uma janela que não está na frente clareia, e tudo na barra dela fica pela metade
        g.setColour(juce::Colour(active ? 0xff4a5358 : 0xff4c555a));
        g.fillRect(1, 1, getWidth() - 2, 1);
        if (!minimised_ && !edge_.isTransparent()) {
            g.setColour(edge_);
            g.drawRect(contentArea().withTrimmedBottom(foot_).expanded(1));
        }
        if (!minimised_ && paintRim) paintRim(g, contentArea().expanded(1));
        const auto area = titleArea();
        if (area.getWidth() < 24) return;
        const float strength = active ? 1.0f : 0.5f;
        const auto ink = theme::kIconInk.withAlpha(strength);
        if (plain_) {
            const int cut = title_.lastIndexOf(" (");
            const auto name = i18n::tr(cut > 0 ? title_.substring(0, cut) : title_);
            g.setColour(ink);
            write(g, name, area.getX());
            if (cut <= 0) return;
            g.setColour(ink.withMultipliedAlpha(0.6f));
            write(g, title_.substring(cut + 1), area.getX() + widthOf(name) + 3);
            return;
        }
        if (titleAt_ >= 0) {
            g.setColour(ink);
            return write(g, i18n::tr(title_), minimised_ ? left_ : juce::jmax(left_, frame_.getLeft() + titleAt_));
        }
        const auto speaker = playArea().toFloat();
        const bool lit = playing_ || (hotPlay_ && wholeHalo_);
        if (hotPlay_) theme::drawHalo(g, speaker, playing_ ? playInk_ : halo_, true);
        theme::drawIcon(g, "title", speaker, lit ? playInk_.withAlpha(strength) : ink, 16.0f);
        g.setColour(ink);
        if (parts_.empty()) return write(g, i18n::tr(title_), left_ + textFrom_);
        for (size_t i = 0; i < parts_.size(); ++i) {
            const auto name = partArea(i);
            const bool hot = static_cast<int>(i) == openPart_ || static_cast<int>(i) == hotPart_;
            g.setColour(ink);
            write(g, i18n::tr(parts_[i].lead), name.getX() - leadWidth(i));
            if (hot) g.setColour(theme::kTitleLit.withAlpha(strength));
            write(g, i18n::tr(parts_[i].text), name.getX());
            const auto arrow = juce::Rectangle<float>(20, 20).withCentre({static_cast<float>(name.getRight()) - 5.0f, static_cast<float>(playArea().getCentreY()) + 0.5f});
            if (arrow.getRight() - 8 > static_cast<float>(area.getRight())) continue;
            if (hot) theme::drawUnfolded(g, arrow.getCentre(), theme::kTitleLit.withAlpha(strength));
            else theme::drawIcon(g, "options", arrow, juce::Colour(0xff869198).withMultipliedAlpha(strength), 10.5f);
        }
    }
    void paintOverChildren(juce::Graphics& g) override {
        g.setColour(juce::Colour(isActive() ? 0xff2a3338 : 0xff2d363b));
        g.drawRect(getLocalBounds());
    }
    void resized() override {
        const int w = getWidth();
        const auto small = [this](juce::Component& c, int x) { c.setBounds(x - 10, iconTop(), 21, 21); }; // `x` é o pixel do meio
        int right = w - 15;
        for (auto* b : {&close_, &maximise_, &minimise_})
            if (b->isVisible()) {
                small(*b, right);
                right -= 19;
            }
        small(options_, 15);
        int left = options_.isVisible() ? toolsFrom_ : 10;
        if (leftTools_ != nullptr && leftTools_->getWidth() > 0) {
            leftTools_->setVisible(!minimised_);
            leftTools_->setTopLeftPosition(left, leftTools_->getHeight() == 21 ? iconTop() : (bar_ - leftTools_->getHeight()) / 2);
            left += leftTools_->getWidth() + gap_;
        } else if (leftTools_ != nullptr) {
            left += 1; // sem a engrenagem, o título encosta no ▸
        }
        left_ = minimised_ ? (options_.isVisible() ? 28 : 10) : left;
        right_ = right + 5;
        if (tools_ != nullptr) {
            tools_->setVisible(!minimised_);
            tools_->setTopLeftPosition(right + toolsGap_ - tools_->getWidth(), tools_->getHeight() == 21 ? iconTop() : (bar_ - tools_->getHeight()) / 2);
            if (!minimised_ && tools_->getWidth() > 0) right_ = tools_->getX() - 6;
        }
        if (auto* parent = getParentComponent()) parent->repaint();
        if (!minimised_) content_.setBounds(contentArea());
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
        if (e.eventComponent != this || !e.mouseWasClicked() || !titleArea().contains(e.getPosition())) return;
        const bool other = e.mods.isPopupMenu();
        if (playArea().contains(e.getPosition())) {
            if (const auto& act = other ? onStop : onPlay) act();
            return;
        }
        const int part = partUnder(e.getPosition());
        if (part < 0) return;
        const auto& p = parts_[static_cast<size_t>(part)];
        if (other && p.other) p.other();
        else if (!other && p.open) p.open();
    }
    void mouseMove(const juce::MouseEvent& e) override {
        const bool here = e.eventComponent == this;
        heat(here ? partUnder(e.getPosition()) : -1, here && onPlay && playArea().contains(e.getPosition()));
    }
    void mouseExit(const juce::MouseEvent&) override { heat(-1, false); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const float by = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? wheel.deltaX : wheel.deltaY; // com Shift, a roda pode vir de lado
        if (e.y >= bar_ || std::abs(by) <= 0) return;
        const int part = e.eventComponent == this ? partUnder(e.getPosition()) : -1;
        if (part >= 0 && parts_[static_cast<size_t>(part)].wheel) parts_[static_cast<size_t>(part)].wheel(by > 0 ? -1 : 1, e.mods.isCtrlDown());
        else if (e.mods.isShiftDown() && onTitleWheel) onTitleWheel(by > 0 ? -1 : 1);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.eventComponent != this || e.y >= bar_ || e.mods.isPopupMenu() || partUnder(e.getPosition()) >= 0 || (onPlay && playArea().contains(e.getPosition()))) return;
        if (minimised_) setMinimised(false);
        else if (maximise_.isVisible()) setMaximised(!maximised_);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging_) dragger_.dragComponent(this, e, &constrainer_);
    }
    /** Menor tamanho útil (as disposições de janelas respeitam). */
    juce::Point<int> minimum() const { return {constrainer_.getMinimumWidth(), constrainer_.getMinimumHeight()}; }

private:
    juce::Rectangle<int> contentArea() const { return frame_.subtractedFrom(getLocalBounds()).withTop(bar_); }
    static constexpr int kArrow = 14; // o nome acaba tantos pixels antes do fim da parte, que inclui o ▸
    int widthOf(const juce::String& words) const { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(titleFont(), i18n::tr(words))); }
    int leadWidth(size_t part) const { return parts_[part].lead.isEmpty() ? 0 : widthOf(parts_[part].lead); }
    /** O nome de uma parte do título e o ▸ dela. */
    juce::Rectangle<int> partArea(size_t part) const {
        int x = left_ + textFrom_;
        for (size_t i = 0; i < parts_.size(); ++i) {
            x += leadWidth(i);
            const int width = widthOf(parts_[i].text) + kArrow;
            if (i == part) return {x, 0, width, bar_};
            x += width + 5;
        }
        return {};
    }
    /** Os ícones da barra ficam um pixel abaixo do meio, e o texto acompanha. */
    int iconTop() const { return bar_ < 28 ? (bar_ - 21) / 2 : 5; }
    juce::Rectangle<int> playArea() const { return {left_, iconTop(), 21, 21}; }
    /** Escreve na linha do título; o que não cabe antes dos controles da direita perde as letras do meio. */
    void write(juce::Graphics& g, const juce::String& words, int x) const {
        const auto face = titleFont();
        theme::drawWords(g, face, theme::shortened(face, words, static_cast<float>(right_ - x)), static_cast<float>(x), iconTop() + (bar_ > kBar ? 15 : 14));
    }
    void heat(int part, bool play) {
        if (part == hotPart_ && play == hotPlay_) return;
        hotPart_ = part;
        hotPlay_ = play;
        repaint(0, 0, getWidth(), bar_);
    }
    int partUnder(juce::Point<int> p) const {
        if (minimised_ || !titleArea().contains(p)) return -1;
        for (size_t i = 0; i < parts_.size(); ++i)
            if (partArea(i).contains(p)) return static_cast<int>(i);
        return -1;
    }
    juce::Rectangle<int> titleArea() const { return {left_, 0, juce::jmax(0, right_ - left_), bar_}; }
    void focusMoved() {
        if (auto* parent = getParentComponent()) shadeAll(*parent);
        else shade();
    }
    void shade() {
        const bool front = isActive();
        const float alpha = front ? 1.0f : 0.5f;
        if (static_cast<bool>(content_.getProperties().getWithDefault("front", true)) != front) {
            content_.getProperties().set("front", front);
            repaint();
        }
        for (juce::Component* c : {static_cast<juce::Component*>(&options_), static_cast<juce::Component*>(&minimise_),
                                   static_cast<juce::Component*>(&maximise_), static_cast<juce::Component*>(&close_), leftTools_, tools_})
            if (c != nullptr) c->setAlpha(alpha);
        repaint(0, 0, getWidth(), bar_);
    }
    juce::Font titleFont() const { return letter_ > 12 ? theme::titles() : theme::medium(letter_); }
    juce::String title_;
    juce::Component& content_;
    juce::TextButton options_, minimise_, maximise_, close_;
    juce::Component *tools_ = nullptr, *leftTools_ = nullptr;
    std::vector<Part> parts_;
    int openPart_ = -1, hotPart_ = -1;
    juce::Component::SafePointer<juce::Component> home_;
    juce::Rectangle<int> restore_, unfolded_, homeBounds_;
    juce::BorderSize<int> frame_{0, kFrame, kFrame, kFrame};
    int left_ = 10, right_ = 100, foot_ = 0, bar_ = kBar, toolsFrom_ = 26, gap_ = 12, textFrom_ = 24, toolsGap_ = 10, titleAt_ = -1;
    juce::Colour playInk_{0xffff9e40}, halo_{0xffb4ea59};
    bool hotPlay_ = false, wholeHalo_ = false;
    float letter_ = 12.6f;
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
