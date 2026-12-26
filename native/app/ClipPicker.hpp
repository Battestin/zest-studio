// O seletor da Playlist: a lista dos patterns, dos áudios ou das automações que dá para pôr nela. Um clique escolhe o que o
// próximo clique na grade põe; arrastar leva o conteúdo direto para lá.
#pragma once
#include <functional>
#include "Arrange.hpp"
#include "Theme.hpp"

class ClipPicker final : public juce::Component, public juce::TooltipClient {
public:
    explicit ClipPicker(Project& project);

    std::function<void(int kind)> onTab, onTabMenu;
    std::function<void(const ClipSource&)> onPick;   // um clique
    std::function<void(const ClipSource&)> onOpen;   // dois cliques
    std::function<void(const ClipSource&)> onRename; // com Shift
    std::function<void(const ClipSource&)> onMenu, onHear;
    std::function<void(const ClipSource&, int by)> onMove; // Shift + roda ou arrastar dentro da lista
    /** Está sendo arrastado para fora da lista; o último evento é o de soltar. */
    std::function<void(const juce::MouseEvent&, const ClipSource&)> onCarry;
    std::function<void()> onAdd;

    static constexpr int kWidths[] = {79, 99, 139, 169};
    /** Quanto a lista e a coluna dela ocupam. */
    static int widthOf(int size) { return kWidths[static_cast<size_t>(juce::jlimit(0, 3, size))] + 17; }

    /** `head`: a altura das abas; `right`: ela está à direita da grade. */
    void setShape(int head, bool right);
    void setOptions(bool empties, bool rearranges);
    /** O tipo que a lista mostra e o conteúdo escolhido. */
    void show(int kind, const ClipSource& chosen);
    int kind() const { return kind_; }
    /** O que está na lista, em ordem. */
    std::vector<ClipSource> items() const { return itemsOf(kind_); }
    /** O que cada aba lista. */
    std::vector<ClipSource> itemsOf(int kind) const;
    /** Os marcados com Ctrl, ou só o escolhido. */
    std::vector<ClipSource> marked() const;
    void mark(const std::vector<ClipSource>& which);
    void reveal(const ClipSource& source);
    /** Um ponto daquele item (usado nos testes). */
    juce::Point<int> pointOf(const ClipSource& source) const;
    juce::Point<int> tabPoint(int kind) const { return tabArea(kind - ClipSource::Pattern).getCentre(); }
    /** Onde abre o menu de uma aba. */
    juce::Point<int> tabCorner(int kind) const { return {(kind - ClipSource::Pattern) * (getWidth() - 17) * 46 / 139, head_ - 4}; }
    juce::Point<int> addPoint() const { return addArea().getCentre(); }
    juce::Rectangle<int> itemArea(const ClipSource& source) const;
    /** O conteúdo mudou: as miniaturas são refeitas. */
    void refresh();

    void paint(juce::Graphics&) override;
    void resized() override { clampScroll(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;

private:
    static constexpr int kGap = 3, kColumn = 14, kSmall = 13;
    int pitch() const { return height_ + kGap; }
    juce::Rectangle<int> listArea() const;
    juce::Rectangle<int> column() const;
    juce::Rectangle<int> tabArea(int tab) const;
    juce::Rectangle<int> addArea() const;
    juce::Rectangle<int> rowArea(int row) const;
    juce::Rectangle<int> thumb() const;
    int room() const; // quanto a lista passa da altura dela
    int rowAt(juce::Point<int> p) const;
    int rowOf(const ClipSource& source) const;
    void clampScroll();
    void paintItem(juce::Graphics&, const ClipSource&, juce::Rectangle<int> r);

    Project& project_;
    int kind_ = ClipSource::Pattern;
    ClipSource chosen_;
    std::vector<ClipSource> marked_;
    int head_ = 40, height_ = 28, scroll_ = 0;
    bool right_ = false, empties_ = false, rearranges_ = true;
    juce::Point<int> mouse_{-1, -1};
    enum class Hold { None, Item, Size, Thumb, Up, Down } hold_ = Hold::None;
    ClipSource held_;
    int before_ = 0;
    bool carried_ = false;
};
