// Playlist: as ferramentas do título, os menus de opções, do canto, da régua e do seletor, e os atalhos.
#include "Playlist.hpp"
#include "Ask.hpp"
#include "ClipWindows.hpp"
#include "Controls.hpp"
#include "KeyMenu.hpp"
#include "Prefs.hpp"
#include "Typing.hpp"

using theme::utf8;

namespace {
constexpr float kZoomStep = 1.17f; // o mesmo de uma volta da roda
constexpr float kQuickZooms[] = {0.5f, 3, 12}; // quantos pixels por passo em cada zoom rápido

/** As ferramentas, na ordem do título. */
struct ToolInfo {
    const char *icon, *name, *key;
    juce::uint32 colour;
};
constexpr ToolInfo kToolbox[Playlist::kTools] = {{"draw", "Desenhar", "P", 0xffffc23f},
                                                 {"paint", "Pintar", "B", 0xff7ccefe},
                                                 {"erase", "Excluir", "D", 0xffff5d54},
                                                 {"mute", "Silenciar", "T", 0xffff54b0},
                                                 {"slip", "Deslizar¦ferramenta", "S", 0xffffa74a},
                                                 {"slice", "Fatiar", "C", 0xff85b4ff},
                                                 {"select", "Selecionar", "E", 0xffffae61},
                                                 {"zoom", "Zoom", "Z", 0xff85b4ff},
                                                 {"playback", "Reproduzir", "Y", 0xffffa74a}};

const char* sourcesTitle(int kind) {
    return kind == ClipSource::Audio ? "Fontes de clipes de áudio" : kind == ClipSource::Automation ? "Fontes de clipes de automação" : "Fontes de clipes de pattern";
}
/** Nomes prontos para as partes da música. */
constexpr const char* kParts[] = {"Intro", "Verso", "Pré-refrão", "Refrão", "Ponte", "Solo", "Drop", "Final"};
} // namespace

// ---------------- título ----------------

void Playlist::makeTools() {
    prepareTool(tools_, magnet_, "magnet", theme::kMagnet, i18n::tr("Encaixar na grade"));
    const auto snaps = [this] {
        MenuBuilder m;
        fillSnap(m);
        m.show(&magnet_);
    };
    magnet_.onClick = snaps;
    for (int i = 0; i < kTools; ++i) {
        auto* b = buttons_.add(new ToolButton());
        const auto& tool = kToolbox[i];
        prepareTool(tools_, *b, tool.icon, juce::Colour(tool.colour), i18n::tr(utf8(tool.name)) + "\t" + tool.key);
        b->onClick = [this, i] { setTool(static_cast<Tool>(i)); };
    }
    const auto menu = [this](Tool tool, void (Playlist::*fill)(MenuBuilder&)) {
        auto* b = buttons_[static_cast<int>(tool)];
        b->onMenu = [this, b, fill] {
            MenuBuilder m;
            (this->*fill)(m);
            m.show(); // os menus das ferramentas abrem no mouse
        };
    };
    menu(Tool::Select, &Playlist::fillSelect);
    menu(Tool::Zoom, &Playlist::fillZoom);
    tools_.layout = [this] { // as distâncias entre os ícones são as do FL
        magnet_.setBounds(0, 0, 21, 21);
        for (int i = 0; i < kTools; ++i) buttons_[i]->setBounds(33 + i * 21, 0, 21, 21);
    };
    tools_.setSize(222, 21);
}

void Playlist::updateTools() {
    for (int i = 0; i < buttons_.size(); ++i) {
        buttons_[i]->setToggleState(static_cast<int>(tool_) == i, juce::dontSendNotification);
        buttons_[i]->setEnabled(!performing()); // tocando no modo performance, o clique dispara
    }
}

void Playlist::setTool(Tool tool) {
    tool_ = tool;
    trail_.clear();
    updateTools();
    setMouseCursor(cursorAt(mouse_));
    repaint();
}

// ---------------- opções ----------------

void Playlist::showOptions(juce::Component* near) {
    MenuBuilder m;
    fillOptions(m);
    m.show(near);
}
void Playlist::option(MenuBuilder& m, const char* text, const char* shortcut, const char* pref, bool fallback) {
    const bool on = prefs::flag(pref, fallback);
    m.tick(text, shortcut, on, [this, pref, on] { setOption(pref, !on); });
}
void Playlist::choice(MenuBuilder& m, const char* text, const char* pref, int now, std::initializer_list<const char*> names) {
    m.sub(text, [&](MenuBuilder& s) {
        int i = 0;
        for (const auto* name : names) {
            s.radio(name, now == i, [this, pref, i] { setOption(pref, i); });
            ++i;
        }
    });
}

void Playlist::fillOptions(MenuBuilder& m) {
    m.keysOf(keys::Place::Playlist);
    m.sub("Editar", [this](MenuBuilder& s) { fillEdit(s); })
        .sub("Ferramentas", [this](MenuBuilder& s) { fillTools(s); })
        .sub("Exibir", [this](MenuBuilder& s) { fillView(s); })
        .sub("Encaixe", [this](MenuBuilder& s) { fillSnap(s); })
        .sub("Selecionar", [this](MenuBuilder& s) { fillSelect(s); })
        .sub("Grupo", [this](MenuBuilder& s) { fillGroup(s); })
        .sub("Zoom", [this](MenuBuilder& s) { fillZoom(s); })
        .sub("Marcadores de tempo", [this](MenuBuilder& s) { fillMarkers(s); })
        .sub("Painel do seletor", [this](MenuBuilder& s) { fillPicker(s); })
        .line()
        .sub("Fonte de clipes atual", [this](MenuBuilder& s) { fillSources(s, allSources()); })
        .sub("Editar os patterns no", [this](MenuBuilder& s) {
            int i = 0;
            s.aim(false);
            for (const auto* name : {"Automático", "Channel rack", "Piano roll"}) {
                s.radio(name, o_.editIn == i, [this, i] { setOption("playlist.editar", i); });
                ++i;
            }
            s.line();
            option(s, "Rolar até a posição", "", "playlist.editar.rolar", true);
        });
    // no modo performance, um clique na régua dispara em vez de pular
    choice(m, "Quantizar os saltos na música", "playlist.saltos", o_.jumps, {"Desligado", "Tempos", "Compassos", "2 compassos", "4 compassos", "8 compassos"});
    const auto some = audioChannels(true);
    m.line()
        .item("Preparar para o modo performance", [this] { if (host.prepare) host.prepare(); })
        .tick("Modo performance", "Ctrl+P", project_.performing, [this] { switchPerforming(); });
    m.line()
        .sub("Mudar a entrada e a saída dos clipes de áudio selecionados para", [&](MenuBuilder& s) {
            for (int i = 0; i < static_cast<int>(std::size(sample::kDeclickNames)); ++i)
                s.item(sample::kDeclickNames[i], [this, some, i] { onChannels(some, [i](ChannelData& c) { c.config.declick = i; }); }, !some.empty());
        })
        .sub("Todos os clipes de áudio passam a", [this](MenuBuilder& s) { fillStretch(s, audioChannels(false)); })
        .sub("Os clipes de áudio selecionados passam a", [&](MenuBuilder& s) { fillStretch(s, some); })
        .item("Travar as pistas no conteúdo", [this] { lockTracks(true); })
        .item("Destravar todas as pistas", [this] { lockTracks(false); })
        .item("Zerar as pistas vazias", [this] { resetEmptyTracks(); })
        .item("Recolher todas as pistas dos grupos", [this] { foldAll(true); })
        .item("Abrir todas as pistas dos grupos", [this] { foldAll(false); })
        .line()
        .item("Centralizar", "Shift+0", [this] { showStep(playhead_ >= 0 ? playhead_ : start_); })
        .line()
        .tick("Janela solta", host.detached && host.detached(), [this] { if (host.detach) host.detach(!host.detached()); });
}

void Playlist::fillEdit(MenuBuilder& m) {
    const bool any = !clips().empty(), some = anyChosen(), time = timeChosen();
    m.item("Recortar", "Ctrl+X", [this] { cutClips(); }, any)
        .item("Copiar", "Ctrl+C", [this] { copyClips(); }, any)
        .item("Colar", "Ctrl+V", [this] { pasteClips(); }, !clipboard_.empty())
        .item("Duplicar", "Ctrl+B", [this] { duplicateClips(); }, any)
        .item("Excluir", "Del", [this] { deleteClips(); }, any)
        .line()
        .item("Mover para a esquerda", "Shift+Left", [this] { shiftClips(-1, 0); })
        .item("Mover para a direita", "Shift+Right", [this] { shiftClips(1, 0); })
        .item("Mover para a pista de cima", "Shift+Up", [this] { shiftClips(0, -1); })
        .item("Mover para a pista de baixo", "Shift+Down", [this] { shiftClips(0, 1); })
        .item("Tornar único", "Shift+Ctrl+V", [this] { uniqueClips(selected()); }, some)
        .item("Tornar o áudio único", [this] { uniqueSample(selected()); }, some)
        .line();
    option(m, "Mudar o tamanho pela esquerda", "Ctrl+Alt+Home", "playlist.esquerda", true);
    option(m, "Mover clipes com a roda do mouse", "", "playlist.roda", false);
    option(m, "Soltar no cabeçalho da pista prende ela ao conteúdo", "", "playlist.prender", false);
    choice(m, "Áudio solto no cabeçalho das pistas vira", "playlist.cabecalho", o_.headerDrop, {"Clipes de áudio", "Pistas de áudio", "Pistas de instrumento", "Perguntar sempre"});
    m.line()
        .item("Silenciar", "Alt+M", [this] { muteClips(true); })
        .item("Reativar", "Shift+Alt+M", [this] { muteClips(false); })
        .line()
        .item("Inserir espaço", "Ctrl+Ins", [this] { space(true, false); }, time)
        .item("Fatiar e inserir espaço", "Ctrl+Alt+Ins", [this] { space(true, true); }, time)
        .item("Excluir espaço", "Ctrl+Del", [this] { space(false, false); }, time)
        .item("Aparar a seleção", [this] { trim(); }, time)
        .line()
        .item("Juntar os clipes selecionados", "Ctrl+G", [this] { mergeClips(targets(), false); })
        .item("Juntar clipes de pattern parecidos", "Shift+Ctrl+G", [this] { mergeClips(targets(), true); })
        .item("Juntar clipes de automação", "Ctrl+Alt+G", [this] { mergeAutomation(); })
        .item("Tirar os clipes de áudio sem uso", [this] { if (host.purgeClips) host.purgeClips(); })
        .line()
        .item("Descer um semitom nos clipes de áudio selecionados", "7", [this] { pitchClips(-1); })
        .item("Subir um semitom nos clipes de áudio selecionados", "8", [this] { pitchClips(1); })
        .item("Inverter os clipes de áudio selecionados", "9", [this] { reverseClips(); })
        .line()
        .tick("Emendas automáticas (projeto atual)", project_.autoCrossfade, [this] { edit([this] { project_.autoCrossfade = !project_.autoCrossfade; }); });
    option(m, "Criar clipes com fades manuais", "", "playlist.fades.manuais", false);
    option(m, "Encaixar as alças dos fades", "", "playlist.fades.encaixe", false);
    option(m, "Criar variantes ao esticar clipes de áudio", "", "playlist.variantes", true);
    option(m, "Selecionar as pistas em que os áudios são soltos", "", "playlist.soltos", false);
}

void Playlist::fillTools(MenuBuilder& m) {
    const auto exports = [this](bool groups) {
        return [this, groups](MenuBuilder& s) {
            const auto go = [this, groups](int from) { return [this, groups, from] { if (host.exportTracks) host.exportTracks(groups, from); }; };
            s.item("Do começo da música…", go(0)).item("Do começo da pista…", go(1)).item("O tempo selecionado…", go(2), timeChosen());
        };
    };
    m.item("Quantizar rápido os começos", "Shift+Q", [this] { quantizeClips(); })
        .line()
        .sub("Consolidar a seleção da playlist", [this](MenuBuilder& s) {
            s.item("Do começo da pista", "Ctrl+Alt+C", [this] { consolidate(selected(), false, false); })
                .item("Do começo da música", "Shift+Ctrl+Alt+C", [this] { consolidate(selected(), true, false); });
        }, anyChosen())
        .sub("Exportar todas as pistas da playlist", exports(false))
        .sub("Exportar todos os grupos de pistas da playlist", exports(true))
        .item("Clonar as pistas selecionadas da playlist", "Shift+Ctrl+B", [this] { cloneWindow(); }, track_ >= 0);
}

void Playlist::fillView(MenuBuilder& m) {
    m.header("Grade").lead("Cor da grade…", "", [this] {
        if (palette::choose()) palette::choose()(o_.colour, this, [this](juce::Colour c) { setOption("playlist.cor", static_cast<juce::int64>(c.getARGB())); });
    });
    choice(m, "Contraste da grade", "playlist.contraste", o_.contrast, {"Baixo¦contraste", "Médio¦contraste", "Alto"});
    option(m, "Inverter a grade", "", "playlist.inverter", true);
    option(m, "Linhas entre as pistas", "", "playlist.separadores", true);
    choice(m, "Trechos de tempo", "playlist.segmentos", o_.segments, {"Nenhum", "Tempos", "Compassos", "4 compassos", "Marcadores"});
    m.header("Conteúdo");
    option(m, "Manter os nomes à vista", "", "playlist.nomes.presos", true);
    option(m, "Conteúdo nos títulos", "", "playlist.conteudo", true);
    choice(m, "Atrás dos clipes", "playlist.fundo", o_.behind, {"Nada¦fundo", "Liso", "Desenho", "Vidro", "Água", "Cheio¦fundo", "Cheio (mais contraste)"});
    option(m, "Sombra", "", "playlist.sombra", true);
    m.sub("Mudar a altura de todas as pistas", [this](MenuBuilder& s) {
        for (const int percent : kSizes)
            s.item(juce::String(percent) + "%", [this, percent] {
                edit([&] { for (auto& t : project_.tracks) if (t.height == 0) t.size = static_cast<float>(percent) / 100.0f; });
            });
    });
    option(m, "Esconder as pistas recolhidas", "", "playlist.recolhidas", false);
    option(m, "Mostrar a prévia dos fades", "", "playlist.fades.ver", true);
    option(m, "Mostrar o valor do ganho", "", "playlist.ganho.ver", true);
    option(m, "Mostrar a escala do ganho", "", "playlist.ganho.escala", true);
    m.header("Tempo");
    option(m, "Rolar aos poucos", "", "playlist.rolagem", true);
    option(m, "Indicador de tempo preciso", "", "playlist.preciso", true);
    option(m, "Andamento dos clipes na performance", "", "playlist.performance.clipes", true);
    option(m, "Andamento das pistas na performance", "", "playlist.performance.pistas", true);
    m.sub("Miniatura da playlist", [this](MenuBuilder& s) {
        option(s, "Ligada", "", "playlist.miniatura", true);
        option(s, "Altura dobrada", "", "playlist.miniatura.alta", false);
        option(s, "Mostrar os marcadores de tempo", "", "playlist.miniatura.marcadores", true);
    });
    m.header("Cabeçalhos das pistas");
    option(m, "Mostrar os controles nas pistas de áudio", "", "playlist.audio.botoes", true);
    option(m, "Mostrar o nível nas pistas de áudio", "", "playlist.audio.niveis", true);
    option(m, "Mostrar o nível nas pistas de instrumento", "", "playlist.instrumento.niveis", false);
    m.line().item("Tirar a imagem de fundo", [this] { setOption("playlist.imagem", juce::String()); }, prefs::text("playlist.imagem").isNotEmpty());
}

// ---------------- encaixe, seleção, grupo e zoom ----------------

void Playlist::setSnapKind(snap::Kind kind) {
    snap_ = kind;
    setOption("playlist.encaixe", static_cast<int>(kind));
}
void Playlist::fillSnap(MenuBuilder& m) {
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

void Playlist::fillSelect(MenuBuilder& m) {
    const bool time = timeChosen();
    m.item("Desfazer a seleção", "Ctrl+D", [this] { deselect(); }, anyChosen() || time)
        .item("Selecionar tudo", "Ctrl+A", [this] { selectAll(); })
        .item("Selecionar pela fonte escolhida", "Shift+C", [this] { selectSource(source()); })
        .item("Selecionar os silenciados", [this] { select(arrange::muted(project_)); })
        .item("Selecionar os clipes sobrepostos", [this] { select(arrange::overlapping(project_, false)); })
        .item("Selecionar os clipes empilhados", [this] { select(arrange::overlapping(project_, true)); })
        .item("Inverter a seleção", "Shift+I", [this] { select(arrange::inverted(project_, selected())); })
        .line()
        .item("Selecionar o tempo da seleção", "Ctrl+Enter", [this] { selectTimeAround(); })
        .item("Selecionar o tempo anterior", "Ctrl+Left", [this] { moveTime(-1); }, time)
        .item("Selecionar o próximo tempo", "Ctrl+Right", [this] { moveTime(1); }, time)
        .line();
    option(m, "Laço mágico", "", "playlist.laco", false);
}
void Playlist::fillGroup(MenuBuilder& m) {
    m.item("Agrupar", "Shift+G", [this] { groupClips(true); }).item("Desagrupar", "Alt+G", [this] { groupClips(false); });
}

/** O que está debaixo do mouse fica parado; com ele fora da grade, a borda esquerda. */
void Playlist::zoomBy(float times) {
    const auto grid = areas().grid;
    const auto mouse = getMouseXYRelative();
    zoomTo(stepWidth_ * times, static_cast<float>(grid.contains(mouse) ? mouse.x : grid.getX()));
}
void Playlist::quickZoom(int which) { zoomTo(kQuickZooms[juce::jlimit(0, 2, which)], static_cast<float>(areas().grid.getX())); }
void Playlist::fillZoom(MenuBuilder& m) {
    m.item("Aumentar o zoom", "PgUp", [this] { zoomBy(kZoomStep); }).item("Diminuir o zoom", "PgDn", [this] { zoomBy(1 / kZoomStep); }).line();
    for (int i = 0; i < 3; ++i) m.item(utf8("Zoom rápido ") + juce::String(i + 1), ("Shift+" + juce::String(i + 1)).toRawUTF8(), [this, i] { quickZoom(i); });
    m.line()
        .item("Afastar até ver tudo", "Shift+4", [this] { flipZoom(); })
        .item("Zoom na seleção", "Shift+5", [this] { zoomOnSelection(); })
        .item("Zoom nos clipes de performance", "Shift+6", [this] { showZone(); }, project_.songStart() > 0);
}

// ---------------- marcadores ----------------

void Playlist::fillMarkers(MenuBuilder& m) {
    const bool time = timeChosen();
    m.lead("Adicionar um…", "Alt+T", [this] { addMarkerAt(markerPlace()); })
        .item("Adicionar automático", "Ctrl+T", [this] { autoMarker(); })
        .item("Adicionar dois…", [this] { addTwo(); }, time)
        .sub("Adicionar um a cada", [this](MenuBuilder& s) {
            for (const auto& [name, bars] : {std::pair<const char*, int>{"Compasso", 1}, {"2 compassos", 2}, {"4 compassos", 4}, {"8 compassos", 8}})
                s.pick(name, bars == 4, "", [this, bars = bars] { addMarkers(bars); });
        })
        .item("Adicionar um pulo no próximo compasso", [this] { addJump(); })
        .item("Adicionar mudança de compasso…", "Shift+Alt+T", [this] { addSignatureAt(markerPlace(), timeChosen() ? project_.loopEnd : -1.0f, -1); })
        .sub("Adicionar marcador de tom", [this](MenuBuilder& s) {
            keymenu::fill(s, std::make_shared<int>(0), -1, [this](int root, int highlight) { addKey(root, highlight); });
        })
        .item("Colocar o loop", "Shift+T", [this] { placeLoop(); })
        .item("Excluir", [this] { removeMarkers(); }, !markers().empty())
        .item("Mudar para loop de marcador", [this] { loopMarkers(); }, !markers().empty())
        .line()
        .item("Mudar o tempo aqui…", [this] { askTempo(markerPlace(), -1); });
}
/** Os marcadores do tempo escolhido (ou o último antes da posição) passam a repetir o trecho deles. */
void Playlist::loopMarkers() {
    const float at = markerPlace();
    std::vector<size_t> which;
    for (size_t i = 0; i < markers().size(); ++i) {
        const float step = markers()[i].step;
        if (timeChosen() ? step >= project_.loopStart && step < project_.loopEnd : step <= at) {
            if (!timeChosen()) which.clear();
            which.push_back(i);
        }
    }
    if (which.empty()) return;
    edit([&] { for (const auto i : which) markers()[i].kind = Marker::MarkerLoop, markers()[i].a = markers()[i].b = 0; });
}

/** O botão direito na faixa dos marcadores: em cima de um deles, também o que ele é e o que faz. */
void Playlist::markerMenu(int index, float step) {
    MenuBuilder m;
    m.item("Adicionar marcador…", [this, step] { addMarkerAt(step); })
        .item("Adicionar compasso…", [this, step] { addSignatureAt(step, -1, -1); })
        .item("Colocar o loop", [this, step] { placeLoopAt(step); });
    if (index < 0 || index >= static_cast<int>(markers().size())) {
        fillPlace(m, step);
        return m.show();
    }
    const auto marker = markers()[static_cast<size_t>(index)];
    const auto text = markerText(marker);
    static constexpr std::pair<int, const char*> kDoes[] = {{Marker::Start, "Início"}, {Marker::Loop, "Loop"}, {Marker::MarkerLoop, "Loop de marcador"}, {Marker::MarkerSkip, "Pulo de marcador"}, {Marker::MarkerPause, "Pausa de marcador"}, {Marker::Signature, "Fórmula de compasso"}, {Marker::StartRecording, "Começar a gravar"}, {Marker::StopRecording, "Parar de gravar"}};
    juce::String does;
    for (const auto& [kind, name] : kDoes) if (kind == marker.kind) does = " - " + i18n::tr(utf8(name)).toLowerCase();
    m.header((text.isEmpty() ? i18n::tr("Marcador") : text) + does + " " + i18n::tr(utf8("em¦lugar")) + " " + project_.placeText(marker.step, Mode::Song))
        .item("Excluir", [this, index] { edit([&] { markers().erase(markers().begin() + index); }); })
        .item("Renomear…", [this, index] { nameMarker(index); })
        .line()
        .item("Mover o conteúdo para a esquerda", [this, index] { moveSection(index, -1); })
        .item("Mover o conteúdo para a direita", [this, index] { moveSection(index, 1); })
        .header("Ação");
    const auto put = [&](const char* name, Marker::Kind kind) {
        m.radio(name, marker.kind == kind, [this, index, kind] {
            edit([&] {
                timeline::setKind(markers(), static_cast<size_t>(index), kind, project_.performing && markers()[static_cast<size_t>(index)].step < project_.songStart() - 0.01f);
                const auto now = markers()[static_cast<size_t>(index)];
                markers().erase(markers().begin() + index);
                if (kind == Marker::Loop || kind == Marker::Start) // só há um de cada
                    for (auto& other : markers()) if (other.kind == kind) other.kind = Marker::Name;
                putMarker(now);
            });
        });
    };
    put("Nenhuma", Marker::Name);
    put("Início", Marker::Start);
    put("Loop", Marker::Loop);
    put("Loop de marcador", Marker::MarkerLoop);
    put("Pulo de marcador", Marker::MarkerSkip);
    put("Pausa de marcador", Marker::MarkerPause);
    m.radio("Fórmula de compasso", marker.kind == Marker::Signature, [this, index, at = marker.step] { addSignatureAt(at, -1, index); });
    put("Começar a gravar", Marker::StartRecording);
    put("Parar de gravar", Marker::StopRecording);
    // o que o Zest tem a mais fica no fim
    m.line().sub("Nomes prontos", [&](MenuBuilder& s) {
        for (const auto* name : kParts) s.item(name, [this, index, name] { edit([&] { markers()[static_cast<size_t>(index)].name = i18n::tr(utf8(name)); }); });
    });
    m.sub("Tom/escala", [&](MenuBuilder& s) {
        const bool key = marker.kind == Marker::Key;
        keymenu::fill(s, std::make_shared<int>(key ? marker.a : 0), key ? marker.b : -1, [this, index](int root, int highlight) {
            edit([&] {
                auto& now = markers()[static_cast<size_t>(index)];
                now = {now.step, {}, Marker::Key, root, highlight};
            });
        });
    });
    m.show();
}
/** O que o Zest tem a mais naquele lugar da régua: mudanças de tempo e de compasso prontas. */
void Playlist::fillPlace(MenuBuilder& m, float step) {
    const auto now = project_.meterAt(static_cast<double>(step) + 0.001).meter;
    m.line().item("Mudar o tempo aqui…", [this, step] { askTempo(step, -1); }).sub("Compasso a partir daqui", [&](MenuBuilder& s) {
        for (const auto& [top, bottom] : {std::pair{2, 4}, {3, 4}, {4, 4}, {5, 4}, {6, 8}, {7, 8}})
            s.radio(juce::String(top) + "/" + juce::String(bottom), now.numerator == top && now.denominator == bottom, [this, step, meter = zest::Meter{top, bottom}] {
                edit([&] { arrange::setMeter(project_, project_.barStart(step + 0.001f), -1, meter); });
            });
    });
    if (timeChosen()) m.item("Tirar a seleção de tempo", [this] { setTime(0, 0); });
}
/** O botão direito numa mudança de tempo. */
void Playlist::tempoMenu(int index) {
    if (index < 0 || index >= static_cast<int>(project_.tempoChanges.size())) return;
    const auto at = static_cast<size_t>(index);
    const auto change = project_.tempoChanges[at];
    MenuBuilder m;
    m.header(tempoText(at) + " " + i18n::tr(utf8("em¦lugar")) + " " + project_.placeText(static_cast<float>(change.step), Mode::Song))
        .item("Mudar o tempo aqui…", [this, index, step = static_cast<float>(change.step)] { askTempo(step, index); })
        .item("Remover mudança de tempo", [this, at] { edit([&] { project_.tempoChanges.erase(project_.tempoChanges.begin() + static_cast<std::ptrdiff_t>(at)); }); })
        .line()
        .tick("Acelerar ou frear aos poucos até a próxima mudança", change.ramp, [this, at] { edit([&] { project_.tempoChanges[at].ramp = !project_.tempoChanges[at].ramp; }); },
              at + 1 < project_.tempoChanges.size());
    m.show();
}

// ---------------- fontes de clipes ----------------

void Playlist::fillSources(MenuBuilder& m, const std::vector<ClipSource>& list) {
    const auto now = source();
    const bool sounds = std::any_of(list.begin(), list.end(), [](const ClipSource& s) { return s.kind == ClipSource::Audio; });
    for (const int kind : {ClipSource::Audio, ClipSource::Automation, ClipSource::Pattern}) {
        bool named = false;
        for (const auto& s : list) {
            if (s.kind != kind) continue;
            if (!named) m.header(sourcesTitle(kind));
            named = true;
            const auto name = i18n::tr(arrange::nameOf(project_, s));
            const auto go = [this, s] { choose(s); };
            if (sounds) m.listed(kind == ClipSource::Audio ? "menuwave" : "", name, s == now, go); // os nomes ficam alinhados com os dos áudios
            else m.pick(name, s == now, "", go);
        }
    }
    if (list.empty()) m.item("(nenhuma)", [] {}, false);
}
std::vector<ClipSource> Playlist::allSources() {
    std::vector<ClipSource> out;
    for (const int kind : {ClipSource::Audio, ClipSource::Automation, ClipSource::Pattern})
        for (const auto& s : picker_.itemsOf(kind)) out.push_back(s);
    return out;
}
/** O que os clipes de uma pista tocam, na ordem em que aparecem nela. */
std::vector<ClipSource> Playlist::sourcesOn(int t) const {
    std::vector<const Clip*> here;
    for (const auto& c : clips())
        if (c.track == t) here.push_back(&c);
    std::stable_sort(here.begin(), here.end(), [](const Clip* a, const Clip* b) { return a->start < b->start; });
    std::vector<ClipSource> out;
    for (const auto* c : here)
        if (const auto s = sourceOf(*c); std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    return out;
}
void Playlist::showSources(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed) {
    MenuBuilder m;
    fillSources(m, allSources());
    m.showUnder(owner, under, [closed = std::move(closed)](int) { if (closed) closed(); });
}
/** Escolhe todos os clipes desta fonte e vai até o primeiro. */
void Playlist::selectSource(const ClipSource& s) {
    if (s.kind == ClipSource::Nothing) return;
    select(arrange::similar(project_, s));
    const auto which = selected();
    if (which.empty()) return;
    const auto& c = *std::min_element(clips().begin(), clips().end(), [](const Clip& a, const Clip& b) { return a.chosen != b.chosen ? a.chosen : a.start < b.start; });
    if (c.start < first_ || c.start >= first_ + seen()) showStep(c.start);
    showTrack(c.track);
}

void Playlist::showArrangements(juce::Component& owner, juce::Rectangle<int> under, std::function<void()> closed) {
    MenuBuilder m;
    m.header("Arranjos");
    for (int i = 0; i < static_cast<int>(project_.arrangements.size()); ++i)
        m.narrow(project_.arrangementName(i), i == project_.currentArrangement, [this, i] { nextArrangement(i - project_.currentArrangement); });
    const bool full = project_.arrangements.size() >= arrange::kMaxArrangements;
    const auto add = [this](bool clone) {
        return [this, clone] {
            if (!attempt([clone](Project& p) { return arrange::addArrangement(p, clone); })) return;
            refresh();
            nameArrangement();
        };
    };
    m.header("Arranjo atual")
        .narrow("Clonar…", false, add(true), !full)
        .narrow("Renomear…", false, [this] { nameArrangement(); })
        .narrow("Excluir", false, [this] {
            const SafePointer<Playlist> safe(this);
            ask::confirm(i18n::tr("O arranjo atual, @, vai ser apagado.").replace("@", project_.arrangementName(project_.currentArrangement)), {}, this, [safe] {
                if (safe == nullptr) return;
                safe->edit([&] { arrange::removeArrangement(safe->project_); });
                safe->refresh();
            }, "arranjos");
        })
        .narrow("Juntar com…", false, [this] { bringWindow(); }, project_.arrangements.size() > 1)
        .line()
        .narrow("Adicionar um…", false, add(false), !full);
    m.showUnder(owner, under, [closed = std::move(closed)](int) { if (closed) closed(); });
}
void Playlist::nameArrangement() {
    auto* parent = host.names != nullptr ? host.names->getParentComponent() : nullptr;
    if (parent == nullptr) return;
    const auto spot = parent->getLocalPoint(this, juce::Point<int>(areas().map.getX(), 0)); // embaixo do nome, no título
    host.names->open(spot, project_.arrangementName(project_.currentArrangement), i18n::tr("Nome do arranjo"), std::nullopt, [safe = SafePointer<Playlist>(this)](const juce::String& name, juce::Colour) {
        if (safe == nullptr || name.isEmpty()) return;
        safe->edit([&] { safe->project_.versionName = name.substring(0, 64); });
        if (safe->onTitle) safe->onTitle();
    });
}

// ---------------- painel do seletor ----------------

void Playlist::fillPicker(MenuBuilder& m) {
    option(m, "Ligado¦painel", "Alt+P", "playlist.seletor", true);
    option(m, "Mostrar do lado direito", "", "playlist.seletor.direita", false);
    choice(m, "Largura", "playlist.seletor.largura", o_.pickerWidth, {"Minúscula", "Pequena", "Normal¦largura", "Grande"});
    m.header("Seleção");
    option(m, "Selecionar os canais ligados", "", "playlist.seletor.canais", true);
    option(m, "Selecionar pela playlist/channel rack", "", "playlist.seletor.segue", true);
    m.header("Outras opções");
    option(m, "Mostrar os patterns vazios", "", "playlist.seletor.vazios", false);
    option(m, "Arrastar para mudar a ordem", "", "playlist.seletor.arrastar", true);
    m.header("Ferramentas").sub("Selecionar os sem uso", [this](MenuBuilder& s) { fillUnused(s); }).sub("Ordenar", [this](MenuBuilder& s) {
        s.header("Patterns");
        fillSort(s, ClipSource::Pattern);
        s.header("Áudio");
        fillSort(s, ClipSource::Audio);
        s.header("Automações");
        fillSort(s, ClipSource::Automation);
    });
}
void Playlist::fillUnused(MenuBuilder& m) {
    m.item("Patterns", [this] { selectUnused(ClipSource::Pattern); }).item("Áudio", [this] { selectUnused(ClipSource::Audio); }).item("Automações", [this] { selectUnused(ClipSource::Automation); });
}
void Playlist::fillSort(MenuBuilder& m, int kind) {
    m.item("Pelo nome", [this, kind] { sortSources(kind, rack::Order::Name); }).item("Pela cor", [this, kind] { sortSources(kind, rack::Order::Colour); });
    if (kind == ClipSource::Audio) m.item("Pelo número da pista do mixer", [this, kind] { sortSources(kind, rack::Order::Insert); });
}
/** Marca no seletor o que não está em nenhuma versão da música. */
void Playlist::selectUnused(int kind) {
    auto unused = picker_.itemsOf(kind);
    project_.eachArrangement([&](const Arrangement& a) {
        for (const auto& c : a.clips) unused.erase(std::remove(unused.begin(), unused.end(), sourceOf(c)), unused.end());
    });
    picker_.show(kind, source());
    picker_.mark(unused);
    if (unused.empty() && onMessage) onMessage(i18n::tr(utf8("Tudo aqui está em uso.")));
}
void Playlist::sortSources(int kind, rack::Order by) {
    checkpoint();
    if (kind == ClipSource::Pattern) {
        patterns::sort(project_, by);
    } else if (kind == ClipSource::Audio) {
        std::vector<int> which;
        for (const auto& s : picker_.itemsOf(kind)) which.push_back(s.index);
        if (!which.empty()) rack::sort(project_, by, which);
    } else {
        arrange::sortLanes(project_, by);
    }
    changed(true);
}
/** O botão direito numa aba do seletor. */
void Playlist::tabMenu(int kind, juce::Component& near) {
    MenuBuilder m;
    m.tick(kind == ClipSource::Pattern ? "Todos os patterns" : kind == ClipSource::Audio ? "Todos os clipes de áudio" : "Todas as automações", true, [this, kind] { picker_.show(kind, source()); })
        .header("Ferramentas")
        .item("Selecionar os sem uso", [this, kind] { selectUnused(kind); })
        .item("Ordenar pelo nome", [this, kind] { sortSources(kind, rack::Order::Name); })
        .item("Ordenar pela cor", [this, kind] { sortSources(kind, rack::Order::Colour); });
    if (kind == ClipSource::Audio) m.item("Ordenar pelo número da pista do mixer", [this, kind] { sortSources(kind, rack::Order::Insert); });
    m.showAt(near, picker_.tabCorner(kind));
}
/** O botão direito num item do seletor. */
void Playlist::sourceMenu(const ClipSource& s, juce::Component& near) {
    MenuBuilder m;
    const auto tint = juce::Colour(arrange::colourOf(project_, s));
    if (s.kind == ClipSource::Pattern) {
        if (!host.fillPattern) return;
        host.fillPattern(m);
        return m.show();
    }
    const bool audio = s.kind == ClipSource::Audio;
    if (audio) m.item("Ouvir", [this, s] { if (picker_.onHear) picker_.onHear(s); });
    m.item("Selecionar na playlist", [this, s] { selectSource(s); }).line().item("Renomear, colorir e escolher o ícone…", [this, s, &near] { nameSource(s, &near); });
    palette::fill(m, tint, &near, [this, s](juce::Colour c) { setColourOf(s, c); });
    iconMenu(m, s, &near);
    m.line();
    const auto self = [this, s] { edit([&] { rack::cutItself(project_, s.index); }); };
    if (audio) {
        const auto& c = project_.channels[static_cast<size_t>(s.index)];
        m.item("Abrir áudio…", [this, s] { if (host.loadSample) host.loadSample(s.index); })
            .item("Editar o áudio…", [this, s] { if (host.editSample) host.editSample(s.index); })
            .tick("Cortar a si mesmo", c.config.cutGroup > 0 && c.config.cutGroup == c.config.cutBy, self)
            .line()
            .item("Clonar com as ligações", [this, s] { cloneSource(s, true); });
    } else {
        m.item("Clonar", [this, s] { cloneSource(s, false); }).item("Clonar com as ligações", [this, s] { cloneSource(s, true); });
    }
    m.item("Excluir…", [this, s] { removeSource(s); });
    m.tint(tint).show();
}

void Playlist::nameSource(const ClipSource& s, juce::Component* near) {
    auto* parent = host.names != nullptr ? host.names->getParentComponent() : nullptr;
    if (parent == nullptr || !arrange::exists(project_, s)) return;
    const auto spot = near == &picker_ ? parent->getLocalPoint(&picker_, picker_.itemArea(s).getBottomLeft()) : parent->getLocalPoint(this, mouse_);
    const auto colour = arrange::colourOf(project_, s);
    const bool pattern = s.kind == ClipSource::Pattern;
    const auto caption = pattern ? i18n::tr("Nome de #").replace("#", "Pattern " + juce::String(s.index + 1)) : i18n::tr("Nome do clipe");
    host.names->ask(spot, {i18n::tr(arrange::nameOf(project_, s)), caption, juce::Colour(colour), pattern ? std::nullopt : std::optional<juce::String>(arrange::iconOf(project_, s)), pattern ? ready::Set::Pattern : ready::Set::Common},
                    [safe = SafePointer<Playlist>(this), s](const juce::String& name, juce::Colour c, const juce::String& icon) {
        if (safe == nullptr || name.isEmpty() || !arrange::exists(safe->project_, s)) return;
        safe->checkpoint();
        arrange::setSource(safe->project_, s, name.substring(0, 64), c.isTransparent() ? 0 : c.getARGB());
        arrange::setIcon(safe->project_, s, icon);
        safe->changed(true);
    });
}
void Playlist::iconMenu(MenuBuilder& m, const ClipSource& s, juce::Component* near) {
    palette::fillIcon(m, arrange::iconOf(project_, s), near, [safe = SafePointer<Playlist>(this), s](const juce::String& icon) {
        if (safe != nullptr && arrange::exists(safe->project_, s)) safe->edit([&] { arrange::setIcon(safe->project_, s, icon); });
    });
}
void Playlist::setColourOf(const ClipSource& s, juce::Colour colour) {
    checkpoint();
    arrange::setSource(project_, s, arrange::nameOf(project_, s), colour.isTransparent() ? 0 : colour.getARGB());
    changed(true);
}
/** Uma cópia do conteúdo, sem clipes na Playlist; com `links`, o que move os controles dele também é copiado. */
void Playlist::cloneSource(const ClipSource& s, bool links) {
    ClipSource made;
    checkpoint();
    if (s.kind == ClipSource::Audio) {
        rack::select(project_, {s.index});
        if (rack::clone(project_, links)) made = {ClipSource::Audio, project_.currentChannel};
    } else if (s.kind == ClipSource::Automation) {
        if (const auto* lane = project_.laneWithId(s.index)) {
            auto copy = *lane;
            copy.name = arrange::nextLaneName(project_, arrange::nameOf(project_, s));
            if (!links) copy.slot = kNoSlot, copy.others.clear();
            if (const int id = arrange::addLane(project_, std::move(copy)); id > 0) made = {ClipSource::Automation, id};
        }
    }
    changed(true);
    if (made.kind != ClipSource::Nothing) choose(made);
    else if (onMessage) onMessage(i18n::tr(utf8("Não cabe mais nenhum canal.")));
}
/** Apaga as fontes marcadas no seletor, com os clipes delas em todas as versões da música. */
void Playlist::removeSource(const ClipSource& s) {
    auto which = picker_.marked();
    if (std::find(which.begin(), which.end(), s) == which.end()) which = {s};
    const bool single = which.size() == 1;
    auto question = i18n::tr(s.kind == ClipSource::Pattern ? utf8(single ? "O pattern escolhido vai ser apagado." : "Os patterns escolhidos vão ser apagados.")
                             : s.kind == ClipSource::Audio ? utf8(single ? "O canal escolhido vai ser apagado." : "Os canais escolhidos vão ser apagados.")
                                                           : utf8(single ? "O clipe de automação escolhido vai ser apagado." : "Os clipes de automação escolhidos vão ser apagados."));
    const bool used = s.kind == ClipSource::Pattern && std::any_of(which.begin(), which.end(), [this](const ClipSource& w) { return patterns::used(project_, w.index); });
    ask::confirm(question + (used ? "\n#" : ""), {i18n::tr(utf8("Este pattern é usado num arranjo."))}, &picker_, [safe = SafePointer<Playlist>(this), which] {
        if (safe == nullptr) return;
        auto& p = safe->project_;
        safe->checkpoint();
        std::vector<int> channels, all;
        for (const auto& one : which) (one.kind == ClipSource::Audio ? channels : all).push_back(one.index);
        if (!channels.empty()) rack::remove(p, channels);
        std::sort(all.rbegin(), all.rend());
        for (const int i : all) {
            if (which.front().kind == ClipSource::Pattern) patterns::remove(p, i);
            else
                for (size_t l = p.automation.size(); l-- > 0;)
                    if (p.automation[l].id == i) arrange::removeLane(p, l);
        }
        safe->changed(true);
        safe->refresh();
    }, s.kind == ClipSource::Pattern ? "patterns" : "canais");
}

// ---------------- canto ----------------

/** O "+": uma pista de áudio ou, escolhendo um instrumento, uma pista dele. */
void Playlist::fillAdd(MenuBuilder& m) {
    m.item("Adicionar pista de áudio", [this] { addAudioTrack(); }).header("Pista de instrumento");
    if (host.fillInstruments) host.fillInstruments(m, -1);
}
/** O botão direito nos ícones do canto. */
void Playlist::focusMenu(int which) {
    MenuBuilder m;
    if (which >= 2 && which <= 4) {
        fillSources(m, picker_.itemsOf(which == 2 ? ClipSource::Audio : which == 3 ? ClipSource::Automation : ClipSource::Pattern));
    } else if (focus_ == ClipSource::Audio && which == 5) {
        m.header("Editar").tick("Emendas automáticas (projeto atual)", project_.autoCrossfade, [this] { edit([this] { project_.autoCrossfade = !project_.autoCrossfade; }); });
        option(m, "Criar clipes com fades manuais", "", "playlist.fades.manuais", false);
        option(m, "Encaixar as alças dos fades", "", "playlist.fades.encaixe", false);
        m.header("Exibir");
        option(m, "Mostrar a prévia dos fades", "", "playlist.fades.ver", true);
        option(m, "Mostrar a escala do ganho", "", "playlist.ganho.escala", true);
        option(m, "Mostrar o valor do ganho", "", "playlist.ganho.ver", true);
    } else if (focus_ == ClipSource::Audio && which == 7) {
        option(m, "Criar variantes ao esticar clipes de áudio", "", "playlist.variantes", true);
    } else {
        return;
    }
    // embaixo do ícone do foco; os de baixo abrem do lado
    const auto a = areas();
    const int x = a.box.getX(), low = a.add.getBottom() - 9;
    m.showAt(*this, which <= 4 ? juce::Point<int>(x + 2 + 26 * (which - 2), 21) : which == 5 ? juce::Point<int>(x + 32, low - 7) : juce::Point<int>(x + 52, low + 8));
}

// ---------------- canais dos clipes de áudio ----------------

std::vector<int> Playlist::audioChannels(bool onlyChosen) const {
    std::vector<int> out;
    if (!onlyChosen)
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
            if (const auto& channel = project_.channels[static_cast<size_t>(c)]; channel.clip && channel.sample != nullptr) out.push_back(c);
    for (const auto& c : clips())
        if (c.isAudio() && (c.chosen || !onlyChosen) && std::find(out.begin(), out.end(), c.channel) == out.end()) out.push_back(c.channel);
    return out;
}
/** Muda como o áudio destes canais toca. `scaled`: ele só fica mais longo ou mais curto, e os clipes vão junto. */
void Playlist::onChannels(const std::vector<int>& which, const std::function<void(ChannelData&)>& how, bool scaled) {
    if (which.empty()) return;
    checkpoint();
    for (const int c : which) {
        auto& channel = project_.channels[static_cast<size_t>(c)];
        const double before = channel.sample != nullptr ? secondsOf(*channel.sample) : 0;
        how(channel);
        prepareSound(channel, project_.tempo);
        arrange::keepWhole(project_, c, before, scaled);
    }
    changed(true);
}
void Playlist::fillStretchMenu(MenuBuilder& m, bool onlyChosen) { fillStretch(m, audioChannels(onlyChosen)); }
void Playlist::fillStretch(MenuBuilder& m, const std::vector<int>& channels) {
    using sample::Stretching;
    const auto put = [&](Stretching how) {
        m.item(sample::kStretchNames[static_cast<int>(how)], [this, channels, how] {
            onChannels(channels, [this, how](ChannelData& c) {
                c.prep.stretching = how;
                if (how == Stretching::Live && c.prep.steps <= 0 && c.source() != nullptr) // passa a acompanhar o andamento da música
                    c.prep.steps = juce::jmin(sample::kLongestSteps, static_cast<float>(secondsOf(*c.source())) * project_.tempo / 15.0f);
            }, true);
        }, !channels.empty());
    };
    m.header("Enquanto toca");
    put(Stretching::Tape);
    put(Stretching::Live);
    m.header("Antes de tocar");
    put(Stretching::General);
    put(Stretching::Voice);
    m.header("Especiais");
    put(Stretching::SlicesLonger);
    put(Stretching::SlicesMoved);
    m.line();
    put(Stretching::Auto);
}

/** Dois cliques num clipe: abre o que ele toca. `other`: um pattern vai para a outra janela (o piano roll ou o channel rack). */
void Playlist::openSource(const Clip& clip, float step, bool other) {
    if (clip.isAudio()) {
        if (host.openChannel) host.openChannel(clip.channel);
        return;
    }
    if (clip.isAutomation()) {
        if (host.openLane) host.openLane(clip.automation);
        return;
    }
    if (clip.pattern < 0 || clip.pattern >= static_cast<int>(project_.patterns.size()) || !host.openPattern) return;
    const auto& p = project_.patterns[static_cast<size_t>(clip.pattern)];
    const bool steps = std::all_of(p.notes.begin(), p.notes.end(), [this](const zest::Note& n) { return project_.isStep(n); });
    const bool rack = o_.editIn == 1 || (o_.editIn == 0 && steps);
    int first = -1; // o primeiro canal, na ordem da lista, com notas nele
    for (const auto& n : p.notes)
        if (first < 0 || n.channel < first) first = n.channel;
    host.openPattern(clip.pattern, first, o_.scrollTo ? step : 0, rack != other);
}

// ---------------- janelas ----------------

/** Pergunta o que copiar junto com as pistas escolhidas. */
void Playlist::cloneWindow() {
    if (track_ < 0) return;
    const arrange::Copies usual;
    ask::Box::Shape s;
    s.title = i18n::tr("Clonar"), s.message = i18n::tr(utf8("O que você quer clonar junto com a pista?"));
    s.marks = {{"Patterns", usual.patterns}, {utf8("Clipes de áudio"), usual.audio}, {utf8("Automações"), usual.automation}, {"Efeitos", usual.effects}, {"Rota da pista do mixer", usual.routing}, {"Pistas do grupo", usual.family}};
    s.buttons = {i18n::tr("Ok"), i18n::tr("Cancelar")};
    ask::open(s, this, [safe = SafePointer<Playlist>(this)](int button, ask::Box& box) {
        if (safe == nullptr || button != 0) return;
        const arrange::Copies what{box.marked(0), box.marked(1), box.marked(2), box.marked(3), box.marked(4), box.marked(5)};
        int made = -1;
        if (!safe->attempt([&](Project& p) { return (made = arrange::cloneTracks(p, safe->chosenTracks(), what)) >= 0; }, true)) return;
        const int count = std::abs(safe->trackEnd_ - safe->track_);
        safe->track_ = made;
        safe->trackEnd_ = made + count;
        safe->showTrack(made);
    });
}
void Playlist::bringWindow() {
    if (host.dialogs == nullptr || project_.arrangements.size() < 2) return;
    juce::StringArray names;
    std::vector<int> which;
    for (int i = 0; i < static_cast<int>(project_.arrangements.size()); ++i)
        if (i != project_.currentArrangement) names.add(project_.arrangementName(i)), which.push_back(i);
    host.dialogs->show(makeBringWindow(names, [safe = SafePointer<Playlist>(this), which](int from, int place, arrange::Blend how) {
        if (safe == nullptr || from >= static_cast<int>(which.size())) return;
        auto& p = safe->project_;
        const float at = place == 0 ? 0 : place == 1 ? p.barStart(safe->markerPlace()) : p.songLength();
        safe->edit([&] { arrange::bring(p, which[static_cast<size_t>(from)], at, how); });
    }));
}
void Playlist::clipWindow(const Chosen& which) {
    if (host.dialogs == nullptr || std::none_of(which.begin(), which.end(), [this](size_t i) { return clips()[i].isAudio(); })) return;
    auto window = makeClipProperties(project_, {[this] { checkpoint(); }, [this] { changed(); }, [this](int channel) { if (host.openChannel) host.openChannel(channel); }});
    properties_ = {window.get(), which, selected(), clips().size()};
    host.dialogs->show(std::move(window), false);
    properties_.window->show(which);
}
/** A janela de propriedades passa para os clipes de áudio que forem escolhidos; aberta para um só, continua nele até lá. */
void Playlist::tellWindow() {
    if (properties_.window == nullptr) return;
    const auto now = selected();
    const bool sound = std::any_of(now.begin(), now.end(), [this](size_t i) { return clips()[i].isAudio(); });
    if (now != properties_.chosen && sound) properties_.shown = now;
    else if (clips().size() != properties_.count) return properties_.window->dismiss(); // o número pode já ser de outro clipe
    properties_.chosen = now;
    properties_.count = clips().size();
    properties_.window->show(properties_.shown);
}

// ---------------- atalhos ----------------

bool Playlist::keyPressed(const juce::KeyPress& key) { return keyDown(key); }
bool Playlist::keyDown(const juce::KeyPress& pressed) {
    if (keys::run(keys::Place::Playlist, pressed)) return true;
    const auto key = keys::real(keys::Place::Playlist, pressed); // com as trocas da pessoa
    if (!key.isValid()) return false;
    using K = juce::KeyPress;
    using P = Playlist;
    enum { C = 1, S = 2, A = 4 };
    static const struct {
        int key, mods;
        void (*run)(P&);
    } shortcuts[] = {
        // ferramentas; com o teclado tocando notas, só com Shift
        {'P', 0, [](P& p) { p.setTool(Tool::Draw); }},
        {'B', 0, [](P& p) { p.setTool(Tool::Paint); }},
        {'D', 0, [](P& p) { p.setTool(Tool::Delete); }},
        {'T', 0, [](P& p) { p.setTool(Tool::Mute); }},
        {'S', 0, [](P& p) { p.setTool(Tool::Slip); }},
        {'C', 0, [](P& p) { p.setTool(Tool::Slice); }},
        {'E', 0, [](P& p) { p.setTool(Tool::Select); }},
        {'Z', 0, [](P& p) { p.setTool(Tool::Zoom); }},
        {'Y', 0, [](P& p) { p.setTool(Tool::Playback); }},
        {'P', S, [](P& p) { p.setTool(Tool::Draw); }},
        {'B', S, [](P& p) { p.setTool(Tool::Paint); }},
        {'D', S, [](P& p) { p.setTool(Tool::Delete); }},
        {'S', S, [](P& p) { p.setTool(Tool::Slip); }},
        {'E', S, [](P& p) { p.setTool(Tool::Select); }},
        {'Y', S, [](P& p) { p.setTool(Tool::Playback); }},
        {'M', 0, [](P& p) { p.nextFocus(); }},
        {'M', S, [](P& p) { p.setOption("playlist.esticar", !p.o_.stretch); }},
        {'F', S, [](P& p) { p.setOption("playlist.fades", !p.o_.fades); }},
        {K::F3Key, 0, [](P& p) { p.showOptions(nullptr); }},
        // editar
        {'X', C, [](P& p) { p.cutClips(); }},
        {'C', C, [](P& p) { p.copyClips(); }},
        {'V', C, [](P& p) { p.pasteClips(); }},
        {'B', C, [](P& p) { p.duplicateClips(); }},
        {K::deleteKey, 0, [](P& p) { p.deleteClips(); }},
        {K::leftKey, S, [](P& p) { p.shiftClips(-1, 0); }},
        {K::rightKey, S, [](P& p) { p.shiftClips(1, 0); }},
        {K::upKey, S, [](P& p) { p.shiftClips(0, -1); }},
        {K::downKey, S, [](P& p) { p.shiftClips(0, 1); }},
        {'V', C | S, [](P& p) { p.uniqueClips(p.selected()); }},
        {K::homeKey, C | A, [](P& p) { p.setOption("playlist.esquerda", !p.o_.resizeLeft); }},
        {'M', A, [](P& p) { p.muteClips(true); }},
        {'M', S | A, [](P& p) { p.muteClips(false); }},
        {K::insertKey, C, [](P& p) { p.space(true, false); }},
        {K::insertKey, C | A, [](P& p) { p.space(true, true); }},
        {K::deleteKey, C, [](P& p) { p.space(false, false); }},
        {'G', C, [](P& p) { p.mergeClips(p.targets(), false); }},
        {'G', C | S, [](P& p) { p.mergeClips(p.targets(), true); }},
        {'G', C | A, [](P& p) { p.mergeAutomation(); }},
        {K::insertKey, 0, [](P& p) { p.sliceHere(); }},
        {'7', 0, [](P& p) { p.pitchClips(-1); }},
        {'8', 0, [](P& p) { p.pitchClips(1); }},
        {'9', 0, [](P& p) { p.reverseClips(); }},
        // ferramentas da playlist
        {'Q', S, [](P& p) { p.quantizeClips(); }},
        {'C', C | A, [](P& p) { p.consolidate(p.selected(), false, false); }},
        {'C', C | A | S, [](P& p) { p.consolidate(p.selected(), true, false); }},
        {'B', C | S, [](P& p) { p.cloneWindow(); }},
        // selecionar e agrupar
        {'D', C, [](P& p) { p.deselect(); }},
        {'A', C, [](P& p) { p.selectAll(); }},
        {'C', S, [](P& p) { p.selectSource(p.source()); }},
        {'I', S, [](P& p) { p.select(arrange::inverted(p.project_, p.selected())); }},
        {K::returnKey, C, [](P& p) { p.selectTimeAround(); }},
        {K::leftKey, C, [](P& p) { p.moveTime(-1); }},
        {K::rightKey, C, [](P& p) { p.moveTime(1); }},
        {K::upKey, C, [](P& p) { p.chooseTrack(p.trackEnd_ - 1); }},
        {K::downKey, C, [](P& p) { p.chooseTrack(p.trackEnd_ + 1); }},
        {K::upKey, C | A, [](P& p) { p.chooseTrack(p.trackEnd_ - 1, true); }},
        {K::downKey, C | A, [](P& p) { p.chooseTrack(p.trackEnd_ + 1, true); }},
        {'G', S, [](P& p) { p.groupClips(true); }},
        {'G', A, [](P& p) { p.groupClips(false); }},
        // zoom, marcadores e seletor
        {K::pageUpKey, 0, [](P& p) { p.zoomBy(kZoomStep); }},
        {K::pageDownKey, 0, [](P& p) { p.zoomBy(1 / kZoomStep); }},
        {'Z', S, [](P& p) { p.zoomOnSelection(); }},
        {'5', 0, [](P& p) { p.zoomOnSelection(); }},
        {'T', A, [](P& p) { p.addMarkerAt(p.markerPlace()); }},
        {'P', C, [](P& p) { p.switchPerforming(); }},
        {'T', C, [](P& p) { p.autoMarker(); }},
        {'T', S, [](P& p) { p.placeLoop(); }},
        {'T', S | A, [](P& p) { p.addSignatureAt(p.markerPlace(), p.timeChosen() ? p.project_.loopEnd : -1.0f, -1); }},
        {'P', A, [](P& p) { p.setOption("playlist.seletor", !p.o_.picker); }},
        // andar pela grade
        {K::leftKey, 0, [](P& p) { p.first_ -= p.snap(), p.clampScroll(), p.repaint(); }},
        {K::rightKey, 0, [](P& p) { p.first_ += p.snap(), p.clampScroll(), p.repaint(); }},
        {K::upKey, 0, [](P& p) { p.rollBy(-1); }},
        {K::downKey, 0, [](P& p) { p.rollBy(1); }},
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
            case 4: flipZoom(); return true;
            case 5: zoomOnSelection(); return true;
            case 6: showZone(); return true;
            default: break;
        }
    if (held == 0 && code < 128 && juce::CharacterFunctions::isLetterOrDigit(static_cast<juce::juce_wchar>(code)) && typingActive && typingActive()) return false; // as letras são notas
    for (const auto& s : shortcuts)
        if (s.key == code && s.mods == held) {
            s.run(*this);
            return true;
        }
    return false;
}
