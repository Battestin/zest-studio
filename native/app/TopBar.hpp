// As peças da barra de cima: painel de dicas, relógio, acorde, osciloscópio, medidor e CPU.
// Quem coloca cada uma no lugar é o Toolbar.cpp.
#pragma once
#include "Look.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <functional>

namespace topbar {

/** Moldura escura e afundada dos painéis. */
inline void sunken(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill, juce::Colour edge = juce::Colour(0xff2f373c)) {
    g.setColour(fill);
    g.fillRect(r);
    g.setColour(edge);
    g.drawRect(r);
}

/** Um clique (esquerdo ou direito) num painel: abre o menu dele. */
class Panel : public juce::Component, public juce::SettableTooltipClient {
public:
    std::function<void()> onClick, onMenu;
    void mouseUp(const juce::MouseEvent& e) override {
        if (!e.mouseWasClicked() || !getLocalBounds().contains(e.getPosition())) return;
        if (e.mods.isPopupMenu()) {
            if (onMenu) onMenu();
        } else if (onClick) {
            onClick();
        }
    }
};

/** Nome do projeto em cima, dica do que está sob o mouse embaixo, atalho e símbolos à direita. */
class HintPanel final : public Panel {
public:
    /** O que dá para fazer ali: um símbolo para cada coisa. */
    enum Sign { None, Menu, Record };
    HintPanel() { getProperties().set("menu", true); }
    void show(const juce::String& project, const juce::String& hint, const juce::String& shortcut, Sign sign) {
        if (project == project_ && hint == hint_ && shortcut == shortcut_ && sign == sign_) return;
        project_ = project, hint_ = hint, shortcut_ = shortcut, sign_ = sign;
        repaint();
    }
    const juce::String& hint() const { return hint_; }
    /** A luz do canto pisca quando chega algo do teclado ou da mesa MIDI. */
    void blink(juce::Colour colour) {
        if (colour == light_) return;
        light_ = colour;
        repaint(getWidth() - 20, 0, 20, getHeight());
    }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::hint);
        const auto w = static_cast<float>(getWidth());
        drawPlug(g, {w - 16.5f, 13});
        float right = w - 20.5f, top = right + 4; // até onde vão as letras de baixo e as de cima
        if (sign_ == Menu) {
            drawMouse(g, {right - 14, 6});
            right -= 17;
            top = right;
        } else if (sign_ == Record) { // dá para gravar o movimento
            g.setColour(juce::Colour(0xfff04140));
            g.fillEllipse(right - 7.5f, 21, 7, 7);
            right -= 11;
        }
        const auto face = theme::medium(11.2f);
        g.setColour(juce::Colour(0xffd8e0e4));
        theme::Lines::start(face, project_, top - 5).draw(g, 2.4f, 13);
        float room = right - 4;
        if (shortcut_.isNotEmpty()) {
            const theme::Line keys(face, shortcut_, theme::Line::kLoose);
            g.setColour(juce::Colour(0xffb6bec2));
            keys.draw(g, right - keys.width(), 27);
            room -= keys.width() + 6;
        }
        g.setColour(juce::Colour(0xffe1e9ed));
        const auto wide = face.withExtraKerningFactor(0.0145f); // as letras da dica são um pouco mais soltas
        const theme::Line whole(wide, hint_, theme::Line::kLoose);
        (whole.width() <= room ? whole : theme::Lines::fit(face.withHorizontalScale(0.85f), hint_, room)).draw(g, 2.7f, 27);
    }

private:
    void drawPlug(juce::Graphics& g, juce::Point<float> p) const {
        const auto body = light_.isTransparent() ? juce::Colour(0xff676f74) : light_;
        juce::Path shape;
        shape.addRoundedRectangle(p.x + 2.2f, p.y, 8.6f, 14, 4.2f, 2);
        shape.addEllipse(p.x, p.y + 9, 13, 7);
        g.setColour(body);
        g.fillPath(shape);
        g.setColour(theme::hint);
        g.fillEllipse(p.x + 3.8f, p.y + 1, 5.4f, 2);
        g.setColour(theme::hint.withAlpha(0.45f));
        g.fillRect(p.x + 4.2f, p.y + 4, 2.0f, 8.0f);
        g.fillRect(p.x + 7.2f, p.y + 4, 2.0f, 8.0f);
    }
    /** Um mouse com o botão direito apagado: ali o clique direito abre alguma coisa. */
    static void drawMouse(juce::Graphics& g, juce::Point<float> p) {
        static const auto shape = [] {
            auto path = juce::Drawable::parseSVGPath("M1 9.5C1 6.7 2.8 5 6.4 4.8V11H1z M7.6 4.8c3.4.2 5.4 1.9 5.4 4.7V11H7.6z M8.7 6v4h3.2V9.3c0-1.8-1-3-3.2-3.3z M.4 12.2h13.2v5.3c0 3.2-2.4 5-6.6 5s-6.6-1.8-6.6-5z M6.3 4V3C6.3 1.6 5.2 2 5.2.9 5.2.1 6 0 6.8 0L6.9.9c-.6 0-.7 0-.7.2 0 .4 1.2.3 1.2 1.9v1z");
            path.setUsingNonZeroWinding(false);
            return path;
        }();
        g.setColour(juce::Colour(0xffb1b9bd));
        g.fillPath(shape, juce::AffineTransform::translation(p));
    }
    juce::String project_, hint_, shortcut_;
    Sign sign_ = None;
    juce::Colour light_;
};

/** O relógio: compasso:passo:tique ou minuto:segundo:centésimo. */
class TimeDisplay final : public Panel {
public:
    void show(const juce::String& main, const juce::String& tail, const juce::String& unit) {
        if (main == main_ && tail == tail_ && unit == unit_) return;
        main_ = main, tail_ = tail, unit_ = unit;
        repaint();
    }
    juce::String text() const { return main_ + tail_; }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::lcd, juce::Colour(0xff3e5051));
        const auto big = theme::thin(35).withHorizontalScale(0.985f), small = theme::thin(23.8f).withHorizontalScale(0.967f);
        const float base = static_cast<float>(getHeight()) / 2 + 12.5f; // todas as letras apoiam na mesma linha
        g.setColour(juce::Colour(0xffe0f7f8));
        float x = static_cast<float>(getWidth()) - 13;
        const auto part = [&](const juce::Font& face, const juce::String& words, float lift = 0) {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(face, words, 0, base - lift);
            x -= juce::GlyphArrangement::getStringWidth(face, words);
            glyphs.draw(g, juce::AffineTransform::translation(x, 0));
        };
        // do fim para o começo: os centésimos pequenos, e os dois-pontos também, entre os números grandes
        part(small, tail_.substring(1));
        auto rest = main_ + tail_.substring(0, 1);
        while (rest.isNotEmpty()) {
            const bool sign = !juce::CharacterFunctions::isDigit(rest.getLastCharacter());
            int from = rest.length() - 1;
            if (!sign)
                while (from > 0 && juce::CharacterFunctions::isDigit(rest[from - 1])) --from;
            const float gap = sign ? (kSign - juce::GlyphArrangement::getStringWidth(small, rest.substring(from))) / 2 : 0;
            x -= gap;
            part(sign ? small : big, rest.substring(from), sign ? 1.2f : 0.0f);
            x -= gap;
            rest = rest.substring(0, from);
        }
    }

private:
    static constexpr float kSign = 9.2f; // a largura dos dois-pontos
    juce::String main_ = "1:01", tail_ = ":00", unit_;
};

/** O acorde que está soando (das teclas apertadas ou do canal escolhido). */
class ChordDisplay final : public Panel {
public:
    void show(const juce::String& chord) {
        if (chord == chord_) return;
        chord_ = chord;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::hint);
        g.setColour(theme::text);
        if (chord_.isEmpty()) {
            for (int i = 0; i < 3; ++i) g.fillRect(getWidth() / 2 - 6 + i * 5, getHeight() / 2, 4, 1);
            return;
        }
        g.setFont(theme::narrow(18.2f));
        theme::fitText(g, chord_, getLocalBounds().reduced(4, 0), juce::Justification::centred);
    }

private:
    juce::String chord_;
};

/** Amostras do que está saindo, passadas da thread do áudio para a tela sem travar nenhuma das duas. */
struct OutputFeed {
    static constexpr int kSize = 4096;
    std::array<std::atomic<float>, kSize> ring{};
    std::atomic<juce::uint32> written{0};
    std::atomic<float> left{0}, right{0};
    void push(const float* l, const float* r, int count) {
        juce::uint32 at = written.load(std::memory_order_relaxed);
        float pl = left.load(std::memory_order_relaxed), pr = right.load(std::memory_order_relaxed);
        for (int i = 0; i < count; ++i) {
            ring[at++ % kSize].store((l[i] + r[i]) * 0.5f, std::memory_order_relaxed);
            pl = juce::jmax(pl, std::abs(l[i]));
            pr = juce::jmax(pr, std::abs(r[i]));
        }
        left.store(pl, std::memory_order_relaxed);
        right.store(pr, std::memory_order_relaxed);
        written.store(at, std::memory_order_release);
    }
};

/** Osciloscópio pequeno; um clique troca para as barras de frequência. */
class Monitor final : public Panel {
public:
    enum Mode { Wave, Bars };
    explicit Monitor(OutputFeed& feed) : feed_(feed) {
        onClick = [this] { setMode(mode_ == Wave ? Bars : Wave); };
    }
    Mode mode() const { return mode_; }
    void setMode(Mode m) {
        mode_ = m;
        repaint();
    }
    /** `long`: mostra um trecho maior do som. */
    bool longView = false;
    void tick() {
        const auto now = feed_.written.load(std::memory_order_acquire);
        if (now == seen_ && !loud_) return;
        seen_ = now;
        // só redesenha com som (ou uma última vez, para voltar à linha reta)
        float peak = 0;
        for (int i = 0; i < 512; ++i) peak = juce::jmax(peak, std::abs(feed_.ring[(now - 1 - static_cast<juce::uint32>(i)) % OutputFeed::kSize].load(std::memory_order_relaxed)));
        const bool loud = peak > 0.0004f;
        if (loud || loud_) repaint();
        loud_ = loud;
    }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::hint);
        const auto r = getLocalBounds().toFloat().reduced(2);
        const int n = static_cast<int>(r.getWidth());
        const auto end = feed_.written.load(std::memory_order_acquire);
        g.setColour(theme::lcdText.withAlpha(0.85f));
        if (mode_ == Wave) {
            const int hop = longView ? 24 : 8;
            juce::Path p;
            for (int i = 0; i < n; ++i) {
                const float v = feed_.ring[(end - static_cast<juce::uint32>((n - i) * hop)) % OutputFeed::kSize].load(std::memory_order_relaxed);
                const float y = r.getCentreY() - juce::jlimit(-1.0f, 1.0f, v) * r.getHeight() * 0.5f;
                if (i == 0) p.startNewSubPath(r.getX(), y);
                else p.lineTo(r.getX() + static_cast<float>(i), y);
            }
            if (loud_) g.strokePath(p, juce::PathStrokeType(1.1f));
            return;
        }
        // doze faixas, das graves às agudas (Goertzel em 1024 amostras)
        constexpr int bands = 14, window = 1024;
        const float w = r.getWidth() / static_cast<float>(bands);
        for (int b = 0; b < bands; ++b) {
            const float cycles = 2.0f * std::pow(200.0f, static_cast<float>(b) / (bands - 1));
            const float k = 2.0f * std::cos(juce::MathConstants<float>::twoPi * cycles / window);
            float s1 = 0, s2 = 0;
            for (int i = 0; i < window; ++i) {
                const float hann = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i) / window);
                const float s = feed_.ring[(end - static_cast<juce::uint32>(window - i)) % OutputFeed::kSize].load(std::memory_order_relaxed) * hann + k * s1 - s2;
                s2 = s1;
                s1 = s;
            }
            const float power = juce::jmax(0.0f, s1 * s1 + s2 * s2 - k * s1 * s2);
            const float db = 10.0f * std::log10(power / (window * window / 16.0f) + 1e-9f);
            const float h = juce::jlimit(0.0f, 1.0f, (db + 66.0f) / 66.0f) * r.getHeight();
            if (loud_) g.fillRect(r.getX() + static_cast<float>(b) * w + 0.5f, r.getBottom() - h, w - 1.5f, h);
        }
    }

private:
    OutputFeed& feed_;
    Mode mode_ = Wave;
    juce::uint32 seen_ = 0;
    bool loud_ = false;
};

/** Os dois picos da saída, deitados. */
class PeakMeter final : public Panel {
public:
    void tick(OutputFeed& feed) {
        const float l = feed.left.exchange(0), r = feed.right.exchange(0);
        const auto fall = [](float now, float before) { return juce::jmax(now, before * 0.82f < 0.001f ? 0.0f : before * 0.82f); };
        const float nl = fall(l, level_[0]), nr = fall(r, level_[1]);
        if (std::abs(nl - level_[0]) + std::abs(nr - level_[1]) < 0.0005f) return;
        level_[0] = nl, level_[1] = nr;
        if (nl > 1 || nr > 1) clipped_ = juce::Time::getMillisecondCounter();
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto box = getLocalBounds().withHeight(23);
        sunken(g, box, theme::hint);
        const auto r = box.toFloat().reduced(3, 4);
        for (int i = 0; i < 2; ++i) {
            const auto bar = juce::Rectangle<float>(r.getX(), r.getY() + static_cast<float>(i) * (r.getHeight() * 0.5f + 0.5f), r.getWidth(), r.getHeight() * 0.5f - 1);
            const float db = juce::Decibels::gainToDecibels(level_[i], -60.0f);
            const float w = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 66.0f) * bar.getWidth();
            juce::ColourGradient tint(juce::Colour(0xff8fe08a), bar.getX(), 0, juce::Colour(0xffff6a4d), bar.getRight(), 0, false);
            tint.addColour(0.75, juce::Colour(0xffe9e27a));
            g.setGradientFill(tint);
            g.fillRect(bar.withWidth(w));
        }
        const bool hot = clipped_ != 0 && juce::Time::getMillisecondCounter() - clipped_ < 1500;
        static const auto eye = [] {
            auto path = juce::Drawable::parseSVGPath("M0 4.5C1.8 1.6 3.4 0 5.5 0S9.2 1.6 11 4.5C9.2 7.4 7.6 9 5.5 9S1.8 7.4 0 4.5z M1.9 4.5C2.9 6.4 4.2 7.4 5.5 7.4S8.1 6.4 9.1 4.5C8.6 3.2 8 2.3 7.2 1.7c.5 2.4-.7 3.8-2 3.6C3.8 5.1 3.5 3.6 4 1.9 3.2 2.4 2.4 3.3 1.9 4.5z");
            path.setUsingNonZeroWinding(false);
            return path;
        }();
        g.setColour(hot ? juce::Colour(0xffff6a4d) : juce::Colour(0xff373f44));
        g.fillPath(eye, juce::AffineTransform::translation(static_cast<float>(getWidth()) - 14, 25));
    }

private:
    float level_[2] = {0, 0};
    juce::uint32 clipped_ = 0;
};

/** Memória usada pelo app, em MB (0 quando o sistema não informa). */
int memoryInUse();

/** Histórico da CPU, memória e quantas vozes estão tocando. */
class CpuPanel final : public Panel {
public:
    void tick(float cpu, int voices) {
        history_[static_cast<size_t>(at_++) % history_.size()] = cpu;
        cpu_ = cpu;
        voices_ = voices;
        if (++count_ % 30 == 1) memory_ = memoryInUse();
        repaint();
    }
    /** Três partes, três nomes: o gráfico, a memória e as vozes. */
    juce::String getTooltip() override {
        const auto at = getMouseXYRelative();
        if (at.x < 86) return Panel::getTooltip();
        return i18n::tr(at.y < getHeight() / 2 ? juce::String::fromUTF8("Memória em uso") : juce::String("Vozes tocando"));
    }
    void paint(juce::Graphics& g) override {
        const juce::Colour cell(0xff30383d), dim(0xff565e63);
        g.fillAll(juce::Colour(0xff242c31));
        g.setColour(cell);
        for (const auto& r : {juce::Rectangle<int>(1, 2, 84, 13), {1, 16, 84, 16}, {89, 2, 59, 13}, {86, 16, 62, 16}}) g.fillRect(r);
        // o gráfico sobe da linha de baixo; a do meio marca a metade
        const auto line = cpu_ > 0.85f ? juce::Colour(0xffff6a4d) : juce::Colour(0xff949ca0);
        for (int i = 0; i < 84; ++i) {
            const auto past = (at_ - 84 + i + static_cast<int>(history_.size()) * 4) % static_cast<int>(history_.size());
            const int h = juce::roundToInt(juce::jlimit(0.0f, 1.0f, history_[static_cast<size_t>(past)]) * 30);
            g.setColour(line.withMultipliedAlpha(0.55f));
            g.fillRect(1 + i, 32 - h, 1, h);
            g.setColour(line);
            g.fillRect(1 + i, 32 - h, 1, 1);
        }
        g.setColour(dim); // o desenho de um chip
        g.fillRect(89, 17, 5, 7);
        for (const int y : {18, 20, 22}) {
            g.fillRect(87.0f, static_cast<float>(y), 1.6f, 1.0f);
            g.fillRect(94.4f, static_cast<float>(y), 1.6f, 1.0f);
        }
        static const auto mouth = [] {
            auto path = juce::Drawable::parseSVGPath("M0 4.4C1.5 1.6 3.9 0 7.5 0S13.5 1.6 15 4.4C13.5 7.4 11.1 9 7.5 9S1.5 7.4 0 4.4z M2.4 3.7c1.4 2.2 3 3.2 5.1 3.2s3.7-1 5.1-3.2C10.9 2.4 9.3 2 7.5 2.2 5.7 2 4.1 2.4 2.4 3.7z");
            path.setUsingNonZeroWinding(false);
            return path;
        }();
        g.fillPath(mouth, juce::AffineTransform::translation(132, 22));
        g.setColour(juce::Colour(0xffcbd3d7));
        const auto face = theme::narrow(12.6f);
        constexpr float kLoose = theme::Line::kLoose;
        const theme::Line number(face, juce::String(memory_ > 0 ? memory_ : juce::roundToInt(cpu_ * 100)), kLoose), unit(face, memory_ > 0 ? "MB" : "%", kLoose), voices(theme::thin(15.4f).withHorizontalScale(1.075f), juce::String(voices_), kLoose);
        unit.draw(g, 146 - unit.width(), 13);
        number.draw(g, 146 - unit.width() - (memory_ > 0 ? 4.0f : 1.0f) - number.width(), 13);
        voices.draw(g, 129 - voices.width(), 31);
    }

private:
    std::array<float, 96> history_{};
    int at_ = 0, voices_ = 0, memory_ = 0, count_ = 0;
    float cpu_ = 0;
};

/** Duas linhas sobre a placa de som e os aparelhos ligados; o clique abre as configurações. */
class StatusPanel final : public Panel {
public:
    void show(const juce::String& first, const juce::String& second) {
        if (first == first_ && second == second_) return;
        first_ = first, second_ = second;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::lcd, juce::Colour(0xff3d4f50));
        const float room = static_cast<float>(getWidth()) - 9;
        g.setColour(juce::Colour(0xffdaeced));
        theme::Lines::start(theme::font(11.2f), first_, room).draw(g, 5, 13);
        g.setColour(juce::Colour(0xffa9bcbd));
        theme::Lines::start(theme::font(11.2f), second_, room).draw(g, 5, 28);
    }

private:
    juce::String first_, second_;
};

/** Oito tracinhos com uma sombra clara: por aqui se arrasta a janela. */
inline void drawGrip(juce::Graphics& g, int x, int y) {
    for (int i = 0; i < 8; ++i) {
        g.setColour(juce::Colour(0xff495257));
        g.fillRect(x, y + i * 4, 9, 1);
        g.setColour(juce::Colour(0xff616a6f));
        g.fillRect(x + 1, y + i * 4 + 1, 9, 1);
    }
}

/** Separa a dica do atalho: "Metrônomo (Ctrl+M)" vira {"Metrônomo", "Ctrl+M"}. */
inline std::pair<juce::String, juce::String> splitShortcut(const juce::String& tip) {
    if (tip.containsChar('\t')) return {tip.upToFirstOccurrenceOf("\t", false, false), tip.fromFirstOccurrenceOf("\t", false, false)};
    const auto s = tip.trimEnd();
    const int open = s.lastIndexOfChar('(');
    if (!s.endsWithChar(')') || open <= 0) return {s, {}};
    const auto inside = s.substring(open + 1, s.length() - 1);
    const bool key = inside.startsWith("Ctrl") || inside.startsWith("Shift") || inside.startsWith("Alt") || inside.startsWith("PgUp") || inside == "Esc" || inside == "Space" || inside.startsWith("Espa") ||
                     inside.length() == 1 || (inside.length() <= 3 && inside.startsWithChar('F') && inside.substring(1).containsOnly("0123456789"));
    if (!key) return {s, {}};
    return {s.substring(0, open).trimEnd(), inside};
}

} // namespace topbar

/** Shift, Ctrl e Alt da barra de cima: valem para o próximo clique, para quem usa caneta ou tela de toque. */
namespace touchkeys {
inline int& held() {
    static int flags = 0;
    return flags;
}
/** As teclas de verdade junto com as da barra. */
inline juce::ModifierKeys of(const juce::MouseEvent& e) { return e.mods.withFlags(held()); }
} // namespace touchkeys
