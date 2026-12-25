// Peças das janelas escuras (a do canal e as dos instrumentos): caixas com o nome numa aba, luzes, abas,
// listas e os knobs lisos, todos com o texto do painel de dicas.
#pragma once
#include "Controls.hpp"
#include "Look.hpp"
#include "MenuBuilder.hpp"
#include "NumberBox.hpp"

namespace parts {

inline juce::Font labelFont() { return theme::medium(11.2f); }
/** Os nomes de menos peso, ao lado de luzes pequenas. */
inline juce::Font smallFont() { return theme::font(9.8f).withHorizontalScale(0.955f); }
/** As siglas embaixo dos knobs. */
inline juce::Font captionFont() { return theme::medium(8.4f, 1.125f); }
inline void setColour(juce::Component& c, const char* property, juce::Colour colour) { c.getProperties().set(property, static_cast<juce::int64>(colour.getARGB())); }

/** Uma caixa. `tab`: onde a aba com o nome termina, já inclinada; 0 para nenhuma. */
inline void drawGroup(juce::Graphics& g, juce::Rectangle<int> area, int tab, const juce::String& name, int nameAt = -1) {
    const auto r = area.toFloat();
    g.setColour(theme::darkEdge);
    g.fillRect(r);
    g.setColour(theme::darkBox);
    g.fillRect(r.reduced(1));
    if (tab <= 0) return;
    const float x = r.getX(), y = r.getY(), end = static_cast<float>(tab) + 0.5f;
    juce::Path shape;
    shape.startNewSubPath(x, y);
    shape.lineTo(end + 12.5f, y);
    shape.lineTo(end + 2, y + 20);
    shape.lineTo(x, y + 20);
    shape.closeSubPath();
    g.setColour(theme::darkBody);
    g.fillPath(shape);
    g.setColour(theme::darkEdge);
    g.fillRect(x, y + 20, end + 1.5f - x, 1.0f);
    g.drawLine(end + 1.5f, y + 20.5f, end + 12.5f, y + 0.5f, 1.1f);
    g.setColour(theme::darkInk);
    g.setFont(labelFont());
    theme::drawText(g, i18n::tr(name), juce::Rectangle<float>(nameAt >= 0 ? static_cast<float>(nameAt) : x + 4, y, 400, 20), juce::Justification::centredLeft, false);
}

/** Um nome ao lado de um controle, centrado na altura `y`. */
inline void drawLabel(juce::Graphics& g, const juce::String& text, int x, int y, juce::Justification where = juce::Justification::centredLeft, const juce::Font& font = labelFont()) {
    g.setColour(theme::darkInk);
    g.setFont(font);
    const auto shown = i18n::tr(text);
    const int width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font, shown)) + 4;
    const int left = where.testFlags(juce::Justification::right) ? x - width : where.testFlags(juce::Justification::horizontallyCentred) ? x - width / 2 : x;
    theme::drawText(g, shown, left, y - 10, width, 20, where, false);
}

/** Luz com um nome: clicar liga e desliga. */
class Lamp final : public juce::Component, public juce::TooltipClient {
public:
    /** `before`: o nome fica à esquerda da luz. */
    explicit Lamp(const char* name, const char* hint = "", bool before = false) : name_(theme::utf8(name)), hint_(theme::utf8(hint)), before_(before) { setWantsKeyboardFocus(false); }
    std::function<void()> onClick, onMenu;
    std::function<void(juce::Component&)> onHover;
    juce::Colour colour{0xffec6f48};
    bool small = false; // luz e letra menores
    int gap = 19;       // do começo da luz até o nome

    void set(bool on) {
        if (on == on_) return;
        on_ = on;
        repaint();
    }
    bool on() const { return on_; }
    /** Apagada: pode ser ligada, mas agora não faz diferença. */
    void setFaded(bool faded) {
        if (faded == faded_) return;
        faded_ = faded;
        repaint();
    }
    /** A luz fica com o centro em (x, y) e o componente abraça o nome. */
    void place(int x, int y) {
        const int text = name_.isEmpty() ? 0 : juce::roundToInt(juce::GlyphArrangement::getStringWidth(letter(), i18n::tr(name_))) + gap - 13;
        setBounds(before_ ? x - 8 - text : x - 8, y - 8, 17 + text, 17);
    }
    void paint(juce::Graphics& g) override {
        const float alpha = faded_ ? 0.5f : 1.0f, x = before_ ? static_cast<float>(getWidth()) - 8.5f : 8.5f;
        theme::drawLamp(g, {x, 8.5f}, on_, colour, alpha, small);
        g.setColour((isMouseOver() ? juce::Colours::white : theme::darkInk.brighter(small ? 0.22f : 0.08f)).withMultipliedAlpha(alpha));
        g.setFont(letter());
        const int away = small ? 17 : gap;
        theme::drawText(g, i18n::tr(name_), (before_ ? getLocalBounds().withTrimmedRight(away + 1) : getLocalBounds().withTrimmedLeft(away)).withHeight(small ? 18 : 16), before_ ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            if (onMenu) onMenu();
        } else if (onClick) {
            onClick();
        }
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(hint_.isNotEmpty() ? hint_ : name_); }

private:
    juce::Font letter() const { return small ? smallFont() : theme::font(11.2f); }
    juce::String name_, hint_;
    bool before_, on_ = false, faded_ = false;
};

/** Abas lado a lado, de texto ou desenho; a escolhida fica num fundo escuro, na cor dela. */
class Tabs final : public juce::Component, public juce::TooltipClient {
public:
    struct Tab {
        juce::String text, icon, hint;
        int width = 0; // 0: o do texto
        juce::Colour colour{0xffffb23e};
        float size = 0; // do desenho; 0: o de todas
    };
    explicit Tabs(std::vector<Tab> tabs, float iconSize = 14) : tabs_(std::move(tabs)), iconSize_(iconSize) { setWantsKeyboardFocus(false); }
    std::function<void(int)> onChange;
    juce::Colour shade = theme::darkField; // atrás da escolhida
    void setTabs(std::vector<Tab> tabs) {
        tabs_ = std::move(tabs);
        chosen_ = hot_ = -1;
        repaint();
    }
    int chosen() const { return chosen_; }
    void choose(int index) {
        if (index == chosen_) return;
        chosen_ = index;
        repaint();
    }
    void place(int x, int y, int height) {
        int width = 0;
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) width += widthOf(i);
        setBounds(x, y, width, height);
    }
    void paint(juce::Graphics& g) override {
        int x = 0;
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
            const auto& tab = tabs_[static_cast<size_t>(i)];
            const juce::Rectangle<int> r(x, 0, widthOf(i), getHeight());
            x += r.getWidth();
            const bool on = i == chosen_;
            if (on) {
                g.setColour(shade);
                g.fillRect(r);
            }
            const auto ink = on ? tab.colour : i == hot_ ? juce::Colours::white : theme::darkInk;
            if (tab.icon.isNotEmpty()) {
                theme::drawIcon(g, tab.icon, r.toFloat(), ink, tab.size > 0 ? tab.size : iconSize_);
                continue;
            }
            g.setColour(ink);
            g.setFont(labelFont());
            theme::drawText(g, i18n::tr(tab.text), r.withTrimmedBottom(1), juce::Justification::centred, false);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int index = at(e.x);
        if (index >= 0 && index != chosen_ && !e.mods.isPopupMenu() && onChange) onChange(index);
    }
    void mouseMove(const juce::MouseEvent& e) override { hover(at(e.x)); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    juce::String getTooltip() override {
        const int index = at(getMouseXYRelative().x);
        return index < 0 ? juce::String() : i18n::tr(tabs_[static_cast<size_t>(index)].hint);
    }
    juce::Rectangle<int> areaOf(int index) const {
        int x = 0;
        for (int i = 0; i < index; ++i) x += widthOf(i);
        return {x, 0, widthOf(index), getHeight()};
    }

private:
    int widthOf(int i) const {
        const auto& tab = tabs_[static_cast<size_t>(i)];
        return tab.width > 0 ? tab.width : juce::roundToInt(juce::GlyphArrangement::getStringWidth(labelFont(), i18n::tr(tab.text))) + 7;
    }
    int at(int x) const {
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i)
            if (areaOf(i).contains(x, 0)) return i;
        return -1;
    }
    void hover(int index) {
        if (index == hot_) return;
        hot_ = index;
        repaint();
    }
    std::vector<Tab> tabs_;
    float iconSize_;
    int chosen_ = 0, hot_ = -1;
};

/** Lista suspensa: mostra a escolha de agora e abre um menu escuro logo abaixo. */
class ListField final : public juce::Component, public juce::TooltipClient {
public:
    explicit ListField(const char* hint) : hint_(theme::utf8(hint)) {
        setWantsKeyboardFocus(false);
        getProperties().set("list", true);
    }
    std::function<void(MenuBuilder&)> fill;
    bool pointed = false; // com uma ponta à esquerda, encostada no knob
    bool plain = false;   // sem a setinha
    juce::String icon;    // um desenho no lugar do nome
    void setText(const juce::String& text) {
        if (text == text_) return;
        text_ = text;
        repaint();
    }
    const juce::String& text() const { return text_; }
    void open() {
        if (!fill) return;
        MenuBuilder m;
        fill(m);
        open_ = true;
        repaint();
        m.menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMinimumWidth(getWidth()), [safe = juce::Component::SafePointer<ListField>(this)](int) {
            if (safe == nullptr) return;
            safe->open_ = false;
            safe->repaint();
        });
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        const float alpha = isEnabled() ? 1.0f : 0.4f;
        if (alpha < 1) g.beginTransparencyLayer(alpha);
        const juce::ScopeGuard done{[&] { if (alpha < 1) g.endTransparencyLayer(); }};
        if (pointed) drawPointed(g, r);
        else theme::drawWell(g, r);
        g.setColour(open_ || isMouseOver() ? juce::Colours::white : juce::Colour(0xffa8b1b6));
        g.setFont(labelFont());
        if (icon.isNotEmpty()) theme::drawIcon(g, icon, r.withTrimmedRight(12), open_ || isMouseOver() ? juce::Colours::white : juce::Colour(0xffc6d0d6), 30);
        else g.drawFittedText(i18n::tr(text_), getLocalBounds().withTrimmedLeft(pointed ? 10 : 4).withTrimmedRight(plain ? 2 : 12).withTrimmedBottom(2), juce::Justification::centredLeft, 1, 0.8f);
        if (plain) return;
        juce::Path arrow;
        const float x = r.getRight() - 7, y = r.getCentreY() - 0.5f;
        if (open_) arrow.addTriangle(x - 4, y - 2, x + 4, y - 2, x, y + 2.5f);
        else arrow.addTriangle(x - 2, y - 3.9f, x - 2, y + 3.9f, x + 2.4f, y);
        g.setColour(juce::Colour(0xff5e676b));
        g.fillPath(arrow);
    }
    void mouseDown(const juce::MouseEvent&) override { open(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(hint_); }

private:
    static void drawPointed(juce::Graphics& g, juce::Rectangle<float> r) {
        const auto shape = [&](float in) {
            juce::Path p;
            const float x = r.getX() + in * 1.4f, y = r.getY() + in, bottom = r.getBottom() - in, right = r.getRight() - in;
            p.startNewSubPath(x, r.getCentreY());
            p.lineTo(x + 7, y);
            p.lineTo(right, y);
            p.lineTo(right, bottom);
            p.lineTo(x + 7, bottom);
            p.closeSubPath();
            return p.createPathWithRoundedCorners(1.5f);
        };
        g.setColour(juce::Colour(0xff272d31));
        g.fillPath(shape(0));
        g.setGradientFill({juce::Colour(0xff41464a), 0, r.getY(), juce::Colour(0xff32373b), 0, r.getBottom(), false});
        g.fillPath(shape(1));
        g.setGradientFill({juce::Colour(0xff2b3034), 0, r.getY(), juce::Colour(0xff21262a), 0, r.getBottom(), false});
        g.fillPath(shape(2));
    }
    juce::String hint_, text_;
    bool open_ = false;
};

/** Chavinha de duas posições, em pé, com uma letra ao lado de cada uma. */
class Switch final : public juce::Component, public juce::TooltipClient {
public:
    explicit Switch(const char* hint) : hint_(theme::utf8(hint)) { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    void set(bool down) {
        if (down == down_) return;
        down_ = down;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const juce::Rectangle<float> slot(0.5f, 0.5f, 12, static_cast<float>(getHeight()) - 1);
        g.setColour(theme::darkField);
        g.fillRoundedRectangle(slot, 6);
        g.setColour(juce::Colour(0xff3f4b4f));
        g.drawRoundedRectangle(slot, 6, 1);
        g.setColour(juce::Colour(isMouseOver() ? 0xffd5dadd : 0xffb0b5b8));
        g.fillEllipse(juce::Rectangle<float>(10, 10).withCentre({6.5f, down_ ? slot.getBottom() - 6.5f : slot.getY() + 6.5f}));
        for (const bool low : {false, true}) drawLabel(g, low ? "B" : "A", 16, low ? getHeight() - 6 : 7, juce::Justification::centredLeft, captionFont());
    }
    void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(hint_); }

private:
    juce::String hint_;
    bool down_ = false;
};

/** Um knob liso com o centro em `at` e o arco na cor dele. */
inline void prepareDial(FineSlider& s, juce::Point<int> at, int size, juce::uint32 colour) {
    prepareSlider(s);
    s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setColour(s, "dial", juce::Colour(colour));
    s.setBounds(at.x - size / 2, at.y - size / 2, size, size);
}

/** Botão escuro, com texto ou desenho. */
inline void prepareButton(juce::Button& b, const char* text, const char* icon, const char* hint, float iconSize = 13) {
    b.setButtonText(theme::utf8(text));
    b.getProperties().set("dark", true);
    if (*icon != 0) {
        b.getProperties().set("icon", icon);
        b.getProperties().set("iconsize", iconSize);
    }
    b.setTooltip(i18n::tr(theme::utf8(hint)));
    b.setWantsKeyboardFocus(false);
}

/** Um ▸ pequeno ou outro desenho solto, sem fundo. */
inline void prepareIcon(juce::Button& b, const char* icon, const char* hint, float size) {
    b.getProperties().set("icon", icon);
    b.getProperties().set("flat", true);
    b.getProperties().set("iconsize", size);
    b.setTooltip(i18n::tr(theme::utf8(hint)));
    b.setWantsKeyboardFocus(false);
}

} // namespace parts
