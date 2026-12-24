// A página de áudio da janela do canal: o arquivo, como ele toca, o esticar e os efeitos prontos.
#include "ChannelWindow.hpp"
#include "Editing.hpp"
#include "Prefs.hpp"

using theme::utf8;
using sample::Preparation;
using sample::Stretching;

namespace {
constexpr juce::uint32 kOrange = 0xffffa830;
const char* const kDeclickNames[] = {"Só na saída (sem vazar)", "Transiente (sem vazar)", "Transiente (vaza)", "Comum (vaza)", "Suave (vaza)", "Emenda (vaza)"};
const char* const kStretchNames[sample::kStretchings] = {"Resample", "Esticar", "Comum", "Uma voz só", "Esticar fatias", "Mudar fatias de lugar", "Auto"};

/** "compassos:passos:tiques". */
juce::String longText(double steps) {
    const int ticks = juce::roundToInt(steps * 24), whole = ticks / 24;
    return juce::String(whole / 16) + ":" + juce::String(whole % 16).paddedLeft('0', 2) + ":" + juce::String(ticks % 24).paddedLeft('0', 2);
}
/** "segundos:milésimos". */
juce::String clockText(double seconds) {
    const int all = juce::roundToInt(seconds * 1000);
    return juce::String(all / 1000) + ":" + juce::String(all % 1000).paddedLeft('0', 3);
}
} // namespace

// ---------------- a página ----------------

SamplePage::SamplePage(ChannelWindow& window)
    : ChannelPage(window), sheets_({{{}, "wrench", "Quais efeitos aparecem embaixo", 22}, {{}, "valve", "Quais efeitos aparecem embaixo", 23}}, 16), wave_(window) {
    using namespace fields;
    using zest::Channel;
    // arquivo
    auto& load = button("", "folder", "Carregar um áudio… / Áudios recentes", {199, 59, 32, 23}, 15);
    load.onClick = [this] { if (window_.onLoad) window_.onLoad(); };
    load.onMenu = [this, &load] {
        MenuBuilder m;
        m.header(utf8("Áudios recentes"));
        const auto recent = juce::StringArray::fromLines(prefs::get("sampler.historico").toString());
        for (const auto& path : recent)
            if (path.isNotEmpty())
                m.item(juce::File(path).getFileName(), [this, path] { if (window_.onLoadFile) window_.onLoadFile(juce::File(path)); }, juce::File(path).existsAsFile());
        if (recent.joinIntoString("").isEmpty()) m.item("(nenhum)", [] {}, false);
        m.show(&load);
    };
    button("", "locate", "Mostrar o arquivo no browser", {231, 59, 19, 23}, 15).onClick = [this] { if (window_.onLocate) window_.onLocate(); };
    button("", "close", "Tirar o áudio", {250, 59, 19, 23}, 11).onClick = [this] {
        if (channel().sample == nullptr) return;
        change([this] {
            auto& c = channel();
            c.file = {};
            c.sampleName = {};
            c.config.zones = c.config.slices = 0;
            setSound(c, nullptr, window_.project().tempo);
        }, Touches::Sound);
    };
    hint({16, 60, 180, 22}, "Nome do arquivo (clique para abrir a pasta dele)");

    // conteúdo
    disk_ = &lampOf("Deixar no disco", "Guardar no projeto só o caminho do arquivo", 20, 132, [this]() -> bool& { return channel().keepOnDisk; });
    resample_ = &lampOf("Converter a taxa", "Converter para a taxa do aparelho de som", 20, 152, [this]() -> bool& { return channel().resample; }, Touches::Sound);
    regions_ = &lampOf("Ler os trechos", "Seguir os trechos e as batidas marcados no arquivo", 148, 132, [this]() -> bool& { return channel().useRegions; }, Touches::Sound);
    markers_ = &lampOf("Ler os marcadores", "Seguir os marcadores de batida do arquivo", 148, 152, [this]() -> bool& { return channel().useMarkers; }, Touches::Sound);
    list("Como cada nota entra e sai sem estalar", {118, 172, 148, 23}, [this] { return utf8(kDeclickNames[juce::jlimit(0, 5, config().declick)]); }, [this](MenuBuilder& m) {
        for (int i = 0; i < 6; ++i) m.radio(utf8(kDeclickNames[i]), config().declick == i, [this, i] { change([&] { config().declick = i; }); });
    });

    // reprodução
    dial("Início do áudio:", own<&Channel::startOffset>, 40, 259, 34, kOrange);
    const auto position = [this](double v) { return juce::String(channel().sample == nullptr ? 0 : juce::roundToInt(v * static_cast<double>(channel().sample->left.size()))); };
    dial("Começo do loop:", own<&Channel::loopStart>, 93, 259, 34, kOrange).format = position;
    dial("Fim do loop:", own<&Channel::loopEnd>, 135, 259, 34, kOrange).format = position;
    lampOf("Usar o loop", "Usar o loop marcado", 179, 248, [this]() -> bool& { return config().loopOn; });
    lampOf("Loop de ida e volta", "O loop vai até o fim e volta de trás para a frente", 179, 268, [this]() -> bool& { return config().pingPong; });

    // esticar
    auto& pitch = dial("Mudar o tom:", &Preparation::pitch, -12, 12, 307, 95);
    pitch.format = [](double v) { return describe(zest::Unit::Cents, v); };
    pitch.slider.onDragEnd = [this] {
        auto& p = channel().prep;
        if (p.stretching == Stretching::Tape && std::abs(p.pitch) > 0.001f) p.stretching = Stretching::Auto; // só mudar a velocidade já mudaria o tom
        done(Touches::Sound);
        window_.refresh();
    };
    auto& multiply = dial("Esticar (vezes a duração):", &Preparation::multiply, 0.25, 4, 351, 95, Law::Geometric);
    multiply.slider.getProperties().set("middle", true);
    multiply.format = [](double v) { return juce::String(v * 100, 2) + "%"; };
    auto& time = dial("Esticar (duração):", &Preparation::steps, 0, sample::kLongestSteps, 387, 95);
    time.format = longText;
    time.slider.aside = true;
    const auto steps = [this](float wanted) {
        return [this, wanted] { change([&] { channel().prep.steps = wanted; }, Touches::Sound); };
    };
    const auto lasts = [this] { return channel().source() == nullptr ? 0.0f : static_cast<float>(secondsOf(*channel().source())) * window_.project().tempo / 15.0f; };
    time.slider.choices = {{"(nenhuma)", 0, steps(0)},
                           {utf8("Descobrir o andamento"), 0, [this, lasts] {
                                if (channel().source() == nullptr) return;
                                const float guess = arrange::guessTempo(secondsOf(*channel().source()), 4, window_.project().tempo);
                                change([&] { channel().prep.steps = juce::jmin(sample::kLongestSteps, lasts() * guess / window_.project().tempo); }, Touches::Sound);
                            }},
                           {"Andamento do projeto", 0, [this, lasts] { change([&] { channel().prep.steps = juce::jmin(sample::kLongestSteps, lasts()); }, Touches::Sound); }},
                           {},
                           {"1 tempo", 0, steps(4)},
                           {"2 tempos", 0, steps(8)},
                           {"1 compasso", 0, steps(16)},
                           {"2 compassos", 0, steps(32)},
                           {"3 compassos", 0, steps(48)},
                           {"4 compassos", 0, steps(64)}};
    list("Como o áudio estica", {450, 75, 95, 23}, [this] { return utf8(kStretchNames[static_cast<int>(channel().prep.stretching)]); }, [this](MenuBuilder& m) { fillStretching(m); });

    // efeitos: as duas folhas
    sheets_.onChange = [this](int index) { showEffects(index == 1); };
    sheets_.place(283, 137, 20);
    addAndMakeVisible(sheets_);
    const auto ink = [](parts::Lamp& l) { return &l; };
    const auto flag = [this](bool Preparation::*which) { return [this, which]() -> bool& { return channel().prep.*which; }; };
    first_ = {ink(lampOf("Tirar o desvio", "Centralizar a onda", 297, 173, flag(&Preparation::noBias), Touches::Sound)),
              ink(lampOf("Normalizar", "Aumentar até 0 dB", 297, 195, flag(&Preparation::normalise), Touches::Sound)),
              ink(lampOf("De trás para a frente", "Virar o áudio no tempo", 297, 217, flag(&Preparation::reverse), Touches::Sound)),
              ink(lampOf("Inverter a fase", "Virar a onda de cabeça para baixo", 425, 173, flag(&Preparation::invert), Touches::Sound)),
              ink(lampOf("Passear nos lados", "Ir do lado esquerdo para o direito", 425, 195, flag(&Preparation::fadeSides), Touches::Sound)),
              ink(lampOf("Trocar os lados", "Trocar a esquerda e a direita", 425, 217, flag(&Preparation::swap), Touches::Sound)),
              &dial("Onde o áudio começa:", &Preparation::from, 0, 1, 307, 258).slider,
              &dial("Onde o áudio termina:", &Preparation::to, 0, 1, 349, 258).slider,
              &dial("Entrada suave", &Preparation::fadeIn, 0, 1, 403, 258).slider,
              &dial("Saída suave", &Preparation::fadeOut, 0, 1, 442, 258).slider,
              &dial("Emenda do loop", &Preparation::loopFade, 0, 1, 489, 258).slider,
              &dial("Cortar o silêncio do fim", &Preparation::trim, 0, 1, 528, 258).slider};
    auto& blend = *static_cast<FineSlider*>(first_[10]);
    blend.onDragStart = [this] {
        begin();
        if (auto& k = config(); k.loopEnd <= k.loopStart) k.loopStart = 0.5f, k.loopEnd = 1, k.loopOn = true; // sem um loop não há o que emendar
    };
    other_ = {&dial("Aumentar o volume", &Preparation::boost, 0, 1, 308, 179).slider,
              &dial("Mais grave ou mais agudo", &Preparation::tilt, -1, 1, 350, 179).slider,
              &dial("Modulação em anel", &Preparation::ringMix, 0, 1, 398, 179).slider,
              &dial("Frequência da modulação em anel", &Preparation::ringRate, 0, 1, 438, 179).slider,
              &dial("Corte do filtro", &Preparation::cutoff, 0.02, 1, 489, 179).slider,
              &dial("Ressonância do filtro", &Preparation::resonance, 0, 1, 528, 179).slider,
              ink(lampOf("", "Cortar o que passa de 0 dB", 298, 221, flag(&Preparation::clip), Touches::Sound)),
              &hall_,
              &dial("Quantidade de reverb", &Preparation::reverb, 0, 1, 350, 258).slider,
              &dial("Atraso entre os lados:", &Preparation::sides, -1, 1, 398, 258).slider,
              &dial("Escorregar o tom", &Preparation::pogo, -1, 1, 528, 258).slider};
    hall_.setBounds(297, 245, 30, 27);
    hall_.onClick = [this] { change([this] { channel().prep.hall = !channel().prep.hall; }, Touches::Sound); };
    addChildComponent(hall_);
    wave_.setBounds(6, 300, 547, WaveView::kWave + WaveView::kWhole + 2);
    addAndMakeVisible(wave_);
    showEffects(false);
}

void SamplePage::showEffects(bool second) {
    second_ = second;
    sheets_.choose(second ? 1 : 0);
    for (auto* c : first_) c->setVisible(!second);
    for (auto* c : other_) c->setVisible(second);
    repaint();
}

void SamplePage::fillStretching(MenuBuilder& m) {
    const auto pick = [&](Stretching how) {
        m.radio(utf8(kStretchNames[static_cast<int>(how)]), channel().prep.stretching == how, [this, how] {
            change([&] {
                auto& c = channel();
                c.prep.stretching = how;
                if (how == Stretching::Live && c.prep.steps <= 0 && c.source() != nullptr) // passa a acompanhar o andamento da música
                    c.prep.steps = juce::jmin(sample::kLongestSteps, static_cast<float>(secondsOf(*c.source())) * window_.project().tempo / 15.0f);
            }, Touches::Sound);
        });
    };
    m.header("Enquanto toca");
    pick(Stretching::Tape);
    pick(Stretching::Live);
    m.header("Antes de tocar");
    pick(Stretching::General);
    pick(Stretching::Voice);
    m.header("Especiais");
    pick(Stretching::SlicesLonger);
    pick(Stretching::SlicesMoved);
    m.line();
    pick(Stretching::Auto);
}

void SamplePage::refresh() {
    ChannelPage::refresh();
    const auto& c = channel();
    hall_.set(c.prep.hall);
    disk_->setFaded(c.file.path.isEmpty());
    resample_->setFaded(c.source() == nullptr || std::abs(deviceRate.load() - c.source()->rate) < 0.5f);
    regions_->setFaded(c.file.regions.empty());
    markers_->setFaded(c.file.markers.empty());
    if (c.prep.stretching == Stretching::Auto && c.source() != heard_) { // procurar as batidas demora: uma vez por áudio
        heard_ = c.source();
        beats_ = heard_ != nullptr && (!c.file.regions.empty() || sample::onsets(*heard_).size() > 2);
    }
    wave_.refresh();
}

void SamplePage::paint(juce::Graphics& g) {
    using namespace parts;
    const auto& c = channel();
    drawGroup(g, {6, 52, 270, 37}, 0, {});
    drawLabel(g, "Arquivo", 15, 70);
    const auto name = c.sampleName.isEmpty() ? i18n::tr("(vazio)") : c.sampleName;
    const int dot = name.lastIndexOfChar('.');
    const auto stem = dot > 0 ? name.substring(0, dot) : name;
    const int left = juce::roundToInt(juce::GlyphArrangement::getStringWidth(labelFont(), i18n::tr("Arquivo"))) + 23;
    const juce::Rectangle<int> room(left, 60, 194 - left, 21);
    g.setFont(theme::font(11));
    const int width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::font(11), stem));
    g.setColour(theme::darkInk);
    g.drawText(stem, room, juce::Justification::centredLeft, true);
    if (dot > 0 && width < room.getWidth()) {
        g.setColour(theme::darkInk.withAlpha(0.5f));
        g.drawText(name.substring(dot), room.withTrimmedLeft(width), juce::Justification::centredLeft, false);
    }
    drawGroup(g, {6, 95, 270, 112}, 51, utf8("Conteúdo"));
    drawLabel(g, "Anti-estalo", 16, 183);
    drawGroup(g, {6, 213, 270, 81}, 55, utf8("Reprodução"));
    theme::drawIcon(g, "cycle", {108, 276, 12, 12}, theme::darkInk, 11);
    drawGroup(g, {282, 52, 270, 78}, 367, "Esticar o tempo");
    drawLabel(g, "Modo", 445, 86, juce::Justification::centredRight);
    if (c.prep.stretching == Stretching::Auto && c.source() != nullptr) { // o que ele escolheu
        g.setColour(theme::darkInk.withAlpha(0.75f));
        g.setFont(theme::font(10));
        g.drawText(i18n::tr(utf8(kStretchNames[static_cast<int>(beats_ ? Stretching::SlicesLonger : Stretching::General)])), 456, 98, 94, 18, juce::Justification::centredLeft, false);
    }
    drawGroup(g, {282, 136, 270, 158}, 441, "Efeitos prontos", 332);
    if (second_) {
        g.setColour(theme::darkBody);
        g.fillRoundedRectangle(286, 161, 44, 68, 3);
    }
}

void SamplePage::mouseUp(const juce::MouseEvent& e) {
    if (!juce::Rectangle<int>(16, 60, 180, 22).contains(e.getPosition()) || !e.mouseWasClicked()) return;
    if (const juce::File file(channel().file.path); channel().file.path.isNotEmpty() && file.exists()) file.revealToUser();
}

// ---------------- a onda ----------------

WaveView::WaveView(ChannelWindow& window) : ChannelPage(window) {}

void WaveView::refresh() {
    const auto& c = channel();
    if (c.source() != source_) from_ = 0, to_ = 1;
    source_ = c.source();
    shown_ = c.sample;
    repaint();
}

bool WaveView::looping() const {
    const auto& k = config();
    return shown_ != nullptr && k.loopEnd > k.loopStart;
}

void WaveView::show(double from, double to) {
    const double span = juce::jlimit(0.0005, 1.0, to - from);
    from_ = juce::jlimit(0.0, 1.0 - span, from);
    to_ = from_ + span;
    repaint();
}

void WaveView::drawSound(juce::Graphics& g, juce::Rectangle<int> area, double from, double to, float scale, juce::Colour left, juce::Colour right) const {
    const auto length = shown_->left.size();
    const double first = from * static_cast<double>(length), each = (to - from) * static_cast<double>(length) / area.getWidth();
    const float middle = static_cast<float>(area.getY()) + static_cast<float>(area.getHeight()) * 0.5f, half = static_cast<float>(area.getHeight()) * 0.5f * scale;
    const auto draw = [&](const std::vector<float>& side, juce::Colour colour) {
        juce::Path path;
        if (each < 3) { // bem de perto, amostra por amostra
            const auto begin = static_cast<size_t>(first), end = std::min(length, static_cast<size_t>(first + each * area.getWidth()) + 2);
            for (size_t i = begin; i < end; ++i) {
                const juce::Point<float> p(static_cast<float>(area.getX() + (static_cast<double>(i) - first) / each), middle - side[i] * half);
                if (i == begin) path.startNewSubPath(p);
                else path.lineTo(p);
            }
            g.setColour(colour);
            g.strokePath(path, juce::PathStrokeType(1.3f));
            return;
        }
        std::vector<float> low(static_cast<size_t>(area.getWidth()) + 1), high(low.size());
        for (size_t x = 0; x < low.size(); ++x) { // o menor e o maior de cada coluna; a amostra vizinha entra para não haver buracos
            const auto begin = std::min(length - 1, static_cast<size_t>(first + static_cast<double>(x) * each));
            const auto end = std::min(length, static_cast<size_t>(first + static_cast<double>(x + 1) * each) + 1);
            low[x] = high[x] = side[begin];
            for (size_t i = begin; i < end; i += 1 + (end - begin) / 512) {
                low[x] = std::min(low[x], side[i]);
                high[x] = std::max(high[x], side[i]);
            }
        }
        const auto at = [&](size_t x) { return static_cast<float>(area.getX()) + static_cast<float>(x); };
        path.startNewSubPath(at(0), middle - high[0] * half);
        for (size_t x = 1; x < high.size(); ++x) path.lineTo(at(x), middle - high[x] * half);
        for (size_t x = low.size(); x-- > 0;) path.lineTo(at(x), middle - low[x] * half);
        path.closeSubPath();
        g.setColour(colour);
        g.fillPath(path);
        g.strokePath(path, juce::PathStrokeType(0.9f));
    };
    draw(shown_->right, right);
    draw(shown_->left, left);
}

void WaveView::paint(juce::Graphics& g) {
    const auto big = wave(), small = whole();
    g.setColour(theme::darkEdge);
    g.fillRect(0, 0, getWidth(), kWave);
    g.setColour(juce::Colour(0xff1f2529));
    g.fillRect(big);
    const juce::Colour line(0xff2a3135);
    g.setColour(line);
    for (const int part : {1, 2, 3}) g.fillRect(big.getX(), big.getY() + big.getHeight() * part / 4, big.getWidth(), 1);
    const auto& c = channel();
    const auto kind = c.config.sampleMode == zest::SampleMode::Granular ? juce::String("Granular") : c.config.sampleMode == zest::SampleMode::Slices ? juce::String("Fatias") : juce::String("Sampler");
    g.setColour(juce::Colour(0xff4c555a));
    g.setFont(theme::font(18));
    g.drawText(i18n::tr(kind), big.reduced(8, 5), juce::Justification::topRight, false);
    g.setColour(juce::Colour(0xff3c464b));
    g.fillRect(0, kWave + 1, getWidth(), kWhole);
    g.setColour(juce::Colour(0xff262d31));
    g.fillRect(small);
    for (const float side : {-1.0f, 1.0f}) { // ‹ › nas pontas
        const float x = side < 0 ? 8.0f : static_cast<float>(getWidth()) - 8, y = static_cast<float>(small.getCentreY());
        juce::Path p;
        p.startNewSubPath(x - side * 1.8f, y - 4);
        p.lineTo(x + side * 1.8f, y);
        p.lineTo(x - side * 1.8f, y + 4);
        g.setColour(juce::Colour(0xff1b2125));
        g.strokePath(p, juce::PathStrokeType(1.3f));
    }
    if (shown_ == nullptr) {
        g.setColour(theme::darkInk.withAlpha(0.6f));
        g.setFont(theme::font(11));
        g.drawText(i18n::tr(utf8("Solte um áudio aqui, ou clique na pasta para escolher um")), big, juce::Justification::centred, false);
        return;
    }
    const double seconds = secondsOf(*shown_), span = (to_ - from_) * seconds;
    { // de tempo em tempo, um traço em pé
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(big);
        const double step = std::pow(10.0, std::floor(std::log10(span)));
        const double every = span / step < 2 ? step / 5 : span / step < 5 ? step / 2 : step;
        g.setColour(line);
        for (double t = std::ceil(from_ * seconds / every) * every; t < to_ * seconds; t += every)
            if (t > 0) g.fillRect(juce::roundToInt(xOf(t / seconds)), big.getY(), 1, big.getHeight());
        const auto& k = c.config;
        const bool loop = looping();
        if (loop) {
            g.setColour(juce::Colour(k.loopOn ? 0xff4a3f35 : 0xff33383a));
            g.fillRect(juce::Rectangle<float>::leftTopRightBottom(xOf(k.loopStart), static_cast<float>(big.getY()), xOf(k.loopEnd), static_cast<float>(big.getBottom())));
        }
        drawSound(g, big, from_, to_, 1.0f, juce::Colour(0xfff0f2f3), juce::Colour(0xff9aa3a8));
        if (loop) {
            const juce::Colour tan(k.loopOn ? 0xffd9a870 : 0xff7d868b);
            g.setColour(tan);
            for (const double at : {static_cast<double>(k.loopStart), static_cast<double>(k.loopEnd)}) g.fillRect(xOf(at) - 0.5f, static_cast<float>(big.getY()), 1.0f, static_cast<float>(big.getHeight()));
            const juce::Rectangle<float> tag(xOf(k.loopStart), static_cast<float>(big.getY()), 34, 13);
            g.fillRect(tag);
            g.setColour(juce::Colour(0xff2a2119));
            g.setFont(theme::font(10));
            g.drawText("Loop", tag, juce::Justification::centred, false);
        }
        g.setFont(theme::font(10));
        const auto mark = [&](float at, juce::Colour colour, const juce::String& text) {
            if (at < from_ || at > to_) return;
            g.setColour(colour);
            g.fillRect(xOf(at) - 0.5f, static_cast<float>(big.getY()), 1.0f, static_cast<float>(big.getHeight()));
            if (text.isNotEmpty()) g.drawText(text, juce::roundToInt(xOf(at)) + 4, big.getBottom() - 15, 40, 13, juce::Justification::centredLeft, false);
        };
        if (k.sampleMode == zest::SampleMode::Slices)
            for (int i = 0; i < k.slices; ++i) mark(k.slice[i], juce::Colour(0xffffa830), noteName(60 + i));
        else if (k.sampleMode == zest::SampleMode::Granular) mark(k.grainPosition, juce::Colour(0xffffa830), {});
        else // vários arquivos: onde cada um começa e a nota dele
            for (int i = 0; i < k.zones; ++i) mark(k.zoneStart[i], juce::Colour(0xff8fd6e8), noteName(k.zoneRoot[i]));
    }
    // quantos bits e quantos lados
    const bool two = shown_->left != shown_->right;
    theme::drawIcon(g, two ? "twochannels" : "onechannel", juce::Rectangle<int>(big.getRight() - 17, big.getBottom() - 16, 14, 14).toFloat(), theme::text, 13);
    g.setColour(theme::text);
    g.setFont(theme::font(11));
    g.drawText(juce::String(c.original != nullptr && !c.prep.neutral() ? 32 : c.file.bits > 0 ? c.file.bits : 32), big.getRight() - 60, big.getBottom() - 18, 41, 16, juce::Justification::centredRight, false);
    // o áudio inteiro, com o pedaço de cima aceso
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(small);
        const double w = small.getWidth();
        g.setColour(juce::Colour(0xff39424a));
        g.fillRect(juce::Rectangle<double>(small.getX() + from_ * w, small.getY(), (to_ - from_) * w, small.getHeight()).toFloat());
        drawSound(g, small, 0, 1, 0.9f, juce::Colour(0xffa9b0b4), juce::Colour(0xff7d868b));
    }
}

juce::String WaveView::getTooltip() {
    if (shown_ == nullptr) return i18n::tr(utf8("Solte um áudio aqui"));
    const auto p = getMouseXYRelative();
    const auto big = wave();
    const double seconds = secondsOf(*shown_);
    if (p.y >= kWave || (p.x > big.getRight() - 60 && p.y > big.getBottom() - 18)) {
        const auto& c = channel();
        return juce::String(juce::roundToInt(shown_->rate)) + "Hz, " + juce::String(c.file.bits > 0 ? c.file.bits : 32) + "Bit " + i18n::tr(shown_->left != shown_->right ? utf8("estéreo") : juce::String("mono")) + ", "
               + clockText(seconds) + ", " + i18n::tr(c.keepOnDisk ? "no disco" : "na memória");
    }
    const float level = std::abs(static_cast<float>(big.getCentreY() - p.y)) / (static_cast<float>(big.getHeight()) * 0.5f);
    return clockText(juce::jlimit(0.0, 1.0, at(p.x)) * seconds) + "\t" + (level < 0.0005f ? juce::String("-INF") : juce::String(juce::Decibels::gainToDecibels(level), 2)) + "dB  " + juce::String(level, 2);
}

WaveView::Grab WaveView::grabAt(juce::Point<int> p) const {
    if (shown_ == nullptr) return Grab::None;
    if (p.y >= kWave) return Grab::View;
    if (looping()) {
        const auto near = [&](double at) { return std::abs(static_cast<float>(p.x) - xOf(at)) < 5; };
        if (near(config().loopEnd)) return Grab::End;
        if (near(config().loopStart)) return Grab::Start;
    }
    return Grab::Hear;
}

void WaveView::mouseMove(const juce::MouseEvent& e) {
    const auto g = grabAt(e.getPosition());
    setMouseCursor(g == Grab::Start || g == Grab::End ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void WaveView::mouseDown(const juce::MouseEvent& e) {
    grab_ = Grab::None;
    if (e.mods.isPopupMenu()) {
        MenuBuilder m;
        if (window_.fillSampleMenu) window_.fillSampleMenu(m);
        m.show();
        return;
    }
    grab_ = grabAt(e.getPosition());
    if (grab_ == Grab::Hear && window_.onKeyDown) window_.onKeyDown(config().root, 0.8f);
    if (grab_ == Grab::Start || grab_ == Grab::End) begin();
    if (grab_ == Grab::View) {
        const auto small = whole();
        const double span = to_ - from_;
        if (e.x < small.getX()) show(from_ - span / 4, to_ - span / 4);
        else if (e.x >= small.getRight()) show(from_ + span / 4, to_ + span / 4);
        else {
            const double at = static_cast<double>(e.x - small.getX()) / small.getWidth();
            held_ = at >= from_ && at <= to_ ? at - from_ : span / 2; // fora do pedaço aceso, ele pula para o mouse
            mouseDrag(e);
            return;
        }
        grab_ = Grab::None;
    }
}

void WaveView::mouseDrag(const juce::MouseEvent& e) {
    if (grab_ == Grab::View) {
        const auto small = whole();
        const double from = static_cast<double>(e.x - small.getX()) / small.getWidth() - held_;
        show(from, from + (to_ - from_));
        return;
    }
    if (grab_ != Grab::Start && grab_ != Grab::End) return;
    auto& k = config();
    const auto to = static_cast<float>(juce::jlimit(0.0, 1.0, at(e.x)));
    if (e.mods.isShiftDown()) { // os dois juntos
        const float span = k.loopEnd - k.loopStart, start = juce::jlimit(0.0f, 1.0f - span, grab_ == Grab::Start ? to : to - span);
        k.loopStart = start;
        k.loopEnd = start + span;
    } else if (grab_ == Grab::Start) {
        k.loopStart = juce::jmin(to, k.loopEnd - 0.0005f);
    } else {
        k.loopEnd = juce::jmax(to, k.loopStart + 0.0005f);
    }
    done(Touches::Engine);
    window_.refresh();
}

void WaveView::mouseUp(const juce::MouseEvent&) {
    if (grab_ == Grab::Hear && window_.onKeyUp) window_.onKeyUp(config().root);
    if ((grab_ == Grab::Start || grab_ == Grab::End) && channel().prep.loopFade > 0) done(Touches::Sound); // a emenda depende de onde o loop está
    grab_ = Grab::None;
}

/** A roda aproxima onde o mouse está; com Shift, anda para os lados. */
void WaveView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (shown_ == nullptr) return;
    const double by = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX, span = to_ - from_;
    if (e.mods.isShiftDown()) {
        show(from_ - by * span * 0.5, to_ - by * span * 0.5);
        return;
    }
    const double under = juce::jlimit(0.0, 1.0, at(e.x)), next = juce::jlimit(juce::jmin(1.0, 64.0 / static_cast<double>(shown_->left.size())), 1.0, span * std::pow(0.8, by * 5));
    const double from = under - (under - from_) * next / span;
    show(from, from + next);
}
