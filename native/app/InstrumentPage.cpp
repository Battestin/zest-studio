// Os controles próprios de cada instrumento embutido, e o botão que abre a janela de um plugin.
#include "ChannelWindow.hpp"

using theme::utf8;
using zest::Channel;
using zest::Instrument;

namespace {
constexpr int kTop = 52, kBox = 102; // onde a primeira fila começa e a altura de cada caixa
constexpr juce::uint32 kSound = 0xff4bebff, kLevel = 0xff47f49a, kFilter = 0xffd7f045, kSwing = 0xfffb9f49, kPlain = 0xffffa830;

/** Os que cobrem uma faixa grande giram por proporção, não por soma. */
Law lawOf(const Param& p) {
    const bool wide = p.unit == zest::Unit::Hertz || p.unit == zest::Unit::Millis;
    return p.low > 0 && (wide || p.high / p.low > 40) ? Law::Geometric : Law::Straight;
}
} // namespace

/** O que está montado: o tipo e, onde a tela muda com ele, o modo. */
int InstrumentPage::kind() const {
    const auto& c = channel();
    const int extra = c.config.type == Instrument::External ? c.plugin.startsWith("midi:") : c.config.type == Instrument::Sampler ? static_cast<int>(c.config.sampleMode) : 0;
    return static_cast<int>(c.config.type) * 10 + extra;
}

juce::Point<int> InstrumentPage::fullSize() const { return {557, config().type == Instrument::Synth ? kTop + 2 * (kBox + 6) : kTop + kBox + 6}; }

void InstrumentPage::refresh() {
    if (kind() != built_) build();
    ChannelPage::refresh();
}

void InstrumentPage::build() {
    built_ = kind();
    clear();
    knobs_.clear();
    captions_.clear();
    boxes_.clear();
    const auto type = config().type;
    std::vector<const Param*> all;
    for (const auto& p : instrumentParams())
        if (belongs(p, config())) all.push_back(&p);
    knobs_.resize(all.size());
    // uma caixa com os controles de `from` a `to`, em fila, o primeiro com o centro em `x`
    const auto row = [&](std::initializer_list<int> which, int x, int y, juce::uint32 colour) {
        for (const int i : which) {
            const auto& p = *all[static_cast<size_t>(i)];
            auto& d = dial((juce::String::fromUTF8(p.label) + ":").toRawUTF8(), p.field, x, y + 42, 34, colour, lawOf(p));
            if (p.field == fields::own<&Channel::unison>) { // quantas vozes
                d.slider.setRange(p.low, p.high, 1);
                d.format = [](double v) { return juce::String(juce::roundToInt(v)); };
            }
            knobs_[static_cast<size_t>(i)] = &d;
            captions_.push_back({{x, y + 72}, juce::String::fromUTF8(p.label)});
            x += 52;
        }
    };
    const auto box = [&](int x, int y, int width, const char* name, const char* text = "") { boxes_.push_back({{x, y, width, kBox}, utf8(name), utf8(text)}); };

    if (type == Instrument::External) {
        const bool out = channel().plugin.startsWith("midi:");
        box(6, kTop, 546, out ? "Saída MIDI" : "Plugin", out ? "As notas saem pela porta escolhida no sincronismo" : "");
        if (!out) button("Abrir a janela do plugin", "", "Abrir a janela do plugin", {16, kTop + 34, 170, 28}).onClick = [this] { if (window_.onOpenPlugin) window_.onOpenPlugin(); };
        return;
    }
    if (type == Instrument::Sampler) {
        box(6, kTop, 176, "Como tocar");
        list("Como o áudio toca. O loop e as fatias são marcados no editor de áudio", {15, kTop + 34, 158, 23}, [this] {
            return config().sampleMode == zest::SampleMode::Slices ? juce::String("Uma fatia por tecla") : juce::String("Granular");
        }, [this](MenuBuilder& m) {
            const std::pair<const char*, zest::SampleMode> modes[] = {{"Áudio inteiro", zest::SampleMode::Whole}, {"Uma fatia por tecla", zest::SampleMode::Slices}, {"Granular", zest::SampleMode::Granular}};
            for (const auto& [name, mode] : modes) m.radio(utf8(name), config().sampleMode == mode, [this, mode = mode] { change([&] { config().sampleMode = mode; }); });
        });
        button("Editar áudio", "", "Abrir o editor de áudio", {15, kTop + 66, 158, 24}).onClick = [this] { if (window_.onEditSample) window_.onEditSample(); };
        if (all.empty()) {
            box(188, kTop, 364, "Fatias", "Cada tecla, a partir da nota base, toca uma fatia. Elas aparecem na forma de onda da aba de áudio");
        } else {
            box(188, kTop, 208, "Envelope");
            row({0, 1, 2, 3}, 214, kTop, kLevel);
            box(402, kTop, 150, "Grãos");
            row({4, 5, 6}, 425, kTop, kSound);
        }
        return;
    }
    if (type == Instrument::Synth) {
        const auto choose = [this](const char* hint, int x, int y, std::vector<const char*> names, std::function<int()> now, std::function<void(int)> pick) {
            list(hint, {x, y, 104, 23}, [names, now] { return utf8(names[static_cast<size_t>(juce::jlimit(0, static_cast<int>(names.size()) - 1, now()))]); }, [this, names, now, pick](MenuBuilder& m) {
                for (int i = 0; i < static_cast<int>(names.size()); ++i) m.radio(utf8(names[static_cast<size_t>(i)]), now() == i, [this, pick, i] { change([&] { pick(i); }); });
            });
        };
        box(6, kTop, 336, "Oscilador");
        choose("Forma de onda", 15, kTop + 32, {"Serra", "Quadrada", "Senoide", "Triangular", "Wavetable"}, [this] { return static_cast<int>(config().wave); },
               [this](int i) { config().wave = static_cast<zest::Wave>(i); });
        row({6, 7, 8, 12}, 150, kTop, kSound);
        box(348, kTop, 204, "Envelope");
        row({0, 1, 2, 3}, 374, kTop, kLevel);
        box(6, kTop + kBox + 6, 290, "Filtro");
        filterList({15, kTop + kBox + 38, 104, 23});
        row({4, 5, 9}, 150, kTop + kBox + 6, kFilter);
        box(302, kTop + kBox + 6, 250, "LFO");
        choose("O que o LFO fica mexendo", 311, kTop + kBox + 38, {"Desligado", "Filtro", "Afinação", "Volume", "Wavetable"}, [this] { return config().lfoTarget; }, [this](int i) {
            config().lfoTarget = i;
            if (i != 0 && config().lfoDepth <= 0) config().lfoDepth = 0.4f; // para já se ouvir
        });
        row({10, 11}, 446, kTop + kBox + 6, kSwing);
        return;
    }
    const auto name = instrumentName(type);
    box(6, kTop, 546, name.toRawUTF8(), all.empty() ? "Sem ajustes próprios: o som muda nas abas de envelopes e de funções diversas" : "");
    for (int i = 0; i < static_cast<int>(all.size()); ++i) row({i}, 40 + i * 62, kTop, kPlain);
}

void InstrumentPage::paint(juce::Graphics& g) {
    for (const auto& b : boxes_) {
        const auto name = i18n::tr(b.name);
        parts::drawGroup(g, b.area, b.area.getX() + juce::roundToInt(juce::GlyphArrangement::getStringWidth(parts::labelFont(), name)) + 9, name);
        if (b.text.isEmpty()) continue;
        g.setColour(theme::darkInk.withAlpha(0.7f));
        g.setFont(theme::font(11.2f));
        g.drawFittedText(i18n::tr(b.text), b.area.withTrimmedTop(24).reduced(10, 4), juce::Justification::centredLeft, 3);
    }
    if (config().type == Instrument::External && !channel().plugin.startsWith("midi:")) parts::drawLabel(g, channel().pluginName, 200, kTop + 48);
    for (const auto& [at, text] : captions_) parts::drawLabel(g, text, at.x, at.y, juce::Justification::centred, parts::captionFont());
}
