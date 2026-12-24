// Mouse e teclado de mentira para os testes da interface.
#pragma once
#include "../app/I18n.hpp"
#include "../app/MenuBuilder.hpp"
#include <cstdio>

inline int failures = 0;
inline void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
    if (!ok) ++failures;
}
inline bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

inline juce::MouseEvent event(juce::Component& c, juce::Point<int> at, juce::Point<int> down, juce::ModifierKeys mods) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods,
            juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY, &c, &c, now, down.toFloat(), now, 1, false};
}
inline const juce::ModifierKeys kLeft(juce::ModifierKeys::leftButtonModifier);
inline const juce::ModifierKeys kRight(juce::ModifierKeys::rightButtonModifier);

inline void click(juce::Component& c, juce::Point<int> p, juce::ModifierKeys mods = kLeft) {
    c.mouseDown(event(c, p, p, mods));
    c.mouseUp(event(c, p, p, mods));
}
inline void dragTo(juce::Component& c, juce::Point<int> from, juce::Point<int> to, juce::ModifierKeys mods = kLeft) {
    c.mouseDown(event(c, from, from, mods));
    c.mouseDrag(event(c, to, from, mods));
    c.mouseUp(event(c, to, from, mods));
}
/** Gira um knob como o mouse: segurar, passar pela metade e parar em `value`. */
inline void turn(juce::Slider& s, double value) {
    if (s.onDragStart) s.onDragStart();
    s.setValue(value * 0.5, juce::sendNotificationSync);
    s.setValue(value, juce::sendNotificationSync);
    if (s.onDragEnd) s.onDragEnd();
}
/** As peças deste tipo à vista dentro de `root`, de cima para baixo na montagem. */
template <typename T>
std::vector<T*> inside(juce::Component& root) {
    std::vector<T*> out;
    for (auto* child : root.getChildren()) {
        if (!child->isVisible()) continue;
        if (auto* found = dynamic_cast<T*>(child)) out.push_back(found);
        for (auto* deeper : inside<T>(*child)) out.push_back(deeper);
    }
    return out;
}
/** A peça que mostra este texto no painel de dicas (ou um que começa com ele). */
template <typename T>
T* hinted(juce::Component& root, const char* text) {
    for (auto* found : inside<T>(root))
        if (found->getTooltip().startsWith(juce::String::fromUTF8(text))) return found;
    return nullptr;
}
/** Escolhe um item do menu pelo nome; falso se ele não existe ou está apagado. */
inline bool pick(const std::function<void(MenuBuilder&)>& fill, const char* name) {
    MenuBuilder m;
    fill(m);
    for (juce::PopupMenu::MenuItemIterator it(m.menu, true); it.next();) {
        const auto& item = it.getItem();
        if (item.text != juce::String::fromUTF8(name) || !item.isEnabled || item.action == nullptr) continue;
        item.action();
        return true;
    }
    return false;
}
