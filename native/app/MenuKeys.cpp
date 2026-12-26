#include "MenuKeys.hpp"
#include "I18n.hpp"
#include <algorithm>

namespace theme {
namespace {

/** O "&" vem antes da letra. */
constexpr const char* kMarked =
    // barra de menus
    "&New|New from &template|&Open...|&Save|Save &as...|&Import|&Export|E&xit|&Undo|Cu&t|&Copy|&Paste|Find &first empty...|Find &next empty...|Find &next empty (no naming)|"
    "&Rename and color...|Open in &project browser|Set &time signature...|&Insert one|&Clone|Move &up|Move &down|&Split by channel|&Quick render as audio clip|Render as &audio clip...|"
    "&Playlist|P&iano roll|&Channel rack|&Mixer|&Browser|&Tempo tapper|&Undo history|P&atterns|&Generators in use|&Effects in use|&Remote control|"
    "&MIDI settings|&Audio settings|&General settings|&File settings|&Theme settings|Ma&nage plugins|Manage &shortcuts|&Project general settings|&Project info|&Debugging log|&Enable groups|"
    "&Browser find...|&One-click audio recording|&Riff machine...|&Control creator|&Help index|&About...|"
    "&Wave file...|MP&3 file...|&OGG file...|&FLAC file...|&MIDI file...|&M4A file...|&All playlist tracks|All playlist track &groups|&Realign|Into the audio &editor|"
    "Into the &playlist as an audio clip|&Stop sound|&Cancel recording|&Select unused channels|"
    // canais
    "&Group selected...|&Rename, color and icon...|Fill each &2 steps|Fill each &4 steps|Fill each &8 steps|Advanced &fill...|&Load sample...|Cu&t itself|&Insert|Receive &notes from|Clone &with links|&Delete...|"
    "&Assign to new instrument track|"
    // botões e controles
    "&Reset|&Edit events|&Init song with this position|&Delete initial value|Create &automation clip|Edit a&utomation clip...|&Link to controller...|&Override global link...|&Copy value|Paste &value|&Set...|Assign to &free mixer track|&Solo|&Lock active/mute state|"
    "&Reset mapping|&Auto map|&Type in value...|"
    // piano roll e playlist
    "&File|&Edit|&Tools|&Stamp|&View|S&nap|&Select|&Group|&Zoom|Time &markers|&Preview notes during playback|&Center|&Detached|&Picker panel|&Quantize song jumps|&Prepare for performance mode|"
    "S&witch all audio clip channels to|&Lock all playlist tracks to content|&Unlock all playlist tracks from content|&Reset empty playlist tracks|&Open score...|&Browse scores|&Save score as...|&Import MIDI file...|"
    "&Export as MIDI file...|Copy to MIDI &clipboard...|&Duplicate|&Deselect|Select &all|Select by selected &source|Select &muted|&Invert selection|Select &time around selection|Select &previous time|"
    "Select ne&xt time|Select one at &random|Select more at &random|Select by &color|Select &odd|Select &unused|&Sort|Generate chord &progression...|&Ungroup|Add aut&o|Add t&wo...|Add one &every|"
    "Change to &marker loop|&Beats|&Bars|&2 bars|&4 bars|&8 bars|Purge &unused audio clips|&Consolidate playlist selection|&Invert grid|T&rack separators|&Time segments|&Content in titlebars|&Behind clips|"
    "&Shadow|&Precise time indicator|&Rounded|&Scale highlighting|&Editable ghosts|&Background waveform|&Flip separator|"
    "&Auto name|Auto name &clips|&Track mode|&Performance settings|&Audio track|&Instrument track|&Size|&Lock to this size|&Group with above track|&Merge clips|Co&nsolidate track(s)|Cl&one...|&Delete|"
    "Add &marker...|Add &time signature...|Place &loop|&Rename...|&Preview|Make &unique|Make &unique as sample|&Edit sample|&Pitch-correct sample|&Time-warp sample|&Detect tempo|&Fit to tempo|"
    "&Select source channel|&Channel settings|&Automate|Cross&fade with|P&roperties...|&Select source pattern|&Edit pattern|&Use current time signature from|&Reset fade in|&Reset fade out|&Reset fade out tension|"
    "&Reset fade in tension|&Reset gain|&Normalize|&Manual|&Merge with|&Add one|"
    // progressão de acordes
    "Preview &from this chord|&Lock|&Main notes|&Bass note|&Show alternatives...|&Add passing chord|Select c&hord|&Invert|&Transpose|Fi&xed bass|&Extra notes|&Voicing|&Color|&Left chord|&Right chord|"
    // mixer
    "&Assign to new Audio track(s)|&Unassign from Audio track(s)|R&eset selected track(s) to default|&Channel routing|&Track routing|&Disk recording|P&lugin delay compensation|&Open mixer track state...|"
    "&Save mixer track state as...|Se&parator|&Automatic|A&uto-unarm|&Compensate automations|Aut&o-create audio clip|Save preset &as...|S&tore in spare state|&Flip with spare state|&View editor|&Help|"
    // Browser
    "&Expand all|&Collapse all|&Open in new tab|&Send to selected channel or focused plugin|&Open in new channel|&Windows shell menu|&Reset history|&Hide|&Move left|&Move right";

/** Onde está a letra marcada de um nome em inglês, ou -1. */
int marked(const juce::String& english) {
    static const auto table = [] {
        std::map<juce::String, int> made;
        for (const auto& one : juce::StringArray::fromTokens(juce::String(kMarked), "|", {})) made[one.replaceFirstOccurrenceOf("&", "")] = one.indexOfChar('&');
        return made;
    }();
    const auto found = table.find(english.replace(juce::String::fromUTF8("…"), "..."));
    if (found != table.end()) return found->second;
    if (english.startsWith("Paste value  (")) return 6;
    if (english.startsWith("Colar o valor  (")) return 0;
    return english.startsWith("New (") || english.startsWith("Novo (") ? 0 : -1; // Novo (nome do modelo)
}

MenuChoice* choiceIn(juce::Component& item) { return item.getNumChildComponents() > 0 ? dynamic_cast<MenuChoice*>(item.getChildComponent(0)) : nullptr; }
/** O nome de um item que dá para escolher agora; vazio para os outros. */
juce::String nameOf(juce::Component& item) {
    auto* handler = item.getAccessibilityHandler();
    if (handler == nullptr) return {};
    const auto* choice = choiceIn(item);
    return (choice != nullptr && item.getChildComponent(0)->isEnabled()) || handler->getActions().contains(juce::AccessibilityActionType::press) ? handler->getTitle() : juce::String();
}
void press(juce::Component& item) {
    if (auto* choice = choiceIn(item)) return choice->press();
    if (auto* handler = item.getAccessibilityHandler()) handler->getActions().invoke(juce::AccessibilityActionType::press);
}
/** A letra minúscula e sem acento; 0 se não for letra nem número. */
juce::juce_wchar plain(juce::juce_wchar c) {
    c = juce::CharacterFunctions::toLowerCase(c);
    static const auto accents = juce::String::fromUTF8("áàâãéêíóôõúüç"), bare = juce::String("aaaaeeiooouuc");
    if (const int at = accents.indexOfChar(c); at >= 0) return bare[at];
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : 0;
}

} // namespace

void MenuKeys::watch(juce::Component& window) {
    windows_.erase(std::remove_if(windows_.begin(), windows_.end(), [](const auto& w) { return w == nullptr; }), windows_.end());
    windows_.push_back(&window);
    window.addKeyListener(this);
    juce::StringArray names;
    for (auto* child : window.getChildren())
        if (auto* handler = child->getAccessibilityHandler())
            // os apagados também mostram a letra; os títulos de seção, não
            if (handler->getTitle().isNotEmpty() && (handler->getRole() == juce::AccessibilityRole::ignored || handler->getActions().contains(juce::AccessibilityActionType::press))) names.addIfNotAlreadyThere(handler->getTitle());
    give(names);
    const auto chosen = [](const juce::Component& item) {
        for (const auto* part : item.getChildren())
            if (part->getProperties().contains("lead")) return true;
        return false;
    };
    for (auto* child : window.getChildren())
        if (auto* handler = child->getAccessibilityHandler(); handler != nullptr && (chosen(*child) || leads_.count(handler->getTitle()) != 0)) {
            handler->getActions().invoke(juce::AccessibilityActionType::focus);
            break;
        }
    startTimer(30);
}

/** Escurece uma janela de menu inteira, menos a borda. */
struct Shade final : juce::ImageEffectFilter {
    explicit Shade(float how) : dark(how) {}
    void applyEffect(juce::Image& image, juce::Graphics& g, float, float alpha) override {
        g.setOpacity(alpha);
        g.drawImageAt(image, 0, 0);
        g.setColour(juce::Colours::black.withAlpha(dark));
        g.fillRect(image.getBounds().reduced(2));
    }
    float dark;
};
/** Os menus de trás escurecem quando o mouse passa para um submenu deles. */
void MenuKeys::timerCallback() {
    static std::array<Shade, 5> shades{Shade(0), Shade(shade(1)), Shade(shade(2)), Shade(shade(3)), Shade(shade(4))};
    windows_.erase(std::remove_if(windows_.begin(), windows_.end(), [](const auto& w) { return w == nullptr; }), windows_.end());
    if (windows_.empty()) return stopTimer();
    const auto mouse = juce::Desktop::getMousePosition();
    int over = -1;
    for (int i = 0; i < static_cast<int>(windows_.size()); ++i)
        if (windows_[static_cast<size_t>(i)]->isShowing() && windows_[static_cast<size_t>(i)]->getScreenBounds().contains(mouse)) over = i;
    if (over < 0) return;
    for (int i = 0; i < static_cast<int>(windows_.size()); ++i) {
        auto* effect = i < over ? &shades[static_cast<size_t>(juce::jmin(4, over - i))] : nullptr;
        if (auto& w = *windows_[static_cast<size_t>(i)]; w.getComponentEffect() != effect) w.setComponentEffect(effect);
    }
}

void MenuKeys::give(const juce::StringArray& names) {
    const bool translated = i18n::current() != i18n::Lang::English;
    juce::StringArray left;
    for (const auto& name : names) {
        letters_.erase(name);
        const auto pair = english_.find(name);
        const int at = marked(pair == english_.end() || pair->second.isEmpty() ? name : pair->second);
        if (at < 0) continue;
        if (translated) left.add(name);
        else letters_[name] = at;
    }
    std::set<juce::juce_wchar> used;
    for (const bool any : {false, true})
        for (int i = 0; i < left.size();)
            if (claim(left[i], any, used)) left.remove(i);
            else ++i;
}

bool MenuKeys::keyPressed(const juce::KeyPress& key, juce::Component* from) {
    const auto mods = key.getModifiers();
    const auto letter = plain(key.getTextCharacter() > 32 ? key.getTextCharacter() : static_cast<juce::juce_wchar>(key.getKeyCode()));
    if (letter == 0 || mods.isCommandDown() || mods.isAltDown()) return false;
    // um submenu aberto só pelo mouse não tira as letras do menu em que o mouse está
    for (const auto& w : windows_)
        if (w != nullptr && w->isShowing() && w->isMouseOver(true)) return choose(*w, letter);
    return from != nullptr && choose(*from, letter);
}

bool MenuKeys::choose(juce::Component& window, juce::juce_wchar letter) {
    for (const bool dotted : {true, false}) {
        std::vector<juce::Component*> found;
        for (auto* child : window.getChildren()) {
            const auto name = nameOf(*child);
            const int at = letterOf(name);
            if (name.isNotEmpty() && (at >= 0) == dotted && plain(name[juce::jmax(0, at)]) == letter) found.push_back(child);
        }
        if (found.empty()) continue;
        if (found.size() == 1) {
            last_ = nullptr;
            press(*found.front());
            return true;
        }
        const auto now = std::find(found.begin(), found.end(), last_.getComponent());
        last_ = now == found.end() || now + 1 == found.end() ? found.front() : *(now + 1);
        if (auto* handler = last_->getAccessibilityHandler()) handler->getActions().invoke(juce::AccessibilityActionType::focus);
        return true;
    }
    return false;
}

/** A primeira letra livre do nome: de preferência, um começo de palavra. */
bool MenuKeys::claim(const juce::String& name, bool any, std::set<juce::juce_wchar>& used) {
    for (int at = 0; at < name.length(); ++at) {
        const auto letter = plain(name[at]);
        if (letter == 0 || used.count(letter) != 0 || (!any && at > 0 && plain(name[at - 1]) != 0)) continue;
        used.insert(letter);
        letters_[name] = at;
        return true;
    }
    return false;
}

void drawMenuLetter(juce::Graphics& g, const juce::Font& font, const juce::String& name, float x, float baseline) {
    const int at = MenuKeys::get().letterOf(name);
    if (at < 0 || at >= name.length()) return;
    const auto wide = [&](int from, int to) { return juce::GlyphArrangement::getStringWidth(font, name.substring(from, to)); };
    const int left = juce::roundToInt(x), from = juce::roundToInt(x + wide(0, at) + 0.8f), count = juce::jmax(3, juce::roundToInt(wide(at, at + 1) - 1.6f)), y = juce::roundToInt(std::ceil(baseline)) + 2;
    juce::Graphics::ScopedSaveState keep(g);
    for (int i = from; i < from + count; ++i) {
        g.setOpacity((i - left) % 2 != 0 ? 0.71f : 0.25f);
        g.fillRect(i, y, 1, 1);
    }
}

} // namespace theme
