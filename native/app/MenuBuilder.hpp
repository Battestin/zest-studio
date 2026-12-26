// Monta menus com o mesmo desenho em todo o app: títulos de seção, visto apagado nos itens de
// ligar/desligar, bolinha nos de escolha única, colunas e submenus.
#pragma once
#include "I18n.hpp"
#include "Keys.hpp"
#include "Look.hpp"
#include <functional>
#include <memory>
#include <optional>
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
    /** A ação mais comum do menu: ele já abre com ela apontada. */
    MenuBuilder& lead(const i18n::Text& text, const char* shortcut, Action action) {
        return pick(text, true, shortcut, std::move(action));
    }
    /** Um item que agora não faz nada, só para o menu ter sempre a mesma forma. */
    MenuBuilder& off(const i18n::Text& text) { return add(text, "", {}, false, false, {}); }
    /** Itens que só aparecem em alguns casos. */
    template <class Fill> MenuBuilder& when(bool on, Fill fill) {
        if (on) fill(*this);
        return *this;
    }
    /** Liga e desliga: o visto fica apagado quando está desligado. */
    MenuBuilder& tick(const i18n::Text& text, const char* shortcut, bool on, Action action, bool enabled = true) {
        return add(text, shortcut, std::move(action), enabled, on, theme::tickItem);
    }
    MenuBuilder& tick(const i18n::Text& text, bool on, Action action, bool enabled = true) { return tick(text, "", on, std::move(action), enabled); }
    /** Só o escolhido tem o visto; os outros não mostram nada. */
    MenuBuilder& marked(const i18n::Text& text, bool on, Action action, bool enabled = true) { return add(text, "", std::move(action), enabled, on, {}); }
    /** Uma entre várias. */
    MenuBuilder& radio(const i18n::Text& text, bool on, Action action, bool enabled = true) {
        return add(text, "", std::move(action), enabled, on, aim_ ? theme::aimItem : theme::radioItem);
    }
    /** O menu abre com a bolinha escolhida já apontada; `false` tira isso. */
    MenuBuilder& aim(bool on) {
        aim_ = on;
        return *this;
    }
    /** Uma entre várias numa lista sem bolinhas: a de agora fica em negrito e, com `showUnder`, já abre acesa. */
    MenuBuilder& pick(const i18n::Text& text, bool on, const char* shortcut, Action action, bool enabled = true) {
        add(text, shortcut, std::move(action), enabled, on, theme::pickItem);
        theme::MenuKeys::get().lead(i18n::tr(text), on);
        if (on) marked_ = next_;
        return *this;
    }
    /** Uma entre várias, sem fechar o menu: `now` diz se é a escolhida. */
    MenuBuilder& stay(const i18n::Text& text, std::function<bool()> now, Action action, bool enabled = true) {
        juce::PopupMenu::Item it(shown(text));
        it.itemID = ++next_;
        it.isEnabled = enabled;
        it.customComponent = new Stay(it.text, std::move(now), std::move(action), enabled);
        menu.addItem(std::move(it));
        return *this;
    }
    /** Uma entre várias, com um desenho pequeno antes do nome. */
    MenuBuilder& listed(const juce::String& icon, const i18n::Text& text, bool on, Action action) {
        juce::PopupMenu::Item it(shown(text));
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
        juce::PopupMenu::Item it(shown(text));
        it.itemID = ++next_;
        it.isTicked = on;
        it.isEnabled = enabled;
        it.action = std::move(action);
        it.customComponent = new Narrow(i18n::tr(text), enabled);
        if (on) marked_ = next_;
        menu.addItem(std::move(it));
        return *this;
    }
    /** Um cartão: o nome maior, o que ele é em até três linhas e um símbolo à direita. */
    MenuBuilder& card(const juce::String& symbol, const i18n::Text& text, const i18n::Text& about, bool on, Action action) {
        const auto name = i18n::tr(text);
        add(text, "", std::move(action), true, on, {}, new Card(symbol, name, i18n::tr(about)));
        theme::MenuKeys::get().lead(name, on);
        return *this;
    }
    /** Uma entre várias, com um desenho grande no lugar do nome. */
    MenuBuilder& picture(const juce::String& icon, const i18n::Text& text, bool on, Action action) {
        juce::PopupMenu::Item it(shown(text));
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
        inner.place_ = place_;
        inner.usual_ = usual_;
        fill(inner);
        menu.addSubMenu(shown(text), std::move(inner.menu), enabled && inner.menu.getNumItems() > 0);
        return *this;
    }
    /** Os atalhos são os desta janela: aparecem com as trocas que a pessoa fez. */
    MenuBuilder& keysOf(keys::Place place) {
        place_ = place;
        return *this;
    }
    /** Mostra os atalhos de fábrica, sem traduzir (é como a lista de atalhos lê os menus). */
    MenuBuilder& usualKeys() {
        usual_ = true;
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
        open(options, owner.localPointToGlobal(area.getBottomLeft()), std::move(done));
    }
    /** A lista de um campo: da largura dele, com a borda de cima sobre a de baixo do campo, e a escolha de agora já apontada. */
    void showList(juce::Component& field, std::function<void(int)> done) {
        auto options = juce::PopupMenu::Options().withTargetComponent(field).withTargetScreenArea(field.getScreenBounds().withTrimmedBottom(1)).withMinimumWidth(field.getWidth());
        if (marked_ > 0) options = options.withInitiallySelectedItem(marked_);
        menu.showMenuAsync(options, std::move(done));
    }

    juce::PopupMenu menu;

private:
    void open(juce::PopupMenu::Options options, juce::Point<int> corner, std::function<void(int)> done) {
        if (marked_ > 0) options = options.withInitiallySelectedItem(marked_); // a escolha de agora já abre apontada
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
    /** Um visto ou uma bolinha. O botão esquerdo escolhe e fecha; o direito escolhe e deixa o menu aberto. */
    struct Choice;
    using Run = std::vector<Choice*>;
    struct Choice final : juce::PopupMenu::CustomComponent, theme::MenuChoice, private juce::Timer {
        Choice(const juce::PopupMenu::Item& shown, Action act, std::shared_ptr<Run> others)
            : CustomComponent(false), item(shown), action(std::move(act)), run(std::move(others)), born(juce::Time::getMillisecondCounter()) {
            run->push_back(this);
            setEnabled(item.isEnabled);
            // menu aberto com o botão apertado: soltar em cima do item também escolhe
            if (juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()) startTimerHz(30);
        }
        ~Choice() override { run->erase(std::remove(run->begin(), run->end(), this), run->end()); }
        void getIdealSize(int& width, int& height) override {
            height = 0;
            const auto keys = item.shortcutKeyDescription;
            getLookAndFeel().getIdealPopupMenuItemSizeWithOptions(keys.isEmpty() ? item.text : item.text + "   " + keys, false, 0, width, height, juce::PopupMenu::Options());
        }
        void paint(juce::Graphics& g) override {
            getLookAndFeel().drawPopupMenuItemWithOptions(g, getLocalBounds().expanded(2, 0), item.isEnabled && isItemHighlighted(), item, juce::PopupMenu::Options());
        }
        void mouseUp(const juce::MouseEvent& e) override {
            if (!item.isEnabled || !getLocalBounds().contains(e.getPosition())) return;
            if (!e.mods.isRightButtonDown()) return press();
            if (item.colour != theme::tickItem)
                for (auto* other : *run) other->mark(other == this);
            else mark(!item.isTicked);
            if (const auto act = action) act(); // uma cópia: a ação pode fechar o menu
        }
        bool keyPressed(const juce::KeyPress& key) override {
            if (!item.isEnabled || (key != juce::KeyPress::returnKey && key != juce::KeyPress::spaceKey)) return false;
            press();
            return true;
        }
        void press() override { triggerMenuItem(); }
        void mark(bool on) {
            item.isTicked = on;
            repaint();
        }
        void timerCallback() override {
            if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;
            stopTimer();
            if (item.isEnabled && isShowing() && isItemHighlighted() && juce::Time::getMillisecondCounter() > born + 250 && getScreenBounds().contains(juce::Desktop::getMousePosition())) press();
        }
        juce::PopupMenu::Item item;
        Action action;
        std::shared_ptr<Run> run;
        juce::uint32 born;
    };
    /** Um item que muda a escolha e deixa o menu aberto. */
    struct Stay final : juce::PopupMenu::CustomComponent, theme::MenuChoice {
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
            if (enabled && getLocalBounds().contains(e.getPosition())) press();
        }
        bool keyPressed(const juce::KeyPress& key) override {
            if (!enabled || (key != juce::KeyPress::returnKey && key != juce::KeyPress::spaceKey)) return false;
            press();
            return true;
        }
        void press() override {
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
    struct Card final : juce::PopupMenu::CustomComponent {
        Card(juce::String symbol, juce::String name, juce::String description) : icon(std::move(symbol)), title(std::move(name)), about(std::move(description)) {}
        void getIdealSize(int& width, int& height) override { width = 284, height = 76; }
        void paint(juce::Graphics& g) override {
            const bool hot = isItemHighlighted();
            if (hot) {
                g.setColour(theme::tinted(theme::menuHot));
                g.fillAll();
            }
            const float x = hot ? 17.6f : 16;
            theme::drawIcon(g, icon, juce::Rectangle<float>(45, 45).withCentre({246, 36.5f}), juce::Colour(hot ? 0xff808d96 : 0xff9aa2a5), 45);
            g.setColour(hot ? juce::Colour(0xffe8f6fb) : juce::Colours::black);
            theme::drawWords(g, theme::font(14).withHorizontalScale(0.962f), title, x, 18);
            const auto face = theme::font(11.2f).withHorizontalScale(0.82f);
            g.setColour(hot ? juce::Colour(0xffe8f6fb) : theme::menuText);
            g.setFont(face);
            juce::String line;
            int y = 35;
            for (auto& word : juce::StringArray::fromTokens(about, " ", {})) {
                const auto longer = line.isEmpty() ? word : line + " " + word;
                if (juce::GlyphArrangement::getStringWidth(face, longer) <= 182) {
                    line = longer;
                    continue;
                }
                theme::drawWords(g, face, line, x, y);
                line = word, y += 14;
            }
            theme::drawWords(g, face, line, x, y);
        }
        juce::String icon, title, about;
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
    MenuBuilder& add(const i18n::Text& text, const char* shortcut, Action action, bool enabled, bool ticked, juce::Colour colour, juce::PopupMenu::CustomComponent* own = nullptr) {
        juce::PopupMenu::Item it(shown(text));
        it.customComponent = own;
        const auto keys = juce::String::fromUTF8(shortcut);
        it.shortcutKeyDescription = usual_ ? keys : i18n::tr(place_ ? keys::shown(*place_, keys) : keys);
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
        if (colour == theme::radioItem || colour == theme::aimItem || colour == theme::tickItem) {
            // vistos e bolinhas: o botão direito muda sem fechar o menu
            if (colour == theme::tickItem || run_ == nullptr || runEnd_ != menu.getNumItems()) run_ = std::make_shared<Run>();
            const auto& act = actions_ != nullptr ? actions_->back() : it.action;
            it.customComponent = new Choice(it, act, run_);
            if (ticked && colour == theme::aimItem) it.customComponent->getProperties().set("lead", true);
            runEnd_ = menu.getNumItems() + 1;
        }
        menu.addItem(std::move(it));
        return *this;
    }
    static juce::String shown(const i18n::Text& text) {
        const auto name = i18n::tr(text);
        theme::MenuKeys::get().note(name, i18n::known(text.value) ? i18n::english(text.value) : juce::String());
        theme::MenuKeys::get().lead(name, false);
        return name;
    }
    std::shared_ptr<Run> run_; // as bolinhas seguidas: só uma fica acesa
    int runEnd_ = 0;
    std::optional<keys::Place> place_; // de que janela são os atalhos
    bool usual_ = false;
    std::vector<Action>* actions_ = nullptr;
    int next_ = 0, marked_ = 0;
    bool aim_ = true;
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
