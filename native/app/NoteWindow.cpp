#include "ColourGrid.hpp"
#include "ToolWindow.hpp"

using theme::utf8;

namespace {

/** O canto do quadro Níveis, na cor da nota. */
class ColourTab final : public juce::Component, public juce::TooltipClient {
public:
    ColourTab() { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    int colour = 0;
    void paint(juce::Graphics& g) override {
        const float w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
        juce::Path open; // o lado de cima e o da esquerda; os outros dois encostam na moldura do quadro
        open.startNewSubPath(1, h);
        open.lineTo(1, h - 4.8f);
        open.lineTo(14, 3.2f);
        open.quadraticTo(15.6f, 1, 19.5f, 1);
        open.lineTo(w, 1);
        auto p = open;
        p.lineTo(w, h);
        p.closeSubPath();
        const auto ink = noteColours::get(colour);
        const auto lift = [&](int by) {
            const auto to = [by](juce::uint8 c) { return static_cast<juce::uint8>(juce::jlimit(0, 255, c + by)); };
            return juce::Colour(to(ink.getRed()), to(ink.getGreen()), to(ink.getBlue()));
        };
        g.setColour(juce::Colour(0xff2d363c));
        g.strokePath(open, juce::PathStrokeType(2.0f));
        g.setColour(lift(isMouseOver() ? 0 : -14));
        g.fillPath(p);
        g.saveState();
        g.reduceClipRegion(p);
        g.setColour(lift(24));
        g.strokePath(p, juce::PathStrokeType(2.0f));
        g.restoreState();
    }
    void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr("Grupo de cor / canal MIDI") + " " + juce::String(colour + 1); }
};

/** O triângulo do slide ou a curva do portamento. */
class Sign final : public juce::Component {
public:
    explicit Sign(bool slide) : slide_(slide) { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics& g) override {
        g.setColour(juce::Colour(0xffcbd1d5));
        juce::Path p;
        if (slide_) {
            p.addQuadrilateral(0, 10, 8.1f, 1, 10, 1, 10, 10);
            g.fillPath(p);
            return;
        }
        p.startNewSubPath(0, 9);
        p.lineTo(2.6f, 9);
        p.quadraticTo(4, 9, 4.5f, 7.2f);
        p.lineTo(6.5f, 3.8f);
        p.quadraticTo(7, 2, 8.4f, 2);
        p.lineTo(11, 2);
        g.strokePath(p, juce::PathStrokeType(2.1f));
    }

private:
    bool slide_;
};

/** As propriedades de uma nota ou, com várias escolhidas, quanto mudar os níveis de todas. */
class NoteWindow final : public ToolWindow {
public:
    NoteWindow(PianoRoll& roll, int note, bool many)
        : ToolWindow(roll, many ? "Propriedades das notas escolhidas" : "Propriedades da nota -", 297, many ? 152 : 295), note_(static_cast<size_t>(note)), many_(many) {
        restore();
        auto& s = many ? section("Mudança dos níveis", Head::Name, 28, 109) : section("Níveis", Head::Name, 28, 141, true);
        static constexpr int kAt[] = {37, 71, 105, 143, 177, 219};
        static constexpr const char* kHints[] = {"Pan da nota¦knob", "Força da nota", "Soltura da nota", "Corte do filtro da nota", "Ressonância do filtro da nota", "Afinação fina da nota"};
        const int y = many ? 75 : 72;
        for (int i = 0; i < tools::kLevels; ++i) {
            const bool sides = i != tools::Velocity && i != tools::Release;
            auto& k = dial(s, {kAt[i], y}, kSmall, kLevelInks[i], kHints[i], levelValue(i, sides), sides || many);
            if (!many) k.getProperties().remove("tick");
            if (many && !sides) k.getProperties().remove("middle"); // o arco conta desde embaixo
            k.getProperties().set("wheel", i == tools::Fine ? 6 / 240.0 : 6 / 128.0);
            k.setDoubleClickReturnValue(true, many ? (sides ? 0 : 1) : sides ? 0.0 : static_cast<double>(tools::usualLevel(i)));
        }
        Value repeat{[this] { return static_cast<double>(repeatIndex(now_.repeat)); }, [this](double v) {
                         now_.repeat = kRepeats[juce::roundToInt(v)].steps;
                         repeats_ = true;
                     }, [](double v) { return utf8(kRepeats[juce::roundToInt(v)].name); }, 0, static_cast<double>(std::size(kRepeats)) - 1, 1};
        dial(s, {261, y}, kSmall, 0xffff8a3c, "Tamanho da repetição", repeat).setDoubleClickReturnValue(true, 0);
        if (!many) {
            lamp(&s, {32, 124}, "", now_.slide, false, "Slide");
            put(&s, slide_, {43, 119, 11, 10});
            lamp(&s, {76, 124}, "", now_.porta, false, "Portamento");
            put(&s, porta_, {87, 119, 12, 10});
            s.label("Cor", 237, 124);
            put(&s, colour_, {253, 107, 36, 34});
            colour_.onClick = [this] { showColours(); };
            onSync([this] {
                colour_.colour = now_.colour;
                colour_.repaint();
            });
            auto& t = section("Tempo", Head::Name, 148, 252, true);
            t.label("Início da nota", 67, 189);
            t.label("Duração¦nota", 67, 224);
            put(&t, start_, {73, 177, 105, 25});
            put(&t, length_, {73, 212, 105, 25});
            for (auto* box : {&start_, &length_}) box->bar = juce::jmax(24, juce::roundToInt(place_.bar * 24));
            length_.low = 1;
            start_.onChange = [this](int ticks) {
                now_.start = juce::jmin(kMaxSteps - 0.25f, static_cast<float>(ticks) * tools::kTick);
                update();
            };
            length_.onChange = [this](int ticks) {
                now_.length = juce::jmin(static_cast<float>(kMaxSteps), static_cast<float>(ticks) * tools::kTick);
                now_.step = false;
                update();
            };
            onSync([this] {
                start_.set(juce::roundToInt(now_.start * 24));
                length_.set(juce::roundToInt(now_.length * 24));
            });
        }
        begin();
    }
    int centredHeight() const override { return 295; }

private:
    void restore() override {
        now_ = before_[note_];
        shift_ = {0, 1, 1, 0, 0, 0};
        if (many_) now_.repeat = 0;
        repeats_ = false;
    }
    /** Numa nota só, o nível dela; em várias, quanto somar ou, na velocidade e na soltura, por quanto multiplicar. */
    Value levelValue(int which, bool sides) {
        Value v;
        v.low = sides ? -1 : 0;
        v.high = many_ && !sides ? 2 : 1;
        if (many_) {
            auto& shift = shift_[static_cast<size_t>(which)];
            v.get = [&shift] { return shift; };
            v.set = [&shift](double x) { shift = static_cast<float>(x); };
        } else if (sides) {
            v.get = [this, which] { return tools::levelOf(now_, which) * 2 - 1; };
            v.set = [this, which](double x) { tools::setLevel(now_, which, static_cast<float>(x + 1) / 2); };
        } else {
            v.get = [this, which] { return tools::levelOf(now_, which); };
            v.set = [this, which](double x) { tools::setLevel(now_, which, static_cast<float>(x)); };
        }
        v.text = [](double x) { return juce::String(juce::roundToInt(x * 100)) + "%"; };
        if (which == tools::Pan) v.text = sideText;
        if (which == tools::Fine) v.text = [](double x) { return centsText(static_cast<float>(x) * zest::kMostFine); };
        return v;
    }
    edit::Selection work(edit::Notes& notes) override {
        if (!many_) {
            notes[note_] = now_;
            setTitle(utf8("Propriedades da nota -"), (now_.slide ? i18n::tr(utf8("Slide até")) + " " : juce::String()) + noteName(now_.key));
            return chosen_;
        }
        for (const size_t i : chosen_) {
            auto& n = notes[i];
            for (int k = 0; k < tools::kLevels; ++k) {
                const float shift = shift_[static_cast<size_t>(k)], level = tools::levelOf(n, k);
                tools::setLevel(n, k, k == tools::Velocity || k == tools::Release ? level * shift : level + shift / 2);
            }
            if (repeats_) n.repeat = now_.repeat;
        }
        return chosen_;
    }
    void showColours() {
        auto grid = std::make_unique<ColourGrid>();
        grid->now = now_.colour;
        grid->choose = [safe = juce::Component::SafePointer<NoteWindow>(this)](int colour) {
            if (safe == nullptr) return;
            safe->now_.colour = colour;
            safe->sync();
            safe->update();
        };
        grid->change = grid->choose;
        MenuBuilder m;
        m.menu.addCustomItem(1, std::move(grid));
        m.showUnder(colour_, colour_.getLocalBounds());
    }

    size_t note_;
    bool many_, repeats_ = false;
    zest::Note now_;
    tools::Levels shift_{};
    Sign slide_{true}, porta_{false};
    ColourTab colour_;
    parts::TimeBox start_{"Início da nota", true}, length_{"Duração¦nota", false};
};

/** O compasso dali para a frente. */
class SignatureWindow final : public Dialog {
public:
    SignatureWindow(zest::Meter now, std::function<void(zest::Meter)> done) : Dialog(utf8("Mudança de compasso")), meter_(now), done_(std::move(done)) {
        setDark();
        setSize(156, 143);
        addAndMakeVisible(group_);
        group_.label("Numerador", 84, 50);
        group_.label("Denominador", 84, 78);
        std::vector<int> above;
        for (int i = 1; i <= 16; ++i) above.push_back(i);
        field(over_, {90, 39, 48, 23}, above, meter_.numerator);
        field(under_, {90, 67, 48, 23}, {2, 4, 8, 16}, meter_.denominator);
        parts::prepareButton(accept_, "Aceitar", "", "");
        accept_.getProperties().set("dark", "light");
        accept_.setBounds(89, 107, 60, 29);
        accept_.onClick = [this] {
            if (done_) done_(meter_);
            dismiss();
        };
        addAndMakeVisible(accept_);
        onEnter = [this] { accept_.onClick(); };
    }

private:
    void field(parts::ListField& f, juce::Rectangle<int> area, std::vector<int> choices, int& value) {
        f.setText(juce::String(value));
        f.fill = [&f, &value, choices = std::move(choices)](MenuBuilder& m) {
            for (const int n : choices)
                m.radio(juce::String(n), n == value, [&f, &value, n] {
                    value = n;
                    f.setText(juce::String(n));
                });
        };
        group_.add(f, area);
    }
    zest::Meter meter_;
    std::function<void(zest::Meter)> done_;
    parts::Section group_{"", parts::Section::Head::None, {7, 28, 142, 73}};
    parts::ListField over_{"Numerador"}, under_{"Denominador"};
    juce::TextButton accept_;
};

} // namespace

std::unique_ptr<Dialog> makeNoteWindow(PianoRoll& roll, int note) {
    const auto& chosen = roll.selection();
    const bool many = chosen.size() > 1 && std::find(chosen.begin(), chosen.end(), static_cast<size_t>(note)) != chosen.end();
    return std::make_unique<NoteWindow>(roll, note, many);
}
std::unique_ptr<Dialog> makeSignatureWindow(zest::Meter now, std::function<void(zest::Meter)> done) { return std::make_unique<SignatureWindow>(now, std::move(done)); }
