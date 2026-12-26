// O menu ARQUIVO: modelos, versões, recentes, cópias de segurança, importar e exportar.
#include "Logbook.hpp"
#include "Outside.hpp"
#include "Ask.hpp"
#include "MainComponent.hpp"
#include "RenderBox.hpp"
#include "SettingsWindow.hpp"

using theme::utf8;

namespace {
constexpr int kRecent = 10;

Project withSends(Project p) {
    const std::pair<const char*, zest::EffectType> sends[] = {{"Reverb", zest::EffectType::Reverb}, {"Delay", zest::EffectType::Delay},
                                                              {"Chorus", zest::EffectType::Chorus}, {"Paralelo", zest::EffectType::Compressor}};
    for (int i = 0; i < 4; ++i) {
        auto& m = p.insert(p.strips - 3 + i);
        m.name = "Send " + juce::String(i + 1);
        auto slot = makeSlot(sends[i].second);
        if (sends[i].second == zest::EffectType::Reverb || sends[i].second == zest::EffectType::Delay) // num send só o efeito interessa
            slot.params[sends[i].second == zest::EffectType::Reverb ? 1u : 2u] = 1;
        m.add(slot);
    }
    return p;
}
Project empty() {
    Project p = Project::blank();
    p.channels.resize(1);
    p.channels.front() = makeChannel(zest::Instrument::Sampler);
    p.currentChannel = 0;
    return p;
}
struct Template {
    const char *name, *symbol, *about;
    Project (*make)();
};
const Template kTemplates[] = {
    {"Básico com limiter", "drummachine", "Bumbo, palma, chimbal e caixa prontos para tocar, com um limiter na saída.", [] {
         Project p = Project::blank();
         p.insert(0).add(makeSlot(zest::EffectType::Limiter));
         return p;
     }},
    {"Básico", "stepseq", "Bumbo, palma, chimbal e caixa prontos para tocar, sem nada na saída.", [] { return Project::blank(); }},
    {"Delay e reverb", "reverb", "Um delay e um reverb, cada um no seu canal de envio.", [] {
         Project p = withSends(Project::blank());
         for (int i = p.strips - 1; i <= p.strips; ++i) p.inserts[static_cast<size_t>(i)] = Project::blank().inserts[static_cast<size_t>(i)];
         return p;
     }},
    {"Vazio com 4 sends", "jack", "Só um canal vazio, com quatro envios já ligados no mixer.", [] { return withSends(empty()); }},
    {"Vazio", "document", "Um projeto limpo, para começar do zero.", empty},
};
} // namespace

// ---------------- novo e modelos ----------------

juce::File MainComponent::templatesFolder() { return settingsFile("Modelos"); }

/** O modelo de "Novo": o nome de um embutido ou o caminho de um arquivo. */
juce::String MainComponent::defaultTemplate() {
    const auto chosen = prefs::get("modelo").toString();
    return chosen.isEmpty() || (juce::File::isAbsolutePath(chosen) && !juce::File(chosen).existsAsFile()) ? utf8(kTemplates[0].name) : chosen;
}

Project MainComponent::makeTemplate(const juce::String& which) {
    for (const auto& t : kTemplates)
        if (which == utf8(t.name)) return t.make();
    Project p = Project::blank();
    if (juce::File::isAbsolutePath(which) && p.load(juce::File(which)).failed()) p = Project::blank();
    return p;
}

/** Uma lista simples, com o modelo de agora marcado. */
void MainComponent::fillTemplates(MenuBuilder& m, std::function<void(const juce::String&)> pick) {
    const auto now = defaultTemplate();
    for (const auto& t : kTemplates) m.pick(utf8(t.name), now == utf8(t.name), "", [pick, name = utf8(t.name)] { pick(name); });
    auto files = templatesFolder().findChildFiles(juce::File::findFiles, false, "*.zestproj");
    files.sort();
    if (!files.isEmpty()) m.line();
    for (const auto& f : files) m.pick(f.getFileNameWithoutExtension(), now == f.getFullPathName(), "", [pick, f] { pick(f.getFullPathName()); });
}
void MainComponent::fillNewFrom(MenuBuilder& m) {
    const auto card = [this](MenuBuilder& to, const Template& t) {
        to.card(t.symbol, utf8(t.name), utf8(t.about), &t == &kTemplates[0], [this, name = utf8(t.name)] { newFromTemplate(name); });
    };
    m.sub(utf8("Mínimos"), [&](MenuBuilder& s) { for (const auto& t : kTemplates) card(s, t); });
    auto files = templatesFolder().findChildFiles(juce::File::findFiles, false, "*.zestproj");
    files.sort();
    if (!files.isEmpty())
        m.sub(utf8("Meus modelos¦projeto"), [&](MenuBuilder& s) { for (const auto& f : files) s.item(f.getFileNameWithoutExtension(), [this, f] { newFromTemplate(f.getFullPathName()); }); });
    m.line();
    card(m, kTemplates[std::size(kTemplates) - 1]);
    m.line().item(utf8("Trocar o modelo que o Novo usa…"), [this] {
        openSettings(SettingsTab::General);
        if (auto* open = dynamic_cast<SettingsWindow*>(settings_.current())) open->unfold("Outros¦configurações");
    });
}

/** Pergunta antes de largar o que não foi salvo. */
void MainComponent::whenSafe(std::function<void()> go) {
    if (!hasUnsavedChanges()) {
        go();
        return;
    }
    if (saveBox_ != nullptr) return; // já está perguntando
    ask::Box::Shape s;
    s.title = i18n::tr("Confirmar"), s.message = i18n::tr(utf8("Salvar as mudanças em #?")), s.sign = '?';
    s.names = {currentFile_ == juce::File() ? i18n::tr("sem nome") + ".zestproj" : currentFile_.getFileName()};
    s.buttons = {i18n::tr("Sim"), i18n::tr(utf8("Não")), i18n::tr("Cancelar")};
    saveBox_ = ask::open(s, this, [safe = self_, go = std::move(go)](int button, ask::Box&) {
        if (safe == nullptr) return;
        safe->saveBox_ = nullptr;
        if (button == 0) safe->saveProject(go);
        else if (button == 1) go();
    });
}

void MainComponent::newFromTemplate(const juce::String& which) {
    whenSafe([this, which] { startNewProject(which); });
}
juce::StringArray MainComponent::templateNames() {
    juce::StringArray names;
    for (const auto& t : kTemplates) names.add(utf8(t.name));
    return names;
}

// ---------------- salvar ----------------

/** "Musica.zestproj" vira "Musica_2.zestproj", depois "_3"... sem mexer nos anteriores. */
void MainComponent::saveNewVersion() {
    if (!currentFile_.existsAsFile()) {
        saveProject({}, true);
        return;
    }
    auto name = currentFile_.getFileNameWithoutExtension();
    int number = 1;
    if (const auto tail = name.fromLastOccurrenceOf("_", false, false); name.contains("_") && tail.isNotEmpty() && tail.containsOnly("0123456789")) {
        number = tail.getIntValue();
        name = name.upToLastOccurrenceOf("_", false, false);
    }
    juce::File next;
    do next = currentFile_.getSiblingFile(name + "_" + juce::String(++number) + ".zestproj");
    while (next.existsAsFile());
    saveTo(next, {});
}

/** Uma pasta com o nome da música: o projeto e uma cópia de cada áudio em WAV. */
void MainComponent::saveToProjectFolder() {
    chooseFile(utf8("Onde criar a pasta do projeto"), {}, "", true, [this](const juce::File& folder) {
        ask::text("Salvar numa pasta nova", "Nome do projeto:", currentFile_ == juce::File() ? i18n::tr("Minha musica") : currentFile_.getFileNameWithoutExtension(),
                  [this, folder](const juce::String& typed) {
                      const auto name = juce::File::createLegalFileName(typed.trim());
                      if (name.isEmpty()) return;
                      const auto home = folder.getNonexistentChildFile(name, "");
                      if (home.createDirectory().failed()) {
                          report(juce::Result::fail(utf8("Não foi possível criar a pasta.")), {});
                          return;
                      }
                      bool sounds = false;
                      for (const auto& c : project_.channels) sounds = sounds || c.sample != nullptr;
                      if (sounds)
                          if (const auto copied = exportSamples(project_, home.getChildFile("Audio")); copied.failed()) {
                              report(copied, {});
                              return;
                          }
                      saveTo(home.getChildFile(name + ".zestproj"), {});
                  });
    });
}

void MainComponent::saveAsTemplate() {
    ask::text("Salvar como modelo", "Nome do modelo:", currentFile_.getFileNameWithoutExtension(), [this](const juce::String& typed) {
        const auto name = juce::File::createLegalFileName(typed.trim());
        if (name.isEmpty()) return;
        const auto file = templatesFolder().getChildFile(name + ".zestproj");
        const auto write = [this, file] {
            capturePlugins();
            const auto made = file.getParentDirectory().createDirectory();
            report(made.failed() ? made : project_.save(file), utf8("Modelo salvo: ") + file.getFileNameWithoutExtension());
        };
        if (file.existsAsFile()) ask::confirm(i18n::tr(utf8("Já existe um modelo chamado #. Trocar por este?")), {name}, this, write, "", '?');
        else write();
    });
}

/** Tira do projeto os áudios que nenhuma nota nem clipe usa. Devolve quantos saíram. */
int MainComponent::purgeUnusedAudio() {
    std::vector<int> unused;
    for (int i = 0; i < static_cast<int>(project_.channels.size()); ++i) {
        const auto& channel = project_.channels[static_cast<size_t>(i)];
        if (channel.config.type != zest::Instrument::Sampler || channel.sample == nullptr) continue;
        bool used = false;
        project_.eachArrangement([&](const Arrangement& a) {
            for (const auto& c : a.clips) used = used || c.channel == i;
        });
        for (const auto& p : project_.patterns) {
            used = used || p.padAudio == i;
            for (const auto& n : p.notes) used = used || n.channel == i;
        }
        if (!used) unused.push_back(i);
    }
    if (unused.empty() || unused.size() >= project_.channels.size()) return 0;
    capturePlugins();
    checkpoint();
    for (int i = pluginWindows_.size(); --i >= 0;)
        if (pluginWindows_[i]->slotId < 0) pluginWindows_.remove(i);
    for (size_t i = unused.size(); i-- > 0;) rack::remove(project_, unused[i]);
    channelPanel_.setVisible(false);
    channelListChanged();
    return static_cast<int>(unused.size());
}

void MainComponent::purgeAndSave() {
    const int gone = purgeUnusedAudio();
    saveProject([this, gone] {
        report(juce::Result::ok(), gone == 0 ? utf8("Projeto salvo. Todos os áudios estão em uso.")
                                             : utf8("Projeto salvo sem os áudios que não eram usados: ") + juce::String(gone));
    });
}

// ---------------- recentes e cópias de segurança ----------------

juce::StringArray MainComponent::recentFiles() const {
    juce::StringArray files;
    if (const auto* list = prefs::get("recentes").getArray())
        for (const auto& f : *list) files.add(f.toString());
    return files;
}
void MainComponent::addRecent(const juce::File& file) {
    auto files = recentFiles();
    files.removeString(file.getFullPathName());
    files.insert(0, file.getFullPathName());
    juce::Array<juce::var> list;
    for (int i = 0; i < juce::jmin(kRecent, files.size()); ++i) list.add(files[i]);
    prefs::set("recentes", list);
}
void MainComponent::openRecent(int index) {
    const auto files = recentFiles();
    if (index < 0 || index >= files.size()) return;
    whenSafe([this, file = juce::File(files[index])] {
        if (file.existsAsFile()) openFile(file);
        else report(juce::Result::fail(utf8("O arquivo não está mais lá: ") + file.getFullPathName()), {});
    });
}

/** A pasta que o projeto escolheu para as coisas dele; nenhuma se ele não quis ou ainda não foi salvo. */
juce::File MainComponent::dataFolder() const {
    if (project_.dataFolder == ".") return currentFile_ == juce::File() ? juce::File() : currentFile_.getSiblingFile(currentFile_.getFileNameWithoutExtension() + "_dados");
    return project_.dataFolder.isEmpty() ? juce::File() : juce::File(project_.dataFolder);
}
juce::File MainComponent::backupFolder() const {
    const auto own = dataFolder();
    return prefs::number("backup.lugar", 0) == 1 && own != juce::File() ? own.getChildFile("Backup") : settingsFile("Backup");
}

/** De tempos em tempos, se algo mudou. */
void MainComponent::keepBackup() {
    static constexpr juce::uint32 kMinutes[] = {10, 15, 10, 5, 5, 1};
    const int pace = juce::jlimit(0, 5, prefs::number("backup.ritmo", 2));
    const auto now = juce::Time::getMillisecondCounter();
    if (!rememberDevices || playing_ || now - lastBackup_ <= kMinutes[pace] * 60000) return;
    if (lastBackup_ != 0 && backedUpEdits_ != edits_) {
        if (pace > 0) writeBackup();
        else if (hasUnsavedChanges()) report(juce::Result::ok(), utf8("Faz tempo que você não salva o projeto."));
    }
    lastBackup_ = now;
    backedUpEdits_ = edits_;
}
void MainComponent::backupBeforeRisk() {
    if (!rememberDevices || prefs::number("backup.ritmo", 2) < 4 || backedUpEdits_ == edits_) return;
    writeBackup();
    lastBackup_ = juce::Time::getMillisecondCounter();
    backedUpEdits_ = edits_;
}

/** Uma cópia com a data no nome; guarda as mais novas e apaga o excesso. */
void MainComponent::writeBackup() {
    const int most = juce::jlimit(1, 100, prefs::number("backup.maximo", 20));
    const auto name = currentFile_ == juce::File() ? i18n::tr("sem nome") : currentFile_.getFileNameWithoutExtension();
    const auto file = backupFolder().getChildFile(juce::File::createLegalFileName(name + juce::Time::getCurrentTime().formatted(" (%Y-%m-%d %Hh%M)")) + ".zestproj");
    if (backupFolder().createDirectory().failed()) return;
    capturePlugins();
    logbook::add(utf8("Cópia de segurança: ") + file.getFileName());
    if (project_.save(file).failed()) return;
    auto files = backups();
    while (files.size() > most) {
        files.getLast().deleteFile();
        files.removeLast();
    }
}
/** Da mais nova para a mais antiga. */
juce::Array<juce::File> MainComponent::backups() const {
    auto files = backupFolder().findChildFiles(juce::File::findFiles, false, "*.zestproj");
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    return files;
}
void MainComponent::revertToBackup() {
    const auto files = backups();
    if (files.isEmpty()) {
        report(juce::Result::ok(), utf8("Ainda não há cópia de segurança."));
        return;
    }
    ask::confirm(i18n::tr(utf8("O projeto aberto vai ser trocado pela cópia de #.")), {files[0].getLastModificationTime().formatted("%d/%m %H:%M")}, this, [this, file = files[0]] {
        const auto keep = currentFile_;
        openFile(file);
        currentFile_ = keep; // salvar continua indo para o arquivo da pessoa
        touched();
    });
}

// ---------------- importar e exportar ----------------

/** Abre a janela do sistema para escolher um arquivo (ou uma pasta) e chama `done` só se algo foi escolhido. */
void MainComponent::chooseFile(const juce::String& title, const juce::File& start, const juce::String& types, bool folder, std::function<void(const juce::File&)> done) {
    chooser_ = std::make_unique<juce::FileChooser>(i18n::tr(title), start, types);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles),
                          [done](const juce::FileChooser& chooser) {
                              if (chooser.getResult() != juce::File()) done(chooser.getResult());
                          });
}
void MainComponent::chooseSave(const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)> done) {
    const auto start = (currentFile_ == juce::File() ? documentsFolder().getChildFile(extension == "zestproj" ? "Projetos" : "Renderizados") : currentFile_.getParentDirectory()).getChildFile(name);
    chooser_ = std::make_unique<juce::FileChooser>(i18n::tr(title), start, "*." + extension);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [done, extension](const juce::FileChooser& chooser) {
                              if (chooser.getResult() != juce::File()) done(chooser.getResult().withFileExtension(extension));
                          });
    juce::Timer::callAfterDelay(120, [] { // sem a janela do sistema, a do JUCE abre com o nome pronto para trocar
        auto* window = dynamic_cast<juce::FileChooserDialogBox*>(juce::Component::getCurrentlyModalComponent());
        const std::function<juce::TextEditor*(juce::Component&)> field = [&](juce::Component& in) -> juce::TextEditor* {
            for (auto* child : in.getChildren()) {
                if (auto* text = dynamic_cast<juce::TextEditor*>(child); text != nullptr && !text->isReadOnly()) return text;
                if (dynamic_cast<juce::ComboBox*>(child) != nullptr) continue;
                if (auto* text = field(*child)) return text;
            }
            return nullptr;
        };
        if (auto* name = window != nullptr ? field(*window) : nullptr) {
            name->grabKeyboardFocus();
            name->setHighlightedRegion({0, juce::jmax(0, name->getText().lastIndexOfChar('.'))});
        }
    });
}

void MainComponent::fillImportMenu(MenuBuilder& m) {
    m.item(utf8("Arquivo MIDI…"), [this] { chooseMidi(); })
        .item(utf8("Áudio na playlist…"), [this] { chooseAudio(); })
        .item(utf8("Áudio como canal…"), [this] { chooseSample(); })
        .item(utf8("Vários áudios, um por nota…"), [this] {
            const auto before = project_.channels.size();
            addChannel(zest::Instrument::Sampler);
            if (project_.channels.size() > before) chooseMultisample();
        });
}

void MainComponent::fillExportMenu(MenuBuilder& m) {
    const auto last = prefs::get("exportar.ultimo").toString();
    m.header(utf8("Áudio"))
        .lead(utf8("Arquivo WAV…"), "Ctrl+R", [this] { exportAs("wav"); })
        .item(utf8("Arquivo MP3…"), "Shift+Ctrl+R", [this] { exportAs("mp3"); })
        .item(utf8("Arquivo OGG…"), [this] { exportAs("ogg"); })
        .item(utf8("Arquivo FLAC…"), [this] { exportAs("flac"); })
        .item(utf8("Arquivo MIDI…"), "Shift+Ctrl+M", [this] { exportAs("mid"); })
        .item(utf8("Arquivo M4A…"), [this] { exportAs("m4a"); })
        .item(utf8("Arquivo AIFF…"), [this] { exportAs("aiff"); })
        .item(utf8("Último formato exportado…"), [this, last] { exportAs(last); }, last.isNotEmpty())
        .line();
    const auto tracks = [this](MenuBuilder& s, bool groups) {
        for (const auto* type : {"wav", "mp3", "ogg", "flac"})
            s.item(utf8("Para ") + juce::String(type).toUpperCase() + utf8("…"), [this, type, groups] { exportTracksToFolder(type, groups); });
    };
    m.sub("Todas as pistas da playlist", [&](MenuBuilder& s) { tracks(s, false); })
        .sub("Todos os grupos de pistas", [&](MenuBuilder& s) { tracks(s, true); })
        .item(utf8("Todos os canais, um arquivo por canal…"), [this] { exportStemsToFolder(); })
        .item(utf8("Todos os grupos do mixer…"), [this] { exportStemsToFolder(true); })
        .header("Projeto")
        .item(utf8("Pacote completo (.zip)…"), [this] { exportPackageAs(); })
        .item(utf8("Áudios do projeto…"), [this] {
            chooseFile(utf8("Onde criar a pasta dos áudios"), {}, "", true, [this](const juce::File& parent) {
                const auto folder = parent.getNonexistentChildFile(i18n::tr(utf8("Áudios do projeto")), "");
                report(exportSamples(project_, folder), utf8("Áudios em ") + folder.getFullPathName());
            });
        });
}

void MainComponent::showExportMenu() {
    MenuBuilder m;
    fillExportMenu(m);
    m.show(&exportButton_);
}

/** Escolhe o arquivo e abre a janela com as opções. */
void MainComponent::exportAs(const juce::String& extension) {
    capturePlugins();
    const auto name = (currentFile_ == juce::File() ? i18n::tr("sem nome") : currentFile_.getFileNameWithoutExtension()) + "." + extension;
    chooseSave("Exportar", name, extension, [this](const juce::File& file) { openRenderBox(file); });
}
RenderBox& MainComponent::openRenderBox(const juce::File& file) {
    auto& box = dialogs_.show(std::make_unique<RenderBox>(project_, file, mode_));
    const auto folderOf = [](const RenderBox::Choice& c) { return c.files[0].getSiblingFile(c.files[0].getFileNameWithoutExtension() + " - mixer"); };
    box.onStart = [this, folderOf](const RenderBox::Choice& c) -> RenderJob::Task {
        capturePlugins(); // o arquivo sai com o que está nas janelas dos plugins
        const auto copy = std::make_shared<Project>(project_);
        for (size_t i = 0; i < copy->inserts.size(); ++i)
            if (i == 0 ? !c.master : !c.inserts) copy->inserts[i].slots.clear();
        const int current = mixer_.selected();
        return [copy, c, current, folder = folderOf(c)](ExportWork& work) {
            auto options = c.options;
            options.work = &work;
            options.current = current;
            if (!c.split) return exportFiles(*copy, c.files, options);
            std::vector<int> which = insertsInUse(*copy, options.mode);
            if (c.splitMaster) which.insert(which.begin(), 0);
            if (c.splitCurrent) which.push_back(zest::kCurrent);
            return exportInserts(*copy, which, folder, options);
        };
    };
    box.onDone = [this, folderOf](const RenderBox::Choice& c, const juce::Result& result) {
        const auto where = c.split ? folderOf(c) : c.files[0];
        report(result, "Exportado: " + where.getFileName());
        if (result.wasOk() && c.show) where.revealToUser();
    };
    return box;
}

void MainComponent::exportPackageAs() {
    chooseSave("Exportar pacote", (currentFile_ == juce::File() ? i18n::tr("sem nome") : currentFile_.getFileNameWithoutExtension()) + ".zip", "zip",
               [this](const juce::File& file) {
                   runExport(file.getFileName(), [file, mode = mode_](const Project& project, ExportWork& work) { return exportPackage(project, file, mode, &work); },
                             [this, file](const juce::Result& result) { report(result, "Pacote salvo: " + file.getFileName()); });
               });
}

/** Uma exportação sem opções: uma cópia do projeto, uma janela com o andamento e o resultado no fim. */
void MainComponent::runExport(const juce::String& name, std::function<juce::Result(const Project&, ExportWork&)> task, std::function<void(const juce::Result&)> done) {
    capturePlugins(); // o arquivo sai com o que está nas janelas dos plugins
    const auto copy = std::make_shared<const Project>(project_);
    dialogs_.show(std::make_unique<JobBox>(name, [copy, task = std::move(task)](ExportWork& work) { return task(*copy, work); }, std::move(done)));
}

void MainComponent::exportStemsToFolder(bool byBus) {
    chooseFile("Escolha onde criar a pasta de stems", {}, "", true, [this, byBus](const juce::File& parent) {
        const auto folder = parent.getNonexistentChildFile("stems", ""); // sempre uma pasta nova, para não sobrescrever nada
        runExport(folder.getFullPathName(), [folder, byBus, mode = mode_](const Project& project, ExportWork& work) {
            ExportOptions options{4, 24, mode};
            options.work = &work;
            return byBus ? exportBusStems(project, folder, options) : exportStems(project, folder, options);
        }, [this, folder](const juce::Result& result) { report(result, "Stems em " + folder.getFullPathName()); });
    });
}

void MainComponent::exportTracksToFolder(const juce::String& extension, bool groups, TrackSpan span) {
    chooseFile("Escolha onde criar a pasta de stems", {}, "", true, [this, extension, groups, span](const juce::File& parent) {
        const auto folder = parent.getNonexistentChildFile(i18n::tr("pistas"), "");
        runExport(folder.getFullPathName(), [folder, extension, groups, span](const Project& project, ExportWork& work) {
            juce::Array<juce::File> files;
            ExportOptions options;
            options.work = &work;
            const auto result = exportTracks(project, folder, extension, options, groups, &files, span);
            return result.wasOk() && files.isEmpty() ? juce::Result::fail(utf8("A playlist está vazia: não há pista para exportar.")) : result;
        }, [this, folder](const juce::Result& result) { report(result, "Stems em " + folder.getFullPathName()); });
    });
}

// ---------------- programas de fora ----------------

void MainComponent::openStartupTools() {
    const auto tools = outside::all();
    for (size_t i = 0; i < tools.size(); ++i)
        if (tools[i].startup && tools[i].file.isNotEmpty()) openOutside(static_cast<int>(i));
}
void MainComponent::openOutside(int index) {
    const auto tool = outside::at(index);
    const juce::File program(tool.file);
    if (tool.file.isEmpty() || !program.exists()) return report(juce::Result::fail(utf8("O arquivo não está mais lá: ") + tool.file), {});
    juce::StringArray extra;
    if (tool.path) extra.add(currentFile_ == juce::File() ? documentsFolder().getFullPathName() : currentFile_.getParentDirectory().getFullPathName());
    if (tool.project && currentFile_ != juce::File()) extra.add(currentFile_.getFullPathName());
    for (auto& part : extra) part = part.quoted();
    if (!program.startAsProcess(extra.joinIntoString(" "))) report(juce::Result::fail(utf8("Não consegui abrir ") + program.getFileName()), {});
}
