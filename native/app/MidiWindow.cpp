#include "MidiWindow.hpp"
#include "Prefs.hpp"
#include "ToolParts.hpp"

using theme::utf8;

namespace {

/** Os 16 canais: um clique troca, arrastar pinta os outros do mesmo jeito. */
class Channels final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kWide = 25, kHigh = 21;
    explicit Channels(juce::uint32& on) : on_(on) { setWantsKeyboardFocus(false); }

    void paint(juce::Graphics& g) override {
        g.setFont(theme::font(11.2f));
        for (const bool lit : {false, true}) // as acesas por cima: a borda delas entra nas vizinhas
            for (int i = 0; i < 16; ++i) {
                if (has(i) != lit) continue;
                const auto cell = juce::Rectangle<int>(i % 8 * kWide, i / 8 * kHigh, kWide + 1, kHigh + 1);
                g.setColour(juce::Colour(lit ? 0xff4f5f4c : 0xff30393f));
                g.fillRect(cell.reduced(1));
                if (lit) {
                    g.setColour(juce::Colour(0xff89b052));
                    g.drawRect(cell);
                }
                g.setColour(juce::Colour(lit ? 0xffb2dc85 : 0xffa8b1b6));
                theme::drawText(g, juce::String(i + 1), cell.withTrimmedBottom(1), juce::Justification::centred, false);
            }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int i = at(e);
        if (i < 0) return;
        paint_ = !has(i);
        put(i);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (const int i = at(e); i >= 0) put(i);
    }
    juce::String getTooltip() override { return i18n::tr(utf8("Apague os canais MIDI que não devem entrar")); }

private:
    bool has(int i) const { return ((on_ >> i) & 1u) != 0; }
    void put(int i) {
        if (has(i) == paint_) return;
        on_ ^= 1u << i;
        repaint();
    }
    static int at(const juce::MouseEvent& e) {
        const int x = e.x / kWide, y = e.y / kHigh;
        return e.x >= 0 && e.y >= 0 && x < 8 && y < 2 ? y * 8 + x : -1;
    }
    juce::uint32& on_;
    bool paint_ = false;
};

class MidiWindow final : public Dialog {
public:
    MidiWindow(const midi::Song& song, midi::Pick start, bool score, std::function<void(midi::Pick)> done)
        : Dialog(utf8("Importar MIDI¦janela")), pick_(start), done_(std::move(done)), channels_(pick_.channels) {
        setSize(386, 291);
        addAndMakeVisible(group_);

        group_.label("Quais pistas importar?", 160, 56);
        for (int t = 0; t < song.tracks.size(); ++t) names_.add(juce::String(t + 1) + ". " + (song.tracks[t].isNotEmpty() ? song.tracks[t] : i18n::tr("Pista") + " " + juce::String(t + 1)));
        tracks_.plain = true;
        tracks_.setText(trackText());
        tracks_.fill = [this](MenuBuilder& m) {
            m.pick("Todas as pistas", pick_.track < 0, "", [this] { choose(-1); }).line();
            for (int t = 0; t < names_.size(); ++t) m.pick(names_[t], pick_.track == t, "", [this, t] { choose(t); });
        };
        group_.add(tracks_, {167, 45, 203, 23});

        group_.label("Quais canais importar?", 160, 100);
        group_.add(channels_, {168, 79, 8 * Channels::kWide + 1, 2 * Channels::kHigh + 1});

        if (!score) {
            group_.label("Tipo de canal", 160, 144);
            target_.setText(targetName(pick_.target));
            target_.fill = [this](MenuBuilder& m) {
                for (const auto t : {midi::Pick::Own, midi::Pick::Out})
                    m.pick(targetName(t), pick_.target == t, "", [this, t] {
                        pick_.target = t;
                        target_.setText(targetName(t));
                    });
            };
            group_.add(target_, {167, 133, 203, 23});
            lamp(fresh_, pick_.fresh, 0, 0), lamp(perTrack_, pick_.perTrack, 1, 0), lamp(mixer_, pick_.mixer, 1, 1);
        } else {
            lamp(blend_, pick_.blend, 0, 0);
        }
        lamp(realign_, pick_.realign, 0, 1), lamp(meters_, pick_.meters, 0, 2), lamp(zero_, pick_.zero, 1, 2);

        parts::prepareButton(accept_, "Aceitar", "", "");
        accept_.setBounds(311, 251, 68, 33);
        accept_.onClick = [this] {
            const auto finish = done_;
            const auto pick = pick_;
            dismiss();
            if (finish) finish(pick);
        };
        addAndMakeVisible(accept_);
        onEnter = [this] { accept_.onClick(); };
    }

private:
    static const char* targetName(midi::Pick::Target t) { return t == midi::Pick::Own ? "Instrumentos do Zest" : "Saída MIDI"; }
    juce::String trackText() const { return pick_.track < 0 ? juce::String("Todas as pistas") : names_[pick_.track]; }
    void choose(int track) {
        pick_.track = track;
        tracks_.setText(trackText());
    }
    void lamp(parts::Lamp& l, bool& value, int column, int row) {
        l.set(value);
        l.onClick = [&l, &value] { l.set(value = !value); };
        l.place(column == 0 ? 21 : 176, 182 + 21 * row);
        group_.add(l, l.getBounds());
    }

    midi::Pick pick_;
    std::function<void(midi::Pick)> done_;
    juce::StringArray names_;
    parts::Section group_{"", parts::Section::Head::None, {7, 28, 372, 217}};
    parts::ListField tracks_{""}, target_{""};
    Channels channels_;
    parts::Lamp fresh_{"Começar um projeto novo", "Começar do zero ou juntar com o projeto aberto?"},
        realign_{"Tirar o silêncio inicial", "Tira o silêncio que houver no começo"},
        meters_{"Importar os compassos", "Traz as mudanças de compasso para o piano roll"},
        perTrack_{"Criar um canal por pista", "Um canal por pista ou por canal MIDI?"},
        mixer_{"Pôr os canais novos no mixer", "Liga os canais novos a canais seguidos do mixer"},
        zero_{"Importar notas com força zero", "Não trata a nota com força zero como o fim de outra nota"},
        blend_{"Juntar com o que já existe", "Mantém as notas que já estão no canal"};
    juce::TextButton accept_;
};

} // namespace

std::unique_ptr<Dialog> makeMidiWindow(const midi::Song& song, midi::Pick start, bool score, std::function<void(midi::Pick)> done) {
    return std::make_unique<MidiWindow>(song, start, score, std::move(done));
}

bool midi::asks(const Song& song, juce::ModifierKeys mods) {
    const int held = mods.isAltDown() ? 4 : mods.isShiftDown() ? 2 : 0;
    const auto is = [held](Ask which) { return prefs::number(kAskKeys[which], kAskMods[which]) == held; };
    return is(Always) || (!is(Never) && song.mixed());
}
