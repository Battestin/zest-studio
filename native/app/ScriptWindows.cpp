// As ferramentas menores do piano roll. Cada uma é uma lista de campos e uma função que muda as notas; a janela é a mesma.
#include "ToolWindow.hpp"
#include <set>

using theme::utf8;

namespace {

using edit::Notes;
using edit::Selection;
using tools::kTick;
constexpr float kHair = 0.002f;

float endOf(const zest::Note& n) { return n.start + n.length; }

struct Field {
    enum Kind { Number, List, Light };
    const char* name;
    Kind kind = Number;
    double low = 0, high = 1, usual = 0; // na lista, `usual` é a posição
    int places = 0;                      // casas depois da vírgula
    std::vector<const char*> choices{};
};
Field number(const char* name, double low, double high, double usual, int places = 0) { return {name, Field::Number, low, high, usual, places}; }
Field list(const char* name, std::vector<const char*> choices, int usual) { return {name, Field::List, 0, 0, static_cast<double>(usual), 0, std::move(choices)}; }
Field light(const char* name, bool usual) { return {name, Field::Light, 0, 1, usual ? 1.0 : 0.0}; }

/** O que está nos campos, na ordem deles. */
struct Values {
    const std::vector<double>& all;
    int whole(int i) const { return juce::roundToInt(all[static_cast<size_t>(i)]); }
    float part(int i) const { return static_cast<float>(all[static_cast<size_t>(i)]); }
    bool on(int i) const { return all[static_cast<size_t>(i)] > 0.5; }
};

struct Script {
    const char *title, *text;
    std::vector<Field> fields;
    Selection (*run)(Notes& notes, const Selection& chosen, const tools::Place& place, Values in, juce::Random dice);
    bool picks = false; // só escolhe notas
};

const std::vector<const char*> kSeeds{"Nenhum", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
constexpr const char* kSeedName = "Sorteio¦semente";

/** O sorteio escolhido no campo `seed` ou, sem nenhum, o do botão "Sortear de novo". */
juce::Random diceFor(int seed, juce::Random usual) { return seed > 0 ? juce::Random(7919 * seed) : usual; }

// ---------------- arpejador ----------------

Selection arpeggiate(Notes& notes, const Selection& chosen, const tools::Place& place, Values in, juce::Random dice) {
    enum { Step, Length, Mode, Chance, Colour, Seed };
    dice = diceFor(in.whole(Seed), dice);
    const float step = std::array<float, 3>{0.5f, 1, 2}[static_cast<size_t>(in.whole(Step))];
    Selection mine;
    for (const size_t i : tools::targets(notes, chosen, place.channel))
        if (in.whole(Colour) == 0 || notes[i].colour == in.whole(Colour) - 1) mine.push_back(i);
    if (mine.empty()) return chosen;
    auto held = edit::copy(notes, mine);
    edit::erase(notes, mine);
    std::stable_sort(held.begin(), held.end(), [](const zest::Note& a, const zest::Note& b) { return a.key < b.key; });
    float first = 1.0e9f, last = 0;
    for (const auto& n : held) first = juce::jmin(first, n.start), last = juce::jmax(last, endOf(n));
    Selection made;
    std::vector<int> before;
    int turn = 0;
    for (float at = std::floor(first / step + 0.001f) * step; at < last - kHair && notes.size() < tools::kMaxNotes; at += step) {
        std::vector<const zest::Note*> chord;
        std::vector<int> keys;
        for (const auto& n : held)
            if (n.start < at + step / 2 && endOf(n) > at + kHair) chord.push_back(&n), keys.push_back(n.key);
        if (keys != before) turn = 0; // outro acorde: começa de novo
        before = keys;
        const bool rest = dice.nextFloat() >= in.part(Chance);
        const float roll = dice.nextFloat();
        if (chord.empty() || rest) continue;
        const int size = static_cast<int>(chord.size());
        const int index = in.whole(Mode) == 0 ? juce::jmin(size - 1, static_cast<int>(roll * static_cast<float>(size))) : in.whole(Mode) == 1 ? turn % size : size - 1 - turn % size;
        ++turn;
        auto n = *chord[static_cast<size_t>(index)];
        n.start = at;
        n.length = juce::jmax(kTick, step * in.part(Length));
        n.porta = false;
        made.push_back(notes.size());
        notes.push_back(n);
    }
    return chosen.empty() ? Selection() : made;
}

// ---------------- ritmo euclidiano ----------------

Selection euclid(Notes& notes, const Selection&, const tools::Place& place, Values in, juce::Random) {
    enum { Hits, Turn, Key = 6, Length = 9 };
    const int steps = juce::jmax(1, in.whole(Length));
    const float from = place.chosen() ? place.from : 0;
    std::set<std::pair<int, int>> taken; // o que já existe não é repetido
    for (const auto& n : notes)
        if (n.channel == place.channel) taken.insert({n.key, juce::roundToInt(n.start * 24)});
    Selection made;
    for (int voice = 0; voice < 3; ++voice) {
        const int hits = juce::jmin(steps, in.whole(Hits + voice * 2)), turn = in.whole(Turn + voice * 2), key = in.whole(Key + voice);
        for (int i = 0; i < steps && notes.size() < tools::kMaxNotes; ++i) {
            if (i * hits % steps >= hits) continue; // as batidas ficam o mais espalhadas possível
            const float at = from + static_cast<float>((i + turn) % steps);
            if (at > kMaxSteps - 1 || !taken.insert({key, juce::roundToInt(at * 24)}).second) continue;
            zest::Note n;
            n.start = at;
            n.channel = place.channel;
            n.key = key;
            n.velocity = tools::kUsual;
            made.push_back(notes.size());
            notes.push_back(n);
        }
    }
    return made;
}

// ---------------- humanizar ----------------

Selection humanize(Notes& notes, const Selection& chosen, const tools::Place& place, Values in, juce::Random dice) {
    enum { StartRange, StartShift, LengthRange, LengthShift, VelocityRange, VelocityShift, Shape, Ref, Seed };
    dice = diceFor(in.whole(Seed), dice);
    // de -1 a 1: igual em toda a faixa, mais no meio ou bem mais no meio
    const auto roll = [&] {
        const int dices = in.whole(Shape) == 0 ? 1 : in.whole(Shape) == 1 ? 2 : 4;
        float sum = 0;
        for (int i = 0; i < dices; ++i) sum += dice.nextFloat() * 2 - 1;
        return sum / static_cast<float>(dices);
    };
    const float unit = std::array<float, 3>{2, 1, 0.5f}[static_cast<size_t>(in.whole(Ref))]; // 1.000: quatro notas daquele tamanho
    for (const size_t i : tools::targets(notes, chosen, place.channel)) {
        auto& n = notes[i];
        n.start = juce::jlimit(0.0f, kMaxSteps - 0.25f, n.start + unit * (in.part(StartShift) + in.part(StartRange) * roll()));
        n.length = juce::jmax(kTick, n.length * (1 + in.part(LengthShift) + in.part(LengthRange) * roll()));
        n.velocity = juce::jlimit(0.01f, 1.0f, n.velocity + in.part(VelocityShift) + in.part(VelocityRange) * roll());
        n.step = false;
    }
    return chosen;
}

// ---------------- repetidor ----------------

Selection repeat(Notes& notes, const Selection& chosen, const tools::Place& place, Values in, juce::Random) {
    enum { Count, Cut, Spacing, Fine, SpacingBy, VelocityBy, LengthPlus, LengthBy, XBy, YBy, Colours };
    static constexpr float kSteps[] = {0, 0.25f, 0.5f, 1, 2, 4, 8, 16};
    const float spacing = kSteps[in.whole(Spacing)] + in.part(Fine) * kTick;
    if (spacing < kTick * 0.5f) return chosen;
    Selection made = chosen;
    std::vector<size_t> fresh;
    const auto scaled = [](float level, float by) { return juce::jlimit(-1.0f, 1.0f, level * by); };
    for (const size_t i : tools::targets(notes, chosen, place.channel)) {
        auto n = notes[i];
        float gap = spacing;
        size_t before = i;
        for (int k = 1; k <= in.whole(Count) && notes.size() < tools::kMaxNotes; ++k) {
            n.start += gap;
            gap = juce::jmax(kTick, gap * in.part(SpacingBy));
            n.length = juce::jmax(kTick, (n.length + in.part(LengthPlus) * kTick) * in.part(LengthBy));
            n.velocity = juce::jlimit(0.0f, 1.0f, n.velocity * in.part(VelocityBy));
            n.modX = scaled(n.modX, in.part(XBy));
            n.modY = scaled(n.modY, in.part(YBy));
            if (in.on(Colours)) n.colour = (n.colour + 1) % 16;
            n.porta = n.step = false;
            if (n.start > kMaxSteps - 0.25f) break;
            if (in.on(Cut)) notes[before].length = juce::jmax(kTick, juce::jmin(notes[before].length, n.start - notes[before].start));
            before = notes.size();
            notes.push_back(n);
            if (!chosen.empty()) made.push_back(before);
        }
    }
    return made;
}

// ---------------- selecionar por condições ----------------

Selection pickNotes(Notes& notes, const Selection&, const tools::Place& place, Values in, juce::Random) {
    enum { Ranges = 7, Pitch = Ranges * 2, Slide, Porta, Muted, Colour, Invert };
    const auto fits = [&](int field, bool value) { return in.whole(field) == 2 || value == (in.whole(field) == 0); };
    Selection out;
    for (const size_t i : edit::allOf(notes, place.channel)) {
        const auto& n = notes[i];
        const float values[Ranges] = {static_cast<float>(n.key), n.length * 24, n.velocity * 100, n.pan * 100, tools::levelOf(n, tools::ModX) * 100, tools::levelOf(n, tools::ModY) * 100, n.fine * 10};
        bool in_ = true;
        for (int k = 0; k < Ranges && in_; ++k) in_ = values[k] > in.part(k * 2) - 0.5f && values[k] < in.part(k * 2 + 1) + 0.5f;
        in_ = in_ && (in.whole(Pitch) == 12 || n.key % 12 == in.whole(Pitch)) && fits(Slide, n.slide) && fits(Porta, n.porta) && fits(Muted, n.muted) && (in.whole(Colour) == 16 || n.colour == in.whole(Colour));
        if (in_ != in.on(Invert)) out.push_back(i);
    }
    return out;
}

const Script& scriptAt(int which) {
    static const std::vector<const char*> kAny[] = {{"só slides", "sem slides", "tanto faz"}, {"só portamentos", "sem portamentos", "tanto faz"}, {"só silenciadas", "sem silenciadas", "tanto faz"}};
    static const auto colours = [](const char* other, bool first) {
        static constexpr const char* kNumbers[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
        std::vector<const char*> names(std::begin(kNumbers), std::end(kNumbers));
        names.insert(first ? names.begin() : names.end(), other);
        return names;
    };
    static const Script kScripts[scripts::kCount] = {
        {"Arpejador sorteado",
         "As notas entram a cada 'Passo do arpejo' e duram (Passo do arpejo) x (Duração do arpejo).\nCada passo tem a 'Chance da nota' de ter uma.\nSó mudam as notas da cor escolhida em 'Cor'.",
         {list("Passo do arpejo", {"1/32", "1/16", "1/8"}, 1), number("Duração do arpejo¦script", 0.1, 2, 1, 3), list("Modo do arpejo", {"Sorteado", "Subindo", "Descendo"}, 1), number("Chance da nota", 0, 1, 0.85, 3),
          list("Cor", colours("Nenhuma¦cor", true), 0), list(kSeedName, kSeeds, 0)},
         arpeggiate},
        {"Ritmo euclidiano¦título",
         "Três vozes (V1 a V3), cada uma com as batidas o mais espalhadas possível.\n'Batidas' diz quantas são, 'Girar' anda com o desenho e 'Nota nº' é a tecla que toca.\n'Tamanho do desenho' é o total de passos de 1/16.",
         {number("V1: Batidas", 0, 32, 8), number("V1: Girar", 0, 32, 2), number("V2: Batidas", 0, 32, 13), number("V2: Girar", 0, 32, 0), number("V3: Batidas", 0, 32, 18), number("V3: Girar", 0, 32, 0),
          number("V1: Nota nº", 0, 127, 36), number("V2: Nota nº", 0, 127, 37), number("V3: Nota nº", 0, 127, 42), number("Tamanho do desenho", 1, 32, 32)},
         euclid},
        {"Humanizar¦título",
         "Tira as notas do lugar exato, só um pouco: no começo, na duração e na força.",
         {number("Variar o começo", 0, 1, 0.1, 3), number("Mover o começo", -1, 1, 0, 3), number("Variar a duração", 0, 1, 0.1, 3), number("Mudar a duração", -1, 1, 0, 3), number("Variar a força¦script", 0, 1, 0.2, 3), number("Mudar a força", -1, 1, 0, 3),
          list("Distribuição", {"Uniforme", "Triangular¦sorteio", "Quase normal"}, 2), list("Referência do começo", {"1/32", "1/64", "1/128"}, 1), list(kSeedName, kSeeds, 0)},
         humanize},
        {"Repetidor de notas¦título",
         "Repete as notas escolhidas, ou todas, mudando um pouco a cada vez.\nOs knobs 'x por vez' multiplicam: abaixo de 1.000 vai diminuindo e acima vai aumentando.",
         {number("Repetições", 1, 100, 3), light("Cortar o que sobra", true), list("Distância", {"0", "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1/1"}, 3), number("Distância (fina)", 0, 96, 0), number("Distância x por vez", 0, 1.6, 1, 3),
          number("Força x por vez", 0, 1.6, 1, 3), number("Duração +-", -96, 96, 0), number("Duração x por vez", 0, 2, 1, 3), number("Filtro x por vez", 0, 2, 1, 3), number("Ressonância x por vez", 0, 2, 1, 3), light("Colorir as notas", true)},
         repeat},
        {"Selecionar por condições",
         "Escolhe as notas que ficam entre o mínimo e o máximo de cada linha.\nA duração é em tiques (um tempo tem 96).\nAs teclas vão de 0 (C0) a 127 (G10); o dó central é a 60 (C5).",
         {number("Tecla (mín)", 0, 127, 0), number("Tecla (máx)", 0, 127, 127), number("Duração (mín)", 0, 24576, 0), number("Duração (máx)", 0, 24576, 24576), number("Força (mín)", 0, 100, 0), number("Força (máx)", 0, 100, 100),
          number("Pan (mín)", -100, 100, -100), number("Pan (máx)", -100, 100, 100), number("Corte do filtro (mín)", 0, 100, 0), number("Corte do filtro (máx)", 0, 100, 100), number("Ressonância (mín)", 0, 100, 0), number("Ressonância (máx)", 0, 100, 100),
          number("Afinação (mín)", -120, 120, -120), number("Afinação (máx)", -120, 120, 120), list("Nota¦altura", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "todas"}, 12), list("Slide", kAny[0], 2),
          list("Portamento", kAny[1], 2), list("Notas silenciadas", kAny[2], 2), list("Cor / canal MIDI", colours("tanto faz", false), 16), light("Inverter a escolha", false)},
         pickNotes, true},
    };
    return kScripts[static_cast<size_t>(juce::jlimit(0, scripts::kCount - 1, which))];
}

// ---------------- a janela ----------------

/** Um número que se digita: as casas depois da vírgula ficam apagadas e, com o teclado nele, há uma moldura azul. */
class ValueField final : public juce::Component {
public:
    explicit ValueField(int places) : places_(places) {
        for (const int id : {juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId}) text_.setColour(id, juce::Colours::transparentBlack);
        text_.setFont(theme::font(11.2f));
        text_.setIndents(3, 0);
        text_.setJustification(juce::Justification::centredLeft);
        text_.setInputRestrictions(8, places > 0 ? "-0123456789.," : "-0123456789");
        text_.onReturnKey = [this] {
            typed();
            if (onEnter) onEnter();
        };
        text_.onEscapeKey = [this] { if (onEscape) onEscape(); };
        text_.onFocusLost = [this] {
            typed();
            repaint();
        };
        text_.onFocus = [this] { repaint(); };
        text_.onTextChange = [this] { if (onChange && text_.hasKeyboardFocus(true) && text_.getText().containsAnyOf("0123456789")) onChange(read()); };
        addAndMakeVisible(text_);
    }
    std::function<void(double)> onChange;
    std::function<void()> onEnter, onEscape;
    juce::TextEditor& editor() { return text_; }
    void show(double value) {
        if (text_.hasKeyboardFocus(true)) return; // a pessoa está digitando
        write(value);
    }
    void resized() override { text_.setBounds(getLocalBounds().reduced(3, 3).translated(0, -1)); }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().reduced(2);
        g.setColour(juce::Colour(0xff252e34));
        g.fillRect(r);
        g.setColour(juce::Colour(0xff323b41));
        g.fillRect(r.reduced(1));
        if (!text_.hasKeyboardFocus(true)) return;
        g.setColour(juce::Colour(0xff1266b7));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 2.5f, 2);
    }

private:
    struct Editor final : juce::TextEditor {
        std::function<void()> onFocus;
        void focusGained(FocusChangeType how) override {
            juce::TextEditor::focusGained(how);
            if (onFocus) onFocus();
        }
        bool keyPressed(const juce::KeyPress& key) override { return key.getKeyCode() != juce::KeyPress::spaceKey && juce::TextEditor::keyPressed(key); }
    };
    double read() const { return text_.getText().replaceCharacter(',', '.').getDoubleValue(); }
    void typed() {
        if (!text_.getText().containsAnyOf("0123456789")) return;
        const double value = read();
        if (onChange) onChange(value);
        write(value);
    }
    void write(double value) {
        const auto text = juce::String(value, places_);
        const auto whole = places_ > 0 ? text.upToFirstOccurrenceOf(".", false, false) : text;
        if (text_.getText() == text) return;
        const auto keep = std::exchange(text_.onTextChange, nullptr);
        text_.clear();
        text_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffe0e6ea));
        text_.insertTextAtCaret(whole);
        text_.setColour(juce::TextEditor::textColourId, juce::Colour(0xff999fa3));
        text_.insertTextAtCaret(text.substring(whole.length()));
        text_.onTextChange = keep;
    }
    int places_;
    Editor text_;
};

class ScriptWindow final : public ToolWindow {
public:
    ScriptWindow(PianoRoll& roll, const Script& script) : ToolWindow(roll, script.title, 494, heightOf(script)), script_(script) {
        restore();
        if (const auto last = accepted().find(script.title); last != accepted().end()) values_ = last->second;
        const int bottom = getHeight() - 42;
        resetAt_ = {11, bottom, 77, 29};
        acceptAt_ = {423, bottom, 60, 29};
        reset_.slant = accept_.slant = 9;
        parts::prepareButton(again_, "Sortear de novo", "", "Faz outra vez, com outro sorteio");
        again_.getProperties().set("dark", "light");
        again_.setBounds(92, bottom, 77, 29);
        again_.onClick = [this] {
            ++dice_;
            update();
        };
        addAndMakeVisible(again_);
        lamp(nullptr, {412, 15}, "Prévia", preview_, false, "Mostra o resultado antes de aceitar").onClick = [this] {
            preview_ = !preview_;
            sync();
            setLive(preview_);
        };
        for (size_t i = 0; i < script.fields.size(); ++i) make(i);
        begin();
    }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        g.setColour(juce::Colour(0xff323b41));
        g.fillRect(7, 29, 480, 90);
        g.setColour(juce::Colour(0xff3c454b));
        g.fillRect(7, 119, 480, getHeight() - 128);
        g.setColour(juce::Colour(0xff2d363c));
        g.fillRect(6, getHeight() - 48, 1, 40);
        g.fillRect(487, getHeight() - 48, 1, 40);
        g.fillRect(6, getHeight() - 9, 482, 1);
        g.setColour(juce::Colour(0xffe0e6ea));
        juce::AttributedString text(i18n::tr(utf8(script_.text)));
        text.setFont(theme::font(13.1f));
        text.setColour(juce::Colour(0xffe0e6ea));
        juce::TextLayout lines;
        lines.createLayout(text, 470);
        lines.draw(g, {12, 33, 470, 84});
        for (size_t i = 0; i < script_.fields.size(); ++i) parts::drawLabel(g, utf8(script_.fields[i].name), left(i) - 6, middle(i), juce::Justification::centredRight);
    }
    juce::Component& firstFocus() override {
        if (first_ == nullptr) return *this;
        first_->editor().moveCaretToEnd();
        return first_->editor();
    }

private:
    static constexpr juce::uint32 kBlue = 0xff2fb0ff;
    static int left(size_t i) { return i % 2 == 0 ? 116 : 336; }
    static int middle(size_t i) { return 138 + 39 * static_cast<int>(i / 2); }
    static int heightOf(const Script& s) {
        const size_t count = s.fields.size(), last = (count - 1) / 2 * 2; // o primeiro campo da última linha
        int foot = 0;                                                     // do meio dessa linha até embaixo: depende do campo mais alto dela
        for (size_t i = last; i < count; ++i) foot = juce::jmax(foot, s.fields[i].kind == Field::Number ? 90 : s.fields[i].kind == Field::List ? 86 : 84);
        return middle(last) + foot;
    }
    /** Os valores aceitos, por ferramenta, até o app fechar. */
    static std::map<juce::String, std::vector<double>>& accepted() {
        static std::map<juce::String, std::vector<double>> all;
        return all;
    }
    void make(size_t i) {
        const auto& f = script_.fields[i];
        auto& value = values_[i];
        const int x = left(i), y = middle(i);
        if (f.kind == Field::Light) {
            auto& l = own<parts::Lamp>("", f.name);
            l.onClick = [this, &value] {
                value = value > 0.5 ? 0 : 1;
                sync();
                update();
            };
            onSync([&l, &value] { l.set(value > 0.5); });
            put(nullptr, l, {x + 2, y - 9, 17, 17});
            return;
        }
        if (f.kind == Field::List) {
            auto& box = own<parts::ListField>(f.name);
            box.fill = [this, &f, &value](MenuBuilder& m) {
                for (size_t k = 0; k < f.choices.size(); ++k)
                    m.radio(f.choices[k], juce::roundToInt(value) == static_cast<int>(k), [this, k, &value] {
                        value = static_cast<double>(k);
                        sync();
                        update();
                    });
            };
            onSync([&box, &f, &value] { box.setText(utf8(f.choices[static_cast<size_t>(juce::roundToInt(value))])); });
            put(nullptr, box, {x, y - 11, 104, 23});
            return;
        }
        auto& text = own<ValueField>(f.places);
        if (first_ == nullptr) first_ = &text;
        text.onChange = [this, &f, &value](double v) {
            value = juce::jlimit(f.low, f.high, v);
            sync();
            update();
        };
        text.onEnter = [this] { accept_.onClick(); };
        text.onEscape = [this] { dismiss(); };
        put(nullptr, text, {x - 2, y - 12, 71, 25});
        const Value knob{[&value] { return value; }, [&value, &text](double v) {
                             value = v;
                             text.show(v);
                         }, [places = f.places](double v) { return juce::String(v, places); }, f.low, f.high, std::pow(10.0, -f.places)};
        dial(nullptr, {x + 88, y}, kSmall, kBlue, f.name, knob).setDoubleClickReturnValue(true, f.usual);
        onSync([&text, &value] { text.show(value); });
    }
    void restore() override {
        values_.resize(script_.fields.size()); // os controles apontam para dentro da lista: ela não muda de lugar
        for (size_t i = 0; i < values_.size(); ++i) values_[i] = script_.fields[i].usual;
    }
    void remember() override { accepted()[script_.title] = values_; }
    bool onlyPicks() const override { return script_.picks; }
    Selection work(Notes& notes) override { return script_.run(notes, chosen_, place_, {values_}, juce::Random(104729 * (dice_ + 1))); }

    const Script& script_;
    std::vector<double> values_;
    juce::TextButton again_;
    ValueField* first_ = nullptr;
    bool preview_ = true;
    int dice_ = 0;
};

} // namespace

std::unique_ptr<Dialog> makeScriptWindow(PianoRoll& roll, int which) { return std::make_unique<ScriptWindow>(roll, scriptAt(which)); }
