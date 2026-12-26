// O browser com o mouse e o teclado de mentira: a árvore, as abas, a busca, as etiquetas, as disposições e os menus.
#include "ui_helpers.hpp"
#include "../app/Browser.hpp"
#include "../app/Editing.hpp"
#include "../app/Prefs.hpp"

using shelf::Kind;

namespace {
juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }

/** Uma pasta de dados com alguns arquivos, um projeto e o browser do tamanho em que ele abre. */
struct Desk {
    juce::File home = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("zest-browser", "");
    Project project = Project::blank();
    std::unique_ptr<Browser> made;
    std::vector<juce::String> opened, picked, heard;
    std::vector<std::pair<juce::String, Browser::Send>> sent;
    std::vector<float> from;
    juce::String dropped;
    int hushed = 0, resets = 0;

    Desk() {
        for (const char* key : {"browser.busca.em.cima", "browser.digitar", "browser.mostrar.pasta", "browser.esconder"}) prefs::set(key, false);
        for (const char* key : {"browser.buscar.pastas", "browser.tocar.notas"}) prefs::set(key, true);
        prefs::set("browser.indice", false);
        prefs::set("browser.abas", {});
        prefs::set("browser.aba", 0);
        for (const char* path : {"sons/Bateria/bumbo.wav", "sons/Bateria/caixa.wav", "sons/voz 2.wav", "sons/voz 10.wav", "sons/leia.txt", "Pacotes/chimbal.ogg", "presets/notas/riff.zscore", "presets/synth/meu.zestpreset"}) {
            home.getChildFile(path).getParentDirectory().createDirectory();
            home.getChildFile(path).replaceWithText("x");
        }
        fresh();
        view().library().addFolder(home.getChildFile("sons"));
        view().refresh();
    }
    ~Desk() {
        made = nullptr;
        home.deleteRecursively(); // só o que esta pasta temporária tem
    }
    void fresh() {
        made = std::make_unique<Browser>(project);
        view().shelf().home = home;
        view().library().open(home.getChildFile("biblioteca.json"));
        auto& host = view().host;
        host.open = [this](const shelf::Node& n) { opened.push_back(n.id); };
        host.pick = [this](const shelf::Node& n) { picked.push_back(n.id); };
        host.hear = [this](const shelf::Node& n, float at, bool) { heard.push_back(n.id), from.push_back(at); };
        host.hush = [this] { ++hushed; };
        host.send = [this](const shelf::Node& n, Browser::Send how) { sent.emplace_back(n.id, how); };
        host.drop = [this](const shelf::Node& n, juce::Point<int>) { dropped = n.id; };
        host.resetHistory = [this] { ++resets; };
        view().setSize(362, 985);
        view().start();
    }
    Browser& view() { return *made; }
    juce::String id(const char* path) const { return "file:" + home.getChildFile(path).getFullPathName(); }
    const Browser::Row* row(const juce::String& id) {
        for (const auto* list : {&view().rows(), &view().files()})
            for (const auto& r : *list)
                if (r.node.id == id) return &r;
        return nullptr;
    }
    bool press(const juce::String& id, juce::ModifierKeys mods = kLeft, int x = 120) {
        const auto* r = row(id);
        if (r == nullptr) return false;
        const auto area = view().areaOf(*r);
        click(view(), {juce::jmin(area.getRight() - 4, area.getX() + x), area.getCentreY()}, mods);
        return true;
    }
    std::vector<juce::String> names(int depth) {
        std::vector<juce::String> out;
        for (const auto& r : view().rows())
            if (r.depth == depth) out.push_back(r.node.text);
        return out;
    }
};

void testTree() {
    Desk d;
    check(d.view().rows().front().node.id == "project" && d.row(d.id("sons")) != nullptr && d.row(d.id("Pacotes")) != nullptr && d.row(d.id("Backup")) == nullptr,
          "browser: o projeto em cima, as pastas da pessoa e só as pastas de dados que existem");
    d.press(d.id("sons"));
    check(d.row(d.id("sons/Bateria")) != nullptr && d.row(d.id("sons/voz 2.wav")) != nullptr && d.row(d.id("sons/leia.txt")) == nullptr && d.row(d.id("sons/Bateria/bumbo.wav")) == nullptr,
          "browser: abrir uma pasta mostra as de dentro e os arquivos que o Zest abre");
    const auto at = [&](const char* path) { return d.row(d.id(path))->y; };
    check(at("sons/Bateria") < at("sons/voz 2.wav") && at("sons/voz 2.wav") < at("sons/voz 10.wav"), "browser: primeiro as pastas, depois os arquivos, com os números em ordem");
    d.press(d.id("sons/Bateria"));
    check(d.row(d.id("sons/Bateria/bumbo.wav"))->depth == 2, "browser: uma pasta dentro da outra");
    d.press(d.id("sons"));
    check(d.row(d.id("sons/Bateria")) == nullptr, "browser: fechar uma pasta");
    d.press(d.id("sons"));
    check(d.row(d.id("sons/Bateria/bumbo.wav")) == nullptr, "browser: ao abrir de novo, as de dentro estão fechadas");
    d.view().keyPressed(juce::KeyPress(juce::KeyPress::upKey, juce::ModifierKeys::ctrlModifier, 0));
    check(d.names(1).empty(), "browser: Ctrl+cima recolhe tudo");
}

void testProject() {
    Desk d;
    d.project.patterns.push_back(d.project.patterns.front());
    d.project.patterns[1].name = "Refrao";
    d.project.patterns[1].notes.push_back({0, 1, 2, 60});
    d.view().showPage(1);
    d.press("project");
    check(d.names(1).size() == 6, "browser: o projeto tem histórico, patterns, efeitos, geradores, controle remoto e áudios");
    d.press("project/patterns");
    d.press("pattern:1");
    check(d.picked == std::vector<juce::String>{"pattern:1"}, "browser: clicar num pattern escolhe ele");
    check(d.row("part:1/2") != nullptr, "browser: o mesmo clique mostra os canais que ele usa");
    d.project.patterns.push_back({});
    d.view().refresh();
    check(d.row("pattern:2") == nullptr, "browser: os patterns vazios não aparecem");
    prefs::set("browser.patterns.vazios", true);
    d.view().refresh();
    check(d.row("pattern:2") != nullptr, "browser: \"Mostrar os patterns vazios\" traz eles");
    prefs::set("browser.patterns.vazios", false);
    d.project.patterns.pop_back();
    d.view().refresh();
    d.press("project/generators");
    check(d.row("channel:" + juce::String(d.project.channels[1].id)) != nullptr, "browser: cada canal é um gerador em uso");
    auto sound = std::make_shared<zest::SampleData>();
    sound->left = sound->right = {0.1f, 0.2f};
    d.project.channels[1].sample = sound;
    d.project.channels[1].sampleName = "palma.wav";
    d.view().refresh();
    d.press("project/samples");
    d.press("sound:" + juce::String(d.project.channels[1].id));
    check(d.heard.size() == 1, "browser: clicar num áudio do projeto toca ele");
    d.view().shelf().moments = [&] { return std::vector<shelf::Shelf::Moment>{{"Notas adicionadas"}, {"Clipes adicionados", false, true}, {"Andamento", true}}; };
    d.press("project/history");
    check(d.row("step:2")->y > d.row("step:0")->y, "browser: no histórico, o mais novo fica embaixo");
    prefs::set("desfazer.novas", true);
    d.view().refresh();
    check(d.row("step:2")->y < d.row("step:0")->y, "browser: no histórico, o mais novo fica em cima quando a pessoa pede");
    prefs::set("desfazer.novas", juce::var());
    d.view().refresh();
    d.picked.clear();
    d.press("step:0");
    check(d.picked == std::vector<juce::String>{"step:0"}, "browser: clicar num momento volta a ele");
    check(pick([&](MenuBuilder& m) { d.view().fillNode(m, d.row("project/history")->node, d.row("project/history")->key); }, "Reset history…") && d.resets == 1, "browser: limpar o histórico");
}

void testFiles() {
    Desk d;
    d.press(d.id("sons"));
    const auto voice = d.id("sons/voz 2.wav");
    d.press(voice);
    check(d.heard == std::vector<juce::String>{voice} && d.view().chosen() != nullptr && d.view().chosen()->id == voice, "browser: um clique escolhe o áudio e toca");
    d.press(voice, kLeft.withFlags(juce::ModifierKeys::shiftModifier), 174);
    check(std::abs(d.from.back() - 0.5f) < 0.02f, "browser: com Shift, toca a partir de onde o mouse está");
    d.press(voice, juce::ModifierKeys(juce::ModifierKeys::middleButtonModifier));
    check(d.sent.size() == 1 && d.sent[0].second == Browser::Send::ToSelected, "browser: o botão do meio manda para o canal escolhido");
    d.view().keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
    check(d.opened == std::vector<juce::String>{voice}, "browser: Enter abre o item");
    d.view().keyPressed(juce::KeyPress(juce::KeyPress::downKey));
    check(d.view().chosen()->id == d.id("sons/voz 10.wav"), "browser: seta para baixo passa ao próximo");
    d.view().keyPressed(juce::KeyPress(juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
    check(d.view().chosen()->id == voice && d.sent.size() == 2, "browser: Shift+cima manda o anterior para o canal");
    d.view().keyPressed(juce::KeyPress(juce::KeyPress::backspaceKey));
    check(d.view().chosen()->id == d.id("sons/voz 10.wav"), "browser: Backspace volta ao item de antes");
    d.press(voice, kLeft, 1000);
    check(d.view().library().isFavorite(voice), "browser: a estrela põe nos favoritos");
    const auto area = d.view().areaOf(*d.row(voice));
    dragTo(d.view(), area.getCentre(), area.getCentre().translated(300, 40));
    check(d.dropped == voice, "browser: arrastar o áudio para fora solta ele onde o mouse estiver");
    d.view().showPage(5);
    check(d.view().rows().size() == 1 && d.view().rows()[0].node.id == voice, "browser: a aba dos favoritos mostra só eles");
}

void testSearch() {
    Desk d;
    prefs::set("browser.indice", true);
    d.view().reread();
    for (int i = 0; i < 200 && d.view().indexing(); ++i) juce::Thread::sleep(10);
    d.view().search("voz");
    check(d.row(d.id("sons/voz 2.wav")) != nullptr && d.row(d.id("sons/voz 10.wav")) != nullptr && d.view().rows().size() == 2, "browser: a busca acha os arquivos em qualquer pasta");
    d.view().search("bat");
    check(d.row(d.id("sons/Bateria")) != nullptr, "browser: e as pastas também");
    d.view().search("compress");
    check(!d.view().rows().empty() && d.view().rows()[0].node.kind == Kind::Effect, "browser: e os efeitos");
    d.view().search({});
    check(d.view().rows().front().node.id == "project", "browser: sem nada escrito, volta a árvore");
    auto& library = d.view().library();
    const auto voice = d.id("sons/voz 2.wav"), kick = d.id("sons/Bateria/bumbo.wav");
    library.toggleTag(voice, "Voz");
    library.toggleTag(kick, "Loop");
    library.toggleTag(voice, "Loop");
    d.view().setTagsOpen(true);
    d.view().filterTag("Loop");
    check(d.view().rows().size() == 2, "browser: uma etiqueta mostra os itens dela");
    d.view().filterTag("Voz");
    check(d.view().rows().size() == 2, "browser: com duas, qualquer uma serve");
    const auto tags = d.view().areas().tags;
    click(d.view(), {tags.getRight() - 10, tags.getY() + 10}); // E
    check(d.view().rows().size() == 1 && d.view().rows()[0].node.id == voice, "browser: ou só o que tem as duas");
    library.renameTag("Voz", "Canto");
    check(library.tagsOf(voice).contains("Canto") && library.tagNames().contains("Canto") && !library.tagNames().contains("Voz"), "browser: renomear uma etiqueta muda os itens");
    library.deleteTag("Loop");
    check(library.tagsOf(kick).isEmpty() && library.tagsOf(voice).size() == 1, "browser: apagar uma etiqueta tira ela de todos");
    d.view().setTagsOpen(false);
    check(d.view().rows().front().node.id == "project", "browser: fechar as etiquetas mostra tudo de novo");
}

void testPages() {
    Desk d;
    auto& view = d.view();
    click(view, view.areas().tabs.getPosition() + juce::Point<int>(155, 16));
    check(view.page() == 2 && view.rows().size() == 1 && view.rows()[0].node.id == "plugins", "browser: a terceira aba é a dos plugins");
    view.show(Browser::Tab::Project, "effects");
    check(view.page() == 1 && d.row("project/effects") != nullptr && d.row("project/effects")->open, "browser: os menus abrem uma pasta do projeto");
    for (const auto* id : {"history", "patterns", "generators", "remote"}) {
        view.show(Browser::Tab::Project, id);
        check(d.row(("project/" + juce::String(id)).toRawUTF8()) != nullptr && d.row(("project/" + juce::String(id)).toRawUTF8())->open, "browser: e as outras pastas também");
    }
    view.show(Browser::Tab::Plugins, "plugins/installed");
    check(d.row("plugins/installed") != nullptr && d.row("plugins/installed")->open, "browser: os plugins instalados abrem dentro do banco");
    view.show(Browser::Tab::All, "models");
    check(view.page() == 0 && d.row("models") != nullptr && d.row("models")->open, "browser: ver os modelos abre a pasta deles");
    const auto menu = [&](int page) { return [&view, page](MenuBuilder& m) { view.fillPage(m, page); }; };
    pick(menu(1), "Clone this tab");
    check(view.pages().size() == 7 && view.page() == 2, "browser: clonar uma aba");
    pick(menu(2), "Hide");
    check(view.pages()[2].hidden && !view.pages()[static_cast<size_t>(view.page())].hidden, "browser: esconder uma aba");
    view.showPage(1);
    pick(menu(1), "Move right");
    check(view.pages()[3].root == Browser::Tab::Project && view.page() == 3, "browser: mover uma aba pula as escondidas");
    check(!pick(menu(0), "Hide") && !pick(menu(0), "Move right"), "browser: a aba com tudo fica sempre no começo");
    view.showPage(0);
    d.press(d.id("sons"));
    pick(menu(0), "Frozen");
    d.press(d.id("sons/Bateria"));
    view.collapse();
    check(d.row(d.id("sons/Bateria")) != nullptr && d.row(d.id("sons/Bateria/bumbo.wav")) == nullptr, "browser: recolher uma aba congelada volta a como ela estava");
    pick(menu(0), "Show only one folder content");
    d.press(d.id("Pacotes"));
    check(d.row(d.id("sons/Bateria")) == nullptr && d.row(d.id("Pacotes/chimbal.ogg")) != nullptr, "browser: uma pasta por vez");
    pick([&](MenuBuilder& m) { view.fillNode(m, d.row(d.id("sons"))->node, d.row(d.id("sons"))->key); }, "Open in new tab");
    check(view.pages()[static_cast<size_t>(view.page())].root == Browser::Tab::Folder && view.rows()[0].node.id == d.id("sons") && view.rows().size() == 4, "browser: uma pasta em outra aba");
    const auto pages = view.pages().size();
    d.fresh();
    check(d.view().pages().size() == pages && d.view().rows()[0].node.id == d.id("sons"), "browser: as abas voltam como estavam");
    pick([&](MenuBuilder& m) { d.view().fillPage(m, d.view().page()); }, "Delete");
    check(d.view().pages().size() == pages - 1, "browser: apagar uma aba da pessoa");
}

void testLayouts() {
    Desk d;
    auto& view = d.view();
    pick([&](MenuBuilder& m) { view.fillPage(m, 0); }, "Columns");
    d.press(d.id("sons"), kLeft, 40);
    check(d.row(d.id("sons/Bateria")) != nullptr && view.files().size() == 2 && !view.areas().side.isEmpty(), "browser: nas colunas, as pastas à esquerda e os arquivos à direita");
    d.press(view.files()[1].node.id, kLeft, 40);
    check(view.chosen()->id == view.files()[1].node.id, "browser: escolher um arquivo da segunda coluna");
    const int wide = view.areas().list.getWidth();
    const auto line = view.areas().divider.getCentre();
    dragTo(view, line, line.translated(40, 0));
    check(view.areas().list.getWidth() == wide + 40, "browser: arrastar a divisão entre as colunas");
    pick([&](MenuBuilder& m) { view.fillPage(m, 0); }, "Samples");
    check(view.files()[0].height == 64 && view.areas().panel.isEmpty(), "browser: os áudios em cartões, com a onda de cada um");
    pick([&](MenuBuilder& m) { view.fillPage(m, 0); }, "Standard");
    pick([&](MenuBuilder& m) { view.fillPage(m, 0); }, "Massive");
    check(view.rows()[0].height == 46, "browser: o tamanho do texto muda a altura das linhas");
    juce::Image page(juce::Image::RGB, 362, 985, true);
    juce::Graphics g(page);
    view.paint(g); // desenhar em qualquer estado não pode falhar
    const int before = view.areas().list.getY();
    prefs::set("browser.busca.em.cima", true);
    check(view.areas().list.getY() > before && view.areas().words.getY() < 100, "browser: o campo de busca em cima");
    prefs::set("browser.busca.em.cima", false);
}

void testChangeNames() {
    const Project before = Project::blank();
    Project after = before;
    check(shelf::changeName(before, after) == utf8("Outra mudança"), "histórico: sem nada conhecido, um nome geral");
    after.pattern().notes.push_back({});
    check(shelf::changeName(before, after) == "Notas adicionadas", "histórico: notas novas");
    auto moved = after;
    moved.pattern().notes[0].start = 4;
    check(shelf::changeName(after, moved) == "Notas mudadas" && shelf::changeName(after, before) == "Notas apagadas", "histórico: notas mudadas e apagadas");
    after = before;
    after.tempo += 5;
    check(shelf::changeName(before, after) == "Andamento", "histórico: o andamento");
    after = before;
    after.insert(3).volume = 0.4f;
    check(shelf::changeName(before, after) == "Volume do mixer", "histórico: o volume no mixer");
    after = before;
    after.insert(3).slots.push_back(makeSlot(zest::EffectType::Reverb));
    check(shelf::changeName(before, after) == "Efeito adicionado", "histórico: um efeito novo");
    History history;
    Project now = before;
    for (int i = 0; i < 3; ++i) {
        history.checkpoint(now);
        now.tempo += 1;
    }
    history.undo(now);
    const auto states = history.states(now);
    check(states.size() == 4 && history.past() == 2 && states[2]->tempo == now.tempo && states[3]->tempo == now.tempo + 1, "histórico: os momentos em ordem, com o desfeito no fim");
}
} // namespace

void testBrowser() {
    const auto language = i18n::current();
    i18n::set(i18n::Lang::English); // os nomes dos menus aqui são os do inglês
    testTree();
    testProject();
    testFiles();
    testSearch();
    testPages();
    testLayouts();
    testChangeNames();
    i18n::set(language);
}
