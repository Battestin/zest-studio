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
            const float w = juce::GlyphArrangement::getStringWidth(theme::font(12.2f), i18n::tr(title_)) + 14;
            juce::Path tab;
            if (atRight_) tab.addQuadrilateral(0, 0, r.getRight() - 12, 0, r.getRight() - 22, kHeader, 0, kHeader);
            else tab.addQuadrilateral(0, 0, w + 10, 0, w, kHeader, 0, kHeader);
            g.setColour(juce::Colour(0xff363f45));
            g.fillPath(tab);
            g.setColour(juce::Colour(0xff2c353b));
            g.strokePath(tab, juce::PathStrokeType(1.0f));
            g.drawRect(r, 1.0f);
            g.setColour(theme::text);
            g.setFont(theme::font(12.2f));
            if (atRight_) g.drawText(i18n::tr(title_), getLocalBounds().withHeight(kHeader).withTrimmedRight(28), juce::Justification::centredRight, true);
            else g.drawText(i18n::tr(title_), 5, 0, getWidth() - 10, kHeader, juce::Justification::centredLeft, true);
        }

    private:
        juce::String title_;
        bool atRight_;
    };
    /** Um texto fixo. */
    struct Text final : juce::Component {
        juce::String text;
        juce::Justification where = juce::Justification::centredLeft;
        float size = 11;
        float alpha = 0.95f;
        Text(const juce::String& t = {}, juce::Justification j = juce::Justification::centredLeft, float px = 11) : text(t), where(j), size(px) {
            setInterceptsMouseClicks(false, false);
        }
        void set(const juce::String& t) {
            if (t == text) return;
            text = t;
            repaint();
        }
        void paint(juce::Graphics& g) override {
            g.setColour(theme::text.withAlpha(isEnabled() ? alpha : 0.35f));
            g.setFont(theme::font(size));
            g.drawFittedText(i18n::tr(text), getLocalBounds(), where, 2, 0.8f);
        }
    };

    void setTitle(const juce::String& title, const juce::String& highlight = {}) {
        title_ = title, highlight_ = highlight;
        repaint();
    }
    void dismiss() { if (onDismiss) onDismiss(); }
    std::function<void()> onDismiss;
    juce::Button& closeButton() { return close_; }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff4d565c));
        g.setColour(juce::Colour(0xff2c353b));
        g.drawRect(getLocalBounds());
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.fillRect(1, 1, getWidth() - 2, 1);
        const auto big = theme::font(13.2f);
        g.setFont(big);
        g.setColour(theme::text);
        const auto head = i18n::tr(title_);
        g.drawText(head, 6, 2, getWidth() - 40, kTitle - 2, juce::Justification::centredLeft, true);
        if (highlight_.isEmpty()) return;
        const int x = 6 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(big, head + " "));
        g.setColour(juce::Colour(0xffffcf66));
        g.drawText(highlight_, x, 2, getWidth() - x - 30, kTitle - 2, juce::Justification::centredLeft, true);
    }
    void resized() override {
        close_.setBounds(getWidth() - 25, 5, 20, 20);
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
    bool dragging_ = false;
};

/** Mostra um diálogo por cima do app. Com `blocking`, os cliques fora dele não passam. */
class DialogHost final : public juce::Component {
public:
    DialogHost() { setVisible(false); }
    std::function<void()> onClosed;

    template <typename T>
    T& show(std::unique_ptr<T> dialog, bool blocking = true) {
        close();
        auto& made = *dialog;
        blocking_ = blocking;
        dialog_ = std::move(dialog);
        addAndMakeVisible(*dialog_);
        dialog_->onDismiss = [this] { // depois do clique: o botão ainda está em uso
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<DialogHost>(this), which = dialog_.get()] {
                if (safe != nullptr && safe->dialog_.get() == which) safe->close();
            });
        };
        dialog_->setCentrePosition(getWidth() / 2, getHeight() / 2);
        setVisible(true);
        toFront(false);
        dialog_->grabKeyboardFocus();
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

private:
    std::unique_ptr<Dialog> dialog_;
    bool blocking_ = true;
};
