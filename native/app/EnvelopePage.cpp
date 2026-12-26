// A página de envelopes da janela do canal e a caixa da nota base, que ela divide com a de funções diversas.
#include "ChannelWindow.hpp"

using theme::utf8;
using zest::Envelope;
using zest::Lfo;

namespace {
constexpr float kUnit = 89.6f;     // um tempo no máximo, em pixels
constexpr float kLfoUnit = 65.5f;  // idem, no desenho do LFO
const char* const kTargetNames[zest::kTargets] = {"Panorama", "Volume", "Mod X", "Mod Y", "Pitch"};
constexpr juce::uint32 kTargetColours[zest::kTargets] = {0xff4bebff, 0xff47f49a, 0xffd7f045, 0xfffb9f49, 0xffff4f73};
constexpr juce::uint32 kLineColours[zest::kTargets] = {0xff3ec1d8, 0xff3bc97e, 0xffb1c538, 0xffce833c, 0xffe2415f};

template <float Envelope::*M>
constexpr std::array<zest::ChannelField, zest::kTargets> everyEnvelope() {
    return {fields::envelope<0, M>, fields::envelope<1, M>, fields::envelope<2, M>, fields::envelope<3, M>, fields::envelope<4, M>};
}
template <float Lfo::*M>
constexpr std::array<zest::ChannelField, zest::kTargets> everyLfo() {
    return {fields::lfo<0, M>, fields::lfo<1, M>, fields::lfo<2, M>, fields::lfo<3, M>, fields::lfo<4, M>};
}
const std::array<zest::ChannelField, zest::kTargets> kEnvelopeFields[] = {
    everyEnvelope<&Envelope::delay>(), everyEnvelope<&Envelope::attack>(), everyEnvelope<&Envelope::hold>(), everyEnvelope<&Envelope::decay>(), everyEnvelope<&Envelope::sustain>(),
    everyEnvelope<&Envelope::release>(), everyEnvelope<&Envelope::attackTension>(), everyEnvelope<&Envelope::decayTension>(), everyEnvelope<&Envelope::releaseTension>(),
    everyEnvelope<&Envelope::amount>()};
const std::array<zest::ChannelField, zest::kTargets> kLfoFields[] = {everyLfo<&Lfo::delay>(), everyLfo<&Lfo::attack>(), everyLfo<&Lfo::amount>(), everyLfo<&Lfo::speed>()};

/** Modelos do ▸: espera, ataque, topo, queda, sustentação, soltura e as três curvas. */
struct Preset {
    const char* name;
    float delay, attack, hold, decay, sustain, release, attackTension, decayTension, releaseTension;
};
const Preset kPresets[] = {{"Percussão curta", 0, 0, 0.05f, 0.3f, 0, 0.1f, 0, -0.6f, -0.4f},
                           {"Pluck", 0, 0, 0.05f, 0.5f, 0, 0.3f, 0, -0.7f, -0.5f},
                           {"Órgão", 0, 0.02f, 0, 0, 1, 0.08f, 0, 0, 0},
                           {"Piano", 0, 0, 0.1f, 0.75f, 0.1f, 0.35f, 0, -0.5f, -0.5f},
                           {"Pad lento", 0, 0.62f, 0.3f, 0.6f, 0.8f, 0.65f, 0.3f, 0, -0.4f},
                           {"Metal", 0, 0.22f, 0.1f, 0.4f, 0.65f, 0.28f, 0.2f, -0.3f, -0.3f},
                           {"Subida", 0, 0.8f, 0, 0, 1, 0.1f, -0.6f, 0, 0},
                           {"De trás para a frente", 0, 0.55f, 0, 0, 0, 0.02f, -0.8f, 0, 0}};
} // namespace

EnvelopePage::EnvelopePage(ChannelWindow& window)
    : ChannelPage(window), targets_({}), shapes_({{{}, "sine", "Forma: senoide", 23}, {{}, "triangle", "Forma: triangular", 23}, {{}, "square", "Forma: pulso", 23}}, 15), root_(window, false) {
    std::vector<parts::Tabs::Tab> tabs;
    for (int t = 0; t < zest::kTargets; ++t) tabs.push_back({kTargetNames[t], {}, "Alvo do envelope e do LFO", 0, juce::Colour(kTargetColours[t])});
    targets_.setTabs(std::move(tabs));
    targets_.place(7, 53, 28);
    targets_.onChange = [this](int target) { choose(target); };
    addAndMakeVisible(targets_);

    on_ = &lamp("", "Usar o envelope", 16, 97, [this] { return envelope().on; }, [this] { envelope().on = !envelope().on; });
    auto& presets = more("Modelos de envelope", 279, 101);
    presets.onClick = [this] { showPresets(); };
    presets_ = &presets;
    curve_.setBounds(13, 114, 273, 83);
    wave_.setBounds(306, 114, 131, 83);
    addAndMakeVisible(curve_);
    addAndMakeVisible(wave_);

    // valores prontos no botão direito: escolher um liga o andamento da música
    const auto steps = [this](Dial& d, bool swing) {
        for (const int n : {1, 2, 3, 4, 8, 16, 32, 64, 128})
            d.slider.choices.push_back({juce::String(n) + (n == 1 ? " passo" : " passos"), 0, [this, &d, swing, n] {
                                            change([&] {
                                                d.field(config()) = zest::stepsKnob(static_cast<float>(n));
                                                if (swing) lfo().tempo = true;
                                                else envelope().tempo = envelope().on = true;
                                            });
                                        }});
    };
    const char* const names[] = {"Espera antes de começar", "Tempo de ataque", "Tempo no topo", "Tempo de queda", "Nível de sustentação", "Tempo de soltura"};
    for (int i = 0; i < 6; ++i) own_[static_cast<size_t>(i)] = &dial(names[i], kEnvelopeFields[i][1], 28 + i * 34, 217, 29, kTargetColours[1]);
    const char* const bends[] = {"Curva do ataque", "Curva da queda", "Curva da soltura"};
    for (int i = 0; i < 3; ++i) own_[static_cast<size_t>(6 + i)] = &dial(bends[i], kEnvelopeFields[6 + i][1], 62 + i * 68, 257, 22, kTargetColours[1]);
    own_[9] = &dial("Quantidade", kEnvelopeFields[9][1], 269, 221, 34, kTargetColours[1]);
    own_[9]->slider.onDragStart = [this] { // mexer na quantidade já liga o envelope
        begin();
        envelope().on = true;
        on_->set(true);
    };
    const char* const waves[] = {"Espera antes de começar", "Tempo de ataque", "Quantidade", "Velocidade"};
    for (int i = 0; i < 4; ++i) swing_[static_cast<size_t>(i)] = &dial(waves[i], kLfoFields[i][1], 321 + i * 34, 217, 29, kTargetColours[1]);
    for (const int i : {0, 1, 2, 3, 5}) steps(*own_[static_cast<size_t>(i)], false);
    for (const int i : {0, 1, 3}) steps(*swing_[static_cast<size_t>(i)], true);
    for (auto* d : own_) envelopeOnly_.push_back(&d->slider);
    envelopeOnly_.push_back(&lampOf("No ritmo", "Tempos no andamento da música", 278, 266, [this]() -> bool& { return envelope().tempo; }, Touches::Engine, true));
    envelopeOnly_.push_back(on_);
    envelopeOnly_.push_back(&presets);
    envelopeOnly_.push_back(&curve_);

    shapes_.place(300, 88, 20);
    shapes_.onChange = [this](int shape) { change([&] { lfo().shape = shape; }); };
    addAndMakeVisible(shapes_);
    lampOf("No ritmo", "Tempos no andamento da música", 374, 266, [this]() -> bool& { return lfo().tempo; }, Touches::Engine, true);
    lampOf("Global", "LFO que não recomeça a cada nota", 430, 266, [this]() -> bool& { return lfo().global; }, Touches::Engine, true);

    using namespace fields;
    const auto metal = [this](const char* name, zest::ChannelField field, int x, int y, juce::uint32 colour, Law law) {
        auto& d = dial(name, field, x, y, 63, colour, law);
        d.slider.getProperties().remove("dial");
        parts::setColour(d.slider, "metal", juce::Colour(colour));
    };
    metal("Frequência do filtro (modulação X)", own<&zest::Channel::sampleCutoff>, 488, 143, kTargetColours[2], Law::Cutoff);
    metal("Ressonância do filtro (modulação Y)", own<&zest::Channel::resonance>, 515, 207, kTargetColours[3], Law::Geometric);
    filterList({457, 255, 89, 23});
    root_.setBounds(6, 290, 546, RootBox::kHeight);
    addAndMakeVisible(root_);
    choose(1);
}

juce::Point<int> EnvelopePage::fullSize() const {
    return {557, config().type == zest::Instrument::Sampler ? 435 : 292}; // nos instrumentos, a nota base fica só na outra página
}

juce::Colour EnvelopePage::colour() const { return juce::Colour(kTargetColours[target_]); }

void EnvelopePage::choose(int target) {
    target_ = target;
    targets_.choose(target);
    bind();
    if (isVisible()) refresh();
}

/** Leva os knobs para o alvo escolhido, na cor dele. */
void EnvelopePage::bind() {
    const auto put = [this](Dial& d, zest::ChannelField field) {
        rebind(d, field);
        parts::setColour(d.slider, "dial", colour());
        d.slider.repaint();
    };
    const auto t = static_cast<size_t>(target_);
    for (size_t i = 0; i < own_.size(); ++i) put(*own_[i], kEnvelopeFields[i][t]);
    for (size_t i = 0; i < swing_.size(); ++i) put(*swing_[i], kLfoFields[i][t]);
    auto shapes = std::vector<parts::Tabs::Tab>{{{}, "sine", "Forma: senoide", 23, colour()}, {{}, "triangle", "Forma: triangular", 23, colour()}, {{}, "square", "Forma: pulso", 23, colour()}};
    shapes_.setTabs(std::move(shapes));
    for (auto* c : envelopeOnly_) c->setVisible(target_ != 0); // o pan só tem LFO
    own_[9]->slider.setVisible(target_ > 1); // no volume, o envelope vale inteiro
}

void EnvelopePage::refresh() {
    ChannelPage::refresh();
    shapes_.choose(juce::jlimit(0, 2, lfo().shape));
    const bool own = config().type == zest::Instrument::Sampler;
    root_.setVisible(own);
    if (own) root_.refresh();
    curve_.repaint();
    wave_.repaint();
}

void EnvelopePage::showPresets() {
    MenuBuilder m;
    m.item(utf8("Voltar ao padrão"), [this] { change([this] { envelope() = Envelope(); }); }).line();
    for (const auto& p : kPresets)
        m.item(utf8(p.name), [this, p] {
            change([&] {
                auto& e = envelope();
                e.on = true;
                e.delay = p.delay, e.attack = p.attack, e.hold = p.hold, e.decay = p.decay, e.sustain = p.sustain, e.release = p.release;
                e.attackTension = p.attackTension, e.decayTension = p.decayTension, e.releaseTension = p.releaseTension;
                if (target_ > 1 && std::abs(e.amount) < 0.01f) e.amount = 0.5f; // para já se ouvir
            });
        });
    m.line().sub("Copiar de", [this](MenuBuilder& s) {
        for (int t = 1; t < zest::kTargets; ++t)
            if (t != target_)
                s.item(kTargetNames[t], [this, t] {
                    change([&] {
                        const float amount = envelope().amount;
                        envelope() = config().envelopes[t];
                        if (target_ == 1 || t == 1) envelope().amount = amount;
                    });
                });
    });
    m.show(presets_);
}

void EnvelopePage::paint(juce::Graphics& g) {
    using namespace parts;
    if (target_ != 0) drawGroup(g, {6, 87, 287, 197}, 74, "Envelope", 27);
    drawGroup(g, {299, 87, 146, 197}, 391, "LFO", 372);
    drawGroup(g, {451, 87, 101, 197}, 481, "Filtro");
    drawLabel(g, "MOD X", 514, 106, juce::Justification::centred, captionFont());
    drawLabel(g, "MOD Y", 473, 238, juce::Justification::centred, captionFont());
}

// ---------------- os desenhos ----------------

/** Os cantos do envelope: fim da espera, pico, fim do topo, sustentação e fim da soltura. */
std::array<juce::Point<float>, 6> EnvelopePage::Graph::corners(const Envelope& e) const {
    const float bottom = static_cast<float>(getHeight()) - 1.5f, tall = bottom - 1.5f;
    const float size = &e == &page.config().envelopes[1] ? 1.0f : std::abs(e.amount);
    const auto y = [&](float level) { return bottom - level * size * tall; };
    std::array<juce::Point<float>, 6> p;
    float x = 1.5f;
    p[0] = {x, y(0)};
    p[1] = {x += e.delay * kUnit, y(0)};
    p[2] = {x += e.attack * kUnit, y(1)};
    p[3] = {x += e.hold * kUnit, y(1)};
    p[4] = {x += e.decay * kUnit * (1 - e.sustain), y(e.sustain)};
    p[5] = {x + e.release * kUnit, y(0)};
    return p;
}

juce::Path EnvelopePage::Graph::curve(int target) const {
    const auto& e = page.config().envelopes[target];
    const auto p = corners(e);
    juce::Path path;
    path.startNewSubPath(p[0]);
    path.lineTo(p[1]);
    const auto bend = [&](juce::Point<float> a, juce::Point<float> b, float tension, bool falling) {
        for (int i = 1; i <= 16; ++i) {
            const float part = static_cast<float>(i) / 16;
            const float level = falling ? 1 - zest::bent(1 - part, tension) : zest::bent(part, tension);
            path.lineTo(a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * level);
        }
    };
    bend(p[1], p[2], e.attackTension, false);
    path.lineTo(p[3]);
    bend(p[3], p[4], e.decayTension, true);
    bend(p[4], p[5], e.releaseTension, true);
    return path;
}

void EnvelopePage::Graph::paint(juce::Graphics& g) {
    g.setColour(theme::darkEdge);
    g.fillAll();
    g.setColour(juce::Colour(0xff1f2529));
    g.fillRect(getLocalBounds().reduced(1));
    const juce::Colour colour(kLineColours[page.target_]);
    if (!lfo) {
        for (int t = 1; t < zest::kTargets; ++t) // os outros alvos, apagados
            if (t != page.target_ && page.config().envelopes[t].on) {
                g.setColour(juce::Colour(0xff454e53));
                g.strokePath(curve(t), juce::PathStrokeType(1.2f));
            }
        g.setColour(colour);
        g.strokePath(curve(page.target_), juce::PathStrokeType(1.4f));
        const auto p = corners(page.envelope());
        for (size_t i = 1; i < p.size(); ++i) {
            const auto dot = juce::Rectangle<float>(8, 8).withCentre(p[i]);
            g.setColour(colour.interpolatedWith(juce::Colour(0xff1f2529), 0.72f));
            g.fillEllipse(dot);
            g.setColour(colour);
            g.drawEllipse(dot.reduced(0.6f), 1.2f);
        }
        return;
    }
    const auto& l = page.lfo();
    const float middle = static_cast<float>(getHeight()) * 0.5f, wide = static_cast<float>(getWidth()), delay = l.delay * kLfoUnit, attack = l.attack * kLfoUnit, period = 8 + 62 * l.speed;
    juce::Path path;
    path.startNewSubPath(0, middle);
    for (float x = 0; x <= wide; x += 0.5f) {
        const float t = x - delay;
        const float level = t < 0 ? 0 : (attack > 0 ? juce::jmin(1.0f, t / attack) : 1.0f) * zest::LfoSteps::wave(l.shape, t / period) * l.amount;
        path.lineTo(x, middle - level * 40);
    }
    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(1.4f));
}

void EnvelopePage::Graph::mouseDown(const juce::MouseEvent& e) {
    if (lfo) {
        held = &page.swing_[2]->slider;
    } else {
        const auto p = corners(page.envelope());
        const auto x = static_cast<float>(e.x);
        held = &page.own_[x < p[2].x ? 1u : x < p[3].x ? 2u : x < p[4].x ? 3u : 5u]->slider;
    }
    if (!e.mods.isPopupMenu()) held->getProperties().set("held", true);
    held->mouseDown(e.getEventRelativeTo(held));
    held->repaint();
}
void EnvelopePage::Graph::mouseDrag(const juce::MouseEvent& e) { if (held != nullptr) held->mouseDrag(e.getEventRelativeTo(held)); }
void EnvelopePage::Graph::mouseUp(const juce::MouseEvent& e) {
    if (held == nullptr) return;
    held->getProperties().remove("held");
    held->mouseUp(e.getEventRelativeTo(held));
    held->repaint();
    held = nullptr;
}

// ---------------- a nota base ----------------

namespace {
constexpr int kLastKey = 127, kWhites = 75;
constexpr int kLeft[12] = {0, 8, 13, 23, 26, 39, 47, 52, 61, 65, 75, 78}; // onde cada tecla começa dentro da oitava
bool isBlack(int key) { return juce::MidiMessage::isMidiNoteBlack(key); }
} // namespace

RootBox::RootBox(ChannelWindow& window, bool layer) : ChannelPage(window), layer_(layer) {
    using namespace fields;
    button("Voltar", "", "Voltar a nota base e a faixa de teclas ao padrão", {4, 24, 46, 21}).onClick = [this] {
        change([this] {
            auto& c = config();
            c.root = 60, c.lowKey = 0, c.highKey = 127;
        });
    };
    if (!layer) {
        lamp("Seguir o pitch geral", "Este canal acompanha o pitch geral?", 69, 34, [this] { return channel().mainPitch; }, [this] { channel().mainPitch = !channel().mainPitch; }, Touches::Notes);
        lampOf("Somar à tecla", "Somar a nota base à tecla tocada, em vez de mudar a afinação", 189, 34, [this]() -> bool& { return config().keyFirst; });
    }
    auto& fine = dial("Afinação fina:", own<&zest::Channel::fine>, 0, 0, 10, 0xffff4f73);
    fine.slider.setSliderStyle(juce::Slider::LinearHorizontal);
    fine.slider.getProperties().remove("dial");
    parts::setColour(fine.slider, "round", juce::Colour(0xffff4f73));
    fine.slider.setBounds(320, 25, 106, 23);
    auto& touch = button("", "pointer", "Teclado de toque", {520, 24, 20, 20}, 18);
    touch.getProperties().remove("dark");
    touch.getProperties().set("flat", true);
    touch.onClick = [this] { if (window_.onTouchKeyboard) window_.onTouchKeyboard(); };
    scroll_.fixed = 57;
    scroll_.ink = juce::Colour(0xff42464d);
    scroll_.arrows = juce::Colour(0xff51555c);
    scroll_.onMove = [this] {
        shown_ = juce::roundToInt(scroll_.start());
        repaint();
    };
    addAndMakeVisible(scroll_);
}

void RootBox::resized() {
    scroll_.setBounds(1, 124, getWidth() - 2, 14);
    scroll_.setRange(kWhites * kWhite, getWidth() - 2, kWhite * 7);
}

int RootBox::left(int key) { return key / 12 * 7 * kWhite + kLeft[key % 12]; }

juce::Point<int> RootBox::spotOf(int key) const { return {keys().getX() + left(key) - shown_ + (isBlack(key) ? 4 : 5), keys().getY() + (isBlack(key) ? 20 : 52)}; }

int RootBox::keyAt(juce::Point<int> p) const {
    const int x = p.x - keys().getX() + shown_;
    if (x < 0 || x >= kWhites * kWhite) return -1;
    const int octave = x / (7 * kWhite), in = x % (7 * kWhite);
    if (p.y >= keys().getY() && p.y < keys().getY() + 40)
        for (const int k : {1, 3, 6, 8, 10})
            if (in >= kLeft[k] && in < kLeft[k] + 8) return juce::jmin(kLastKey, octave * 12 + k);
    constexpr int whites[7] = {0, 2, 4, 5, 7, 9, 11};
    return juce::jmin(kLastKey, octave * 12 + whites[in / kWhite]);
}

juce::String RootBox::zoneText() const {
    const auto& c = config();
    auto text = i18n::tr("Nota base: ") + noteName(c.root);
    if (c.lowKey > 0 || c.highKey < kLastKey) text += i18n::tr(" / faixa: ") + noteName(c.lowKey) + i18n::tr(" a ") + noteName(c.highKey);
    return text;
}

void RootBox::refresh() {
    ChannelPage::refresh();
    if (!placed_) { // ao abrir, a nota base fica no meio
        placed_ = true;
        scroll_.setStart(left(config().root) - getWidth() / 2 + kWhite / 2);
        shown_ = juce::roundToInt(scroll_.start());
    }
}

void RootBox::paint(juce::Graphics& g) {
    const auto title = zoneText();
    const int wide = juce::roundToInt(juce::GlyphArrangement::getStringWidth(parts::labelFont(), title));
    parts::drawGroup(g, getLocalBounds(), wide + 10, {});
    g.setColour(theme::darkInk);
    g.setFont(parts::labelFont());
    theme::drawText(g, title, 4, 0, wide + 8, 20, juce::Justification::centredLeft, false);
    parts::drawLabel(g, "Afinar", 269, 34, juce::Justification::centredLeft, theme::font(11.2f));

    const auto& c = config();
    const auto top = strip(), area = keys();
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(top.withBottom(area.getBottom() + 14));
    g.setColour(juce::Colour(0xffbabec5));
    g.fillRect(top);
    g.setGradientFill({juce::Colour(0xffbabec5), 0, static_cast<float>(area.getY()), juce::Colour(0xffced1d9), 0, static_cast<float>(area.getBottom()), false});
    g.fillRect(area);
    const juce::Colour root(0xff77a9e6), pressed(0xffff9d4a);
    const auto x = [&](int key) { return area.getX() + left(key) - shown_; };
    const auto inZone = [&](int key) { return key >= c.lowKey && key <= c.highKey; };
    for (int key = 0; key <= kLastKey; ++key) {
        if (isBlack(key)) continue;
        const juce::Rectangle<int> r(x(key), area.getY(), kWhite, area.getHeight());
        if (key == playing_ || key == c.root) {
            g.setColour(key == playing_ ? pressed : root);
            g.fillRect(key == c.root ? r.withTop(top.getY()) : r);
        } else if (key % 12 == 0) {
            g.setColour(juce::Colour(0xffbabec5));
            g.fillRect(r);
        }
        if (!inZone(key)) {
            g.setColour(juce::Colour(0x80404850));
            g.fillRect(r.withTop(top.getY()));
        }
    }
    g.setColour(juce::Colour(0xffa3a7ae));
    g.fillRect(area.getX(), area.getY() - 1, area.getWidth(), 1);
    for (int key = 0; key <= kLastKey; ++key) {
        if (!isBlack(key)) continue;
        const juce::Rectangle<int> r(x(key), area.getY() - 1, 8, 40);
        if (key == c.root) {
            g.setColour(root);
            g.fillRect(r.withTop(top.getY()));
        }
        g.setColour(juce::Colour(0xffa3a7ae));
        g.fillRect(r.getX(), r.getBottom(), 8, 1);
        g.setColour(key == playing_ ? pressed.darker(0.1f) : key == c.root ? root.darker(0.25f) : juce::Colour(0xff2f3031));
        g.fillRect(r);
        if (key != playing_ && key != c.root) { // o brilho, de cima até perto da ponta
            juce::Path shine;
            const auto at = r.toFloat();
            shine.startNewSubPath(at.getX() + 1, at.getY() + 1);
            shine.lineTo(at.getRight() - 2, at.getY() + 1);
            shine.lineTo(at.getRight() - 2, at.getY() + 24);
            shine.lineTo(at.getX() + 2, at.getY() + 31);
            shine.lineTo(at.getX() + 1, at.getY() + 31);
            shine.closeSubPath();
            g.setGradientFill({juce::Colour(0xff3a3b3c), 0, at.getY(), juce::Colour(0xff5b5d5f), 0, at.getY() + 32, false});
            g.fillPath(shine);
            g.setColour(juce::Colour(0xff8a8c8e));
            g.fillRect(at.getX() + 1, at.getY() + 14, 1.0f, 22.0f);
            g.fillRect(at.getX() + 1, at.getY() + 35.5f, 5.0f, 1.0f);
        }
        if (!inZone(key)) {
            g.setColour(juce::Colour(0x60000000));
            g.fillRect(r);
        }
    }
    g.setColour(juce::Colour(0xff868a91));
    g.fillRect(area.withY(area.getBottom()).withHeight(14));
}

juce::String RootBox::getTooltip() {
    const auto p = getMouseXYRelative();
    if (!strip().contains(p) && !keys().contains(p)) return {};
    const int key = keyAt(p);
    return i18n::tr(utf8("Escolher a faixa de teclas e a nota base")) + (key >= 0 ? "\t" + noteName(key) + " / " + juce::String(key) : juce::String());
}

void RootBox::press(int key, float velocity) {
    letGo();
    playing_ = key;
    if (window_.onKeyDown) window_.onKeyDown(key, velocity);
    repaint();
}
void RootBox::letGo() {
    if (playing_ < 0) return;
    if (window_.onKeyUp) window_.onKeyUp(playing_);
    playing_ = -1;
    repaint();
}

/** Na faixa de cima, arrastar escolhe as teclas do canal; no teclado, o direito escolhe a nota base e o esquerdo toca. */
void RootBox::mouseDown(const juce::MouseEvent& e) {
    zoning_ = false;
    const int key = keyAt(e.getPosition());
    if (key < 0 || (!strip().contains(e.getPosition()) && !keys().contains(e.getPosition()))) return;
    if (e.mods.isPopupMenu()) {
        change([&] { config().root = key; });
        return;
    }
    if (keys().contains(e.getPosition())) {
        press(key, juce::jlimit(0.15f, 1.0f, static_cast<float>(e.y - keys().getY() + 10) / static_cast<float>(keys().getHeight())));
        return;
    }
    begin();
    zoning_ = true;
    auto& c = config();
    if (c.lowKey <= 0 && c.highKey >= kLastKey) { // a primeira vez: a faixa nasce onde o mouse está
        c.lowKey = c.highKey = edge_ = key;
    } else { // pega a ponta mais perto
        edge_ = std::abs(key - c.lowKey) <= std::abs(key - c.highKey) ? c.highKey : c.lowKey;
    }
    mouseDrag(e);
}
void RootBox::mouseDrag(const juce::MouseEvent& e) {
    const int key = keyAt({juce::jlimit(1, getWidth() - 2, e.x), juce::jlimit(strip().getY(), keys().getBottom() - 1, e.y)});
    if (key < 0) return;
    if (zoning_) {
        auto& c = config();
        const int low = juce::jmin(edge_, key), high = juce::jmax(edge_, key);
        if (low == c.lowKey && high == c.highKey && e.mouseWasDraggedSinceMouseDown()) return;
        c.lowKey = low;
        c.highKey = high;
        done(Touches::Engine);
        repaint();
    } else if (playing_ >= 0 && key != playing_ && keys().contains(e.getPosition())) {
        press(key, 0.8f); // deslizar toca cada tecla por onde passa
    }
}
void RootBox::mouseUp(const juce::MouseEvent&) {
    letGo();
    zoning_ = false;
}
void RootBox::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) {
    const float by = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX;
    scroll_.setStart(scroll_.start() - by * 200);
}
