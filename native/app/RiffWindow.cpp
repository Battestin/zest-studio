// A máquina de riffs: parte de uma nota só (ou das que já existem) e a passa por oito ferramentas, uma depois da outra.
// Cada passo pode ser desligado, sorteado e ajustado; as notas do piano roll são sempre a prévia do resultado.
#include "ToolWindow.hpp"

using theme::utf8;

namespace {

constexpr int kSteps = 8;
struct Step {
    const char *name, *text;
    float left, tip; // a aba dele, em pontos da janela
};
constexpr Step kStep[kSteps] = {{"Base¦riff", "Cria a progressão", 7, 40.7f},       {"Acorde¦riff", "Transforma em acordes", 40, 88}, {"Arp", "Toca em arpejo", 87, 121},
                                {"Virar¦riff", "Vira / espelha", 120, 169},         {"Níveis", "Humaniza os níveis das notas", 168, 216}, {"Art¦riff", "Dá a articulação", 215, 248},
                                {"Ritmo¦riff", "Põe o balanço", 247, 301},          {"Tom¦riff", "Limita e transpõe", 300, 327}};

void shade(juce::Graphics& g, const juce::Path& p, juce::Rectangle<float> r, juce::uint32 top, juce::uint32 bottom, float lift = 0) {
    const auto up = [lift](juce::uint32 c) { return lift >= 0 ? juce::Colour(c).brighter(lift) : juce::Colour(c).darker(-lift); };
    g.setGradientFill({up(top), 0, r.getY(), up(bottom), 0, r.getBottom(), false});
    g.fillPath(p);
}

/** Os passos em fila: setas encaixadas uma na outra. */
class StepTabs final : public juce::Component, public juce::TooltipClient {
public:
    StepTabs() { setWantsKeyboardFocus(false); }
    std::function<void(int)> onPick;
    /** `used`: os que valem agora; os outros ficam fracos. */
    void set(int chosen, const std::array<bool, kSteps>& used) {
        chosen_ = chosen;
        used_ = used;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        for (int i = 0; i < kSteps; ++i) {
            const bool on = i == chosen_;
            const float alpha = used_[static_cast<size_t>(i)] ? 1.0f : 0.4f;
            if (alpha < 1) g.beginTransparencyLayer(alpha);
            const auto r = getLocalBounds().toFloat();
            g.setColour(juce::Colour(on ? 0xff3a4349 : 0xff212a2f));
            g.fillPath(shape(i, 0));
            shade(g, shape(i, 1), r.reduced(1), on ? 0xff279667 : 0xff373d41, on ? 0xff239162 : 0xff2e3438);
            shade(g, shape(i, 2), r.reduced(2), on ? 0xff4cbb8c : 0xff31373b, on ? 0xff329e70 : 0xff2b3135);
            g.setColour(juce::Colour(on ? 0xff03592a : 0xffbdc3c7));
            g.setFont(parts::labelFont());
            const auto area = spanOf(i);
            theme::drawText(g, i18n::tr(utf8(kStep[i].name)), juce::Rectangle<float>(area.getStart() - 8, 0, area.getLength() + 16, r.getHeight() - 2), juce::Justification::centred, false);
            if (alpha < 1) g.endTransparencyLayer();
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int i = at(e.position);
        if (i >= 0 && onPick) onPick(i);
    }
    juce::String getTooltip() override {
        const int i = at(getMouseXYRelative().toFloat());
        return i < 0 ? juce::String() : i18n::tr(utf8(kStep[i].text));
    }

private:
    juce::Range<float> spanOf(int i) const { return {kStep[i].left - static_cast<float>(getX()), kStep[i].tip - static_cast<float>(getX())}; }
    juce::Path shape(int i, float in) const {
        constexpr float kNotch = 5, kTip = 10.7f;
        const auto span = spanOf(i);
        const float top = in, bottom = static_cast<float>(getHeight()) - in, middle = static_cast<float>(getHeight()) / 2;
        const float left = span.getStart() + in, right = span.getEnd() - in;
        juce::Path p;
        p.startNewSubPath(left, top);
        if (i + 1 < kSteps) {
            p.lineTo(right - kTip + in * 0.4f, top);
            p.lineTo(right - in * 0.2f, middle);
            p.lineTo(right - kTip + in * 0.4f, bottom);
        } else {
            p.lineTo(right, top);
            p.lineTo(right, bottom);
        }
        p.lineTo(left, bottom);
        if (i > 0) p.lineTo(left + kNotch, middle);
        p.closeSubPath();
        return p.createPathWithRoundedCorners(1.5f);
    }
    int at(juce::Point<float> p) const {
        for (int i = 0; i < kSteps; ++i)
            if (shape(i, 0).contains(p)) return i;
        return -1;
    }
    int chosen_ = 0;
    std::array<bool, kSteps> used_{};
};

/** A luz do passo, o número dele e o que ele faz. */
class StepTitle final : public juce::Component, public juce::TooltipClient {
public:
    StepTitle() { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    void set(int step, bool on) {
        step_ = step;
        on_ = on;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const juce::Point<float> c{13, 15};
        const auto disc = [&](float d, juce::uint32 ink) {
            g.setColour(juce::Colour(ink));
            g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
        };
        disc(18, 0xff7f8589);
        disc(15.4f, 0xff56595c);
        disc(14.2f, 0xff0f1112);
        disc(11.6f, on_ ? 0xff18563c : 0xff24282a);
        const auto face = juce::Rectangle<float>(10, 10).withCentre(c);
        g.setGradientFill({juce::Colour(on_ ? 0xff4ca87c : 0xff50575b), 0, face.getY() + 1, juce::Colour(on_ ? 0xffd0e8c5 : 0xff777e82), 0, face.getBottom(), false});
        g.fillEllipse(face);
        juce::Path shine;
        shine.addCentredArc(c.x, c.y, 4.6f, 4.6f, 0, -0.8f, 0.8f, true);
        g.setColour(juce::Colour(on_ ? 0xffe6f2d2 : 0xff838b8f));
        g.strokePath(shine, juce::PathStrokeType(1.1f));

        const auto small = theme::font(12.6f).withHorizontalScale(0.955f), big = theme::font(18.2f).withHorizontalScale(0.93f);
        const auto number = i18n::tr(utf8("Passo¦riff")) + " " + juce::String(step_ + 1) + ".";
        const float x = 25.3f, end = x + juce::GlyphArrangement::getStringWidth(small, number);
        g.setColour(theme::darkInk.brighter(0.15f).withMultipliedAlpha(on_ ? 1.0f : 0.8f));
        write(g, small, number, x, 18.8f);
        g.setColour(juce::Colour(0xffc6cdd1).withAlpha(on_ ? 1.0f : 0.55f));
        write(g, big, i18n::tr(utf8(kStep[step_].text)), juce::jmax(69.4f, end + 7), 20);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.x < 24 && onClick) onClick();
    }
    juce::String getTooltip() override { return getMouseXYRelative().x < 24 ? i18n::tr(utf8("Ligar ou desligar este passo")) : juce::String(); }

private:
    static void write(juce::Graphics& g, const juce::Font& font, const juce::String& text, float x, float baseline) {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText(font, text, x, baseline);
        glyphs.draw(g);
    }
    int step_ = 0;
    bool on_ = true;
};

/** Botão de cantos bem redondos: os dois pequenos do passo e os três do pé. */
class Pill final : public juce::Button {
public:
    Pill(const char* name, const char* hint, bool large) : juce::Button(utf8(name)), large_(large) {
        setTooltip(i18n::tr(utf8(hint)));
        setWantsKeyboardFocus(false);
    }
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        const auto r = getLocalBounds().toFloat();
        const auto shape = [&](float in) {
            juce::Path p;
            p.addRoundedRectangle(r.reduced(in), (large_ ? 15.0f : 11.0f) - in);
            return p;
        };
        const float lift = down ? -0.15f : over ? 0.1f : 0.0f;
        shade(g, shape(0), r, large_ ? 0xff1f282e : 0xff343a3e, large_ ? 0xff1f282e : 0xff2e3437);
        shade(g, shape(1), r.reduced(1), large_ ? 0xff3e4448 : 0xff535c62, large_ ? 0xff2c3236 : 0xff373f45, lift);
        shade(g, shape(2), r.reduced(2), large_ ? 0xff343a3e : 0xff475056, large_ ? 0xff282e32 : 0xff333c42, lift);
        g.setColour(over ? juce::Colours::white : juce::Colour(0xffbdc4c8));
        g.setFont(theme::font(11.2f));
        theme::drawText(g, i18n::tr(getName()), getLocalBounds().withTrimmedBottom(1), juce::Justification::centred, false);
    }

private:
    bool large_;
};

/** "Ajustes finos" e a setinha que esconde ou mostra a página do passo. */
class FoldBar final : public juce::Component {
public:
    FoldBar() { setWantsKeyboardFocus(false); }
    std::function<void()> onClick;
    bool folded = false;
    void paint(juce::Graphics& g) override {
        const bool lit = folded || isMouseOver();
        g.setColour(isMouseOver() ? juce::Colours::white : theme::darkInk.brighter(0.08f));
        g.setFont(theme::font(11.2f));
        theme::drawText(g, i18n::tr("Ajustes finos") + (folded ? "..." : ""), 0, 0, getWidth() - 30, getHeight() - 1, juce::Justification::centredLeft, false);
        const float x = static_cast<float>(getWidth()) - 12, y = static_cast<float>(getHeight()) / 2, way = folded ? 1.0f : -1.0f;
        juce::Path p;
        p.startNewSubPath(x - 6, y - 3 * way);
        p.lineTo(x, y + 3 * way);
        p.lineTo(x + 6, y - 3 * way);
        g.setColour(juce::Colour(lit ? 0xffdfe5e8 : 0xff7b858b));
        g.strokePath(p, juce::PathStrokeType(folded ? 2.0f : 1.3f));
    }
    void mouseDown(const juce::MouseEvent&) override {
        if (onClick) onClick();
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
};

class RiffWindow final : public ToolWindow {
public:
    explicit RiffWindow(PianoRoll& roll) : ToolWindow(roll, "Piano roll - máquina de riffs", 334, 506) {
        if (last_) how_ = *last_;
        reset_.setVisible(false);
        accept_.setVisible(false);
        put(nullptr, tabs_, {7, 30, 320, 33});
        put(nullptr, title_, {7, 70, 320, 29});
        put(nullptr, again_, {7, 100, 57, 25});
        put(nullptr, random_, {66, 100, 57, 25});
        put(nullptr, fold_, {130, 100, 197, 25});
        put(nullptr, sheet_, {7, 131, 320, 281});
        sheet_.setInterceptsMouseClicks(false, true);
        for (int i = 0; i < kSteps; ++i) {
            auto& page = pages_[static_cast<size_t>(i)];
            page = makeRiffPage({roll, [this] { update(); }, i == 1 ? 2 : 1}, i);
            sheet_.addChildComponent(*page);
            page->setTopLeftPosition(-7, -28); // o recheio dela, sem o título
        }
        tabs_.onPick = [this](int step) { go(step); };
        title_.onClick = [this] {
            auto& on = how_.on[static_cast<size_t>(step_)];
            on = !on;
            refresh();
        };
        again_.onClick = [this] {
            pages_[static_cast<size_t>(step_)]->reset();
            refresh();
        };
        random_.onClick = [this] {
            draw([this] { pages_[static_cast<size_t>(step_)]->shuffle(dice_); });
        };
        fold_.onClick = [this] { fold(!fold_.folded); };

        auto& foot = section("", Head::None, {7, 415, 320, 84});
        foot_ = &foot;
        lamp(&foot, {21, 429}, "Ouvir só até este passo", how_.upTo, false, "A prévia vai só até o passo escolhido").onClick = [this] {
            how_.upTo = !how_.upTo;
            refresh();
        };
        lamp(&foot, {181, 429}, "Usar as notas atuais", how_.existing, false, "Passa pelos passos as notas que já existem, em vez de criar outras").onClick = [this] {
            how_.existing = !how_.existing;
            refresh();
        };
        foot.label("Duração¦riff", 51, 471);
        auto& bars = number(&foot, {56, 460}, "Duração do riff, em compassos", 1, juce::jmax(1, static_cast<int>(kMaxSteps / juce::jmax(1.0f, place_.bar))), how_.bars);
        bars.setSize(32, 23);
        onSync([this, &bars] {
            bars.setAlpha(how_.existing ? 0.4f : 1.0f);
            bars.setInterceptsMouseClicks(!how_.existing, false);
        });
        put(&foot, over_, {95, 453, 74, 37});
        put(&foot, throw_, {172, 453, 74, 37});
        put(&foot, keep_, {249, 453, 74, 37});
        over_.onClick = [this] {
            restore();
            refresh();
        };
        throw_.onClick = [this] {
            how_.on.fill(true);
            draw([this] { for (auto& page : pages_) page->shuffle(dice_); });
        };
        keep_.onClick = [this] {
            how_.whole = true; // a prévia podia parar antes do último passo
            update();
            accept_.onClick();
        };
        onEnter = [this] { keep_.onClick(); };
        go(0);
    }

    void layout() override {
        ToolWindow::layout();
        if (foot_ != nullptr) foot_->setTopLeftPosition(foot_->getX(), getHeight() - 91);
    }

private:
    struct Riff {
        std::array<bool, kSteps> on{true, true, true, true, true, true, true, true};
        bool upTo = false, existing = false, whole = false;
        int bars = 4;
    };

    edit::Selection work(edit::Notes& notes) override {
        const bool had = !chosen_.empty();
        auto riff = tools::targets(notes, chosen_, place_.channel);
        if (!how_.existing) { // no lugar das escolhidas ou, sem escolha, de todas
            float from = had ? static_cast<float>(kMaxSteps) : 0.0f;
            for (const size_t i : riff) from = juce::jmin(from, notes[i].start);
            edit::erase(notes, riff);
            riff = tools::seedling(notes, place_, std::floor(from / place_.bar + 0.001f) * place_.bar, static_cast<float>(how_.bars) * place_.bar);
        }
        for (int i = 0; i < kSteps && !riff.empty(); ++i)
            if (counts(i)) riff = pages_[static_cast<size_t>(i)]->pass(notes, std::move(riff));
        silent_ = riff.empty();
        return had ? riff : edit::Selection{};
    }
    /** Sorteia de novo quando não sobra nenhuma nota (um arpejo que só usa vozes que o acorde não tem). */
    void draw(const std::function<void()>& dice) {
        int tries = 0;
        do {
            dice();
            refresh();
        } while (silent_ && ++tries < 20);
    }
    /** Se o passo entra na conta agora. */
    bool counts(int step) const { return how_.on[static_cast<size_t>(step)] && (how_.whole || !how_.upTo || step <= step_); }
    void restore() override {
        how_.on.fill(true);
        for (auto& page : pages_) page->reset();
    }
    void remember() override {
        how_.whole = false;
        last_ = how_;
        for (auto& page : pages_) page->remember();
    }

    void go(int step) {
        step_ = step;
        for (int i = 0; i < kSteps; ++i) pages_[static_cast<size_t>(i)]->setVisible(i == step);
        refresh();
    }
    void refresh() {
        const bool on = how_.on[static_cast<size_t>(step_)];
        std::array<bool, kSteps> used{};
        for (int i = 0; i < kSteps; ++i) used[static_cast<size_t>(i)] = counts(i);
        tabs_.set(step_, used);
        title_.set(step_, on);
        for (auto* part : std::initializer_list<juce::Component*>{&again_, &random_, &fold_, &sheet_}) part->setAlpha(on ? 1.0f : 0.38f);
        again_.setInterceptsMouseClicks(on, false);
        random_.setInterceptsMouseClicks(on, false);
        fold_.setInterceptsMouseClicks(on, false);
        sheet_.setInterceptsMouseClicks(false, on);
        sync();
        update();
    }
    void fold(bool on) {
        fold_.folded = on;
        sheet_.setVisible(!on);
        setSize(getWidth(), on ? 236 : 506);
        fold_.repaint();
    }

    Riff how_;
    bool silent_ = false; // a última prévia ficou sem nota nenhuma
    inline static std::optional<Riff> last_;
    int step_ = 0;
    juce::Random dice_{juce::Time::currentTimeMillis()};
    StepTabs tabs_;
    StepTitle title_;
    Pill again_{"Restaurar¦ferramenta", "Voltar este passo ao padrão", false}, random_{"Sortear¦riff", "Sortear este passo", false};
    FoldBar fold_;
    juce::Component sheet_;
    std::array<std::unique_ptr<ToolWindow>, kSteps> pages_;
    parts::Section* foot_ = nullptr;
    Pill over_{"Recomeçar", "Voltar todos os passos ao padrão", true}, throw_{"Sortear tudo", "Sortear todos os passos", true}, keep_{"Aceitar", "Ficar com este riff", true};
};

} // namespace

std::unique_ptr<Dialog> makeRiffWindow(PianoRoll& roll) { return std::make_unique<RiffWindow>(roll); }
