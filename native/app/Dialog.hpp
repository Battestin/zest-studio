// Janelas de escolha dentro do app (exportar, ferramentas do piano roll, configurações): título, ✕ e grupos
// com a etiqueta no canto. Ficam por cima de tudo; Esc fecha.
#pragma once
#include "Look.hpp"
#include <functional>
#include <memory>

class Dialog : public juce::Component {
public:
    static constexpr int kTitle = 28, kEdge = 7;

    /** `highlight` continua o título em amarelo (o nome do arquivo, do pattern...). */
    Dialog(const juce::String& title, const juce::String& highlight = {}) : title_(title), highlight_(highlight) {
        close_.setButtonText(i18n::tr("Fechar"));
        close_.getProperties().set("icon", "close");
        close_.getProperties().set("flat", true);
        close_.getProperties().set("glow", true);
        close_.getProperties().set("iconsize", 16);
        close_.getProperties().set("tint", static_cast<juce::int64>(0xffff9c35));
        close_.setTooltip(i18n::tr("Fechar (Esc)"));
        close_.setWantsKeyboardFocus(false);
        close_.onClick = [this] { dismiss(); };
        addAndMakeVisible(close_);
        setWantsKeyboardFocus(true);
        constrainer_.setMinimumOnscreenAmounts(kTitle, 60, kTitle, 60);
    }

    /** Um quadro com etiqueta inclinada. Quem usa põe os controles dentro dele. */
    class Group : public juce::Component {
    public:
        static constexpr int kHeader = 20;
        explicit Group(const juce::String& title, bool atRight = false) : title_(title), atRight_(atRight) { setInterceptsMouseClicks(false, true); }
        void paint(juce::Graphics& g) override {
            const auto r = getLocalBounds().toFloat();
            g.setColour(juce::Colour(0xff3c454b));
            g.fillRect(r);
            const float w = juce::GlyphArrangement::getStringWidth(theme::medium(11.2f), i18n::tr(title_)) + 14;
            juce::Path tab;
            if (atRight_) tab.addQuadrilateral(0, 0, r.getRight() - 12, 0, r.getRight() - 22, kHeader, 0, kHeader);
            else tab.addQuadrilateral(0, 0, w + 10, 0, w, kHeader, 0, kHeader);
            g.setColour(juce::Colour(0xff363f45));
            g.fillPath(tab);
            g.setColour(juce::Colour(0xff2c353b));
            g.strokePath(tab, juce::PathStrokeType(1.0f));
            g.drawRect(r, 1.0f);
            g.setColour(theme::text);
            g.setFont(theme::medium(11.2f));
            if (atRight_) theme::drawText(g, i18n::tr(title_), getLocalBounds().withHeight(kHeader).withTrimmedRight(28), juce::Justification::centredRight, true);
            else theme::drawText(g, i18n::tr(title_), 5, 0, getWidth() - 10, kHeader, juce::Justification::centredLeft, true);
        }

    private:
        juce::String title_;
        bool atRight_;
    };
    /** Um texto fixo. */
    struct Text final : juce::Component {
        juce::String text;
        juce::Justification where = juce::Justification::centredLeft;
        float size = 11.2f;
        float alpha = 0.95f;
        juce::Colour ink = theme::text;
        Text(const juce::String& t = {}, juce::Justification j = juce::Justification::centredLeft, float px = 11.2f) : text(t), where(j), size(px) {
            setInterceptsMouseClicks(false, false);
        }
        void setInk(juce::Colour c) {
            if (c == ink) return;
            ink = c;
            repaint();
        }
        void set(const juce::String& t) {
            if (t == text) return;
            text = t;
            repaint();
        }
        void paint(juce::Graphics& g) override {
            g.setColour(ink.withAlpha(isEnabled() ? alpha : 0.35f));
            g.setFont(theme::font(size));
            if (static_cast<float>(getHeight()) < 2 * g.getCurrentFont().getHeight()) theme::fitText(g, i18n::tr(text), getLocalBounds(), where);
            else g.drawFittedText(i18n::tr(text), getLocalBounds(), where, 2, 0.8f);
        }
    };

    void setTitle(const juce::String& title, const juce::String& highlight = {}) {
        title_ = title, highlight_ = highlight;
        repaint();
    }
    /** Escura e com a letra menor, como as janelas pequenas. */
    void setDark() { dark_ = true; }
    void setSmallTitle() { small_ = true; }
    /** Onde o título começa. */
    void setLead(int x) { lead_ = static_cast<float>(x); }
    void dismiss() { if (onDismiss) onDismiss(); }
    std::function<void()> onDismiss;
    juce::Button& closeButton() { return close_; }
    /** A altura que fica no meio da tela quando a janela abre. */
    virtual int centredHeight() const { return getHeight(); }
    /** Só o recheio, para morar dentro de outra janela: sem título, moldura nem ✕. */
    void setBare() {
        bare_ = true;
        close_.setVisible(false);
        setInterceptsMouseClicks(false, true);
        setWantsKeyboardFocus(false);
    }
    /** Quem recebe o teclado quando a janela abre. */
    virtual juce::Component& firstFocus() { return *this; }

    void paint(juce::Graphics& g) override {
        if (bare_) return;
        g.fillAll(juce::Colour(dark_ ? 0xff31373b : 0xff4d565c));
        g.setColour(juce::Colour(dark_ ? 0xff21272b : 0xff343d43));
        g.drawRect(getLocalBounds());
        g.setColour(juce::Colours::white.withAlpha(0.035f));
        g.fillRect(1, 1, getWidth() - 2, 1);
        const auto head = i18n::tr(title_);
        const float end = static_cast<float>(getWidth() - 20), wide = juce::GlyphArrangement::getStringWidth(theme::titles(), head);
        const bool tight = dark_ || small_ || wide > end - lead_ - 6; // o nome não cabe: letra menor
        const auto letter = tight ? theme::medium(11.2f) : theme::titles();
        const float base = tight ? 19 : 20;
        g.setColour(juce::Colour(0xffd3d9dd));
        theme::Lines::start(letter, head, end - lead_).draw(g, lead_, base);
        if (highlight_.isEmpty()) return;
        const float x = lead_ + juce::GlyphArrangement::getStringWidth(letter, head + " ");
        g.setColour(juce::Colour(0xffffcf66));
        theme::Lines::start(letter, highlight_, end - x).draw(g, x, base);
    }
    void resized() override {
        close_.setBounds(getWidth() - 24, 5, 21, 21);
        layout();
    }
    virtual void layout() {}
    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            dismiss();
            return true;
        }
        if (key == juce::KeyPress::returnKey && onEnter) {
            onEnter();
            return true;
        }
        return onOtherKey && onOtherKey(key);
    }
    std::function<void()> onEnter;
    std::function<bool(const juce::KeyPress&)> onOtherKey;
    void mouseDown(const juce::MouseEvent& e) override {
        dragging_ = e.y < kTitle;
        if (dragging_) dragger_.startDraggingComponent(this, e);
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (dragging_) dragger_.dragComponent(this, e, &constrainer_); }

protected:
    juce::String title() const { return i18n::tr(title_); }
    /** Um botão escuro de texto, como os do pé das janelas. */
    static void darken(juce::TextButton& b) {
        b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2e3539));
        b.setWantsKeyboardFocus(false);
    }

private:
    juce::String title_, highlight_;
    juce::TextButton close_;
    juce::ComponentDragger dragger_;
    juce::ComponentBoundsConstrainer constrainer_;
    float lead_ = 6;
    bool dragging_ = false, dark_ = false, small_ = false, bare_ = false;
};

/** Mostra um diálogo por cima do app. Com `blocking`, os cliques fora dele não passam. */
class DialogHost final : public juce::Component {
public:
    DialogHost() {
        setVisible(false);
        setMouseClickGrabsKeyboardFocus(false);
    }
    std::function<void()> onClosed;

    template <typename T>
    T& show(std::unique_ptr<T> dialog, bool blocking = true) {
        close();
        auto& made = *dialog;
        blocking_ = blocking;
        dialog_ = std::move(dialog);
        addAndMakeVisible(*dialog_);
        dialog_->onDismiss = [this] { // depois do clique: o botão ainda está em uso
            const juce::Component::SafePointer<DialogHost> safe(this);
            juce::MessageManager::callAsync([safe, which = dialog_.get()] {
                if (safe != nullptr && safe->dialog_.get() == which) safe->close();
            });
        };
        dialog_->setTopLeftPosition((getWidth() - dialog_->getWidth()) / 2, (getHeight() - dialog_->centredHeight()) / 2);
        setVisible(true);
        toFront(false);
        dialog_->firstFocus().grabKeyboardFocus();
        return made;
    }
    void close() {
        if (dialog_ == nullptr) return;
        dialog_ = nullptr;
        setVisible(false);
        if (onClosed) onClosed();
    }
    Dialog* current() const { return dialog_.get(); }
    bool hitTest(int x, int y) override { return dialog_ != nullptr && (blocking_ || dialog_->getBounds().contains(x, y)); }
    void resized() override {
        if (dialog_ != nullptr) dialog_->setBounds(dialog_->getBounds().constrainedWithin(getLocalBounds()));
    }
    /** Fora de uma janela que segura os cliques, só a barra de espaço (tocar e parar) continua valendo. */
    bool keyPressed(const juce::KeyPress& key) override { return blocking_ && dialog_ != nullptr && key.getKeyCode() != juce::KeyPress::spaceKey; }
    void mouseDown(const juce::MouseEvent&) override { if (dialog_ != nullptr) dialog_->grabKeyboardFocus(); }

private:
    std::unique_ptr<Dialog> dialog_;
    bool blocking_ = true;
};
