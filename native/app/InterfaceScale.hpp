// Tamanho da interface, para telas grandes ou para quem quer letras maiores. Fica guardado.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace interfaceScale {
inline juce::File file() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio/tamanho.txt");
}
inline int get() { return juce::roundToInt(juce::Desktop::getInstance().getGlobalScaleFactor() * 100); }
inline void apply(int percent) {
    juce::Desktop::getInstance().setGlobalScaleFactor(static_cast<float>(juce::jlimit(100, 200, percent)) / 100.0f);
}
/** A janela (no mínimo 1090 x 560) ainda cabe na tela nesse tamanho? */
inline bool fits(int percent) {
    if (percent <= 100) return true;
    const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (screen == nullptr) return false;
    const auto area = screen->userBounds.toNearestInt(); // já dividida pelo tamanho atual
    return area.getWidth() * get() >= 1090 * percent && area.getHeight() * get() >= 560 * percent;
}
inline void set(int percent) {
    apply(percent);
    if (const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* window = juce::TopLevelWindow::getTopLevelWindow(i))
                window->setBounds(window->getBounds().constrainedWithin(screen->userBounds.toNearestInt()));
    file().getParentDirectory().createDirectory();
    file().replaceWithText(juce::String(percent));
}
inline void restore() {
    if (!file().existsAsFile()) return;
    const int percent = file().loadFileAsString().getIntValue();
    if (fits(percent)) apply(percent); // o computador pode ter trocado de monitor
}
} // namespace interfaceScale
