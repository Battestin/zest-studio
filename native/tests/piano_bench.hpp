// Um piano roll montado sozinho, para os testes dele e os das janelas de ferramentas.
#pragma once
#include "ui_helpers.hpp"
#include "../app/PianoRoll.hpp"
#include "../app/Prefs.hpp"

using K = juce::KeyPress;
inline const juce::ModifierKeys kCtrl(juce::ModifierKeys::ctrlModifier), kShift(juce::ModifierKeys::shiftModifier), kAlt(juce::ModifierKeys::altModifier);
inline const juce::ModifierKeys kMiddle(juce::ModifierKeys::middleButtonModifier);

inline juce::ModifierKeys with(juce::ModifierKeys a, juce::ModifierKeys b) { return a.withFlags(b.getRawFlags()); }

/** Um piano roll do tamanho em que ele abre, num canal vazio. */
struct Bench {
    Project project;
    History history;
    std::unique_ptr<PianoRoll> made;
    std::vector<int> heard;
    std::vector<float> sought;
    juce::Component desk;
    NameBox names;
    DialogHost dialogs;
    int played = 0;

    Bench() {
        for (const char* key : {"piano.ajustar", "piano.laco", "piano.esquerda", "piano.roda", "piano.carimbo.um", "piano.canal.tipo"}) prefs::set(key, false);
        prefs::set("piano.realce", 1);
        prefs::set("piano.tonica", 0);
        prefs::set("piano.encaixe", static_cast<int>(snap::Main));
        snap::main() = snap::Line;
        project.pattern().notes.clear();
        project.currentChannel = 4;
        desk.setSize(1200, 900);
        made = std::make_unique<PianoRoll>(project);
        roll().onCheckpoint = [this] { history.checkpoint(project); };
        roll().onPreview = [this](int, int key) { heard.push_back(key); };
        roll().onSeek = [this](float step) { sought.push_back(step); };
        roll().onPlay = [this] { ++played; };
        roll().onChannel = [this](int c) {
            project.currentChannel = c;
            roll().refresh();
        };
        roll().host.names = &names;
        roll().host.dialogs = &dialogs;
        desk.addAndMakeVisible(roll());
        desk.addChildComponent(names);
        desk.addChildComponent(dialogs);
        dialogs.setBounds(desk.getLocalBounds());
        roll().setSize(974, 755);
        roll().refresh();
    }
    PianoRoll& roll() { return *made; }
    std::vector<zest::Note>& notes() { return project.pattern().notes; }
    std::vector<Marker>& markers() { return project.pattern().markers; }
    juce::Point<int> at(float step, int key) { return roll().pointFor(step, key); }
    bool press(int code, juce::ModifierKeys mods = {}) { return roll().keyPressed(K(code, mods, 0)); }
    void put(float start, int key, float length = 1, int channel = 4) {
        notes().push_back({start, length, channel, key});
        roll().refresh();
    }
    void clear() {
        notes().clear();
        markers().clear();
        project.pattern().loop = Pattern::NoLoop;
        roll().refresh();
        roll().setTool(PianoRoll::Tool::Draw);
    }
    bool choose(const char* item) {
        return pick([this](MenuBuilder& m) { roll().fillOptions(m); }, item);
    }
    void drag(std::vector<juce::Point<int>> path, juce::ModifierKeys mods = kLeft) {
        roll().mouseDown(event(roll(), path.front(), path.front(), mods));
        for (size_t i = 1; i < path.size(); ++i) roll().mouseDrag(event(roll(), path[i], path.front(), mods));
        roll().mouseUp(event(roll(), path.back(), path.front(), mods));
    }
    void wheel(juce::Point<int> p, float by, juce::ModifierKeys mods = {}) {
        juce::MouseWheelDetails w{};
        w.deltaY = by;
        roll().mouseWheelMove(event(roll(), p, p, mods), w);
    }
};
