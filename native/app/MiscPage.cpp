// As funções diversas da janela do canal: níveis, polifonia, tempo, o que a força e a tecla mudam, corte,
// arpejador e eco. Nas camadas, no lugar disso, os canais que ela toca.
#include "ChannelWindow.hpp"
#include "Editing.hpp"

using theme::utf8;
using zest::Arpeggio;
using zest::Channel;
using zest::Echo;
using zest::Tracking;

namespace {
constexpr juce::uint32 kPan = 0xff4bebff, kVolume = 0xff47f49a, kModX = 0xffd7f045, kModY = 0xfffb9f49, kPitch = 0xffff4f73, kPlain = 0xffffa830;
constexpr int kDirections[6] = {Arpeggio::Off, Arpeggio::Up, Arpeggio::Down, Arpeggio::Bounce, Arpeggio::Sticky, Arpeggio::Random};

struct EchoPreset {
    const char* name;
    Echo value;
};
/** Os dois primeiros são ecos; os outros engrossam o som. */
const EchoPreset kEchoes[] = {{"Eco - clássico", {0.5f, 0, 0, 0, 0, 3, 4, false, false}},
                              {"Eco - vai e volta", {0.5f, -1, 0, 0, 0, 3, 4, true, false}},
                              {"Gordo - desafinado", {1.75f, 0.25f, 0, 0, 0.03f, 0, 2, false, true}},
                              {"Gordo - mais desafinado", {1.75f, 0.25f, 0, 0, 0.06f, 0, 2, false, true}},
                              {"Gordo - desafinado e fora do tempo", {1.75f, 0.25f, 0, 0, 0.03f, 0.083f, 2, false, true}},
                              {"Gordo - 8 vozes", {1.75f, 0.12f, 0, 0, 0.02f, 0, 4, false, true}}};
juce::String chordName(int chord) {
    if (chord == Arpeggio::Auto) return "Auto";
    if (chord == Arpeggio::Sustain) return utf8("Auto (sustentar)");
    if (chord == Arpeggio::Octaves) return "(nenhum)";
    return utf8(zest::kArpChords[juce::jlimit(0, zest::kArpChordCount - 1, chord)].name);
}
} // namespace

MiscPage::MiscPage(ChannelWindow& window, bool layer)
    : ChannelPage(window), layer_(layer), tracked_({{"Vol", {}, utf8("O que muda: a força ou a tecla")}, {"Tecla", {}, utf8("O que muda: a força ou a tecla")}}),
      directions_({{{}, "close", utf8("Direção do arpejo: desligado"), 19, theme::darkInk}, {{}, "up", utf8("Direção do arpejo: subindo"), 19}, {{}, "down", utf8("Direção do arpejo: descendo"), 19},
                   {{}, "bounce", utf8("Direção do arpejo: sobe e desce"), 19}, {{}, "sticky", utf8("Direção do arpejo: sobe e desce, repetindo as pontas"), 19},
                   {{}, "question", utf8("Direção do arpejo: sorteada"), 19}}, 13),
      root_(window, layer) {
    using namespace fields;
    // níveis
    dial("Desvio do pan:", own<&Channel::panOffset>, 32, 98, 38, kPan).format = sideText;
    dial("Multiplicador do volume:", own<&Channel::volumeOffset>, 74, 98, 38, kVolume).slider.getProperties().set("middle", true);
    dial("Desvio da modulação X:", own<&Channel::xOffset>, 116, 98, 38, kModX);
    dial("Desvio da modulação Y:", own<&Channel::yOffset>, 158, 98, 38, kModY);
    root_.setBounds(6, 290, 546, RootBox::kHeight);
    addAndMakeVisible(root_);

    if (layer) {
        auto& extra = more("Outras funções da camada", 14, 170);
        extra.onClick = [this] { showLayering(); };
        more_ = &extra;
        button("Pôr na camada", "", "A camada passa a tocar os canais escolhidos no rack", {13, 188, 106, 35}).onClick = [this] {
            change([this] {
                auto& c = channel();
                c.layer.clear();
                for (const auto& other : window_.project().channels)
                    if (other.selected && other.id != c.id && !other.isLayer()) c.layer.push_back(other.id);
            }, Touches::Notes);
        };
        button("Mostrar os canais", "", "Escolher no rack todos os canais desta camada", {123, 188, 106, 35}).onClick = [this] {
            rack::select(window_.project(), rack::children(window_.project(), window_.index()));
            done(Touches::Notes);
        };
        const auto mode = [this](const char* name, const char* tip, int x, int y, int which) {
            lamp(name, tip, x, y, [this, which] { return channel().layering.mode == which; }, [this, which] {
                auto& now = channel().layering.mode;
                now = now == which ? static_cast<int>(Layering::All) : which;
            }, Touches::Notes);
        };
        mode("Sorteio", "Cada nota toca um dos canais, sorteado", 21, 247, Layering::Random);
        mode("Em sequência", "Cada nota toca o canal seguinte", 102, 247, Layering::Sequential);
        mode("Mistura", "Passar de um canal para o outro com o botão ao lado", 21, 267, Layering::Crossfade);
        parts::prepareDial(fade_, {213, 251}, 29, kPlain);
        fade_.setRange(0, 1);
        fade_.setDoubleClickReturnValue(true, 0);
        fade_.hint = [this] { return i18n::tr("Quanto da mistura") + (fade_.isMouseButtonDown() ? ": " + juce::String(juce::roundToInt(fade_.getValue() * 100)) + "%" : juce::String()); };
        fade_.onDragStart = [this] { begin(); };
        fade_.onValueChange = [this] {
            channel().layering.fade = static_cast<float>(fade_.getValue());
            done(Touches::Notes);
        };
        fade_.getProperties().set("menu", true);
        addAndMakeVisible(fade_);
        return;
    }

    // polifonia
    number("Quantas notas ao mesmo tempo", {225, 82, 30, 23}, 0, 99, [this]() -> int& { return config().polyphony; });
    porta_ = &dial("Tempo do portamento:", own<&Channel::portaTime>, 289, 94, 29, kPlain, Law::Slow);
    lampOf("Porta", "Ligar o portamento: cada nota começa na altura da anterior", 204, 136, [this]() -> bool& { return config().porta; });
    lampOf("Mono", "Uma nota de cada vez", 260, 136, [this]() -> bool& { return config().mono; });

    // tempo
    auto& gate = dial("Duração máxima:", own<&Channel::gate>, 340, 94, 29, kPlain, Law::Geometric);
    gate.format = [](double v) { return v >= zest::kLongestNote - 0.001 ? i18n::tr("Desligada") : lengthText(v); };
    dial("Atraso das notas:", own<&Channel::shift>, 374, 94, 29, kPlain);
    parts::prepareDial(swing_, {408, 94}, 29, kPlain);
    swing_.setRange(0, 1);
    swing_.setDoubleClickReturnValue(true, 1);
    swing_.hint = [this] { return i18n::tr("Quanto do swing") + ": " + juce::String(juce::roundToInt(swing_.getValue() * 100)) + "%"; };
    swing_.onDragStart = [this] { begin(); };
    swing_.onValueChange = [this] {
        channel().swingMix = static_cast<float>(swing_.getValue());
        done(Touches::Notes);
    };
    swing_.getProperties().set("menu", true);
    addAndMakeVisible(swing_);
    lampOf("Porta inteira", "Com portamento, as notas ignoram a duração máxima", 332, 136, [this]() -> bool& { return config().fullPorta; });

    // o que a força e a tecla mudam
    tracked_.onChange = [this](int which) { track(which == 1); };
    tracked_.place(438, 53, 20);
    addAndMakeVisible(tracked_);
    const char* const goals[] = {"No pan", "Na modulação X", "Na modulação Y"};
    const juce::uint32 colours[] = {kPan, kModX, kModY};
    const zest::ChannelField starts[] = {byKey<&Tracking::pan>, byKey<&Tracking::x>, byKey<&Tracking::y>};
    const int places[] = {458, 498, 530};
    for (int i = 0; i < 3; ++i) tracking_[static_cast<size_t>(i)] = &dial(goals[i], starts[i], places[i], 94, 29, colours[i]);
    auto& middle = dial("Valor do meio:", byKey<&Tracking::middle>, 0, 0, 10, kPlain);
    middle.slider.setSliderStyle(juce::Slider::LinearHorizontal);
    middle.slider.getProperties().remove("dial");
    parts::setColour(middle.slider, "round", juce::Colour(kPlain));
    middle.slider.getProperties().set("marks", 11);
    middle.slider.setBounds(473, 127, 69, 23);
    tracking_[3] = &middle;

    // corte
    number("Cortar qual grupo?", {38, 189, 30, 23}, 0, 99, [this]() -> int& { return config().cutGroup; });
    number("Cortado por qual grupo?", {38, 218, 30, 23}, 0, 99, [this]() -> int& { return config().cutBy; });
    button("Cortar a si", "", "Cada nota nova corta a anterior do mesmo canal", {10, 249, 61, 31}).onClick = [this] { change([this] { rack::cutItself(window_.project(), window_.index()); }); };

    // arpejador
    directions_.onChange = [this](int which) { change([&] { config().arp.direction = kDirections[which]; }); };
    directions_.place(82, 161, 20);
    addAndMakeVisible(directions_);
    auto& time = dial("Tempo do arpejo:", arp<&Arpeggio::time>, 103, 202, 29, kPlain, Law::Geometric);
    time.format = [](double v) { return v >= zest::kLongestNote - 0.001 ? i18n::tr("A nota inteira") : lengthText(v); };
    const std::pair<const char*, float> lengths[] = {{"1/4 de passo", 0.25f}, {"1/2 passo", 0.5f}, {"1 passo", 1.0f}, {"2 passos", 2.0f}, {"3 passos", 3.0f}, {"4 passos", 4.0f}};
    for (const auto& [name, value] : lengths) time.slider.choices.push_back({name, value, {}});
    dial("Duração do arpejo:", arp<&Arpeggio::gate>, 137, 202, 29, kPlain);
    number("Alcance do arpejo (oitavas)", {198, 190, 24, 23}, 0, 6, [this]() -> int& { return config().arp.range; });
    number("Repetição do arpejo", {281, 190, 24, 23}, 1, 6, [this]() -> int& { return config().arp.repeat; });
    lampOf("Deslizar", "Arpejo deslizando de uma nota para a outra", 95, 256, [this]() -> bool& { return config().arp.slide; });
    list("Acorde do arpejo", {198, 245, 107, 23}, [this] { return chordName(config().arp.chord); }, [this](MenuBuilder& m) { fillChords(m); });

    // eco
    auto& presets = more("Modelos", 327, 170, 13);
    presets.onClick = [this] { showEchoes(); };
    more_ = &presets;
    dial("Volume das repetições", echo<&Echo::feedback>, 340, 202, 29, kVolume);
    dial("Pan das repetições:", echo<&Echo::pan>, 372, 202, 29, kPan).format = sideText;
    dial("Modulação X das repetições", echo<&Echo::x>, 414, 202, 29, kModX);
    dial("Modulação Y das repetições", echo<&Echo::y>, 446, 202, 29, kModY);
    dial("Pitch das repetições:", echo<&Echo::pitch>, 488, 202, 29, kPitch);
    dial("Tempo entre as repetições:", echo<&Echo::time>, 530, 202, 29, kPlain);
    number("Quantas repetições", {368, 245, 30, 23}, 1, 10, [this]() -> int& { return config().echo.count; }, false);
    lampOf("Vai e volta", "O pan volta quando chega na ponta", 537, 246, [this]() -> bool& { return config().echo.pingPong; }, Touches::Engine, true);
    lampOf("Modo gordo", "As repetições soam juntas, engrossando o som", 537, 266, [this]() -> bool& { return config().echo.fat; }, Touches::Engine, true);
    track(true);
}

/** Os quatro controles passam a mostrar o que a tecla (ou a força) muda. */
void MiscPage::track(bool byKeyNow) {
    using namespace fields;
    byKey_ = byKeyNow;
    tracked_.choose(byKeyNow ? 1 : 0);
    const zest::ChannelField key[] = {byKey<&Tracking::pan>, byKey<&Tracking::x>, byKey<&Tracking::y>, byKey<&Tracking::middle>};
    const zest::ChannelField velocity[] = {byVelocity<&Tracking::pan>, byVelocity<&Tracking::x>, byVelocity<&Tracking::y>, byVelocity<&Tracking::middle>};
    for (size_t i = 0; i < tracking_.size(); ++i) rebind(*tracking_[i], (byKeyNow ? key : velocity)[i]);
    if (isVisible()) refresh();
}

void MiscPage::fillChords(MenuBuilder& m) {
    const auto pick = [&](int chord) { m.radio(chordName(chord), config().arp.chord == chord, [this, chord] { change([&] { config().arp.chord = chord; }); }); };
    m.header(utf8("Automático"));
    int group = 0, rows = 0;
    for (int i = 0; i < zest::kArpChordCount; ++i) {
        const int next = zest::kArpChords[i].group;
        if (std::abs(next) != std::abs(group)) {
            m.column().header(std::abs(next) == 1 ? "Acordes" : "Escalas");
            rows = 0;
        } else if (next < 0 && rows > 0) {
            m.line();
        }
        group = next;
        if (++rows > 40) {
            m.column();
            rows = 0;
        }
        pick(i);
    }
}

void MiscPage::showEchoes() {
    MenuBuilder m;
    m.item(utf8("Voltar ao padrão"), [this] { change([this] { config().echo = {}; }); }).line();
    int i = 0;
    for (const auto& p : kEchoes) {
        if (i++ == 2) m.line();
        m.item(utf8(p.name), [this, &p] { change([&] { config().echo = p.value; }); });
    }
    m.show(more_);
}

void MiscPage::showLayering() {
    auto& project = window_.project();
    const auto children = rack::children(project, window_.index());
    const bool any = !children.empty();
    MenuBuilder m;
    m.item("Uma tecla para cada canal", [this] { change([this] { rack::splitChildren(window_.project(), window_.index(), true); }); }, any)
        .item("Todos no teclado inteiro", [this] { change([this] { rack::splitChildren(window_.project(), window_.index(), false); }); }, any)
        .line()
        .item(utf8("Juntar os canais num grupo…"), [this] { if (window_.onGroupChildren) window_.onGroupChildren(); }, any)
        .item("Esvaziar a camada", [this] { change([this] { channel().layer.clear(); }, Touches::Notes); }, any);
    m.show(more_);
}

void MiscPage::refresh() {
    ChannelPage::refresh();
    root_.refresh();
    if (layer_) {
        fade_.setValue(channel().layering.fade, juce::dontSendNotification);
        return;
    }
    const auto& c = config();
    swing_.setValue(channel().swingMix, juce::dontSendNotification);
    const auto faded = [](juce::Slider& s, bool on) {
        if (on) s.getProperties().set("faded", true);
        else s.getProperties().remove("faded");
        s.repaint();
    };
    faded(porta_->slider, !c.porta && !c.mono);
    int direction = 0;
    for (int i = 0; i < 6; ++i)
        if (kDirections[i] == c.arp.direction) direction = i;
    directions_.choose(direction);
}

void MiscPage::paint(juce::Graphics& g) {
    using namespace parts;
    const auto right = juce::Justification::centredRight;
    drawGroup(g, {6, 52, 178, 102}, 105, utf8("Ajuste de níveis"));
    const char* const levels[] = {"PAN", "VOL", "MOD X", "MOD Y"};
    for (int i = 0; i < 4; ++i) drawLabel(g, levels[i], 32 + i * 42, 126, juce::Justification::centred, captionFont());
    if (layer_) {
        drawGroup(g, {6, 160, 230, 124}, 72, "Camadas", 21);
        const auto children = rack::children(window_.project(), window_.index());
        juce::StringArray names;
        for (const int c : children) names.add(i18n::tr(window_.project().channels[static_cast<size_t>(c)].name));
        g.setColour(theme::darkInk.withAlpha(0.6f));
        g.setFont(theme::font(11.2f));
        g.drawFittedText(names.isEmpty() ? i18n::tr("Escolha canais no rack (com o direito, um a um) e clique em Pôr na camada") : names.joinIntoString(", "), 250, 170, 296, 100,
                         juce::Justification::topLeft, 6);
        return;
    }
    drawGroup(g, {190, 52, 122, 102}, 249, "Polifonia");
    drawLabel(g, utf8("Máx"), 198, 93);
    drawGroup(g, {318, 52, 112, 102}, 347, "Tempo");
    drawGroup(g, {436, 52, 116, 102}, 535, "Seguir", tracked_.getRight() + 3);
    drawLabel(g, "Meio", 443, 136, juce::Justification::centredLeft, theme::font(11.2f));
    drawGroup(g, {6, 160, 69, 124}, 42, "Grupo");
    drawLabel(g, "Corta", 33, 200, right);
    drawLabel(g, "Por", 33, 229, right);
    drawGroup(g, {81, 160, 231, 124}, 260, "Arpejador", 199);
    drawLabel(g, "Alcance", 193, 201, right);
    drawLabel(g, "Repetir", 276, 201, right);
    drawLabel(g, "Acorde", 193, 256, right);
    drawGroup(g, {318, 160, 234, 124}, 446, "Eco / modo gordo", 333);
    drawLabel(g, "Ecos", 326, 256);
}
