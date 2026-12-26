// "Ajustar…": um controle qualquer em tamanho grande, bom para tela de toque. Pode ser um botão giratório ou um fader deitado
// ou em pé; a escolha fica guardada. A janela não prende o resto do programa.
#pragma once
#include "Dialog.hpp"
#include "MenuBuilder.hpp"
#include "Prefs.hpp"

class KnobWindow final : public Dialog, private juce::Timer {
public:
    enum Shape { Knob, Across, Upright };
    struct Target {
        juce::String name;
        std::function<double()> read;             // a posição de agora, de 0 a 1
        std::function<void()> begin, end;         // antes e depois de um gesto: o desfazer volta o gesto inteiro
        std::function<void(double)> move;         // muda sem guardar o desfazer
        std::function<juce::String(double)> text; // o valor escrito daquela posição
        std::function<void(juce::Component&)> menu;
    };
    /** `at`: o ponto da janela principal onde a pessoa clicou. */
    KnobWindow(Target target, juce::Point<int> at) : Dialog({}), target_(std::move(target)) {
        share_ = target_.read();
        reshape(juce::jlimit(0, 2, prefs::number("janela.botao", 0)));
        home_ = at - juce::Point<int>(48, 108);
        startTimerHz(20);
    }
    juce::Point<int> home() const { return home_; }
    Shape shape() const { return shape_; }
    double share() const { return share_; }
    void reshape(int shape) {
        shape_ = static_cast<Shape>(shape);
        const auto spot = getPosition();
        if (shape_ == Knob) setBounds(spot.x, spot.y, 161, 206);
        else if (shape_ == Across) setBounds(spot.x, spot.y, 311, 118);
        else setBounds(spot.x, spot.y, 148, 370);
        repaint();
    }
    void layout() override { closeButton().setBounds(getWidth() - 24, 5, 21, 21); }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff31373b));
        g.setColour(juce::Colour(0xff21272b));
        g.drawRect(getLocalBounds());
        g.setColour(open_ ? kLit : juce::Colour(0xffcdd3d6));
        theme::drawWords(g, theme::medium(11.2f), shapeName(shape_), 7, 19);
        juce::Path arrow;
        if (open_) arrow.addTriangle(98.5f, 13.5f, 105.5f, 13.5f, 102, 17.5f);
        else arrow.addTriangle(100, 11, 104, 15, 100, 19);
        g.setColour(open_ ? kLit : juce::Colour(0xff848b8f));
        g.fillPath(arrow);
        if (shape_ == Knob) paintKnob(g);
        else if (shape_ == Across) paintAcross(g);
        else paintUpright(g);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.y < kTitle && e.x < 112) return showShapes();
        if (e.y < kTitle) return Dialog::mouseDown(e);
        if (e.mods.isPopupMenu()) {
            if (target_.menu) target_.menu(*this);
            return;
        }
        held_ = true;
        moved_ = false;
        last_ = e.position;
        drag_ = share_;
        if (shape_ != Knob && !handle().contains(e.position)) slideTo(shape_ == Across ? (e.position.x - kLeft) / kLong : (kFoot - e.position.y) / kTall);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!held_) return Dialog::mouseDrag(e);
        const auto by = e.position - last_;
        last_ = e.position;
        const double whole = shape_ == Knob ? 500 : shape_ == Across ? kLong : kTall;
        slideTo(drag_ + (shape_ == Across ? by.x : -by.y) / whole * (e.mods.isCtrlDown() || e.mods.isCommandDown() ? 0.1 : 1.0));
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (held_ && moved_ && target_.end) target_.end();
        held_ = false;
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (held_ || std::abs(wheel.deltaY) < 0.0001f) return;
        moved_ = false;
        slideTo(share_ + (wheel.deltaY > 0 ? 1 : -1) * (e.mods.isCtrlDown() || e.mods.isCommandDown() ? 0.002 : 0.02));
        if (moved_ && target_.end) target_.end();
    }

private:
    static constexpr float kLeft = 27.5f, kLong = 256, kTop = 64.5f, kFoot = 288.5f, kTall = 224, kTurn = 154;
    static inline const juce::Colour kLit{0xffddf87f};

    static juce::String shapeName(int shape) {
        const char* names[] = {"Botão¦janela", "Fader deitado", "Fader em pé"};
        return i18n::tr(theme::utf8(names[shape]));
    }
    void showShapes() {
        MenuBuilder m;
        for (int i = 0; i < 3; ++i)
            m.pick(shapeName(i), i == shape_, "", [safe = SafePointer<KnobWindow>(this), i] {
                prefs::set("janela.botao", i);
                if (safe != nullptr) safe->reshape(i);
            });
        open_ = true;
        repaint();
        m.showAt(*this, {4, 26}, [safe = SafePointer<KnobWindow>(this)](int) {
            if (safe == nullptr) return;
            safe->open_ = false;
            safe->repaint();
        });
    }
    void slideTo(double share) {
        drag_ = juce::jlimit(0.0, 1.0, share);
        if (juce::approximatelyEqual(drag_, share_)) return;
        if (!moved_ && target_.begin) target_.begin();
        moved_ = true;
        target_.move(drag_);
        share_ = drag_;
        repaint();
    }
    void timerCallback() override { // o controle pode mudar por outro lado: automação, outro mouse, desfazer
        if (held_) return;
        if (const double now = target_.read(); std::abs(now - share_) > 0.00001) {
            share_ = now;
            repaint();
        }
    }
    juce::Rectangle<float> handle() const {
        const auto s = static_cast<float>(share_);
        if (shape_ == Across) return juce::Rectangle<float>(40, 40).withCentre({std::round(kLeft + s * kLong), 86});
        return {38, std::round(kFoot - s * kTall) - 31, 73, 62};
    }
    void writeValue(juce::Graphics& g, float x, int baseline, juce::Justification where) {
        g.setColour(kLit);
        theme::drawWords(g, theme::narrow(18.2f), target_.text ? target_.text(share_) : juce::String(share_, 2), x, baseline, where);
    }
    void writeName(juce::Graphics& g, float x, int baseline, juce::Justification where, float room) {
        g.setColour(juce::Colour(0xffc6ccd0));
        theme::drawWords(g, theme::medium(11.2f), theme::shortened(theme::medium(11.2f), target_.name, room), x, baseline, where);
    }

    /** O contorno: cinco dentes, com um vão raso entre eles; com a lista de formas aberta ele fica redondo. */
    juce::Path body(juce::Point<float> c, float r, float turned) const {
        juce::Path p;
        if (open_) {
            p.addEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c));
            return p;
        }
        for (int i = 0; i < 5; ++i) {
            const float middle = juce::degreesToRadians(turned + 72.0f * static_cast<float>(i));
            const float half = juce::degreesToRadians(17.5f), next = juce::degreesToRadians(54.5f), dip = juce::degreesToRadians(36.0f);
            if (i == 0) p.startNewSubPath(c.getPointOnCircumference(r, middle - half));
            else p.lineTo(c.getPointOnCircumference(r, middle - half));
            p.addCentredArc(c.x, c.y, r, r, 0, middle - half, middle + half);
            p.quadraticTo(c.getPointOnCircumference(held_ ? r * 0.79f : r * 0.735f, middle + dip), c.getPointOnCircumference(r, middle + next));
        }
        p.closeSubPath();
        return p;
    }
    void paintKnob(juce::Graphics& g) {
        const juce::Point<float> c(81, 107);
        constexpr float outer = 66.4f, inner = 58.4f;
        const auto arc = [&](float from, float to, juce::Colour colour) {
            juce::Path p;
            p.addPieSegment(juce::Rectangle<float>(outer * 2, outer * 2).withCentre(c), juce::degreesToRadians(from), juce::degreesToRadians(to), inner / outer);
            g.setColour(colour);
            g.fillPath(p);
        };
        const auto turned = static_cast<float>(share_ * 2 - 1) * kTurn;
        for (int i = 0; i < 16; ++i) arc(-kTurn + 19.25f * static_cast<float>(i) + 0.5f, -kTurn + 19.25f * static_cast<float>(i + 1) - 0.5f, juce::Colour(0xff262b2f));
        const bool central = target_.text && std::abs(share_ - 0.5) < 0.0001;
        if (central) {
            g.setColour(kLit);
            g.fillRect(80.0f, 32.0f, 2.0f, 3.0f);
        } else arc(juce::jmin(0.0f, turned), juce::jmax(0.0f, turned), kLit);
        const auto shape = body(c, 58, turned);
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.fillPath(shape, juce::AffineTransform::translation(0, 9));
        juce::ColourGradient metal(juce::Colour(0xff8b9398), 0, c.y - 58, juce::Colour(0xff2a3339), 0, c.y + 58, false);
        metal.addColour(0.2, juce::Colour(0xff586166));
        metal.addColour(0.5, juce::Colour(0xff10181d));
        g.setGradientFill(metal);
        g.fillPath(shape);
        g.setColour(juce::Colour(0xff171d21));
        g.strokePath(shape, juce::PathStrokeType(1));
        juce::Path mark; // o risco na borda diz a posição
        mark.addRectangle(-1.0f, -53.5f, 2.0f, 5.0f);
        g.setColour(kLit);
        g.fillPath(mark, juce::AffineTransform::rotation(juce::degreesToRadians(turned)).translated(c));
        const float cap = open_ ? 44.0f : 41.0f;
        const auto disc = juce::Rectangle<float>(cap * 2, cap * 2).withCentre(c);
        g.setGradientFill({juce::Colour(0xff71797e), 0, disc.getY(), juce::Colour(0xff475055), 0, disc.getBottom(), false});
        g.fillEllipse(disc);
        g.setGradientFill({juce::Colour(0xffa0a7ab), 0, disc.getY(), juce::Colour(0xff687176), 0, disc.getBottom(), false});
        g.drawEllipse(disc.reduced(1.2f), 1);
        g.setColour(juce::Colour(0xff13191d));
        g.drawEllipse(disc, 1.2f);
        writeValue(g, c.x, 113, juce::Justification::horizontallyCentred);
        writeName(g, c.x, 193, juce::Justification::horizontallyCentred, 145);
    }
    void paintAcross(juce::Graphics& g) {
        writeName(g, 14, 53, juce::Justification::left, 160);
        writeValue(g, 297, 53, juce::Justification::right);
        g.setColour(juce::Colour(0xff2d3337));
        g.fillRect(27.0f, 59.0f, 257.0f, 10.0f);
        g.setColour(juce::Colour(0xff21272b));
        for (int i = 0; i <= 16; ++i) g.fillRect(27.0f + 16.0f * static_cast<float>(i), 59.0f, 1.0f, i % 16 == 0 ? 20.0f : 10.0f);
        g.fillRoundedRectangle(19, 81, 273, 10, 5);
        g.setColour(juce::Colour(0xff2b3135));
        g.fillRect(27.0f, 82.0f, 257.0f, 8.0f);
        const auto c = handle().getCentre();
        const float r = open_ ? 21.5f : 19.0f;
        const auto disc = juce::Rectangle<float>(r * 2, r * 2).withCentre(c);
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.fillEllipse(disc.translated(0, 6.5f));
        g.setGradientFill({juce::Colour(0xff475055), 0, disc.getY(), juce::Colour(0xff182026), 0, disc.getBottom(), false});
        g.fillEllipse(disc);
        g.setGradientFill({juce::Colour(0xff737b80), 0, disc.getY(), juce::Colour(0xff353e44), 0, disc.getBottom(), false});
        g.drawEllipse(disc.reduced(1), 1);
        g.setColour(juce::Colour(0xff13191d));
        g.drawEllipse(disc, 1);
        g.setColour(kLit);
        g.fillRect(c.x - 0.5f, c.y - (open_ ? 13.0f : 11.0f), 1.0f, open_ ? 26.0f : 22.0f);
    }
    void paintUpright(juce::Graphics& g) {
        g.setColour(juce::Colour(0xff2d3337));
        g.fillRect(29.0f, 65.0f, 90.0f, 223.0f);
        g.setColour(juce::Colour(0xff21272b));
        for (int i = 0; i <= 16; ++i) {
            const float y = 64.0f + 14.0f * static_cast<float>(i);
            const bool whole = i % 8 == 0;
            g.fillRect(whole ? 10.0f : 29.0f, y, whole ? 59.0f : 40.0f, 1.0f);
            g.fillRect(79.0f, y, whole ? 59.0f : 40.0f, 1.0f);
        }
        g.setColour(juce::Colour(0xff31373b));
        g.fillRect(69.0f, 60.0f, 10.0f, 232.0f);
        g.setColour(juce::Colour(0xff21272b));
        g.fillRoundedRectangle(71, 54, 6, 245, 3);
        g.setColour(juce::Colour(0xff2b3135));
        g.fillRect(72.0f, 64.0f, 4.0f, 225.0f);
        paintCap(g, handle());
        writeValue(g, 74, 331, juce::Justification::horizontallyCentred);
        writeName(g, 74, 359, juce::Justification::horizontallyCentred, 132);
    }
    /** A tampa larga de metal: a face de cima pega luz, a de baixo afunda, e o risco do valor fica no degrau do meio. */
    void paintCap(juce::Graphics& g, juce::Rectangle<float> r) const {
        const auto fill = [&](juce::Rectangle<float> area, float corner, juce::uint32 top, juce::uint32 bottom) {
            g.setGradientFill({juce::Colour(top), 0, area.getY(), juce::Colour(bottom), 0, area.getBottom(), false});
            g.fillRoundedRectangle(area, corner);
        };
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.fillRoundedRectangle(r.expanded(0.5f).withBottom(r.getBottom() + 8), 7);
        fill(r, 6, 0xffb9b9c2, 0xff85858f);
        fill(r.reduced(1), 5, 0xff777780, 0xff70707a);
        g.setColour(juce::Colour(0xff202428).withAlpha(0.7f));
        g.drawRoundedRectangle(r.expanded(0.5f), 6, 1);
        const float x = r.getX(), y = r.getY(), w = r.getWidth();
        fill({x + 3.5f, y + 1.5f, w - 7, 21}, 5, 0xffa3a3ae, 0xffe6e6f0);
        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.drawRoundedRectangle(x + 3.5f, y + 1.5f, w - 7, 21, 5, 1);
        g.setGradientFill({juce::Colour(0xffc8c8d2), 0, y + 23, juce::Colour(0xff9a9aa4), 0, y + 39, false});
        g.fillRect(x + 11, y + 23, w - 22, 16.0f);
        fill({x + 3.5f, y + 39, w - 7, 21.5f}, 5, 0xff3c3c42, 0xff8d8d97);
        g.setColour(juce::Colours::white.withAlpha(0.25f));
        g.drawRoundedRectangle(x + 3.5f, y + 39, w - 7, 21.5f, 5, 1);
        g.setColour(juce::Colour(0xff25262b));
        g.fillRect(x + 17, y + 30, w - 34, 2.0f);
    }

    Target target_;
    Shape shape_ = Knob;
    juce::Point<int> home_;
    juce::Point<float> last_;
    double share_ = 0, drag_ = 0;
    bool held_ = false, moved_ = false, open_ = false;
};
