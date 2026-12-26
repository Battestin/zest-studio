// A janela de escolher um símbolo: todos de uma vez, em colunas com título, e o de agora já aceso.
#pragma once
#include "Look.hpp"
#include "Symbols.hpp"
#include <functional>
#include <memory>

class SymbolPicker final : public juce::PopupMenu::CustomComponent, public juce::TooltipClient {
public:
    using Done = std::function<void(const juce::String&)>;
    static constexpr int kCell = 44, kHead = 16, kWidth = symbols::kColumns * kCell, kHeight = kHead + symbols::kRows * kCell;

    /** Os símbolos nos seus lugares. */
    struct Sheet {
        struct Head {
            juce::Rectangle<int> area;
            const char* title;
        };
        struct Cell {
            juce::Rectangle<int> area;
            const symbols::Symbol* symbol;
        };
        std::vector<Head> heads;
        std::vector<Cell> cells;
        int lit = -1;
        Done done;

        Sheet(const juce::String& now, Done give) : done(std::move(give)) {
            std::array<int, symbols::kColumns> below{};
            for (const auto& group : symbols::all()) {
                int& y = below[static_cast<size_t>(group.column)];
                heads.push_back({{group.column * kCell, y, kCell, kHead}, group.title});
                y += kHead;
                for (const auto& one : group.list) {
                    if (now == one.id) lit = static_cast<int>(cells.size());
                    cells.push_back({{group.column * kCell, y, kCell, kCell}, &one});
                    y += kCell;
                }
            }
        }
        int at(juce::Point<int> p) const {
            for (size_t i = 0; i < cells.size(); ++i)
                if (cells[i].area.contains(p)) return static_cast<int>(i);
            return -1;
        }
        juce::Rectangle<int> areaOf(const juce::String& id) const {
            for (const auto& cell : cells)
                if (id == cell.symbol->id) return cell.area;
            return {};
        }
        void paint(juce::Graphics& g) const;
    };

    /** Um pedaço da folha: o JUCE não aceita um item de menu com mais de 600 de altura, então ela vai em duas partes. */
    SymbolPicker(std::shared_ptr<Sheet> sheet, int top, int height) : juce::PopupMenu::CustomComponent(false), sheet_(std::move(sheet)), top_(top) {
        setSize(kWidth, height);
    }
    /** Abre com o canto de cima em `corner` (na tela). `done` recebe o nome curto do símbolo; vazio: nenhum. */
    static void show(juce::Point<int> corner, juce::Component* near, const juce::String& now, Done done, std::function<void()> closed = {}) {
        const auto sheet = std::make_shared<Sheet>(now, std::move(done));
        juce::PopupMenu menu;
        const int half = kHeight / 2;
        menu.addCustomItem(1, std::make_unique<SymbolPicker>(sheet, 0, half), nullptr, "symbols");
        menu.addCustomItem(2, std::make_unique<SymbolPicker>(sheet, half, kHeight - half), nullptr, "symbols");
        theme::menuSpot() = corner;
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({corner.x, corner.y, 1, 1}).withDeletionCheck(*near), [closed = std::move(closed)](int) { if (closed) closed(); });
        theme::menuSpot().reset();
    }

    void getIdealSize(int& width, int& height) override { width = getWidth(), height = getHeight(); }
    void paint(juce::Graphics& g) override {
        g.setOrigin(0, -top_);
        sheet_->paint(g);
    }
    void mouseMove(const juce::MouseEvent& e) override { light(e); }
    void mouseDrag(const juce::MouseEvent& e) override { light(e); }
    void mouseUp(const juce::MouseEvent& e) override {
        const int index = sheet_->at(e.getPosition().translated(0, top_));
        if (index < 0) return;
        if (sheet_->done) sheet_->done(sheet_->cells[static_cast<size_t>(index)].symbol->id);
        triggerMenuItem();
    }
    juce::String getTooltip() override { return sheet_->lit < 0 ? juce::String() : i18n::tr(juce::String::fromUTF8(sheet_->cells[static_cast<size_t>(sheet_->lit)].symbol->name)); }

private:
    void light(const juce::MouseEvent& e) {
        const int index = sheet_->at(e.getPosition().translated(0, top_));
        if (index < 0 || index == sheet_->lit) return;
        sheet_->lit = index;
        if (auto* menu = getTopLevelComponent()) menu->repaint();
    }
    std::shared_ptr<Sheet> sheet_;
    int top_;
};

inline void SymbolPicker::Sheet::paint(juce::Graphics& g) const {
    const juce::Colour ground(0xff20262a), ink(0xffc5cace);
    g.fillAll(ground);
    g.setColour(juce::Colour(0xff666c70));
    g.fillRect(0, 0, kWidth, kHead);
    for (const auto& head : heads) g.fillRect(head.area);
    g.setColour(juce::Colour(0xffa3a9ad));
    for (const auto& head : heads)
        theme::drawWords(g, theme::font(9.8f).withHorizontalScale(0.9f), i18n::tr(juce::String::fromUTF8(head.title)), static_cast<float>(head.area.getX() + 3), head.area.getY() + 11);
    for (size_t i = 0; i < cells.size(); ++i) {
        const auto& cell = cells[i];
        if (!g.clipRegionIntersects(cell.area)) continue;
        const bool on = static_cast<int>(i) == lit;
        if (on) {
            g.setColour(ink);
            g.fillRect(cell.area);
        }
        const auto area = cell.area.reduced(4).toFloat();
        const juce::String id(cell.symbol->id);
        g.setColour(on ? ground : ink);
        if (id.isNotEmpty()) theme::drawIcon(g, id, area, on ? ground : ink, 36);
        else g.fillPath(symbols::draw(*cell.symbol).fill, juce::AffineTransform::translation(area.getX(), area.getY()));
    }
}
