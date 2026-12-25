// O campo de nome que abre por cima da tela (F2): nome em letra grande, ▸ ✓ ✕ embaixo e, à direita,
// a etiqueta com a cor. Enter ou um clique fora aceita, Esc desiste, F2 e F3 trocam a cor.
// Também é a caixa de digitar um valor: no lugar da etiqueta, a unidade em que ele está escrito. E a de dar nome às
// teclas do piano roll: a etiqueta vermelha diz qual é a tecla, e arrastar nela troca.
#pragma once
#include "Look.hpp"
#include "MenuBuilder.hpp"
#include <functional>

/** Cores que combinam com a tela, usadas em canais, patterns, pistas e canais do mixer. */
namespace palette {
inline constexpr std::array<juce::uint32, 24> kColours = {
    0xff5c6a73, 0xff7a8791, 0xffa7b2b9, 0xffc9d3d8, 0xffc75c5c, 0xffe07b6a, 0xffe7995c, 0xffe8b85a,
    0xffd9cf62, 0xffa9c95f, 0xff7dbb6a, 0xff5fb08a, 0xff55afa8, 0xff57a8c4, 0xff5f93d0, 0xff6f7fd2,
    0xff8a74d0, 0xffa871cf, 0xffc56fc0, 0xffd0709d, 0xff9c6b56, 0xff8a7a5c, 0xff6d7f5c, 0xff566b80};
/** Uma cor qualquer, suave como as da tela. */
inline juce::Colour any() {
    auto& dice = juce::Random::getSystemRandom();
    return juce::Colour::fromHSV(dice.nextFloat(), 0.35f + dice.nextFloat() * 0.3f, 0.6f + dice.nextFloat() * 0.25f, 1.0f);
}
/** Abre a janela de escolha de cor (o app liga isto ao seletor completo). */
inline std::function<void(juce::Colour, juce::Component*, std::function<void(juce::Colour)>)>& choose() {
    static std::function<void(juce::Colour, juce::Component*, std::function<void(juce::Colour)>)> hook;
    return hook;
}
/** As opções de cor que se repetem nos menus. `none` devolve a cor padrão (transparente). */
inline void fill(MenuBuilder& m, juce::Colour now, juce::Component* near, std::function<void(juce::Colour)> set, bool none = false) {
    m.item(juce::String::fromUTF8("Mudar a cor…"), [now, near, set] {
         if (choose()) choose()(now, near, set);
         else set(any());
     }).item(juce::String::fromUTF8("Cor aleatória"), [set] { set(any()); });
    if (none) m.item(juce::String::fromUTF8("Cor padrão"), [set] { set({}); });
}
} // namespace palette

class NameBox final : public juce::Component {
public:
    using Done = std::function<void(const juce::String&, juce::Colour)>;

    NameBox() {
        const auto small = [this](juce::TextButton& b, const char* icon, const char* tip) {
            b.getProperties().set("icon", icon);
            b.getProperties().set("flat", true);
            b.getProperties().set("iconsize", 10.0f);
            b.setTooltip(i18n::tr(juce::String::fromUTF8(tip)));
            b.setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        };
        small(menu_, "options", "Opções");
        small(ok_, "check", "Aceitar (Enter)");
        small(cancel_, "close", "Desistir (Esc)");
        editor_.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff586369));
        editor_.setColour(juce::TextEditor::highlightedTextColourId, juce::Colours::white);
        editor_.setFont(theme::font(18.2f).withHorizontalScale(0.97f));
        editor_.setBorder({});
        editor_.setIndents(1, 2);
        editor_.setInputRestrictions(64);
        editor_.onReturnKey = [this] { close(true); };
        editor_.onEscapeKey = [this] { close(false); };
        editor_.onFocusLost = [this] {
            // a escolha de cor e o menu tiram o foco por um instante
            if (!choosing_ && isVisible()) close(true);
        };
        editor_.addKeyListener(&keys_);
        keys_.box = this;
        addAndMakeVisible(editor_);
        menu_.onClick = [this] {
            MenuBuilder m;
            palette::fill(m, colour_, this, [this](juce::Colour c) { setColour(c); }, true);
            choosing_ = true;
            m.show(&menu_, [safe = juce::Component::SafePointer<NameBox>(this)](int) { if (safe != nullptr) safe->refocus(); });
        };
        ok_.onClick = [this] { close(true); };
        cancel_.onClick = [this] { close(false); };
        setVisible(false);
    }
    ~NameBox() override { editor_.removeKeyListener(&keys_); }

    /** `spot` é o canto de cima, já nas coordenadas do pai. Sem `colour`, a etiqueta não aparece. */
    void open(juce::Point<int> spot, const juce::String& text, const juce::String& caption, std::optional<juce::Colour> colour, Done done) {
        if (isVisible()) close(true);
        colour_ = colour.value_or(juce::Colour());
        done_ = std::move(done);
        units_.clear();
        key_ = {};
        start(spot, text, caption, {251, 51}, colour.has_value());
    }
    /** O nome de uma tecla; vazio volta ao da nota. */
    struct Key {
        int number = -1;
        std::function<juce::String(int)> note, name; // como a nota se chama e o nome que a pessoa deu a ela
    };
    void openKey(juce::Point<int> spot, Key key, std::function<void(const juce::String&, int)> done) {
        if (isVisible()) close(true);
        units_.clear();
        key_ = std::move(key);
        done_ = [this, done = std::move(done)](const juce::String& text, juce::Colour) { done(text, key_.number); };
        start(spot, key_.name(key_.number), keyCaption(), {202, 51}, false);
    }
    /** Uma unidade e o valor de agora escrito nela. */
    struct Unit {
        juce::String name, text;
    };
    /** Para digitar um valor. `done` recebe o texto e qual das unidades estava escolhida. */
    void openValue(juce::Point<int> spot, const juce::String& caption, std::vector<Unit> units, std::function<void(const juce::String&, int)> done) {
        if (isVisible()) close(true);
        units_ = std::move(units);
        unit_ = 0;
        key_ = {};
        done_ = [this, done = std::move(done)](const juce::String& text, juce::Colour) { done(text, unit_); };
        start(spot, units_.front().text, caption, {243, 50}, false);
    }
    void close(bool accept) {
        if (!isVisible()) return;
        const auto text = editor_.getText().trim();
        const auto done = std::move(done_);
        done_ = nullptr;
        setVisible(false);
        if (accept && done && (text.isNotEmpty() || key_.number >= 0)) done(text, colour_);
        if (onClosed) onClosed();
    }
    juce::TextEditor& editor() { return editor_; }
    /** Devolve o teclado para a janela. */
    std::function<void()> onClosed;

private:
    void start(juce::Point<int> spot, const juce::String& text, const juce::String& caption, juce::Point<int> size, bool tinted) {
        caption_ = caption;
        tinted_ = tinted;
        menu_.setVisible(tinted);
        editor_.setColour(juce::TextEditor::highlightColourId, juce::Colour(units_.empty() ? 0xff5a666c : 0xff0080ff));
        editor_.setText(text, false);
        setSize(size.x, size.y);
        resized();
        if (const auto* parent = getParentComponent()) {
            spot.x = juce::jlimit(0, juce::jmax(0, parent->getWidth() - getWidth()), spot.x);
            spot.y = juce::jlimit(0, juce::jmax(0, parent->getHeight() - getHeight()), spot.y);
        }
        setTopLeftPosition(spot);
        setVisible(true);
        toFront(false);
        editor_.grabKeyboardFocus();
        editor_.selectAll();
        repaint();
    }

public:
    void resized() override {
        editor_.setBounds(4, 3, getWidth() - (tinted_ ? 50 : units_.empty() ? 8 : 12 + 21 * static_cast<int>(units_.size())), 25);
        const int x = tinted_ ? 24 : 3;
        menu_.setBounds(5, 31, 15, 16);
        ok_.setBounds(x, 31, 17, 16);
        cancel_.setBounds(x + 19, 31, 17, 16);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff22282c));
        g.setColour(juce::Colour(0xff14191c));
        g.drawRect(getLocalBounds());
        g.setColour(theme::text.withAlpha(0.35f));
        g.setFont(theme::font(11.2f).withHorizontalScale(1.01f));
        const int left = cancel_.getRight() + 5;
        theme::drawText(g, caption_, left, 31, getWidth() - left - (tinted_ || key_.number >= 0 ? 48 : 6), 16, juce::Justification::centredLeft, true);
        if (key_.number >= 0) {
            const auto r = keyArea().toFloat();
            g.setGradientFill({juce::Colour(0xff9c4550), 0, r.getY(), juce::Colour(0xff7e343e), 0, r.getBottom(), false});
            g.fillRoundedRectangle(r, 3);
            g.setColour(juce::Colour(0xff4d2026));
            g.drawRoundedRectangle(r.reduced(0.5f), 3, 1);
            g.setColour(juce::Colour(0xfff3d9a8));
            g.setFont(theme::narrow(15.4f));
            theme::drawText(g, key_.note(key_.number), r, juce::Justification::centred, false);
        }
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const auto r = unitArea(i).reduced(i == unit_ ? 0 : 1).toFloat();
            g.setColour(juce::Colour(i == unit_ ? 0xff6d767a : 0xff444c50));
            g.drawRect(r, 1.0f);
            g.setColour(juce::Colour(i == unit_ ? 0xffa3abaf : 0xff727b80));
            theme::drawText(g, units_[static_cast<size_t>(i)].name, r, juce::Justification::centred, false);
        }
        if (!tinted_) return;
        const auto shape = tag();
        g.setColour(colour_.isTransparent() ? juce::Colour(0xff4b535a) : colour_);
        g.fillPath(shape);
        g.setColour(juce::Colour(0xff5d686c));
        g.strokePath(shape, juce::PathStrokeType(1.0f));
    }
    /** Arrastar a etiqueta vermelha para cima ou para baixo troca de tecla. */
    void mouseDown(const juce::MouseEvent& e) override { keyFrom_ = key_.number >= 0 && keyArea().contains(e.getPosition()) ? key_.number : -1; }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (keyFrom_ < 0) return;
        const int now = juce::jlimit(0, 127, keyFrom_ - e.getDistanceFromDragStartY() / 5);
        if (now == key_.number) return;
        key_.number = now;
        caption_ = keyCaption();
        editor_.setText(key_.name(now), false);
        editor_.selectAll();
        repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        for (int i = 0; i < static_cast<int>(units_.size()); ++i)
            if (unitArea(i).contains(e.getPosition())) chooseUnit(i);
        if (!tinted_ || e.x < getWidth() - 46) return;
        if (e.mods.isPopupMenu()) setColour(palette::any());
        else if (palette::choose()) {
            choosing_ = true;
            palette::choose()(colour_, this, [safe = juce::Component::SafePointer<NameBox>(this)](juce::Colour c) {
                if (safe != nullptr) safe->setColour(c);
            });
        }
    }
    void setColour(juce::Colour c) {
        colour_ = c;
        repaint();
        refocus();
    }

    /** O mesmo valor escrito em outra unidade. */
    void chooseUnit(int unit) {
        unit_ = unit;
        editor_.setText(units_[static_cast<size_t>(unit)].text, false);
        editor_.grabKeyboardFocus();
        editor_.selectAll();
        repaint();
    }

private:
    juce::Rectangle<int> keyArea() const { return {getWidth() - 42, getHeight() - 22, 41, 20}; }
    juce::String keyCaption() const { return i18n::tr("Nome da nota #") + juce::String(key_.number); }
    juce::Rectangle<int> unitArea(int i) const { return {getWidth() - 21 * (static_cast<int>(units_.size()) - i), 3, 19, 17}; }
    void refocus() {
        if (isVisible() && isShowing()) editor_.grabKeyboardFocus();
        choosing_ = false;
    }
    /** A cor numa etiqueta que aponta para o nome. */
    juce::Path tag() const {
        const float r = static_cast<float>(getWidth()) - 3.5f, l = r - 38, b = static_cast<float>(getHeight()) - 3.5f, m = static_cast<float>(getHeight()) * 0.5f;
        juce::Path p;
        p.startNewSubPath(r, 3.5f);
        p.lineTo(l + 15, 3.5f);
        p.lineTo(l, m);
        p.lineTo(l + 15, b);
        p.lineTo(r, b);
        p.closeSubPath();
        return p.createPathWithRoundedCorners(3.0f);
    }
    struct Keys final : juce::KeyListener {
        NameBox* box = nullptr;
        bool keyPressed(const juce::KeyPress& key, juce::Component*) override {
            const bool back = key.getKeyCode() == juce::KeyPress::F2Key;
            if (box == nullptr || (!back && key.getKeyCode() != juce::KeyPress::F3Key)) return false;
            const auto& all = palette::kColours;
            int at = 0;
            for (size_t i = 0; i < all.size(); ++i)
                if (all[i] == box->colour_.getARGB()) at = static_cast<int>(i);
            const int size = static_cast<int>(all.size());
            box->setColour(juce::Colour(all[static_cast<size_t>((at + (back ? size - 1 : 1)) % size)]));
            return true;
        }
    } keys_;
    juce::TextEditor editor_;
    juce::TextButton menu_{"Menu"}, ok_{"OK"}, cancel_{"Cancelar"};
    juce::String caption_;
    juce::Colour colour_;
    bool tinted_ = true, choosing_ = false;
    std::vector<Unit> units_;
    int unit_ = 0, keyFrom_ = -1;
    Key key_;
    Done done_;
};
