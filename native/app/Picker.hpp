// Os seletores que cobrem a janela inteira (F8: plugins; Ctrl+F8: patterns e canais). Digitar filtra,
// um clique escolhe, Enter escolhe o primeiro e Esc fecha.
#pragma once
#include "Look.hpp"
#include <functional>

class Picker final : public juce::Component, public juce::TooltipClient {
public:
    struct Item {
        juce::String name, group;
        std::function<void()> pick;
        std::function<void(juce::Graphics&, juce::Rectangle<float>)> draw; // o miolo do cartão
        juce::Point<int> size{92, 46};
        bool current = false;
    };
    struct Side {
        juce::String title;
        std::vector<Item> items;
        juce::StringArray groups;
    };
    std::function<void()> onClosed;

    Picker() {
        setWantsKeyboardFocus(true);
        setVisible(false);
    }
    void open(Side left, Side right) {
        sides_ = {std::move(left), std::move(right)};
        group_ = typed_ = {};
        scroll_ = {};
        hover_ = nullptr;
        arrange();
        setVisible(true);
        toFront(false);
        if (isShowing()) grabKeyboardFocus();
    }
    void close() {
        if (!isVisible()) return;
        setVisible(false);
        if (onClosed) onClosed();
    }
    juce::String getTooltip() override { return hover_ != nullptr ? hover_->name : juce::String(); }
    /** Quantos cartões estão à vista em cada lado (usado nos testes). */
    int shown(int side) const { return static_cast<int>(places_[static_cast<size_t>(side)].size()); }

    void resized() override { arrange(); }
    void paint(juce::Graphics& g) override {
        const auto h = static_cast<float>(getHeight());
        juce::ColourGradient back(juce::Colour(0xff0b1013), 0, 0, juce::Colour(0xff1f1e23), 0, h, false);
        back.addColour(0.06, juce::Colour(0xff1a242a));
        back.addColour(0.5, juce::Colour(0xff1d232b));
        g.setGradientFill(back);
        g.fillAll();
        const int half = getWidth() / 2;
        g.setFont(theme::narrow(23.8f));
        g.setColour(juce::Colours::white.withAlpha(0.6f));
        for (int s = 0; s < 2; ++s) theme::drawText(g, i18n::tr(sides_[static_cast<size_t>(s)].title), s * half, 20, half, 34, juce::Justification::centred);
        const juce::Rectangle<float> glass(static_cast<float>(half) - 22, 16, 44, 44);
        theme::drawIcon(g, "search", glass, juce::Colours::white.withAlpha(typed_.isEmpty() ? 0.22f : 0.8f), 40);
        if (typed_.isNotEmpty()) {
            g.setColour(juce::Colours::white);
            g.setFont(theme::narrow(20));
            theme::drawText(g, typed_, half - 200, 58, 400, 26, juce::Justification::centred);
        }
        for (size_t s = 0; s < 2; ++s) {
            g.saveState();
            g.reduceClipRegion(static_cast<int>(s) * half, kTop, half, getHeight() - kTop - kBottom);
            for (const auto& [item, area] : places_[s]) paintCard(g, *item, area.translated(0, -scroll_[s]));
            g.restoreState();
        }
        for (const auto& w : words_) {
            const bool on = w.group == group_;
            g.setFont(theme::narrow(on ? 26.0f : 18.0f));
            g.setColour(juce::Colours::white.withAlpha(on ? 1.0f : overWord_ == w.group ? 0.75f : 0.38f));
            theme::drawText(g, w.group.isEmpty() ? i18n::tr("Tudo") : i18n::tr(w.group), w.area, juce::Justification::centred);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {
        const auto* before = hover_;
        const auto wordBefore = overWord_;
        hover_ = at(e.getPosition());
        overWord_ = "?";
        for (const auto& w : words_)
            if (w.area.contains(e.getPosition())) overWord_ = w.group;
        if (before != hover_ || wordBefore != overWord_) repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        for (const auto& w : words_)
            if (w.area.contains(e.getPosition())) {
                group_ = w.group;
                arrange();
                repaint();
                return;
            }
        if (const auto* item = at(e.getPosition())) choose(*item);
        else if (!e.mouseWasDraggedSinceMouseDown()) close();
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const auto s = static_cast<size_t>(e.x < getWidth() / 2 ? 0 : 1);
        const int room = getHeight() - kTop - kBottom;
        scroll_[s] = juce::jlimit(0, juce::jmax(0, tall_[s] - room), scroll_[s] - juce::roundToInt(wheel.deltaY * 220));
        repaint();
    }
    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            if (typed_.isEmpty()) close();
            else filter({});
            return true;
        }
        if (key == juce::KeyPress::returnKey) {
            for (const auto& side : places_)
                if (!side.empty()) {
                    choose(*side.front().first);
                    break;
                }
            return true;
        }
        if (key == juce::KeyPress::backspaceKey) {
            filter(typed_.dropLastCharacters(1));
            return true;
        }
        if (const auto c = key.getTextCharacter(); c >= 32 && !key.getModifiers().isCtrlDown() && !key.getModifiers().isAltDown()) {
            filter(typed_ + juce::String::charToString(c));
            return true;
        }
        close(); // qualquer outro atalho fecha e segue o caminho dele
        return false;
    }

private:
    static constexpr int kTop = 92, kBottom = 70;
    using Place = std::pair<const Item*, juce::Rectangle<int>>;
    struct Word {
        juce::String group;
        juce::Rectangle<int> area;
    };

    void filter(const juce::String& text) {
        typed_ = text;
        scroll_ = {};
        arrange();
        repaint();
    }
    void choose(const Item& item) {
        const auto pick = item.pick; // fechar solta os itens
        close();
        if (pick) pick();
    }
    const Item* at(juce::Point<int> p) const {
        if (p.y < kTop || p.y > getHeight() - kBottom) return nullptr;
        for (size_t s = 0; s < 2; ++s)
            for (const auto& [item, area] : places_[s])
                if (area.translated(0, -scroll_[s]).contains(p)) return item;
        return nullptr;
    }
    /** Os cartões em fileiras espalhadas, no meio da altura quando cabem. */
    void arrange() {
        const int half = getWidth() / 2, room = getHeight() - kTop - kBottom;
        for (size_t s = 0; s < 2; ++s) {
            auto& places = places_[s];
            places.clear();
            std::vector<std::vector<Place>> rows(1);
            int x = 0;
            const int width = half - 72;
            for (const auto& item : sides_[s].items) {
                if (typed_.isNotEmpty() && !i18n::tr(item.name).containsIgnoreCase(typed_)) continue;
                if (group_.isNotEmpty() && item.group != group_) continue;
                if (x > 0 && x + item.size.x > width) {
                    rows.emplace_back();
                    x = 0;
                }
                rows.back().push_back({&item, {0, 0, item.size.x, item.size.y}});
                x += item.size.x + 22;
            }
            int height = 0;
            for (const auto& row : rows)
                if (!row.empty()) height += row.front().second.getHeight() + 22;
            tall_[s] = height;
            int y = kTop + juce::jmax(0, (room - height) / 2);
            for (auto& row : rows) {
                if (row.empty()) continue;
                int used = 0;
                for (const auto& p : row) used += p.second.getWidth();
                const bool full = &row != &rows.back() && row.size() > 1;
                const int gap = full ? (width - used) / static_cast<int>(row.size() - 1) : 22;
                int left = static_cast<int>(s) * half + 36 + (full ? 0 : (width - used - gap * static_cast<int>(row.size() - 1)) / 2);
                for (auto& [item, area] : row) {
                    places.push_back({item, area.withPosition(left, y)});
                    left += area.getWidth() + gap;
                }
                y += row.front().second.getHeight() + 22;
            }
        }
        // as categorias no pé: as da esquerda, "Tudo" no meio, as da direita
        words_.clear();
        const auto wide = [](const juce::String& t) { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::narrow(18.2f), i18n::tr(t))) + 22; };
        const int y = getHeight() - 50;
        const auto lay = [&](const juce::StringArray& groups, int from, int to) {
            int used = 0;
            for (const auto& name : groups) used += wide(name);
            const int gap = groups.isEmpty() ? 0 : juce::jlimit(0, 26, (to - from - used) / groups.size());
            int x = from + juce::jmax(0, (to - from - used - gap * groups.size()) / 2);
            for (const auto& name : groups) {
                words_.push_back({name, {x, y, wide(name), 30}});
                x += wide(name) + gap;
            }
        };
        lay(sides_[0].groups, 12, half - 46);
        words_.push_back({{}, {half - 44, y - 2, 88, 34}});
        lay(sides_[1].groups, half + 46, getWidth() - 12);
    }
    void paintCard(juce::Graphics& g, const Item& item, juce::Rectangle<int> area) const {
        const auto r = area.toFloat();
        const bool over = hover_ == &item;
        g.setGradientFill({juce::Colour(over ? 0xff56626a : 0xff3b454b), 0, r.getY(), juce::Colour(over ? 0xff3b464c : 0xff2a3237), 0, r.getBottom(), false});
        g.fillRoundedRectangle(r, 2);
        g.setColour(juce::Colour(over ? 0xffb9c6cd : 0xff4e5a61));
        g.drawRoundedRectangle(r.reduced(0.5f), 2, 1);
        g.setColour(juce::Colours::black.withAlpha(0.22f));
        g.fillRect(area.withHeight(14).reduced(1, 1));
        if (item.draw) item.draw(g, r.withTrimmedTop(15).reduced(3, 2));
        g.setColour(theme::text.withAlpha(over ? 1.0f : 0.88f));
        g.setFont(theme::font(9.8f));
        theme::drawText(g, i18n::tr(item.name), area.withHeight(14).reduced(4, 0), juce::Justification::centredLeft, true);
        if (!item.current) return;
        juce::Path arrow;
        arrow.addTriangle(r.getX() - 1, r.getCentreY() - 6, r.getX() + 7, r.getCentreY(), r.getX() - 1, r.getCentreY() + 6);
        g.setColour(theme::selected);
        g.fillPath(arrow);
    }

    std::array<Side, 2> sides_;
    std::array<std::vector<Place>, 2> places_;
    std::array<int, 2> scroll_{}, tall_{};
    std::vector<Word> words_;
    juce::String group_, typed_, overWord_{"?"};
    const Item* hover_ = nullptr;
};
