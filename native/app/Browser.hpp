// Browser: a árvore de pastas à esquerda da tela, com abas, busca, etiquetas e a prévia do que está escolhido. É desenhado
// inteiro (sem um componente por linha), então a lista pode ser refeita durante o próprio clique.
//
// O código está dividido em: Browser.cpp (medidas, lista, busca e mouse), BrowserPaint.cpp (desenho) e BrowserMenu.cpp
// (menus). O que há em cada pasta vem de Shelf.hpp; o que fazer com cada item, de quem criou o browser (`host`).
#pragma once
#include "Dialog.hpp"
#include "MenuBuilder.hpp"
#include "NameBox.hpp"
#include "Shelf.hpp"
#include "Theme.hpp"
#include <set>

class Browser final : public juce::Component, public juce::TooltipClient, private juce::Timer {
public:
    using Tab = shelf::Tab;
    using Node = shelf::Node;
    using Kind = shelf::Kind;
    enum class Layout { Standard, Columns, Samples };
    /** Para onde mandar um item. */
    enum class Send { ToSelected, NewChannel, Clip, AudioTrack, InstrumentTrack, Editor, Sampler };

    explicit Browser(const Project& project);
    ~Browser() override;

    /** O que a janela principal empresta. */
    struct Host {
        DialogHost* dialogs = nullptr;
        NameBox* names = nullptr;
        std::function<void(const Node&)> open; // o clique duplo ou Enter
        std::function<void(const Node&)> pick; // um clique num item do projeto: escolhe o pattern, volta a um momento...
        std::function<bool(const Node&)> now;  // é o que está em uso (o pattern escolhido, a janela aberta)?
        std::function<void(const Node&, float from, bool whole)> hear; // `from`: de que ponto, de 0 a 1
        std::function<void()> hush;
        std::function<float()> heard; // até onde já tocou, de 0 a 1; -1: calado
        std::function<void(float)> volume;
        std::function<void(const Node&, Send)> send;
        std::function<void(const Node&, juce::Point<int> screen)> drag, drop; // arrastando para outra janela
        std::function<std::shared_ptr<const zest::SampleData>(const Node&)> sound; // o áudio de um item do projeto
        std::function<void(const juce::File&)> refused; // o arquivo foi apagado: quem o usa precisa saber
        std::function<void()> resetHistory, scanPlugins, managePlugins, clearRecent, chooseFolder;
        std::function<void(MenuBuilder&)> fillPattern; // o que dá para fazer com o pattern escolhido
        std::function<void()> width; // a largura que a aba guarda mudou
        std::function<void(const juce::String&)> message;
    } host;

    shelf::Shelf& shelf() { return shelf_; }
    Library& library() { return library_; }
    /** Lê as abas guardadas; chame depois de ligar o `host` e as pastas. */
    void start();
    /** Chame quando o projeto mudar. */
    void refresh();
    /** Também lê o disco de novo. */
    void reread();
    void collapse();

    // ---- abas ----
    struct Page {
        Tab root = Tab::All;
        juce::String title;  // vazio: o nome de sempre
        juce::String target; // Tab::Folder: a pasta; Tab::Search: o que se procurou
        juce::uint32 colour = 0;
        juce::String icon;
        int zoom = 2;
        bool hidden = false, onlyOne = false, icons = true, images = true, preview = true, waves = false, parents = false;
        bool ownWidth = false, frozen = false;
        int width = 0;
        Layout layout = Layout::Standard;
        shelf::Rules rules;
        juce::StringArray open, kept; // as pastas abertas e, numa aba congelada, as que voltam a abrir
        int scroll = 0;
    };
    const std::vector<Page>& pages() const { return pages_; }
    int page() const { return page_; }
    void showPage(int index);
    /** Abre a primeira aba deste tipo com a pasta `target` à vista. */
    void show(Tab tab, const juce::String& target = {});
    juce::String titleOf(const Page& page) const;

    // ---- a lista ----
    struct Row {
        Node node;
        juce::String key; // o caminho até ela: a mesma pasta pode aparecer em dois lugares
        int depth = 0;
        bool open = false;
        int y = 0, height = 0;
        unsigned lines = 0; // em que níveis o traço da árvore continua para baixo
    };
    const std::vector<Row>& rows() const { return tree_.rows; }
    const std::vector<Row>& files() const { return side_.rows; }
    /** Onde uma linha está agora, para os testes e para quem abre um campo em cima dela. */
    juce::Rectangle<int> areaOf(const Row& row) const;
    const Node* chosen() const { return chosen_.text.isNotEmpty() ? &chosen_ : nullptr; }
    bool choose(const juce::String& id);
    /** O próximo item (ou o anterior), pulando as pastas; é o que os atalhos mandam para o canal escolhido. */
    bool step(int by, bool sending);

    // ---- busca e etiquetas ----
    void find();
    void search(const juce::String& words);
    void findNext(int by);
    bool indexing() const { return index_.busy(); }
    bool searching() const { return words_.getText().trim().isNotEmpty(); }
    void setTagsOpen(bool on);
    void filterTag(const juce::String& tag); // liga ou desliga; "*" são os favoritos
    void filterType(shelf::Type type);

    // ---- menus ----
    void fillOptions(MenuBuilder& m);
    void fillPage(MenuBuilder& m, int page);
    void fillNode(MenuBuilder& m, const Node& node, const juce::String& key);
    void fillTypes(MenuBuilder& m);
    void fillTag(MenuBuilder& m, const juce::String& tag);

    juce::String getTooltip() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusLost(FocusChangeType) override;

    /** O desenho de um som: o mais alto e o mais baixo de cada coluna. */
    struct Wave {
        static constexpr int kColumns = 512;
        std::vector<std::pair<float, float>> columns;
        double seconds = 0;
        float rate = 0;
        int bits = 0;
        bool failed = false;
    };
    /** O desenho pronto, ou nulo enquanto ele é feito fora da tela. */
    std::shared_ptr<const Wave> waveOf(const Node& node);

    struct Areas {
        juce::Rectangle<int> title, tabs, list, rail, divider, side, sideRail, tags, panel, tagsButton, words, inFolder, lens;
    };
    Areas areas() const;

private:
    struct Pane {
        std::vector<Row> rows;
        int total = 0, scroll = 0;
    };
    enum class Part { None, Options, Up, Reread, Tab, Row, Star, Rail, RailUp, RailDown, SideRail, Divider, Wave, Play, Volume, Copy, Tags, Type, Any, All, Chip, InFolder, Lens };
    struct Spot {
        Part part = Part::None;
        int index = -1;
        bool side = false;
        bool operator==(const Spot& o) const { return part == o.part && index == o.index && side == o.side; }
    };
    Page& now() { return pages_[static_cast<size_t>(page_)]; }
    const Page& now() const { return pages_[static_cast<size_t>(page_)]; }
    static float scaleOf(const Page& page);
    void savePages() const;
    void addPage(Page page);
    int visiblePages() const;
    juce::Rectangle<int> tabArea(int page) const;

    void build();
    void place(Pane& pane, Node node, const juce::String& parent, int depth);
    void buildSearch(Pane& pane);
    void measure(Pane& pane, const juce::Rectangle<int>& area);
    void toggle(const juce::String& key, const Node& node);
    void expand(const juce::String& key, const Node& node, int deepest);
    void reveal(const juce::String& key);
    void scrollTo(Pane& pane, int y);
    void select(const Row& row, bool hear);
    void remember(const juce::String& key);
    void travel(int by);
    Pane& paneOf(bool side) { return side ? side_ : tree_; }
    const Row* rowAt(const Spot& spot) const;
    Spot spotAt(juce::Point<int> p) const;
    struct Chip {
        juce::String tag; // "*": os favoritos
        juce::Rectangle<int> area;
    };
    std::vector<Chip> chips(int width, int& height) const;
    juce::Rectangle<int> playArea() const, volumeArea() const, copyArea() const;
    bool filtered() const { return !filter_.isEmpty() || type_ != shelf::Type::Other; }

    void paintTitle(juce::Graphics&) const;
    void paintTabs(juce::Graphics&) const;
    void paintPane(juce::Graphics&, bool side);
    void paintRow(juce::Graphics&, const Row&, juce::Rectangle<int> area, bool lit, bool side);
    void paintCard(juce::Graphics&, const Row&, juce::Rectangle<int> area, bool lit);
    void paintWave(juce::Graphics&, const Node&, juce::Rectangle<int> area, juce::Colour colour);
    void paintRail(juce::Graphics&, juce::Rectangle<int> area, const Pane&, juce::Rectangle<int> shown) const;
    void paintPanel(juce::Graphics&);
    void paintTags(juce::Graphics&) const;
    void paintFoot(juce::Graphics&) const;

    void pressRow(const Row& row, const Spot& spot, const juce::MouseEvent& e);
    void showMenu(const std::function<void(MenuBuilder&)>& fill);
    void askTag(const Node& node);
    void renamePage(int page);
    void timerCallback() override;
    void hearNode(const Node& node, float from, bool whole);
    juce::Point<int> inWindow(juce::Point<int> p) const;

    const Project& project_;
    Library library_;
    shelf::Shelf shelf_{project_, library_};
    shelf::Index index_;
    std::vector<Page> pages_;
    int page_ = 0;
    Pane tree_, side_;
    juce::String folder_;  // nas colunas: a chave da pasta cujo conteúdo está à direita
    Node chosen_;
    juce::String current_; // a chave da linha escolhida
    std::vector<juce::String> visited_; // para voltar e avançar
    int visit_ = -1;

    juce::TextEditor words_;
    bool inFolder_ = false;
    juce::StringArray filter_;
    bool all_ = false; // todas as etiquetas, e não qualquer uma
    shelf::Type type_ = shelf::Type::Other;
    bool tagsOpen_ = false, optionsOpen_ = false;
    juce::String tagging_; // "Editar etiquetas": o item que os botões marcam

    Spot over_, held_;
    juce::Point<int> pressedAt_;
    int grip_ = 0;
    bool dragging_ = false, toggled_ = false;
    int divide_ = 100;
    float heard_ = -1;

    std::map<juce::String, std::shared_ptr<const Wave>> waves_;
    juce::Image picture_;
    juce::String pictureOf_;
    juce::ThreadPool drawer_{juce::ThreadPoolOptions{}.withNumberOfThreads(1).withThreadName("Zest ondas")};
    JUCE_DECLARE_WEAK_REFERENCEABLE(Browser)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Browser)
};
