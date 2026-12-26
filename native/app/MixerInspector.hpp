// O inspetor do mixer: a entrada do canal escolhido, os efeitos dele em ordem, o equalizador, o atraso e a saída.
#pragma once
#include "Mixer.hpp"

class MixerInspector final : public juce::Component, public juce::TooltipClient {
public:
    explicit MixerInspector(Mixer& mixer);

    enum class Zone { None, Pickup, Input, InputClock, Arrow, Name, Mix, Lamp, Plus, EqArrow, Graph, Corner, Gain, Frequency, Width, Delay, Output };
    struct Spot {
        Zone zone = Zone::None;
        int index = 0; // o lugar do efeito ou a faixa do equalizador
        bool operator==(const Spot& o) const { return zone == o.zone && index == o.index; }
        bool operator!=(const Spot& o) const { return !(*this == o); }
    };
    Spot spotAt(juce::Point<int> p) const;
    juce::Rectangle<int> areaOf(const Spot& spot) const;

    void refresh();
    void refreshValues() { repaint(); }
    void fillSlot(MenuBuilder& m, int place);
    void fillLamp(MenuBuilder& m, int place);
    void fillInputClock(MenuBuilder& m);
    void fillDevice(MenuBuilder& m, bool input);

    void paint(juce::Graphics&) override;
    void resized() override { refresh(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;

    /** Põe um efeito naquele lugar, no lugar do que estiver lá, e abre a janela dele. */
    void putEffect(int place, PluginSlot effect);

private:
    Mixer& mixer_;
    Spot hovered_, held_;
    int first_ = 0;               // o primeiro lugar à mostra
    int carried_ = -1, over_ = -1; // o efeito que está sendo arrastado e o lugar embaixo do mouse
    juce::Point<int> from_;
    std::array<float, 2> eqFrom_{};
    bool right_ = false;

    MixerInsert& insert() const { return mixer_.insertAt(mixer_.selected()); }
    PluginSlot* slotAt(int place) const;
    int places() const;
    int pitch() const;
    juce::Rectangle<int> list() const; // onde ficam os efeitos e o "+"
    juce::Rectangle<int> graph() const;
    int rowTop(int place) const { return list().getY() + (place - first_) * pitch(); }
    static float hertzAt(float share);
    static float shareOf(float hertz);
    int bandAt(int x) const;
    MidiLink eqLink(int kind, int band) const { return Mixer::linkOf(mixer_.selected(), kind + band); }
    void pressRight(const Spot& spot);
    void openEffect(int place);
    void pick(int place, bool window);
    void menu(const std::function<void(MenuBuilder&)>& fill, juce::Point<int> at);

    void paintInput(juce::Graphics&);
    void paintSlots(juce::Graphics&);
    void paintEqualiser(juce::Graphics&);
    void paintCurve(juce::Graphics&, juce::Rectangle<int> r, float perDecibel, bool whole);
    void paintOutput(juce::Graphics&);
    void paintBox(juce::Graphics&, juce::Rectangle<int> r, const juce::String& text, bool dark, bool lit);
};
