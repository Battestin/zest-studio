// As ferramentas do mixer no título da janela.
#pragma once
#include "Look.hpp"
#include "Mixer.hpp"

struct Mixer::Tools {
    ToolButton touch, waves, extra, inspector, plus;
    /** O nome da disposição e o ▸ da lista, juntos. */
    class Name final : public juce::Component, public juce::SettableTooltipClient {
    public:
        std::function<void()> onClick;
        juce::String text;
        bool open = false;
        void paint(juce::Graphics& g) override {
            const bool lit = open || isMouseOver();
            g.setColour(lit ? theme::kTitleLit : theme::kIconInk);
            theme::drawWords(g, theme::medium(11.2f), text, 0, 14);
            const juce::Point<float> arrow(72, 10.5f);
            if (lit) theme::drawUnfolded(g, arrow, theme::kTitleLit);
            else theme::drawIcon(g, "options", juce::Rectangle<float>(11, 11).withCentre(arrow), juce::Colour(0xff7b8388), 10);
        }
        void mouseEnter(const juce::MouseEvent&) override { repaint(); }
        void mouseExit(const juce::MouseEvent&) override { repaint(); }
        void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }
    } name;
};
