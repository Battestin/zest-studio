// As 16 cores das notas num menu: quatro por quatro, com um visto na de agora.
#pragma once
#include "PianoRoll.hpp"

struct ColourGrid final : juce::PopupMenu::CustomComponent {
    static constexpr int kCell = 40;
    std::function<void(int)> choose, change; // o clique e o botão direito
    int now = -1;
    ColourGrid() : CustomComponent(false) {}
    void getIdealSize(int& width, int& height) override { width = height = 4 * kCell; }
    juce::Rectangle<int> cell(int i) const { return {i / 4 * kCell, i % 4 * kCell, kCell, kCell}; }
    int under(juce::Point<int> p) const { return getLocalBounds().contains(p) ? juce::jmin(3, p.x / kCell) * 4 + juce::jmin(3, p.y / kCell) : -1; }
    void paint(juce::Graphics& g) override {
        const int hot = isMouseOver() ? under(getMouseXYRelative()) : -1;
        for (int i = 0; i < 16; ++i) {
            const auto r = cell(i);
            g.setColour(noteColours::get(i));
            g.fillRect(r);
            if (i == hot) {
                g.setColour(juce::Colours::white);
                g.drawRect(r, 2);
            }
            if (i == now) theme::drawIcon(g, "check", r.toFloat(), juce::Colour(0xff20282c), 16);
        }
    }
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseUp(const juce::MouseEvent& e) override {
        const int i = under(e.getPosition());
        if (i < 0) return;
        const auto act = e.mods.isPopupMenu() ? change : choose;
        triggerMenuItem();
        if (act) act(i);
    }
};
