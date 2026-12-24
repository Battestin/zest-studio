// Piano roll: os ícones do título, os menus, o carimbo, os acordes automáticos e os atalhos.
#include "ColourGrid.hpp"
#include "PianoRoll.hpp"
#include "Ask.hpp"
#include "Controls.hpp"
#include "Harmony.hpp"
#include "LoopMenu.hpp"
#include "Prefs.hpp"
#include "Scales.hpp"
#include "ToolWindows.hpp"
#include "Typing.hpp"

using theme::utf8;

namespace {
constexpr float kNear = 0.0005f;
constexpr float kZoomStep = 1.17f; // o mesmo de uma volta da roda

/** As ferramentas, na ordem do título. */
struct ToolInfo {
    const char *icon, *name, *key;
    juce::uint32 colour;
};
constexpr ToolInfo kToolbox[PianoRoll::kTools] = {{"draw", "Desenhar", "P", 0xffffc23f},
                                                 {"paint", "Pintar", "B", 0xff7ccefe},
                                                 {"paintsteps", "Pintar no modo bateria", "N", 0xffae90ff},
                                                 {"erase", "Excluir", "D", 0xffff5d54},
                                                 {"mute", "Silenciar", "T", 0xffff54b0},
                                                 {"slice", "Fatiar", "C", 0xff85b4ff},
                                                 {"select", "Selecionar", "E", 0xffffae61},
                                                 {"zoom", "Zoom", "Z", 0xff85b4ff},
                                                 {"playback", "Reproduzir", "Y", 0xffffa74a}};

/** Os carimbos das listas: um destes mais a posição nela. */
constexpr int kChord = 100, kAdvanced = 200, kScale = 300, kRhythm = 400, kSlideUp = 500;

struct Rhythm {
    const char* name;
    enum Kind { Fill, Flam, Roll } kind;
    int size;  // de quantos em quantos passos, quantos tiques antes ou em quantas batidas o passo vira
    bool even; // no rufo, todas com a mesma força
};
constexpr Rhythm kRhythms[] = {{"Preencher a cada passo", Rhythm::Fill, 1, true}, {"Preencher a cada 2 passos", Rhythm::Fill, 2, true},
                               {"Preencher a cada 3 passos", Rhythm::Fill, 3, true}, {"Preencher a cada 4 passos", Rhythm::Fill, 4, true},
                               {"Preencher a cada 8 passos", Rhythm::Fill, 8, true}, {"Flam rápido", Rhythm::Flam, 4, true},
                               {"Flam médio", Rhythm::Flam, 6, true}, {"Flam lento", Rhythm::Flam, 12, true},
                               {"Rufo rápido crescente", Rhythm::Roll, 8, false}, {"Rufo rápido igual", Rhythm::Roll, 8, true},
                               {"Rufo médio crescente", Rhythm::Roll, 4, false}, {"Rufo médio igual", Rhythm::Roll, 4, true},
                               {"Rufo lento crescente", Rhythm::Roll, 2, false}, {"Rufo lento igual", Rhythm::Roll, 2, true}};
/** A força de cada batida de um rufo que cresce. */
constexpr int kGrowing[] = {36, 45, 54, 63, 73, 82, 91, 100};

constexpr const char* kLaneNames[] = {"Pan da nota", "Força da nota", "Soltura da nota", "Corte do filtro da nota", "Ressonância do filtro da nota", "Afinação fina da nota", "Repetição da nota"};
constexpr const char* kNotesOnly = "*.zscore;*.mid;*.midi";
constexpr const char* kPalettes = "*.zcolors";

void prepare(juce::Component& strip, ToolButton& b, const char* icon, juce::Colour colour, const juce::String& hint) {
    b.getProperties().set("icon", icon);
    b.getProperties().set("flat", true);
    b.getProperties().set("iconsize", 16.0f);
    b.getProperties().set("tint", static_cast<juce::int64>(colour.getARGB()));
    b.setTooltip(hint);
    b.setWantsKeyboardFocus(false);
    strip.addAndMakeVisible(b);
}
int modifiersOf(const juce::ModifierKeys& mods) {
    return (mods.isCtrlDown() || mods.isCommandDown() ? 1 : 0) | (mods.isShiftDown() ? 2 : 0) | (mods.isAltDown() ? 4 : 0);
}

} // namespace

// ---------------- título ----------------

void PianoRoll::makeTools() {
    // as distâncias entre os ícones são as do FL: cinco de um lado, as ferramentas do outro
    prepare(left_, menuTools_, "wrench", theme::lit, i18n::tr("Ferramentas"));
    prepare(left_, menuSnap_, "magnet", theme::green, i18n::tr("Encaixar na grade"));
    prepare(left_, menuScale_, "note", juce::Colour(0xff9be08d), i18n::tr("Encaixar na escala"));
    prepare(left_, menuStamp_, "stamp", juce::Colour(0xffff7cf0), i18n::tr(utf8("Carimbo (o direito cria acordes no tempo escolhido)")));
    prepare(left_, loop_, "undo", juce::Colour(0xffa6e08d), i18n::tr(utf8("Modo de repetição")));
    prepare(right_, ghosts_, "ghost", juce::Colour(0xff85b4ff), i18n::tr("Mostrar as notas fantasmas"));

    menuTools_.onClick = [this] {
        MenuBuilder m;
        fillTools(m);
        m.show(&menuTools_);
    };
    menuTools_.onMenu = [this] { if (lastBox_ >= 0) openTool(static_cast<Box>(lastBox_)); };
    menuSnap_.onClick = [this] {
        MenuBuilder m;
        fillSnap(m);
        m.show(&menuSnap_);
    };
    menuSnap_.onMenu = [this] {
        MenuBuilder m;
        fillLengths(m);
        m.show(&menuSnap_);
    };
    menuScale_.onClick = [this] { setOption("piano.ajustar", !o_.snapScale); };
    menuScale_.onMenu = [this] {
        MenuBuilder m;
        fillScales(m);
        m.show(&menuScale_);
    };
    menuStamp_.onClick = [this] {
        MenuBuilder m;
        fillStamp(m);
        m.show(&menuStamp_);
    };
    menuStamp_.onMenu = [this] { chordForSelection(); };
    const auto change = [this](const std::function<void()>& how) { edit(how); };
    loop_.onClick = [this] { edit([this] { looping::toggle(project_.pattern()); }); };
    loop_.onMenu = [this, change] {
        MenuBuilder m;
        looping::fillKinds(m, project_, change, [this] { changed(); });
        m.show(&loop_);
    };
    ghosts_.onClick = [this] {
        ghostList_ = !ghostList_;
        updateTools();
        repaint();
    };
    ghosts_.onMenu = [this] {
        MenuBuilder m;
        fillGhosts(m);
        m.show(&ghosts_);
    };
    for (int i = 0; i < kTools; ++i) {
        auto* b = buttons_.add(new ToolButton());
        const auto& tool = kToolbox[i];
        prepare(left_, *b, tool.icon, juce::Colour(tool.colour), i18n::tr(utf8(tool.name)) + "\t" + tool.key);
        b->onClick = [this, i] { setTool(static_cast<Tool>(i)); };
    }
    left_.layout = [this] {
        const auto at = [](juce::Component& c, int centre) { c.setBounds(centre - 10, 0, 20, 20); };
        static constexpr int kMenus[] = {10, 31, 52, 73, 94}, kPlaces[] = {128, 148, 169, 190, 212, 233, 253, 274, 296};
        ToolButton* const menus[] = {&menuTools_, &menuSnap_, &menuScale_, &menuStamp_, &loop_};
        for (int i = 0; i < 5; ++i) at(*menus[i], kMenus[i]);
        for (int i = 0; i < kTools; ++i) at(*buttons_[i], kPlaces[i]);
    };
    left_.setSize(315, 20);
    right_.layout = [this] { ghosts_.setBounds(0, 0, 20, 20); };
    right_.setSize(23, 20);
}

void PianoRoll::updateTools() {
    const auto light = [](juce::Button& b, bool on) { b.setToggleState(on, juce::dontSendNotification); };
    for (int i = 0; i < buttons_.size(); ++i) light(*buttons_[i], static_cast<int>(tool_) == i);
    light(menuScale_, o_.snapScale);
    light(menuStamp_, stamp_ != kOneNote);
    light(loop_, !project_.patterns.empty() && project_.pattern().loop != Pattern::NoLoop);
    light(ghosts_, ghostList_);
}

void PianoRoll::setTool(Tool tool) {
    tool_ = tool;
    updateTools();
    setMouseCursor(cursorAt(mouse_));
    repaint();
}

/** Onde a música está: tocando, uma linha que anda, com as teclas que soam acesas; parada, a bandeirinha amarela. */
void PianoRoll::setPlayhead(float step, bool playing) {
    playing = playing && step >= 0;
    const float was = playhead_ >= 0 ? playhead_ : start_, now = step >= 0 ? step : start_;
    if (std::abs(now - was) * stepWidth_ < 0.5f && playing == playing_) return;
    if (project_.channels.empty()) return;
    const auto a = areas();
    const auto strip = [&](float s) { repaint(juce::roundToInt(xFor(s)) - 30, a.ruler.getY(), 61, getHeight() - a.ruler.getY()); };
    const auto keys = [this] {
        std::bitset<edit::kKeys> on;
        for (int k = 0; k < edit::kKeys; ++k) on[static_cast<size_t>(k)] = sounding(k);
        return on;
    };
    const auto lit = keys();
    strip(was);
    if (playing != playing_) repaint();
    playhead_ = playing ? now : -1;
    if (!playing) start_ = now;
    playing_ = playing;
    if (playing && follow != 0 && drag_.what == Drag::None) { // se a música sai da tela, a grade vai atrás
        const float before = first_;
        if (follow == 2) first_ = now - seen() / 2;
        else if (now < first_ || now >= first_ + seen()) first_ = now;
        clampScroll();
        if (std::abs(before - first_) * stepWidth_ >= 0.5f) repaint();
    }
    strip(now);
    if (o_.map) repaint(a.map);
    if (keys() != lit) repaint(a.keys);
}

// ---------------- opções ----------------

void PianoRoll::showOptions(juce::Component* near) {
    MenuBuilder m;
    fillOptions(m);
    m.show(near);
}
void PianoRoll::option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback) {
    const bool on = prefs::flag(pref, fallback);
    m.tick(text, shortcut, on, [this, pref, on] { setOption(pref, !on); });
}
void PianoRoll::fillOptions(MenuBuilder& m) {
    m.sub("Arquivo", [this](MenuBuilder& s) { fillFile(s); })
        .sub("Editar", [this](MenuBuilder& s) { fillEdit(s); })
        .sub("Ferramentas", [this](MenuBuilder& s) { fillTools(s); })
        .sub("Carimbo", [this](MenuBuilder& s) { fillStamp(s); })
        .sub("Exibir", [this](MenuBuilder& s) { fillView(s); })
        .sub("Encaixe", [this](MenuBuilder& s) { fillSnap(s); })
        .sub("Selecionar", [this](MenuBuilder& s) { fillSelect(s); })
        .sub("Grupo", [this](MenuBuilder& s) { fillGroup(s); })
        .sub("Zoom", [this](MenuBuilder& s) { fillZoom(s); })
        .sub("Marcadores de tempo", [this](MenuBuilder& s) { fillMarkers(s); })
        .line()
        .sub("Canal em foco", [this](MenuBuilder& s) { fillChannels(s); })
        .sub("Controle em foco", [this](MenuBuilder& s) { fillLevels(s); })
        .line();
    option(m, "Suavizar ao desenhar", "", "piano.suavizar", false);
    option(m, "Ouvir as notas durante a música", "", "piano.ouvir", false);
    m.line().item("Centralizar", "Shift+0", [this] { showStep(playhead_ >= 0 ? playhead_ : start_); }).line();
    m.tick("Janela solta", host.detached && host.detached(), [this] { if (host.detach) host.detach(!host.detached()); });
}

void PianoRoll::fillFile(MenuBuilder& m) {
    const bool some = !project_.channels.empty() && !targets().empty();
    m.item("Abrir notas…", [this] { host.open(utf8("Abrir notas"), kNotesOnly, [this](const juce::File& f) { loadScore(f); }); })
        .item("Procurar notas guardadas", [this] { if (host.browse) host.browse(); })
        .item("Salvar notas como…", [this] { host.save("Salvar notas", channelName(), "zscore", [this](const juce::File& f) { saveScore(f); }); }, some)
        .line()
        .item("Importar arquivo MIDI…", "Ctrl+M", [this] { host.open(utf8("Importar arquivo MIDI"), "*.mid;*.midi", [this](const juce::File& f) { loadScore(f); }); })
        .item("Exportar como arquivo MIDI…", "Shift+Ctrl+M", [this] { host.save(utf8("Exportar como arquivo MIDI"), channelName(), "mid", [this](const juce::File& f) { saveScore(f); }); }, some)
        .item("Colar notas MIDI…", "Shift+Ctrl+V", [this] { pasteMidi(); })
        .item("Copiar como MIDI…", [this] { copyMidi(); }, some);
}

void PianoRoll::fillEdit(MenuBuilder& m) {
    const bool time = timeChosen();
    m.item("Recortar", "Ctrl+X", [this] { cutNotes(); })
        .item("Copiar", "Ctrl+C", [this] { copyNotes(); })
        .item("Colar", "Ctrl+V", [this] { pasteNotes(); }, !clipboard_.empty())
        .item("Duplicar", "Ctrl+B", [this] { duplicateNotes(); })
        .item("Excluir", "Del", [this] { deleteChosen(); })
        .line()
        .item("Mover para a esquerda", "Shift+Left", [this] { nudge(-snap(), 0); })
        .item("Mover para a direita", "Shift+Right", [this] { nudge(snap(), 0); })
        .item("Girar para a esquerda", "Shift+Ctrl+Left", [this] { rotateNotes(-1); })
        .item("Girar para a direita", "Shift+Ctrl+Right", [this] { rotateNotes(1); })
        .item("Subir um semitom", "Shift+Up", [this] { nudge(0, 1); })
        .item("Descer um semitom", "Shift+Down", [this] { nudge(0, -1); })
        .item("Subir uma oitava", "Ctrl+Up", [this] { nudge(0, 12); })
        .item("Descer uma oitava", "Ctrl+Down", [this] { nudge(0, -12); })
        .item("Encurtar as notas", "Shift+D", [this] { discardLengths(); })
        .line();
    option(m, "Mudar o tamanho pela esquerda", "Ctrl+Alt+Home", "piano.esquerda", false);
    option(m, "Mover notas com a roda do mouse", "", "piano.roda", false);
    m.line()
        .item("Mudar a cor", "Alt+C", [this] { changeColour(); })
        .item("Silenciar", "Alt+M", [this] { muteNotes(true); })
        .item("Reativar", "Shift+Alt+M", [this] { muteNotes(false); })
        .line()
        .item("Inserir espaço", "Ctrl+Ins", [this] { space(true, false); }, time)
        .item("Fatiar e inserir espaço", "Ctrl+Alt+Ins", [this] { space(true, true); }, time)
        .item("Excluir espaço", "Ctrl+Del", [this] { space(false, false); }, time)
        .item("Aparar a seleção", [this] { trim(); }, time)
        .line()
        .item("Tirar os clipes de áudio sem uso", [this] { if (host.purgeClips) host.purgeClips(); });
}

void PianoRoll::fillTools(MenuBuilder& m) {
    const auto box = [this](Box which) { return [this, which] { openTool(which); }; };
    m.header("Embutidas")
        .item("Máquina de riffs…", "Alt+E", box(Box::Riff))
        .item("Gerar progressão de acordes…", "Alt+P", box(Box::Chords))
        .line()
        .item("Legato rápido", "Ctrl+L", [this] { legato(); })
        .item("Articular…", "Alt+L", box(Box::Articulate))
        .line()
        .item("Quantizar rápido", "Ctrl+Q", [this] { quickQuantize(true); })
        .item("Quantizar rápido os começos", "Shift+Q", [this] { quickQuantize(false); })
        .item("Quantizar…", "Alt+Q", box(Box::Quantize))
        .line()
        .item("Picar rápido", "Ctrl+U", [this] { quickChop(); })
        .item("Picar…", "Alt+U", box(Box::Chop))
        .line()
        .item("Colar notas vizinhas", "Ctrl+G", [this] { glueNotes(); })
        .line()
        .item("Arpejar…", "Alt+A", box(Box::Arpeggiate))
        .item("Dedilhar…", "Alt+S", box(Box::Strum))
        .item("Flam…", "Alt+F", box(Box::Flam))
        .item("Máquina de garra…", "Alt+W", box(Box::Claw))
        .item("Limitar…", "Alt+K", box(Box::Limit))
        .item("Virar…", "Alt+Y", box(Box::Flip))
        .item("Sortear…", "Alt+R", box(Box::Randomize))
        .line()
        .item("Ajustar níveis…", "Alt+X", box(Box::Levels))
        .item("LFO…", "Alt+O", box(Box::Lfo))
        .column()
        .header("Scripts")
        .item("Repetir o último script", "Ctrl+Alt+Y", [this] { runScript(lastScript_); }, lastScript_ >= 0)
        .line();
    for (int i = 0; i < scripts::kCount; ++i) m.item(scripts::kNames[i], [this, i] { runScript(i); });
    fillExtras(m);
}

/** O que o Zest tem a mais: fica embaixo dos scripts. */
void PianoRoll::fillExtras(MenuBuilder& m) {
    const auto chosen = [this](std::function<edit::Selection(const edit::Selection&)> how) {
        return [this, how = std::move(how)] {
            if (targets().empty()) return;
            edit([&] {
                const bool some = !selection_.empty();
                auto made = how(targets());
                select(some ? std::move(made) : edit::Selection());
            });
        };
    };
    const auto each = [this](std::function<void(zest::Note&)> how) { return [this, how = std::move(how)] { onTargets(how); }; };
    m.header("Notas")
        .item("Virar acorde maior", chosen([this](const edit::Selection& s) { return edit::chord(notes(), s, {4, 7}); }))
        .item("Virar acorde menor", chosen([this](const edit::Selection& s) { return edit::chord(notes(), s, {3, 7}); }))
        .item("Inverter acorde", chosen([this](const edit::Selection& s) { edit::invert(notes(), s); return s; }))
        .item("Quantizar pela metade", chosen([this](const edit::Selection& s) { edit::quantizeBy(notes(), s, snap(), 0.5f); return s; }))
        .item("Quantizar os fins", chosen([this](const edit::Selection& s) { edit::quantizeEnds(notes(), s, snap()); return s; }))
        .line()
        .sub("Chance de tocar", [&](MenuBuilder& s) {
            for (const int percent : {100, 90, 75, 50, 25, 10}) s.item(juce::String(percent) + "%", each([percent](zest::Note& n) { n.chance = static_cast<float>(percent) / 100.0f; }));
        })
        .sub("Repetição", [&](MenuBuilder& s) {
            for (const auto& r : kRepeats) s.item(r.name, each([steps = r.steps](zest::Note& n) { n.repeat = steps; }));
        })
        .sub("Pan", [&](MenuBuilder& s) {
            for (const auto& [name, value] : {std::pair<const char*, float>{"Esquerda", -1.0f}, {"Meio à esquerda", -0.5f}, {"Centro", 0.0f}, {"Meio à direita", 0.5f}, {"Direita", 1.0f}})
                s.item(name, each([value = value](zest::Note& n) { n.pan = value; }));
        })
        .sub("Micro-timing", [&](MenuBuilder& s) {
            for (const auto& [name, ticks] : {std::pair<const char*, int>{"Adiantar um pouco", -2}, {"Adiantar um tique", -1}, {"Atrasar um tique", 1}, {"Atrasar um pouco", 2}})
                s.item(name, [this, ticks = ticks] { nudge(static_cast<float>(ticks) * tools::kTick, 0); });
        })
        .line()
        .item("Descobrir a escala", [this] {
            int root = 0;
            bool minor = false;
            if (edit::detectScale(notes(), targets(), root, minor)) setHighlight(3 + (minor ? scales::kMinor : scales::kMajor), root);
            else if (onMessage) onMessage(utf8("Escreva algumas notas primeiro."));
        })
        .item("Levar as notas para a escala", [this] {
            onTargets([this](zest::Note& n) {
                if (const auto s = scale(n.start); s.scale >= 0) n.key = juce::jlimit(0, edit::kKeys - 1, scales::nearest(s.scale, s.root, n.key));
            });
        }, scale().scale >= 0);
}

// ---------------- carimbo ----------------

void PianoRoll::setStamp(int stamp) {
    stamp_ = stamp;
    updateTools();
}
void PianoRoll::fillStamp(MenuBuilder& m) {
    const auto put = [&](MenuBuilder& s, const char* name, int which, const char* shortcut = "") {
        s.pick(name, stamp_ == which, shortcut, [this, which] { setStamp(which); });
    };
    option(m, "Só uma vez", "", "piano.carimbo.um", false);
    m.line();
    put(m, "(nenhum)", kOneNote, "Shift+N");
    put(m, "Acorde automático (de cima para baixo)", kChordDown);
    put(m, "Acorde automático (de baixo para cima)", kChordUp);
    m.header("Melódico - acordes").sub("Avançados", [&](MenuBuilder& s) {
        const int count = static_cast<int>(std::size(scales::kAdvancedChords));
        for (int i = 0; i < count; ++i) {
            if (i == (count + 1) / 2) s.column();
            put(s, scales::kAdvancedChords[i], kAdvanced + i);
        }
    });
    for (size_t i = 0; i < scales::kChordStamps.size(); ++i) put(m, scales::kChordStamps[i].name, kChord + static_cast<int>(i));
    m.header("Melódico - escalas");
    for (int i = 0; i < scales::kChromatic; ++i) put(m, scales::kScales[static_cast<size_t>(i)].name, kScale + i);
    m.header("Percussão");
    for (size_t i = 0; i < std::size(kRhythms); ++i) put(m, kRhythms[i].name, kRhythm + static_cast<int>(i));
    m.header("Especiais");
    put(m, "Slide para cima", kSlideUp);
}

/** As notas que um clique põe: uma só ou, com o carimbo, um acorde, uma escala ou um ritmo. */
std::vector<zest::Note> PianoRoll::stampNotes(float start, int key) const {
    const auto one = fresh(start, key);
    if (stamp_ == kOneNote) return {one};
    std::vector<zest::Note> made;
    const int group = tools::freeGroup(notes());
    const auto add = [&](int k, float at, float length, float velocity) {
        if (k < 0 || k >= edit::kKeys || at < 0 || at >= kMaxSteps - 0.25f) return;
        auto n = one;
        n.key = k;
        n.start = at;
        n.length = juce::jmin(length, kMaxSteps - at);
        n.velocity = velocity;
        n.group = group;
        made.push_back(n);
    };
    const auto chord = [&](const int* semitones, int count) {
        for (int i = 0; i < count && semitones[i] >= 0; ++i) add(toScale(key + semitones[i], start), start, one.length, one.velocity);
    };
    if (stamp_ == kChordDown || stamp_ == kChordUp) {
        for (const int k : chordKeys(start, key, stamp_ == kChordDown)) add(k, start, one.length, one.velocity);
    } else if (stamp_ == kSlideUp) {
        add(key, start, 0.5f, one.velocity);
        for (auto& n : made) n.slide = true, n.porta = false;
    } else if (stamp_ >= kRhythm) {
        const auto& r = kRhythms[static_cast<size_t>(stamp_ - kRhythm)];
        const float whole = static_cast<float>(project_.meterAt(project_.pattern(), start).meter.barSteps());
        if (r.kind == Rhythm::Fill) {
            for (float at = 0; at < whole - 0.01f; at += static_cast<float>(r.size)) add(key, start + at, 1, one.velocity);
        } else if (r.kind == Rhythm::Flam) {
            const float ahead = static_cast<float>(r.size) * tools::kTick;
            add(key, start - ahead, ahead, 64 / 127.0f);
            add(key, start, 0.5f, tools::kUsual);
        } else {
            for (int i = 0; i < r.size; ++i) {
                const float length = 1.0f / static_cast<float>(r.size), force = static_cast<float>(kGrowing[(i + 1) * 8 / r.size - 1]) / 127;
                add(key, start + static_cast<float>(i) * length, length, r.even ? tools::kUsual : force);
            }
        }
    } else if (stamp_ >= kScale) {
        for (int k = 0; k <= 12; ++k)
            if (k < 12 ? scales::contains(stamp_ - kScale, 0, k) : false) add(key + k, start, one.length, one.velocity);
    } else if (stamp_ >= kAdvanced) {
        const juce::String name = utf8(scales::kAdvancedChords[stamp_ - kAdvanced]);
        for (int i = 0; i < zest::kArpChordCount; ++i)
            if (zest::kArpChords[i].group % 10 != 2 && utf8(zest::kArpChords[i].name) == name) {
                chord(zest::kArpChords[i].notes, zest::kArpChords[i].size);
                break;
            }
    } else {
        const auto& notes = scales::kChordStamps[static_cast<size_t>(stamp_ - kChord)].notes;
        chord(notes.data(), static_cast<int>(notes.size()));
    }
    return made.empty() ? std::vector<zest::Note>{one} : made;
}

namespace {
/** O acorde de três notas do tom que começa por último antes de `start`. */
harmony::Chord chordBefore(const edit::Notes& notes, int channel, harmony::Key tone, float start) {
    float last = -1;
    for (const auto& n : notes)
        if (n.channel == channel && !n.muted && n.start < start - kNear) last = juce::jmax(last, n.start);
    if (last < 0) return {};
    std::vector<int> keys;
    for (const auto& n : notes)
        if (n.channel == channel && !n.muted && n.start <= last + kNear && n.start + n.length > last + kNear) keys.push_back(n.key);
    if (keys.size() < 3) return {};
    for (int d = 0; d < 7; ++d) {
        const auto chord = harmony::triad(tone, d);
        if (std::all_of(keys.begin(), keys.end(), [&](int k) { return chord.contains(k); })) return chord;
    }
    return {};
}
} // namespace

std::vector<int> PianoRoll::chordKeys(float start, int key, bool down) const {
    const auto now = scale(start);
    const harmony::Key tone{now.root, now.scale >= 0 ? now.scale : scales::kMajor};
    // o sorteio depende do gesto e do lugar: enquanto o mouse anda, o acorde de cada lugar não fica mudando
    juce::Random dice(static_cast<juce::int64>(drag_.at) * 7919 + juce::roundToInt(start / tools::kTick) * 131 + key);
    dice.nextInt();
    const auto chord = harmony::choose(tone, down ? std::vector<int>{key} : std::vector<int>(), chordBefore(notes(), channel(), tone, start), dice);
    return down ? harmony::below(chord, key) : harmony::above(chord, key);
}

juce::String PianoRoll::keyText(int root, int highlight) {
    const auto name = highlight >= 3 ? utf8(scales::kScales[static_cast<size_t>(juce::jmin(highlight - 3, static_cast<int>(scales::kChromatic)))].name)
                                     : utf8(highlight == 1 ? "Teclas pretas" : highlight == 2 ? "Automática" : "Padrão");
    return noteName(root).upToFirstOccurrenceOf("0", false, false) + " " + i18n::tr(name);
}
void PianoRoll::giveKey() {
    if (scale(0).scale >= 0) return;
    int root = 0;
    bool minor = false;
    const auto all = edit::allOf(notes(), channel());
    const bool found = all.size() >= 3 && edit::detectScale(notes(), all, root, minor);
    putMarker({0, {}, Marker::Key, found ? root : 0, 3 + (found && minor ? scales::kMinor : scales::kMajor)});
}

/** O botão direito no carimbo: um acorde por tempo, embaixo da melodia, no tempo escolhido ou no pattern inteiro. */
void PianoRoll::chordForSelection() {
    if (project_.channels.empty()) return;
    edit([&] {
        giveKey();
        const auto melody = notes();
        const auto place = this->place();
        const float from = timeChosen() ? from_ : 0, to = timeChosen() ? to_ : place.whole;
        juce::Random dice(juce::Time::currentTimeMillis());
        harmony::Chord before;
        std::vector<int> keys;
        for (float at = from; at < to - 0.01f && notes().size() + 3 <= tools::kMaxNotes; at += place.beat) {
            const auto now = scale(at);
            std::vector<int> above;
            for (const auto& n : melody)
                if (n.channel == channel() && !n.muted && n.start < at + place.beat - kNear && n.start + n.length > at + kNear) above.push_back(n.key);
            const auto chord = harmony::choose({now.root, now.scale >= 0 ? now.scale : scales::kMajor}, above, before, dice);
            keys = harmony::nearest(chord, keys, 53);
            const int low = above.empty() ? edit::kKeys : *std::min_element(above.begin(), above.end());
            while (!keys.empty() && keys.back() >= low && keys.front() >= 24)
                for (int& k : keys) k -= 12;
            const int group = tools::freeGroup(notes());
            for (const int k : keys) {
                auto n = fresh(at, k);
                n.length = juce::jmin(place.beat, to - at);
                n.group = group;
                notes().push_back(n);
            }
            before = chord;
        }
        select({});
    });
}

// ---------------- exibir ----------------

void PianoRoll::fillView(MenuBuilder& m) {
    const auto choices = [this](MenuBuilder& s, const char* pref, int now, std::initializer_list<const char*> names) {
        int i = 0;
        for (const char* name : names) {
            s.radio(name, now == i, [this, pref, i] { setOption(pref, i); });
            ++i;
        }
    };
    m.header("Grade").item("Cor da grade…", [this] {
        if (palette::choose()) palette::choose()(o_.colour, this, [this](juce::Colour c) { setOption("piano.cor", static_cast<juce::int64>(c.getARGB())); });
    });
    m.sub("Contraste da grade", [&](MenuBuilder& s) { choices(s, "piano.contraste", o_.contrast, {"Baixo", "Médio", "Alto"}); });
    option(m, "Inverter a grade", "", "piano.inverter", true);
    m.sub("Trechos de tempo", [&](MenuBuilder& s) { choices(s, "piano.segmentos", o_.segments, {"Nenhum", "Tempos", "Compassos", "4 compassos", "Marcadores"}); });
    m.header("Conteúdo");
    option(m, "Manter os nomes à vista", "", "piano.nomes.presos", true);
    option(m, "Sombra", "", "piano.sombra", false);
    option(m, "Cantos redondos", "", "piano.redondas", false);
    m.sub("Cores das notas", [this](MenuBuilder& s) { fillColours(s); });
    m.header("Tempo");
    option(m, "Rolar aos poucos", "", "piano.rolagem", true);
    option(m, "Indicador de tempo preciso", "", "piano.preciso", true);
    m.sub("Miniatura do piano roll", [this](MenuBuilder& s) {
        option(s, "Ligada", "", "piano.miniatura", true);
        option(s, "Altura dobrada", "", "piano.miniatura.alta", false);
        option(s, "Mostrar os marcadores de tempo", "", "piano.miniatura.marcadores", true);
    });
    m.header("Guias");
    option(m, "Destacar as linhas da grade", "Alt+B", "piano.guias", true);
    m.sub("Destacar escala", [this](MenuBuilder& s) {
        fillKeys(s, std::make_shared<int>(o_.root), o_.highlight, true, [this](int root, int highlight) { setHighlight(highlight, root); });
    });
    option(m, "Mostrar o nome do acorde escolhido", "", "piano.acorde", false);
    m.line();
    option(m, "Duração nas propriedades da nota", "", "piano.duracao", true);
    m.line();
    option(m, "Canais fantasmas", "Alt+V", "piano.fantasmas", true);
    option(m, "Fantasmas editáveis", "Ctrl+Alt+V", "piano.fantasmas.editar", false);
    m.line();
    option(m, "Onda de fundo", "Alt+N", "piano.onda", false);
    m.header("Piano roll").sub("Opções do teclado", [this](MenuBuilder& s) { fillKeyboard(s); }).line();
    option(m, "Trocar os painéis de lugar", "", "piano.trocar", false);
    m.item("Esconder ou mostrar a faixa de controle", "Shift+Enter", [this] { flipLane(); })
        .line()
        .item("Tirar a imagem de fundo", [this] { setOption("piano.imagem", juce::String()); }, prefs::get("piano.imagem").toString().isNotEmpty());
}

void PianoRoll::fillKeyboard(MenuBuilder& m) {
    int i = 0;
    for (const char* name : {"Clássico", "Moderno", "Plano", "Escuro", "Lista"}) {
        m.radio(name, o_.keyboard == i, [this, i] { setOption("piano.teclado", i); });
        ++i;
    }
    m.line().sub("Nomes das teclas", [this](MenuBuilder& s) {
        auto& names = project_.channels[static_cast<size_t>(channel())].keyNames;
        s.sub("Modelos", [this, &names](MenuBuilder& p) {
            p.item("Voltar ao padrão", [this] { edit([this] { project_.channels[static_cast<size_t>(channel())].keyNames.clear(); }); }, !names.empty())
                .item("Salvar modelo como…", [this] { host.save("Salvar modelo", channelName(), "zkeys", [this](const juce::File& f) { saveKeyNames(f); }); }, !names.empty())
                .item("Procurar modelos…", [this] { host.open("Abrir modelo", "*.zkeys", [this](const juce::File& f) { loadKeyNames(f); }); });
        }).line();
        const bool scaled = scale().scale >= 0;
        int k = 0;
        for (const char* name : {"Nenhum", "Todas as notas", "Tônicas", "Notas destacadas"}) {
            s.radio(name, o_.labels == k, [this, k] { setOption("piano.rotulos", k); }, k != 3 || scaled);
            ++k;
        }
        s.line().tick("Só as teclas brancas", o_.whiteOnly, [this] { setOption("piano.rotulos.brancas", !o_.whiteOnly); }, o_.labels == 1);
    });
}

void PianoRoll::fillKeys(MenuBuilder& m, std::shared_ptr<int> root, int highlight, bool automatic, const std::function<void(int, int)>& done) {
    m.header("Tônica");
    for (int k = 0; k < 12; ++k)
        m.stay(noteName(k).upToFirstOccurrenceOf("0", false, false), [root, k] { return *root == k; }, [root, k, highlight, done, automatic] {
            *root = k;
            if (automatic && highlight >= 3) done(k, highlight); // com uma escala já em uso, a troca aparece na hora
        });
    m.column().header("Escala");
    const auto put = [&](const char* name, int which) { m.tick(name, highlight == which, [root, which, done] { done(*root, which); }); };
    put("Padrão", 0);
    put("Teclas pretas", 1);
    if (automatic) put("Automática", 2);
    m.line();
    for (int i = 0; i < scales::kChromatic; ++i) put(scales::kScales[static_cast<size_t>(i)].name, 3 + i);
}
void PianoRoll::setHighlight(int highlight, int root) {
    prefs::set("piano.tonica", root);
    setOption("piano.realce", highlight);
}

/** O botão direito na nota do título: a escala e o que mais segue ela. */
void PianoRoll::fillScales(MenuBuilder& m) {
    const auto root = std::make_shared<int>(o_.root);
    const int highlight = o_.highlight;
    m.header("Tônica");
    for (int k = 0; k < 12; ++k)
        m.stay(noteName(k).upToFirstOccurrenceOf("0", false, false), [root, k] { return *root == k; }, [this, root, k, highlight] {
            *root = k;
            if (highlight >= 3) setHighlight(highlight, k);
        });
    m.column().header("Encaixar na escala");
    option(m, "Encaixar as notas do piano roll", "", "piano.ajustar", false);
    m.sub("Encaixar o que chega por MIDI", [this](MenuBuilder& s) {
        const int now = prefs::number("piano.ajustar.midi", 0);
        const auto put = [&](const char* name, int which) { s.tick(name, now == which, [this, now, which] { setOption("piano.ajustar.midi", now == which ? 0 : which); }); };
        put("Todos os aparelhos", 1);
        put("Teclado do computador", 2);
    });
    m.header("Escala");
    const auto put = [&](const char* name, int which) { m.radio(name, highlight == which, [this, root, which] { setHighlight(which, *root); }); };
    put("Padrão", 0);
    put("Teclas pretas", 1);
    put("Automática", 2);
    m.line();
    for (int i = 0; i < scales::kChromatic; ++i) put(scales::kScales[static_cast<size_t>(i)].name, 3 + i);
}

void PianoRoll::fillColours(MenuBuilder& m) {
    m.header("Paleta")
        .item("Editar a paleta…", [this] { colourMenu(); })
        .item("Salvar modelo como…", [this] { host.save("Salvar modelo", "Cores", "zcolors", [this](const juce::File& f) { savePalette(f); }); })
        .item("Procurar modelos…", [this] { host.open("Abrir modelo", kPalettes, [this](const juce::File& f) { loadPalette(f); }); })
        .header("Modelos")
        .item("Padrão (de fábrica)", [this] { noteColours::reset(false); repaint(); })
        .item("Alto contraste (de fábrica)", [this] { noteColours::reset(true); repaint(); });
    for (const auto& f : host.folder.getChildFile("cores").findChildFiles(juce::File::findFiles, false, kPalettes)) m.item(f.getFileNameWithoutExtension(), [this, f] { loadPalette(f); });
}
void PianoRoll::savePalette(const juce::File& file) {
    juce::Array<juce::var> list;
    for (int i = 0; i < 16; ++i) list.add(noteColours::get(i).toDisplayString(false));
    file.getParentDirectory().createDirectory();
    const bool ok = file.replaceWithText(juce::JSON::toString(juce::var(list)));
    if (onMessage) onMessage(ok ? i18n::tr("Salvo: ") + file.getFileName() : utf8("Não foi possível salvar o arquivo."));
}
void PianoRoll::loadPalette(const juce::File& file) {
    const auto list = file.getSize() < 65536 ? juce::JSON::parse(file) : juce::var();
    if (!list.isArray() || list.size() != 16) {
        if (onMessage) onMessage(utf8("Este arquivo não tem uma paleta de cores."));
        return;
    }
    for (int i = 0; i < 16; ++i) noteColours::set(i, juce::Colour::fromString("ff" + list[i].toString().getLastCharacters(6)));
    repaint();
}
void PianoRoll::saveKeyNames(const juce::File& file) {
    auto o = std::make_unique<juce::DynamicObject>();
    for (const auto& [key, name] : project_.channels[static_cast<size_t>(channel())].keyNames) o->setProperty(juce::Identifier("k" + juce::String(key)), name);
    file.getParentDirectory().createDirectory();
    const bool ok = file.replaceWithText(juce::JSON::toString(juce::var(o.release())));
    if (onMessage) onMessage(ok ? i18n::tr("Salvo: ") + file.getFileName() : utf8("Não foi possível salvar o arquivo."));
}
void PianoRoll::loadKeyNames(const juce::File& file) {
    const auto saved = file.getSize() < 65536 ? juce::JSON::parse(file) : juce::var();
    std::map<int, juce::String> names;
    if (const auto* o = saved.getDynamicObject())
        for (const auto& p : o->getProperties())
            if (const int key = p.name.toString().substring(1).getIntValue(); p.name.toString().startsWithChar('k') && key >= 0 && key < edit::kKeys)
                names[key] = p.value.toString().substring(0, 64);
    if (names.empty()) {
        if (onMessage) onMessage(utf8("Este arquivo não tem nomes de teclas."));
        return;
    }
    edit([&] { project_.channels[static_cast<size_t>(channel())].keyNames = std::move(names); });
}

/** A paleta: um clique escolhe a cor das notas novas; o botão direito muda a cor. */
void PianoRoll::colourMenu() {
    auto grid = std::make_unique<ColourGrid>();
    grid->now = colour_;
    grid->choose = [this](int i) {
        colour_ = i;
        repaint();
    };
    grid->change = [this](int i) { editColour(i); };
    MenuBuilder m;
    m.menu.addCustomItem(1, std::move(grid));
    m.showUnder(*this, areas().corner);
}
void PianoRoll::editColour(int index) {
    if (!palette::choose()) return;
    palette::choose()(noteColours::get(index), this, [this, index](juce::Colour c) {
        noteColours::set(index, c);
        repaint();
    });
}
void PianoRoll::flipLane() { setOption("piano.faixa.oculta", !o_.laneHidden); }

void PianoRoll::fillGhosts(MenuBuilder& m) {
    m.header("Canais fantasmas")
        .item("Todos", [this] { setOption("piano.fantasmas.fora", juce::Array<juce::var>()); })
        .item("Nenhum", [this] {
            juce::Array<juce::var> all;
            for (const auto& c : project_.channels) all.add(c.id);
            setOption("piano.fantasmas.fora", all);
        })
        .line();
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
        if (c == channel()) continue;
        const int id = project_.channels[static_cast<size_t>(c)].id;
        m.tick(project_.channels[static_cast<size_t>(c)].name, !o_.hiddenGhosts.contains(id), [this, id] {
            auto hidden = o_.hiddenGhosts;
            if (hidden.contains(id)) hidden.removeAllInstancesOf(id);
            else hidden.add(id);
            setOption("piano.fantasmas.fora", hidden);
        });
    }
}

// ---------------- encaixe, seleção, grupo e zoom ----------------

void PianoRoll::setSnapKind(snap::Kind kind) {
    snap_ = kind;
    prefs::set("piano.encaixe", static_cast<int>(kind));
    repaint();
}
void PianoRoll::fillSnap(MenuBuilder& m) {
    const auto put = [&](const char* name, snap::Kind kind) { m.radio(name, snap_ == kind, [this, kind] { setSnapKind(kind); }); };
    put("Principal", snap::Main);
    m.line();
    for (const auto& c : snap::kChoices) {
        if (c.kind == snap::None) m.line();
        put(c.name, c.kind);
    }
    m.line();
    put("Eventos", snap::Events);
    put("Marcadores", snap::Markers);
}
/** O botão direito no ímã: o tamanho das notas novas. */
void PianoRoll::fillLengths(MenuBuilder& m) {
    const auto meter = project_.meterOf(project_.pattern());
    m.header("Tamanhos prontos de nota");
    for (const auto& c : snap::kChoices) {
        if (c.kind < snap::Step6) continue;
        const float size = snap::size(c.kind, stepWidth_, meter.beatSteps(), meter.barSteps());
        m.radio(c.name, std::abs(last_.length - size) < kNear, [this, size] { last_.length = size; });
    }
}

void PianoRoll::fillSelect(MenuBuilder& m) {
    const bool time = timeChosen(), some = !selection_.empty();
    m.item("Desfazer a seleção", "Ctrl+D", [this] { deselect(); }, some || time)
        .item("Selecionar tudo", "Ctrl+A", [this] { selectAll(); })
        .item("Selecionar uma ao acaso", "Shift+R", [this] { pickNotes(tools::Pick::One); })
        .item("Selecionar mais ao acaso", "Shift+M", [this] { pickNotes(tools::Pick::More); })
        .item("Selecionar pela cor", "Shift+C", [this] { pickNotes(tools::Pick::Colour); })
        .item("Selecionar as fora do tempo", "Shift+O", [this] { pickNotes(tools::Pick::Odd); })
        .item("Selecionar as silenciadas", [this] { pickNotes(tools::Pick::Muted); })
        .item("Selecionar as sobrepostas", [this] { pickNotes(tools::Pick::Overlapping); })
        .item("Selecionar as empilhadas", [this] { pickNotes(tools::Pick::Stacked); })
        .item("Inverter a seleção", "Shift+I", [this] { select(tools::inverted(notes(), selection_, channel())); })
        .line()
        .item("Selecionar o tempo da seleção", "Ctrl+Enter", [this] { selectTimeAround(); })
        .item("Selecionar o tempo anterior", "Ctrl+Left", [this] { moveTime(-1); }, time)
        .item("Selecionar o próximo tempo", "Ctrl+Right", [this] { moveTime(1); }, time)
        .line();
    option(m, "Laço mágico", "", "piano.laco", false);
}
void PianoRoll::pickNotes(tools::Pick what) { select(tools::pick(notes(), selection_, channel(), what, juce::Random::getSystemRandom().nextInt64(), colour_)); }

void PianoRoll::fillGroup(MenuBuilder& m) {
    m.item("Agrupar", "Shift+G", [this] { groupNotes(true); }).item("Desagrupar", "Alt+G", [this] { groupNotes(false); });
}
void PianoRoll::groupNotes(bool together) {
    if (targets().empty()) return;
    edit([&] {
        if (together) tools::group(notes(), targets());
        else tools::ungroup(notes(), targets());
    });
}

void PianoRoll::zoomBy(float times) { zoomTo(stepWidth_ * times, static_cast<float>(areas().grid.getCentreX())); }
/** O zoom de uma bateria de passos: quadrados grandes, e o pincel de passos na mão. */
void PianoRoll::zoomSteps() {
    zoomTo(32, static_cast<float>(kKeysWidth));
    rowsTo(kRowHeight, areas().grid.getCentreY());
    setTool(Tool::Drums);
}
void PianoRoll::fillZoom(MenuBuilder& m) {
    m.item("Aumentar o zoom", "PgUp", [this] { zoomBy(kZoomStep); }).item("Diminuir o zoom", "PgDn", [this] { zoomBy(1 / kZoomStep); }).line();
    for (int i = 0; i < 3; ++i) m.item(utf8("Zoom rápido ") + juce::String(i + 1), ("Shift+" + juce::String(i + 1)).toRawUTF8(), [this, i] { quickZoom(i); });
    m.line()
        .item("Afastar até ver tudo", "Shift+4", [this] { zoomFar(); })
        .item("Zoom na seleção", "Shift+5", [this] { zoomOnSelection(); }, !selection_.empty() || timeChosen())
        .line()
        .item("Zoom de bateria de passos", "Shift+6", [this] { zoomSteps(); });
}
void PianoRoll::quickZoom(int which) {
    static constexpr float kWidths[] = {3, 12, 24};
    zoomTo(kWidths[juce::jlimit(0, 2, which)], static_cast<float>(areas().grid.getCentreX()));
}

// ---------------- marcadores ----------------

void PianoRoll::fillMarkers(MenuBuilder& m) {
    const bool time = timeChosen();
    m.item("Adicionar um…", "Alt+T", [this] { addMarker(); })
        .item("Adicionar automático", "Ctrl+T", [this] { autoMarker(); })
        .item("Adicionar dois…", [this] { addMarkers(0); }, time)
        .sub("Adicionar um a cada", [this](MenuBuilder& s) {
            for (const auto& [name, bars] : {std::pair<const char*, int>{"Compasso", 1}, {"2 compassos", 2}, {"4 compassos", 4}, {"8 compassos", 8}}) s.item(name, [this, bars = bars] { addMarkers(bars); });
        }, time)
        .item("Adicionar mudança de compasso…", "Shift+Alt+T", [this] { addSignature(); })
        .sub("Adicionar marcador de tom", [this](MenuBuilder& s) {
            fillKeys(s, std::make_shared<int>(o_.root), o_.highlight, false, [this](int root, int highlight) { addKey(root, highlight); });
        })
        .item("Excluir", [this] { removeMarkers(); }, !markers().empty());
}
/** O botão direito numa etiqueta da régua. */
void PianoRoll::markerMenu(int index) {
    if (index < 0 || index >= static_cast<int>(markers().size())) return;
    const auto marker = markers()[static_cast<size_t>(index)];
    const auto set = [this, index](Marker::Kind kind) {
        return [this, index, kind] {
            edit([&] {
                auto& now = markers()[static_cast<size_t>(index)];
                now.kind = kind;
                now.a = now.b = 0;
            });
        };
    };
    MenuBuilder m;
    m.item("Adicionar marcador…", [this, at = marker.step] { addMarkerAt(at); }).item("Adicionar compasso…", [this, at = marker.step] { addSignatureAt(at, -1); });
    m.header(markerText(marker) + (marker.kind == Marker::Key ? " - " + i18n::tr("Tom/escala") : juce::String()) + " " + i18n::tr("em") + " " + project_.placeText(marker.step, Mode::Pattern))
        .item("Excluir", [this, index] { edit([&] { markers().erase(markers().begin() + index); }); })
        .item("Renomear…", [this, index] { nameMarker(index); })
        .line()
        .item("Mover o conteúdo para a esquerda", [this, index] { moveContent(index, -1); }, index > 0)
        .item("Mover o conteúdo para a direita", [this, index] { moveContent(index, 1); }, index + 1 < static_cast<int>(markers().size()))
        .header("Ação");
    m.radio("Nenhuma", marker.kind == Marker::Name, set(Marker::Name))
        .radio("Tamanho do pattern", marker.kind == Marker::Length, set(Marker::Length))
        .radio("Fórmula de compasso", marker.kind == Marker::Signature, [this, index, at = marker.step] { addSignatureAt(at, index); })
        .radio("Começar a gravar", marker.kind == Marker::StartRecording, set(Marker::StartRecording))
        .radio("Parar de gravar", marker.kind == Marker::StopRecording, set(Marker::StopRecording))
        .sub("Tom/escala", [&](MenuBuilder& s) {
            const bool key = marker.kind == Marker::Key;
            fillKeys(s, std::make_shared<int>(key ? marker.a : o_.root), key ? marker.b : -1, false, [this, index](int root, int highlight) {
                edit([&] {
                    auto& now = markers()[static_cast<size_t>(index)];
                    now = {now.step, {}, Marker::Key, root, highlight};
                });
            });
        });
    m.show();
}
void PianoRoll::loopMenu() {
    MenuBuilder m;
    fillLoop(m);
    m.show();
}
void PianoRoll::fillLoop(MenuBuilder& m) {
    looping::fillPoint(m, project_, channel(), [this](const std::function<void()>& how) { edit(how); });
}

// ---------------- canais e controles ----------------

void PianoRoll::showChannels(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed) {
    MenuBuilder m;
    fillChannels(m);
    m.showUnder(owner, under, [closed = std::move(closed)](int) { if (closed) closed(); });
}
/** Os canais com notas neste pattern e, embaixo, todos, separados pelos grupos do rack. */
void PianoRoll::fillChannels(MenuBuilder& m) {
    if (project_.channels.empty()) return;
    const auto& now = project_.channels[static_cast<size_t>(channel())];
    const auto listed = [&](int c) { return !o_.sameType || project_.channels[static_cast<size_t>(c)].config.type == now.config.type; };
    const auto go = [this](int c) { return [this, c] { if (onChannel) onChannel(c); }; };
    std::vector<int> with;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
        if (listed(c) && std::any_of(notes().begin(), notes().end(), [c](const zest::Note& n) { return n.channel == c; })) with.push_back(c);
    if (!with.empty()) {
        m.header("Pattern atual");
        for (const int c : with) m.tick(project_.channels[static_cast<size_t>(c)].name, true, go(c));
    }
    juce::StringArray groups;
    for (const auto& c : project_.channels) groups.addIfNotAlreadyThere(c.group);
    for (const auto& group : groups) {
        bool started = false;
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
            if (project_.channels[static_cast<size_t>(c)].group != group || !listed(c)) continue;
            if (!started) m.header(group.isEmpty() ? juce::String("Sem grupo") : group);
            started = true;
            m.pick(project_.channels[static_cast<size_t>(c)].name, c == channel(), "", go(c));
        }
    }
    m.line();
    option(m, "Localizar sozinho", "", "piano.canal.localizar", false);
    option(m, "Só mostrar canais do mesmo tipo", "", "piano.canal.tipo", false);
}
void PianoRoll::nextChannel(int by, bool all) {
    const int count = static_cast<int>(project_.channels.size());
    if (count < 2 || !onChannel) return;
    for (int i = 1; i <= count; ++i) {
        const int c = ((channel() + by * i) % count + count) % count;
        if (!all && std::none_of(notes().begin(), notes().end(), [c](const zest::Note& n) { return n.channel == c; })) continue;
        if (c != channel()) onChannel(c);
        return;
    }
}

juce::String PianoRoll::laneName(int level) const { return i18n::tr(utf8(kLaneNames[juce::jlimit(0, static_cast<int>(kRepeatLevel), level)])); }
void PianoRoll::setLevel(int level) {
    level_ = level;
    prefs::set("piano.controle", level);
    repaint();
}
void PianoRoll::fillLevels(MenuBuilder& m) {
    m.header("Propriedades das notas");
    for (int i = 0; i <= kRepeatLevel; ++i) m.pick(kLaneNames[i], level_ == i, "", [this, i] { setLevel(i); });
}
void PianoRoll::showLevels(juce::Component*) {
    MenuBuilder m;
    fillLevels(m);
    levelsOpen_ = true;
    repaint(areas().control);
    m.showUnder(*this, areas().control, [safe = SafePointer<PianoRoll>(this)](int) {
        if (safe == nullptr) return;
        safe->levelsOpen_ = false;
        safe->repaint(safe->areas().control);
    });
}
/** O valor da faixa de controle escrito como na nota. */
juce::String PianoRoll::laneText(float value) const {
    if (level_ == kRepeatLevel) return i18n::tr(utf8(kRepeats[juce::jlimit(0, static_cast<int>(std::size(kRepeats)) - 1, juce::roundToInt(value * static_cast<float>(std::size(kRepeats) - 1)))].name));
    if (level_ == tools::Pan) return i18n::tr(sideText(value * 2 - 1));
    if (level_ == tools::Fine) return i18n::tr(centsText((value * 2 - 1) * zest::kMostFine));
    return juce::String(juce::roundToInt(value * 127 / 1.27f)) + "%";
}

// ---------------- teclado ----------------

void PianoRoll::keyMenu(int key) {
    heard_ = key; // fica acesa enquanto o menu está aberto
    repaint(areas().keys);
    MenuBuilder m;
    m.item(i18n::tr("Renomear") + " " + noteName(key), [this, key] { nameKey(key); }).line();
    fillKeyboard(m);
    m.show(nullptr, [safe = SafePointer<PianoRoll>(this)](int) {
        if (safe == nullptr) return;
        safe->heard_ = -1;
        safe->repaint();
    });
}
void PianoRoll::nameKey(int key) {
    if (host.names == nullptr) return;
    const int c = channel();
    const auto names = [this, c](int k) {
        const auto& all = project_.channels[static_cast<size_t>(juce::jmin(c, static_cast<int>(project_.channels.size()) - 1))].keyNames;
        const auto found = all.find(k);
        return found != all.end() ? found->second : juce::String();
    };
    auto* parent = host.names->getParentComponent();
    const auto spot = parent == nullptr ? juce::Point<int>() : parent->getLocalPoint(this, juce::Point<int>(kKeysWidth + 16, yFor(key) + 10));
    host.names->openKey(spot, {key, [](int k) { return noteName(k); }, names}, [safe = SafePointer<PianoRoll>(this), c](const juce::String& name, int k) {
        if (safe == nullptr || c >= static_cast<int>(safe->project_.channels.size())) return;
        safe->edit([&] {
            auto& all = safe->project_.channels[static_cast<size_t>(c)].keyNames;
            if (name.isEmpty()) all.erase(k);
            else all[k] = name;
        });
    });
}

/** F3, ou o botão do meio com o direito: as ferramentas e o menu de opções inteiro onde o mouse está. */
void PianoRoll::contextMenu() {
    drag_ = {};
    stopTimer();
    MenuBuilder m;
    m.header("Modo");
    for (int i = 0; i < kTools; ++i) m.picture(kToolbox[i].icon, kToolbox[i].name, static_cast<int>(tool_) == i, [this, i] { setTool(static_cast<Tool>(i)); });
    m.column();
    fillOptions(m);
    m.show();
}

// ---------------- janelas ----------------

void PianoRoll::openTool(Box which) {
    if (host.dialogs == nullptr || project_.channels.empty()) return;
    lastBox_ = static_cast<int>(which);
    if (auto window = makeToolWindow(*this, which)) host.dialogs->show(std::move(window));
}
void PianoRoll::runScript(int which) {
    if (host.dialogs == nullptr || which < 0 || project_.channels.empty()) return;
    lastScript_ = which;
    host.dialogs->show(makeScriptWindow(*this, which));
}
void PianoRoll::noteBox(int note) {
    if (host.dialogs == nullptr || note < 0 || note >= static_cast<int>(notes().size())) return;
    host.dialogs->show(makeNoteWindow(*this, note));
}

// ---------------- pequenas mudanças ----------------

void PianoRoll::cutNotes() {
    if (targets().empty()) return;
    copyNotes();
    deleteChosen();
}
/** As notas escolhidas ou, sem nenhuma, todas as do canal. */
void PianoRoll::deleteChosen() {
    const auto which = targets();
    if (!which.empty()) edit([&] { deleteNotes(which); });
}
void PianoRoll::changeColour() {
    onTargets([this](zest::Note& n) { n.colour = colour_; });
}
/** Todas do tamanho de uma divisão do encaixe. */
void PianoRoll::discardLengths() {
    onTargets([size = snap()](zest::Note& n) { n.length = juce::jmin(n.length, size); });
}

// ---------------- atalhos ----------------

bool PianoRoll::keyPressed(const juce::KeyPress& key) {
    if (project_.channels.empty()) return false;
    using K = juce::KeyPress;
    using P = PianoRoll;
    enum { C = 1, S = 2, A = 4 };
    static const struct {
        int key, mods;
        void (*run)(P&);
    } shortcuts[] = {
        // ferramentas; com o teclado tocando notas, só com Shift
        {'P', 0, [](P& p) { p.setTool(Tool::Draw); }},
        {'B', 0, [](P& p) { p.setTool(Tool::Paint); }},
        {'N', 0, [](P& p) { p.setTool(Tool::Drums); }},
        {'D', 0, [](P& p) { p.setTool(Tool::Delete); }},
        {'T', 0, [](P& p) { p.setTool(Tool::Mute); }},
        {'C', 0, [](P& p) { p.setTool(Tool::Slice); }},
        {'E', 0, [](P& p) { p.setTool(Tool::Select); }},
        {'Z', 0, [](P& p) { p.setTool(Tool::Zoom); }},
        {'Y', 0, [](P& p) { p.setTool(Tool::Playback); }},
        {'P', S, [](P& p) { p.setTool(Tool::Draw); }},
        {'B', S, [](P& p) { p.setTool(Tool::Paint); }},
        {'T', S, [](P& p) { p.setTool(Tool::Mute); }},
        {'E', S, [](P& p) { p.setTool(Tool::Select); }},
        {'Z', S, [](P& p) { p.setTool(Tool::Zoom); }},
        {'Y', S, [](P& p) { p.setTool(Tool::Playback); }},
        {'F', 0, [](P& p) { p.setLevel((p.level_ + 1) % (kRepeatLevel + 1)); }},
        {'F', S, [](P& p) { p.setLevel((p.level_ + 1) % (kRepeatLevel + 1)); }},
        {'G', 0, [](P& p) { p.nextChannel(-1, true); }},
        {'K', 0, [](P& p) { p.nextChannel(1, true); }},
        {'K', S, [](P& p) { p.nextChannel(1, true); }},
        {'H', 0, [](P& p) { p.nextChannel(-1, false); }},
        {'J', 0, [](P& p) { p.nextChannel(1, false); }},
        {'H', S, [](P& p) { p.nextChannel(1, false); }},
        {'M', 0, [](P& p) { p.flipKeyboard(); }},
        {'O', 0, [](P& p) { p.porta_ = !p.porta_, p.slide_ = false, p.repaint(); }},
        {'S', 0, [](P& p) { p.slide_ = !p.slide_, p.porta_ = false, p.repaint(); }},
        {'S', S, [](P& p) { p.slide_ = !p.slide_, p.porta_ = false, p.repaint(); }},
        {K::F3Key, 0, [](P& p) { p.contextMenu(); }},
        // editar
        {'X', C, [](P& p) { p.cutNotes(); }},
        {'C', C, [](P& p) { p.copyNotes(); }},
        {'V', C, [](P& p) { p.pasteNotes(); }},
        {'B', C, [](P& p) { p.duplicateNotes(); }},
        {K::deleteKey, 0, [](P& p) { p.deleteChosen(); }},
        {K::leftKey, S, [](P& p) { p.nudge(-p.snap(), 0); }},
        {K::rightKey, S, [](P& p) { p.nudge(p.snap(), 0); }},
        {K::leftKey, S | C, [](P& p) { p.rotateNotes(-1); }},
        {K::rightKey, S | C, [](P& p) { p.rotateNotes(1); }},
        {K::upKey, S, [](P& p) { p.nudge(0, 1); }},
        {K::downKey, S, [](P& p) { p.nudge(0, -1); }},
        {K::upKey, C, [](P& p) { p.nudge(0, 12); }},
        {K::downKey, C, [](P& p) { p.nudge(0, -12); }},
        {K::leftKey, A, [](P& p) { p.nudge(-juce::jmax(tools::kTick, 1 / p.stepWidth_), 0); }},
        {K::rightKey, A, [](P& p) { p.nudge(juce::jmax(tools::kTick, 1 / p.stepWidth_), 0); }},
        {K::upKey, A, [](P& p) { p.nudge(0, 1); }},
        {K::downKey, A, [](P& p) { p.nudge(0, -1); }},
        {'D', S, [](P& p) { p.discardLengths(); }},
        {K::homeKey, C | A, [](P& p) { p.setOption("piano.esquerda", !p.o_.resizeLeft); }},
        {'C', A, [](P& p) { p.changeColour(); }},
        {'M', A, [](P& p) { p.muteNotes(true); }},
        {'M', S | A, [](P& p) { p.muteNotes(false); }},
        {K::insertKey, C, [](P& p) { p.space(true, false); }},
        {K::insertKey, C | A, [](P& p) { p.space(true, true); }},
        {K::deleteKey, C, [](P& p) { p.space(false, false); }},
        // arquivo
        {'M', C, [](P& p) { p.host.open(utf8("Importar arquivo MIDI"), "*.mid;*.midi", [&p](const juce::File& f) { p.loadScore(f); }); }},
        {'M', C | S, [](P& p) { p.host.save(utf8("Exportar como arquivo MIDI"), p.channelName(), "mid", [&p](const juce::File& f) { p.saveScore(f); }); }},
        {'V', C | S, [](P& p) { p.pasteMidi(); }},
        // ferramentas de notas
        {'E', A, [](P& p) { p.openTool(Box::Riff); }},
        {'P', A, [](P& p) { p.openTool(Box::Chords); }},
        {'L', C, [](P& p) { p.legato(); }},
        {'L', A, [](P& p) { p.openTool(Box::Articulate); }},
        {'Q', C, [](P& p) { p.quickQuantize(true); }},
        {'Q', S, [](P& p) { p.quickQuantize(false); }},
        {'Q', A, [](P& p) { p.openTool(Box::Quantize); }},
        {'U', C, [](P& p) { p.quickChop(); }},
        {'U', A, [](P& p) { p.openTool(Box::Chop); }},
        {'G', C, [](P& p) { p.glueNotes(); }},
        {'A', A, [](P& p) { p.openTool(Box::Arpeggiate); }},
        {'S', A, [](P& p) { p.openTool(Box::Strum); }},
        {'F', A, [](P& p) { p.openTool(Box::Flam); }},
        {'W', A, [](P& p) { p.openTool(Box::Claw); }},
        {'K', A, [](P& p) { p.openTool(Box::Limit); }},
        {'Y', A, [](P& p) { p.openTool(Box::Flip); }},
        {'R', A, [](P& p) { p.openTool(Box::Randomize); }},
        {'X', A, [](P& p) { p.openTool(Box::Levels); }},
        {'O', A, [](P& p) { p.openTool(Box::Lfo); }},
        {'Y', C | A, [](P& p) { p.runScript(p.lastScript_); }},
        {'N', S, [](P& p) { p.setStamp(kOneNote); }},
        // exibir
        {'B', A, [](P& p) { p.setOption("piano.guias", !p.o_.helpers); }},
        {'V', A, [](P& p) { p.setOption("piano.fantasmas", !p.o_.ghosts); }},
        {'V', C | A, [](P& p) { p.setOption("piano.fantasmas.editar", !p.o_.editGhosts); }},
        {'N', A, [](P& p) { p.setOption("piano.onda", !p.o_.wave); }},
        {K::returnKey, S, [](P& p) { p.flipLane(); }},
        // selecionar e agrupar
        {'D', C, [](P& p) { p.deselect(); }},
        {'A', C, [](P& p) { p.selectAll(); }},
        {'R', S, [](P& p) { p.pickNotes(tools::Pick::One); }},
        {'M', S, [](P& p) { p.pickNotes(tools::Pick::More); }},
        {'C', S, [](P& p) { p.pickNotes(tools::Pick::Colour); }},
        {'O', S, [](P& p) { p.pickNotes(tools::Pick::Odd); }},
        {'I', S, [](P& p) { p.select(tools::inverted(p.notes(), p.selection_, p.channel())); }},
        {K::returnKey, C, [](P& p) { p.selectTimeAround(); }},
        {K::leftKey, C, [](P& p) { p.moveTime(-1); }},
        {K::rightKey, C, [](P& p) { p.moveTime(1); }},
        {'G', S, [](P& p) { p.groupNotes(true); }},
        {'G', A, [](P& p) { p.groupNotes(false); }},
        // zoom e marcadores
        {K::pageUpKey, 0, [](P& p) { p.zoomBy(kZoomStep); }},
        {K::pageDownKey, 0, [](P& p) { p.zoomBy(1 / kZoomStep); }},
        {'T', A, [](P& p) { p.addMarker(); }},
        {'T', C, [](P& p) { p.autoMarker(); }},
        {'T', S | A, [](P& p) { p.addSignature(); }},
    };
    int code = key.getKeyCode();
    if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
    const int held = modifiersOf(key.getModifiers());
    if (held == S)
        switch (typedDigit(key)) {
            case 0: showStep(playhead_ >= 0 ? playhead_ : start_); return true;
            case 1:
            case 2:
            case 3: quickZoom(typedDigit(key) - 1); return true;
            case 4: zoomFar(); return true;
            case 5: zoomOnSelection(); return true;
            case 6: zoomSteps(); return true;
            default: break;
        }
    if (held == 0 && code >= 'A' && code <= 'Z' && typingActive && typingActive()) return false; // as letras são notas
    for (const auto& s : shortcuts)
        if (s.key == code && s.mods == held) {
            s.run(*this);
            return true;
        }
    return false;
}
/** Entre as teclas do piano e a lista de nomes. */
void PianoRoll::flipKeyboard() {
    if (o_.keyboard != 4) prefs::set("piano.teclado.antes", o_.keyboard);
    setOption("piano.teclado", o_.keyboard == 4 ? prefs::number("piano.teclado.antes", 1) : 4);
}
