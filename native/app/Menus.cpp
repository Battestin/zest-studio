// Os oito menus de cima, na mesma ordem e com os mesmos submenus do FL Studio, e a busca de comandos.
// PATTERNS fica em PatternTools.cpp; importar e exportar, em FileTools.cpp.
#include "Outside.hpp"
#include "Ask.hpp"
#include "Catalog.hpp"
#include "MainComponent.hpp"

using theme::utf8;

juce::StringArray MainComponent::getMenuBarNames() {
    return {i18n::tr("ARQUIVO"), i18n::tr("EDITAR"), i18n::tr("ADICIONAR"), "PATTERNS", i18n::tr("VER"),
            i18n::tr(utf8("OPÇÕES")), i18n::tr("FERRAMENTAS"), i18n::tr("AJUDA")};
}

juce::PopupMenu MainComponent::getMenuForIndex(int index, const juce::String&) {
    if (index < 0 || index >= static_cast<int>(menuActions_.size())) return {};
    auto& actions = menuActions_[static_cast<size_t>(index)];
    actions.clear();
    MenuBuilder m(actions);
    m.keysOf(keys::Place::Global);
    switch (index) {
        case 0: fillFileMenu(m); break;
        case 1: fillEditMenu(m); break;
        case 2: fillAddMenu(m); break;
        case 3: fillPatternMenu(m); break;
        case 4: fillViewMenu(m); break;
        case 5: fillOptionsMenu(m); break;
        case 6: fillToolsMenu(m); break;
        default: fillHelpMenu(m); break;
    }
    return std::move(m.menu);
}

void MainComponent::menuItemSelected(int id, int menu) {
    if (menu < 0 || menu >= static_cast<int>(menuActions_.size())) return;
    const auto& actions = menuActions_[static_cast<size_t>(menu)];
    if (id < 1 || id > static_cast<int>(actions.size())) return;
    releaseTyping();
    if (isShowing()) grabKeyboardFocus(); // o teclado volta para os atalhos
    const auto action = actions[static_cast<size_t>(id - 1)];
    action();
}

/** Junta os itens de todos os menus numa lista pesquisável. */
void MainComponent::openSearch() {
    std::vector<CommandSearch::Command> commands;
    const auto menus = getMenuBarNames();
    const auto self = i18n::tr("Buscar comando");
    for (int m = 0; m < menus.size(); ++m) {
        auto popup = getMenuForIndex(m, {});
        for (juce::PopupMenu::MenuItemIterator it(popup, true); it.next();) {
            const auto& item = it.getItem();
            if (item.itemID <= 0 || !item.isEnabled || item.text.startsWith(self)) continue;
            const int id = item.itemID;
            commands.push_back({item.text, menus[m], item.shortcutKeyDescription, [this, m, id] {
                                    getMenuForIndex(m, {}); // refaz as ações daquele menu
                                    menuItemSelected(id, m);
                                }});
        }
    }
    search_.open(std::move(commands));
}

// ---------------- ARQUIVO ----------------

void MainComponent::fillFileMenu(MenuBuilder& m) {
    const bool saved = currentFile_.existsAsFile();
    const auto model = defaultTemplate();
    const auto called = juce::File::isAbsolutePath(model) ? juce::File(model).getFileNameWithoutExtension() : i18n::tr(model);
    m.item(i18n::tr("Novo") + " (" + called + ")", [this] { newFromTemplate(defaultTemplate()); })
        .sub("Novo a partir de um modelo", [this](MenuBuilder& s) { fillNewFrom(s); })
        .item(utf8("Abrir…"), "Ctrl+O", [this] { openProject(); })
        .line()
        .item("Salvar", "Ctrl+S", [this] { saveProject(); })
        .item(utf8("Salvar como…"), "Shift+Ctrl+S", [this] { saveProject({}, true); })
        .item(utf8("Salvar nova versão"), "Ctrl+N", [this] { saveNewVersion(); })
        .item(utf8("Salvar numa pasta nova…"), [this] { saveToProjectFolder(); })
        .item(utf8("Salvar como modelo…"), [this] { saveAsTemplate(); })
        .item(utf8("Apagar áudios sem uso e salvar"), [this] { purgeAndSave(); }, saved)
        .line()
        .sub("Importar", [this](MenuBuilder& s) { fillImportMenu(s); })
        .sub("Exportar", [this](MenuBuilder& s) { fillExportMenu(s); })
        .line()
        .item(utf8("Voltar ao último backup"), [this] { revertToBackup(); }, !backups().isEmpty())
        .line();
    const auto recent = recentFiles();
    static const char* const keys[] = {"Alt+1", "Alt+2", "Alt+3", "Alt+4", "Alt+5", "Alt+6", "Alt+7", "Alt+8", "Alt+9", "Alt+0"};
    for (int i = 0; i < juce::jmin(10, recent.size()); ++i)
        m.item(juce::File(recent[i]).getFileNameWithoutExtension(), keys[i], [this, i] { openRecent(i); });
    if (!recent.isEmpty()) m.line();
    m.item("Sair", [this] { closeButton_.onClick(); });
}

// ---------------- EDITAR ----------------

/** Manda uma tecla para o conteúdo da janela da frente (recortar, copiar e colar valem para ela). */
bool MainComponent::sendToFront(const juce::KeyPress& key) {
    auto* panel = frontPanel();
    return panel != nullptr && panel->content().keyPressed(key);
}

std::optional<keys::Place> MainComponent::frontPlace() const {
    const auto* front = frontPanel();
    if (front == &rackPanel_) return keys::Place::Rack;
    if (front == &mixerPanel_) return keys::Place::Mixer;
    if (front == &pianoPanel_) return keys::Place::Piano;
    if (front == &playlistPanel_) return keys::Place::Playlist;
    return {};
}
/** De onde a lista de atalhos tira as ações. */
void MainComponent::nameShortcuts() {
    keys::source(keys::Place::Global, [this](MenuBuilder& m) {
        m.sub("Arquivo", [this](MenuBuilder& s) { fillFileMenu(s); })
            .sub("Editar", [this](MenuBuilder& s) { fillEditMenu(s); })
            .sub("Adicionar", [this](MenuBuilder& s) { fillAddMenu(s); })
            .sub("Patterns", [this](MenuBuilder& s) { fillPatternMenu(s); })
            .sub("Ver", [this](MenuBuilder& s) { fillViewMenu(s); })
            .sub(utf8("Opções"), [this](MenuBuilder& s) { fillOptionsMenu(s); })
            .sub("Ferramentas", [this](MenuBuilder& s) { fillToolsMenu(s); })
            .sub("Ajuda", [this](MenuBuilder& s) { fillHelpMenu(s); });
    });
    keys::source(keys::Place::Rack, [this](MenuBuilder& m) { rack_.fillOptions(m); });
    keys::source(keys::Place::Mixer, [this](MenuBuilder& m) { mixer_.fillOptions(m); });
    keys::source(keys::Place::Piano, [this](MenuBuilder& m) { pianoRoll_.fillOptions(m); });
    keys::source(keys::Place::Playlist, [this](MenuBuilder& m) { playlist_.fillOptions(m); });
    keys::source(keys::Place::Browser, [this](MenuBuilder& m) { browser_.fillOptions(m); });
}

FloatingPanel* MainComponent::frontPanel() const {
    for (int i = workspace_.getNumChildComponents() - 1; i >= 0; --i)
        if (auto* panel = dynamic_cast<FloatingPanel*>(workspace_.getChildComponent(i)); panel != nullptr && panel->isVisible()) return panel;
    return nullptr;
}

void MainComponent::fillEditMenu(MenuBuilder& m) {
    const auto key = [this](int code) { return [this, code] {
        const keys::Usual usual;
        sendToFront(juce::KeyPress(code, juce::ModifierKeys::ctrlModifier, 0));
    }; };
    m.item("Desfazer", "Ctrl+Z", [this] { undoOrRedo(false); }, history_.canUndo())
        .item("Refazer", "Ctrl+Y", [this] { undoOrRedo(true); }, history_.canRedo())
        .line()
        .item("Recortar", "Ctrl+X", key('X'))
        .item("Copiar", "Ctrl+C", key('C'))
        .item("Colar", "Ctrl+V", key('V'));
}

// ---------------- ADICIONAR ----------------

void MainComponent::addEffect(zest::EffectType type) {
    mixerPanel_.open();
    mixer_.addEffect(makeSlot(type));
}

void MainComponent::fillAddMenu(MenuBuilder& m) {
    m.header("Canal");
    catalog::fillInstruments(m, plugins_.instrumentNames(), [this](const catalog::Source& s) { addSource(s); }, [this] { openPluginPicker(); });
    m.column().header("Outros").sub("Efeito", [this](MenuBuilder& s) {
        catalog::fillEffects(s, plugins_.names(), [this](zest::EffectType type) { addEffect(type); },
                             [this](int index) {
                                 mixerPanel_.open();
                                 backupBeforeRisk();
                                 mixer_.addEffect(plugins_.slotFor(index));
                             },
                             [this] { openPluginPicker(); });
    });
    m.item("Seletor de plugins", "F8", [this] { openPluginPicker(); })
        .item(utf8("Ver os plugins no browser"), "Shift+F8", [this] { showInBrowser(Browser::Tab::Plugins); })
        .item(utf8("Ver os plugins instalados"), [this] { showInBrowser(Browser::Tab::Plugins, "plugins/installed"); })
        .item(utf8("Ver os modelos"), [this] { showInBrowser(Browser::Tab::All, "models"); })
        .line()
        .item(utf8("Atualizar a lista de plugins"), [this] { scanPlugins(); })
        .item("Gerenciar plugins", [this] { openPluginManager(); })
        .line()
        .item(utf8("Automação do último controle mexido"), [this] { createAutomationClip(tweaked_.front()); }, !tweaked_.empty())
        .line()
        .item("Pattern", [this] { addPattern(false); });
}

// ---------------- VER ----------------

void MainComponent::fillViewMenu(MenuBuilder& m) {
    const auto window = [&](const char* name, const char* key, FloatingPanel& panel, std::function<void()> before = {}) {
        m.tick(utf8(name), key, panel.isVisible(), [this, &panel, before] {
            if (before) before();
            if (panel.isVisible()) panel.setVisible(false);
            else panel.open();
            updateToolbar();
        });
    };
    m.header("Janelas");
    window("Playlist", "F5", playlistPanel_);
    window("Piano roll", "F7", pianoPanel_);
    window("Channel rack", "F6", rackPanel_);
    window("Mixer", "F9", mixerPanel_);
    m.tick("Browser", "Alt+F8", browserVisible(), [this] { setBrowserVisible(!browserVisible()); })
        .item("Seletor do projeto", "Ctrl+F8", [this] { openProjectPicker(); })
        .item("Seletor de plugins", "F8", [this] { openPluginPicker(); })
        .item("Marcador de tempo", "Ctrl+F5", [this] { openTempoTapper(); });
    window("Controlador de toque", "Alt+F7", touchPanel_);
    window("Automação", "", automationPanel_);
    window("Editor de áudio", "", samplePanel_, [this] { sampleEditor_.refresh(); });
    window("Performance", "", performancePanel_);
    window("Macros", "", macrosPanel_, [this] { macros_.refresh(); });
    window("Analisador de som", "", analyzerPanel_, [this] { refreshAnalyzer(); });
    m.sub("Barras", [this](MenuBuilder& s) { fillToolbarMenu(s); })
        .item("Monitor de desempenho dos plugins", [this] { openPluginMonitor(); })
        .header(utf8("Disposição"))
        .item("Fechar todas as janelas", "F12", [this] { closeWindows(true); })
        .item("Fechar todas as janelas de plugins", "Alt+F12", [this] { closePluginWindows(); })
        .item("Fechar todas as janelas sem foco", "Ctrl+F12", [this] { closeWindows(false); })
        .item("Alinhar todos os editores de canal", "Shift+F12", [this] { alignChannelEditors(); })
        .sub("Arrumar janelas", [this](MenuBuilder& s) { fillLayoutMenu(s); })
        .sub("Fundo", [this](MenuBuilder& s) { fillBackgroundMenu(s); })
        .header("Browser")
        .item(utf8("Histórico"), [this] { showInBrowser(Browser::Tab::Project, "history"); })
        .item("Patterns", [this] { showInBrowser(Browser::Tab::Project, "patterns"); })
        .item("Geradores em uso", [this] { showInBrowser(Browser::Tab::Project, "generators"); })
        .item("Efeitos em uso", [this] { showInBrowser(Browser::Tab::Project, "effects"); })
        .item("Controle remoto", [this] { showInBrowser(Browser::Tab::Project, "remote"); })
        .item("Banco de plugins", "Shift+F8", [this] { showInBrowser(Browser::Tab::Plugins); })
        .header("Ir para")
        .item(utf8("Próximo marcador"), "Alt+Right", [this] { jumpToMarker(1); })
        .item("Marcador anterior", "Alt+Left", [this] { jumpToMarker(-1); });
}

// ---------------- OPÇÕES ----------------

void MainComponent::fillOptionsMenu(MenuBuilder& m) {
    const auto page = [&](const char* name, const char* key, SettingsTab tab) { m.item(utf8(name), key, [this, tab] { openSettings(tab); }); };
    m.header("Sistema");
    page("Configurações de MIDI", "F10", SettingsTab::Midi);
    page("Configurações de áudio", "", SettingsTab::Audio);
    page("Configurações gerais", "", SettingsTab::General);
    page("Configurações de arquivo", "", SettingsTab::File);
    page("Configurações de tema", "", SettingsTab::Theme);
    m.item("Gerenciar plugins", [this] { openPluginManager(); }).item("Gerenciar atalhos", [this] { showHelp(); }).header("Projeto");
    page("Configurações do projeto", "", SettingsTab::Project);
    page("Informações do projeto", "F11", SettingsTab::Info);
    m.header(utf8("Informações"));
    page("Registro para diagnóstico", "", SettingsTab::Debug);
    page("Sobre o Zest Studio", "", SettingsTab::About);

    m.header("MIDI")
        .tick("Ligar o controle remoto MIDI", prefs::flag("midi.remoto", true), [] { prefs::toggle("midi.remoto", true); })
        .tick(utf8("Ligar a saída MIDI"), prefs::flag("midi.saida", true), [this] {
            prefs::toggle("midi.saida", true);
            syncSender_.setNotes(prefs::flag("midi.saida", true));
        })
        .tick("Ligar o sincronismo MIDI (mestre)", syncSender_.clock(), [this] { toggleSend(!syncSender_.clock(), syncSender_.timecode()); });

    m.header("Chaves")
        .tick("Teclado do computador como piano", "Ctrl+T", typing_, [this] { toggleTyping(); })
        .tick(utf8("Metrônomo"), "Ctrl+M", metronome_, [this] { toggleMetronome(); })
        .tick("Contagem antes de gravar", "Ctrl+P", countIn_, [this] { countIn_ = !countIn_; updateTransportButtons(); })
        .tick(utf8("Começar com a primeira nota"), "Ctrl+I", startOnInput_, [this] { startOnInput_ = !startOnInput_; })
        .tick(utf8("Misturar as notas gravadas"), "Ctrl+B", blend_, [this] { setBlend(!blend_); })
        .tick("Editar passo a passo", "Ctrl+E", stepEdit_, [this] { setStepEdit(!stepEdit_); })
        .tick("Gravar em volta", loopRecord_, [this] { setLoopRecord(!loopRecord_); })
        .tick(utf8("Rolagem automática"), follow_, [this] { setFollow(!follow_); })
        .tick("Usar os grupos", "Shift+Alt+G", prefs::flag("grupos", true), [] { prefs::toggle("grupos", true); })
        .tick("Ligar os controles em sequência", "Ctrl+J", multilink_, [this] { toggleMultilink(); });
}

// ---------------- FERRAMENTAS ----------------

void MainComponent::fillToolsMenu(MenuBuilder& m) {
    if (const auto tools = outside::all(); !tools.empty()) {
        m.header("Programas de fora");
        for (int i = 0; i < static_cast<int>(tools.size()); ++i) m.item(tools[static_cast<size_t>(i)].name, [this, i] { openOutside(i); });
        m.header("Ferramentas¦menu");
    }
    m.item(utf8("Procurar no browser…"), "Ctrl+F", [this] { findInBrowser(); })
        .sub(utf8("Gravar áudio com um clique"), [this](MenuBuilder& s) { fillOneClickMenu(s); })
        .item(utf8("Riff machine…"), [this] {
            pianoPanel_.open();
            pianoRoll_.openTool(PianoRoll::Box::Riff);
        })
        .item(utf8("Progressão de acordes…"), [this] {
            pianoPanel_.open();
            pianoRoll_.openTool(PianoRoll::Box::Chords);
        })
        .header(utf8("Área de transferência"))
        .item(utf8("Salvar o áudio copiado no browser"), [this] { saveClipboard(true); }, sampleEditor_.hasClipboard())
        .item("Salvar as notas copiadas no browser", [this] { saveClipboard(false); }, !pianoRoll_.clipboard().empty())
        .header("Registro das notas tocadas")
        .sub("Passar para o pattern atual", [this](MenuBuilder& s) {
            for (const int minutes : {2, 5, 10, 20, 30})
                s.item(utf8("Últimos ") + juce::String(minutes) + " minutos", [this, minutes] { dumpScoreLog(minutes); }, !scoreLog_.empty());
        })
        .item("Limpar o registro", [this] { scoreLog_.clear(); }, !scoreLog_.empty())
        .header(audioLog_.on() ? i18n::tr(utf8("Registro do áudio (memória usada: # MB)")).replace("#", juce::String(audioLog_.megabytes())) : i18n::tr(utf8("Registro do áudio")))
        .tick("Ligado", audioLog_.on(), [this] { setAudioLog(!audioLog_.on(), audioLog_.minutes()); })
        .sub(utf8("Configurações"), [this](MenuBuilder& s) {
            s.header(utf8("Tamanho máximo"));
            for (const int minutes : {1, 2, 5, 10})
                s.radio(juce::String(minutes) + (minutes == 1 ? " minuto" : " minutos"), audioLog_.minutes() == minutes,
                        [this, minutes] { setAudioLog(audioLog_.on(), minutes); });
        })
        .item(utf8("Passar para o editor de áudio"), [this] { dumpAudioLog(); }, audioLog_.on())
        .header(utf8("Últimos controles mexidos"));
    const auto last = [&](const char* name, size_t which) {
        m.sub(utf8(name), [&](MenuBuilder& s) {
            if (which >= tweaked_.size()) return;
            s.header(nameOf(tweaked_[which]));
            fillControlMenu(s, controlOf(tweaked_[which]));
        });
    };
    last("Último mexido", 0);
    last("Penúltimo mexido", 1);

    m.column()
        .header("Macros")
        .item("Parar o som", "Ctrl+H", [this] { panic(); })
        .item(utf8("Cancelar a gravação"), [this] { cancelRecording(); }, record_ && playing_)
        .line()
        .item("Preparar para performance ao vivo", [this] { prepareForPerformance(); })
        .item(utf8("Selecionar os canais sem uso"), [this] { rackPanel_.open(); rack_.selectUnused(); })
        .item(utf8("Tirar os clipes de áudio sem uso"), [this] {
            const int gone = purgeUnusedAudio();
            report(juce::Result::ok(), gone == 0 ? utf8("Todos os áudios estão em uso.") : utf8("Áudios tirados do projeto: ") + juce::String(gone));
        })
        .sub(utf8("Todos os clipes de áudio passam a"), [this](MenuBuilder& s) { playlist_.fillStretchMenu(s, false); })
        .sub(utf8("Os clipes de áudio selecionados passam a"), [this](MenuBuilder& s) { playlist_.fillStretchMenu(s, true); })
        .item(utf8("Travar as pistas no conteúdo"), [this] { playlist_.lockTracks(true); })
        .item(utf8("Destravar todas as pistas"), [this] { playlist_.lockTracks(false); })
        .item("Zerar as pistas vazias", [this] { playlist_.resetEmptyTracks(); })
        .item(utf8("Apagar áudios sem uso e salvar"), [this] { purgeAndSave(); }, currentFile_.existsAsFile())
        .sub("Todos os editores de plugins ficam", [this](MenuBuilder& s) {
            const bool above = prefs::flag("plugins.acima", true);
            s.radio(utf8("Presos à janela"), above, [this] { setPluginsAbove(true); }).radio("Soltos", !above, [this] { setPluginsAbove(false); });
        })
        .sub(utf8("Mudar a entrada e a saída dos canais selecionados para"), [this](MenuBuilder& s) {
            for (int i = 0; i < static_cast<int>(std::size(sample::kDeclickNames)); ++i)
                s.item(utf8(sample::kDeclickNames[i]), [this, i] {
                    checkpoint();
                    rack_.forSelected([this, i](int c) { project_.channels[static_cast<size_t>(c)].config.declick = i; });
                    channelsDirty_ = true;
                    touched();
                });
        });
}

// ---------------- AJUDA ----------------

void MainComponent::fillHelpMenu(MenuBuilder& m) {
    const auto open = [](const char* where) { return [where] { juce::URL("https://github.com/Battestin/zest-studio" + juce::String(where)).launchInDefaultBrowser(); }; };
    m.item(utf8("Índice da ajuda"), open("#readme"))
        .item(utf8("Buscar comando…"), "Alt+F1", [this] { openSearch(); })
        .item("Atalhos do teclado", "F1", [this] { showHelp(); })
        .sub("Tutoriais", [this](MenuBuilder& s) {
            s.item("Sua primeira batida", [this] { openTutorial(0); }).item("Sua primeira melodia", [this] { openTutorial(1); });
        })
        .header("Suporte")
        .item(utf8("Diagnóstico"), [this] { openSettings(SettingsTab::Debug); })
        .item("Novidades", open("/releases"))
        .header("Na internet")
        .item(utf8("Página do Zest Studio"), open(""))
        .item("Contar um problema", open("/issues/new"))
        .line()
        .item(utf8("Sobre…"), [this] { openSettings(SettingsTab::About); });
}
