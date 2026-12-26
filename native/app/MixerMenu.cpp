// Os menus do mixer, as ferramentas do título e os atalhos.
#include "Arrange.hpp"
#include "Ask.hpp"
#include "Look.hpp"
#include "Mixer.hpp"
#include "MixerInspector.hpp"
#include "MixerTitle.hpp"
#include "Prefs.hpp"

using mixer::Link;
using theme::utf8;

namespace {
struct LayoutName {
    mixer::Layout layout;
    const char* name;
};
constexpr LayoutName kNames[] = {{mixer::Layout::Compact, "Compacto"}, {mixer::Layout::Compact2, "Compacto 2"}, {mixer::Layout::CompactAlt, "Compacto alternativo"}, {mixer::Layout::Wide, "Largo"},
                                 {mixer::Layout::Wide2, "Largo 2"}, {mixer::Layout::Wide3, "Largo 3"}, {mixer::Layout::WideAlt, "Largo alternativo"}, {mixer::Layout::Large, "Extra grande"}};
const char* nameOf(mixer::Layout layout) {
    for (const auto& n : kNames)
        if (n.layout == layout) return n.name;
    return "";
}
/** Os projetos guardados de canais, para pôr de novo. */
juce::Array<juce::File> states() {
    if (prefs::store().file == juce::File()) return {};
    auto files = prefs::store().file.getParentDirectory().getChildFile("presets").getChildFile("mixer").findChildFiles(juce::File::findFiles, false, "*.zestmix");
    files.sort();
    return files;
}
} // namespace

// ---------------- título ----------------

void Mixer::buildTools() {
    buttons_ = std::make_unique<Tools>();
    auto& t = *buttons_;
    const juce::Colour yellow(0xffffbc40), green(0xffa8e44a), blue(0xff6fc4ff);
    prepareTool(tools_, t.touch, "touch", yellow, i18n::tr(utf8("Controle com vários toques")));
    prepareTool(tools_, t.waves, "wave", green, i18n::tr("Ver as formas de onda") + "\tAlt+W");
    prepareTool(tools_, t.extra, "stereo", blue, i18n::tr(utf8("Ver os controles extras de volume e estéreo")));
    prepareTool(tools_, t.inspector, "inspector", yellow, i18n::tr("Ver ou trocar de lado o inspetor") + "\tCtrl+Enter");
    prepareTool(tools_, t.plus, "plustrack", yellow, i18n::tr("Pôr um canal novo depois do escolhido"));
    int x = 10;
    for (auto* b : {&t.touch, &t.waves, &t.extra, &t.inspector, &t.plus}) {
        b->setBounds(x - 10, 0, 21, 21);
        x += b == &t.waves ? 23 : b == &t.touch ? 22 : 21;
    }
    t.touch.onClick = [this] { setOption("mixer.toques", !o_.touch); };
    t.waves.onClick = [this] { setOption("mixer.ondas", !o_.waves); };
    t.extra.onClick = [this] { setOption("mixer.extra", !o_.extra); };
    t.inspector.onClick = [this] { setOption("mixer.inspetor", !o_.inspector); };
    t.inspector.onMenu = [this] { setOption("mixer.inspetor.esquerda", !o_.left); };
    t.plus.onClick = [this] { addAfter(1); };
    t.plus.onMenu = [this] {
        MenuBuilder m;
        fillAdd(m);
        m.showAt(buttons_->plus, {21, 0});
    };
    t.name.setTooltip(i18n::tr(utf8("Disposição do mixer")));
    t.name.setBounds(111, 0, 82, 21);
    t.name.onClick = [this] {
        MenuBuilder m;
        fillLayouts(m);
        buttons_->name.open = true;
        m.showAt(buttons_->name, {-2, 21}, [safe = self_](int) {
            if (safe == nullptr) return;
            safe->buttons_->name.open = false;
            safe->buttons_->name.repaint();
        });
    };
    tools_.addAndMakeVisible(t.name);
    tools_.setSize(193, 21);
}

void Mixer::syncTools() {
    if (buttons_ == nullptr) return;
    auto& t = *buttons_;
    t.touch.setToggleState(o_.touch, juce::dontSendNotification);
    t.waves.setToggleState(o_.waves, juce::dontSendNotification);
    t.extra.setToggleState(o_.extra, juce::dontSendNotification);
    t.inspector.setToggleState(o_.inspector, juce::dontSendNotification);
    t.plus.setEnabled(project_.strips < zest::kInserts - 1);
    t.name.text = i18n::tr(nameOf(o_.layout));
    t.name.repaint();
}

void Mixer::fillLayouts(MenuBuilder& m) {
    for (const auto& n : kNames) {
        if (n.layout == mixer::Layout::Wide || n.layout == mixer::Layout::Large) m.line();
        m.pick(n.name, n.layout == o_.layout, "", [this, layout = n.layout] { setLayout(layout); });
    }
}

void Mixer::fillAdd(MenuBuilder& m) {
    const bool room = project_.strips < zest::kInserts - 1;
    m.item("Pôr um", [this] { addAfter(1); }, room)
        .item(utf8("Pôr vários…"), [this] { askCount(i18n::tr(utf8("Quantos canais pôr")), [this](int n) { addAfter(n); }); }, room)
        .sub("Pôr com um estado salvo", [this](MenuBuilder& s) {
            const int at = selected() == zest::kCurrent ? 1 : selected() + 1;
            for (const auto& file : states()) s.item(file.getFileNameWithoutExtension(), [this, file, at] { loadState(file, at); });
            s.item(utf8("Procurar…"), [this, at] { openState(at); });
        }, room);
}

// ---------------- opções ----------------

void Mixer::option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback) {
    const bool on = prefs::flag(pref, fallback);
    m.tick(text, shortcut, on, [this, pref, on] { setOption(pref, !on); });
}

void Mixer::fillView(MenuBuilder& m) {
    option(m, "Formas de onda", "Alt+W", "mixer.ondas", false);
    option(m, "Nomes no alto", "", "mixer.nomes.alto", false);
    option(m, "Cabos dos envios", "", "mixer.cabos", true);
    option(m, "Lista de efeitos compacta", "", "mixer.lista.compacta", true);
    option(m, "Letra pequena na lista de efeitos", "", "mixer.lista.miuda", false);
    option(m, "Inspetor do lado esquerdo", "", "mixer.inspetor.esquerda", false);
    m.sub("Mixer colorido", [this](MenuBuilder& s) {
        s.radio("Desligado", o_.colour == 0, [this] { setOption("mixer.cores", 0); })
            .radio("Pouco¦cor", o_.colour == 1, [this] { setOption("mixer.cores", 1); })
            .radio("Médio¦cor", o_.colour == 2, [this] { setOption("mixer.cores", 2); })
            .radio("Muito¦cor", o_.colour == 3, [this] { setOption("mixer.cores", 3); });
    });
    option(m, "Outro destaque para o canal escolhido", "", "mixer.destaque", false);
    option(m, "Linhas entre os canais", "", "mixer.linhas", true);
    option(m, "Sempre mostrar o nível das entradas", "", "mixer.niveis.entrada", true);
}

void Mixer::fillOptions(MenuBuilder& m) {
    m.keysOf(keys::Place::Mixer);
    m.header("Opções")
        .sub("Gravação em disco", [this](MenuBuilder& s) {
            Chosen armed;
            for (int i = 0; i < zest::kStrips; ++i)
                if (insertAt(i).armed) armed.push_back(i);
            s.item("Exportar os canais armados em wave…", "Alt+R", [this, armed] { if (host.render) host.render(armed); }, !armed.empty())
                .item("Exportar os canais escolhidos em wave…", "Shift+Alt+R", [this] { if (host.render) host.render(chosen_); });
            if (host.fillTakes) host.fillTakes(s);
        })
        .sub("Compensação do atraso dos plugins", [this](MenuBuilder& s) {
            s.item("Zerar o atraso manual de todos os canais", [this] { edit([&] { for (auto& m2 : project_.inserts) m2.delay = 0; }); })
                .line()
                .tick("Automática", project_.automaticDelay, [this] { edit([&] { project_.automaticDelay = !project_.automaticDelay; }); })
                .tick("Compensar as automações", project_.lateAutomation, [this] { edit([&] { project_.lateAutomation = !project_.lateAutomation; }); });
        })
        .sub("Exibir", [this](MenuBuilder& s) { fillView(s); })
        .tick("Janela separada", host.detached && host.detached(), [this] { if (host.detach) host.detach(!(host.detached && host.detached())); })
        .line()
        .item("Remover os canais sem uso¦menu", [this] { trimTracks(); });
    fillStrip(m, selected(), false);
}

// ---------------- o menu de um canal ----------------

/** Liga os outros escolhidos a este canal, ou este a eles. */
void Mixer::linkTracks(int insert, bool into, Link how, bool only) {
    edit([&] {
        bool first = only;
        for (const int i : chosen_) {
            if (i == insert) continue;
            if (into) mixer::connect(project_, i, insert, how, only);
            else {
                mixer::connect(project_, insert, i, how, first); // só o primeiro tira as saídas de antes
                first = false;
            }
        }
    });
}

void Mixer::fillTrackRouting(MenuBuilder& m, int insert) {
    m.header("Os escolhidos para este canal")
        .item("Mandar os escolhidos para este", [this, insert] { linkTracks(insert, true, Link::Send, false); })
        .item("Mandar os escolhidos só para este", [this, insert] { linkTracks(insert, true, Link::Send, true); })
        .line()
        .item("Os escolhidos comandam este (sidechain)", [this, insert] { linkTracks(insert, true, Link::Key, false); })
        .item("Os escolhidos só comandam este (sidechain)", [this, insert] { linkTracks(insert, true, Link::Key, true); })
        .line()
        .item("Criar um submix…", [this, insert] { createGroup(true, insert); }, insert != 0)
        .column()
        .header("Este canal para os escolhidos")
        .item("Mandar este para os escolhidos", [this, insert] { linkTracks(insert, false, Link::Send, false); })
        .item("Mandar este só para os escolhidos", [this, insert] { linkTracks(insert, false, Link::Send, true); })
        .line()
        .item("Este comanda os escolhidos (sidechain)", [this, insert] { linkTracks(insert, false, Link::Key, false); })
        .item("Este só comanda os escolhidos (sidechain)", [this, insert] { linkTracks(insert, false, Link::Key, true); });
}

void Mixer::fillStrip(MenuBuilder& m, int insert, bool tinted) {
    m.keysOf(keys::Place::Mixer);
    const auto& it = insertAt(insert);
    const bool many = chosen_.size() > 1, plain = insert != 0 && insert != zest::kCurrent;
    const auto pointOf = pointFor(insert, mixer::Part::Meter);
    if (tinted && it.colour != 0) m.tint(juce::Colour(it.colour).withAlpha(1.0f));
    if (many) m.header(i18n::tr("Canais do mixer (# escolhidos)").replace("#", juce::String(static_cast<int>(chosen_.size()))));
    else m.header(i18n::tr("Canal do mixer (#)").replace("#", project_.insertName(insert)));
    m.item("Renomear, colorir e escolher o ícone…", "F2", [this, pointOf] { nameTracks(pointOf); })
        .item("Mudar a cor…", [this] { colourTracks(false); })
        .item("Cor aleatória", [this] { colourTracks(true); })
        .item("Degradê de cores…", [this] {
            const auto first = insertAt(chosen_.front()).colour, last = insertAt(chosen_.back()).colour;
            palette::chooseDrawn(juce::Colour(last), this, [safe = self_, first](juce::Colour c) {
                if (safe != nullptr) safe->edit([&] { mixer::gradient(safe->project_, safe->chosen_, first == 0 ? mixer::kHead.getARGB() : first, c.isTransparent() ? mixer::kHead.getARGB() : c.getARGB()); });
            });
        }, many)
        .item("Mudar o ícone…", [this] { drawTracks(); })
        .item("Ligar a pistas de áudio novas", [this] {
            edit([&] { for (const int i : chosen_) if (i != 0 && i != zest::kCurrent) arrange::linkAudio(project_, arrange::emptyTrack(project_), i); }, true);
        }, plain)
        .item("Desligar das pistas de áudio", [this] {
            edit([&] {
                for (auto& t : project_.tracks)
                    if (t.mode == TrackInfo::Audio && std::binary_search(chosen_.begin(), chosen_.end(), t.target)) t.mode = TrackInfo::Free, t.target = 0;
            }, true);
        }, std::any_of(project_.tracks.begin(), project_.tracks.end(), [this](const TrackInfo& t) { return t.mode == TrackInfo::Audio && std::binary_search(chosen_.begin(), chosen_.end(), t.target); }))
        .line()
        .sub("Arquivo¦mixer", [this](MenuBuilder& s) {
            s.item("Abrir o estado de um canal…", [this] { openState(-1); })
                .item("Salvar o estado do canal como…", "Shift+Ctrl+S", [this] { saveState(); });
            const auto files = states();
            if (files.isEmpty()) return;
            s.header("Estados");
            for (const auto& file : files) s.item(file.getFileNameWithoutExtension(), [this, file] { loadState(file, -1); });
        })
        .item("Abrir o editor de áudio", "Ctrl+E", [this, insert] { if (host.openEditor) host.openEditor(insert, false); })
        .item("Abrir o editor de áudio e gravar", "Shift+E", [this, insert] { if (host.openEditor) host.openEditor(insert, true); })
        .line()
        .item("Voltar os canais escolhidos ao padrão", [this] { resetTracks(); })
        .header("Ligações")
        .sub("Canais do rack", [this](MenuBuilder& s) {
            s.item("Mandar os canais escolhidos para este", "Ctrl+L", [this] { routeChannels(false); })
                .item("Mandar os canais escolhidos a partir deste", "Shift+Ctrl+L", [this] { routeChannels(true); }, selected() != 0);
        }, insert != zest::kCurrent)
        .sub("Canais do mixer", [this, insert](MenuBuilder& s) { fillTrackRouting(s, insert); }, many && insert != zest::kCurrent)
        .sub("Selecionar", [this, insert](MenuBuilder& s) {
            s.item("Os canais do rack que vão para este", "Alt+L", [this, insert] { pickChannels(insert); })
                .line()
                .item("Os canais para onde este vai", [this, insert] { choose(mixer::targets(project_, insert)); }, !mixer::targets(project_, insert).empty())
                .item("Os canais que vão para este", "Ctrl+Alt+L", [this, insert] { choose(mixer::sources(project_, insert)); }, !mixer::sources(project_, insert).empty())
                .line()
                .item("Grupo", [this, insert] { choose(mixer::groupOf(project_, insert)); }, insert != 0 && insert != zest::kCurrent)
                .item("Tudo", "Ctrl+A", [this] {
                    Chosen all;
                    for (int i = 0; i <= project_.strips; ++i) all.push_back(i);
                    choose(all);
                });
        })
        .item("Voltar as ligações dos canais escolhidos ao padrão", [this] { edit([&] { mixer::resetRoutes(project_, chosen_); }); }, plain || many)
        .item("Desligar os canais que vão para os escolhidos", [this] { edit([&] { mixer::unrouteInto(project_, chosen_); }); })
        .line()
        .item("Só os canais escolhidos", "S", [this] { solo(chosen_, false); })
        .item("Só os canais escolhidos e os ligados a eles", "Alt+S", [this] { solo(chosen_, true); })
        .item("Armar os canais escolhidos", [this] { armChosen(true); })
        .item("Desarmar os canais escolhidos", [this] { armChosen(false); });
    m.header("Grupo")
        .tick("Separador", it.divider, [this, insert] { edit([&] { insertAt(insert).divider = !insertAt(insert).divider; }); }, plain)
        .item("Criar um grupo…", [this, insert] { createGroup(false, insert); }, plain)
        .item("Pintar o grupo com a cor deste", [this, insert] { edit([&] { mixer::paintGroup(project_, insert); }); }, plain && mixer::groupOf(project_, insert).size() > 1)
        .header("Disposição")
        .sub("Prender", [this, insert](MenuBuilder& s) {
            const auto now = insertAt(insert).dock;
            const bool master = insert == 0;
            s.radio("À esquerda", now == Dock::Left || (master && now == Dock::Middle), [this] { dockTracks(Dock::Left); })
                .radio("No meio", now == Dock::Middle && !master, [this] { dockTracks(Dock::Middle); }, !master)
                .radio("À direita", now == Dock::Right, [this] { dockTracks(Dock::Right); });
        }, insert != zest::kCurrent)
        .item("Mover para a esquerda¦canal", "Alt+Left", [this] { moveTracks(-1); }, plain)
        .item("Mover para a direita¦canal", "Alt+Right", [this] { moveTracks(1); }, plain)
        .line()
        .item("Apagar¦canal", "Del", [this] { removeTracks(); }, plain)
        .item("Inserir um", [this, insert] { insertTracks(insert, 1, insertAt(insert).dock); }, plain && project_.strips < zest::kInserts - 1)
        .item("Inserir vários…", [this, insert] { askCount(i18n::tr(utf8("Quantos canais pôr")), [this, insert](int n) { insertTracks(insert, n, insertAt(insert).dock); }); }, plain && project_.strips < zest::kInserts - 1)
        .sub("Inserir com um estado salvo", [this, insert](MenuBuilder& s) {
            for (const auto& file : states()) s.item(file.getFileNameWithoutExtension(), [this, file, insert] { loadState(file, insert); });
            s.item("Procurar…", [this, insert] { openState(insert); });
        }, plain && project_.strips < zest::kInserts - 1)
        .line() // o que o FL não tem fica depois de tudo
        .item("Criar um retorno de reverb", [this, insert] { createReturn(insert); }, plain)
        .item("Equalizador com espectro…", [this, insert] { if (host.showEq) host.showEq(insert); });
}

void Mixer::armChosen(bool on) {
    if (!host.arm) return;
    const auto all = chosen_; // armar pode mexer na escolha
    for (const int i : all) host.arm(i, on);
}

void Mixer::fillRouting(MenuBuilder& m, int insert) {
    const bool can = mixer::canReach(project_, selected(), insert);
    const auto link = [this, insert](Link how, bool only) { return [this, insert, how, only] { edit([&] { mixer::connect(project_, selected(), insert, how, only); }); }; };
    m.item("Mandar para este canal", link(Link::Send, false), can)
        .item("Mandar só para este canal", link(Link::Send, true), can)
        .line()
        .item("Comandar este canal (sidechain)", link(Link::Key, false), can)
        .item("Só comandar este canal (sidechain)", link(Link::Key, true), can);
}

void Mixer::fillClock(MenuBuilder& m, int insert) {
    const auto& it = insertAt(insert);
    const auto bypass = [&](const char* text, zest::LatencyBypass how) {
        m.radio(text, it.bypass == how, [this, insert, how] { edit([&] { insertAt(insert).bypass = how; }); });
    };
    m.item("Zerar¦atraso", [this, insert] { edit([&] { insertAt(insert).delay = 0; }); })
        .item("Definir em ms", [this, insert] { askDelay(insert, false, 0); })
        .item("Definir em amostras", [this, insert] { askDelay(insert, false, 1); })
        .item("Definir em tempos", [this, insert] { askDelay(insert, false, 2); })
        .sub("Definir a partir de", [this, insert](MenuBuilder& s) {
            bool any = false;
            for (int i = 0; i <= project_.strips; ++i) {
                const double waits = host.latency ? host.latency(i) : 0;
                if (i == insert || waits < 1.0e-6) continue;
                any = true;
                s.item(project_.insertName(i) + "  " + juce::String(juce::roundToInt(waits * 1000)) + "ms", [this, insert, waits] { edit([&] { insertAt(insert).delay = waits; }); });
            }
            if (!any) s.off("(nenhum)");
        })
        .line()
        .tick("Atrasar a saída de áudio", it.deviceWaits, [this, insert] { edit([&] { insertAt(insert).deviceWaits = !insertAt(insert).deviceWaits; }); })
        .header("Não compensar o atraso do canal");
    bypass("Nunca", zest::LatencyBypass::Never);
    bypass("Sempre", zest::LatencyBypass::Always);
    bypass("Gravando ou parado", zest::LatencyBypass::Live);
}

// ---------------- os menus do inspetor ----------------

void Mixer::soloEffect(int place) {
    auto& slots = insertAt(selected()).slots;
    if (place < 0 || place >= static_cast<int>(slots.size()) || slots[static_cast<size_t>(place)].empty()) return;
    edit([&] {
        auto& all = insertAt(selected()).slots;
        bool already = all[static_cast<size_t>(place)].on;
        for (size_t i = 0; i < all.size(); ++i) already = already && (static_cast<int>(i) == place || all[i].empty() || all[i].locked || !all[i].on);
        for (size_t i = 0; i < all.size(); ++i)
            if (!all[i].locked) all[i].on = already || static_cast<int>(i) == place;
    });
}

void MixerInspector::fillLamp(MenuBuilder& m, int place) {
    auto* slot = slotAt(place);
    if (slot == nullptr) return;
    m.item("Só este¦efeito", [this, place] { mixer_.soloEffect(place); })
        .tick("Travar o ligado ou desligado", slot->locked, [this, place] { mixer_.edit([&] { if (auto* s = slotAt(place)) s->locked = !s->locked; }); });
    if (mixer_.host.fillControl) mixer_.host.fillControl(m, Mixer::linkOf(*slot, zest::kSlotOn));
}

void MixerInspector::fillSlot(MenuBuilder& m, int place) {
    const auto* slot = slotAt(place);
    const bool any = slot != nullptr;
    const auto who = mixer_.selected();
    if (any && slot->colour != 0) m.tint(juce::Colour(slot->colour).withAlpha(1.0f));
    m.sub(any ? "Trocar por" : "Escolher", [this, place](MenuBuilder& s) {
         if (mixer_.host.fillEffects) mixer_.host.fillEffects(s, [this, place](PluginSlot effect) { putEffect(place, std::move(effect)); });
     })
        .item("Tirar o efeito", [this, place, who] { mixer_.edit([&] { mixer::removeEffect(mixer_.project_, who, place); }); }, any)
        .line()
        .item("Tirar o lugar", [this, place, who] { mixer_.edit([&] { mixer::closePlace(mixer_.project_, who, place); }); }, places() > 1)
        .item("Abrir um lugar aqui", [this, place, who] { mixer_.edit([&] { mixer::openPlace(mixer_.project_, who, place); }); }, places() < zest::kSlots);
    const int id = any ? slot->id : 0;
    const auto& host = mixer_.host;
    m.header("Modelos")
        .sub("Modelos", [&host, id](MenuBuilder& s) { if (host.fillPresets) host.fillPresets(s, id); }, any)
        .item("Procurar modelos", [&host, id] { if (host.browsePresets) host.browsePresets(id); }, any)
        .item(utf8("Guardar como modelo…"), [&host, id] { if (host.savePreset) host.savePreset(id); }, any)
        .tick("Mostrar o nome do modelo na barra", prefs::flag("modelo.nome", true), [&host] {
            prefs::toggle("modelo.nome", true);
            if (host.namesShown) host.namesShown();
        })
        .header(utf8("Versão reserva"));
    if (any && host.fillSpare) host.fillSpare(m, id);
    else m.off(utf8("Guardar na versão reserva")).off(utf8("Trocar com a versão reserva"));
    m.line()
        .item("Subir¦efeito", [this, place, who] { mixer_.edit([&] { mixer::swapPlaces(mixer_.project_, who, place, place - 1); }); }, place > 0)
        .item("Descer¦efeito", [this, place, who] { mixer_.edit([&] { mixer::swapPlaces(mixer_.project_, who, place, place + 1); }); }, place + 1 < places());
    m.line()
        .item("Abrir a janela", [this, place] { openEffect(place); }, any)
        .item("Renomear e escolher a cor…", "F2", [this, place] {
            const auto* s = slotAt(place);
            auto* names = mixer_.host.names;
            if (s == nullptr || names == nullptr || names->getParentComponent() == nullptr) return;
            const auto was = i18n::tr(slotName(*s));
            const juce::Component::SafePointer<MixerInspector> safe(this);
            names->open(names->getParentComponent()->getLocalPoint(this, areaOf({Zone::Name, place}).getBottomLeft()), was, i18n::tr("Nome do efeito"), juce::Colour(s->colour),
                        [safe, id = s->id, was](const juce::String& name, juce::Colour colour) {
                            if (safe == nullptr) return;
                            safe->mixer_.edit([&] {
                                if (auto* now = safe->insert().slot(id)) {
                                    if (name != was) now->name = name;
                                    now->colour = colour.isTransparent() ? 0 : colour.getARGB();
                                }
                            });
                        });
        }, any)
        .item(utf8("Mudar a cor…"), [this, place] {
            const auto* s = slotAt(place);
            if (s == nullptr) return;
            const juce::Component::SafePointer<MixerInspector> safe(this);
            palette::chooseDrawn(juce::Colour(s->colour), this, [safe, id = s->id](juce::Colour k) {
                if (safe == nullptr) return;
                safe->mixer_.edit([&] { if (auto* now = safe->insert().slot(id)) now->colour = k.isTransparent() ? 0 : k.getARGB(); });
            });
        }, any)
        .item(utf8("Cor aleatória"), [this, place] { mixer_.edit([&] { if (auto* s = slotAt(place)) s->colour = palette::any().getARGB(); }); }, any);
}

void MixerInspector::fillInputClock(MenuBuilder& m) {
    const int who = mixer_.selected();
    m.item("Zerar¦atraso", [this] { mixer_.edit([&] { insert().inputDelay = 0; }); })
        .item("Definir em ms", [this, who] { mixer_.askDelay(who, true, 0); })
        .item("Definir em amostras", [this, who] { mixer_.askDelay(who, true, 1); })
        .item("Definir em tempos", [this, who] { mixer_.askDelay(who, true, 2); })
        .line()
        .tick("Ajustar o lugar do áudio gravado", insert().placeTakes, [this] { mixer_.edit([&] { insert().placeTakes = !insert().placeTakes; }); });
}

void MixerInspector::fillDevice(MenuBuilder& m, bool input) {
    m.item("Desfazer as ligações com a placa", [this, input] {
         mixer_.edit([&] {
             for (int i = 0; i < zest::kStrips; ++i) {
                 if (input) mixer_.insertAt(i).input = {-1, -1}, mixer_.insertAt(i).armed = false;
                 else mixer_.insertAt(i).device = i == 0 ? 0 : -1;
             }
         });
     })
        .item("Ligar cada canal da placa a um canal a partir deste", [this, input] { if (mixer_.host.autoMap) mixer_.host.autoMap(mixer_.selected(), input); });
}

// ---------------- atalhos ----------------

bool Mixer::keyPressed(const juce::KeyPress& pressed) {
    if (keys::run(keys::Place::Mixer, pressed)) return true;
    const auto key = keys::real(keys::Place::Mixer, pressed); // com as trocas da pessoa
    if (!key.isValid()) return false;
    using juce::KeyPress;
    const auto mods = key.getModifiers();
    const bool ctrl = mods.isCtrlDown(), shift = mods.isShiftDown(), alt = mods.isAltDown(), bare = !ctrl && !shift && !alt;
    const int code = key.getKeyCode();
    const auto is = [code](char letter) { return juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code)) == static_cast<juce::juce_wchar>(letter); };
    const auto act = [](auto&& what) {
        what();
        return true;
    };
    if (code == KeyPress::leftKey || code == KeyPress::rightKey) {
        const int by = code == KeyPress::leftKey ? -1 : 1;
        if (alt && !ctrl) return act([&] { moveTracks(by); });
        if (!bare) return false;
        Chosen all; // na ordem em que aparecem
        for (const auto dock : {Dock::Left, Dock::Middle, Dock::Right})
            for (const int i : listOf(dock)) all.push_back(i);
        const auto at = std::find(all.begin(), all.end(), selected()) - all.begin() + by;
        if (at >= 0 && at < static_cast<std::ptrdiff_t>(all.size())) select(all[static_cast<size_t>(at)]);
        return true;
    }
    if (code == KeyPress::returnKey) {
        if (ctrl) return act([&] { setOption("mixer.inspetor", !o_.inspector); });
        if (!shift) return false; // aumentar a janela é com a moldura dela
        const bool open = !(o_.leftOpen || o_.rightOpen);
        prefs::set("mixer.painel.esquerda", open);
        return act([&] { setOption("mixer.painel.direita", open); });
    }
    if (code == KeyPress::F2Key && bare) return act([&] { nameTracks(pointFor(selected(), mixer::Part::Meter)); });
    if (code == KeyPress::deleteKey && bare) return act([&] { removeTracks(); });
    if (code >= '0' && code <= '9' && !shift && !alt) { // os dez primeiros efeitos
        const int place = code == '0' ? 9 : code - '1';
        auto& slots = insertAt(selected()).slots;
        if (place >= static_cast<int>(slots.size()) || slots[static_cast<size_t>(place)].empty()) return true;
        if (ctrl) soloEffect(place);
        else edit([&] { insertAt(selected()).slots[static_cast<size_t>(place)].on = !insertAt(selected()).slots[static_cast<size_t>(place)].on; });
        return true;
    }
    if (is('S')) {
        if (bare) return act([&] { solo(chosen_, false); });
        if (alt && !ctrl && !shift) return act([&] { solo(chosen_, true); });
        if (ctrl && shift && !alt) return act([&] { saveState(); });
        return false;
    }
    if (is('L')) {
        if (alt && !ctrl && !shift) return act([&] { pickChannels(selected()); });
        if (alt && ctrl && !shift) return act([&] { choose(mixer::sources(project_, selected())); });
        if (ctrl && !alt) return act([&] { routeChannels(shift); });
        return false;
    }
    if (is('A') && ctrl && !shift && !alt) {
        Chosen all;
        for (int i = 0; i <= project_.strips; ++i) all.push_back(i);
        return act([&] { choose(all); });
    }
    if (is('W') && alt && !ctrl && !shift) return act([&] { setOption("mixer.ondas", !o_.waves); });
    if (is('R') && alt && !ctrl) {
        Chosen which = chosen_;
        if (!shift) {
            which.clear();
            for (int i = 0; i < zest::kStrips; ++i)
                if (insertAt(i).armed) which.push_back(i);
            if (which.empty()) {
                say(i18n::tr("Nenhum canal armado"));
                return true;
            }
        }
        return act([&] { if (host.render) host.render(which); });
    }
    if (is('E') && ((ctrl && !shift) || (shift && !ctrl)) && !alt) return act([&] { if (host.openEditor) host.openEditor(selected(), shift); });
    return false;
}
