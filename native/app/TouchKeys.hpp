// Controlador de toque (Alt+F7): um teclado ou um quadro de pads na tela, para tocar com o mouse ou
// com vários dedos ao mesmo tempo. Quanto mais embaixo na tecla, mais forte.
#pragma once
#include "Look.hpp"
#include "Prefs.hpp"
#include <map>

class TouchKeys final : public juce::Component, public juce::TooltipClient {
public:
    std::function<void(int key, float velocity)> onDown;
    std::function<void(int key)> onUp;

    TouchKeys() {
        const auto button = [this](juce::TextButton& b, const juce::String& text, std::function<void()> click) {
            b.setButtonText(i18n::tr(text));
            b.setWantsKeyboardFocus(false);
            b.onClick = std::move(click);
            addAndMakeVisible(b);
        };
        button(keys_, "Teclado", [this] { choose(false); });
        button(pads_, "Pads", [this] { choose(true); });
        button(down_, juce::String::fromUTF8("Oitava −"), [this] { move(-1); });
        button(up_, "Oitava +", [this] { move(1); });
        choose(prefs::flag("toque.pads"));
        setWantsKeyboardFocus(true);
    }
    juce::String getTooltip() override { return i18n::tr("Controlador de toque"); }
    void resized() override {
        int x = 4;
        for (auto* b : {&keys_, &pads_, &down_, &up_}) {
            b->setBounds(x, 4, 78, 22);
            x += 82;
        }
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        const auto area = body();
        if (asPads_) {
            for (int i = 0; i < 16; ++i) {
                const auto r = padArea(i).toFloat().reduced(3);
                const bool on = sounding(base() + i);
                theme::drawBox(g, r, on ? theme::accent : juce::Colour(0xff454e53));
                g.setColour(on ? juce::Colours::black : theme::text);
                g.setFont(theme::font(12.6f));
                theme::drawText(g, name(base() + i), r.reduced(6), juce::Justification::bottomLeft);
            }
            return;
        }
        const float wide = whiteWidth();
        for (int w = 0; w < kWhites; ++w) {
            const int key = whiteKey(w);
            const juce::Rectangle<float> r(static_cast<float>(area.getX()) + static_cast<float>(w) * wide, static_cast<float>(area.getY()), wide, static_cast<float>(area.getHeight()));
            g.setColour(sounding(key) ? theme::accent : juce::Colour(0xffe0e4eb));
            g.fillRect(r.reduced(0.5f, 0));
            if (key % 12 != 0) continue;
            g.setColour(juce::Colour(0xff5a6469));
            g.setFont(theme::font(11.2f));
            theme::drawText(g, name(key), r.reduced(3), juce::Justification::centredBottom);
        }
        for (int w = 0; w < kWhites; ++w) {
            const int key = whiteKey(w) + 1;
            if (!black(key)) continue;
            const auto r = blackArea(w);
            g.setColour(sounding(key) ? theme::accent : juce::Colour(0xff353638));
            g.fillRect(r);
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.fillRect(r.reduced(2, 0).withTrimmedBottom(6));
        }
    }
    void mouseDown(const juce::MouseEvent& e) override { press(e); }
    void mouseDrag(const juce::MouseEvent& e) override { press(e); }
    void mouseUp(const juce::MouseEvent& e) override { release(e.source.getIndex()); }

private:
    static constexpr int kWhites = 21; // três oitavas
    static bool black(int key) { return juce::MidiMessage::isMidiNoteBlack(key); }
    static juce::String name(int key) { return juce::MidiMessage::getMidiNoteName(key, true, true, 5); }
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedTop(30).reduced(4, 4); }
    int base() const { return octave_ * 12; }
    float whiteWidth() const { return static_cast<float>(body().getWidth()) / kWhites; }
    int whiteKey(int white) const {
        static constexpr int steps[] = {0, 2, 4, 5, 7, 9, 11};
        return base() + white / 7 * 12 + steps[white % 7];
    }
    juce::Rectangle<float> blackArea(int white) const {
        const float wide = whiteWidth();
        const auto area = body().toFloat();
        return {area.getX() + static_cast<float>(white + 1) * wide - wide * 0.3f, area.getY(), wide * 0.6f, area.getHeight() * 0.62f};
    }
    juce::Rectangle<int> padArea(int i) const {
        const auto area = body();
        const int w = area.getWidth() / 8, h = area.getHeight() / 2;
        return {area.getX() + (i % 8) * w, area.getY() + (1 - i / 8) * h, w, h};
    }
    int keyAt(juce::Point<int> p) const {
        if (!body().contains(p)) return -1;
        if (asPads_) {
            for (int i = 0; i < 16; ++i)
                if (padArea(i).contains(p)) return base() + i;
            return -1;
        }
        for (int w = 0; w < kWhites; ++w)
            if (black(whiteKey(w) + 1) && blackArea(w).contains(p.toFloat())) return whiteKey(w) + 1;
        return whiteKey(juce::jlimit(0, kWhites - 1, static_cast<int>(static_cast<float>(p.x - body().getX()) / whiteWidth())));
    }
    bool sounding(int key) const {
        return std::any_of(held_.begin(), held_.end(), [key](const auto& h) { return h.second == key; });
    }
    void press(const juce::MouseEvent& e) {
        const int key = keyAt(e.getPosition()), finger = e.source.getIndex();
        if (const auto now = held_.find(finger); now != held_.end() && now->second == key) return;
        release(finger);
        if (key < 0 || key > 127) return;
        held_[finger] = key;
        const auto area = body();
        if (onDown) onDown(key, juce::jlimit(0.25f, 1.0f, 0.25f + 0.85f * static_cast<float>(e.y - area.getY()) / static_cast<float>(area.getHeight())));
        repaint();
    }
    void release(int finger) {
        const auto found = held_.find(finger);
        if (found == held_.end()) return;
        const int key = found->second;
        held_.erase(found);
        if (onUp) onUp(key);
        repaint();
    }
    void choose(bool pads) {
        asPads_ = pads;
        prefs::set("toque.pads", pads);
        keys_.setToggleState(!pads, juce::dontSendNotification);
        pads_.setToggleState(pads, juce::dontSendNotification);
        repaint();
    }
    void move(int octaves) {
        octave_ = juce::jlimit(0, 7, octave_ + octaves);
        repaint();
    }

    juce::TextButton keys_, pads_, down_, up_;
    std::map<int, int> held_; // dedo -> tecla
    int octave_ = 4;
    bool asPads_ = false;
};
