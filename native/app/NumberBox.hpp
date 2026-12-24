// Caixa com um número que se muda arrastando para cima e para baixo, com a roda ou com duplo clique
// (digitando): o canal do mixer de cada linha do rack, o tamanho do pattern, as opções de cada janela.
#pragma once
#include "Look.hpp"
#include <functional>

class NumberBox final : public juce::Component, public juce::SettableTooltipClient {
public:
    /** Cinza do rack, pequeno das barras, claro ou vermelho das janelas dos canais. */
    enum class Style { Big, Small, Light, Red };
    explicit NumberBox(Style style = Style::Big) : style_(style) { setWantsKeyboardFocus(false); }

    std::function<juce::String(int)> label;  // como o número aparece
    std::function<void()> onStart;           // antes de mudar
    std::function<void(int)> onChange;
    std::function<void()> onMenu;            // botão direito
    std::function<void()> onOpen;            // duplo clique, no lugar de digitar
    std::function<juce::String()> hint;      // o que o painel de dicas mostra

    void setRange(int low, int high, int step = 1) {
        low_ = low;
        high_ = high;
        step_ = step;
    }
    void set(int value) {
        if (value == value_) return;
        value_ = value;
        repaint();
    }
    /** Apagada: mostra o valor, mas ele não faz diferença agora. */
    void setFaded(bool faded) {
        if (faded == faded_) return;
        faded_ = faded;
        repaint();
    }
    /** Cor da borda; transparente é a padrão. */
    void setTint(juce::Colour tint) {
        if (tint == tint_) return;
        tint_ = tint;
        repaint();
    }
    int value() const { return value_; }
    /** Muda como se a pessoa tivesse mexido. */
    void change(int value) {
        value = juce::jlimit(low_, high_, value);
        if (value == value_) return;
        if (onStart) onStart();
        apply(value);
    }
    juce::String getTooltip() override { return hint ? hint() : juce::SettableTooltipClient::getTooltip(); }

    /** Só no estilo vermelho: letra menor e o lado direito redondo. */
    void setRounded(bool rounded) { rounded_ = rounded; }

    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        const bool big = style_ == Style::Big;
        const float dim = isEnabled() && !faded_ ? 1.0f : 0.4f;
        if (style_ == Style::Light || style_ == Style::Red) {
            paintCard(g, r);
            return;
        }
        if (big) {
            fill(g, r, held_ ? juce::Colour(0xff30383d) : juce::Colour(0xff5a6368).withMultipliedAlpha(dim), held_ ? juce::Colour(0xff30383d) : juce::Colour(0xff515a5f).withMultipliedAlpha(dim));
            g.setColour((tint_.isTransparent() ? juce::Colour(0xff333c41) : tint_).withMultipliedAlpha(dim));
        } else { // na barra de título: mais escura
            fill(g, r, juce::Colour(held_ ? 0xff30383d : 0xff4b545a), juce::Colour(held_ ? 0xff30383d : 0xff444d52));
            g.setColour(juce::Colour(0xff2a3338));
        }
        g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
        const bool quiet = value_ == low_ && !hot_; // no mais baixo ("---", automático), quase some
        g.setColour(juce::Colour(0xffd3dce1).withAlpha((quiet && !big ? 0.42f : big && !hot_ ? 0.78f : 1.0f) * dim));
        g.setFont(big ? theme::narrow(16.5f).withHorizontalScale(0.95f) : theme::font(11));
        const auto text = label ? label(value_) : juce::String(value_);
        g.drawText(text, getLocalBounds().withTrimmedRight(big ? 11 : 13).withTrimmedLeft(3), juce::Justification::centredRight, false);
        const float x = r.getRight() - 7;
        g.setColour(juce::Colour(0xff343d42).withAlpha(dim));
        for (const float side : {-1.0f, 1.0f}) { // › em cima e ‹ embaixo
            juce::Path p;
            const float y = r.getCentreY() + side * 3.6f;
            p.startNewSubPath(x + side * 1.3f, y - 2.4f);
            p.lineTo(x - side * 1.3f, y);
            p.lineTo(x + side * 1.3f, y + 2.4f);
            g.strokePath(p, juce::PathStrokeType(1.3f));
        }
    }
    void mouseEnter(const juce::MouseEvent&) override { hover(true); }
    void mouseExit(const juce::MouseEvent&) override { hover(false); }
    void mouseDown(const juce::MouseEvent& e) override {
        dragged_ = false;
        if (e.mods.isPopupMenu()) {
            if (onMenu) onMenu();
            return;
        }
        from_ = value_;
        held_ = true;
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        held_ = false;
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        const int wanted = juce::jlimit(low_, high_, from_ - e.getDistanceFromDragStartY() / 5 * step_);
        if (wanted == value_) return;
        if (!dragged_ && onStart) onStart(); // o arraste inteiro é um passo só do desfazer
        dragged_ = true;
        apply(wanted);
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        if (std::abs(wheel.deltaY) > 0) change(value_ + (wheel.deltaY > 0 ? step_ : -step_));
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu() || editor_ != nullptr) return;
        if (onOpen) {
            onOpen();
            return;
        }
        editor_ = std::make_unique<juce::TextEditor>();
        editor_->setFont(theme::font(11));
        editor_->setInputRestrictions(6, "-0123456789");
        editor_->setText(juce::String(value_), false);
        editor_->setJustification(juce::Justification::centred);
        editor_->onReturnKey = [this] { typed(true); };
        editor_->onEscapeKey = [this] { typed(false); };
        editor_->onFocusLost = [this] { typed(true); };
        addAndMakeVisible(*editor_);
        editor_->setBounds(getLocalBounds());
        editor_->grabKeyboardFocus();
        editor_->selectAll();
    }

    /** O cartão vermelho com letra creme, também usado pelas caixas de tempo. */
    static void drawRed(juce::Graphics& g, juce::Rectangle<float> r, float corner, bool held, bool leftFlat = false) {
        drawFace(g, r, corner, held, leftFlat, juce::Colour(0xff671d25), juce::Colour(0xff8d434b), juce::Colour(0xff7e353d));
    }
    /** As setinhas › ‹ da direita do cartão vermelho. */
    static void drawRedArrows(juce::Graphics& g, juce::Point<float> c) {
        g.setColour(juce::Colour(0xff5b1a21));
        for (const float side : {-1.0f, 1.0f}) {
            juce::Path p;
            p.startNewSubPath(c.x + side * 1.2f, c.y + side * 3.8f - 2.2f);
            p.lineTo(c.x - side * 1.2f, c.y + side * 3.8f);
            p.lineTo(c.x + side * 1.2f, c.y + side * 3.8f + 2.2f);
            g.strokePath(p, juce::PathStrokeType(1.2f));
        }
    }

private:
    static void drawFace(juce::Graphics& g, juce::Rectangle<float> r, float corner, bool held, bool leftFlat, juce::Colour edge, juce::Colour light, juce::Colour dark) {
        const auto shape = [&](juce::Rectangle<float> area, float radius) {
            juce::Path p;
            p.addRoundedRectangle(area.getX(), area.getY(), area.getWidth(), area.getHeight(), radius, radius, !leftFlat, true, !leftFlat, true);
            return p;
        };
        g.setColour(edge);
        g.fillPath(shape(r, corner));
        const auto in = r.reduced(1);
        juce::ColourGradient shade(light, in.getX() + in.getWidth() * 0.3f, in.getCentreY(), dark, in.getRight() + 4, in.getBottom() + 4, true);
        if (held) shade.multiplyOpacity(0.8f);
        g.setGradientFill(shade);
        g.fillPath(shape(in, corner - 1));
    }
    /** Mais clara no meio do que em cima e embaixo. */
    static void fill(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour middle, juce::Colour edge) {
        juce::ColourGradient shade(edge, 0, r.getY(), edge, 0, r.getBottom(), false);
        shade.addColour(0.5, middle);
        g.setGradientFill(shade);
        g.fillRoundedRectangle(r.reduced(0.5f), 4.0f);
    }
    /** Um cartão colorido com o número grande. */
    void paintCard(juce::Graphics& g, juce::Rectangle<float> r) const {
        const bool red = style_ == Style::Red;
        const auto text = label ? label(value_) : juce::String(value_);
        if (!red) r = r.reduced(0, 0.6f);
        const float corner = rounded_ ? r.getHeight() * 0.42f : red ? 3.5f : 5.0f;
        if (red) drawRed(g, r, corner, held_, rounded_);
        else drawFace(g, r, corner, held_, rounded_, juce::Colour(0xff74828a), juce::Colour(0xffc6d5dc), juce::Colour(0xffafbfc7));
        g.setColour(red ? juce::Colour(hot_ ? 0xffffe2bf : 0xfff0cfa6) : juce::Colour(text == "---" ? 0xff6b7980 : 0xff1c272c));
        const float x = r.getRight() - (rounded_ ? 9.0f : red ? 6.5f : 5.6f), y = r.getCentreY();
        if (text == "---") {
            for (const float part : {0.0f, 3.0f, 6.0f}) g.fillRect(std::floor(r.getRight()) - 19 + part, std::floor(y), 2.0f, 1.0f);
        } else {
            g.setFont(red ? theme::narrow(rounded_ ? 16.4f : 22.0f) : theme::thin(18.6f));
            g.drawText(text, r.withTrimmedRight(rounded_ ? 13.0f : red ? 11.5f : 10.0f).withTrimmedLeft(1).withTrimmedBottom(red ? 0 : 2), juce::Justification::centredRight, false);
        }
        if (red) {
            drawRedArrows(g, {x, y});
            return;
        }
        g.setColour(juce::Colour(0xff8c9aa1));
        juce::Path p;
        p.addTriangle(x - 3, y - 2, x + 3, y - 2, x, y - 5.4f);
        p.addTriangle(x - 3, y + 2, x + 3, y + 2, x, y + 5.4f);
        g.fillPath(p);
    }
    void hover(bool on) {
        hot_ = on;
        repaint();
    }
    void apply(int value) {
        value_ = value;
        repaint();
        if (onChange) onChange(value);
    }
    void typed(bool accept) {
        if (editor_ == nullptr) return;
        const auto text = editor_->getText();
        editor_->onFocusLost = nullptr;
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<NumberBox>(this)] { if (safe != nullptr) safe->editor_.reset(); });
        editor_->setVisible(false);
        if (accept && text.isNotEmpty()) change(text.getIntValue());
    }
    Style style_;
    int value_ = 0, low_ = 0, high_ = 100, step_ = 1, from_ = 0;
    bool hot_ = false, dragged_ = false, held_ = false, faded_ = false, rounded_ = false;
    juce::Colour tint_;
    std::unique_ptr<juce::TextEditor> editor_;
};
