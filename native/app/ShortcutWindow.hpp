// "Gerenciar atalhos": a lista de tudo que tem ou pode ter uma tecla, com busca, troca de teclas e modelos.
#pragma once
#include "Dialog.hpp"
#include <memory>

struct ShortcutHome {
    std::function<void(const juce::String& title, const juce::File& start, const juce::String& types, std::function<void(const juce::File&)>)> open;
    std::function<void(const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)>)> save;
};
std::unique_ptr<Dialog> makeShortcutWindow(ShortcutHome home);
