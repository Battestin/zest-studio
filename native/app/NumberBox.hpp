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
    juce::String getTooltip() override {
        getProperties().set("menu", onMenu != nullptr); // o painel de dicas desenha o mouse
        return hint ? hint() : juce::SettableTooltipClient::getTooltip();
    }

    /** Só no estilo vermelho: letra menor e o lado direito redondo. */
    void setRounded(bool rounded) { rounded_ = rounded; }
    /** Só no estilo vermelho: mais apagado e com o número menor. */
    void setPale() { pale_ = true; }

    /** Só no estilo claro: as setinhas em linhas finas. */
    void setThin() { thin_ = true; }

    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        const float dim = isEnabled() && !faded_ ? 1.0f : 0.4f;
        if (style_ == Style::Light || style_ == Style::Red) {
            paintCard(g, r);
            return;
        }
        if (style_ == Style::Small) {
            paintSmall(g, r);
            return;
        }
        paintBig(g, r, dim);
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
        if (!e.mods.isPopupMenu()) typeIn();
    }
    /** Abre a caixa para digitar o número. */
    void typeIn() {
        if (editor_ != nullptr) return;
        if (onOpen) {
            onOpen();
            return;
        }
        editor_ = std::make_unique<juce::TextEditor>();
        editor_->setFont(theme::font(11.2f));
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
    /** As duas setinhas da direita: › e ‹, ou, com o mouse em cima, uma para cima e outra para baixo. */
    void paintArrows(juce::Graphics& g, juce::Rectangle<float> r, float apart, float reach, float dim) const {
        g.setColour(juce::Colour(hot_ ? 0xff131c21 : 0xff333c41).withMultipliedAlpha(dim));
        for (const float side : {-1.0f, 1.0f}) {
            juce::Path p;
            if (hot_) {
                const juce::Point<float> tip(r.getRight() - 5.5f, r.getCentreY() + side * reach);
                p.startNewSubPath(tip.x - 2.2f, tip.y - side * 2.2f);
                p.lineTo(tip);
                p.lineTo(tip.x + 2.2f, tip.y - side * 2.2f);
            } else {
                const juce::Point<float> tip(r.getRight() - 5.5f - side * 1.45f, r.getCentreY() + side * apart);
                p.startNewSubPath(tip.x + side * 1.75f, tip.y - 2.5f);
                p.lineTo(tip);
                p.lineTo(tip.x + side * 1.75f, tip.y + 2.5f);
            }
            g.strokePath(p, juce::PathStrokeType(1.3f));
        }
    }
    /** Do rack: a luz vem do meio da esquerda e cai mais depressa para cima e para baixo. */
    void paintBig(juce::Graphics& g, juce::Rectangle<float> r, float dim) const {
        const auto grey = [&](int tone) { return juce::Colour(static_cast<juce::uint8>(tone), static_cast<juce::uint8>(tone + 9), static_cast<juce::uint8>(tone + 14)).withMultipliedAlpha(dim); };
        const int bright = held_ ? 0x34 : 0x5d;
        juce::ColourGradient light(grey(bright), 0, 0, grey(bright - 20), 20, 0, true);
        g.setFillType(juce::FillType(light).transformed(juce::AffineTransform::scale(2.5f, 1).translated(r.getX() + 1, r.getCentreY())));
        g.fillRoundedRectangle(r.reduced(0.5f), 4);
        juce::ColourGradient edge(grey(0x3b), 0, r.getY(), grey(0x3b), 0, r.getBottom(), false);
        edge.addColour(0.35, grey(0x34));
        edge.addColour(0.65, grey(0x34));
        if (tint_.isTransparent()) g.setGradientFill(edge);
        else g.setColour(tint_.withMultipliedAlpha(dim));
        g.drawRoundedRectangle(r.reduced(0.5f), 4, 1);
        g.setColour(juce::Colour(hot_ ? 0xffd9dfe1 : 0xffcdd3d5).withMultipliedAlpha(dim));
        const auto text = label ? label(value_) : juce::String(value_);
        const int middle = juce::roundToInt(r.getCentreY());
        if (text == "---") {
            for (const float part : {23.0f, 19.0f, 15.0f}) g.fillRect(r.getRight() - part, static_cast<float>(middle), 3.0f, 1.0f);
        } else {
            theme::drawWords(g, theme::thin(16.8f).withHorizontalScale(0.98f), text, r.getRight() - 9.9f, middle + 6, juce::Justification::right);
        }
        paintArrows(g, r, 3.5f, 8.5f, dim);
    }
    /** Da barra de título, clara à esquerda. Com o mouse em cima ela acende, o contorno some no meio dos lados e as
        setinhas passam a apontar para cima e para baixo. */
    void paintSmall(juce::Graphics& g, juce::Rectangle<float> r) const {
        g.setGradientFill({juce::Colour(held_ ? 0xff343d42 : hot_ ? 0xff5a6368 : 0xff50595e), r.getX() + 4, r.getCentreY(),
                           juce::Colour(held_ ? 0xff2b3338 : hot_ ? 0xff465055 : 0xff434c51), r.getRight(), r.getCentreY() + 4, true});
        g.fillRoundedRectangle(r.reduced(0.5f), 4);
        const juce::Colour edge(0xff2a3338);
        const auto outline = [&](juce::Point<float> from, juce::Point<float> to, float solid, float gone) {
            juce::ColourGradient shade(edge, from, edge, to, false);
            shade.addColour(solid, edge);
            shade.addColour(gone, edge.withAlpha(hot_ ? 0.0f : 1.0f));
            shade.addColour(1 - gone, edge.withAlpha(hot_ ? 0.0f : 1.0f));
            shade.addColour(1 - solid, edge);
            g.setGradientFill(shade);
            g.drawRoundedRectangle(r.reduced(0.5f), 4, 1);
        };
        const auto whole = getLocalBounds(), middle = whole.reduced(0, 4);
        {
            juce::Graphics::ScopedSaveState state(g);
            g.excludeClipRegion(middle);
            outline(r.getTopLeft(), r.getTopRight(), 0.11f, 0.32f);
        }
        {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(middle);
            outline(r.getTopLeft(), r.getBottomLeft(), 0.13f, 0.43f);
        }
        const auto text = label ? label(value_) : juce::String(value_);
        if (text == "---") {
            g.setColour(juce::Colour(0xff70797e));
            for (const float part : {19.0f, 16.0f, 13.0f}) g.fillRect(r.getRight() - part, std::floor(r.getCentreY()), 2.0f, 1.0f);
        } else {
            g.setColour(juce::Colour(hot_ ? 0xffd3dce1 : 0xffaab4ba));
            theme::drawWords(g, theme::thin(15.4f), text, r.getRight() - 11, juce::roundToInt(r.getCentreY() + 4.5f), juce::Justification::right);
        }
        paintArrows(g, r, 3, 8, 1);
    }
    /** Um cartão colorido com o número grande. */
    void paintCard(juce::Graphics& g, juce::Rectangle<float> r) const {
        const bool red = style_ == Style::Red;
        const auto text = label ? label(value_) : juce::String(value_);
        if (!red) r = r.reduced(0, 0.6f);
        const float corner = rounded_ ? r.getHeight() * 0.42f : red ? 3.5f : 5.0f;
        if (pale_) drawFace(g, r, corner, held_, false, juce::Colour(0xff5b252c), juce::Colour(0xff854e55), juce::Colour(0xff723d45));
        else if (red) drawRed(g, r, corner, held_, rounded_);
        else drawFace(g, r, corner, held_, rounded_, juce::Colour(0xff74828a), juce::Colour(0xffc6d5dc), juce::Colour(0xffafbfc7));
        g.setColour(red ? juce::Colour(hot_ ? 0xfffff0cc : pale_ ? 0xffecdcb2 : 0xffe2cda6) : juce::Colour(text == "---" ? 0xff6b7980 : 0xff1c272c));
        const float x = r.getRight() - (rounded_ ? 9.0f : red ? 6.5f : 5.6f), y = r.getCentreY();
        if (text == "---") {
            for (const float part : {0.0f, 3.0f, 6.0f}) g.fillRect(std::floor(r.getRight()) - 19 + part, std::floor(y), 2.0f, 1.0f);
        } else {
            g.setFont(!red ? theme::thin(18.2f, theme::Ink::Dark).withHorizontalScale(1.03f) : rounded_ ? theme::thin(16.8f).withHorizontalScale(1.03f) : pale_ ? theme::thin(18.2f).withHorizontalScale(1.0f) : theme::thin(22.4f).withHorizontalScale(1.11f));
            theme::drawText(g, text, r.withTrimmedRight(rounded_ ? 13.0f : pale_ ? 10.0f : red ? 11.5f : thin_ ? 13.0f : 10.0f).withTrimmedLeft(1).withTrimmedBottom(red ? 0 : 2), juce::Justification::centredRight, false);
        }
        if (red) {
            drawRedArrows(g, {x, y});
            return;
        }
        juce::Path p;
        if (thin_) {
            for (const float way : {-1.0f, 1.0f}) {
                p.startNewSubPath(x - 2 - way * -1.8f, y + way * 6.4f);
                p.lineTo(x - 2 + way * -1.8f, y + way * 3.6f);
                p.lineTo(x - 2 - way * -1.8f, y + way * 0.8f);
            }
            g.setColour(juce::Colour(hot_ ? 0xff74828a : 0xffa0adb4));
            g.strokePath(p, juce::PathStrokeType(0.9f));
            return;
        }
        g.setColour(juce::Colour(0xff8c9aa1));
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
    bool hot_ = false, dragged_ = false, held_ = false, faded_ = false, rounded_ = false, pale_ = false, thin_ = false;
    juce::Colour tint_;
    std::unique_ptr<juce::TextEditor> editor_;
};
