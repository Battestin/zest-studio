// O campo de nome que abre por cima da tela (F2): o símbolo, o nome em letra grande, ▸ ✓ ✕ embaixo e, à direita, a
// etiqueta com a cor. O ▸ abre os nomes prontos, que já trazem cor e símbolo, e os últimos usados. Enter ou um clique
// fora aceita, Esc desiste, F2 e F3 trocam a cor. Abre com a etiqueta embaixo do mouse.
// Também é a caixa de digitar um valor: no lugar da etiqueta, a unidade em que ele está escrito. E a de dar nome às
// teclas do piano roll: a etiqueta vermelha diz qual é a tecla, e arrastar nela troca.
#pragma once
#include "Look.hpp"
#include "MenuBuilder.hpp"
#include "ReadyNames.hpp"
#include "SymbolPicker.hpp"
#include "Tones.hpp"
#include <functional>

/** Cores que combinam com a tela, usadas em canais, patterns, pistas e canais do mixer. */
namespace palette {
/** Uma cor qualquer, suave como as da tela. */
inline juce::Colour any() { return juce::Colour(ready::stored(tones::colourOf(tones::random()).getARGB())); }
/** Abre a janela de escolha de cor (o app liga isto ao seletor completo). */
inline std::function<void(juce::Colour, juce::Component*, std::function<void(juce::Colour)>)>& choose() {
    static std::function<void(juce::Colour, juce::Component*, std::function<void(juce::Colour)>)> hook;
    return hook;
}
/** O mesmo para a cor de canais, pistas, patterns e mixer, que aparecem um pouco mais escuros que a cor guardada. A cor
    padrão da janela tira a cor (transparente). */
inline void chooseDrawn(juce::Colour now, juce::Component* near, std::function<void(juce::Colour)> set) {
    if (!choose()) return set(any());
    const juce::Colour plain(tones::kPlain);
    choose()(now.isTransparent() ? plain : now.withMultipliedBrightness(0.79f), near, [plain, now, set = std::move(set)](juce::Colour c) {
        if (c == plain) set({});
        else if (c == now.withMultipliedBrightness(0.79f)) set(now); // sem mudar nada, nem no arredondamento
        else set(juce::Colour(ready::stored(c.getARGB())));
    });
}
/** As opções de cor que se repetem nos menus. `none` devolve a cor padrão (transparente). */
inline void fill(MenuBuilder& m, juce::Colour now, juce::Component* near, std::function<void(juce::Colour)> set, bool none = false) {
    m.item(juce::String::fromUTF8("Mudar a cor…"), [now, near, set] {
         chooseDrawn(now, near, set);
     }).item(juce::String::fromUTF8("Cor aleatória"), [set] { set(any()); });
    if (none) m.item(juce::String::fromUTF8("Cor padrão"), [set] { set({}); });
}
/** O item que abre os símbolos, no lugar em que o mouse está. */
inline void fillIcon(MenuBuilder& m, const juce::String& now, juce::Component* near, std::function<void(const juce::String&)> set, bool dots = true) {
    m.item(juce::String::fromUTF8(dots ? "Mudar o ícone…" : "Mudar o ícone"), [now, near = juce::Component::SafePointer<juce::Component>(near), set] {
        if (near != nullptr) SymbolPicker::show(juce::Desktop::getMousePosition(), near, now, set);
    });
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
            b.getProperties().set("tint", static_cast<juce::int64>(0xffc7ccd0));
            b.getProperties().set("glow", true);
            b.getProperties().set("dim", true);
            b.setTooltip(i18n::tr(juce::String::fromUTF8(tip)));
            b.setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        };
        small(icon_, "options", "Ícone");
        small(menu_, "options", "Nomes prontos¦caixa");
        menu_.getProperties().set("list", "names");
        icon_.getProperties().remove("dim");
        small(ok_, "check", "Aceitar (Enter)");
        small(cancel_, "close", "Desistir (Esc)");
        ok_.getProperties().set("iconsize", 14.0f);
        cancel_.getProperties().set("iconsize", 16.0f);
        editor_.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor_.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff586369));
        editor_.setColour(juce::TextEditor::highlightedTextColourId, juce::Colours::white);
        editor_.setColour(juce::CaretComponent::caretColourId, juce::Colour(0xffe5e9eb));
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
        icon_.onClick = [this] { chooseIcon(); };
        menu_.onClick = [this] {
            MenuBuilder m;
            fillNames(m);
            choosing_ = true;
            menu_.getProperties().set("open", true);
            const juce::Component::SafePointer<NameBox> safe(this);
            m.showAt(menu_, menu_.getLocalPoint(this, juce::Point<int>(0, getHeight())), [safe](int) {
                if (safe == nullptr) return;
                safe->menu_.getProperties().remove("open");
                safe->menu_.repaint();
                safe->refocus();
            });
        };
        ok_.onClick = [this] { close(true); };
        cancel_.onClick = [this] { close(false); };
        setVisible(false);
    }
    ~NameBox() override { editor_.removeKeyListener(&keys_); }

    /** `spot` é o canto de cima, já nas coordenadas do pai. Sem `colour`, a etiqueta não aparece. */
    void open(juce::Point<int> spot, const juce::String& text, const juce::String& caption, std::optional<juce::Colour> colour, Done done) {
        ask(spot, {text, caption, colour, std::nullopt, ready::Set::Common},
            [done = std::move(done)](const juce::String& name, juce::Colour c, const juce::String&) { if (name.isNotEmpty()) done(name, c); });
    }
    /** O que a caixa mostra ao abrir. Sem `colour` não há etiqueta nem nomes prontos; sem `icon`, não há símbolo. */
    struct Ask {
        juce::String text, caption;
        std::optional<juce::Colour> colour;
        std::optional<juce::String> icon;
        ready::Set names = ready::Set::Common;
    };
    /** A caixa completa: `done` recebe o nome (vazio: o de sempre), a cor e o símbolo. */
    void ask(juce::Point<int> spot, const Ask& what, std::function<void(const juce::String&, juce::Colour, const juce::String&)> done) {
        if (isVisible()) close(true);
        colour_ = what.colour.value_or(juce::Colour());
        symbol_ = what.icon.value_or(juce::String());
        names_ = what.names;
        units_.clear();
        key_ = {};
        blank_ = true;
        done_ = [this, done = std::move(done), first = what.text, tinted = what.colour.has_value()](const juce::String& text, juce::Colour c) {
            if (tinted) ready::remember({text, c.isTransparent() ? 0 : c.getARGB(), symbol_});
            done(text, c, symbol_);
        };
        start(spot, what.text, what.caption, {what.colour.has_value() ? 251 : 202, 51}, what.colour.has_value(), what.icon.has_value());
    }
    /** Os nomes prontos deste lugar, em colunas. */
    void fillNames(MenuBuilder& m) {
        const auto give = [this, &m](const ready::Look& look) { m.item(look.name, [this, look] { take(look); }); };
        const auto recent = ready::recent();
        for (const auto& look : recent) give(look);
        for (const auto& [names, count] : ready::namesOf(names_))
            for (int i = 0; i < count; ++i) {
                if (i % ready::kRows == 0 && (i > 0 || m.menu.getNumItems() > 0)) m.column();
                give({i18n::tr(names[i].name), ready::stored(names[i].colour), names[i].icon});
            }
    }
    juce::String symbol() const { return symbol_; }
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
        if (accept && done && (text.isNotEmpty() || key_.number >= 0 || blank_)) done(text, colour_);
        if (onClosed) onClosed();
    }
    juce::TextEditor& editor() { return editor_; }
    /** Volta a receber o teclado depois da escolha da cor, aceita ou não. */
    void resume() { refocus(); }
    /** Devolve o teclado para a janela. */
    std::function<void()> onClosed;

private:
    void start(juce::Point<int> spot, const juce::String& text, const juce::String& caption, juce::Point<int> size, bool tinted, bool symbol = false) {
        if (units_.empty() && key_.number < 0) {
            if (const auto* parent = getParentComponent(); parent != nullptr && parent->isShowing())
                if (const auto mouse = parent->getMouseXYRelative(); parent->getLocalBounds().contains(mouse)) spot = mouse + juce::Point<int>(10, 10) - size;
        } else {
            blank_ = false;
        }
        caption_ = caption;
        tinted_ = tinted;
        menu_.setVisible(tinted);
        icon_.setVisible(symbol);
        showLook();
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
        const int from = icon_.isVisible() ? 33 : 4;
        icon_.setBounds(6, 4, 21, 21);
        editor_.setBounds(from, 3, getWidth() - (tinted_ ? 46 + from : units_.empty() ? 8 : 12 + 21 * static_cast<int>(units_.size())), 25);
        const int x = tinted_ ? 21 : 0;
        menu_.setBounds(1, 28, 21, 21);
        ok_.setBounds(x, 28, 21, 21);
        cancel_.setBounds(x + 20, 28, 21, 21);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff22282c));
        g.setColour(juce::Colour(0xff14191c));
        g.drawRect(getLocalBounds());
        g.setColour(theme::text.withAlpha(0.35f));
        g.setFont(theme::font(11.2f).withHorizontalScale(1.01f));
        const int left = cancel_.getRight() + 2;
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
        const auto shown = colour_.withMultipliedBrightness(0.79f); // como ela aparece nas janelas
        g.setColour(colour_.isTransparent() ? juce::Colour(0xff4b535a) : shown);
        g.fillPath(shape);
        g.setColour(colour_.isTransparent() ? juce::Colour(0xff5d686c) : theme::plus(shown, 51));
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
        else {
            choosing_ = true;
            palette::chooseDrawn(colour_, this, [safe = juce::Component::SafePointer<NameBox>(this)](juce::Colour c) {
                if (safe != nullptr) safe->setColour(c);
            });
        }
    }
    void setColour(juce::Colour c) {
        colour_ = c;
        showLook();
        refocus();
    }
    void setSymbol(const juce::String& id) {
        symbol_ = id;
        showLook();
    }
    /** Um nome pronto: vale na hora, com a cor e o símbolo dele. */
    void take(const ready::Look& look) {
        colour_ = juce::Colour(look.colour);
        symbol_ = look.icon;
        editor_.setText(look.name, false);
        close(true);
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
    /** A cor e o símbolo de agora: a etiqueta, o realce do nome e o botão da esquerda. */
    void showLook() {
        const auto shine = !units_.empty() ? juce::Colour(0xff0080ff) : colour_.isTransparent() ? juce::Colour(0xff5a666c) : colour_.withMultipliedBrightness(0.66f);
        editor_.setColour(juce::TextEditor::highlightColourId, shine);
        icon_.getProperties().set("icon", symbol_.isEmpty() ? juce::String("options") : symbol_);
        icon_.getProperties().set("iconsize", symbol_.isEmpty() ? 13.0f : 18.0f);
        icon_.repaint();
        repaint();
    }
    void chooseIcon() {
        choosing_ = true;
        icon_.getProperties().set("open", true);
        icon_.repaint();
        const juce::Component::SafePointer<NameBox> safe(this);
        SymbolPicker::show(localPointToGlobal(juce::Point<int>(0, 28)), this, symbol_, [safe](const juce::String& id) { if (safe != nullptr) safe->setSymbol(id); }, [safe] {
            if (safe == nullptr) return;
            safe->icon_.getProperties().remove("open");
            safe->icon_.repaint();
            safe->refocus();
        });
    }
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
            const bool draw = key.getKeyCode() == juce::KeyPress::F2Key; // F2 sorteia; F3 repete a última cor usada
            if (box == nullptr || (!draw && key.getKeyCode() != juce::KeyPress::F3Key)) return false;
            box->setColour(draw ? palette::any() : juce::Colour(ready::stored(tones::recent().front())));
            return true;
        }
    } keys_;
    juce::TextEditor editor_;
    juce::TextButton icon_{"Icone"}, menu_{"Menu"}, ok_{"OK"}, cancel_{"Cancelar"};
    juce::String caption_, symbol_;
    juce::Colour colour_;
    ready::Set names_ = ready::Set::Common;
    bool tinted_ = true, choosing_ = false, blank_ = false; // blank_: um nome vazio também vale
    std::vector<Unit> units_;
    int unit_ = 0, keyFrom_ = -1;
    Key key_;
    Done done_;
};
