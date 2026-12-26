// As teclas dos atalhos: quais ações existem em cada janela, que tecla cada uma tem e as trocas que a pessoa fez em
// "Gerenciar atalhos". Cada janela continua com a sua tabela de teclas de fábrica; aqui, a tecla nova vira a antiga
// antes de chegar nela.
#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

class MenuBuilder;

namespace keys {

enum class Place { Global, Rack, Mixer, Piano, Playlist, Browser, Mouse }; // Mouse: gestos, só para consulta
constexpr int kPlaces = 7;
/** O nome da janela, em português. */
const char* nameOf(Place place);

struct Combo {
    int key = 0, mods = 0; // mods: 1 Ctrl, 2 Shift, 4 Alt, somados
    bool operator==(const Combo& o) const { return key == o.key && mods == o.mods; }
    bool operator!=(const Combo& o) const { return !(*this == o); }
    bool valid() const { return key != 0; }
};
/** "Shift+Ctrl+S"; vazio se não houver tecla. */
juce::String textOf(Combo combo);
/** O contrário; uma tecla inválida se o texto não for de uma tecla ("Ctrl+Click"). */
Combo parse(const juce::String& text);
Combo comboOf(const juce::KeyPress& key);

/** As trocas: de "Janela|tecla de fábrica" ou "Janela|>caminho no menu" para a tecla nova (vazia: sem tecla). */
using Changes = std::map<juce::String, juce::String>;

struct Action {
    Place place = Place::Global;
    juce::String path, shown; // o caminho em inglês, que não muda com o idioma, e o que aparece na tela
    Combo usual;              // a tecla de fábrica
    juce::String gesture;     // nos gestos do mouse, o texto no lugar da tecla
    juce::String id() const;
    Combo now(const Changes& changes) const;
};

using Fill = std::function<void(MenuBuilder&)>;
/** De onde vêm as ações de uma janela: o menu dela. */
void source(Place place, Fill fill);
/** Todas, na ordem em que a lista mostra. */
std::vector<Action> actions();
/** Só as que não estão em menu nenhum. */
std::vector<Action> hidden();

const Changes& changes();
/** Passa a valer já e fica guardado. */
void use(const Changes& changes);

/** Enquanto existe, as teclas valem como são de fábrica (o menu Editar manda Ctrl+C mesmo se a pessoa trocou a tecla). */
struct Usual {
    Usual();
    ~Usual();
    Usual(const Usual&) = delete;
    Usual& operator=(const Usual&) = delete;
};
/** A tecla de fábrica por trás da que foi apertada; inválida se a pessoa tirou essa tecla da ação. */
juce::KeyPress real(Place place, const juce::KeyPress& pressed);
/** Faz a ação de menu que só tem tecla porque a pessoa pôs uma. */
bool run(Place place, const juce::KeyPress& pressed);
/** O atalho que um item de menu mostra, com as trocas. */
juce::String shown(Place place, const juce::String& usual);

} // namespace keys
