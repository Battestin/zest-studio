// O visual do app, igual ao do css/style.css da versão web.
//
// Alguns controles pedem uma aparência própria por uma propriedade do componente:
//   "icon"  = nome do desenho no lugar do texto ("play", "stop", "close"...)
//   "led"   = botão redondo que acende
//   "flat"  = botão sem fundo
//   "plain" = lista sem a setinha
#pragma once
#include "Theme.hpp"
#include "I18n.hpp"

namespace theme {

/** Desenha um ícone dentro de `area`. Feito com linhas para não depender das fontes do sistema. */
inline void drawIcon(juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, juce::Colour colour) {
    const float s = juce::jmin(area.getWidth(), area.getHeight(), 13.0f);
    const auto r = area.withSizeKeepingCentre(s, s);
    const float x = r.getX(), y = r.getY();
    juce::Path p;
    g.setColour(colour);
    auto stroke = [&](float width = 1.4f) {
        g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    if (name == "play") {
        p.addTriangle(x + s * 0.18f, y + s * 0.08f, x + s * 0.18f, y + s * 0.92f, x + s * 0.92f, y + s * 0.5f);
        g.fillPath(p);
    } else if (name == "pause") {
        g.fillRect(x + s * 0.18f, y + s * 0.1f, s * 0.22f, s * 0.8f);
        g.fillRect(x + s * 0.6f, y + s * 0.1f, s * 0.22f, s * 0.8f);
    } else if (name == "stop") {
        g.fillRect(r.reduced(s * 0.12f));
    } else if (name == "record") {
        g.fillEllipse(r.reduced(s * 0.1f));
    } else if (name == "metronome") { // relógio
        p.addEllipse(x + s * 0.1f, y + s * 0.18f, s * 0.8f, s * 0.8f);
        p.startNewSubPath(x + s * 0.5f, y + s * 0.58f);
        p.lineTo(x + s * 0.5f, y + s * 0.34f);
        p.startNewSubPath(x + s * 0.36f, y);
        p.lineTo(x + s * 0.64f, y);
        stroke(1.2f);
    } else if (name == "keyboard") {
        p.addRoundedRectangle(x - 1, y + s * 0.2f, s + 2, s * 0.62f, 1.5f);
        stroke(1.1f);
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < 4; ++i) g.fillRect(x + 1 + static_cast<float>(i) * s * 0.24f, y + s * (0.34f + 0.15f * static_cast<float>(row)), 1.6f, 1.6f);
        g.fillRect(x + s * 0.25f, y + s * 0.66f, s * 0.5f, 1.4f);
    } else if (name == "undo" || name == "redo") {
        p.startNewSubPath(x + s * 0.12f, y + s * 0.5f);
        p.cubicTo(x + s * 0.3f, y + s * 0.15f, x + s * 0.8f, y + s * 0.2f, x + s * 0.86f, y + s * 0.75f);
        p.startNewSubPath(x + s * 0.1f, y + s * 0.18f);
        p.lineTo(x + s * 0.12f, y + s * 0.52f);
        p.lineTo(x + s * 0.46f, y + s * 0.52f);
        if (name == "redo") p.applyTransform(juce::AffineTransform::scale(-1, 1, r.getCentreX(), r.getCentreY()));
        stroke();
    } else if (name == "save") {
        p.addRoundedRectangle(x, y, s, s, 2.0f);
        p.addRectangle(x + s * 0.28f, y, s * 0.44f, s * 0.32f);
        p.addRectangle(x + s * 0.2f, y + s * 0.55f, s * 0.6f, s * 0.45f);
        stroke(1.1f);
    } else if (name == "maximise") {
        p.addRectangle(r.reduced(s * 0.18f));
        stroke(1.1f);
    } else if (name == "close") {
        const auto c = r.reduced(s * 0.2f);
        p.startNewSubPath(c.getTopLeft());
        p.lineTo(c.getBottomRight());
        p.startNewSubPath(c.getTopRight());
        p.lineTo(c.getBottomLeft());
        stroke(1.2f);
    } else if (name == "up" || name == "down") {
        p.addTriangle(x + s * 0.2f, y + s * 0.7f, x + s * 0.8f, y + s * 0.7f, x + s * 0.5f, y + s * 0.25f);
        if (name == "down") p.applyTransform(juce::AffineTransform::verticalFlip(r.getCentreY() * 2));
        g.fillPath(p);
    } else if (name == "draw") { // lápis
        p.startNewSubPath(x + s * 0.08f, y + s * 0.92f);
        p.lineTo(x + s * 0.18f, y + s * 0.64f);
        p.lineTo(x + s * 0.72f, y + s * 0.1f);
        p.lineTo(x + s * 0.9f, y + s * 0.28f);
        p.lineTo(x + s * 0.36f, y + s * 0.82f);
        p.closeSubPath();
        stroke(1.2f);
    } else if (name == "paint") { // pincel
        p.startNewSubPath(x + s * 0.95f, y + s * 0.05f);
        p.lineTo(x + s * 0.45f, y + s * 0.55f);
        stroke(2.0f);
        g.fillEllipse(x + s * 0.05f, y + s * 0.55f, s * 0.45f, s * 0.4f);
    } else if (name == "erase") { // borracha
        p.addRoundedRectangle(x + s * 0.12f, y + s * 0.32f, s * 0.76f, s * 0.38f, 1.5f);
        p.startNewSubPath(x + s * 0.45f, y + s * 0.32f);
        p.lineTo(x + s * 0.45f, y + s * 0.7f);
        p.applyTransform(juce::AffineTransform::rotation(-0.6f, r.getCentreX(), r.getCentreY()));
        stroke(1.2f);
    } else if (name == "mute") { // alto-falante riscado
        p.addRectangle(x, y + s * 0.35f, s * 0.22f, s * 0.3f);
        p.addTriangle(x + s * 0.1f, y + s * 0.5f, x + s * 0.5f, y + s * 0.12f, x + s * 0.5f, y + s * 0.88f);
        g.fillPath(p);
        p.clear();
        p.startNewSubPath(x + s * 0.64f, y + s * 0.32f);
        p.lineTo(x + s, y + s * 0.68f);
        p.startNewSubPath(x + s, y + s * 0.32f);
        p.lineTo(x + s * 0.64f, y + s * 0.68f);
        stroke(1.3f);
    } else if (name == "slice") { // tesoura
        p.addEllipse(x, y + s * 0.62f, s * 0.3f, s * 0.3f);
        p.addEllipse(x + s * 0.7f, y + s * 0.62f, s * 0.3f, s * 0.3f);
        p.startNewSubPath(x + s * 0.26f, y + s * 0.66f);
        p.lineTo(x + s * 0.8f, y + s * 0.06f);
        p.startNewSubPath(x + s * 0.74f, y + s * 0.66f);
        p.lineTo(x + s * 0.2f, y + s * 0.06f);
        stroke(1.2f);
    } else if (name == "select") { // retângulo tracejado
        juce::Path box;
        box.addRectangle(x, y + s * 0.18f, s, s * 0.64f);
        const float dashes[] = {2.5f, 1.8f};
        juce::PathStrokeType(1.2f).createDashedStroke(p, box, dashes, 2);
        g.fillPath(p);
    } else if (name == "note") { // ♪
        g.fillEllipse(x + s * 0.14f, y + s * 0.66f, s * 0.38f, s * 0.28f);
        p.startNewSubPath(x + s * 0.5f, y + s * 0.8f);
        p.lineTo(x + s * 0.5f, y + s * 0.08f);
        p.quadraticTo(x + s * 0.86f, y + s * 0.24f, x + s * 0.78f, y + s * 0.5f);
        stroke(1.2f);
    }
}

/** Bolinha verde que brilha quando ligada. */
inline void drawLed(juce::Graphics& g, juce::Point<float> centre, bool on) {
    const auto r = juce::Rectangle<float>(11, 11).withCentre(centre);
    if (on) {
        g.setGradientFill({green.withAlpha(0.55f), centre.x, centre.y, green.withAlpha(0.0f), centre.x + 10, centre.y, true});
        g.fillEllipse(r.expanded(5));
    }
    g.setColour(on ? green : juce::Colour(0xff22272b));
    g.fillEllipse(r);
    g.setColour(line);
    g.drawEllipse(r, 1.0f);
}

/** O fundo de um botão ou campo: cantos de 4px e borda escura. */
inline void drawBox(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, float radius = 5.0f) {
    // luz vinda de cima: o controle parece levantado, sem pesar na tela
    g.setGradientFill({fill.brighter(0.09f), 0, r.getY(), fill.darker(0.08f), 0, r.getBottom(), false});
    g.fillRoundedRectangle(r, radius);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawHorizontalLine(juce::roundToInt(r.getY()) + 1, r.getX() + radius, r.getRight() - radius);
    g.setColour(line);
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
}

class Look final : public juce::LookAndFeel_V4 {
public:
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& f) override {
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return Faces::get(false, f.isBold());
        return LookAndFeel_V4::getTypefaceForFont(f);
    }
    Look() : juce::LookAndFeel_V4(getDarkColourScheme()) {
        const std::pair<int, juce::Colour> colours[] = {
            {juce::TextButton::buttonColourId, panel2},
            {juce::TextButton::buttonOnColourId, accent},
            {juce::TextButton::textColourOffId, text},
            {juce::TextButton::textColourOnId, juce::Colour(0xff17191b)},
            {juce::ComboBox::backgroundColourId, panel2},
            {juce::ComboBox::textColourId, text},
            {juce::ComboBox::outlineColourId, line},
            {juce::PopupMenu::backgroundColourId, panel},
            {juce::PopupMenu::textColourId, text},
            {juce::PopupMenu::highlightedBackgroundColourId, panel2},
            {juce::PopupMenu::highlightedTextColourId, text},
            {juce::Label::textColourId, text},
            {juce::TextEditor::backgroundColourId, panel2},
            {juce::TextEditor::textColourId, text},
            {juce::TextEditor::outlineColourId, line},
            {juce::TextEditor::focusedOutlineColourId, accent},
            {juce::TextEditor::highlightColourId, accent.withAlpha(0.4f)},
            {juce::CaretComponent::caretColourId, accent},
            {juce::Slider::textBoxTextColourId, text},
            {juce::Slider::textBoxOutlineColourId, line},
            {juce::Slider::trackColourId, accent.withAlpha(0.35f)},
            {juce::AlertWindow::backgroundColourId, panel},
            {juce::AlertWindow::textColourId, text},
            {juce::AlertWindow::outlineColourId, line},
            {juce::ResizableWindow::backgroundColourId, panel},
            {juce::TooltipWindow::backgroundColourId, line},
            {juce::TooltipWindow::textColourId, text},
        };
        for (const auto& [id, colour] : colours) setColour(id, colour);
    }

    // ---- botões ----
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto& props = b.getProperties();
        if (props.contains("led")) return;
        auto fill = b.findColour(b.getToggleState() ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId);
        if (over || down) fill = fill.brighter(down ? 0.3f : 0.18f);
        if (props.contains("flat")) {
            if (!(over || down) && !b.getToggleState()) return;
            g.setColour(fill);
            g.fillRoundedRectangle(b.getLocalBounds().toFloat(), 3.0f);
            return;
        }
        const auto area = b.getLocalBounds().toFloat();
        drawBox(g, area, down ? fill.darker(0.15f) : fill);
        if (over && b.isEnabled()) { // contorno que mostra onde o clique vai cair
            g.setColour(accent.withAlpha(0.65f));
            g.drawRoundedRectangle(area.reduced(0.75f), 5.0f, 1.2f);
        }
    }
    juce::Font getTextButtonFont(juce::TextButton&, int height) override { return font(height < 18 ? 9.0f : 12.0f); }
    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override {
        const auto& props = b.getProperties();
        const float alpha = b.isEnabled() ? 1.0f : 0.3f;
        if (props.contains("led")) {
            drawLed(g, b.getLocalBounds().toFloat().getCentre(), b.getToggleState());
            return;
        }
        auto colour = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        if (props.contains("icon")) {
            drawIcon(g, props["icon"].toString(), b.getLocalBounds().toFloat(), colour.withMultipliedAlpha(alpha));
            return;
        }
        g.setColour(colour.withMultipliedAlpha(alpha));
        g.setFont(getTextButtonFont(b, b.getHeight()));
        g.drawFittedText(i18n::tr(b.getButtonText()), b.getLocalBounds().reduced(2, 0), juce::Justification::centred, 1, 0.8f);
    }

    // ---- listas ----
    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override {
        const juce::Rectangle<float> r(0, 0, static_cast<float>(width), static_cast<float>(height));
        drawBox(g, r, panel2);
        if (box.getProperties().contains("plain")) return;
        juce::Path chevron;
        const float x = static_cast<float>(width) - 12, y = static_cast<float>(height) * 0.5f;
        chevron.startNewSubPath(x - 3, y - 1.5f);
        chevron.lineTo(x, y + 1.5f);
        chevron.lineTo(x + 3, y - 1.5f);
        g.setColour(text.withAlpha(box.isEnabled() ? 1.0f : 0.3f));
        g.strokePath(chevron, juce::PathStrokeType(1.5f));
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(12); }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        const bool plain = box.getProperties().contains("plain");
        label.setBounds(1, 1, box.getWidth() - (plain ? 2 : 20), box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
        label.setJustificationType(plain ? juce::Justification::centred : juce::Justification::centredLeft);
        label.setMinimumHorizontalScale(0.8f);
    }

    // ---- menus ----
    juce::Font getPopupMenuFont() override { return font(12); }
    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override {
        g.fillAll(panel);
        g.setColour(juce::Colour(0xff59646d));
        g.drawRect(0, 0, width, height);
    }
    int getPopupMenuBorderSize() override { return 5; }
    void getIdealPopupMenuItemSize(const juce::String& text, bool separator, int, int& width, int& height) override {
        height = separator ? 9 : 27;
        width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(13), text)) + 96;
    }
    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool highlighted,
                           bool ticked, bool hasSubMenu, const juce::String& name, const juce::String& shortcut,
                           const juce::Drawable*, const juce::Colour*) override {
        if (separator) {
            g.setColour(juce::Colour(0xff4c5660));
            g.fillRect(area.reduced(12, 0).withSizeKeepingCentre(area.getWidth() - 24, 1));
            return;
        }
        const auto row = area.reduced(4, 1);
        if (highlighted && active) {
            g.setColour(accent);
            g.fillRoundedRectangle(row.toFloat(), 4.0f);
        }
        const auto ink = highlighted && active ? line : text.withAlpha(active ? 1.0f : 0.4f);
        if (ticked) {
            juce::Path mark;
            const float x = static_cast<float>(row.getX()) + 8, y = static_cast<float>(row.getCentreY());
            mark.startNewSubPath(x, y);
            mark.lineTo(x + 3.5f, y + 3.5f);
            mark.lineTo(x + 10, y - 4);
            g.setColour(ink);
            g.strokePath(mark, juce::PathStrokeType(2.0f));
        }
        g.setColour(ink);
        g.setFont(font(13));
        g.drawText(i18n::tr(name), row.withTrimmedLeft(26).withTrimmedRight(8), juce::Justification::centredLeft, true);
        g.setColour(ink.withMultipliedAlpha(0.65f));
        g.setFont(font(11));
        g.drawText(i18n::tr(hasSubMenu ? juce::String(">") : shortcut), row.withTrimmedRight(10), juce::Justification::centredRight, false);
    }
    juce::Font getMenuBarFont(juce::MenuBarComponent&, int, const juce::String&) override { return font(11); }
    int getMenuBarItemWidth(juce::MenuBarComponent& bar, int index, const juce::String& name) override {
        return juce::roundToInt(juce::GlyphArrangement::getStringWidth(getMenuBarFont(bar, index, name), name)) + 8;
    }
    void drawMenuBarBackground(juce::Graphics&, int, int, bool, juce::MenuBarComponent&) override {}
    void drawMenuBarItem(juce::Graphics& g, int width, int height, int index, const juce::String& name, bool over, bool open,
                         bool, juce::MenuBarComponent& bar) override {
        if (over || open) {
            g.setColour(panel2);
            g.fillRoundedRectangle(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 3.0f);
        }
        g.setColour(text);
        g.setFont(getMenuBarFont(bar, index, name));
        g.drawText(i18n::tr(name), 0, 0, width, height, juce::Justification::centred, false);
    }

    // ---- knobs e faders ----
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float, float,
                          juce::Slider& slider) override {
        const auto r = juce::Rectangle<float>(20, 20).withCentre(
            {static_cast<float>(x) + static_cast<float>(width) * 0.5f, static_cast<float>(y) + static_cast<float>(height) * 0.5f});
        g.setColour(juce::Colour(0xff20252a));
        g.fillEllipse(r);
        g.setColour(juce::Colour(0xff59646d));
        g.drawEllipse(r.reduced(1.0f), 2.0f);
        const float angle = juce::degreesToRadians(-135.0f + position * 270.0f);
        // arco do valor: dá para ler o knob de longe; nos de dois lados (pan) ele parte do meio
        const bool bipolar = slider.getMinimum() < 0 && slider.getMaximum() > 0 && std::abs(slider.getMinimum() + slider.getMaximum()) < 1e-6;
        const float from = bipolar ? 0.0f : juce::degreesToRadians(-135.0f);
        if (std::abs(angle - from) > 0.02f) {
            juce::Path arc;
            arc.addCentredArc(r.getCentreX(), r.getCentreY(), 9.0f, 9.0f, 0, juce::jmin(from, angle), juce::jmax(from, angle), true);
            g.setColour(accent);
            g.strokePath(arc, juce::PathStrokeType(2.0f));
        }
        juce::Path needle;
        needle.addRectangle(r.getCentreX() - 1.0f, r.getY() + 3.0f, 2.0f, 7.0f);
        g.setColour(accent);
        g.fillPath(needle, juce::AffineTransform::rotation(angle, r.getCentreX(), r.getCentreY()));
    }
    int getSliderThumbRadius(juce::Slider& s) override { return s.isVertical() ? 7 : LookAndFeel_V4::getSliderThumbRadius(s); }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float position, float low, float high,
                          juce::Slider::SliderStyle style, juce::Slider& s) override {
        if (s.getProperties().contains("tempo")) {
            drawBox(g, s.getLocalBounds().toFloat(), line);
            return;
        }
        if (style == juce::Slider::LinearBar) {
            const auto all = s.getLocalBounds().toFloat();
            drawBox(g, all, line);
            g.setColour(s.findColour(juce::Slider::trackColourId));
            g.fillRoundedRectangle(all.withWidth(juce::jmax(0.0f, position - all.getX())).reduced(1.0f), 3.0f);
            return;
        }
        if (style != juce::Slider::LinearVertical) {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, low, high, style, s);
            return;
        }
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        g.setColour(line);
        g.fillRect(cx - 1.5f, static_cast<float>(y) - 7.0f, 3.0f, static_cast<float>(height) + 14.0f);
        const juce::Rectangle<float> thumb(cx - 10.0f, position - 7.0f, 20.0f, 14.0f);
        juce::Path shape;
        shape.addRoundedRectangle(thumb, 3.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(shape);
        g.setColour(juce::Colour(0xffcfd6dc));
        g.fillRect(thumb);
        g.setColour(juce::Colour(0xffaab3ba));
        g.fillRect(thumb.withTrimmedTop(7.7f));
        g.setColour(juce::Colour(0xff222222));
        g.fillRect(thumb.getX(), thumb.getY() + 6.3f, thumb.getWidth(), 1.5f);
    }

    // ---- tempo (número laranja em caixa escura) ----
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* label = LookAndFeel_V4::createSliderTextBox(s);
        if (s.getProperties().contains("tempo")) {
            label->setFont(mono(16, true));
            label->setColour(juce::Label::textColourId, accent);
            label->setColour(juce::Label::textWhenEditingColourId, accent);
        } else {
            label->setFont(font(11));
        }
        return label;
    }
    juce::Font getLabelFont(juce::Label& label) override { return label.getFont(); }

    /** O canto de redimensionar: dois riscos diagonais. */
    void drawCornerResizer(juce::Graphics& g, int w, int h, bool, bool) override {
        const float fw = static_cast<float>(w), fh = static_cast<float>(h);
        g.setColour(muted);
        g.drawLine(fw - 11, fh - 1, fw - 1, fh - 11, 1.0f);
        g.drawLine(fw - 6, fh - 1, fw - 1, fh - 6, 1.0f);
    }

    // ---- rolagem e dicas ----
    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                       int start, int size, bool over, bool down) override {
        if (size <= 0) return;
        auto thumb = vertical ? juce::Rectangle<int>(x, start, width, size) : juce::Rectangle<int>(start, y, size, height);
        g.setColour(juce::Colour(0xff69747d).withAlpha(over || down ? 0.95f : 0.6f));
        g.fillRoundedRectangle(thumb.toFloat().reduced(1.5f), 3.0f);
    }
    int getDefaultScrollbarWidth() override { return 8; }
};

} // namespace theme
