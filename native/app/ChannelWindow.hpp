// A janela do canal. Em cima, a faixa com as abas, a luz, o pan, o volume, o pitch e o canal do mixer;
// embaixo, a página da aba escolhida. As abas mudam com o tipo do canal: áudio, envelopes, instrumento...
#pragma once
#include "ChannelParams.hpp"
#include "Parts.hpp"
#include "Project.hpp"
#include <map>

class ChannelWindow;

/** Uma página da janela: monta knobs, luzes e caixas já ligados ao canal que está na tela. */
class ChannelPage : public juce::Component, public juce::TooltipClient {
public:
    explicit ChannelPage(ChannelWindow& window) : window_(window) { setWantsKeyboardFocus(false); }
    /** Leva o canal para a tela. */
    virtual void refresh();
    /** O tamanho desta página, com a faixa das abas. */
    virtual juce::Point<int> fullSize() const { return {557, 435}; }
    juce::String getTooltip() override;

protected:
    /** O que uma mudança mexe: os ajustes do motor, as notas que tocam ou o próprio áudio. */
    enum class Touches { Engine, Notes, Sound };
    struct Dial {
        FineSlider slider;
        juce::String name; // com ":" no fim, o valor aparece ao lado mesmo com o knob parado
        zest::ChannelField field = nullptr;
        float sample::Preparation::*prep = nullptr;
        Law law = Law::Straight;
        std::function<juce::String(double)> format;
    };
    /** Um knob com o centro em (x, y) e `d` pixels. */
    Dial& dial(const char* name, zest::ChannelField field, int x, int y, int d, juce::uint32 colour, Law law = Law::Straight);
    /** Um ajuste feito no áudio: a conta só é refeita quando o knob é solto. */
    Dial& dial(const char* name, float sample::Preparation::*field, double low, double high, int x, int y, Law law = Law::Straight);
    /** O knob passa a mexer em outro controle. */
    void rebind(Dial& dial, zest::ChannelField field);
    /** Uma luz: `value` diz se está acesa e `flip` é o clique. */
    parts::Lamp& lamp(const char* name, const char* hint, int x, int y, std::function<bool()> value, std::function<void()> flip, Touches touches = Touches::Engine,
                      bool before = false);
    /** O mesmo, para um valor que só liga e desliga. */
    parts::Lamp& lampOf(const char* name, const char* hint, int x, int y, std::function<bool&()> value, Touches touches = Touches::Engine, bool before = false) {
        return lamp(name, hint, x, y, [value] { return value(); }, [value] { value() = !value(); }, touches, before);
    }
    NumberBox& number(const char* hint, juce::Rectangle<int> area, int low, int high, std::function<int&()> value, bool none = true);
    parts::ListField& list(const char* hint, juce::Rectangle<int> area, std::function<juce::String()> text, std::function<void(MenuBuilder&)> fill);
    ToolButton& button(const char* text, const char* icon, const char* hint, juce::Rectangle<int> area, float iconSize = 13);
    /** O ▸ ao lado do nome de uma caixa, com o centro em (x, y). */
    ToolButton& more(const char* hint, int x, int y, float size = 15);
    /** A lista com os tipos de filtro. */
    parts::ListField& filterList(juce::Rectangle<int> area);
    /** Um texto do painel de dicas para uma parte desenhada da página. */
    void hint(juce::Rectangle<int> area, const char* text) { hints_.emplace_back(area, theme::utf8(text)); }

    ChannelData& channel() const;
    zest::Channel& config() const { return channel().config; }
    /** Uma mudança inteira: guarda o desfazer, muda e atualiza a tela. */
    void change(const std::function<void()>& how, Touches touches = Touches::Engine);
    void begin() const;
    void done(Touches touches) const;

    /** Joga fora todas as peças, para montar outras. */
    void clear();

    ChannelWindow& window_;

private:
    void prepare(Dial& dial, int x, int y, int d, juce::uint32 colour);
    struct Light {
        parts::Lamp* lamp;
        std::function<bool()> value;
    };
    struct Number {
        NumberBox* box;
        std::function<int&()> value;
    };
    struct List {
        parts::ListField* field;
        std::function<juce::String()> text;
    };
    std::vector<Light> lights_;
    std::vector<Number> numbers_;
    std::vector<List> lists_;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> hints_;
    juce::OwnedArray<Dial> dials_;
    juce::OwnedArray<juce::Component> pieces_;
};

/** A forma de onda do canal, com o trecho do loop e a visão geral embaixo. */
class WaveView final : public ChannelPage {
public:
    static constexpr int kWave = 109, kWhole = 18; // altura da onda e da visão geral
    explicit WaveView(ChannelWindow& window);
    void refresh() override;
    juce::String getTooltip() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void show(double from, double to);
    double viewStart() const { return from_; }
    double viewEnd() const { return to_; }

private:
    enum class Grab { None, Start, End, View, Hear };
    juce::Rectangle<int> wave() const { return {1, 1, getWidth() - 2, kWave - 2}; }
    juce::Rectangle<int> whole() const { return {17, kWave + 2, getWidth() - 34, kWhole - 2}; }
    float xOf(double at) const { return static_cast<float>(wave().getX() + (at - from_) / (to_ - from_) * wave().getWidth()); }
    double at(int x) const { return from_ + static_cast<double>(x - wave().getX()) / wave().getWidth() * (to_ - from_); }
    bool looping() const;
    Grab grabAt(juce::Point<int> p) const;
    void drawSound(juce::Graphics& g, juce::Rectangle<int> area, double from, double to, float scale, juce::Colour left, juce::Colour right) const;
    std::shared_ptr<const zest::SampleData> shown_, source_;
    double from_ = 0, to_ = 1, held_ = 0;
    Grab grab_ = Grab::None;
};

/** Arquivo, conteúdo, reprodução, esticar e os efeitos feitos antes de tocar. */
class SamplePage final : public ChannelPage {
public:
    explicit SamplePage(ChannelWindow& window);
    void refresh() override;
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    WaveView& wave() { return wave_; }

private:
    void showEffects(bool second);
    void fillStretching(MenuBuilder& m);
    parts::Tabs sheets_;
    WaveView wave_;
    bool second_ = false, beats_ = false;
    std::shared_ptr<const zest::SampleData> heard_; // onde as batidas já foram procuradas
    std::vector<juce::Component*> first_, other_; // o que cada folha dos efeitos mostra
    parts::Switch hall_{"Tamanho do reverb: A pequeno, B grande"};
    parts::Lamp *disk_ = nullptr, *resample_ = nullptr, *regions_ = nullptr, *markers_ = nullptr;
};

/** A nota base, a afinação fina e o teclado, que também escolhe a faixa de teclas do canal. */
class RootBox final : public ChannelPage {
public:
    static constexpr int kWhite = 13, kHeight = 139;
    RootBox(ChannelWindow& window, bool layer);
    void refresh() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    /** Um ponto dentro da tecla (testes). */
    juce::Point<int> spotOf(int key) const;
    int keyAt(juce::Point<int> p) const;

private:
    juce::Rectangle<int> strip() const { return {1, 50, getWidth() - 2, 14}; }
    juce::Rectangle<int> keys() const { return {1, 64, getWidth() - 2, 60}; }
    static int left(int key);
    void press(int key, float velocity);
    void letGo();
    juce::String zoneText() const;
    ThinScroll scroll_{false};
    int shown_ = 0, playing_ = -1, edge_ = 0;
    bool layer_, zoning_ = false, placed_ = false;
};

/** Os envelopes e LFOs de cada alvo e o filtro. */
class EnvelopePage final : public ChannelPage {
public:
    explicit EnvelopePage(ChannelWindow& window);
    void refresh() override;
    void paint(juce::Graphics&) override;
    juce::Point<int> fullSize() const override;
    void choose(int target);
    int target() const { return target_; }

private:
    /** O desenho do envelope ou do LFO: arrastar nele gira o knob daquele pedaço. */
    struct Graph final : juce::Component, juce::TooltipClient {
        EnvelopePage& page;
        bool lfo;
        juce::Slider* held = nullptr;
        Graph(EnvelopePage& p, bool isLfo) : page(p), lfo(isLfo) {}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override {}
        juce::String getTooltip() override { return {}; }
        juce::Path curve(int target) const;
        std::array<juce::Point<float>, 6> corners(const zest::Envelope& e) const;
    };
    zest::Envelope& envelope() const { return config().envelopes[target_]; }
    zest::Lfo& lfo() const { return config().lfos[target_]; }
    juce::Colour colour() const;
    void showPresets();
    void bind();
    int target_ = 1;
    parts::Tabs targets_, shapes_;
    Graph curve_{*this, false}, wave_{*this, true};
    std::array<Dial*, 10> own_{}; // espera, ataque, topo, queda, sustentação, soltura, as três curvas e a quantidade
    std::array<Dial*, 4> swing_{}; // espera, entrada, quantidade e velocidade do LFO
    std::vector<juce::Component*> envelopeOnly_;
    parts::Lamp *on_ = nullptr;
    juce::Component* presets_ = nullptr;
    RootBox root_;
};

/** Níveis, polifonia, tempo, corte, arpejador e eco; numa camada, os canais que ela toca. */
class MiscPage final : public ChannelPage {
public:
    MiscPage(ChannelWindow& window, bool layer);
    void refresh() override;
    void paint(juce::Graphics&) override;

private:
    void track(bool byKey);
    void fillChords(MenuBuilder& m);
    void showEchoes();
    void showLayering();
    bool layer_, byKey_ = true;
    parts::Tabs tracked_, directions_;
    std::array<Dial*, 4> tracking_{};
    juce::Component* more_ = nullptr;
    Dial* porta_ = nullptr;
    FineSlider swing_, fade_; // quanto do swing geral o canal segue; quanto da mistura da camada
    RootBox root_;
};

/** Os controles próprios de um instrumento embutido, ou o botão que abre a janela de um plugin. */
class InstrumentPage final : public ChannelPage {
public:
    explicit InstrumentPage(ChannelWindow& window) : ChannelPage(window) {}
    void refresh() override;
    void paint(juce::Graphics&) override;
    juce::Point<int> fullSize() const override;
    int knobCount() const { return static_cast<int>(knobs_.size()); }
    /** Na ordem de instrumentParams(). */
    FineSlider& knob(int index) { return knobs_[static_cast<size_t>(index)]->slider; }

private:
    struct Box {
        juce::Rectangle<int> area;
        juce::String name, text; // sem controles, o texto que explica o porquê
    };
    int kind() const;
    void build();
    std::vector<Dial*> knobs_;
    std::vector<std::pair<juce::Point<int>, juce::String>> captions_;
    std::vector<Box> boxes_;
    int built_ = -1; // o tipo de canal que está montado
};

/** Na barra da janela: o nome do modelo de som, que abre a lista, e as setas para o anterior e o próximo. */
class PresetBar final : public juce::Component, public juce::TooltipClient {
public:
    PresetBar() { setWantsKeyboardFocus(false); }
    std::function<void()> onMenu;
    std::function<void(int)> onStep; // -1 ou 1
    void setText(const juce::String& text);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override;

private:
    void fit();
    juce::String shown() const;
    /** 0: o nome; 1: a seta para trás; 2: a seta para a frente. */
    int spotAt(int x) const { return x < getWidth() - 34 ? 0 : x < getWidth() - 19 ? 1 : 2; }
    juce::String text_;
};

class ChannelWindow final : public juce::Component {
public:
    enum class Page { Plugin, Sample, Envelope, Misc };
    static constexpr int kStrip = 45;
    explicit ChannelWindow(Project& project);
    ~ChannelWindow() override;

    // ---- ligações com a janela principal ----
    std::function<void()> onCheckpoint;       // antes de mudar o projeto
    std::function<void()> onChanged;          // mudaram os ajustes que o motor usa
    std::function<void()> onNotes;            // mudou o que as notas do canal tocam
    std::function<void(double)> onSound;      // o áudio do canal foi refeito ou trocado; recebe quantos segundos ele tinha
    std::function<void(int, float)> onKeyDown; // tecla e força, no teclado da janela
    std::function<void(int)> onKeyUp;
    std::function<void()> onLoad;             // escolher um arquivo de áudio
    std::function<void(const juce::File&)> onLoadFile;
    std::function<void()> onLocate, onEditSample, onOpenPlugin, onTouchKeyboard, onGroupChildren;
    std::function<void(MenuBuilder&)> fillSampleMenu;
    std::function<void(int)> onSelectInsert;  // mostrar este canal do mixer
    std::function<void()> onResize;           // a página nova tem outro tamanho
    std::function<void(const juce::String&)> onMessage;
    std::function<bool(const juce::KeyPress&)> onKey; // os atalhos do menu desta janela

    /** Passa a mostrar outro canal. Escolher um canal no rack não troca o desta janela. */
    void show(int index);
    /** Chame quando o projeto mudar por fora. */
    void refresh();
    /** O canal na tela, pelo lugar dele na lista. */
    int index() const;
    /** O `id` dele, ou 0 se a janela nunca abriu. */
    int shownId() const { return id_; }
    /** O tamanho que o conteúdo quer ter agora. */
    juce::Point<int> preferredSize() const;
    Page page() const { return page_; }
    void open(Page page);
    /** Nos instrumentos: mostra a faixa das abas, ou só os controles do instrumento. */
    bool detailed() const { return detailed_ || !hides(); }
    void setDetailed(bool detailed);
    /** O canal na tela é um instrumento com janela própria, que pode esconder a faixa? */
    bool hides() const;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override { return onKey && onKey(key); }

    // ---- para as páginas ----
    ChannelData& channel() const { return project_.channels[static_cast<size_t>(index())]; }
    Project& project() const { return project_; }
    /** Refaz o áudio com os ajustes novos. */
    void prepareAudio();

    SamplePage& samplePage() { return *sample_; }
    EnvelopePage& envelopePage() { return *envelope_; }
    MiscPage& miscPage() { return *misc_; }
    InstrumentPage& instrumentPage() { return *instrument_; }
    parts::Tabs& tabs() { return tabs_; }
    /** Para a barra da janela; sem largura nenhuma quando o canal não tem uma tela própria. */
    ToolButton& gear() { return gear_; }
    PresetBar& presetBar() { return presetBar_; }

private:
    ChannelPage& shown() const;
    std::vector<Page> pages() const;
    /** O que cada canal mostrava da última vez. */
    struct Memory {
        Page page;
        bool detailed;
    };
    std::map<int, Memory> memory_;
    void buildStrip();
    void refreshStrip();
    Project& project_;
    Page page_ = Page::Sample;
    bool detailed_ = false;
    int id_ = 0;
    std::vector<Page> available_;
    parts::Tabs tabs_{{}, 25.5f};
    parts::Lamp mute_{"", "Mudo / solo"};
    FineSlider pan_, volume_, pitch_;
    NumberBox reach_{NumberBox::Style::Red}, insert_{NumberBox::Style::Red};
    ToolButton gear_;
    PresetBar presetBar_;
    std::unique_ptr<SamplePage> sample_;
    std::unique_ptr<EnvelopePage> envelope_;
    std::unique_ptr<MiscPage> misc_, layer_;
    std::unique_ptr<InstrumentPage> instrument_;
};
