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
inline void set(int percent) {
    apply(percent);
    file().getParentDirectory().createDirectory();
    file().replaceWithText(juce::String(percent));
}
inline void restore() {
    if (file().existsAsFile()) apply(file().loadFileAsString().getIntValue());
}
} // namespace interfaceScale
