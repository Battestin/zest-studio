// Escolher uma cor: roda de matizes, quadro ou cores prontas, a barra do brilho, as últimas usadas, sorteio, código HTML
// e os valores em números. Nada muda fora daqui antes de aceitar. As medidas são pontos da janela.
#pragma once
#include "NameBox.hpp"
#include "NumberBox.hpp"
#include "ToolParts.hpp"
#include "Tones.hpp"

class ColourWindow final : public Dialog, public juce::TooltipClient {
public:
    static constexpr int kWidth = 349, kHeight = 538;

    ColourWindow(juce::Colour now, std::function<void(juce::Colour)> done) : Dialog(theme::utf8("Escolher a cor¦janela")), first_(now.withAlpha(1.0f)), done_(std::move(done)) {
        setLead(9);
        setSize(kWidth, kHeight);
        mode_ = juce::jlimit(0, 2, prefs::number("cor.modo", 0));
        snap_ = prefs::flag("cor.degraus", true);
        lock_ = prefs::flag("cor.seguras", true);
        const char* names[] = {"Matiz¦cor", "Saturação¦cor", "Brilho¦cor", "Vermelho¦parte", "Verde¦parte", "Azul¦parte"};
        for (size_t i = 0; i < boxes_.size(); ++i) {
            auto& box = boxes_[i];
            const int part = static_cast<int>(i);
            box.setRange(0, part == 0 ? 359 : part < 3 ? 240 : 255);
            box.setPale();
            box.setTooltip(i18n::tr(names[i]));
            box.onChange = [this, part](int v) { setPart(part, v); };
            box.onMenu = [this, part, name = names[i]] {
                typing_.open(boxes_[static_cast<size_t>(part)].getBounds().getBottomLeft(), juce::String(boxes_[static_cast<size_t>(part)].value()), i18n::tr("Ajustar #").replace("#", i18n::tr(name)), std::nullopt,
                    [this, part](const juce::String& text, juce::Colour) { boxes_[static_cast<size_t>(part)].change(text.getIntValue()); });
            };
            addAndMakeVisible(box);
            box.setBounds(part < 3 ? 188 : 276, 389 + part % 3 * 30, 46, 24);
        }
        reset_.onClick = [this] { take(first_); };
        accept_.onClick = [this] { accept(); };
        for (auto* b : {&reset_, &accept_}) addAndMakeVisible(b);
        reset_.setBounds(9, 497, 60, 30);
        accept_.setBounds(278, 497, 60, 30);
        onEnter = [this] { accept(); };
        addChildComponent(typing_);
        typing_.onClosed = [this] { grabKeyboardFocus(); };
        take(first_);
    }
    ~ColourWindow() override { tones::remember(accepted_ ? now_ : first_); }

    juce::String getTooltip() override { return hintAt(getMouseXYRelative()); }
    juce::Colour colour() const { return now_; }
    /** A versão segura da cor de agora, a metade direita da amostra. */
    juce::Colour safeColour() const { return tones::colourOf(tidy(tone_, true)); }
    tones::Tone tone() const { return tone_; }
    /** O que está debaixo do mouse. */
    enum class Spot { None, Circle, Box, Ready, Snap, Lock, Field, Light, Recent, Dice, Html, Plain, Sample };
    static juce::Rectangle<int> areaOf(Spot spot) {
        switch (spot) {
            case Spot::Circle: return {21, 42, 24, 24};
            case Spot::Box: return {49, 42, 24, 24};
            case Spot::Ready: return {78, 42, 24, 24};
            case Spot::Snap: return {274, 42, 24, 24};
            case Spot::Lock: return {301, 42, 24, 24};
            case Spot::Field: return {26, 75, 244, 244};
            case Spot::Light: return {302, 75, 21, 244};
            case Spot::Recent: return {26, 335, 168, 38};
            case Spot::Dice: return {236, 340, 31, 28};
            case Spot::Html: return {267, 340, 28, 28};
            case Spot::Plain: return {295, 340, 28, 28};
            case Spot::Sample: return {26, 389, 98, 82};
            case Spot::None: break;
        }
        return {};
    }
    static juce::Rectangle<int> readyArea() { return {26, 71, 296, 252}; }

    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        g.setColour(juce::Colour(kGround));
        g.fillRect(9, 30, 329, 456);
        paintModes(g);
        if (mode_ == 2) paintReady(g);
        else {
            paintField(g);
            paintLight(g);
        }
        paintRecent(g);
        paintKeys(g);
        paintSample(g);
        const char* labels[] = {"Matiz¦cor", "Saturação¦cor", "Brilho¦cor", "Vermelho¦parte", "Verde¦parte", "Azul¦parte"};
        for (int i = 0; i < 6; ++i) parts::drawLabel(g, i18n::tr(labels[i]), i < 3 ? 183 : 271, 400 + i % 3 * 30, juce::Justification::centredRight, parts::labelFont());
    }

    Spot under(juce::Point<int> p) const {
        for (const auto s : {Spot::Circle, Spot::Box, Spot::Ready, Spot::Snap, Spot::Lock, Spot::Light, Spot::Recent, Spot::Dice, Spot::Html, Spot::Plain, Spot::Sample})
            if (areaOf(s).contains(p) && !(mode_ == 2 && (s == Spot::Snap || s == Spot::Lock || s == Spot::Light))) return s;
        if (mode_ == 2) return readyArea().contains(p) ? Spot::Field : Spot::None;
        if (!areaOf(Spot::Field).contains(p)) return Spot::None;
        return mode_ == 1 || p.toFloat().getDistanceFrom(kCentre) <= kRadius ? Spot::Field : Spot::None;
    }
    juce::String hintAt(juce::Point<int> p) const {
        switch (under(p)) {
            case Spot::Circle: return i18n::tr("Círculo de cores");
            case Spot::Box: return i18n::tr("Quadro de cores");
            case Spot::Ready: return i18n::tr("Cores prontas");
            case Spot::Snap: return i18n::tr("Prender matiz e saturação aos degraus");
            case Spot::Lock: return i18n::tr("Ficar nas cores seguras");
            case Spot::Field: return i18n::tr(mode_ == 2 ? "Cores prontas" : "Ajustar o matiz e a saturação");
            case Spot::Light: return i18n::tr("Ajustar o brilho¦cor");
            case Spot::Recent: return i18n::tr("Cores usadas antes");
            case Spot::Dice: return i18n::tr("Sortear uma cor segura");
            case Spot::Html: return i18n::tr("Digitar a cor em HTML");
            case Spot::Plain: return i18n::tr("Usar a cor padrão");
            case Spot::Sample: return i18n::tr("Cor de agora (clique para deixar segura)");
            case Spot::None: break;
        }
        return {};
    }

    void mouseMove(const juce::MouseEvent& e) override { hover(under(e.getPosition())); }
    void mouseExit(const juce::MouseEvent&) override { hover(Spot::None); }
    void mouseDown(const juce::MouseEvent& e) override {
        held_ = under(e.getPosition());
        if (held_ == Spot::None) {
            Dialog::mouseDown(e);
            return;
        }
        repaint();
        switch (held_) {
            case Spot::Circle: setMode(0); break;
            case Spot::Box: setMode(1); break;
            case Spot::Ready: setMode(2); break;
            case Spot::Snap:
                prefs::set("cor.degraus", snap_ = !snap_);
                field_ = {};
                break;
            case Spot::Lock: // com ou sem a trava, o brilho recomeça do meio
                prefs::set("cor.seguras", lock_ = !lock_);
                field_ = {};
                tone_.light = tones::kTop / 2;
                give(tone_);
                break;
            case Spot::Recent: {
                const auto p = e.getPosition() - areaOf(Spot::Recent).getPosition();
                const int at = juce::jmin(4, p.x / 34) + (p.y >= 20 ? 5 : 0);
                take(juce::Colour(tones::recent()[static_cast<size_t>(at)]));
                break;
            }
            case Spot::Dice: give(tones::random()); break;
            case Spot::Html: typeHtml(); break;
            case Spot::Plain: take(juce::Colour(tones::kPlain)); break;
            case Spot::Sample: give(tidy(tone_, true)); break;
            case Spot::Field:
            case Spot::Light: drag(e.position); break;
            case Spot::None: break;
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (held_ == Spot::Field || held_ == Spot::Light) drag(e.position);
        else if (held_ == Spot::None) Dialog::mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent&) override {
        held_ = Spot::None;
        repaint();
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (under(e.getPosition()) != Spot::Light || wheel.deltaY == 0) return;
        auto t = tone_;
        t.light = juce::jlimit(0.0f, tones::kTop, t.light + (wheel.deltaY > 0 ? 4.0f : -4.0f));
        give(tidy(t, lock_));
    }
    NameBox& typing() { return typing_; }
    void accept() {
        accepted_ = true;
        if (done_) done_(now_);
        dismiss();
    }

private:
    static constexpr juce::uint32 kGround = 0xff3c454b, kLine = 0xff191f23;
    static constexpr float kRadius = 121.0f;
    inline static const juce::Point<float> kCentre{148.5f, 197.5f};
    static constexpr int kRings = 6;
    static constexpr float kDisc = 20.9f, kRing = 20.0f;
    static constexpr float kFieldGrey = 0.7f, kLightGrey = 0.775f;

    /** Dentro do que a trava e os degraus deixam. */
    tones::Tone tidy(tones::Tone t, bool safe) const {
        if (snap_) t = tones::stepped(t);
        if (safe) t = tones::safe(t);
        if (snap_ && safe) t.saturation = juce::jmax(tones::kSaturationStep, t.saturation);
        return t;
    }
    /** Uma cor pronta: aparece como é, e a marca fica no lugar permitido mais perto. */
    void take(juce::Colour c) {
        now_ = c.withAlpha(1.0f);
        tone_ = tidy(tones::toneOf(now_), lock_);
        refresh();
    }
    /** Um lugar da roda, do quadro ou da barra. */
    void give(const tones::Tone& t) {
        tone_ = t;
        now_ = tones::colourOf(t);
        refresh();
    }
    void refresh() {
        const auto shown = tones::colourOf(tone_);
        const int values[] = {juce::roundToInt(tone_.hue + 0.01f) % 360, static_cast<int>(tone_.saturation + 0.01f), static_cast<int>(tone_.light + 0.01f), shown.getRed(), shown.getGreen(), shown.getBlue()};
        for (size_t i = 0; i < boxes_.size(); ++i) boxes_[i].set(values[i]);
        repaint();
    }
    void setPart(int part, int value) {
        auto t = tone_;
        if (part < 3) (part == 0 ? t.hue : part == 1 ? t.saturation : t.light) = static_cast<float>(value);
        else {
            const auto c = tones::colourOf(tone_);
            const auto v = static_cast<juce::uint8>(value);
            t = tones::toneOf(juce::Colour(part == 3 ? v : c.getRed(), part == 4 ? v : c.getGreen(), part == 5 ? v : c.getBlue()));
        }
        give(lock_ ? tones::safe(t) : t);
    }
    void setMode(int mode) {
        prefs::set("cor.modo", mode_ = mode);
        field_ = {};
        repaint();
    }
    void typeHtml() {
        typing_.open(areaOf(Spot::Html).getBottomLeft(), "#" + now_.toDisplayString(false), i18n::tr("Valor #RRGGBB"), std::nullopt, [this](const juce::String& text, juce::Colour) {
            const auto digits = text.retainCharacters("0123456789abcdefABCDEF");
            if (digits.length() == 6) take(juce::Colour(0xff000000u | static_cast<juce::uint32>(digits.getHexValue32())));
            else if (digits.length() == 3) take(juce::Colour(static_cast<juce::uint8>(digits.substring(0, 1).getHexValue32() * 17), static_cast<juce::uint8>(digits.substring(1, 2).getHexValue32() * 17), static_cast<juce::uint8>(digits.substring(2).getHexValue32() * 17)));
        });
    }
    void hover(Spot spot) {
        if (spot == hot_) return;
        hot_ = spot;
        repaint();
    }

    // ---------------- a roda, o quadro e a barra ----------------
    void drag(juce::Point<float> p) {
        auto t = tone_;
        if (held_ == Spot::Light) {
            const auto r = areaOf(Spot::Light).toFloat().reduced(1);
            t.light = juce::jlimit(0.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight()) * tones::kTop;
        } else if (mode_ == 2) {
            const auto c = cellAt(p);
            take(tones::ready(c.x, c.y));
            return;
        } else if (mode_ == 0) {
            const auto v = p - kCentre;
            const float far = juce::jmin(1.0f, v.getDistanceFromOrigin() / kRadius);
            t.hue = std::fmod(std::atan2(v.x, -v.y) * 180 / juce::MathConstants<float>::pi + 360, 360.0f);
            t.saturation = far * tones::kTop;
            if (snap_) {
                t.hue = std::fmod(std::round(t.hue / tones::kHueStep) * tones::kHueStep, 360.0f);
                t.saturation = tones::kSaturationStep * static_cast<float>(ringOf(far * kRadius));
            }
        } else {
            const auto r = areaOf(Spot::Field).toFloat().reduced(1);
            const float x = juce::jlimit(0.0f, 0.9999f, (p.x - r.getX()) / r.getWidth()), y = juce::jlimit(0.0f, 0.9999f, (p.y - r.getY()) / r.getHeight());
            t.hue = x * 360;
            t.saturation = (1 - y) * tones::kTop;
            if (snap_) {
                t.hue = columnHue(static_cast<int>(x * tones::kHues));
                t.saturation = tones::kSaturationStep * static_cast<float>(kRings - static_cast<int>(y * kRings));
            }
        }
        if (lock_) t = tones::safe(t);
        if (lock_ && snap_ && held_ == Spot::Field) t.saturation = juce::jmax(tones::kSaturationStep, t.saturation);
        give(t);
    }
    static int ringOf(float far) { return far < kDisc ? 0 : juce::jlimit(1, kRings - 1, 1 + static_cast<int>((far - kDisc) / kRing)); }
    /** As colunas do quadro começam um pouco antes do vermelho, para ele cair no meio da primeira. */
    static float columnHue(int column) { return std::fmod(static_cast<float>(column) * tones::kHueStep + 352.5f, 360.0f); }
    juce::Point<int> cellAt(juce::Point<float> p) const {
        const auto r = readyArea().toFloat().reduced(1);
        return {juce::jlimit(0, tones::kReadyColumns - 1, static_cast<int>((p.x - r.getX()) * tones::kReadyColumns / r.getWidth())),
                juce::jlimit(0, tones::kReadyRows - 1, static_cast<int>((p.y - r.getY()) * tones::kReadyRows / r.getHeight()))};
    }
    /** A cor de um ponto da roda ou do quadro. */
    juce::Colour shade(juce::Point<float> p) const {
        tones::Tone t{0, 0, tones::kTop / 2};
        juce::Colour c;
        if (mode_ == 0) {
            const auto v = p - kCentre;
            const float far = v.getDistanceFromOrigin();
            float hue = std::fmod(std::atan2(v.x, -v.y) * 180 / juce::MathConstants<float>::pi + 360, 360.0f), strength = juce::jmin(1.0f, far / kRadius);
            if (snap_) {
                hue = std::round(hue / tones::kHueStep) * tones::kHueStep;
                strength = static_cast<float>(ringOf(far)) / kRings;
            }
            t.saturation = strength * tones::kTop;
            c = tones::wheel(hue, strength);
        } else {
            const auto r = areaOf(Spot::Field).toFloat().reduced(1);
            const float x = juce::jlimit(0.0f, 0.9999f, (p.x - r.getX()) / r.getWidth()), y = juce::jlimit(0.0f, 0.9999f, (p.y - r.getY()) / r.getHeight());
            t.hue = snap_ ? columnHue(static_cast<int>(x * tones::kHues)) : x * 360;
            t.saturation = snap_ ? tones::kSaturationStep * static_cast<float>(kRings - static_cast<int>(y * kRings)) : (1 - y) * tones::kTop;
            c = tones::colourOf(t);
        }
        return lock_ && (t.saturation < tones::kSafeLow || t.saturation > tones::kSafeHigh + 0.5f) ? tones::faded(c, kFieldGrey) : c;
    }
    void paintField(juce::Graphics& g) {
        const auto area = areaOf(Spot::Field);
        const float zoom = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (const int side = juce::roundToInt(static_cast<float>(area.getWidth()) * zoom); !field_.isValid() || field_.getWidth() != side) {
            field_ = juce::Image(juce::Image::RGB, side, side, false);
            juce::Image::BitmapData pixels(field_, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x)
                    pixels.setPixelColour(x, y, shade({static_cast<float>(area.getX()) + (static_cast<float>(x) + 0.5f) / zoom, static_cast<float>(area.getY()) + (static_cast<float>(y) + 0.5f) / zoom}));
        }
        const auto disc = juce::Rectangle<float>(2 * kRadius, 2 * kRadius).withCentre(kCentre);
        {
            const juce::Graphics::ScopedSaveState keep(g);
            if (mode_ == 0) {
                g.setFillType(juce::FillType(field_, juce::AffineTransform::scale(1 / zoom).translated(area.toFloat().getPosition())));
                g.fillEllipse(disc);
            } else {
                g.setOpacity(1);
                g.drawImage(field_, area.toFloat());
            }
        }
        if (mode_ == 0) {
            if (snap_) {
                g.setColour(juce::Colour(kGround));
                for (int i = 0; i < kRings - 1; ++i) g.drawEllipse(juce::Rectangle<float>(2, 2).withCentre(kCentre).expanded(kDisc + kRing * static_cast<float>(i) - 1), 1.0f);
                for (int i = 0; i < tones::kHues; ++i) {
                    const float turn = (static_cast<float>(i) + 0.5f) * juce::MathConstants<float>::twoPi / tones::kHues;
                    g.drawLine({kCentre.getPointOnCircumference(kDisc, turn), kCentre.getPointOnCircumference(kRadius, turn)}, 1.0f);
                }
            }
            g.setColour(juce::Colour(kLine));
            g.drawEllipse(disc, 1.0f);
        } else {
            g.setColour(juce::Colour(kLine));
            g.drawRect(area);
            if (snap_) {
                for (int i = 1; i < tones::kHues; ++i) g.fillRect(area.getX() + juce::roundToInt(static_cast<float>(i) * 243.0f / tones::kHues), area.getY(), 1, area.getHeight());
                for (int i = 1; i < kRings; ++i) g.fillRect(area.getX(), area.getY() + juce::roundToInt(static_cast<float>(i) * 243.0f / kRings), area.getWidth(), 1);
            }
        }
        mark(g, markAt());
    }
    juce::Point<float> markAt() const {
        if (mode_ == 0) {
            const float far = !snap_ ? tone_.saturation / tones::kTop * kRadius : tone_.saturation < 1 ? 0 : kDisc + kRing * (tone_.saturation / tones::kSaturationStep - 0.5f);
            return kCentre.getPointOnCircumference(far, juce::degreesToRadians(tone_.hue));
        }
        const auto r = areaOf(Spot::Field).toFloat().reduced(1);
        if (!snap_) return {r.getX() + tone_.hue / 360 * r.getWidth(), r.getBottom() - tone_.saturation / tones::kTop * r.getHeight()};
        const float column = std::fmod(std::floor((tone_.hue + 18.75f) / tones::kHueStep), static_cast<float>(tones::kHues));
        const float row = juce::jlimit(0.0f, static_cast<float>(kRings - 1), static_cast<float>(kRings) - tone_.saturation / tones::kSaturationStep);
        return {r.getX() + (column + 0.5f) * r.getWidth() / tones::kHues, r.getY() + (row + 0.5f) * r.getHeight() / kRings};
    }
    static void mark(juce::Graphics& g, juce::Point<float> at) {
        g.setColour(juce::Colour(0xd8101214));
        g.drawEllipse(juce::Rectangle<float>(9.4f, 9.4f).withCentre(at), 1.3f);
    }
    void paintLight(juce::Graphics& g) const {
        const auto area = areaOf(Spot::Light), in = area.reduced(1);
        g.setColour(juce::Colour(kLine));
        g.fillRect(area);
        for (int y = 0; y < in.getHeight(); ++y) {
            auto t = tone_;
            t.light = (1 - (static_cast<float>(y) + 0.5f) / static_cast<float>(in.getHeight())) * tones::kTop;
            const auto c = tones::colourOf(t);
            g.setColour(lock_ && (t.light < tones::kDark - 0.5f || t.light > tones::kBright - 1) ? tones::faded(c, kLightGrey) : c);
            g.fillRect(in.getX(), in.getY() + y, in.getWidth(), 1);
        }
        mark(g, {static_cast<float>(area.getCentreX()) + 0.5f, static_cast<float>(in.getBottom()) - tone_.light / tones::kTop * static_cast<float>(in.getHeight())});
    }
    void paintReady(juce::Graphics& g) const {
        const auto area = readyArea(), in = area.reduced(1);
        g.setColour(juce::Colour(kLine));
        g.fillRect(area);
        const auto column = [&](int i) { return in.getX() + i * in.getWidth() / tones::kReadyColumns; };
        const auto row = [&](int i) { return in.getY() + i * in.getHeight() / tones::kReadyRows; };
        for (int y = 0; y < tones::kReadyRows; ++y)
            for (int x = 0; x < tones::kReadyColumns; ++x) {
                g.setColour(tones::ready(x, y));
                g.fillRect(juce::Rectangle<int>::leftTopRightBottom(column(x), row(y), column(x + 1), row(y + 1)));
            }
    }

    // ---------------- os botões e a amostra ----------------
    /** Os três jeitos de escolher; só o de agora fica colorido. */
    void paintModes(juce::Graphics& g) const {
        const auto tint = [](juce::Colour c, bool on) { return on ? c : tones::faded(c, 1); };
        {
            const auto c = areaOf(Spot::Circle).toFloat().getCentre() + juce::Point<float>(-0.5f, -0.7f);
            const bool on = mode_ == 0;
            for (int i = 0; i < 48; ++i) {
                juce::Path slice;
                slice.addPieSegment(juce::Rectangle<float>(16, 16).withCentre(c), static_cast<float>(i) * juce::MathConstants<float>::pi / 24 - 0.02f, static_cast<float>(i + 1) * juce::MathConstants<float>::pi / 24 + 0.02f, 0);
                g.setGradientFill({juce::Colours::white, c.x, c.y, tint(tones::wheel(static_cast<float>(i) * 7.5f, 1), on), c.x, c.y - 6.5f, true});
                g.fillPath(slice);
            }
            g.setColour(juce::Colour(kLine));
            g.drawEllipse(juce::Rectangle<float>(16, 16).withCentre(c), 1);
        }
        {
            const auto r = juce::Rectangle<int>(52, 45, 17, 17);
            g.setColour(juce::Colour(kLine));
            g.fillRect(r);
            for (int x = 1; x < 16; ++x) {
                const auto c = tint(tones::wheel(static_cast<float>(x - 1) * 24, 1), mode_ == 1);
                g.setGradientFill({c.interpolatedWith(juce::Colours::white, 0.2f), 0, 46, c.interpolatedWith(juce::Colours::grey, 0.6f), 0, 61, false});
                g.fillRect(r.getX() + x, r.getY() + 1, 1, 15);
            }
        }
        {
            const auto r = juce::Rectangle<int>(81, 45, 17, 17);
            g.setColour(juce::Colour(kLine));
            g.fillRect(r);
            for (int i = 0; i < 16; ++i) {
                const int x = i % 4, y = i / 4;
                const auto c = x == 0 ? tones::wheel(static_cast<float>(i) * 22.5f, 1).darker(0.4f) : tones::wheel(static_cast<float>(x * 90 + y * 30), 0.55f + 0.15f * static_cast<float>(y));
                const auto grey = static_cast<juce::uint8>(i == 0 ? 0 : juce::jmin(255, 30 + x * 45 + (y * 53) % 120));
                g.setColour(mode_ == 2 ? c : juce::Colour(grey, grey, grey));
                g.fillRect(r.getX() + 1 + x * 4, r.getY() + 1 + y * 4, 3, 3);
            }
        }
        for (const auto s : {Spot::Circle, Spot::Box, Spot::Ready})
            if (hot_ == s) theme::drawHalo(g, areaOf(s).toFloat(), juce::Colour(0xffff5d54));
        if (mode_ == 2) return;
        theme::drawIcon(g, "magnet", areaOf(Spot::Snap).toFloat().translated(0, -0.5f), snap_ ? theme::kMagnet : theme::kIconInk, 16);
        theme::drawIcon(g, "lock", areaOf(Spot::Lock).toFloat().translated(0, -0.5f), lock_ ? theme::kTitleLit : theme::kIconInk, 18);
        g.setColour(juce::Colour(kGround).withAlpha(0.8f)); // o buraco da chave
        g.fillRect(juce::Rectangle<float>(1.6f, 3).withCentre({313, 57}));
        if (hot_ == Spot::Snap) theme::drawHalo(g, areaOf(hot_).toFloat(), theme::kMagnet);
        if (hot_ == Spot::Lock) theme::drawHalo(g, areaOf(hot_).toFloat(), theme::kTitleLit);
    }
    void paintRecent(juce::Graphics& g) const {
        const auto all = tones::recent();
        const auto from = areaOf(Spot::Recent).getPosition();
        for (int i = 0; i < tones::kRecent; ++i) {
            const juce::Rectangle<int> r(from.x + i % 5 * 34, from.y + i / 5 * 20, 32, 18);
            g.setColour(juce::Colour(kLine));
            g.fillRect(r);
            g.setColour(juce::Colour(all[static_cast<size_t>(i)]));
            g.fillRect(r.reduced(1));
        }
    }
    void paintKeys(juce::Graphics& g) const {
        const auto all = areaOf(Spot::Dice).getUnion(areaOf(Spot::Plain)).toFloat();
        const auto shape = [&](float in) {
            const auto r = all.reduced(in);
            juce::Path p;
            p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 9 - in, 9 - in, true, false, true, false);
            return p;
        };
        g.setColour(juce::Colour(0xff1f282e));
        g.fillPath(shape(0));
        g.setGradientFill({juce::Colour(0xff40464a), 0, all.getY() + 1, juce::Colour(0xff2c3236), 0, all.getBottom() - 1, false});
        g.fillPath(shape(1));
        g.setGradientFill({juce::Colour(0xff34393d), 0, all.getY() + 2, juce::Colour(0xff262c30), 0, all.getBottom() - 2, false});
        g.fillPath(shape(2));
        for (const auto s : {Spot::Html, Spot::Plain}) {
            const auto x = static_cast<float>(areaOf(s).getX());
            g.setColour(juce::Colour(0xff1f282e));
            g.fillRect(x - 0.5f, all.getY() + 1, 1.0f, all.getHeight() - 2);
            g.setColour(juce::Colour(0xff3c4246));
            g.fillRect(x + 0.5f, all.getY() + 1, 1.0f, all.getHeight() - 3);
        }
        const auto ink = [&](Spot s) { return hot_ == s ? juce::Colours::white : juce::Colour(0xffc8cfd3); };
        const auto dice = juce::Rectangle<float>(12, 12).withCentre({253.5f, 353.5f});
        g.setColour(ink(Spot::Dice));
        g.fillRoundedRectangle(dice, 2.4f);
        g.setColour(juce::Colour(0xff2b3135));
        for (const float at : {-3.0f, 0.0f, 3.0f}) g.fillEllipse(juce::Rectangle<float>(2, 2).withCentre(dice.getCentre() + juce::Point<float>(at, -at)));
        g.setFont(theme::medium(12.6f));
        for (const auto& [s, text] : {std::pair{Spot::Html, "#"}, std::pair{Spot::Plain, "D"}}) {
            g.setColour(ink(s));
            theme::drawText(g, text, areaOf(s).withTrimmedBottom(1), juce::Justification::centred, false);
        }
    }
    void paintSample(juce::Graphics& g) const {
        const auto r = areaOf(Spot::Sample);
        g.setColour(juce::Colour(kLine));
        g.fillRect(r);
        const auto in = r.reduced(1);
        g.setColour(now_);
        g.fillRect(in);
        g.setColour(safeColour());
        g.fillRect(in.withTrimmedLeft(in.getWidth() / 2));
        g.setColour(now_.getPerceivedBrightness() > 0.7f ? juce::Colour(0xff1c2226) : juce::Colour(0xc8ffffff));
        const auto face = theme::medium(11.2f);
        g.setFont(face);
        auto words = juce::StringArray::fromTokens(tones::nameOf(now_), " ", {});
        juce::StringArray lines{words[0]};
        for (int i = 1; i < words.size(); ++i) {
            const auto longer = lines[lines.size() - 1] + " " + words[i];
            if (juce::GlyphArrangement::getStringWidth(face, longer) <= 84) lines.set(lines.size() - 1, longer);
            else lines.add(words[i]);
        }
        for (int i = 0; i < juce::jmin(3, lines.size()); ++i) theme::drawText(g, lines[i], r.getX(), r.getY() + 16 + i * 15, r.getWidth(), 18, juce::Justification::centred, false);
        theme::drawText(g, "#" + now_.toDisplayString(false), r.getX(), r.getY() + (lines.size() > 2 ? 61 : lines.size() > 1 ? 54 : 46), r.getWidth(), 18, juce::Justification::centred, false);
    }

    juce::Colour first_, now_;
    std::function<void(juce::Colour)> done_;
    tones::Tone tone_;
    int mode_ = 0;
    bool snap_ = true, lock_ = true, accepted_ = false;
    Spot hot_ = Spot::None, held_ = Spot::None;
    juce::Image field_;
    std::array<NumberBox, 6> boxes_{NumberBox(NumberBox::Style::Red), NumberBox(NumberBox::Style::Red), NumberBox(NumberBox::Style::Red), NumberBox(NumberBox::Style::Red), NumberBox(NumberBox::Style::Red), NumberBox(NumberBox::Style::Red)};
    parts::EndButton reset_{"Restaurar¦ferramenta", false}, accept_{"Aceitar", true};
    NameBox typing_;
};
