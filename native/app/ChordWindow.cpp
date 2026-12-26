// A janela da progressão de acordes: sorteia os acordes, deixa mexer em cada um e mostra na hora as notas no piano roll.
#include "Ask.hpp"
#include "ChordStrip.hpp"
#include "NameBox.hpp"
#include "Prefs.hpp"
#include "ToolWindow.hpp"
#include <numeric>

using theme::utf8;
using namespace progression;

namespace {

/** O que fica de uma abertura para a outra, até o app fechar: o histórico vale para todos os canais. */
struct Memory {
    std::vector<Song> past;
    size_t at = 0;
    std::optional<Block> chord;
    std::optional<Groove> groove;
    std::optional<Song> tastes; // o que foi aceito por último
    float snap = 4;
    bool relative = false, swapping = false, solo = false, single = false;
    int page = 0;
};
Memory& memory() {
    static Memory all;
    return all;
}

juce::var pairs(const std::vector<std::pair<float, float>>& hits) {
    juce::Array<juce::var> list;
    for (const auto& [at, length] : hits) list.add(at), list.add(length);
    return list;
}
/** Os modelos que a pessoa guardou: uma lista de {nome, valor}. */
struct Shelf {
    explicit Shelf(juce::String k) : key(std::move(k)) {}
    juce::String key;
    juce::Array<juce::var> all() const {
        const auto list = prefs::get(key.toRawUTF8(), {});
        return list.isArray() ? *list.getArray() : juce::Array<juce::var>();
    }
    void save(const juce::String& name, const juce::var& value) const {
        auto list = all();
        list.removeIf([&](const juce::var& v) { return v["nome"].toString() == name; });
        auto* made = new juce::DynamicObject();
        made->setProperty("nome", name);
        made->setProperty("valor", value);
        list.add(made);
        prefs::set(key.toRawUTF8(), list);
    }
    void erase(const juce::String& name) const {
        auto list = all();
        list.removeIf([&](const juce::var& v) { return v["nome"].toString() == name; });
        prefs::set(key.toRawUTF8(), list.isEmpty() ? juce::var() : juce::var(list));
    }
    bool has(const juce::String& name) const {
        for (const auto& v : all())
            if (v["nome"].toString() == name) return true;
        return false;
    }
};

/** O botão laranja. */
class BigButton final : public juce::Button {
public:
    BigButton() : juce::Button("Gerar") {
        setWantsKeyboardFocus(false);
        setTooltip(i18n::tr("Gerar acordes (Ctrl+G)"));
    }
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff2a3237));
        g.fillRoundedRectangle(r, 4);
        const float up = down ? -0.12f : over ? 0.1f : 0.0f;
        const auto ink = [up](juce::uint32 c) { return up >= 0 ? juce::Colour(c).brighter(up) : juce::Colour(c).darker(-up); };
        g.setGradientFill({ink(0xffffdf98), 0, 1, ink(0xffc98f49), 0, r.getBottom() - 1, false});
        g.fillRoundedRectangle(r.reduced(1), 3);
        g.setGradientFill({ink(0xfffcc87a), 0, 2, ink(0xffe8a95a), 0, r.getBottom() - 2, false});
        g.fillRoundedRectangle(r.reduced(2), 2);
        g.setColour(juce::Colour(0xff3a2a14));
        g.setFont(theme::medium(11.2f));
        theme::drawText(g, i18n::tr(utf8("Gerar¦acordes")), getLocalBounds().withTrimmedBottom(2), juce::Justification::centred, false);
    }
};

/** Um desenho solto que fica aceso enquanto vale. */
class Sign final : public juce::Component, public juce::TooltipClient {
public:
    Sign(const char* icon, const char* hint, juce::uint32 lit, float size) : icon_(icon), hint_(hint), lit_(lit), size_(size) { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    void set(bool on) {
        if (on == on_) return;
        on_ = on;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto ink = juce::Colour(on_ ? lit_ : 0xffc8d0d4);
        theme::drawIcon(g, icon_, getLocalBounds().toFloat(), !isEnabled() ? juce::Colour(0xff5b666d) : isMouseOver() ? ink.brighter(0.4f) : ink, size_);
    }
    void mouseDown(const juce::MouseEvent&) override { if (isEnabled() && onClick) onClick(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void enablementChanged() override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(utf8(hint_)); }

private:
    const char *icon_, *hint_;
    juce::uint32 lit_;
    float size_;
    bool on_ = false;
};

/** Chave deitada com a palavra da vez dentro, ou em pé com as duas ao lado. */
class Choice final : public juce::Component, public juce::TooltipClient {
public:
    Choice(const char* first, const char* second, const char* hint, bool upright = false) : first_(first), second_(second), hint_(hint), upright_(upright) { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    void set(bool second) {
        if (second == second_on_) return;
        second_on_ = second;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto all = getLocalBounds().toFloat();
        const auto r = upright_ ? all.withWidth(13) : all;
        g.setColour(juce::Colour(0xff21282c));
        g.fillRoundedRectangle(r, juce::jmin(r.getWidth(), r.getHeight()) / 2);
        g.setColour(juce::Colour(0xff2c3438));
        g.fillRoundedRectangle(r.reduced(1), juce::jmin(r.getWidth(), r.getHeight()) / 2 - 1);
        const float d = upright_ ? 10.5f : r.getHeight() - 5;
        const auto knob = juce::Rectangle<float>(d, d).withCentre(upright_ ? juce::Point<float>(r.getCentreX(), second_on_ ? r.getBottom() - 7 : r.getY() + 7) : juce::Point<float>(second_on_ ? r.getRight() - 10 : r.getX() + 10, r.getCentreY()));
        g.setColour(juce::Colour(isMouseOver() ? 0xffc6cdd1 : 0xffa7adb1));
        g.fillEllipse(knob);
        if (upright_) {
            parts::drawLabel(g, utf8(first_), 18, 8, juce::Justification::centredLeft, theme::font(11.2f));
            parts::drawLabel(g, utf8(second_), 18, 23, juce::Justification::centredLeft, theme::font(11.2f));
            return;
        }
        g.setColour(juce::Colour(0xffa8b1b6));
        g.setFont(parts::labelFont());
        theme::drawText(g, i18n::tr(utf8(second_on_ ? second_ : first_)), getLocalBounds().withTrimmedLeft(second_on_ ? 4 : 18).withTrimmedRight(second_on_ ? 18 : 4).withTrimmedBottom(2), juce::Justification::centred, false);
    }
    void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(utf8(hint_)); }

private:
    const char *first_, *second_, *hint_;
    bool upright_, second_on_ = false;
};

/** As três abas de baixo. */
class PageTabs final : public juce::Component {
public:
    PageTabs() { setWantsKeyboardFocus(false); }
    std::function<void(int)> onPick;
    int chosen = 0;
    void paint(juce::Graphics& g) override {
        g.setColour(juce::Colour(0xff30363a));
        g.fillAll();
        const float l = kLeft[chosen], r = kLeft[chosen] + kWide[chosen], h = static_cast<float>(getHeight());
        juce::Path p;
        p.startNewSubPath(l, h);
        p.lineTo(l + 10, 6);
        p.quadraticTo(l + 12, 3, l + 16, 3);
        p.lineTo(r - 16, 3);
        p.quadraticTo(r - 12, 3, r - 10, 6);
        p.lineTo(r, h);
        g.setColour(juce::Colour(0xff3f484d));
        g.fillPath(p);
        for (int i = 0; i < 3; ++i) {
            g.setColour(juce::Colour(i == chosen ? 0xffa9e6b5 : 0xffd0d6da));
            g.setFont(theme::medium(11.2f));
            theme::drawText(g, i18n::tr(utf8(kNames[i])), juce::Rectangle<float>(kLeft[i], 0, kWide[i], h - 3), juce::Justification::centred, false);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        for (int i = 0; i < 3; ++i)
            if (e.position.x >= kLeft[i] + 4 && e.position.x < kLeft[i] + kWide[i] - 4 && onPick) return onPick(i);
    }

private:
    static constexpr float kLeft[3] = {4, 99, 223}, kWide[3] = {94, 122, 106};
    static constexpr const char* kNames[3] = {"Modelos¦acordes", "Execução", "Avançado¦acordes"};
};

/** Os outros acordes que cabem no lugar de um. */
class AltBox final : public juce::Component {
public:
    AltBox() {
        parts::prepareIcon(again_, "again", "Mostrar outros", 11);
        parts::prepareIcon(close_, "close", "Fechar", 12);
        addAndMakeVisible(again_);
        addAndMakeVisible(close_);
        again_.onClick = [this] { if (onAgain) onAgain(); };
        close_.onClick = [this] { setVisible(false); };
        setWantsKeyboardFocus(false);
        setSize(289, 132);
        again_.setBounds(250, 1, 20, 18);
        close_.setBounds(269, 1, 18, 18);
    }
    std::function<void()> onAgain;
    std::function<void(const Block&, bool hear)> onPick;
    void show(std::vector<Block> chords, harmony::Key key, bool relative) {
        chords_ = std::move(chords);
        names_.clear();
        for (const auto& c : chords_) names_.add(nameOf(c, key, relative));
        repaint();
    }
    static juce::Rectangle<int> cell(int i) { return {1 + i % 3 * 96, 20 + i / 3 * 56, 95, 55}; }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff30383d));
        g.setColour(juce::Colour(0xffa8b1b6));
        g.setFont(parts::smallFont());
        theme::drawText(g, i18n::tr(utf8("Escolha outro acorde (botão direito para ouvir)")), 4, 0, 244, 18, juce::Justification::centredLeft, false);
        for (int i = 0; i < static_cast<int>(chords_.size()); ++i) {
            const auto r = cell(i);
            g.setColour(juce::Colour(r.contains(getMouseXYRelative()) ? 0xff586c78 : 0xff4a5c67));
            g.fillRoundedRectangle(r.toFloat(), 3);
            g.setColour(juce::Colour(0xffe3e9ec));
            theme::drawWords(g, theme::labels(16.8f), names_[i], static_cast<float>(r.getCentreX()), r.getCentreY() + 6, juce::Justification::horizontallyCentred);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        for (int i = 0; i < static_cast<int>(chords_.size()); ++i)
            if (cell(i).contains(e.getPosition()) && onPick) return onPick(Block(chords_[static_cast<size_t>(i)]), e.mods.isPopupMenu());
    }
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::TextButton again_, close_;
    std::vector<Block> chords_;
    juce::StringArray names_;
};

/** O canal, no título: clicar abre a lista de canais. */
class ChannelPart final : public juce::Component, public juce::TooltipClient {
public:
    ChannelPart() { setWantsKeyboardFocus(false); }
    std::function<void()> onOpen;
    void set(const juce::String& name, int x) {
        name_ = name;
        setBounds(x, 6, juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::titles(), "- " + name)) + 18, 20);
        repaint();
    }
    void setOpen(bool open) {
        open_ = open;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto face = theme::titles();
        const float from = juce::GlyphArrangement::getStringWidth(face, "- "), end = from + juce::GlyphArrangement::getStringWidth(face, name_);
        g.setColour(juce::Colour(0xffd3d9dd));
        theme::drawWords(g, face, "-", 0, 14);
        g.setColour(open_ ? juce::Colour(0xffffb23e) : isMouseOver() ? juce::Colours::white : juce::Colour(0xffd3d9dd));
        theme::drawWords(g, face, name_, from, 14);
        juce::Path arrow;
        const float x = end + 8, y = 10;
        if (open_) arrow.addTriangle(x - 4, y - 2, x + 4, y - 2, x, y + 2.5f);
        else arrow.addTriangle(x - 2, y - 4, x - 2, y + 4, x + 2.4f, y);
        if (!open_) g.setColour(juce::Colour(isMouseOver() ? 0xffd3d9dd : 0xff828c92));
        g.fillPath(arrow);
    }
    void mouseDown(const juce::MouseEvent&) override { if (onOpen) onOpen(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr("Canal em foco"); }

private:
    juce::String name_;
    bool open_ = false;
};

/** A primeira vez: o que a janela faz. */
class Welcome final : public juce::Component {
public:
    Welcome() {
        parts::prepareButton(start_, "Começar a criar", "", "");
        start_.onClick = [this] { if (onStart) onStart(); };
        addAndMakeVisible(start_);
        start_.setBounds(228, 350, 243, 29);
    }
    std::function<void()> onStart;
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff3f484d));
        g.setColour(juce::Colour(0xffdfe5e8));
        g.setFont(juce::Font(juce::FontOptions(theme::Faces::get(theme::Faces::Tech, 14)).withPointHeight(36).withHorizontalScale(1.1f)));
        theme::drawText(g, i18n::tr(utf8("Boas-vindas à progressão de acordes")), 20, 40, getWidth() - 40, 56, juce::Justification::centred, false);
        const auto line = [&](const char* text, int x, int y) { theme::drawWords(g, theme::font(15.4f).withHorizontalScale(1.035f), i18n::tr(utf8(text)), static_cast<float>(x), y); };
        g.setColour(juce::Colour(0xffc4cdd2));
        line("Uma progressão de acordes dá a base e a emoção da sua música.", 30, 159);
        line("•  Clique em Tocar para ouvir a progressão.", 34, 203);
        line("•  Clique em Gerar para criar outra.", 34, 225);
        line("•  Escolha o dado e clique em Gerar para começar do zero.", 34, 247);
        line("Quando gostar, clique em Aceitar para voltar ao piano roll.", 30, 291);
    }
    void mouseDown(const juce::MouseEvent&) override {}

private:
    juce::TextButton start_;
};

constexpr const char* kLengthNames[] = {"Tempo¦batida", "2 tempos¦acordes", "Compasso", "2 compassos¦acordes"};
constexpr const char* kShortLengths[] = {"Tempo¦batida", "2 tempos¦acordes", "1 comp.¦acordes", "2 comp.¦acordes"};
constexpr const char* kKindNames[kKinds] = {"Arpejo¦acordes", "Corte¦acordes", "Humanizar", "Linha de baixo¦acordes"};
constexpr const char* kKnobNames[kKinds][kKnobs] = {
    {"Densidade", "Notas repetidas", "No tempo", "Articulação", "Fidelidade¦acordes", "Variação¦acordes"},
    {"Densidade", "Subciclos", "No tempo", "Peso do começo", "Fidelidade¦acordes", "Variação¦acordes"},
    {"Desvio do tempo", "Desvio da força", "Tempo do dedilhado", "Curva do dedilhado", "Peso da frase", "Começo da frase"},
    {"Densidade", "Notas fora da tônica", "No tempo", "Passagens", "Fidelidade¦acordes", "Variação¦acordes"},
};
constexpr const char* kKindKeys[kKinds] = {"arpejo", "corte", "humanizar", "baixo"};

class ChordWindow final : public ToolWindow, private juce::Timer {
public:
    explicit ChordWindow(PianoRoll& roll) : ToolWindow(roll, "Piano roll - gerar progressão de acordes -", 713, 612), strip_(song_) {
        addAndMakeVisible(channel_);
        channel_.onOpen = [this] { openChannels(); };
        nameWindow();
        begins();
        closeButton().onClick = [this] { leave(); };
        accept_.onClick = [this] { finish(); };
        onEnter = [this] { finish(); };
        reset_.onClick = [this] { restart(); };
        const auto now = roll.scale(0);
        song_ = clean();
        if (now.scale >= 0) song_.key = {now.root, now.scale}, keyed_ = true;
        else if (const auto heard = keyOf(before_, place_.channel)) song_.key = *heard, keyed_ = true;
        else song_.key = {dice_.nextInt(12), dice_.nextBool() ? scales::kMajor : scales::kMinor};
        maker().setCount(4);
        maker().run();
        build();
        begin();
        push();
        saved_ = memory().at;
        if (roll_.services().listen) roll_.services().listen([this](int key, bool down) { return played(key, down); });
        startTimerHz(30);
        if (!prefs::flag("acordes.conheceu")) {
            welcome_ = std::make_unique<Welcome>();
            welcome_->onStart = [this] {
                prefs::set("acordes.conheceu", true);
                const juce::Component::SafePointer<ChordWindow> safe(this);
                juce::MessageManager::callAsync([safe] {
                    if (safe != nullptr) safe->open();
                });
            };
            addAndMakeVisible(*welcome_);
            channel_.setVisible(false);
            setSize(getWidth(), 460);
            welcome_->setBounds(6, 28, 700, 425);
            reset_.setVisible(false);
            accept_.setVisible(false);
        }
    }
    ~ChordWindow() override {
        if (roll_.services().listen) roll_.services().listen({});
    }

    void paint(juce::Graphics& g) override {
        ToolWindow::paint(g);
        const auto box = [&](int l, int t, int r, int b, juce::uint32 ink, float round = 4) {
            g.setColour(juce::Colour(ink));
            g.fillRoundedRectangle(juce::Rectangle<int>::leftTopRightBottom(l, t, r, b).toFloat(), round);
        };
        box(6, 28, 706, 568, 0xff3f484d, 0);
        box(147, 34, 564, 98, 0xff394147);
        box(147, 103, 564, 136, 0xff394147);
        box(568, 35, 701, 137, 0xff394147);
        g.setColour(juce::Colour(0xff30383d));
        g.fillRect(71, 83, 10, 1);
        g.fillRect(300, 66, 8, 1);
        box(80, 72, 133, 94, 0xff353d42);
        box(404, 54, 483, 78, 0xff30383d);
        const auto label = [&](const char* name, int x, int y, juce::Justification where = juce::Justification::centredLeft) { parts::drawLabel(g, utf8(name), x, y, where); };
        label("Comum¦acordes", 252, 119, juce::Justification::centredRight);
        label("Ousado", 459, 119);
        label("Acordes¦quantidade", 577, 55);
        label("Oitava", 577, 84);
        label("Tam.¦acordes", 577, 113);
        label("Nomes¦acordes", 379, 362, juce::Justification::centredRight);
        label("Arrastar¦acordes", 524, 362, juce::Justification::centredRight);
        label("Encaixe", 631, 362, juce::Justification::centredRight);
        if (page_ == 0) {
            label("Progressão", 342, 439);
            label("Ritmo¦acordes", 342, 475);
            label("Digite uma progressão", 342, 509);
            theme::drawIcon(g, "midi", {20, 535, 18, 18}, juce::Colour(0xff7b868c), 15);
        } else if (page_ == 1) {
            box(12, 445, 215, 531, 0xff394147);
            box(230, 428, 590, 547, 0xff394147);
            g.setColour(juce::Colour(0xff30383d));
            g.fillRect(215, 487, 15, 1);
            label("Desenho¦acordes", 163, 469);
            const auto& names = kKnobNames[static_cast<size_t>(song_.groove.kind)];
            for (int i = 0; i < kKnobs; ++i) label(names[i], i % 2 == 0 ? 360 : 493, 449 + i / 2 * 37);
            label("Frase¦acordes", 606, 439);
        } else {
            box(147, 423, 591, 476, 0xff394147);
            box(428, 517, 590, 559, 0xff394147);
            box(602, 438, 683, 459, 0xff394147);
            g.setColour(juce::Colour(0xff30383d));
            g.fillRect(591, 448, 11, 1);
            g.fillRect(317, 538, 111, 1);
            label("Frequência¦acordes", 392, 448);
            label("Máx. por acorde", 501, 448);
            parts::drawLabel(g, "Notas a mais", 643, 448, juce::Justification::centred);
            label("Notas fora do tom", 56, 496);
            label("Ousadia do sorteio", 245, 496);
            label("Acordes repetidos", 470, 496);
            label("Alcance da análise", 54, 537);
            label("Tendência a repetir", 245, 537);
            label("Acordes por volta", 477, 537);
        }
    }

    int centredHeight() const override { return 612; }
    juce::Component& firstFocus() override { return *this; }
    bool keyPressed(const juce::KeyPress& key) override {
        using juce::KeyPress;
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();
        if (welcome_ != nullptr) return code != KeyPress::returnKey && Dialog::keyPressed(key);
        const int one = strip_.picked.empty() ? -1 : *strip_.picked.begin();
        if (alts_.isVisible() && code == KeyPress::escapeKey) return alts_.setVisible(false), true;
        if (code == KeyPress::escapeKey) return leave(), true;
        if (code == KeyPress::spaceKey) return pressPlay(), true;
        if (code == KeyPress::backspaceKey) return flipSnap(), true;
        if (code == KeyPress::deleteKey) return eraseChosen(), true;
        if (mods.isShiftDown() && code == 'Z' && !mods.isCommandDown()) return strip_.zoom(0.8f, 0), true;
        if (mods.isCommandDown() && !mods.isShiftDown()) {
            switch (code) {
                case 'A':
                    for (int i = 0; i < count(); ++i) strip_.picked.insert(i);
                    return pickedChanged(), true;
                case 'D': return strip_.picked.clear(), pickedChanged(), true;
                case 'C': return copyChord(one), true;
                case 'V': return pasteChord(), true;
                case 'G': return generate(), true;
                case 'Z': return walk(mods.isAltDown() ? 1 : -1), true;
                default: break;
            }
        }
        return Dialog::keyPressed(key);
    }

private:
    void nameWindow() {
        const auto name = i18n::tr(utf8("Piano roll - gerar progressão de acordes"));
        setTitle(name);
        channel_.set(i18n::tr(roll_.channelName()), 5 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::titles(), name + " ")));
        channel_.setVisible(welcome_ == nullptr);
    }
    void openChannels() {
        channel_.setOpen(true);
        roll_.showChannels(channel_, channel_.getLocalBounds().withTrimmedLeft(5), [safe = juce::Component::SafePointer<ChordWindow>(this)] {
            if (safe != nullptr) safe->channel_.setOpen(false);
        });
    }
    /** A progressão passa a ser do canal novo; o de antes volta ao que era. */
    void followChannel() {
        place_ = roll_.place();
        nameWindow();
        sync();
        update();
    }
    /** Das boas-vindas para a janela inteira. */
    void open() {
        welcome_ = nullptr;
        nameWindow();
        setSize(getWidth(), 612);
        reset_.setVisible(true);
        accept_.setVisible(true);
        grabKeyboardFocus();
    }
    int count() const { return static_cast<int>(song_.blocks.size()); }
    Maker maker() { return {song_, before_, place_.channel}; }
    /** Os escolhidos ou, sem nenhum, todos. */
    std::vector<int> targets() const {
        if (!strip_.picked.empty()) return {strip_.picked.begin(), strip_.picked.end()};
        std::vector<int> all(song_.blocks.size());
        std::iota(all.begin(), all.end(), 0);
        return all;
    }
    float lengthOf(int which) const { return which == 0 ? place_.beat : which == 1 ? 2 * place_.beat : which == 2 ? place_.bar : 2 * place_.bar; }
    int lengthIndex(float steps) const {
        int best = 0;
        for (int i = 1; i < 4; ++i)
            if (std::abs(lengthOf(i) - steps) < std::abs(lengthOf(best) - steps)) best = i;
        return best;
    }

    // ---------------- as notas ----------------
    edit::Selection work(edit::Notes& notes) override {
        std::vector<int> owner;
        const size_t old = notes.size();
        notes = render(song_, before_, place_, &owner);
        if (solo_)
            for (size_t i = 0; i < notes.size() && i < old; ++i)
                if (owner[i] < 0) notes[i].muted = true;
        strip_.setNotes(notes, owner, place_.channel);
        return {};
    }
    void restore() override {}
    void begins() {
        const auto& m = memory();
        solo_ = m.solo;
        single_ = m.single;
        page_ = m.page;
        strip_.relative = m.relative;
        strip_.swapping = m.swapping;
        strip_.snap = m.snap;
        strip_.bar = place_.bar;
        strip_.beat = place_.beat;
    }
    /** Uma progressão vazia, com os gostos da última vez. */
    Song clean() const {
        Song s;
        if (memory().tastes) s = *memory().tastes;
        s.blocks.clear();
        s.mode = progression::Mode::Rework;
        if (!memory().tastes) {
            s.length = place_.bar;
            s.groove.knobs = usualKnobs(Kind::Arp);
            s.groove.phrase = place_.bar;
        }
        return s;
    }
    /** Depois de mexer: as notas, os controles e, logo depois, o histórico. */
    void changed(bool done = true) {
        for (auto i = strip_.picked.begin(); i != strip_.picked.end();) i = *i < count() ? std::next(i) : strip_.picked.erase(i);
        dirty_ = true;
        if (done) settled_ = juce::Time::getMillisecondCounter() + 350;
        sync();
        update();
        repaint();
    }

    // ---------------- histórico ----------------
    void push() {
        auto& m = memory();
        dirty_ = false;
        settled_ = 0;
        if (m.at + 1 < m.past.size()) m.past.resize(m.at + 1);
        m.past.push_back(song_);
        if (m.past.size() > 100) m.past.erase(m.past.begin());
        m.at = m.past.size() - 1;
        sync();
    }
    void walk(int by) {
        if (dirty_) push();
        auto& m = memory();
        const int next = static_cast<int>(m.at) + by;
        if (!juce::isPositiveAndBelow(next, static_cast<int>(m.past.size()))) return;
        m.at = static_cast<size_t>(next);
        song_ = m.past[m.at];
        strip_.picked.clear();
        sync();
        update();
        repaint();
    }

    // ---------------- sair ----------------
    void keepTastes() {
        auto& m = memory();
        m.tastes = song_;
        m.solo = solo_;
        m.single = single_;
        m.page = page_;
        m.relative = strip_.relative;
        m.swapping = strip_.swapping;
        m.snap = strip_.snap;
    }
    void finish() {
        if (dirty_) push();
        keepTastes();
        solo_ = false;
        update();
        roll_.useScale(song_.key.root, song_.key.scale); // o que vier depois combina com os acordes
        accept();
    }
    void leave() {
        if (dirty_) push();
        const auto go = [safe = juce::Component::SafePointer<ChordWindow>(this)] {
            if (safe == nullptr) return;
            safe->keepTastes();
            safe->dismiss();
        };
        if (memory().at == saved_ || prefs::flag("perguntas.acordes")) return go();
        ask::Box::Shape s;
        s.title = i18n::tr(utf8("Mudanças pendentes"));
        s.message = i18n::tr(utf8("Há mudanças que não foram salvas.\n\nPara voltar a elas, use o desfazer\ndesta janela."));
        s.sign = '!';
        s.lamp = "Lembrar a minha escolha";
        s.buttons = {i18n::tr("Descartar"), i18n::tr("Cancelar")};
        ask::open(s, this, [go](int button, ask::Box& box) {
            if (button != 0) return;
            if (box.remembered()) prefs::set("perguntas.acordes", true);
            go();
        });
    }
    void restart() {
        const auto key = song_.key;
        song_ = Song();
        song_.key = key;
        song_.length = place_.bar;
        song_.groove.knobs = usualKnobs(Kind::Arp);
        song_.groove.phrase = place_.bar;
        progression_ = rhythm_ = pattern_ = {};
        strip_.picked.clear();
        maker().setCount(4);
        maker().run();
        changed();
    }

    // ---------------- ouvir ----------------
    void hear(const Block& b) {
        if (!roll_.services().hear) return;
        auto keys = b.main && song_.main ? keysOf(b) : std::vector<int>{};
        if (b.bass && song_.bass) keys.push_back(bassOf(b));
        roll_.services().hear(place_.channel, keys, 1.2f);
    }
    void hear(int index) { if (juce::isPositiveAndBelow(index, count())) hear(song_.blocks[static_cast<size_t>(index)]); }
    void hearFrom(int index) {
        if (roll_.services().playing && roll_.services().playing()) pressPlay();
        if (roll_.onSeek) roll_.onSeek(song_.blocks[static_cast<size_t>(index)].start);
        pressPlay();
    }
    void pressPlay() { if (roll_.onPlay) roll_.onPlay(); }
    void timerCallback() override {
        if (dirty_ && settled_ != 0 && juce::Time::getMillisecondCounter() >= settled_ && !juce::Component::isMouseButtonDownAnywhere()) push();
        if (roll_.channel() != place_.channel) followChannel();
        const bool playing = roll_.services().playing && roll_.services().playing();
        strip_.setHead(roll_.services().position ? roll_.services().position() : -1.0f);
        if (playing == playing_) return;
        playing_ = playing;
        play_.getProperties().set("icon", playing ? "stop" : "play");
        play_.repaint();
    }
    /** Uma tecla do teclado MIDI ou do computador; `true`: ela é nossa. */
    bool played(int key, bool down) {
        if (learning_) {
            if (down) {
                heldKeys_.insert(key);
                takenKeys_.insert(key);
            } else {
                heldKeys_.erase(key);
                if (heldKeys_.empty()) learnChord();
            }
            return false; // o acorde também soa
        }
        if (!single_ || key < 60) return single_;
        if (down && count() > 0) hear((key - 60) % count());
        return true;
    }
    void learnChord() {
        const auto keys = std::exchange(takenKeys_, {});
        const int at = strip_.learning;
        if (keys.size() < 2 || !juce::isPositiveAndBelow(at, count())) return;
        if (const auto found = chordFrom({keys.begin(), keys.end()})) {
            auto& b = song_.blocks[static_cast<size_t>(at)];
            const int octave = b.octave;
            rename(b, *found);
            b.octave = octave;
            settle(b, {keys.begin(), keys.end()});
        }
        strip_.learning = (at + 1) % count();
        strip_.picked = {strip_.learning};
        changed();
    }
    void setLearning(bool on) {
        learning_ = on;
        heldKeys_.clear();
        takenKeys_.clear();
        if (on && strip_.picked.empty()) strip_.picked = {0};
        strip_.learning = on ? *strip_.picked.begin() : -1;
        strip_.repaint();
        sync();
    }

    // ---------------- os acordes ----------------
    void generate() {
        if (song_.mode == progression::Mode::Analyse && !hasNotes()) song_.mode = progression::Mode::Rework;
        maker().run();
        progression_ = {};
        changed();
    }
    bool hasNotes() const {
        return std::any_of(before_.begin(), before_.end(), [this](const zest::Note& n) { return n.channel == place_.channel; });
    }
    template <typename Do>
    void each(Do&& change) {
        for (const int i : targets()) change(song_.blocks[static_cast<size_t>(i)]);
        changed();
    }
    void turn(int index, int by) {
        const auto which = strip_.picked.count(index) != 0 ? targets() : std::vector<int>{index};
        for (const int i : which) song_.blocks[static_cast<size_t>(i)].turn += by;
        changed();
    }
    void shift(int by, bool bass) {
        each([&](Block& b) {
            if (bass || by % 12 == 0) {
                auto& s = bass ? b.bassShift : b.shift;
                s = juce::jlimit(-48, 48, s + by);
                return;
            }
            const int root = b.root + by, turn = root < 0 ? -12 : root > 11 ? 12 : 0; // o nome do acorde muda junto
            b.root = root - turn;
            b.shift += turn;
            b.bassShift += turn;
            if (b.fixedBass >= 0) b.fixedBass = (b.fixedBass + by + 12) % 12;
        });
    }
    void eraseChosen() {
        if (strip_.picked.empty()) return;
        const auto gone = strip_.picked;
        for (auto i = gone.rbegin(); i != gone.rend(); ++i) erase(song_, *i);
        strip_.picked.clear();
        changed();
    }
    void copyChord(int index) { if (juce::isPositiveAndBelow(index, count())) memory().chord = song_.blocks[static_cast<size_t>(index)]; }
    void pasteChord() {
        if (!memory().chord || strip_.picked.empty()) return;
        each([](Block& b) {
            auto made = *memory().chord;
            made.start = b.start;
            made.length = b.length;
            b = made;
        });
    }
    void addAt(float step) {
        auto b = song_.blocks.empty() ? Block() : song_.blocks.back();
        const float at = strip_.snap > 0 ? std::floor(step / strip_.snap) * strip_.snap : step;
        b.locked = false;
        b.start = juce::jmax(at, song_.end());
        b.length = song_.length;
        b.groove = {};
        song_.blocks.push_back(b);
        maker().again(count() - 1);
        changed();
    }
    void showAlternatives(int index) {
        altFor_ = index;
        alts_.show(maker().others(index, 6), song_.key, strip_.relative);
        const auto r = strip_.areaOf(index) + strip_.getPosition();
        alts_.setTopLeftPosition(juce::jlimit(6, getWidth() - alts_.getWidth() - 6, r.getX() + 1), 326);
        alts_.setVisible(true);
        alts_.toFront(false);
    }
    /** O tom novo: os acordes andam junto com a tônica, e os que eram do tom continuam sendo. */
    void setKey(harmony::Key key) {
        const auto old = song_.key;
        for (auto& b : song_.blocks) {
            if (b.locked) continue;
            int degree = -1;
            for (int d = 0; d < 7 && degree < 0; ++d) {
                const auto t = harmony::triad(old, d);
                if (((t.root - b.root) % 12 + 12) % 12 == 0 && b.notes.size() >= 3 && std::equal(t.notes.begin(), t.notes.end(), b.notes.begin())) degree = d;
            }
            if (degree < 0 || key.scale == old.scale) {
                b.root = ((b.root + key.root - old.root) % 12 + 12) % 12;
                if (b.fixedBass >= 0) b.fixedBass = ((b.fixedBass + key.root - old.root) % 12 + 12) % 12;
                continue;
            }
            const auto t = harmony::triad(key, degree);
            const int extras = extrasOf(b);
            b.root = (t.root % 12 + 12) % 12;
            b.notes = t.notes;
            if (extras > 0) setExtras(b, extras, key);
        }
        song_.key = key;
        std::vector<int> before;
        for (auto& b : song_.blocks) {
            if (!b.locked) settle(b, before);
            before = keysOf(b);
        }
        changed();
    }

    // ---------------- menus ----------------
    void scaleMenu(MenuBuilder& m) {
        m.sub("Editar", [this](MenuBuilder& s) {
            s.header("Tônica");
            for (int k = 0; k < 12; ++k) s.radio(noteName(k, {0, scales::kMajor}).replace(juce::String::fromUTF8("♯"), "#"), song_.key.root == k, [this, k] { setKey({k, song_.key.scale}); });
            s.column().header("Escala");
            for (int i = 0; i < scales::kChromatic; ++i) {
                if (i == 19) s.column();
                s.radio(scales::kScales[static_cast<size_t>(i)].name, song_.key.scale == i, [this, i] { setKey({song_.key.root, i}); });
            }
        });
        m.item("Sortear¦acordes", [this] { setKey({dice_.nextInt(12), dice_.nextBool() ? scales::kMajor : scales::kMinor}); });
        m.off("Excluir");
    }
    void wrenchMenu() {
        MenuBuilder m;
        m.header("Notas");
        m.tick("Acorde principal", song_.main, [this] { song_.main = !song_.main; changed(); });
        m.tick("Baixo", song_.bass, [this] { song_.bass = !song_.bass; changed(); });
        m.header("Notas fora do acorde");
        const auto put = [&](const char* name, Others which) { m.radio(name, song_.others == which, [this, which] { song_.others = which; changed(); }); };
        put("Trocar todas", Others::ReplaceAll);
        put("Trocar as que batem", Others::ReplaceClashing);
        put("Manter", Others::Keep);
        put("Encaixar¦acordes", Others::Snap);
        m.showUnder(*this, wrench_.getBounds());
    }
    void chordMenu(MenuBuilder& m, int index) {
        auto& b = song_.blocks[static_cast<size_t>(index)];
        m.item("Ouvir¦acordes", [this, index] { hear(index); });
        m.item("Ouvir a partir deste acorde", [this, index] { hearFrom(index); });
        const auto flip = [this](bool Block::* what, bool now) { return [this, what, now] { each([&](Block& x) { x.*what = !now; }); }; };
        m.tick("Trancar¦acordes", b.locked, flip(&Block::locked, b.locked));
        m.tick("Notas do acorde", b.main, flip(&Block::main, b.main));
        m.tick("Nota do baixo", b.bass, flip(&Block::bass, b.bass));
        m.header("Mudar o acorde");
        m.item("Refazer¦acordes", [this] {
            for (const int i : targets()) maker().again(i);
            changed();
        });
        m.item("Mostrar alternativas…", [this, index] { showAlternatives(index); });
        m.item("Pôr um acorde de passagem", [this, index] { passing(index); });
        m.sub("Escolher o acorde", [this, index](MenuBuilder& s) { fillChords(s, index); });
        m.item("Digitar o nome do acorde…", [this, index] { typeChord(index); });
        m.item("Aprender com o teclado MIDI", [this] { setLearning(true); });
        m.header("Mudar as notas");
        m.sub("Inverter¦acordes", [this, index](MenuBuilder& s) {
            s.item("Para cima", "Shift+roda", [this, index] { turn(index, 1); });
            s.item("Para baixo", "Shift+roda", [this, index] { turn(index, -1); });
        });
        m.sub("Transpor", [this](MenuBuilder& s) {
            s.item("Um semitom acima", [this] { shift(1, false); });
            s.item("Um semitom abaixo", [this] { shift(-1, false); });
            s.item("Uma oitava acima", [this] { shift(12, false); });
            s.item("Uma oitava abaixo", [this] { shift(-12, false); });
            s.line();
            s.item("Baixo: uma oitava acima", [this] { shift(12, true); });
            s.item("Baixo: uma oitava abaixo", [this] { shift(-12, true); });
        });
        m.sub("Baixo fixo", [this, &b](MenuBuilder& s) {
            const auto put = [&](const juce::String& name, int note) { s.radio(name, b.fixedBass == note, [this, note] { each([&](Block& x) { x.fixedBass = note; }); }); };
            put(utf8("Desligado¦acordes"), -1);
            for (int k = 0; k < 12; ++k) put(noteName(k, {0, scales::kMajor}).replace(juce::String::fromUTF8("♯"), "#"), k);
        });
        m.sub("Notas a mais¦menu", [this, &b](MenuBuilder& s) {
            const int now = extrasOf(b);
            constexpr const char* names[] = {"Tirar 1 nota", "Nenhuma", "1 nota", "2 notas", "3 notas"};
            for (int i = 0; i < 5; ++i) s.radio(names[i], now == i - 1, [this, i] { each([&](Block& x) { setExtras(x, i - 1, song_.key); }); });
        });
        m.sub("Abertura¦acordes", [this, &b](MenuBuilder& s) {
            constexpr const char* names[] = {"fechada", "aberta", "com oitava", "empilhada"};
            for (int i = 0; i < 4; ++i) s.radio(names[i], b.voicing == static_cast<Voicing>(i), [this, i] { each([&](Block& x) { x.voicing = static_cast<Voicing>(i); }); });
        });
        m.sub("Cor", [this, &b](MenuBuilder& s) {
            for (int i = 0; i < 16; ++i) s.swatch(juce::String(i + 1), noteColours::get(i), b.colour == i, [this, i] { each([&](Block& x) { x.colour = i; }); });
        });
        m.header("Notas do piano roll");
        m.item("Encaixar as notas que já existem", [this] { snapOld(); }, hasNotes());
        m.sub("Ligar as notas", [this, &b](MenuBuilder& s) {
            s.radio("Trocar¦acordes", b.link == Link::Replace, [this] { each([](Block& x) { x.link = Link::Replace; }); });
            s.radio("Ligar¦acordes", b.link == Link::Join, [this] { each([](Block& x) { x.link = Link::Join; }); });
            s.radio("Desligar¦acordes", b.link == Link::None, [this] { unlink(); });
        });
        m.header("Ações do acorde");
        m.item("Copiar", "Ctrl+C", [this, index] { copyChord(index); });
        m.item("Colar", "Ctrl+V", [this] { pasteChord(); }, memory().chord.has_value());
        m.sub("Trocar de lugar com", [this, index](MenuBuilder& s) {
            const auto go = [this, index](int by) {
                swap(song_, index, index + by);
                strip_.picked = {index + by};
                changed();
            };
            s.item("O acorde da esquerda", [go] { go(-1); }, index > 0);
            s.item("O acorde da direita", [go] { go(1); }, index + 1 < count());
        });
        m.item("Excluir", "Del", [this] { eraseChosen(); }, count() > 1);
    }
    void fillChords(MenuBuilder& s, int index) {
        const auto& b = song_.blocks[static_cast<size_t>(index)];
        const auto root = std::make_shared<int>(b.root);
        for (int k = 0; k < 12; ++k)
            s.stay(noteName(k, {0, scales::kMajor}).replace(juce::String::fromUTF8("♯"), "#"), [root, k] { return *root == k; }, [this, root, k] {
                *root = k;
                each([&](Block& x) { x.root = k; });
            });
        const auto put = [&](const char* name, std::vector<int> notes) {
            s.radio(name, b.notes == notes, [this, root, notes] {
                each([&](Block& x) {
                    x.root = *root;
                    x.notes = notes;
                    x.turn = 0;
                });
            });
        };
        s.column().header("Acordes comuns");
        for (const auto& c : scales::kChordStamps) {
            std::vector<int> notes;
            for (const int n : c.notes)
                if (n >= 0) notes.push_back(n);
            put(c.name, notes);
        }
        s.header("Avançados");
        const int total = static_cast<int>(std::size(scales::kAdvancedChords));
        for (int i = 0; i < total; ++i) {
            if (i == total / 2) s.column();
            for (int k = 0; k < zest::kArpChordCount; ++k) {
                const auto& a = zest::kArpChords[k];
                if (a.group % 10 == 2 || utf8(a.name) != utf8(scales::kAdvancedChords[i])) continue;
                put(a.name, {a.notes, a.notes + a.size});
                break;
            }
        }
    }
    void typeChord(int index) {
        askName("Nome do acorde", nameOf(song_.blocks[static_cast<size_t>(index)], song_.key, strip_.relative), [this](const juce::String& text) {
            if (const auto chord = parse(text, song_.key)) each([&](Block& b) { rename(b, *chord); });
            else ask::notice(utf8("Nome do acorde"), i18n::tr(utf8("Este nome não é de um acorde: ")) + text, this);
        });
    }
    void askName(const char* caption, const juce::String& now, std::function<void(const juce::String&)> done) {
        if (roll_.services().names == nullptr) return;
        const auto spot = roll_.services().names->getParentComponent() != nullptr ? roll_.services().names->getParentComponent()->getMouseXYRelative() : juce::Point<int>();
        roll_.services().names->open(spot, now, i18n::tr(utf8(caption)), {}, [safe = juce::Component::SafePointer<ChordWindow>(this), done = std::move(done)](const juce::String& name, juce::Colour) {
            if (safe != nullptr && name.isNotEmpty()) done(name);
        });
    }
    void passing(int index) {
        maker().passing(index);
        strip_.picked = {index};
        changed();
    }
    /** As notas de antes que caem nestes acordes vão para a nota do acorde mais perto. */
    void snapOld() {
        Song only = song_;
        only.main = only.bass = false;
        only.others = Others::Snap;
        const auto which = targets();
        std::vector<Block> some;
        for (const int i : which) some.push_back(song_.blocks[static_cast<size_t>(i)]);
        for (auto& b : some) b.link = Link::None;
        only.blocks = some;
        before_ = render(only, before_, place_);
        changed();
    }
    /** As notas geradas viram notas comuns, e o acorde deixa de tocar. */
    void unlink() {
        std::vector<int> owner;
        const auto notes = render(song_, before_, place_, &owner);
        for (const int i : targets()) {
            auto& b = song_.blocks[static_cast<size_t>(i)];
            if (b.link == Link::None) {
                for (size_t n = 0; n < notes.size(); ++n)
                    if (owner[n] == i) before_.push_back(notes[n]);
                b.main = b.bass = false;
            }
            b.link = Link::None;
        }
        changed();
    }

    // ---------------- a montagem ----------------
    NumberBox& count(Area area, int low, int high, const char* hint, std::function<int()> get, std::function<void(int)> set, std::vector<juce::Component*>* page = nullptr) {
        auto& n = own<NumberBox>(NumberBox::Style::Light);
        n.setRange(low, high);
        n.setThin();
        n.hint = [&n, hint] { return i18n::tr(utf8(hint)) + ": " + juce::String(n.value()); };
        n.onChange = [set = std::move(set)](int v) { set(v); };
        onSync([&n, get = std::move(get)] { n.set(get()); });
        place(n, area, page);
        return n;
    }
    template <typename T>
    void place(T& part, Area area, std::vector<juce::Component*>* page) {
        put(nullptr, part, area);
        if (page != nullptr) page->push_back(&part);
    }
    juce::TextButton& button(Area area, const char* icon, const char* hint, float size, std::function<void()> act, std::vector<juce::Component*>* page, std::function<bool()> works = {}) {
        auto& b = own<juce::TextButton>();
        parts::prepareButton(b, "", icon, hint, size);
        b.onClick = std::move(act);
        if (works) onSync([&b, works = std::move(works)] { b.setEnabled(works()); });
        place(b, area, page);
        return b;
    }
    parts::ListField& choice(Area area, const char* hint, std::function<juce::String()> text, std::function<void(MenuBuilder&)> fill, bool plain, std::vector<juce::Component*>* page) {
        auto& f = own<parts::ListField>(hint);
        f.fill = std::move(fill);
        f.plain = plain;
        onSync([&f, text = std::move(text)] { f.setText(text()); });
        place(f, area, page);
        return f;
    }
    FineSlider& knob(Spot at, const char* hint, float& value, bool middle, std::vector<juce::Component*>* page, std::function<void()> also = {}) {
        auto v = percent(value);
        v.set = [this, &value, also = std::move(also)](double x) {
            value = static_cast<float>(x);
            if (also) also();
            touched();
        };
        auto& s = dial(nullptr, at, 30, kOrange, hint, v);
        if (middle) s.getProperties().set("middle", true);
        if (page != nullptr) page->push_back(&s);
        return s;
    }
    void touched() {
        dirty_ = true;
        settled_ = juce::Time::getMillisecondCounter() + 600;
        sync();
    }

    void build() {
        parts::prepareButton(play_, "", "play", "Tocar / parar (Espaço)", 13);
        play_.getProperties().set("dark", "light");
        play_.onClick = [this] { pressPlay(); };
        put(nullptr, play_, {18, 69, 54, 29});
        auto& solo = own<parts::Lamp>("Solo¦acordes", "Tocar só as notas da progressão");
        solo.onClick = [this] {
            solo_ = !solo_;
            sync();
            update();
        };
        onSync([this, &solo] { solo.set(solo_); });
        solo.place(93, 83);
        put(nullptr, solo, solo.getBounds());

        parts::prepareButton(wrench_, "", "wrench", "Opções de gerar", 15);
        wrench_.onClick = [this] { wrenchMenu(); };
        put(nullptr, wrench_, {276, 54, 24, 24});
        generate_.onClick = [this] { generate(); };
        put(nullptr, generate_, {308, 52, 96, 28});
        const auto mode = [&](int x, const char* icon, const char* hint, progression::Mode which) {
            auto& s = own<Sign>(icon, hint, 0xffff9a35, icon[0] == 'a' ? 14.0f : 13.0f);
            s.onClick = [this, which] {
                song_.mode = which;
                touched();
            };
            onSync([this, &s, which] {
                s.set(song_.mode == which);
                if (which == progression::Mode::Analyse) s.setEnabled(hasNotes());
            });
            put(nullptr, s, Area(22, 22).withCentre({x, 66}));
        };
        mode(420, "again", "Refazer os acordes que não estão trancados", progression::Mode::Rework);
        mode(444, "dice", "Começar do zero", progression::Mode::Fresh);
        mode(467, "zoom", "Analisar as notas do piano roll e achar os acordes delas", progression::Mode::Analyse);

        auto& daring = own<FineSlider>();
        prepareSlider(daring);
        daring.setSliderStyle(juce::Slider::LinearHorizontal);
        daring.getProperties().set("glass", 0);
        daring.getProperties().set("middle", true);
        auto value = percent(song_.taste.daring);
        value.text = [](double x) { return juce::String(juce::roundToInt(x * 200 - 100)) + "%"; };
        value.set = [this](double x) {
            song_.taste.setDaring(static_cast<float>(x));
            touched();
        };
        bind(daring, "Do comum ao ousado", value);
        put(nullptr, daring, {259, 104, 194, 33});

        count({637, 47, 34, 22}, 1, 64, "Quantidade de acordes", [this] { return count(); }, [this](int n) {
            maker().setCount(n);
            changed();
        });
        count({637, 75, 34, 22}, 1, 9, "Oitava dos acordes", [this] { return song_.octave; }, [this](int n) {
            const int by = n - std::exchange(song_.octave, n);
            if (song_.moveOctave)
                for (auto& b : song_.blocks) b.octave += by;
            changed();
        });
        const auto follow = [&](int y, const char* icon, const char* hint, bool Song::* what) {
            auto& s = own<Sign>(icon, hint, 0xff97dfa6, 14.0f);
            s.onClick = [this, what] {
                song_.*what = !(song_.*what);
                touched();
            };
            onSync([this, &s, what] { s.set(song_.*what); });
            put(nullptr, s, Area(20, 20).withCentre({685, y}));
        };
        follow(86, "tall", "Mudar a oitava também dos acordes que já existem", &Song::moveOctave);
        follow(115, "wide", "Mudar o tamanho também dos acordes que já existem", &Song::stretch);
        choice({620, 103, 52, 23}, "Tamanho de um acorde", [this] { return utf8(kShortLengths[lengthIndex(song_.length)]); }, [this](MenuBuilder& m) {
            for (int i = 0; i < 4; ++i) m.radio(kLengthNames[i], lengthIndex(song_.length) == i, [this, i] { setLength(lengthOf(i)); });
        }, false, nullptr);

        put(nullptr, strip_, {6, 140, 700, ChordStrip::kRuler + ChordStrip::kBlocks + ChordStrip::kBar});
        strip_.onChanged = [this](bool done) { changed(done); };
        strip_.onPicked = [this] { pickedChanged(); };
        strip_.fillChord = [this](MenuBuilder& m, int i) { chordMenu(m, i); };
        strip_.fillScale = [this](MenuBuilder& m) { scaleMenu(m); };
        strip_.onAlternatives = [this](int i) { showAlternatives(i); };
        strip_.onAgain = [this](int i) {
            maker().again(i);
            changed();
        };
        strip_.onHear = [this](int i) { hear(i); };
        strip_.onPassing = [this](int i) { passing(i); };
        strip_.onTurn = [this](int i, int by) { turn(i, by); };
        strip_.onShift = [this](int i, int by) {
            strip_.picked = {i};
            shift(by, false);
        };
        strip_.onNew = [this](float step) { addAt(step); };
        strip_.onSeek = [this](float step) { if (roll_.onSeek) roll_.onSeek(step); };

        const auto sign = [&](int x, const char* icon, const char* hint, std::function<void()> act, std::function<bool()> works) {
            auto& s = own<Sign>(icon, hint, 0xffc8d0d4, 15.0f);
            s.onClick = std::move(act);
            if (works) onSync([&s, works = std::move(works)] { s.setEnabled(works()); });
            put(nullptr, s, Area(22, 22).withCentre({x, 362}));
        };
        sign(20, "zoom", "Mostrar todos os acordes", [this] { strip_.zoomAll(); }, {});
        sign(49, "undo", "Desfazer (Ctrl+Z)", [this] { walk(-1); }, [] { return memory().at > 0; });
        sign(78, "redo", "Refazer (Ctrl+Alt+Z)", [this] { walk(1); }, [] { return memory().at + 1 < memory().past.size(); });
        const auto flip = [&](Choice& c, Area area, bool& now) {
            c.onClick = [this, &now] {
                now = !now;
                sync();
                strip_.repaint();
            };
            onSync([&c, &now] { c.set(now); });
            put(nullptr, c, area);
        };
        flip(own<Choice>("abs¦acordes", "rel¦acordes", "Nomes dos acordes: letras ou graus do tom"), {386, 354, 52, 18}, strip_.relative);
        flip(own<Choice>("anda¦acordes", "troca¦acordes", "Arrastar um acorde: anda e empurra os outros, ou troca de lugar"), {533, 354, 52, 18}, strip_.swapping);
        choice({638, 352, 64, 22}, "Encaixe dos acordes (Backspace)", [this] { return utf8(kSnaps[snapIndex()].first); }, [this](MenuBuilder& m) {
            for (size_t i = 0; i < std::size(kSnaps); ++i)
                m.radio(kSnaps[i].first, snapIndex() == i, [this, i] {
                    strip_.snap = snapSteps(i);
                    sync();
                });
        }, true, nullptr);

        tabs_.onPick = [this](int page) { showPage(page); };
        put(nullptr, tabs_, {6, 380, 700, 30});
        buildPresets();
        buildPerformance();
        buildAdvanced();
        showPage(page_);
        addChildComponent(alts_);
        alts_.onAgain = [this] { showAlternatives(altFor_); };
        alts_.onPick = [this](const Block& chord, bool only) {
            if (only) return hear(chord);
            if (!juce::isPositiveAndBelow(altFor_, count())) return;
            song_.blocks[static_cast<size_t>(altFor_)] = chord;
            alts_.setVisible(false);
            changed();
        };
        alts_.setTopLeftPosition(7, 326);
    }
    void setLength(float steps) {
        const float times = steps / song_.length;
        song_.length = steps;
        if (song_.stretch)
            for (auto& b : song_.blocks) b.start *= times, b.length *= times;
        changed();
    }

    static constexpr std::pair<const char*, float> kSnaps[] = {{"nenhum¦acordes", 0.0f}, {"1/2 passo", 0.5f}, {"passo", 1.0f}, {"1/3 tempo", -3.0f}, {"1/2 tempo", -2.0f}, {"tempo¦acordes", -1.0f}, {"compasso¦acordes", -100.0f}};
    float snapSteps(size_t i) const {
        const float v = kSnaps[i].second;
        return v >= 0 ? v : v < -50 ? place_.bar : place_.beat / -v;
    }
    size_t snapIndex() const {
        for (size_t i = 0; i < std::size(kSnaps); ++i)
            if (std::abs(snapSteps(i) - strip_.snap) < 0.01f) return i;
        return 5;
    }
    void flipSnap() {
        if (strip_.snap > 0) lastSnap_ = std::exchange(strip_.snap, 0.0f);
        else strip_.snap = lastSnap_;
        sync();
    }
    void pickedChanged() {
        if (learning_ && !strip_.picked.empty()) strip_.learning = *strip_.picked.begin();
        // a aba de execução mostra o acorde escolhido
        if (strip_.picked.size() == 1) {
            const auto& g = song_.blocks[static_cast<size_t>(*strip_.picked.begin())].groove;
            if (g.on()) song_.groove = g;
        }
        alts_.setVisible(false);
        sync();
        strip_.repaint();
        repaint();
    }
    void showPage(int page) {
        page_ = page;
        tabs_.chosen = page;
        tabs_.repaint();
        for (int i = 0; i < 3; ++i)
            for (auto* c : pages_[i]) c->setVisible(i == page);
        repaint();
    }

    // ---------------- modelos ----------------
    void buildPresets() {
        auto* page = &pages_[0];
        const Shelf songs("acordes.progressoes"), rhythms("acordes.ritmos");
        button({18, 429, 25, 23}, "dice", "Uma progressão sorteada da lista", 13, [this] {
            const auto& p = kPresets[static_cast<size_t>(dice_.nextInt(static_cast<int>(kPresets.size())))];
            takePreset(p.name, utf8(p.name), p.minor);
        }, page);
        choice({45, 429, 234, 23}, "Modelo da progressão", [this] { return progression_.isEmpty() ? utf8("Nenhuma") : i18n::tr(progression_); }, [this, songs](MenuBuilder& m) {
            m.radio("Nenhuma", progression_.isEmpty(), [this] {
                progression_ = {};
                sync();
            });
            for (const auto& v : songs.all()) {
                const auto name = v["nome"].toString();
                m.radio(name, progression_ == name, [this, name, v] { takePreset(name, v["valor"].toString(), {}); });
            }
            for (const bool minor : {false, true}) {
                m.column().header(minor ? "Menor" : "Maior");
                for (const auto& p : kPresets)
                    if (p.minor == minor) m.radio(p.name, progression_ == utf8(p.name), [this, &p] { takePreset(p.name, utf8(p.name), p.minor); });
            }
        }, true, page);
        button({281, 429, 25, 23}, "save", "Guardar a progressão como modelo", 14, [this, songs] {
            askName("Nome do modelo de progressão", {}, [this, songs](const juce::String& name) {
                songs.save(name, line(true));
                progression_ = name;
                sync();
            });
        }, page);
        button({308, 429, 25, 23}, "close", "Excluir este modelo", 13, [this, songs] {
            songs.erase(progression_);
            progression_ = {};
            sync();
        }, page, [this, songs] { return songs.has(progression_); });

        button({18, 465, 25, 23}, "dice", "Um ritmo novo, sorteado", 13, [this] {
            std::vector<std::pair<float, float>> hits;
            for (float at = 0; at < 3.99f;) {
                const float left = 4 - at, length = juce::jmin(left, juce::jlimit(0.5f, 2.0f, 0.5f * static_cast<float>(1 + dice_.nextInt(4))));
                hits.emplace_back(at, length);
                at += length;
            }
            takeRhythm(utf8("Sorteado"), hits);
        }, page);
        choice({45, 465, 234, 23}, "Ritmo dos acordes", [this] { return rhythm_.isEmpty() ? utf8(kRhythms[0].name) : rhythm_; }, [this, rhythms](MenuBuilder& m) {
            for (const auto& r : kRhythms) m.radio(r.name, rhythm_ == utf8(r.name), [this, &r] { takeRhythm(utf8(r.name), r.hits); });
            const auto own = rhythms.all();
            if (!own.isEmpty()) m.line();
            for (const auto& v : own) {
                const auto name = v["nome"].toString();
                m.radio(name, rhythm_ == name, [this, name, list = v["valor"]] {
                    std::vector<std::pair<float, float>> hits;
                    for (int i = 0; i + 1 < list.size(); i += 2) hits.emplace_back(static_cast<float>(list[i]), static_cast<float>(list[i + 1]));
                    takeRhythm(name, hits);
                });
            }
        }, true, page);
        button({281, 465, 25, 23}, "save", "Guardar o ritmo como modelo", 14, [this, rhythms] {
            askName("Nome do modelo de ritmo", {}, [this, rhythms](const juce::String& name) {
                std::vector<std::pair<float, float>> hits;
                for (const auto& b : song_.blocks)
                    if (b.start < 4 * song_.length - 0.01f) hits.emplace_back(b.start / song_.length, b.length / song_.length);
                rhythms.save(name, pairs(hits));
                rhythm_ = name;
                sync();
            });
        }, page);
        button({308, 465, 25, 23}, "close", "Excluir este modelo", 13, [this, rhythms] {
            rhythms.erase(rhythm_);
            rhythm_ = {};
            sync();
        }, page, [this, rhythms] { return rhythms.has(rhythm_); });

        button({18, 499, 25, 23}, "into", "Pôr aqui a progressão de agora", 14, [this] { typed_.setText(line(strip_.relative), false); }, page);
        for (const int id : {juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId}) typed_.setColour(id, juce::Colours::transparentBlack);
        typed_.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff262c30));
        typed_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffd3d9dd));
        typed_.setFont(theme::font(11.2f));
        typed_.setIndents(4, 4);
        typed_.setTooltip(i18n::tr(utf8("Acordes por nome (C, G, Am, F) ou por grau (I, V, vi, IV); = mantém, . repete e ? sorteia")));
        typed_.onReturnKey = [this] { takeLine(); };
        typed_.onEscapeKey = [this] { grabKeyboardFocus(); };
        place(typed_, {45, 499, 261, 23}, page);
        button({308, 499, 25, 23}, "check", "Usar esta progressão", 12, [this] { takeLine(); }, page);

        const auto light = [&](int x, const char* name, const char* hint, std::function<void()> act, std::function<bool()> now) {
            auto& l = own<parts::Lamp>(name, hint);
            l.onClick = std::move(act);
            onSync([&l, now = std::move(now)] { l.set(now()); });
            l.place(x, 544);
            place(l, l.getBounds(), page);
        };
        light(52, "Aprender pelo MIDI", "O acorde escolhido passa a ser o que você tocar", [this] { setLearning(!learning_); }, [this] { return learning_; });
        light(202, "Ouvir com uma nota", "Do C5 para cima, cada tecla toca um acorde da progressão", [this] {
            single_ = !single_;
            sync();
        }, [this] { return single_; });
    }
    /** A progressão escrita, em letras ou em graus. */
    juce::String line(bool relative) const {
        juce::StringArray names;
        for (const auto& b : song_.blocks) names.add(nameOf(b, song_.key, relative));
        return names.joinIntoString("-");
    }
    void takePreset(const juce::String& name, const juce::String& chords, std::optional<bool> minor) {
        auto m = maker();
        usePreset(song_, chords, minor, m);
        progression_ = name;
        changed();
    }
    void takePreset(const char* name, const juce::String& chords, std::optional<bool> minor) { takePreset(utf8(name), chords, minor); }
    void takeRhythm(const juce::String& name, const std::vector<std::pair<float, float>>& hits) {
        auto m = maker();
        useRhythm(song_, hits, m);
        rhythm_ = name;
        changed();
    }
    void takeLine() {
        juce::String wrong;
        const auto words = readLine(typed_.getText(), song_.key, &wrong);
        if (words.empty()) {
            if (wrong.isNotEmpty()) ask::notice(utf8("Digite uma progressão"), i18n::tr(utf8("Este nome não é de um acorde: ")) + wrong, this);
            return;
        }
        const auto chosen = strip_.picked.empty() ? std::vector<int>{} : targets();
        const auto where = [&](size_t i) { return i < chosen.size() ? chosen[i] : (chosen.empty() ? 0 : chosen.back() + 1 - static_cast<int>(chosen.size())) + static_cast<int>(i); };
        const int last = where(words.size() - 1);
        if (last >= count()) maker().setCount(last + 1);
        std::vector<int> before = !chosen.empty() && chosen.front() > 0 ? keysOf(song_.blocks[static_cast<size_t>(chosen.front() - 1)]) : std::vector<int>{};
        std::optional<Named> repeat;
        for (size_t i = 0; i < words.size(); ++i) {
            const int at = where(i);
            auto& b = song_.blocks[static_cast<size_t>(at)];
            const auto& w = words[i];
            if (w.what == Word::Draw) maker().again(at);
            else if (w.what == Word::Chord || (w.what == Word::Repeat && repeat)) {
                if (w.what == Word::Chord) repeat = w.chord;
                rename(b, *repeat);
                settle(b, before);
            }
            before = keysOf(song_.blocks[static_cast<size_t>(at)]);
        }
        progression_ = {};
        changed();
        grabKeyboardFocus();
    }

    // ---------------- execução ----------------
    Shelf patterns() const { return Shelf("acordes.desenhos." + juce::String(kKindKeys[static_cast<size_t>(song_.groove.kind)])); }
    /** O que a aba mostra passa a valer para os acordes escolhidos. */
    void playLike() {
        for (const int i : targets()) song_.blocks[static_cast<size_t>(i)].groove = song_.groove;
        changed();
    }
    void takePattern(const juce::String& name, const juce::String& cells) {
        auto& g = song_.groove;
        pattern_ = name;
        g.shaped = false;
        g.cells = cells;
        if (cells.startsWith("h")) { // humanizar: os seis ajustes
            for (int i = 0; i < kKnobs; ++i) g.knobs[static_cast<size_t>(i)] = static_cast<float>(cells[i + 1] - '0') / 9.0f;
            g.shaped = true;
        }
        playLike();
    }
    /** O desenho que o primeiro acorde escolhido toca agora. */
    juce::String heard() const {
        const int at = targets().front();
        const auto& b = song_.blocks[static_cast<size_t>(at)];
        std::vector<int> owner;
        auto notes = render(song_, before_, place_, &owner);
        edit::Notes some;
        const int low = bassOf(b);
        for (size_t i = 0; i < notes.size(); ++i)
            if (owner[i] == at && (song_.groove.kind == Kind::Bass ? notes[i].key <= low + 13 : b.link != Link::None || notes[i].key > low)) some.push_back(notes[i]);
        return learn(b, some, place_.channel, song_.groove.kind, song_.groove.phrase);
    }
    void buildPerformance() {
        auto* page = &pages_[1];
        button({19, 458, 33, 23}, "again", "Outra variação do desenho", 13, [this] {
            ++song_.groove.seed;
            song_.groove.shaped = true;
            playLike();
        }, page);
        button({53, 458, 33, 23}, "copies", "Copiar a execução do acorde escolhido", 15, [this] {
            auto g = song_.blocks[static_cast<size_t>(targets().front())].groove;
            if (!g.on() || g.shaped) {
                g = song_.groove;
                g.cells = heard();
                g.shaped = false;
            }
            memory().groove = g;
            sync();
        }, page);
        button({87, 458, 33, 23}, "clipboard", "Colar a execução nos acordes escolhidos", 15, [this] {
            song_.groove = *memory().groove;
            pattern_ = {};
            playLike();
        }, page, [] { return memory().groove.has_value(); });
        button({122, 458, 33, 23}, "save", "Guardar o desenho como modelo", 14, [this] {
            askName("Nome do modelo de desenho", {}, [this](const juce::String& name) {
                juce::String cells = song_.groove.cells;
                if (song_.groove.kind == Kind::Humanize) {
                    cells = "h";
                    for (const float k : song_.groove.knobs) cells << juce::roundToInt(k * 9);
                } else if (cells.isEmpty() || song_.groove.shaped) {
                    cells = heard();
                }
                patterns().save(name, cells);
                pattern_ = name;
                sync();
            });
        }, page);
        choice({19, 495, 160, 23}, "Desenho da execução", [this] {
            const auto& g = song_.groove;
            if (pattern_.isNotEmpty() && g.on()) return pattern_;
            for (const auto& p : patternsOf(g.kind))
                if (g.cells == p.cells) return utf8(p.name);
            return utf8(g.on() ? "Atual¦acordes" : "Nenhum¦acordes");
        }, [this](MenuBuilder& m) {
            const auto& g = song_.groove;
            m.radio("Nenhum¦acordes", !g.on(), [this] { takePattern({}, {}); });
            m.radio("Atual¦acordes", false, [this] { takePattern(utf8("Atual¦acordes"), heard()); }, g.kind != Kind::Humanize);
            m.header(utf8("De fábrica¦acordes"));
            for (const auto& p : patternsOf(g.kind)) m.radio(p.name, g.on() && g.cells == p.cells, [this, &p] { takePattern(utf8(p.name), p.cells); });
            const auto own = patterns().all();
            if (own.isEmpty()) return;
            m.header(utf8("Seus¦acordes"));
            for (const auto& v : own) {
                const auto name = v["nome"].toString();
                m.radio(name, pattern_ == name, [this, name, cells = v["valor"].toString()] { takePattern(name, cells); });
            }
        }, true, page);
        button({181, 495, 25, 23}, "close", "Excluir este modelo", 13, [this] {
            patterns().erase(pattern_);
            pattern_ = {};
            sync();
        }, page, [this] { return patterns().has(pattern_); });
        choice({238, 477, 73, 23}, "Como os acordes são tocados", [this] { return utf8(kKindNames[static_cast<size_t>(song_.groove.kind)]); }, [this](MenuBuilder& m) {
            for (int i = 0; i < kKinds; ++i)
                m.radio(kKindNames[i], static_cast<int>(song_.groove.kind) == i, [this, i] {
                    auto& g = song_.groove;
                    const bool was = g.on();
                    g.kind = static_cast<Kind>(i);
                    g.knobs = usualKnobs(g.kind);
                    g.cells = {};
                    g.shaped = false;
                    pattern_ = {};
                    if (was) return playLike();
                    sync();
                    repaint();
                });
        }, true, page);
        for (int i = 0; i < kKnobs; ++i) {
            auto& k = knob({i % 2 == 0 ? 339 : 469, 451 + i / 2 * 37}, "", song_.groove.knobs[static_cast<size_t>(i)], true, page, [this] {
                song_.groove.shaped = true;
                for (const int b : targets()) song_.blocks[static_cast<size_t>(b)].groove = song_.groove;
            });
            k.hint = [this, &k, i] { return i18n::tr(utf8(kKnobNames[static_cast<size_t>(song_.groove.kind)][i])) + ": " + juce::String(juce::roundToInt(k.getValue() * 100)) + "%"; };
        }
        choice({606, 451, 56, 23}, "Tamanho da frase", [this] { return utf8(kShortLengths[lengthIndex(song_.groove.phrase)]); }, [this](MenuBuilder& m) {
            for (int i = 0; i < 4; ++i)
                m.radio(kLengthNames[i], lengthIndex(song_.groove.phrase) == i, [this, i] {
                    song_.groove.phrase = lengthOf(i);
                    if (song_.groove.on()) return playLike();
                    touched();
                });
        }, false, page);
    }

    // ---------------- avançado ----------------
    void buildAdvanced() {
        auto* page = &pages_[2];
        auto& t = song_.taste;
        auto& fixed = own<parts::Lamp>("Repetir o sorteio", "Gerar de novo dá sempre o mesmo resultado");
        fixed.onClick = [this, &t] {
            t.fixed = !t.fixed;
            touched();
        };
        onSync([&fixed, &t] { fixed.set(t.fixed); });
        fixed.place(30, 449);
        place(fixed, fixed.getBounds(), page);
        auto& way = own<Choice>("trocar¦notas", "somar¦notas", "As notas a mais entram no lugar das do acorde ou junto com elas", true);
        way.onClick = [this, &t] {
            t.add = !t.add;
            touched();
        };
        onSync([&way, &t] { way.set(t.add); });
        place(way, {163, 434, 90, 29}, page);
        auto& often = own<FineSlider>();
        prepareSlider(often);
        often.setSliderStyle(juce::Slider::LinearHorizontal);
        often.getProperties().set("glass", 2);
        auto value = percent(t.extend);
        value.set = [this, &t](double x) {
            t.extend = static_cast<float>(x);
            touched();
        };
        bind(often, "Frequência das notas a mais", value);
        place(often, {251, 432, 133, 33}, page);
        count({462, 438, 32, 22}, 0, 4, "Notas a mais em um acorde, no máximo", [&t] { return t.most; }, [this, &t](int n) {
            t.most = n;
            touched();
        }, page);
        knob({33, 497}, "Notas fora do tom", t.outside, false, page);
        knob({224, 497}, "Ousadia do sorteio", t.heat, true, page);
        knob({445, 497}, "Acordes repetidos", t.repeats, false, page);
        knob({33, 538}, "Alcance da análise", t.context, false, page);
        knob({224, 538}, "Tendência a repetir", t.looping, true, page);
        choice({435, 527, 36, 23}, "Quantos acordes tem uma volta", [&t] { return juce::String(t.loop); }, [this, &t](MenuBuilder& m) {
            for (const int n : {1, 2, 4, 8})
                m.radio(juce::String(n), t.loop == n, [this, &t, n] {
                    t.loop = n;
                    touched();
                });
        }, false, page);
    }

    Song song_;
    ChordStrip strip_;
    juce::TextButton play_, wrench_;
    BigButton generate_;
    PageTabs tabs_;
    ChannelPart channel_;
    AltBox alts_;
    juce::TextEditor typed_;
    std::unique_ptr<Welcome> welcome_;
    std::vector<juce::Component*> pages_[3];
    juce::Random dice_;
    juce::String progression_, rhythm_, pattern_;
    std::set<int> heldKeys_, takenKeys_;
    size_t saved_ = 0;
    juce::uint32 settled_ = 0;
    int page_ = 0, altFor_ = 0;
    float lastSnap_ = 4;
    bool solo_ = false, single_ = false, learning_ = false, dirty_ = false, playing_ = false, keyed_ = false;
};

} // namespace

std::unique_ptr<Dialog> makeChordWindow(PianoRoll& roll) { return std::make_unique<ChordWindow>(roll); }
