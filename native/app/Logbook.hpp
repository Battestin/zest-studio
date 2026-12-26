// O registro para diagnóstico: o que o app abriu, avisou e estranhou desde que começou. Só na memória, nada sai do computador.
#pragma once
#include <juce_core/juce_core.h>

namespace logbook {
inline juce::StringArray& lines() {
    static juce::StringArray all;
    return all;
}
/** Só na thread da interface. */
inline void add(const juce::String& text) {
    auto& all = lines();
    all.add(juce::Time::getCurrentTime().formatted("%H:%M:%S  ") + text);
    if (all.size() > 1000) all.removeRange(0, 200);
}
} // namespace logbook
