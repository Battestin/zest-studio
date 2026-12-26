#include "Ask.hpp"
#include "Browser.hpp"
#include "Prefs.hpp"

namespace {
juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }
/** Liga e desliga uma preferência e mostra o resultado. */
void option(MenuBuilder& m, const char* text, const char* key, bool standard, const std::function<void()>& done) {
    m.tick(text, prefs::flag(key, standard), [key, standard, done] {
        prefs::toggle(key, standard);
        if (done) done();
    });
}
} // namespace

void Browser::showMenu(const std::function<void(MenuBuilder&)>& fill) {
    MenuBuilder m;
    fill(m);
    m.show();
}

/** O ▸ do título: a mesma ordem em todas as abas. */
void Browser::fillOptions(MenuBuilder& m) {
    m.keysOf(keys::Place::Browser);
    const auto again = [this] { resized(); build(); };
    m.header("Busca¦menu").item("Procurar o anterior", "F2", [this] { findNext(-1); }, searching()).item(utf8("Procurar o próximo"), "F3", [this] { findNext(1); }, searching()).line();
    option(m, "Mostrar a pasta de cada resultado", "browser.mostrar.pasta", false, again);
    m.item("Expandir as pastas", [this] {
        const auto rows = tree_.rows;
        for (const auto& row : rows)
            if (row.node.folder()) now().open.addIfNotAlreadyThere(row.key);
        build();
    }, searching());
    option(m, "Procurar pastas", "browser.buscar.pastas", true, again);
    option(m, "Campo de busca em cima", "browser.busca.em.cima", false, again);
    option(m, "Digitar para filtrar", "browser.digitar", false, {});
    m.tick(utf8("Manter um índice dos arquivos"), prefs::flag("browser.indice", true), [this] {
        prefs::toggle("browser.indice", true);
        reread();
    });
    option(m, "Ler de novo ao abrir as pastas que mudaram", "browser.indice.inicio", true, {});
    m.header(utf8("Histórico de navegação"))
        .item("Anterior", [this] { travel(-1); }, visit_ > 0)
        .item(utf8("Próximo"), [this] { travel(1); }, visit_ + 1 < static_cast<int>(visited_.size()))
        .header(utf8("Ações"))
        .item("Mandar o anterior para o canal escolhido", "Shift+Up", [this] { step(-1, true); })
        .item(utf8("Mandar o próximo para o canal escolhido"), "Shift+Down", [this] { step(1, true); })
        .header("Ver¦menu");
    option(m, "Esconder sozinho", "browser.esconder", false, [this] { if (host.width) host.width(); });
    m.sub(utf8("Ícones e texto nas abas"), [this](MenuBuilder& s) {
        const int look = prefs::number("browser.abas.desenho", 0);
        int i = 0;
        for (const char* name : {"Automático¦aba", "Ícones", "Texto"}) {
            s.radio(utf8(name), look == i, [this, i] {
                prefs::set("browser.abas.desenho", i);
                repaint();
            });
            ++i;
        }
    });
    option(m, "Ouvir o áudio inteiro na prévia", "browser.previa.inteira", false, {});
    option(m, "Tocar sozinho os arquivos de notas e MIDI", "browser.tocar.notas", true, {});
    m.header("Estrutura")
        .item("Recolher tudo", "Ctrl+Up", [this] { collapse(); })
        .item("Ler as pastas de novo", "Ctrl+R", [this] { reread(); })
        .header(utf8("Conteúdo"))
        .item("Configurar outras pastas", [this] { if (host.chooseFolder) host.chooseFolder(); });
    if (!library_.folders().isEmpty())
        m.sub("Tirar uma pasta sua", [this](MenuBuilder& s) {
            for (const auto& folder : library_.folders())
                s.item(folder.getFileName(), [this, folder] {
                    library_.removeFolder(folder);
                    reread();
                });
        });
    m.item("Atualizar a lista de plugins", [this] { if (host.scanPlugins) host.scanPlugins(); });
}

void Browser::fillPage(MenuBuilder& m, int index) {
    const auto at = static_cast<size_t>(index);
    const Page page = pages_[at];
    const bool own = page.root == Tab::Folder || page.root == Tab::Search, whole = page.root == Tab::All;
    const auto change = [this, at](auto set) {
        return [this, at, set] {
            if (at >= pages_.size()) return;
            set(pages_[at]);
            savePages();
            resized();
            build();
        };
    };
    if (whole || own) m.item(utf8("Renomear, cor e ícone…"), [this, index] { renamePage(index); });
    else
        m.item(utf8("Mudar a cor…"), [this, change, page] {
            const auto set = [change](juce::Colour c) { change([c](Page& p) { p.colour = c.getARGB(); })(); };
            if (palette::choose()) palette::choose()(juce::Colour(page.colour != 0 ? page.colour : 0xffda833a), this, set);
        });
    m.header("Organizar as abas");
    if (!own && !whole) m.item("Esconder¦aba", [this, index] {
        pages_[static_cast<size_t>(index)].hidden = true;
        showPage(page_);
    }, visiblePages() > 1);
    if (visiblePages() < static_cast<int>(pages_.size())) m.sub("Mostrar as escondidas", [this, change](MenuBuilder& s) {
        for (int i = 0; i < static_cast<int>(pages_.size()); ++i)
            if (pages_[static_cast<size_t>(i)].hidden)
                s.item(titleOf(pages_[static_cast<size_t>(i)]), [this, i] {
                    pages_[static_cast<size_t>(i)].hidden = false;
                    showPage(i);
                });
    });
    m.item("Clonar esta aba", [this, page, index] {
        auto copy = page;
        copy.title = titleOf(page) + " 2";
        page_ = index;
        addPage(std::move(copy));
    });
    if (searching()) m.item("Guardar o resultado da busca numa aba", [this] {
        Page saved;
        saved.root = Tab::Search;
        saved.target = words_.getText().trim();
        words_.setText({}, false);
        addPage(std::move(saved));
    });
    if (own) m.item("Apagar¦aba", [this, index] {
        pages_.erase(pages_.begin() + index);
        page_ = juce::jlimit(0, static_cast<int>(pages_.size()) - 1, page_ > index ? page_ - 1 : page_);
        showPage(page_);
    });
    const auto beside = [this, index](int by) {
        int to = index + by;
        while (to >= 0 && to < static_cast<int>(pages_.size()) && pages_[static_cast<size_t>(to)].hidden) to += by;
        return to >= 0 && to < static_cast<int>(pages_.size()) ? to : -1;
    };
    const auto swap = [this, index](int to) {
        std::swap(pages_[static_cast<size_t>(index)], pages_[static_cast<size_t>(to)]);
        page_ = page_ == index ? to : page_ == to ? index : page_;
        savePages();
        repaint();
    };
    if (!whole)
        m.item("Mover para a esquerda¦aba", [swap, to = beside(-1)] { swap(to); }, beside(-1) >= 0)
            .item("Mover para a direita¦aba", [swap, to = beside(1)] { swap(to); }, beside(1) >= 0);
    m.header("Ver¦menu")
        .sub("Tamanho¦aba", [change, page](MenuBuilder& s) {
            int i = 0;
            for (const char* name : {"Compacto", "Pequeno", "Médio¦aba", "Grande¦aba", "Enorme", "Gigante"}) {
                s.radio(utf8(name), page.zoom == i, change([i](Page& p) { p.zoom = i; }));
                ++i;
            }
        })
        .tick(utf8("Só o conteúdo de uma pasta por vez"), page.onlyOne, change([](Page& p) { p.onlyOne = !p.onlyOne; }))
        .tick(utf8("Ícones das pastas"), page.icons, change([](Page& p) { p.icons = !p.icons; }))
        .tick("Imagens", page.images, change([](Page& p) { p.images = !p.images; }))
        .tick(utf8("Prévia¦aba"), page.preview, change([](Page& p) { p.preview = !p.preview; }))
        .tick(utf8("Onda dos áudios"), page.waves, change([](Page& p) { p.waves = !p.waves; }));
    if (page.root == Tab::Starred) m.tick("Pasta de cada item", page.parents, change([](Page& p) { p.parents = !p.parents; }));
    m.line()
        .tick(utf8("Final do nome dos arquivos"), page.rules.extensions, change([](Page& p) { p.rules.extensions = !p.rules.extensions; }))
        .tick("Arquivos que o Zest não abre", page.rules.unknown, change([](Page& p) { p.rules.unknown = !p.rules.unknown; }))
        .tick("Lembrar a largura desta aba", page.ownWidth, [this, change, now_ = getWidth()] {
            change([now_](Page& p) { p.ownWidth = !p.ownWidth, p.width = now_; })();
            if (host.width) host.width();
        })
        .tick("Congelada", page.frozen, change([](Page& p) {
            p.frozen = !p.frozen;
            p.kept = p.frozen ? p.open : juce::StringArray();
        }))
        .line()
        .sub("Ordenar os arquivos por", [change, page](MenuBuilder& s) {
            int i = 0;
            for (const char* name : {"Nome", "Tipo", "Data"}) {
                s.radio(name, page.rules.sort == i, change([i](Page& p) { p.rules.sort = i; }));
                ++i;
            }
            s.line().tick("Agrupar por tipo", page.rules.group, change([](Page& p) { p.rules.group = !p.rules.group; }));
        })
        .line()
        .sub(utf8("Disposição¦browser"), [change, page](MenuBuilder& s) {
            int i = 0;
            for (const char* name : {"Padrão¦browser", "Colunas", "Áudios"}) {
                s.radio(utf8(name), static_cast<int>(page.layout) == i, change([i](Page& p) { p.layout = static_cast<Layout>(i); }));
                ++i;
            }
        });
}

void Browser::renamePage(int index) {
    if (host.names == nullptr) return;
    const auto& page = pages_[static_cast<size_t>(index)];
    const auto box = tabArea(index);
    host.names->ask(inWindow({box.getX() + 4, box.getBottom()}), {titleOf(page), i18n::tr("Nome da aba"), juce::Colour(page.colour), page.icon}, [this, index](const juce::String& name, juce::Colour colour, const juce::String& icon) {
        if (index >= static_cast<int>(pages_.size())) return;
        auto& p = pages_[static_cast<size_t>(index)];
        if (name != titleOf(p)) p.title = name;
        p.icon = icon;
        p.colour = colour.isTransparent() ? 0 : colour.getARGB();
        savePages();
        repaint();
    });
}

void Browser::fillNode(MenuBuilder& m, const Node& node, const juce::String& key) {
    const auto send = [this, node](Send how) { return [this, node, how] { if (host.send) host.send(node, how); }; };
    const bool file = node.kind == Kind::File, sound = node.type() == shelf::Type::Sample;
    const auto grow = [&] {
        m.item("Expandir tudo", [this, key, node] {
             expand(key, node, 6);
             savePages();
             build();
         }, node.folder() || node.kind == Kind::Pattern)
            .item(utf8("Recolher tudo¦pasta"), [this, key] {
                auto& open = now().open;
                for (int i = open.size(); --i >= 0;)
                    if (open[i] == key || open[i].startsWith(key + "|")) open.remove(i);
                savePages();
                build();
            }, node.folder() || node.kind == Kind::Pattern);
    };
    if (node.folder()) {
        grow();
        m.line();
        if (node.id == "recent") {
            m.item("Limpar¦recentes", [this] { if (host.clearRecent) host.clearRecent(); });
            return;
        }
        const auto manage = [&] { m.item("Gerenciar plugins", [this] { if (host.managePlugins) host.managePlugins(); }); };
        if (node.id.startsWith("project") && node.id != "project/history") {
            manage();
            if (node.id == "project/patterns") option(m.line(), "Mostrar os patterns vazios", "browser.patterns.vazios", false, [this] { build(); });
            return;
        }
        if (node.id == "project/history") {
            m.item(utf8("Limpar o histórico…"), [this] { if (host.resetHistory) host.resetHistory(); });
            return;
        }
        const bool all = node.id == "plugins";
        if (!all) m.item("Abrir em outra aba", [this, node] {
             Page page;
             page.root = Tab::Folder;
             page.target = node.id;
             page.open.add("|" + node.id);
             addPage(std::move(page));
         }).line();
        const auto dress = [this, id = node.id](const Library::Look& look) {
            library_.setLook(id, look);
            build();
        };
        const auto look = library_.look(node.id);
        m.item("Mudar a cor", [this, node, look, dress] {
             if (palette::choose()) palette::choose()(juce::Colour(node.colour), this, [look, dress](juce::Colour c) { dress({c.isTransparent() ? 0 : c.getARGB(), look.icon}); });
         });
        palette::fillIcon(m, look.icon, this, [look, dress](const juce::String& icon) { dress({look.colour, icon}); }, false);
        if (look.colour != 0) m.item(utf8("Cor padrão"), [look, dress] { dress({0, look.icon}); });
        if (all) {
            m.header("Plugins").item("Atualizar a lista de plugins", [this] { if (host.scanPlugins) host.scanPlugins(); });
            manage();
        }
        if (node.kind == Kind::Directory) {
            m.header("Sistema").item("Abrir¦pasta", [node] { node.file.startAsProcess(); });
            if (library_.folders().contains(node.file))
                m.item("Tirar esta pasta do browser", [this, node] {
                    library_.removeFolder(node.file);
                    reread();
                });
        }
        return;
    }
    if (node.kind == Kind::Slot || node.kind == Kind::Channel) {
        grow();
        m.tick("Ver o editor", host.now && host.now(node), [this, node] { if (host.open) host.open(node); });
        return;
    }
    if (node.kind == Kind::Pattern) {
        grow();
        m.line();
        if (host.pick) host.pick(node); // o menu vale para o pattern clicado
        if (host.fillPattern) host.fillPattern(m);
        m.line().item("Abrir no piano roll", [this, node] { if (host.open) host.open(node); });
        return;
    }
    if (node.kind == Kind::Step || node.kind == Kind::Remote || node.kind == Kind::Part) {
        m.item(node.kind == Kind::Step ? "Voltar a este momento" : node.kind == Kind::Part ? "Abrir no piano roll" : "Mostrar o controle", [this, node] {
            if (node.kind == Kind::Step ? host.pick != nullptr : host.open != nullptr) (node.kind == Kind::Step ? host.pick : host.open)(node);
        });
        return;
    }
    // os instrumentos, os efeitos, os sons e os arquivos
    const bool synth = node.kind == Kind::Instrument || node.kind == Kind::PluginSynth, effect = node.kind == Kind::Effect || node.kind == Kind::PluginEffect;
    const auto type = node.type();
    if (effect) m.item(utf8("Pôr na pista escolhida do mixer"), send(Send::ToSelected));
    else if (type == shelf::Type::Project) m.item("Abrir", [this, node] { if (host.open) host.open(node); });
    else if (type != shelf::Type::Image) {
        m.item("Mandar para o canal escolhido ou o plugin em foco", send(Send::ToSelected));
        if (synth || sound || type == shelf::Type::Preset) m.item("Abrir num canal novo", send(Send::NewChannel), !(file && node.file.hasFileExtension("zestmix")));
    }
    if (sound) {
        m.line()
            .item(utf8("Mandar para a playlist como um clipe de áudio"), send(Send::Clip))
            .item(utf8("Mandar para a playlist como uma pista de áudio"), send(Send::AudioTrack))
            .item("Mandar para a playlist como uma pista de instrumento", send(Send::InstrumentTrack))
            .line()
            .item(utf8("Editar no editor de áudio"), send(Send::Editor))
            .line()
            .item("Abrir num canal de sampler novo", send(Send::Sampler));
    }
    if (file) {
        m.header("Sistema")
            .item(utf8("Abrir a pasta do arquivo¦arquivo"), [node] { node.file.getParentDirectory().startAsProcess(); })
            .item("Mostrar o arquivo na pasta", [node] { node.file.revealToUser(); })
            .item("Apagar o arquivo…", [this, node] {
                ask::confirm(i18n::tr("Apagar o arquivo #?") + "\n" + i18n::tr("Ele vai para a lixeira do sistema."), {node.file.getFileName()}, this, [this, node] {
                    if (!node.file.moveToTrash()) {
                        if (host.message) host.message(i18n::tr(utf8("Não foi possível apagar o arquivo.")));
                        return;
                    }
                    chosen_ = {};
                    reread();
                    if (host.refused) host.refused(node.file);
                });
            });
    }
    if (!node.lasting()) return;
    m.header("Etiquetas")
        .tick("Favorito", library_.isFavorite(node.id), [this, node] {
            library_.toggleFavorite(node.id);
            build();
        })
        .item("Adicionar uma etiqueta", [this, node] { askTag(node); })
        .item("Editar as etiquetas", [this, node] {
            tagging_ = node.id;
            filter_.clear();
            tagsOpen_ = true;
            resized();
        });
}

void Browser::askTag(const Node& node) {
    if (host.names == nullptr) return;
    juce::Point<int> spot(20, getHeight() / 2);
    for (const auto* pane : {&tree_, &side_})
        for (const auto& row : pane->rows)
            if (row.node.id == node.id) spot = {areaOf(row).getX() + 20, areaOf(row).getBottom() + 2};
    host.names->open(inWindow(spot), {}, i18n::tr("Adicionar uma etiqueta"), {}, [this, id = node.id](const juce::String& name, juce::Colour) {
        if (!library_.tagsOf(id).contains(name)) library_.toggleTag(id, name);
        resized();
        build();
    });
}

void Browser::fillTypes(MenuBuilder& m) {
    for (int i = 1; i < static_cast<int>(std::size(shelf::kTypeNames)); ++i)
        if (static_cast<shelf::Type>(i) != shelf::Type::Envelope)
            m.tick(juce::String(shelf::kTypeNames[i]), static_cast<int>(type_) == i, [this, i] { filterType(static_cast<shelf::Type>(i)); });
}

void Browser::fillTag(MenuBuilder& m, const juce::String& tag) {
    m.item("Renomear…", [this, tag] {
         if (host.names == nullptr) return;
         const auto a = areas().tags;
         host.names->open(inWindow({a.getX() + 10, a.getY() - 54}), i18n::tr(tag), i18n::tr("Nome da etiqueta"), {}, [this, tag](const juce::String& name, juce::Colour) {
             library_.renameTag(tag, name);
             filter_.removeString(tag);
             resized();
             build();
         });
     }).item("Apagar¦etiqueta", [this, tag] {
        ask::confirm(i18n::tr("A etiqueta # sai de todos os itens."), {i18n::tr(tag)}, this, [this, tag] {
            library_.deleteTag(tag);
            filter_.removeString(tag);
            resized();
            build();
        });
    });
}
