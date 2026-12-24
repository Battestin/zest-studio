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
inline void sunken(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill, juce::Colour edge = juce::Colour(0xff2f383d)) {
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

/** Nome do projeto em cima, dica do que está sob o mouse embaixo, atalho à direita. */
class HintPanel final : public Panel {
public:
    HintPanel() { getProperties().set("menu", true); }
    void show(const juce::String& project, const juce::String& hint, const juce::String& shortcut, bool menu) {
        if (project == project_ && hint == hint_ && shortcut == shortcut_ && menu == menu_) return;
        project_ = project, hint_ = hint, shortcut_ = shortcut, menu_ = menu;
        repaint();
    }
    const juce::String& hint() const { return hint_; }
    void paint(juce::Graphics& g) override {
        sunken(g, getLocalBounds(), theme::hint);
        auto r = getLocalBounds().reduced(5, 2);
        if (menu_) { // há um menu no botão direito
            theme::drawIcon(g, "mouse", r.removeFromRight(16).removeFromBottom(18).toFloat(), theme::text.withAlpha(0.75f), 16);
        }
        const auto top = r.removeFromTop(r.getHeight() / 2);
        g.setFont(theme::font(11.5f));
        g.setColour(theme::text.withAlpha(0.72f));
        g.drawText(project_, top.withTrimmedLeft(4), juce::Justification::centredLeft, true);
        g.setColour(theme::text.withAlpha(0.6f));
        float room = static_cast<float>(r.getWidth());
        if (shortcut_.isNotEmpty()) {
            const float w = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), shortcut_) + 4;
            g.drawText(shortcut_, r.withTrimmedLeft(r.getWidth() - juce::roundToInt(w)), juce::Justification::centredRight, false);
            room -= w + 6;
        }
        g.setColour(theme::text);
        g.drawFittedText(hint_, r.withWidth(juce::jmax(20, juce::roundToInt(room))).withTrimmedLeft(4), juce::Justification::centredLeft, 1, 0.75f);
    }

private:
    juce::String project_, hint_, shortcut_;
    bool menu_ = false;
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
        sunken(g, getLocalBounds(), theme::lcd, juce::Colour(0xff435255));
        const auto big = theme::narrow(33.5f).withHorizontalScale(0.78f), small = theme::narrow(23.0f).withHorizontalScale(0.95f);
        const auto r = getLocalBounds().toFloat().reduced(4, 0);
        const float tail = juce::GlyphArrangement::getStringWidth(small, tail_), wide = juce::GlyphArrangement::getStringWidth(big, main_);
        g.setColour(theme::lcdText);
        const float base = r.getCentreY() + 12.5f; // as duas letras apoiam na mesma linha
        const float x = r.getRight() - 6 - tail;
        g.setFont(small);
        g.drawSingleLineText(tail_, juce::roundToInt(x), juce::roundToInt(base));
        g.setFont(big);
        g.drawSingleLineText(main_, juce::roundToInt(x - wide - 1), juce::roundToInt(base));
        g.setFont(theme::font(8));
        g.setColour(theme::lcdText.withAlpha(0.45f));
        g.drawText(unit_, getLocalBounds().reduced(4, 3), juce::Justification::topLeft, false);
    }

private:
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
        g.setFont(theme::narrow(18));
        g.drawFittedText(chord_.isEmpty() ? juce::String("---") : chord_, getLocalBounds().reduced(4, 0), juce::Justification::centred, 1, 0.7f);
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
        const auto box = getLocalBounds().withHeight(24);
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
        theme::drawIcon(g, "eye", {static_cast<float>(getWidth()) - 16, 24, 14, 11}, hot ? juce::Colour(0xffff6a4d) : juce::Colour(0xff39434a), 12);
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
        const auto r = getLocalBounds();
        sunken(g, r, juce::Colour(0xff30383d));
        const auto graph = r.withWidth(86).reduced(1).toFloat();
        const int n = static_cast<int>(graph.getWidth());
        g.setColour(cpu_ > 0.85f ? juce::Colour(0xffff6a4d) : juce::Colour(0xffa9b6bd));
        for (int i = 0; i < n; ++i) {
            const auto past = (at_ - n + i + static_cast<int>(history_.size()) * 4) % static_cast<int>(history_.size());
            const float h = juce::jlimit(0.0f, 1.0f, history_[static_cast<size_t>(past)]) * graph.getHeight();
            g.fillRect(graph.getX() + static_cast<float>(i), graph.getBottom() - juce::jmax(1.0f, h), 1.0f, juce::jmax(1.0f, h));
        }
        g.setColour(theme::line);
        g.fillRect(r.getX() + 86, r.getY(), 1, r.getHeight());
        auto right = r.withTrimmedLeft(88).reduced(2, 1);
        theme::drawIcon(g, "chip", right.withWidth(12).toFloat(), juce::Colour(0xff64717a), 10);
        g.setFont(theme::font(11));
        g.setColour(theme::text);
        auto top = right.removeFromTop(right.getHeight() / 2);
        g.drawText(memory_ > 0 ? juce::String(memory_) + " MB" : juce::String(juce::roundToInt(cpu_ * 100)) + "%", top, juce::Justification::centredRight, false);
        theme::drawIcon(g, "voices", right.removeFromRight(15).toFloat(), juce::Colour(0xff64717a), 13);
        g.setColour(theme::text);
        g.drawText(juce::String(voices_), right.withTrimmedRight(3), juce::Justification::centredRight, false);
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
        sunken(g, getLocalBounds(), theme::lcd, juce::Colour(0xff435255));
        auto r = getLocalBounds().reduced(4, 2);
        g.setFont(theme::font(10.5f));
        g.setColour(theme::lcdText);
        g.drawFittedText(first_, r.removeFromTop(r.getHeight() / 2), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour(theme::lcdText.withAlpha(0.7f));
        g.drawFittedText(second_, r, juce::Justification::centredLeft, 1, 0.75f);
    }

private:
    juce::String first_, second_;
};

/** Seis tracinhos: por aqui se arrasta a janela. */
inline void drawGrip(juce::Graphics& g, int x, int y) {
    g.setColour(juce::Colour(0xff434c53));
    for (int i = 0; i < 8; ++i) g.fillRect(x, y + i * 4, 9, 1);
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
