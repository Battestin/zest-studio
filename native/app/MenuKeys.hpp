// As letras dos menus: cada item tem uma letra marcada com pontinhos, e apertar essa letra escolhe o item.
// Quem desenha os itens só conhece o nome deles; por isso a letra de cada nome fica numa tabela, refeita quando um menu abre.
// Os itens sem letra marcada respondem à primeira letra do nome.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <set>
#include <vector>

namespace theme {

/** Um item que cuida sozinho dos cliques e pode deixar o menu aberto. */
struct MenuChoice {
    virtual ~MenuChoice() = default;
    virtual void press() = 0;
};

class MenuKeys final : public juce::KeyListener {
public:
    static MenuKeys& get() {
        static MenuKeys all;
        return all;
    }
    /** Guarda o par em inglês do nome que vai aparecer: é por ele que se sabe quais itens têm letra. */
    void note(const juce::String& shown, const juce::String& english) { english_[shown] = english; }
    /** O par em inglês; vazio para o que não é do programa (nomes de patterns, de plugins...). */
    juce::String englishOf(const juce::String& shown) const {
        const auto found = english_.find(shown);
        return found == english_.end() ? juce::String() : found->second;
    }
    /** A posição da letra marcada, ou -1. */
    int letterOf(const juce::String& name) const {
        const auto found = letters_.find(name);
        return found == letters_.end() ? -1 : found->second;
    }
    /** Chamado para cada janela de menu, pronta mas ainda fora da tela. */
    void watch(juce::Component& window);
    /** Em inglês, as letras de sempre deste tipo de programa; em português, os mesmos itens ganham uma letra do nome deles. */
    void give(const juce::StringArray& names);
    using juce::KeyListener::keyPressed;
    bool keyPressed(const juce::KeyPress& key, juce::Component* from) override;
    /** Escolhe o item da letra. Quando mais de um tem a mesma, só passa a luz para o próximo. */
    bool choose(juce::Component& window, juce::juce_wchar letter);

private:
    bool claim(const juce::String& name, bool any, std::set<juce::juce_wchar>& used);

    std::map<juce::String, int> letters_;
    std::map<juce::String, juce::String> english_;
    std::vector<juce::Component::SafePointer<juce::Component>> windows_;
    juce::Component::SafePointer<juce::Component> last_;
};

/** Os pontinhos embaixo da letra. `x` é o começo do nome e `baseline`, a linha das letras. */
void drawMenuLetter(juce::Graphics& g, const juce::Font& font, const juce::String& name, float x, float baseline);

} // namespace theme
