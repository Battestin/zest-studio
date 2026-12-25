// Monta menus com o mesmo desenho em todo o app: títulos de seção, visto apagado nos itens de
// ligar/desligar, bolinha nos de escolha única, colunas e submenus.
#pragma once
#include "I18n.hpp"
#include "Look.hpp"
#include <functional>
#include <vector>

class MenuBuilder {
public:
    using Action = std::function<void()>;
    using Fill = std::function<void(MenuBuilder&)>;

    MenuBuilder() = default;
    /** As ações vão para `actions` e o item guarda só o número (é o que a barra de menus e a busca usam). */
    explicit MenuBuilder(std::vector<Action>& actions) : actions_(&actions) {}

    MenuBuilder& item(const i18n::Text& text, const char* shortcut, Action action, bool enabled = true) {
        return add(text, shortcut, std::move(action), enabled, false, {});
    }
    MenuBuilder& item(const i18n::Text& text, Action action, bool enabled = true) { return item(text, "", std::move(action), enabled); }
    /** Liga e desliga: o visto fica apagado quando está desligado. */
    MenuBuilder& tick(const i18n::Text& text, const char* shortcut, bool on, Action action, bool enabled = true) {
        return add(text, shortcut, std::move(action), enabled, on, theme::tickItem);
    }
    MenuBuilder& tick(const i18n::Text& text, bool on, Action action, bool enabled = true) { return tick(text, "", on, std::move(action), enabled); }
    /** Uma entre várias. */
    MenuBuilder& radio(const i18n::Text& text, bool on, Action action, bool enabled = true) {
        return add(text, "", std::move(action), enabled, on, theme::radioItem);
    }
    /** Uma entre várias numa lista sem bolinhas: a de agora fica em negrito e, com `showUnder`, já abre acesa. */
    MenuBuilder& pick(const i18n::Text& text, bool on, const char* shortcut, Action action, bool enabled = true) {
        add(text, shortcut, std::move(action), enabled, on, theme::pickItem);
        if (on) marked_ = next_;
        return *this;
    }
    /** Uma entre várias, sem fechar o menu: `now` diz se é a escolhida. */
    MenuBuilder& stay(const i18n::Text& text, std::function<bool()> now, Action action, bool enabled = true) {
        menu.addCustomItem(++next_, std::make_unique<Stay>(i18n::tr(text), std::move(now), std::move(action), enabled));
        return *this;
    }
    /** Uma entre várias, com um desenho pequeno antes do nome. */
    MenuBuilder& listed(const juce::String& icon, const i18n::Text& text, bool on, Action action) {
        juce::PopupMenu::Item it(i18n::tr(text));
        it.itemID = ++next_;
        it.isTicked = on;
        it.action = std::move(action);
        it.customComponent = new Listed(icon, i18n::tr(text), on);
        if (on) marked_ = next_;
        menu.addItem(std::move(it));
        return *this;
    }
    /** Um item de uma lista sem lugar para vistos: o nome começa junto da borda. O de agora já abre aceso. */
    MenuBuilder& narrow(const i18n::Text& text, bool on, Action action, bool enabled = true) {
        juce::PopupMenu::Item it(i18n::tr(text));
        it.itemID = ++next_;
        it.isTicked = on;
        it.isEnabled = enabled;
        it.action = std::move(action);
        it.customComponent = new Narrow(i18n::tr(text), enabled);
        if (on) marked_ = next_;
        menu.addItem(std::move(it));
        return *this;
    }
    /** Uma entre várias, com um desenho grande no lugar do nome. */
    MenuBuilder& picture(const juce::String& icon, const i18n::Text& text, bool on, Action action) {
        juce::PopupMenu::Item it(i18n::tr(text));
        it.itemID = ++next_;
        it.isTicked = on;
        it.action = std::move(action);
        it.customComponent = new Picture(icon, on);
        menu.addItem(std::move(it));
        return *this;
    }
    /** Item com um quadradinho de cor (canais, pistas, patterns). */
    MenuBuilder& swatch(const i18n::Text& text, juce::Colour colour, bool on, Action action) {
        return add(text, "", std::move(action), true, on, colour);
    }
    MenuBuilder& header(const i18n::Text& text) {
        menu.addSectionHeader(i18n::tr(text));
        return *this;
    }
    MenuBuilder& line() {
        menu.addSeparator();
        return *this;
    }
    MenuBuilder& column() {
        menu.addColumnBreak();
        return *this;
    }
    MenuBuilder& sub(const i18n::Text& text, const Fill& fill, bool enabled = true) {
        MenuBuilder inner;
        inner.actions_ = actions_;
        fill(inner);
        menu.addSubMenu(i18n::tr(text), std::move(inner.menu), enabled && inner.menu.getNumItems() > 0);
        return *this;
    }
    /** O menu fica com a cor do objeto de que ele fala. */
    MenuBuilder& tint(juce::Colour colour) {
        tint_ = colour;
        return *this;
    }
    /** Abre junto de `target`, ou no mouse. Um botão de ícone fica aceso enquanto o menu dele está aberto. */
    void show(juce::Component* target = nullptr, std::function<void(int)> done = {}) {
        const juce::PopupMenu::Options options;
        if (target == nullptr) return open(options.withMousePosition(), juce::Desktop::getMousePosition(), std::move(done));
        if (auto* button = dynamic_cast<juce::Button*>(target); button != nullptr && button->getProperties().contains("flat")) {
            button->getProperties().set("open", true);
            button->repaint();
            done = [safe = juce::Component::SafePointer<juce::Component>(button), done = std::move(done)](int result) {
                if (safe != nullptr) {
                    safe->getProperties().remove("open");
                    safe->repaint();
                }
                if (done) done(result);
            };
        }
        open(options.withTargetComponent(target), target->localPointToGlobal(juce::Point<int>(-1, target->getHeight())), std::move(done));
    }

    /** Abre com o canto de cima num ponto de `owner`. */
    void showAt(juce::Component& owner, juce::Point<int> corner, std::function<void(int)> done = {}) {
        open(juce::PopupMenu::Options().withTargetComponent(owner), owner.localPointToGlobal(corner), std::move(done));
    }
    /** Abre embaixo de um pedaço desenhado de `owner`. */
    void showUnder(juce::Component& owner, juce::Rectangle<int> area, std::function<void(int)> done = {}) {
        auto options = juce::PopupMenu::Options().withTargetComponent(owner).withTargetScreenArea(owner.localAreaToGlobal(area));
        if (marked_ > 0) options = options.withInitiallySelectedItem(marked_);
        open(options, owner.localPointToGlobal(area.getBottomLeft()), std::move(done));
    }

    juce::PopupMenu menu;

private:
    void open(const juce::PopupMenu::Options& options, juce::Point<int> corner, std::function<void(int)> done) {
        theme::menuSpot() = corner;
        menu.showMenuAsync(options, dressed(std::move(done))); // a janela do menu é criada aqui mesmo
        theme::menuSpot().reset();
    }
    std::function<void(int)> dressed(std::function<void(int)> done) const {
        auto& now = theme::menuTint();
        now.colour = tint_;
        return [turn = ++now.turn, done = std::move(done)](int result) {
            if (theme::menuTint().turn == turn) theme::menuTint().colour = {};
            if (done) done(result);
        };
    }
    /** Um item que muda a escolha e deixa o menu aberto. */
    struct Stay final : juce::PopupMenu::CustomComponent {
        Stay(juce::String name, std::function<bool()> now, Action act, bool works)
            : CustomComponent(false), text(std::move(name)), on(std::move(now)), action(std::move(act)), enabled(works) {}
        void getIdealSize(int& width, int& height) override {
            height = 0;
            getLookAndFeel().getIdealPopupMenuItemSizeWithOptions(text, false, 0, width, height, juce::PopupMenu::Options());
        }
        void paint(juce::Graphics& g) override {
            juce::PopupMenu::Item item(text);
            item.colour = theme::radioItem;
            item.isTicked = on();
            item.isEnabled = enabled;
            getLookAndFeel().drawPopupMenuItemWithOptions(g, getLocalBounds().expanded(2, 0), enabled && isItemHighlighted(), item, juce::PopupMenu::Options());
        }
        void mouseUp(const juce::MouseEvent& e) override {
            if (!enabled || !getLocalBounds().contains(e.getPosition())) return;
            action();
            if (auto* top = getTopLevelComponent()) top->repaint(); // a bolinha sai da outra
        }
        juce::String text;
        std::function<bool()> on;
        Action action;
        bool enabled;
    };
    struct Listed final : juce::PopupMenu::CustomComponent {
        Listed(juce::String name, juce::String shown, bool chosen) : icon(std::move(name)), text(std::move(shown)), on(chosen) {}
        void getIdealSize(int& width, int& height) override {
            height = 0;
            getLookAndFeel().getIdealPopupMenuItemSizeWithOptions(text, false, 0, width, height, juce::PopupMenu::Options());
            width += 24;
        }
        void paint(juce::Graphics& g) override {
            juce::PopupMenu::Item item(text);
            item.colour = theme::pickItem;
            item.isTicked = on;
            if (isItemHighlighted()) {
                g.setColour(theme::tinted(theme::menuHot));
                g.fillRect(getLocalBounds());
            }
            getLookAndFeel().drawPopupMenuItemWithOptions(g, getLocalBounds().expanded(2, 0).withTrimmedLeft(24), isItemHighlighted(), item, juce::PopupMenu::Options());
            theme::drawIcon(g, icon, juce::Rectangle<float>(24, 24).withCentre({24, static_cast<float>(getHeight()) / 2}), isItemHighlighted() ? juce::Colours::white : theme::menuText.withAlpha(0.85f), 24);
        }
        juce::String icon, text;
        bool on;
    };
    struct Narrow final : juce::PopupMenu::CustomComponent {
        Narrow(juce::String shown, bool works) : text(std::move(shown)), enabled(works) {}
        void getIdealSize(int& width, int& height) override {
            height = 0;
            getLookAndFeel().getIdealPopupMenuItemSizeWithOptions(text, false, 0, width, height, juce::PopupMenu::Options());
            width -= 12;
        }
        void paint(juce::Graphics& g) override {
            juce::PopupMenu::Item item(text);
            item.isEnabled = enabled;
            getLookAndFeel().drawPopupMenuItemWithOptions(g, getLocalBounds().expanded(2, 0).withTrimmedLeft(-12), isItemHighlighted(), item, juce::PopupMenu::Options());
        }
        juce::String text;
        bool enabled;
    };
    struct Picture final : juce::PopupMenu::CustomComponent {
        Picture(juce::String name, bool chosen) : icon(std::move(name)), on(chosen) {}
        void getIdealSize(int& width, int& height) override {
            width = 55;
            height = 35;
        }
        void paint(juce::Graphics& g) override {
            const auto area = getLocalBounds();
            if (isItemHighlighted()) {
                g.setColour(theme::tinted(theme::menuHot));
                g.fillRect(area);
            }
            const auto ink = isItemHighlighted() ? juce::Colours::white : theme::menuText;
            g.setColour(ink);
            if (on) g.fillEllipse(juce::Rectangle<float>(4, 4).withCentre({8, static_cast<float>(area.getCentreY())}));
            theme::drawIcon(g, icon, area.withTrimmedLeft(16).toFloat(), ink, 26);
        }
        juce::String icon;
        bool on;
    };
    MenuBuilder& add(const i18n::Text& text, const char* shortcut, Action action, bool enabled, bool ticked, juce::Colour colour) {
        juce::PopupMenu::Item it(i18n::tr(text));
        it.shortcutKeyDescription = i18n::tr(juce::String::fromUTF8(shortcut));
        it.isEnabled = enabled;
        it.isTicked = ticked;
        it.colour = colour;
        if (actions_ != nullptr) {
            actions_->push_back(std::move(action));
            it.itemID = static_cast<int>(actions_->size());
        } else {
            it.itemID = ++next_;
            it.action = std::move(action);
        }
        menu.addItem(std::move(it));
        return *this;
    }
    std::vector<Action>* actions_ = nullptr;
    int next_ = 0, marked_ = 0;
    juce::Colour tint_;
};

/** Botão de barra: o esquerdo faz a ação, o direito abre o menu dele. */
class ToolButton : public juce::TextButton {
public:
    using juce::TextButton::TextButton;
    std::function<void()> onMenu;
    void mouseDown(const juce::MouseEvent& e) override {
        menu_ = e.mods.isPopupMenu() && onMenu != nullptr;
        if (menu_) onMenu();
        else juce::TextButton::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (!menu_) juce::TextButton::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!menu_) juce::TextButton::mouseUp(e);
        menu_ = false;
    }

private:
    bool menu_ = false;
};

/** Um ícone do título de uma janela: só o desenho, com a cor dele quando está aceso. */
inline void prepareTool(juce::Component& strip, ToolButton& b, const char* icon, juce::Colour colour, const juce::String& hint) {
    b.getProperties().set("icon", icon);
    b.getProperties().set("flat", true);
    b.getProperties().set("iconsize", 16.0f);
    b.getProperties().set("tint", static_cast<juce::int64>(colour.getARGB()));
    b.setTooltip(hint);
    b.setWantsKeyboardFocus(false);
    strip.addAndMakeVisible(b);
}
