// Busca de comandos (Alt+F1): acha qualquer item dos menus digitando um pedaço do nome,
// para ninguém precisar decorar onde cada função mora.
#pragma once
#include "Theme.hpp"
#include "I18n.hpp"

class CommandSearch final : public juce::Component, private juce::ListBoxModel, private juce::KeyListener {
public:
    struct Command {
        juce::String title, group, shortcut;
        std::function<void()> run;
    };

    CommandSearch() {
        editor_.setTextToShowWhenEmpty(theme::utf8("O que você quer fazer?  Ex.: exportar, reverb, 3/4"), theme::muted);
        editor_.setFont(theme::font(15.4f));
        editor_.setJustification(juce::Justification::centredLeft);
        editor_.onTextChange = [this] { filter(); };
        editor_.onReturnKey = [this] { choose(list_.getSelectedRow()); };
        editor_.onEscapeKey = [this] { close(); };
        editor_.addKeyListener(this);
        list_.setModel(this);
        list_.setRowHeight(30);
        list_.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(editor_);
        addAndMakeVisible(list_);
    }

    std::function<void()> onClosed;

    void open(std::vector<Command> commands) {
        all_ = std::move(commands);
        editor_.setText({}, false);
        filter();
        setVisible(true);
        toFront(false);
        if (isShowing()) editor_.grabKeyboardFocus();
    }
    void close() {
        if (!isVisible()) return;
        setVisible(false);
        if (onClosed) onClosed();
    }

    juce::TextEditor& editor() { return editor_; }
    int matches() const { return static_cast<int>(found_.size()); }
    juce::String match(int row) const { return all_[found_[static_cast<size_t>(row)]].title; }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(1);
        g.setColour(theme::panel);
        g.fillRoundedRectangle(area, 8);
        g.setColour(theme::accent);
        g.drawRoundedRectangle(area, 8, 1.5f);
        if (found_.empty()) {
            g.setColour(theme::muted);
            g.setFont(theme::font(12.6f));
            theme::drawText(g, i18n::tr(theme::utf8("Nada com esse nome.")), list_.getBounds().withHeight(40), juce::Justification::centred);
        }
    }
    void resized() override {
        auto area = getLocalBounds().reduced(10);
        editor_.setBounds(area.removeFromTop(34));
        area.removeFromTop(8);
        list_.setBounds(area);
    }

    /** Minúsculas e sem acentos: "opcoes" acha "Opções". */
    static juce::String plain(const juce::String& text) {
        // as maiúsculas acentuadas vêm na lista: converter caixa depende do idioma do sistema
        const char* const from[] = {"á", "à", "â", "ã", "é", "ê", "í", "ó", "ô", "õ", "ú", "ç",
                                    "Á", "À", "Â", "Ã", "É", "Ê", "Í", "Ó", "Ô", "Õ", "Ú", "Ç"};
        const char* const to[] = {"a", "a", "a", "a", "e", "e", "i", "o", "o", "o", "u", "c"};
        auto out = text;
        for (int i = 0; i < 24; ++i) out = out.replace(theme::utf8(from[i]), to[i % 12]);
        return out.toLowerCase();
    }

private:
    void filter() {
        const auto words = juce::StringArray::fromTokens(plain(editor_.getText()), " ", {});
        found_.clear();
        for (size_t i = 0; i < all_.size(); ++i) {
            const auto text = plain(all_[i].group + " " + all_[i].title);
            bool ok = true;
            for (const auto& word : words) ok = ok && (word.isEmpty() || text.contains(word));
            if (ok) found_.push_back(i);
        }
        list_.updateContent();
        list_.selectRow(0);
        repaint();
    }
    void choose(int row) {
        if (row < 0 || row >= matches()) return;
        const auto run = all_[found_[static_cast<size_t>(row)]].run;
        close(); // antes de rodar: o comando pode abrir outra janela
        if (run) run();
    }

    int getNumRows() override { return matches(); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
        if (row < 0 || row >= matches()) return;
        const auto& c = all_[found_[static_cast<size_t>(row)]];
        if (selected) {
            g.setColour(theme::accent.withAlpha(0.22f));
            g.fillRoundedRectangle(0, 1, static_cast<float>(width), static_cast<float>(height - 2), 5);
        }
        g.setColour(theme::text);
        g.setFont(theme::font(12.6f));
        theme::drawText(g, i18n::tr(c.title), 10, 0, width - 200, height, juce::Justification::centredLeft);
        g.setColour(theme::muted);
        g.setFont(theme::font(11.2f));
        theme::drawText(g, i18n::tr(c.shortcut.isEmpty() ? c.group : c.group + "   " + c.shortcut), width - 190, 0, 180, height,
                   juce::Justification::centredRight);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { choose(row); }

    using juce::Component::keyPressed;
    bool keyPressed(const juce::KeyPress& key, juce::Component*) override {
        const int move = key.isKeyCode(juce::KeyPress::downKey) ? 1 : key.isKeyCode(juce::KeyPress::upKey) ? -1 : 0;
        if (move == 0 || matches() == 0) return false;
        list_.selectRow(juce::jlimit(0, matches() - 1, list_.getSelectedRow() + move));
        return true;
    }

    juce::TextEditor editor_;
    juce::ListBox list_;
    std::vector<Command> all_;
    std::vector<size_t> found_;
};
