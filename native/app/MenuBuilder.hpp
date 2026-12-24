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

    MenuBuilder& item(const juce::String& text, const char* shortcut, Action action, bool enabled = true) {
        return add(text, shortcut, std::move(action), enabled, false, {});
    }
    MenuBuilder& item(const juce::String& text, Action action, bool enabled = true) { return item(text, "", std::move(action), enabled); }
    /** Liga e desliga: o visto fica apagado quando está desligado. */
    MenuBuilder& tick(const juce::String& text, const char* shortcut, bool on, Action action, bool enabled = true) {
        return add(text, shortcut, std::move(action), enabled, on, theme::tickItem);
    }
    MenuBuilder& tick(const juce::String& text, bool on, Action action, bool enabled = true) { return tick(text, "", on, std::move(action), enabled); }
    /** Uma entre várias. */
    MenuBuilder& radio(const juce::String& text, bool on, Action action, bool enabled = true) {
        return add(text, "", std::move(action), enabled, on, theme::radioItem);
    }
    /** Item com um quadradinho de cor (canais, pistas, patterns). */
    MenuBuilder& swatch(const juce::String& text, juce::Colour colour, bool on, Action action) {
        return add(text, "", std::move(action), true, on, colour);
    }
    MenuBuilder& header(const juce::String& text) {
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
    MenuBuilder& sub(const juce::String& text, const Fill& fill, bool enabled = true) {
        MenuBuilder inner;
        inner.actions_ = actions_;
        fill(inner);
        menu.addSubMenu(i18n::tr(text), std::move(inner.menu), enabled && inner.menu.getNumItems() > 0);
        return *this;
    }
    /** Abre junto de `target`, ou no mouse. */
    void show(juce::Component* target = nullptr, std::function<void(int)> done = {}) {
        auto options = juce::PopupMenu::Options();
        options = target != nullptr ? options.withTargetComponent(target) : options.withMousePosition();
        menu.showMenuAsync(options, std::move(done));
    }

    juce::PopupMenu menu;

private:
    MenuBuilder& add(const juce::String& text, const char* shortcut, Action action, bool enabled, bool ticked, juce::Colour colour) {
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
    int next_ = 0;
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
