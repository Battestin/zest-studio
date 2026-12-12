// Janela interna: arraste pela barra, redimensione pelo canto, ✕ fecha, clique traz para frente.
#pragma once
#include "Theme.hpp"
#include "I18n.hpp"

class FloatingPanel final : public juce::Component {
public:
    FloatingPanel(const juce::String& title, juce::Component& content, int minWidth, int minHeight)
        : title_(title), content_(content) {
        constrainer_.setMinimumSize(minWidth, minHeight);
        constrainer_.setMinimumOnscreenAmounts(kBar, 80, kBar, 80);
        close_.setButtonText(i18n::tr(theme::utf8("✕")));
        close_.getProperties().set("icon", "close");
        close_.getProperties().set("flat", true);
        maximise_.getProperties().set("icon", "maximise");
        maximise_.getProperties().set("flat", true);
        close_.setWantsKeyboardFocus(false);
        close_.onClick = [this] { setVisible(false); };
        maximise_.setButtonText(i18n::tr(theme::utf8("▢")));
        maximise_.setWantsKeyboardFocus(false);
        maximise_.setTooltip(i18n::tr("Maximizar (ou duplo clique na barra)"));
        maximise_.onClick = [this] { setMaximised(!maximised_); };
        close_.setTooltip(i18n::tr("Fechar (Esc)"));
        addAndMakeVisible(content_);
        addAndMakeVisible(maximise_);
        addAndMakeVisible(close_);
        addAndMakeVisible(corner_);
        setBroughtToFrontOnMouseClick(true);
    }
    void setTitle(const juce::String& title) {
        if (title == title_) return;
        title_ = title;
        repaint(0, 0, getWidth(), kBar);
    }
    /** Como nas teclas F: abre ou traz para frente; se já está na frente, fecha. */
    void toggle() {
        auto* parent = getParentComponent();
        const bool onTop = parent != nullptr && parent->getChildComponent(parent->getNumChildComponents() - 1) == this;
        if (isVisible() && onTop) setVisible(false);
        else open();
    }
    void open() {
        setVisible(true);
        toFront(false);
        content_.grabKeyboardFocus();
    }

    /** Controles do conteúdo que ficam na barra, ao lado dos botões da janela. */
    void setTools(juce::Component& tools) {
        tools_ = &tools;
        addAndMakeVisible(tools);
        resized();
    }

    bool isMaximised() const { return maximised_; }
    juce::Button& maximiseButton() { return maximise_; }
    /** Ocupa toda a área de trabalho; de novo, volta para onde estava. */
    void setMaximised(bool maximised) {
        if (maximised == maximised_ || getParentComponent() == nullptr) return;
        maximised_ = maximised;
        corner_.setVisible(!maximised);
        if (maximised) {
            restore_ = getBounds();
            toFront(false);
            parentSizeChanged();
        } else {
            setBounds(restore_);
        }
    }
    void parentSizeChanged() override {
        if (maximised_ && getParentComponent() != nullptr) setBounds(getParentComponent()->getLocalBounds());
    }

    /** A janela da frente é a última visível na área de trabalho. */
    bool isActive() const {
        const auto* parent = getParentComponent();
        if (parent == nullptr) return true;
        for (int i = parent->getNumChildComponents() - 1; i >= 0; --i)
            if (parent->getChildComponent(i)->isVisible()) return parent->getChildComponent(i) == this;
        return false;
    }
    void broughtToFront() override { repaintAll(); }
    void visibilityChanged() override { repaintAll(); }
    void moved() override { repaintAll(); } // a sombra é desenhada pela área de trabalho

    void paint(juce::Graphics& g) override {
        juce::Path shape = outline(getLocalBounds().toFloat());
        g.setColour(theme::panel);
        g.fillPath(shape);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(shape);
        g.setColour(theme::panel2);
        g.fillRect(0, 0, getWidth(), kBar);
        if (isActive()) {
            g.setColour(theme::accent);
            g.fillRect(0, 0, getWidth(), 2);
        }
        g.setColour(theme::text);
        g.setFont(theme::font(12, true));
        g.drawText(i18n::tr(title_), 10, 0, getWidth() - 74 - (tools_ != nullptr ? tools_->getWidth() + 10 : 0), kBar, juce::Justification::centredLeft);
    }
    void paintOverChildren(juce::Graphics& g) override {
        g.setColour(theme::line);
        g.strokePath(outline(getLocalBounds().toFloat().reduced(0.5f)), juce::PathStrokeType(1.0f));
    }
    void resized() override {
        close_.setBounds(getWidth() - 29, 4, 24, 21);
        maximise_.setBounds(getWidth() - 56, 4, 24, 21);
        if (tools_ != nullptr) tools_->setTopLeftPosition(getWidth() - 66 - tools_->getWidth(), 4);
        repaintAll();
        content_.setBounds(getLocalBounds().withTrimmedTop(kBar).reduced(1));
        corner_.setBounds(getWidth() - 16, getHeight() - 16, 16, 16);
        corner_.toFront(false);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        dragging_ = e.y < kBar && !maximised_;
        if (dragging_) dragger_.startDraggingComponent(this, e);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        // o ouvinte da janela principal também vê cliques dos filhos
        if (e.eventComponent == this && e.y < kBar) setMaximised(!maximised_);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging_) dragger_.dragComponent(this, e, &constrainer_);
    }

private:
    static constexpr int kBar = 28;
    static juce::Path outline(juce::Rectangle<float> r) {
        juce::Path p;
        p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 7.0f, 7.0f, true, true, false, false);
        return p;
    }
    void repaintAll() {
        if (auto* parent = getParentComponent()) parent->repaint();
    }
    juce::String title_;
    juce::Component& content_;
    juce::TextButton maximise_, close_;
    juce::Component* tools_ = nullptr;
    juce::Rectangle<int> restore_;
    bool maximised_ = false;
    juce::ComponentBoundsConstrainer constrainer_;
    juce::ResizableCornerComponent corner_{this, &constrainer_};
    juce::ComponentDragger dragger_;
    bool dragging_ = false;
};
