// A base das janelas de ferramentas do piano roll. Cada controle está ligado a um valor das contas da ferramenta: mexer
// nele refaz a prévia, sempre a partir das notas de antes. As medidas são pontos da janela.
#pragma once
#include "ToolParts.hpp"
#include "ToolWindows.hpp"

/** Onde uma ferramenta aparece: numa janela só dela ou, com `changed`, como página de outra janela, avisada de cada mudança. */
struct ToolHome {
    ToolHome(PianoRoll& r, std::function<void()> f = {}, int m = 0) : roll(r), changed(std::move(f)), memory(m) {}
    PianoRoll& roll;
    std::function<void()> changed;
    int memory; // cada lugar lembra os seus valores: 0 a janela, 1 e 2 as páginas
};

class ToolWindow : public Dialog {
public:
    ~ToolWindow() override;
    void layout() override;

    // ---------------- como página ----------------
    /** Passa as notas pela ferramenta e devolve as que saem escolhidas. */
    edit::Selection pass(edit::Notes& notes, edit::Selection chosen) {
        chosen_ = std::move(chosen);
        return work(notes);
    }
    void reset() {
        restore();
        sync();
    }
    /** Sorteia os valores. */
    virtual void shuffle(juce::Random&) {}
    /** Ao aceitar: guarda os valores para a próxima vez. */
    virtual void remember() {}

protected:
    using Section = parts::Section;
    using Head = Section::Head;
    using Area = juce::Rectangle<int>;
    using Spot = juce::Point<int>;

    static constexpr juce::uint32 kOrange = 0xffffa830, kLime = 0xffbcff31;
    static constexpr juce::uint32 kLevelInks[] = {0xff4bebff, 0xff47f49a, 0xff62e843, 0xffd7f045, 0xfffb9f49, 0xffff4f73};
    static constexpr int kBig = 38, kTicked = 36, kSmall = 32; // os knobs com arco; o do meio é o grande com risco em cima

    ToolWindow(const ToolHome& home, const char* title, int width, int height, const juce::String& highlight = {});
    bool page() const { return changed_ != nullptr; }

    /** Muda as notas e devolve as que ficam escolhidas. */
    virtual edit::Selection work(edit::Notes& notes) = 0;
    /** Os valores de fábrica. */
    virtual void restore() = 0;
    /** Só escolhe notas, sem mudar nenhuma: não há o que desfazer. */
    virtual bool onlyPicks() const { return false; }

    /** Fica com o que está na tela e fecha. */
    void accept();
    /** Chame no fim do construtor: mostra os valores e a primeira prévia. */
    void begin();
    /** Refaz a prévia. */
    void update();
    /** Desligada, as notas só mudam ao aceitar. */
    void setLive(bool live);
    bool live() const { return live_; }
    /** Acerta os controles com os valores de agora. */
    void sync();
    /** `follow` acerta um controle; roda agora mesmo e a cada `sync`. */
    void onSync(std::function<void()> follow);

    // ---------------- valores ----------------
    /** Um valor que um knob mexe: como ler, como trocar e como aparece escrito. */
    struct Value {
        std::function<double()> get;
        std::function<void(double)> set;
        std::function<juce::String(double)> text;
        double low = 0, high = 1, step = 0;
    };
    static Value percent(float& v, double low = 0, double high = 1);
    /** Em passos, escrito como passos:tiques. */
    static Value length(float& v, double low, double high);
    /** Um de uma lista: o knob anda de posição em posição. */
    static Value oneOf(float& v, std::vector<std::pair<const char*, float>> choices);
    /** Quanto o tempo de um modelo estica ou encolhe. */
    static Value times(float& v);

    // ---------------- peças ----------------
    /** Onde pôr: num quadro ou, com nullptr, direto na janela. */
    struct Where {
        Where(Section& s) : section(&s) {}
        Where(Section* s) : section(s) {}
        Where(std::nullptr_t) {}
        Section* section = nullptr;
    };
    static Area span(int left, int right, int top, int bottom) { return Area::leftTopRightBottom(left, top, right + 1, bottom + 1); }
    /** Um quadro de ponta a ponta entre duas alturas. */
    Section& section(const char* name, Head head, int top, int bottom, bool folds = false) { return section(name, head, span(kEdge, getWidth() - kEdge - 1, top, bottom), folds); }
    Section& section(const char* name, Head head, Area area, bool folds = false);
    void put(Where where, juce::Component& part, Area area);
    template <typename T, typename... A>
    T& own(A&&... args) {
        auto* made = new T(std::forward<A>(args)...);
        parts_.add(made);
        return *made;
    }
    /** Knob com arco; `middle`: com o zero no alto e um risco em cima dele. */
    FineSlider& dial(Where where, Spot at, int size, juce::uint32 colour, const char* hint, const Value& value, bool middle = false);
    /** Knob com marcas em volta, em graus; `home` é a marca colorida, se houver. */
    FineSlider& turn(Where where, Spot at, const char* hint, const Value& value, std::initializer_list<double> marks, std::optional<double> home = {}, juce::uint32 colour = kOrange);
    /** Fader grande: o valor mais alto fica em `top` e o mais baixo em `bottom`. */
    FineSlider& fader(Where where, int x, int top, int bottom, int marks, const char* hint, const Value& value, double home);
    NumberBox& number(Where where, Spot at, const char* hint, int low, int high, int& value);
    parts::ListField& list(Where where, Area area, const char* hint, std::vector<const char*> names, int& value);
    parts::Lamp& lamp(Where where, Spot at, const char* name, bool& value, bool small = false, const char* hint = "", bool before = false);
    void seed(Where where, Spot corner, int& value);
    /** Os seis níveis de uma nota, nas cores deles. */
    void levels(Where where, int y, std::initializer_list<int> at, tools::Levels& values, bool bothSides, const char* const (&hints)[tools::kLevels]);
    /** A tônica e a escala, lado a lado. */
    void keys(Where where, int y, int& root, int& scale);
    /** A linha de cima de quem trabalha com um modelo: o nome, abrir um arquivo e a lista. */
    void motif(const char* name, int nameAt, int buttonsAt, tools::Motif& value, const std::vector<tools::Motif>& ready, const char* folder);
    FineSlider& bind(FineSlider& s, const char* hint, const Value& value);

    PianoRoll& roll_;
    edit::Notes before_;
    edit::Selection chosen_;
    tools::Place place_;
    parts::EndButton reset_{"Restaurar¦ferramenta", false}, accept_{"Aceitar", true};
    Area resetAt_, acceptAt_;

private:
    void arrange();
    std::function<void()> changed_;
    juce::Component::SafePointer<PianoRoll> alive_;
    juce::OwnedArray<juce::Component> parts_;
    std::vector<Section*> sections_;
    std::vector<std::function<void()>> syncs_;
    int full_ = 0; // a altura com todos os quadros abertos
    juce::uint32 edits_ = 0; // as mudanças do projeto antes da prévia
    bool kept_ = false, live_ = true;
};

/** Uma ferramenta de `tools`. Os valores aceitos ficam para a próxima vez, até o app fechar. */
template <typename How>
class Tool : public ToolWindow {
public:
    void remember() override { last_ = how_; }

protected:
    template <typename... A>
    explicit Tool(const ToolHome& home, A&&... window) : ToolWindow(home, std::forward<A>(window)...), last_(memory()[static_cast<size_t>(home.memory)]) {}
    void begin() {
        if (last_) how_ = *last_;
        ToolWindow::begin();
    }
    void restore() override { how_ = {}; }
    edit::Selection work(edit::Notes& notes) override { return tools::run(notes, chosen_, place_, how_); }
    How how_;

private:
    static std::array<std::optional<How>, 3>& memory() {
        static std::array<std::optional<How>, 3> kept;
        return kept;
    }
    std::optional<How>& last_;
};

/** A máquina de riffs: cada passo dela é uma destas ferramentas como página. */
std::unique_ptr<Dialog> makeRiffWindow(PianoRoll& roll);
std::unique_ptr<Dialog> makeChordWindow(PianoRoll& roll);
std::unique_ptr<ToolWindow> makeRiffPage(const ToolHome& home, int step);
