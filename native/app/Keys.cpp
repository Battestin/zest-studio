#include "Keys.hpp"
#include "MenuBuilder.hpp"
#include "Prefs.hpp"
#include "Typing.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <set>

namespace keys {
namespace {

using K = juce::KeyPress;
constexpr const char* kPref = "atalhos.agora";

struct Named {
    const char* name;
    int code;
};
const std::vector<Named>& named() {
    static const std::vector<Named> all{
        {"Espaço", K::spaceKey}, {"Space", K::spaceKey}, {"Enter", K::returnKey}, {"Del", K::deleteKey}, {"Ins", K::insertKey}, {"Backspace", K::backspaceKey},
        {"Tab", K::tabKey}, {"Home", K::homeKey}, {"End", K::endKey}, {"PgUp", K::pageUpKey}, {"PgDn", K::pageDownKey}, {"Up", K::upKey}, {"Down", K::downKey},
        {"Left", K::leftKey}, {"Right", K::rightKey}, {"Num +", K::numberPadAdd}, {"Num -", K::numberPadSubtract}, {"Num *", K::numberPadMultiply},
        {"Num /", K::numberPadDivide}, {"Num 0", K::numberPad0}, {"Num 1", K::numberPad1}, {"Num 2", K::numberPad2}, {"Num 3", K::numberPad3}, {"Num 4", K::numberPad4},
        {"Num 5", K::numberPad5}, {"Num 6", K::numberPad6}, {"Num 7", K::numberPad7}, {"Num 8", K::numberPad8}, {"Num 9", K::numberPad9},
        {"F1", K::F1Key}, {"F2", K::F2Key}, {"F3", K::F3Key}, {"F4", K::F4Key}, {"F5", K::F5Key}, {"F6", K::F6Key}, {"F7", K::F7Key}, {"F8", K::F8Key},
        {"F9", K::F9Key}, {"F10", K::F10Key}, {"F11", K::F11Key}, {"F12", K::F12Key}};
    return all;
}

/** O que cada janela faz e nenhum menu mostra. */
struct Hidden {
    Place place;
    const char* path;
    const char* keys;
};
constexpr Hidden kHidden[] = {
    {Place::Global, "Transporte|Tocar ou parar", "Espaço"},
    {Place::Global, "Transporte|Tocar ou pausar", "Ctrl+Espaço"},
    {Place::Global, "Transporte|Trocar entre pattern e música", "L"},
    {Place::Global, "Transporte|Gravar", "R"},
    {Place::Global, "Transporte|Compasso seguinte", "Num *"},
    {Place::Global, "Transporte|Compasso anterior", "Num /"},
    {Place::Global, "Transporte|Avançar depressa", "Num 0"},
    {Place::Global, "Transporte|Voltar ao começo", "Home"},
    {Place::Global, "Transporte|Marcador seguinte", "Alt+Num *"},
    {Place::Global, "Transporte|Marcador anterior¦atalhos", "Alt+Num /"},
    {Place::Global, "Pattern|Próximo pattern", "Num +"},
    {Place::Global, "Pattern|Pattern anterior", "Num -"},
    {Place::Global, "Janelas|Janela seguinte", "Tab"},
    {Place::Global, "Janelas|Aumentar a janela da frente", "Enter"},
    {Place::Global, "Janelas|Aumentar o programa", "Alt+Enter"},
    {Place::Global, "Janelas|Ligar ou desligar o encaixe", "Backspace"},

    {Place::Rack, "Canais|Canal de cima", "Up"},
    {Place::Rack, "Canais|Canal de baixo", "Down"},
    {Place::Rack, "Canais|Levar a escolha para cima", "Shift+Up"},
    {Place::Rack, "Canais|Levar a escolha para baixo", "Shift+Down"},
    {Place::Rack, "Canais|Grupo anterior", "PgUp"},
    {Place::Rack, "Canais|Grupo seguinte", "PgDn"},
    {Place::Rack, "Passos|Girar para a esquerda¦atalhos", "Shift+Ctrl+Left"},
    {Place::Rack, "Passos|Girar para a direita¦atalhos", "Shift+Ctrl+Right"},

    {Place::Mixer, "Canais|Canal da esquerda", "Left"},
    {Place::Mixer, "Canais|Canal da direita", "Right"},
    {Place::Mixer, "Canais|Levar para a esquerda", "Alt+Left"},
    {Place::Mixer, "Canais|Levar para a direita", "Alt+Right"},
    {Place::Mixer, "Canais|Escolher todos", "Ctrl+A"},
    {Place::Mixer, "Canais|Só este", "S"},
    {Place::Mixer, "Canais|Só este e os ligados a ele", "Alt+S"},

    {Place::Piano, "Ferramentas de desenho|Desenhar", "P"},
    {Place::Piano, "Ferramentas de desenho|Pintar", "B"},
    {Place::Piano, "Ferramentas de desenho|Pintar bateria", "N"},
    {Place::Piano, "Ferramentas de desenho|Apagar", "D"},
    {Place::Piano, "Ferramentas de desenho|Silenciar", "T"},
    {Place::Piano, "Ferramentas de desenho|Cortar com a faca", "C"},
    {Place::Piano, "Ferramentas de desenho|Selecionar", "E"},
    {Place::Piano, "Ferramentas de desenho|Zoom", "Z"},
    {Place::Piano, "Ferramentas de desenho|Tocar", "Y"},
    {Place::Piano, "Notas novas|Deslizar", "S"},
    {Place::Piano, "Notas novas|Portamento", "O"},
    {Place::Piano, "Canais|Canal de cima", "G"},
    {Place::Piano, "Canais|Canal de baixo", "K"},
    {Place::Piano, "Canais|Canal de cima com notas", "H"},
    {Place::Piano, "Canais|Canal de baixo com notas", "J"},
    {Place::Piano, "Notas|Meio tom acima", "Shift+Up"},
    {Place::Piano, "Notas|Meio tom abaixo", "Shift+Down"},
    {Place::Piano, "Notas|Levar para a esquerda", "Shift+Left"},
    {Place::Piano, "Notas|Levar para a direita", "Shift+Right"},
    {Place::Piano, "Notas|Empurrar um pouco para a esquerda", "Alt+Left"},
    {Place::Piano, "Notas|Empurrar um pouco para a direita", "Alt+Right"},
    {Place::Piano, "Exibição|Aproximar", "PgUp"},
    {Place::Piano, "Exibição|Afastar", "PgDn"},
    {Place::Piano, "Exibição|Propriedade seguinte", "F"},
    {Place::Piano, "Exibição|Teclado ou lista de nomes", "M"},

    {Place::Playlist, "Ferramentas de desenho|Desenhar", "P"},
    {Place::Playlist, "Ferramentas de desenho|Pintar", "B"},
    {Place::Playlist, "Ferramentas de desenho|Apagar", "D"},
    {Place::Playlist, "Ferramentas de desenho|Silenciar", "T"},
    {Place::Playlist, "Ferramentas de desenho|Deslizar o conteúdo", "S"},
    {Place::Playlist, "Ferramentas de desenho|Cortar com a faca", "C"},
    {Place::Playlist, "Ferramentas de desenho|Selecionar", "E"},
    {Place::Playlist, "Ferramentas de desenho|Zoom", "Z"},
    {Place::Playlist, "Ferramentas de desenho|Tocar", "Y"},
    {Place::Playlist, "Clipes|Cortar onde o mouse está", "Ins"},
    {Place::Playlist, "Clipes|Levar para a esquerda", "Shift+Left"},
    {Place::Playlist, "Clipes|Levar para a direita", "Shift+Right"},
    {Place::Playlist, "Clipes|Levar para a pista de cima", "Shift+Up"},
    {Place::Playlist, "Clipes|Levar para a pista de baixo", "Shift+Down"},
    {Place::Playlist, "Pistas|Pista de cima", "Ctrl+Up"},
    {Place::Playlist, "Pistas|Pista de baixo", "Ctrl+Down"},
    {Place::Playlist, "Exibição|Aproximar", "PgUp"},
    {Place::Playlist, "Exibição|Afastar", "PgDn"},
    {Place::Playlist, "Exibição|Zoom na seleção", "5"},

    {Place::Mouse, "Knobs|Ajuste fino", "Ctrl+arrastar"},
    {Place::Mouse, "Knobs|Voltar ao valor padrão", "Alt+clique"},
    {Place::Mouse, "Channel Rack|Só este canal", "Ctrl+clique na luz"},
    {Place::Mouse, "Playlist|Dividir um clipe", "Shift direito+clique"},
    {Place::Mouse, "Playlist|Copiar um clipe", "Shift+arrastar"},
    {Place::Mouse, "Playlist|Andar pela grade", "Botão do meio"},
    {Place::Mouse, "Playlist|Apagar um clipe", "Botão direito"},
    {Place::Mouse, "Piano roll|Copiar notas", "Shift+arrastar"},
    {Place::Mouse, "Piano roll|Apagar uma nota", "Botão direito"},
    {Place::Mouse, "Piano roll|Escolher notas", "Ctrl+arrastar"},
    {Place::Mouse, "Exibição|Aproximar e afastar", "Ctrl+roda"},
    {Place::Mouse, "Exibição|Andar de lado", "Shift+roda"},
};

std::array<Fill, kPlaces>& sources() {
    static std::array<Fill, kPlaces> all;
    return all;
}

struct State {
    Changes changes;
    bool read = false;
};
State& state() {
    static State s;
    if (!s.read) {
        s.read = true;
        if (auto* saved = prefs::get(kPref).getDynamicObject())
            for (const auto& p : saved->getProperties()) s.changes[p.name.toString()] = p.value.toString();
    }
    return s;
}
juce::String placeKey(Place place) { return juce::String(static_cast<int>(place)) + "|"; }

/** Percorre um menu com os nomes nos dois idiomas; `visit` devolve verdadeiro para parar. */
bool walk(const juce::PopupMenu& menu, const juce::String& path, const juce::String& shown, const std::function<bool(const juce::PopupMenu::Item&, const juce::String&, const juce::String&)>& visit) {
    const auto& names = theme::MenuKeys::get();
    for (juce::PopupMenu::MenuItemIterator it(menu, false); it.next();) {
        const auto& item = it.getItem();
        if (item.isSeparator || item.isSectionHeader || item.text.isEmpty()) continue;
        const auto english = names.englishOf(item.text);
        if (english.isEmpty() && item.shortcutKeyDescription.isEmpty()) continue; // nomes de patterns, plugins, arquivos...
        const auto name = english.isEmpty() ? item.text : english;
        const auto here = path.isEmpty() ? name : path + " > " + name, seen = shown.isEmpty() ? item.text : shown + " > " + item.text;
        if (item.subMenu != nullptr ? walk(*item.subMenu, here, seen, visit) : visit(item, here, seen)) return true;
    }
    return false;
}
juce::PopupMenu menuOf(Place place) {
    MenuBuilder m;
    m.usualKeys();
    if (const auto& fill = sources()[static_cast<size_t>(place)]) fill(m);
    return std::move(m.menu);
}

} // namespace

const char* nameOf(Place place) {
    static constexpr const char* names[kPlaces] = {"Geral¦atalhos", "Channel Rack", "Mixer", "Piano roll", "Playlist", "Browser", "Mouse¦atalhos"};
    return names[static_cast<size_t>(place)];
}

juce::String textOf(Combo combo) {
    if (!combo.valid()) return {};
    juce::String key;
    for (const auto& n : named())
        if (n.code == combo.key) {
            key = juce::String::fromUTF8(n.name);
            break;
        }
    if (key.isEmpty()) key = juce::String::charToString(static_cast<juce::juce_wchar>(combo.key));
    return juce::String((combo.mods & 2) != 0 ? "Shift+" : "") + ((combo.mods & 1) != 0 ? "Ctrl+" : "") + ((combo.mods & 4) != 0 ? "Alt+" : "") + key;
}

Combo parse(const juce::String& text) {
    Combo c;
    auto rest = text.trim();
    for (bool more = true; more;) {
        more = false;
        for (const auto& [name, flag] : {std::pair{"Ctrl+", 1}, std::pair{"Shift+", 2}, std::pair{"Alt+", 4}})
            if (rest.startsWith(name)) rest = rest.substring(juce::String(name).length()), c.mods |= flag, more = true;
    }
    for (const auto& n : named())
        if (rest == juce::String::fromUTF8(n.name)) c.key = n.code;
    if (c.key == 0 && rest.length() == 1 && rest[0] > 32) c.key = static_cast<int>(juce::CharacterFunctions::toUpperCase(rest[0]));
    return c.key == 0 ? Combo{} : c;
}

Combo comboOf(const juce::KeyPress& key) {
    Combo c{key.getKeyCode(), modifiersOf(key.getModifiers())};
    if (c.key >= 'a' && c.key <= 'z') c.key -= 'a' - 'A';
    if ((c.mods & 2) != 0)
        if (const int digit = typedDigit(key); digit >= 0) c.key = '0' + digit; // com Shift, chega o sinal de cima do número
    return c;
}

juce::String Action::id() const { return placeKey(place) + (usual.valid() ? textOf(usual) : ">" + path); }
Combo Action::now(const Changes& set) const {
    const auto found = set.find(id());
    return found == set.end() ? usual : parse(found->second);
}

void source(Place place, Fill fill) { sources()[static_cast<size_t>(place)] = std::move(fill); }

std::vector<Action> hidden() {
    std::vector<Action> out;
    for (const auto& h : kHidden) {
        const auto parts = juce::StringArray::fromTokens(juce::String::fromUTF8(h.path), "|", {});
        Action a;
        a.place = h.place;
        a.path = i18n::english(parts[0]) + " > " + i18n::english(parts[1]);
        a.shown = i18n::tr(parts[0]) + " > " + i18n::tr(parts[1]);
        if (h.place == Place::Mouse) a.gesture = i18n::tr(juce::String::fromUTF8(h.keys));
        else a.usual = parse(juce::String::fromUTF8(h.keys));
        out.push_back(std::move(a));
    }
    return out;
}

std::vector<Action> actions() {
    std::vector<Action> out;
    std::set<juce::String> seen;
    for (int p = 0; p < kPlaces; ++p) {
        const auto place = static_cast<Place>(p);
        walk(menuOf(place), {}, {}, [&](const juce::PopupMenu::Item& item, const juce::String& path, const juce::String& shown) {
            Action a{place, path, shown, parse(item.shortcutKeyDescription), {}};
            const bool gesture = item.shortcutKeyDescription.isNotEmpty() && !a.usual.valid(); // "Ctrl+Click": não é uma tecla
            if (!gesture && seen.insert(a.id()).second) out.push_back(std::move(a));
            return false;
        });
    }
    for (auto& a : hidden())
        if (a.place == Place::Mouse || seen.insert(a.id()).second) out.push_back(std::move(a));
    const auto depth = [](const Action& a) { return juce::StringArray::fromTokens(a.shown, ">", {}).size(); };
    std::stable_sort(out.begin(), out.end(), [&](const Action& a, const Action& b) {
        if ((a.place == Place::Mouse) != (b.place == Place::Mouse)) return b.place == Place::Mouse;
        const int x = juce::jmin(2, depth(a)), y = juce::jmin(2, depth(b));
        return x != y ? x < y : a.shown.compareIgnoreCase(b.shown) < 0;
    });
    return out;
}

const Changes& changes() { return state().changes; }
void use(const Changes& set) {
    state().changes = set;
    if (set.empty()) return prefs::set(kPref, {});
    auto* saved = new juce::DynamicObject();
    for (const auto& [id, combo] : set) saved->setProperty(id, combo);
    prefs::set(kPref, saved);
}

static int usualDepth = 0;
Usual::Usual() { ++usualDepth; }
Usual::~Usual() { --usualDepth; }

juce::KeyPress real(Place place, const juce::KeyPress& pressed) {
    const auto& set = changes();
    if (usualDepth > 0 || set.empty() || !pressed.isValid()) return pressed;
    const auto combo = comboOf(pressed);
    const auto prefix = placeKey(place), typed = textOf(combo);
    bool moved = false;
    for (const auto& [id, now] : set) {
        if (!id.startsWith(prefix)) continue;
        const auto usual = id.substring(prefix.length());
        if (usual.startsWithChar('>')) continue;
        if (now == typed) {
            const auto was = parse(usual);
            const int mods = ((was.mods & 1) != 0 ? juce::ModifierKeys::ctrlModifier : 0) | ((was.mods & 2) != 0 ? juce::ModifierKeys::shiftModifier : 0) | ((was.mods & 4) != 0 ? juce::ModifierKeys::altModifier : 0);
            return {was.key, juce::ModifierKeys(mods), 0};
        }
        moved |= usual == typed;
    }
    return moved ? juce::KeyPress() : pressed;
}

bool run(Place place, const juce::KeyPress& pressed) {
    const auto& set = changes();
    if (usualDepth > 0 || set.empty()) return false;
    const auto prefix = placeKey(place) + ">", typed = textOf(comboOf(pressed));
    for (const auto& [id, now] : set) {
        if (now != typed || !id.startsWith(prefix)) continue;
        std::function<void()> action;
        walk(menuOf(place), {}, {}, [&](const juce::PopupMenu::Item& item, const juce::String& path, const juce::String&) {
            if (path != id.substring(prefix.length())) return false;
            if (item.isEnabled) action = item.action;
            return true;
        });
        if (action) action();
        return true;
    }
    return false;
}

juce::String shown(Place place, const juce::String& usual) {
    const auto& set = changes();
    if (set.empty() || usual.isEmpty()) return usual;
    const auto combo = parse(usual);
    const auto found = combo.valid() ? set.find(placeKey(place) + textOf(combo)) : set.end();
    return found == set.end() ? usual : found->second;
}

} // namespace keys
