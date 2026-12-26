// Peças das janelas de ferramentas do piano roll: quadros que dobram, botões de ponta, o ‹ › do sorteio, a caixa
// vermelha de tempo e o teclado deitado do limitador.
#pragma once
#include "zest/engine.hpp"
#include "Dialog.hpp"
#include "Parts.hpp"
#include <juce_audio_basics/juce_audio_basics.h>

namespace parts {

/** "Voltar ao padrão" tem a ponta para a direita; "Aceitar", para a esquerda. */
class EndButton final : public juce::Button {
public:
    EndButton(const char* name, bool left) : juce::Button(theme::utf8(name)), left_(left) { setWantsKeyboardFocus(false); }
    float slant = 9.7f; // do canto até o bico, que é cortado a 1 px da borda
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        const auto r = getLocalBounds().toFloat();
        // cada camada anda 1 px para dentro, também na ponta inclinada
        const auto shape = [&](float in) {
            const float tilt = slant / (r.getHeight() / 2), away = in * std::sqrt(1 + tilt * tilt);
            const float side = left_ ? 1.0f : -1.0f, tip = (left_ ? r.getX() : r.getRight()) + side * (away - 1.07f), flat = (left_ ? r.getRight() : r.getX()) - side * in;
            const float top = r.getY() + in, bottom = r.getBottom() - in, corner = tip + side * tilt * (r.getHeight() / 2 - in);
            const float round = juce::jmax(0.0f, 1.6f - in), far = 3.4f, along = far * tilt / std::sqrt(1 + tilt * tilt), down1 = far / std::sqrt(1 + tilt * tilt), middle = r.getCentreY();
            juce::Path p;
            p.startNewSubPath(flat - side * round, top);
            p.lineTo(corner + side * far, top);
            p.quadraticTo(corner, top, corner - side * along, top + down1);
            p.lineTo(tip + side * along, middle - down1);
            p.quadraticTo(tip, middle, tip + side * along, middle + down1);
            p.lineTo(corner - side * along, bottom - down1);
            p.quadraticTo(corner, bottom, corner + side * far, bottom);
            p.lineTo(flat - side * round, bottom);
            p.quadraticTo(flat, bottom, flat, bottom - round);
            p.lineTo(flat, top + round);
            p.quadraticTo(flat, top, flat - side * round, top);
            p.closeSubPath();
            return p;
        };
        const float lift = down ? -0.2f : over ? 0.12f : 0.0f;
        const auto shade = [&](juce::uint32 top, juce::uint32 bottom, float in) {
            const auto up = [&](juce::uint32 c) { return lift >= 0 ? juce::Colour(c).brighter(lift) : juce::Colour(c).darker(-lift); };
            g.setGradientFill({up(top), 0, r.getY() + in, up(bottom), 0, r.getBottom() - in, false});
            g.fillPath(shape(in));
        };
        g.setColour(juce::Colour(0xff1f282e));
        g.fillPath(shape(0));
        shade(0xff40464a, 0xff2c3236, 1);
        shade(0xff34393d, 0xff262c30, 2);
        g.setColour(over ? juce::Colours::white : juce::Colour(0xffbdc4c8));
        g.setFont(theme::font(11.2f));
        theme::drawText(g, i18n::tr(getName()), getLocalBounds().withTrimmedLeft(left_ ? 3 : 0).withTrimmedRight(left_ ? 0 : 3).withTrimmedBottom(2), juce::Justification::centred, false);
    }

private:
    bool left_;
};

/** O ‹ › do sorteio: cada lado anda um número. */
class SeedButtons final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kWidth = 41, kHeight = 26;
    SeedButtons() { setWantsKeyboardFocus(false); }
    std::function<void(int)> onStep;
    int value = 1;
    void paint(juce::Graphics& g) override {
        const float middle = kWidth / 2.0f;
        for (const float side : {-1.0f, 1.0f}) {
            const auto shape = [&](float in) {
                juce::Path p;
                const float inner = middle + side * (0.5f + in * 0.5f), slant = middle + side * (12.5f - in * 0.6f), tip = middle + side * (20.5f - in * 1.3f), top = in, bottom = kHeight - in;
                p.startNewSubPath(inner, top);
                p.lineTo(slant, top);
                p.lineTo(tip, kHeight / 2.0f);
                p.lineTo(slant, bottom);
                p.lineTo(inner, bottom);
                p.closeSubPath();
                return p;
            };
            const bool hot = isMouseOver() && (getMouseXYRelative().x > middle) == (side > 0);
            const float up = hot ? 0.12f : 0.0f;
            g.setColour(juce::Colour(0xff2e3539));
            g.fillPath(shape(0));
            g.setGradientFill({juce::Colour(0xff7c858b).brighter(up), 0, 1, juce::Colour(0xff576066).brighter(up), 0, kHeight - 1.0f, false});
            g.fillPath(shape(1));
            g.setGradientFill({juce::Colour(0xff636c72).brighter(up), 0, 2, juce::Colour(0xff4b545a).brighter(up), 0, kHeight - 2.0f, false});
            g.fillPath(shape(2));
            juce::Path arrow;
            const float x = middle + side * 10.6f, y = kHeight / 2.0f;
            arrow.startNewSubPath(x - side * 2, y - 4);
            arrow.lineTo(x + side * 2, y);
            arrow.lineTo(x - side * 2, y + 4);
            g.setColour(juce::Colour(hot ? 0xffffffff : 0xff283036));
            g.strokePath(arrow, juce::PathStrokeType(1.4f));
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int by = e.x > kWidth / 2 ? 1 : -1;
        value = juce::jmax(1, value + by);
        if (onStep) onStep(value);
    }
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override { return i18n::tr(getMouseXYRelative().x > kWidth / 2 ? "Próximo sorteio" : "Sorteio anterior"); }
};

/** Um quadro da janela, com o nome numa aba; pode ter uma luz ou um ▸ antes dele e uma setinha que dobra o quadro. */
class Section : public juce::Component {
public:
    enum class Head { None, Name, Light, Menu };
    static constexpr int kHeader = 21;
    /** `place` na janela: os controles e os nomes também são postos em pontos da janela. */
    Section(const char* name, Head head, juce::Rectangle<int> place, bool folds = false) : name_(theme::utf8(name)), head_(head), place_(place), folds_(folds) {
        setBounds(place);
        setWantsKeyboardFocus(false);
    }
    std::function<void()> onFold, onHead;
    void add(juce::Component& c, juce::Rectangle<int> area) {
        addAndMakeVisible(c);
        c.setBounds(area - place_.getPosition());
    }
    void label(const char* text, int x, int y, juce::Justification where = juce::Justification::centredRight, bool plain = false) {
        labels_.push_back({theme::utf8(text), x - place_.getX(), y - place_.getY(), where, plain});
    }
    /** A luz do nome. Apagada, o quadro inteiro fica fraco e não responde. */
    void setLight(bool on) {
        if (on == light_) return;
        light_ = on;
        setAlpha(on ? 1.0f : 0.4f);
        for (auto* child : getChildren()) child->setInterceptsMouseClicks(on, on);
        repaint();
    }
    void setDetail(const juce::String& text) {
        if (text == detail_) return;
        detail_ = text;
        repaint();
    }
    /** O lugar na janela com tudo aberto. */
    juce::Rectangle<int> place() const { return place_; }
    const juce::String& name() const { return name_; }
    bool folded() const { return folded_; }
    void fold(bool on) {
        if (!folds_ || on == folded_) return;
        folded_ = on;
        for (auto* child : getChildren()) child->setVisible(!on);
        setSize(getWidth(), on ? kHeader : place_.getHeight());
        if (onFold) onFold();
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff2d363c));
        g.fillRect(r);
        g.setColour(juce::Colour(0xff3c454b));
        g.fillRect(r.reduced(1));
        for (const auto& l : labels_) drawLabel(g, l.text, l.x, l.y, l.where, l.plain ? smallFont() : labelFont());
        if (head_ == Head::None) return;
        const auto text = i18n::tr(name_) + detail_;
        const float x = nameAt(), end = nameEnd();
        juce::Path tab;
        tab.startNewSubPath(0, 0);
        tab.lineTo(end + 10, 0);
        tab.lineTo(end + 1.5f, 17.5f);
        tab.quadraticTo(end, 20, end - 3, 20);
        tab.lineTo(0, 20);
        tab.closeSubPath();
        g.setColour(juce::Colour(0xff363f45));
        g.fillPath(tab);
        g.setColour(juce::Colour(0xff2d363c));
        g.strokePath(tab, juce::PathStrokeType(1.0f));
        g.fillRect(r.withHeight(1));
        if (head_ == Head::Light) theme::drawLamp(g, {10.5f, 10.5f}, light_);
        if (head_ == Head::Menu) theme::drawIcon(g, "listarrow", {2, 4.2f, 13, 13}, juce::Colour(hot_ ? 0xffffffff : 0xffb9c1c5), 12);
        g.setColour(hot_ ? juce::Colours::white : theme::darkInk);
        g.setFont(labelFont());
        theme::drawText(g, text, juce::Rectangle<float>(x, 0, 400, 20), juce::Justification::centredLeft, false);
        if (!folds_) return;
        juce::Path arrow;
        const float at = r.getRight() - 9.5f, way = folded_ ? -1.0f : 1.0f;
        arrow.startNewSubPath(at - 4, 10 + way * 2);
        arrow.lineTo(at, 10 - way * 2);
        arrow.lineTo(at + 4, 10 + way * 2);
        g.setColour(juce::Colour(hot_ ? 0xffd5dde2 : 0xff6d777d));
        g.strokePath(arrow, juce::PathStrokeType(1.2f));
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.y >= kHeader || head_ == Head::None) return;
        const bool named = e.x < nameEnd();
        if (onHead && named && (head_ == Head::Light || head_ == Head::Menu)) onHead();
        else fold(!folded_);
    }
    void mouseMove(const juce::MouseEvent& e) override { hover(e.y < kHeader); }
    void mouseExit(const juce::MouseEvent&) override { hover(false); }

private:
    struct Label {
        juce::String text;
        int x, y;
        juce::Justification where;
        bool plain;
    };
    float nameAt() const { return head_ == Head::Light ? 21.0f : head_ == Head::Menu ? 15.5f : 4.0f; }
    void hover(bool on) {
        if (on == hot_) return;
        hot_ = on;
        repaint(0, 0, getWidth(), kHeader);
    }
    float nameEnd() const { return nameAt() + juce::GlyphArrangement::getStringWidth(labelFont(), i18n::tr(name_) + detail_) + 3; }
    juce::String name_, detail_;
    Head head_;
    juce::Rectangle<int> place_;
    std::vector<Label> labels_;
    bool folds_, folded_ = false, hot_ = false, light_ = true;
};

/**
 * Um tempo em compasso:passo:tique. A roda e o arraste mudam a parte que está debaixo do mouse. Uma dica já em duas partes
 * (com tab) aparece como está; senão, vem com o tempo de agora.
 */
class TimeBox final : public juce::Component, public juce::TooltipClient {
public:
    explicit TimeBox(const char* hint, bool place) : hint_(theme::utf8(hint)), place_(place) { setWantsKeyboardFocus(false); }
    std::function<void(int)> onChange;
    std::function<void()> onStart;              // antes da primeira mudança de um gesto
    std::function<juce::String(int)> written;   // numa música com compassos diferentes, `bar` não basta
    int bar = 16 * 24, low = 0, notch = 1; // em tiques; `notch`: quanto a roda anda em cima dos tiques
    void set(int ticks) {
        if (ticks == value_) return;
        value_ = ticks;
        repaint();
    }
    int value() const { return value_; }
    void enablementChanged() override { setAlpha(isEnabled() ? 1.0f : 0.4f); }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff212a30));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(juce::Colour(0xff671d25));
        g.fillRoundedRectangle(r.reduced(1), 3.2f);
        juce::FillType shade(juce::ColourGradient(juce::Colour(0xff8e444c), 0, 0, juce::Colour(0xff80363e), 1, 0, true)); // mais claro no meio da esquerda
        shade.transform = juce::AffineTransform::scale(127, 15.4f).translated(r.getX() + 1, r.getCentreY());
        g.setFillType(shade);
        g.fillRoundedRectangle(r.reduced(2), 2.2f);
        if (held_) {
            g.setColour(juce::Colours::black.withAlpha(0.12f));
            g.fillRoundedRectangle(r.reduced(2), 2.2f);
        }
        // cada algarismo no meio da sua casa, para os números não dançarem quando mudam
        const auto big = theme::digits(18.2f), small = theme::digits(14);
        const auto [head, tail] = text();
        g.setColour(juce::Colour(isMouseOver() ? 0xfffff8d4 : 0xffffeeab));
        const auto put = [&](const juce::Font& font, juce::juce_wchar c, float centre) {
            const auto one = juce::String::charToString(c);
            juce::GlyphArrangement glyph;
            glyph.addLineOfText(font, one, centre - juce::GlyphArrangement::getStringWidth(font, one) / 2, r.getHeight() - 6);
            glyph.draw(g);
        };
        put(small, tail[0], r.getRight() - 20.5f);
        put(small, tail[1], r.getRight() - 14.5f);
        float at = r.getRight() - 26.5f;
        for (int i = head.length(); --i >= 0;) {
            const bool colon = head[i] == ':', next = i > 0 && head[i - 1] == ':';
            put(big, head[i], at);
            at -= colon ? 6.7f : next ? 7.0f : 7.5f;
        }
        g.setColour(juce::Colour(0xff6a2028));
        for (const float side : {-1.0f, 1.0f}) {
            const float x = r.getRight() - 6.5f, y = r.getCentreY() + side * 3.1f;
            juce::Path p;
            p.startNewSubPath(x + side * 1.2f, y - 2.2f);
            p.lineTo(x - side * 1.2f, y);
            p.lineTo(x + side * 1.2f, y + 2.2f);
            g.strokePath(p, juce::PathStrokeType(1.1f));
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        unit_ = unitAt(e.x);
        from_ = value_;
        held_ = true;
        begun_ = false;
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (held_) change(from_ - e.getDistanceFromDragStartY() / 6 * unit_); }
    void mouseUp(const juce::MouseEvent&) override {
        held_ = false;
        repaint();
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (!isEnabled() || std::abs(wheel.deltaY) <= 0) return;
        const auto now = juce::Time::getMillisecondCounter();
        if (now - turned_ > 600) begun_ = false; // várias voltas seguidas são uma mudança só
        turned_ = now;
        const int unit = unitAt(e.x);
        change(value_ + (wheel.deltaY > 0 ? 1 : -1) * (unit == 1 ? notch : unit));
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override {
        const auto [head, tail] = text();
        return i18n::tr(hint_) + (hint_.containsChar('\t') ? juce::String() : ": " + head + tail);
    }

private:
    std::pair<juce::String, juce::String> text() const {
        if (written) {
            const auto all = written(value_);
            const int cut = all.lastIndexOfChar(':') + 1;
            return {all.substring(0, cut), all.substring(cut).paddedLeft('0', 2)};
        }
        const int one = place_ ? 1 : 0; // um lugar conta a partir de 1; uma duração, de 0
        return {juce::String(value_ / bar + one) + ":" + juce::String(value_ % bar / 24 + one).paddedLeft('0', 2) + ":", juce::String(value_ % 24).paddedLeft('0', 2)};
    }
    int unitAt(int x) const { return x >= getWidth() - 25 ? 1 : x >= getWidth() - 46 ? 24 : bar; }
    void change(int ticks) {
        ticks = juce::jmax(low, ticks);
        if (ticks == value_) return;
        if (!begun_ && onStart) onStart();
        begun_ = true;
        set(ticks);
        if (onChange) onChange(ticks);
    }
    juce::String hint_;
    bool place_, held_ = false, begun_ = false;
    int value_ = 0, from_ = 0, unit_ = 1;
    juce::uint32 turned_ = 0;
};

/** As teclas deitadas do limitador: a faixa de cima puxa as pontas do que é permitido e um clique numa tecla transpõe. */
class RangeKeys final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kWhite = 13, kRuler = 18, kKeys = 128, kWhites = 75;
    RangeKeys() { setWantsKeyboardFocus(false); }
    std::function<void(int low, int high)> onRange;
    std::function<void(int key)> onRoot;
    int low = 0, high = 127, root = 60;
    int start = 253; // em pixels

    void paint(juce::Graphics& g) override {
        const int h = getHeight();
        const auto dim = [](juce::Colour c, bool on) { return on ? c : juce::Colour(juce::roundToInt(c.getRed() * 0.72f), juce::roundToInt(c.getGreen() * 0.72f), juce::roundToInt(c.getBlue() * 0.735f)); };
        for (const bool black : {false, true})
            for (int key = 0; key < kKeys; ++key) {
                if (juce::MidiMessage::isMidiNoteBlack(key) != black) continue;
                const auto r = areaOf(key);
                if (r.getRight() < 0 || r.getX() > getWidth()) continue;
                const bool on = key >= low && key <= high, lit = key == root;
                const juce::Colour green(0xff5bcc86);
                if (!black) {
                    g.setGradientFill({dim(juce::Colour(0xffbabec5), on), 0, static_cast<float>(kRuler), dim(juce::Colour(key % 12 == 0 ? 0xffbabec5 : 0xffcfd3da), on), 0, static_cast<float>(h), false}); // o dó é liso
                    if (lit) g.setColour(green);
                    g.fillRect(r.getX(), kRuler, r.getWidth(), h - kRuler);
                    continue;
                }
                const auto face = juce::Rectangle<int>(r.getX(), kRuler, r.getWidth(), 30);
                g.setColour(juce::Colours::black.withAlpha(0.2f));
                g.fillRect(face.translated(0, 1));
                g.setColour(lit ? green.darker(0.2f) : on ? juce::Colour(0xff2f3031) : juce::Colour(0xff5b5e63));
                g.fillRect(face);
                g.setColour(juce::Colours::white.withAlpha(on ? 0.16f : 0.06f));
                g.fillRect(face.reduced(1).withTrimmedBottom(3).withWidth(1));
                juce::Path shine;
                shine.addTriangle(static_cast<float>(face.getX()) + 2, static_cast<float>(face.getY()), static_cast<float>(face.getRight()) - 2, static_cast<float>(face.getY()), static_cast<float>(face.getX()) + 2, static_cast<float>(face.getY()) + 22);
                g.setColour(juce::Colours::white.withAlpha(on ? 0.1f : 0.04f));
                g.fillPath(shine);
            }
        // a faixa de cima: clara no que é permitido
        const int from = areaOf(low).getX(), to = areaOf(high).getRight();
        g.setColour(juce::Colour(0xff868a91));
        g.fillRect(0, 0, getWidth(), kRuler);
        g.setColour(juce::Colour(0xffbabec5));
        g.fillRect(juce::Rectangle<int>::leftTopRightBottom(from, 0, to, kRuler));
        g.setColour(juce::Colour(0xff5bcc86));
        g.fillRect(areaOf(root).withHeight(kRuler));
        g.setColour(juce::Colours::black.withAlpha(0.12f));
        g.fillRect(0, kRuler, getWidth(), 1);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int key = keyAt(e.getPosition());
        if (e.y >= kRuler) {
            held_ = 0;
            if (onRoot) onRoot(key);
            return;
        }
        held_ = std::abs(key - low) <= std::abs(key - high) ? 1 : 2; // a ponta mais perto
        mouseDrag(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        const int key = keyAt(e.getPosition());
        if (held_ == 0) {
            if (onRoot && key != root) onRoot(key);
            return;
        }
        const int a = held_ == 1 ? juce::jmin(key, high) : low, b = held_ == 2 ? juce::jmax(key, low) : high;
        if ((a != low || b != high) && onRange) onRange(a, b);
    }
    juce::String getTooltip() override {
        const auto p = getMouseXYRelative();
        return i18n::tr(p.y < kRuler ? "Faixa permitida do teclado" : "Transpor") + ": " + noteName(keyAt(p));
    }
    /** Onde a tecla fica, já com a rolagem. */
    juce::Rectangle<int> areaOf(int key) const {
        static constexpr int kPlace[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}; // a branca de cada nota, ou a da esquerda
        static constexpr int kShift[12] = {0, 8, 0, 10, 0, 0, 8, 0, 9, 0, 10, 0};
        const int tone = key % 12, x = (key / 12 * 7 + kPlace[tone]) * kWhite - start;
        return juce::MidiMessage::isMidiNoteBlack(key) ? juce::Rectangle<int>(x + kShift[tone], 0, 8, getHeight()) : juce::Rectangle<int>(x, 0, kWhite, getHeight());
    }

private:
    int keyAt(juce::Point<int> p) const {
        if (p.y >= 0 && p.y < kRuler + 30)
            for (int key = 0; key < kKeys; ++key)
                if (juce::MidiMessage::isMidiNoteBlack(key) && areaOf(key).contains(p.x, 0)) return key;
        const int white = juce::jlimit(0, kWhites - 1, (p.x + start) / kWhite);
        static constexpr int kTone[7] = {0, 2, 4, 5, 7, 9, 11};
        return juce::jmin(kKeys - 1, white / 7 * 12 + kTone[white % 7]);
    }
    int held_ = 0;
};

} // namespace parts
