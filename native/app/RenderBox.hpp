// "Exportando para…": o que tocar, os formatos, a qualidade e o botão Começar. Aparece depois de escolher o
// arquivo. As seções abrem e fecham pelo título, e o áudio é calculado sem travar a janela.
#pragma once
#include "Ask.hpp"
#include "Dialog.hpp"
#include "Parts.hpp"
#include "Prefs.hpp"
#include "RenderJob.hpp"

class RenderBox final : public Dialog, private juce::Timer {
public:
    /** Os arquivos e o que fazer com eles. */
    struct Choice {
        juce::Array<juce::File> files;
        ExportOptions options;
        bool split = false, splitMaster = true, splitCurrent = false, inserts = true, master = true, show = false;
    };
    /** Prepara o trabalho; ele roda fora da thread da interface. */
    std::function<RenderJob::Task(const Choice&)> onStart;
    std::function<void(const Choice&, const juce::Result&)> onDone;

    RenderBox(const Project& project, const juce::File& file, Mode mode) : Dialog("Exportando para"), project_(project), file_(file), song_(mode == Mode::Song) {
        for (size_t i = 0; i < shut_.size(); ++i) shut_[i] = prefs::flag(foldKey(i).toRawUTF8());
        buildType();
        buildFormat();
        buildQuality();
        buildExtra();
        show_.set(prefs::flag("exportar.mostrar"));
        show_.onClick = [this] { show_.set(!show_.on()); };
        addAndMakeVisible(show_);
        for (auto* b : {&start_, &minimized_}) {
            darken(*b);
            b->setWantsKeyboardFocus(false);
            addAndMakeVisible(*b);
        }
        start_.setButtonText(i18n::tr(theme::utf8("Começar")));
        minimized_.setButtonText(i18n::tr("Exportar minimizado"));
        start_.onClick = [this] { job_ != nullptr ? stop() : begin(false); };
        minimized_.onClick = [this] { begin(true); };
        onEnter = [this] { if (job_ == nullptr) begin(false); };
        update();
        setSize(433, fullHeight());
    }

    juce::Button& startButton() { return start_; }
    bool working() const { return job_ != nullptr; }
    parts::Lamp& formatLamp(int i) { return kinds_[static_cast<size_t>(i)]; }
    /** O que seria exportado agora. */
    Choice choice() const {
        Choice c;
        for (size_t i = 0; i < kinds_.size(); ++i)
            if (kinds_[i].on()) c.files.add(file_.withFileExtension(kTypes[i]));
        auto& o = c.options;
        o.mode = song_ ? Mode::Song : Mode::Pattern;
        o.repeats = kTimes[static_cast<size_t>(pick(kRepeats))];
        o.tail = std::array<ExportTail, 3>{ExportTail::Cut, ExportTail::Leave, ExportTail::Wrap}[static_cast<size_t>(pick(kTail))];
        o.bits = std::array<int, 3>{16, 24, 32}[static_cast<size_t>(pick(kBits))];
        o.flacBits = pick(kFlac) == 0 ? 16 : 24;
        o.flacEffort = static_cast<int>(effort_.getValue());
        o.sides = static_cast<ExportSides>(pick(kSides));
        o.kbps = kMp3[static_cast<size_t>(mp3_.getValue())];
        o.quality = static_cast<int>(ogg_.getValue());
        o.resampling = pick(kResampling);
        o.rate = kRates[static_cast<size_t>(pick(kRate))];
        o.pluginsAtBest = best_.on(), o.allVoices = voices_.on(), o.dither = dither_.on();
        o.markers = markers_.on(), o.loops = loops_.on(), o.noteMarkers = notes_.on(), o.tempoInfo = tempo_.on(), o.trimDelay = trim_.on();
        c.split = split_.on(), c.splitMaster = withMaster_.on(), c.splitCurrent = withCurrent_.on();
        c.inserts = inserts_.on(), c.master = master_.on(), c.show = show_.on();
        return c;
    }

    void layout() override {
        int top = kTitle;
        for (size_t i = 0; i < shut_.size(); ++i) {
            tops_[i] = top;
            top += (shut_[i] ? kBar : kHeights[i]) + 6;
        }
        for (auto& p : parts_) {
            const auto s = static_cast<size_t>(p.section);
            p.what->setVisible(p.inHeader || (!shut_[s] && (!p.when || p.when())));
            if (p.lamp != nullptr) p.lamp->place(p.area.getX(), tops_[s] + p.area.getY());
            else p.what->setBounds(p.area.translated(0, tops_[s]));
        }
        barTop_ = top + 2;
        show_.place(17, barTop_ + 48);
        minimized_.setBounds(226, barTop_ + 33, 128, 33);
        start_.setBounds(358, barTop_ + 33, 68, 33);
    }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        const char* const names[] = {"Tipo do projeto", "Formatos¦saída", "Qualidade", "Diversos"};
        for (size_t i = 0; i < shut_.size(); ++i) drawSection(g, i, names[i]);
        for (const auto& l : labels_) {
            const auto s = static_cast<size_t>(l.section);
            if (shut_[s] || (l.when && !l.when())) continue;
            const float alpha = l.on == nullptr || l.on() ? 1.0f : 0.5f;
            const auto text = i18n::tr(l.value ? l.value() : theme::utf8(l.name));
            g.setFont(l.value ? parts::smallFont() : parts::labelFont());
            g.setColour(theme::darkInk.withMultipliedAlpha(alpha));
            const int y = tops_[s] + l.y;
            if (l.right) theme::drawText(g, text, 0, y - 10, l.x + 1, 20, juce::Justification::centredRight, false);
            else theme::drawText(g, text, l.x, y - 10, 220, 20, juce::Justification::centredLeft, false);
        }
        if (!shut_[0]) {
            g.setFont(theme::font(11.2f));
            g.setColour(theme::darkInk);
            int x = 16;
            for (const auto& t : facts_) {
                theme::drawText(g, t, x, tops_[0] + 62, 200, 20, juce::Justification::centredLeft, false);
                x += juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), t)) + 20;
            }
        }
        drawBar(g);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        for (size_t i = 0; i < shut_.size() && job_ == nullptr; ++i)
            if (juce::Rectangle<int>(kEdge, tops_[i], getWidth() - 2 * kEdge, kBar).contains(e.getPosition())) return fold(i);
        Dialog::mouseDown(e);
    }
    juce::Point<int> foldPoint(int section) const { return {416, tops_[static_cast<size_t>(section)] + 10}; }

private:
    enum List { kMode, kTail, kRepeats, kBits, kSides, kFlac, kResampling, kRate, kLists };
    static constexpr int kBar = 20;
    static constexpr std::array<int, 4> kHeights{90, 141, 109, 138};
    static constexpr std::array<const char*, 7> kTypes{"wav", "mp3", "ogg", "flac", "mid", "m4a", "aiff"};
    static constexpr std::array<int, 14> kMp3{32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
    static constexpr std::array<int, 11> kOgg{64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 500};
    static constexpr std::array<double, 4> kRates{44100, 48000, 88200, 96000};
    static constexpr std::array<int, 4> kTimes{1, 2, 4, 8};
    static constexpr int kM4a = 256; // kbps

    struct Part {
        juce::Component* what;
        int section;
        juce::Rectangle<int> area;
        parts::Lamp* lamp = nullptr; // `area` traz só o centro da luz
        bool inHeader = false;
        std::function<bool()> when = {};
    };
    struct Label {
        int section, x, y;
        bool right;
        const char* name;
        std::function<juce::String()> value = {}; // um valor, em letra menor
        std::function<bool()> on = {}, when = {};
    };

    static juce::String foldKey(size_t section) { return "exportar.fechada." + juce::String(static_cast<int>(section)); }
    int pick(List which) const { return which == kMode ? (song_ ? 0 : 1) : picked_[which]; }
    bool has(int kind) const { return kinds_[static_cast<size_t>(kind)].on(); }

    // ---- montagem ----
    void list(List which, int section, juce::Rectangle<int> area, const char* hint, const char* key, int fallback, std::vector<const char*> names, std::function<bool()> when = {}) {
        lists_[which] = std::make_unique<parts::ListField>(hint);
        auto& f = *lists_[which];
        names_[which] = names;
        if (*key != 0) picked_[which] = juce::jlimit(0, static_cast<int>(names.size()) - 1, prefs::number(key, fallback));
        f.fill = [this, which, key](MenuBuilder& m) {
            const auto& all = names_[which];
            for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                if (which == kResampling && (i == 0 || i == 2 || i == 5)) m.header(theme::utf8(i == 0 ? "Mais rápido, menos qualidade" : i == 2 ? "Qualidade média" : "Mais qualidade, mais lento"));
                m.radio(theme::utf8(all[static_cast<size_t>(i)]), i == pick(which), [this, which, key, i] {
                    if (which == kMode) song_ = i == 0;
                    else picked_[which] = i;
                    if (*key != 0) prefs::set(key, i);
                    update();
                });
            }
        };
        addAndMakeVisible(f);
        parts_.push_back({&f, section, area, nullptr, false, std::move(when)});
    }
    void lamp(parts::Lamp& l, int section, int x, int y, bool on, std::function<void()> clicked = {}) {
        l.set(on);
        l.onClick = [this, &l, clicked = std::move(clicked)] {
            if (clicked) clicked();
            else l.set(!l.on());
            update();
        };
        addAndMakeVisible(l);
        parts_.push_back({&l, section, {x, y, 0, 0}, &l});
    }
    /** `left` e `right`: a primeira e a última marca. */
    void slider(FineSlider& s, int left, int right, int y, int steps, int value, const char* hint) {
        prepareSlider(s);
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setRange(0, steps, 1);
        s.setValue(value, juce::dontSendNotification);
        s.getProperties().set("above", steps);
        s.hint = [this, &s, hint] { return i18n::tr(theme::utf8(hint)) + "\t" + valueOf(s); };
        s.onValueChange = [this] { update(); };
        addAndMakeVisible(s);
        parts_.push_back({&s, 1, {left - 12, y - 17, right - left + 25, 33}});
    }
    juce::String valueOf(const juce::Slider& s) const {
        const auto at = static_cast<size_t>(s.getValue());
        if (&s == &effort_) return i18n::tr(theme::utf8("nível ")) + juce::String(static_cast<int>(at));
        return juce::String(&s == &mp3_ ? kMp3[at] : kOgg[at]) + "kbps";
    }
    void buildType() {
        list(kMode, 0, {54, 29, 101, 23}, "O que exportar", "", 1, {"Música inteira", "Pattern"});
        list(kTail, 0, {208, 29, 114, 23}, "O que fazer com o som que sobra depois do fim", "exportar.sobra", 1, {"Cortar a sobra", "Deixar a sobra", "Juntar a sobra no começo"});
        list(kRepeats, 0, {329, 29, 78, 23}, "Quantas vezes o pattern toca", "exportar.repete", 0, {"1 vez", "2 vezes", "4 vezes", "8 vezes"}, [this] { return !song_; });
        labels_.push_back({0, 47, 40, true, "Modo"});
        labels_.push_back({0, 201, 40, true, "Sobra"});
    }
    void buildFormat() {
        const auto extension = file_.getFileExtension().trimCharactersAtStart(".").toLowerCase();
        constexpr int kAt[] = {17, 70, 123, 176, 229, 278};
        for (int i = 0; i < static_cast<int>(kinds_.size()); ++i) {
            const auto k = static_cast<size_t>(i);
            const bool header = i < 6;
            lamp(kinds_[k], 1, header ? kAt[i] : 322, header ? 10 : 42, extension == kTypes[k]);
            kinds_[k].gap = 19;
            parts_.back().inHeader = header;
        }
        const auto wave = [this] { return has(0) || has(6); };
        labels_.push_back({1, 90, 42, true, "Bits do WAV", {}, wave});
        list(kBits, 1, {98, 31, 79, 23}, "Bits do WAV", "exportar.wav", 0, {"16 bits", "24 bits", "32 bits float"});
        list(kSides, 1, {183, 31, 122, 23}, "Canais do WAV", "", 0, {"Estéreo", "Mono (somado)", "Mono (só o esquerdo)", "Mono (só o direito)"});
        slider(mp3_, 104, 169, 80, 13, prefs::number("exportar.mp3.taxa", 10), "Taxa do MP3");
        labels_.push_back({1, 90, 77, true, "Taxa do MP3", {}, [this] { return has(1); }});
        labels_.push_back({1, 90, 91, true, "", [this] { return valueOf(mp3_); }, [this] { return has(1); }});
        slider(ogg_, 292, 352, 80, 10, prefs::number("exportar.ogg.taxa", 6), "Taxa do OGG");
        labels_.push_back({1, 280, 77, true, "Taxa do OGG", {}, [this] { return has(2); }});
        labels_.push_back({1, 280, 91, true, "", [this] { return valueOf(ogg_); }, [this] { return has(2); }});
        list(kFlac, 1, {98, 106, 79, 23}, "Bits do FLAC", "exportar.flac.bits", 0, {"16 bits", "24 bits"});
        labels_.push_back({1, 90, 117, true, "Bits do FLAC", {}, [this] { return has(3); }});
        slider(effort_, 290, 354, 120, 8, prefs::number("exportar.flac.nivel", 5), "Compressão FLAC");
        labels_.push_back({1, 278, 117, true, "Compressão FLAC", {}, [this] { return has(3); }});
        labels_.push_back({1, 278, 131, true, "", [this] { return valueOf(effort_); }, [this] { return has(3); }});
    }
    void buildQuality() {
        list(kResampling, 2, {82, 29, 111, 23}, "Qualidade ao mudar o tom dos áudios", "exportar.leitura", 4,
             {"Reta, 2 pontos", "Hermite, 6 pontos", "Sinc, 16 pontos", "Sinc, 24 pontos", "Sinc, 32 pontos", "Sinc, 64 pontos", "Sinc, 128 pontos", "Sinc, 256 pontos", "Sinc, 512 pontos"});
        list(kRate, 2, {329, 29, 78, 23}, "Taxa de amostragem", "exportar.amostragem", 1, {"44100 Hz", "48000 Hz", "88200 Hz", "96000 Hz"});
        labels_.push_back({2, 14, 40, false, "Leitura"});
        labels_.push_back({2, 322, 40, true, "Taxa de amostragem"});
        lamp(best_, 2, 21, 70, prefs::flag("exportar.capricho", true));
        lamp(voices_, 2, 196, 70, prefs::flag("exportar.vozes", true));
        lamp(dither_, 2, 21, 91, prefs::flag("exportar.dither"));
    }
    void buildExtra() {
        lamp(markers_, 3, 21, 37, prefs::flag("exportar.marcadores", true));
        lamp(loops_, 3, 21, 58, prefs::flag("exportar.voltas", true));
        lamp(notes_, 3, 21, 79, prefs::flag("exportar.notas"));
        lamp(tempo_, 3, 21, 100, prefs::flag("exportar.tempo"));
        lamp(split_, 3, 196, 37, false);
        for (auto* l : {&withMaster_, &withCurrent_}) l->small = true;
        lamp(withMaster_, 3, 257, 57, true);
        lamp(withCurrent_, 3, 312, 57, false);
        labels_.push_back({3, 211, 57, false, "", [] { return i18n::tr("Incluir"); }, [this] { return split_.on(); }});
        lamp(trim_, 3, 196, 79, prefs::flag("exportar.semsilencio", true));
        lamp(inserts_, 3, 196, 100, true);
        lamp(master_, 3, 196, 122, true);
    }

    // ---- desenho ----
    void drawSection(juce::Graphics& g, size_t i, const char* title) const {
        const juce::Rectangle<int> r(kEdge, tops_[i], getWidth() - 2 * kEdge, shut_[i] ? kBar : kHeights[i]);
        const auto box = r.toFloat();
        const bool atRight = i == 1;
        g.setColour(juce::Colour(shut_[i] ? 0xff363f45 : 0xff3c454b));
        g.fillRect(box);
        const auto name = i18n::tr(theme::utf8(title)) + (shut_[i] ? theme::utf8("…") : juce::String());
        g.setFont(parts::labelFont());
        const float wide = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name);
        if (!shut_[i]) {
            const float end = atRight ? box.getRight() - 21 : box.getX() + wide + 10, y = box.getY();
            juce::Path tab;
            tab.addQuadrilateral(box.getX(), y, end + 11, y, end, y + 20, box.getX(), y + 20);
            g.setColour(juce::Colour(0xff363f45));
            g.fillPath(tab);
            g.setColour(juce::Colour(0xff2c353b));
            g.strokePath(tab, juce::PathStrokeType(1.0f));
        }
        g.setColour(juce::Colour(0xff2c353b));
        g.drawRect(box, 1.0f);
        g.setColour(theme::darkInk.brighter(0.1f));
        if (atRight) theme::drawText(g, name, 0, r.getY(), 403, 20, juce::Justification::centredRight, false);
        else theme::drawText(g, name, r.getX() + 4, r.getY(), 300, 20, juce::Justification::centredLeft, false);
        const float x = 416, y = box.getY() + 10, up = shut_[i] ? -2.0f : 2.0f;
        juce::Path caret;
        caret.startNewSubPath(x - 4, y + up);
        caret.lineTo(x, y - up);
        caret.lineTo(x + 4, y + up);
        g.setColour(juce::Colour(shut_[i] ? 0xffc3cbd0 : 0xff626d74));
        g.strokePath(caret, juce::PathStrokeType(shut_[i] ? 1.8f : 1.2f));
    }
    /** A barra de andamento, que termina em ponta, com quantas vezes a música ainda vai tocar. */
    void drawBar(juce::Graphics& g) const {
        const float l = kEdge + 0.5f, r = static_cast<float>(getWidth() - kEdge) - 0.5f, t = static_cast<float>(barTop_) + 0.5f, b = t + 24;
        juce::Path bar;
        bar.startNewSubPath(l + 4, t);
        bar.lineTo(r - 9, t);
        bar.lineTo(r, (t + b) / 2);
        bar.lineTo(r - 9, b);
        bar.lineTo(l + 4, b);
        bar.quadraticTo(l, b, l, b - 4);
        bar.lineTo(l, t + 4);
        bar.quadraticTo(l, t, l + 4, t);
        bar.closeSubPath();
        g.setGradientFill({juce::Colour(0xff363c40), 0, t, juce::Colour(0xff2d3235), 0, b, false});
        g.fillPath(bar);
        if (job_ != nullptr) {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(bar);
            g.setGradientFill({theme::accent.brighter(0.15f), 0, t, theme::accent.darker(0.15f), 0, b, false});
            g.fillRect(l, t, (r - l) * static_cast<float>(job_->progress()), b - t);
        }
        g.setColour(juce::Colour(0xff20282d));
        g.strokePath(bar, juce::PathStrokeType(1.3f));
        g.setColour(juce::Colour(0xffa3a9ad));
        g.setFont(theme::narrow(18.5f));
        const int left = job_ != nullptr ? juce::jmax(1, job_->passes.load() - job_->done.load()) : juce::jmax(1, passes());
        theme::drawText(g, juce::String(left), 0, barTop_, getWidth() - 19, 25, juce::Justification::centredRight, false);
    }

    // ---- o que muda ----
    int fullHeight() const {
        int h = kTitle;
        for (size_t i = 0; i < shut_.size(); ++i) h += (shut_[i] ? kBar : kHeights[i]) + 6;
        return h + 2 + 33 + 33 + 7;
    }
    void fold(size_t section) {
        shut_[section] = !shut_[section];
        prefs::set(foldKey(section).toRawUTF8(), shut_[section]);
        const int before = getHeight(), next = fullHeight();
        setBounds(getX(), getY() + (before - next) / 2, getWidth(), next); // abre e fecha a partir do meio
        repaint();
    }
    std::vector<int> stems() const {
        std::vector<int> which;
        if (withMaster_.on()) which.push_back(0);
        for (const int i : insertsInUse(project_, song_ ? Mode::Song : Mode::Pattern)) which.push_back(i);
        if (withCurrent_.on()) which.push_back(zest::kCurrent);
        return which;
    }
    int passes() const { return split_.on() ? static_cast<int>(stems().size()) : 1; }
    static juce::String sizeOf(double bytes) {
        const bool big = bytes >= 1024 * 1024;
        return juce::String(bytes / (big ? 1024 * 1024 : 1024), 2) + (big ? " MB" : " KB");
    }
    void update() {
        const auto c = choice();
        juce::StringArray ends;
        for (const auto& f : c.files) ends.add(ends.isEmpty() ? f.getFileName() : f.getFileExtension());
        setTitle("Exportando para", ends.isEmpty() ? file_.getFileNameWithoutExtension() : ends.joinIntoString("/"));
        const double steps = song_ ? project_.songLength() - project_.songStart() : project_.lengthOf(project_.pattern()) * c.options.repeats;
        const std::vector<zest::TempoChange> none;
        const auto& changes = song_ ? project_.tempoChanges : none;
        const double start = song_ ? project_.songStart() : 0;
        double seconds = zest::secondsAt(project_.tempo, changes, start + steps) - zest::secondsAt(project_.tempo, changes, start);
        const int bars = juce::roundToInt(std::ceil(steps / project_.barSteps() - 0.01)), whole = static_cast<int>(seconds);
        const auto text = [](const char* name, const juce::String& value) { return i18n::tr(theme::utf8(name)).replace("#", value); };
        facts_ = {text(bars == 1 ? "Tamanho: # compasso" : "Tamanho: # compassos", juce::String(bars)),
                  text("Duração: #", juce::String(whole / 60) + "'" + juce::String(whole % 60).paddedLeft('0', 2) + "''")};
        if (c.options.tail == ExportTail::Leave) seconds += 2;
        const double frames = seconds * c.options.rate;
        double bytes = 0;
        if (has(0)) bytes += frames * c.options.bits / 8 * (c.options.sides == ExportSides::Stereo ? 2 : 1) * passes();
        if (has(6)) bytes += frames * juce::jmin(24, c.options.bits) / 8 * 2;
        if (has(1)) bytes += seconds * c.options.kbps * 125;
        if (has(2)) bytes += seconds * kOgg[static_cast<size_t>(c.options.quality)] * 125;
        if (has(3)) bytes += frames * c.options.flacBits / 8 * 2 * 0.6;
        if (has(5)) bytes += seconds * kM4a * 125;
        const bool sound = bytes > 0, guess = has(1) || has(2) || has(3) || has(5);
        if (sound) facts_.add(text("Espaço em disco: #", (guess ? "~" : "") + sizeOf(bytes)));

        const auto on = [](juce::Component& what, bool enabled) {
            what.setEnabled(enabled);
            if (auto* l = dynamic_cast<parts::Lamp*>(&what)) l->setFaded(!enabled);
            what.repaint();
        };
        on(*lists_[kBits], has(0) || has(6));
        on(*lists_[kSides], has(0));
        on(mp3_, has(1));
        on(ogg_, has(2));
        on(*lists_[kFlac], has(3));
        on(effort_, has(3));
        for (auto* l : {&markers_, &loops_, &notes_, &tempo_, &split_}) on(*l, has(0));
        for (auto* l : {&withMaster_, &withCurrent_}) on(*l, has(0) && split_.on());
        for (auto* l : {&inserts_, &trim_, &best_, &voices_, &dither_}) on(*l, sound);
        on(master_, sound && !split_.on());
        on(*lists_[kTail], sound);
        on(*lists_[kResampling], sound);
        on(*lists_[kRate], sound);
        for (size_t i = 0; i < lists_.size(); ++i) lists_[i]->setText(i18n::tr(theme::utf8(names_[i][static_cast<size_t>(pick(static_cast<List>(i)))])));
        start_.setEnabled(!c.files.isEmpty());
        minimized_.setEnabled(!c.files.isEmpty());
        layout();
        repaint();
    }
    void remember() const {
        prefs::set("exportar.mp3.taxa", static_cast<int>(mp3_.getValue()));
        prefs::set("exportar.ogg.taxa", static_cast<int>(ogg_.getValue()));
        prefs::set("exportar.flac.nivel", static_cast<int>(effort_.getValue()));
        const std::pair<const char*, const parts::Lamp*> all[] = {{"exportar.capricho", &best_}, {"exportar.vozes", &voices_}, {"exportar.dither", &dither_}, {"exportar.marcadores", &markers_}, {"exportar.voltas", &loops_},
                                                                  {"exportar.notas", &notes_}, {"exportar.tempo", &tempo_}, {"exportar.semsilencio", &trim_}, {"exportar.mostrar", &show_}};
        for (const auto& [key, lamp] : all) prefs::set(key, lamp->on());
        for (size_t i = 0; i < kinds_.size(); ++i)
            if (kinds_[i].on()) {
                prefs::set("exportar.ultimo", kTypes[i]);
                break;
            }
    }

    // ---- o trabalho ----
    void begin(bool minimized) {
        const auto c = choice();
        if (job_ != nullptr || c.files.isEmpty()) return;
        // o arquivo escolhido já foi confirmado na janela de salvar; os dos outros formatos, não
        juce::StringArray there;
        for (const auto& f : c.files)
            if (f != file_ && f.existsAsFile()) there.add(f.getFileName());
        if (there.isEmpty() || (c.split && c.files.size() == 1)) return run(c, minimized);
        const juce::Component::SafePointer<RenderBox> safe(this);
        ask::confirm(i18n::tr(theme::utf8("# já existe. Quer substituir?")), {there.joinIntoString(", ")}, this, [safe, c, minimized] { if (safe != nullptr) safe->run(c, minimized); });
    }
    void run(const Choice& c, bool minimized) {
        if (!onStart || job_ != nullptr) return;
        remember();
        for (auto& p : parts_) p.what->setInterceptsMouseClicks(false, false);
        if (minimized)
            if (auto* window = getTopLevelComponent()->getPeer()) window->setMinimised(true);
        const juce::Component::SafePointer<RenderBox> safe(this);
        job_ = std::make_unique<RenderJob>(onStart(c), [safe, c](const juce::Result& result) {
            if (safe == nullptr) return;
            safe->stopTimer();
            if (safe->onDone) safe->onDone(c, result);
            if (safe != nullptr) safe->dismiss();
        });
        start_.setButtonText(i18n::tr("Cancelar¦tarefa"));
        minimized_.setEnabled(false);
        startTimerHz(30);
        repaint();
    }
    void stop() {
        job_->abort();
        start_.setEnabled(false);
    }
    void timerCallback() override { repaint(0, barTop_ - 1, getWidth(), 28); }

    const Project& project_;
    juce::File file_;
    bool song_;
    std::array<bool, 4> shut_{};
    std::array<int, 4> tops_{};
    int barTop_ = 0;
    juce::StringArray facts_;
    std::vector<Part> parts_;
    std::vector<Label> labels_;
    std::array<std::unique_ptr<parts::ListField>, kLists> lists_;
    std::array<std::vector<const char*>, kLists> names_;
    std::array<int, kLists> picked_{};
    std::array<parts::Lamp, 7> kinds_{parts::Lamp("WAV"), parts::Lamp("MP3"), parts::Lamp("OGG"), parts::Lamp("FLAC"), parts::Lamp("MID"), parts::Lamp("M4A"), parts::Lamp("AIFF")};
    FineSlider mp3_, ogg_, effort_;
    parts::Lamp best_{"Plugins na melhor qualidade", "Avisa os plugins de que não é ao vivo, para os que têm uma qualidade maior"}, voices_{"Sem limite de notas juntas", "Ignora o máximo de notas de cada canal"},
        dither_{"Dithering", "Um ruído muito baixo no lugar da distorção de reduzir para 16 bits"};
    parts::Lamp markers_{"Guardar os marcadores"}, loops_{"Guardar as repetições"}, notes_{"Guardar o começo das notas"}, tempo_{"Guardar o tempo"};
    parts::Lamp split_{"Separar os canais do mixer", "Um WAV por canal do mixer com som"}, withMaster_{"Master"}, withCurrent_{"Atual"}, trim_{"Tirar o silêncio do atraso", "O silêncio que os plugins com atraso põem no começo"},
        inserts_{"Efeitos dos canais do mixer"}, master_{"Efeitos do Master"};
    parts::Lamp show_{"Mostrar os arquivos no fim"};
    juce::TextButton start_, minimized_;
    std::unique_ptr<RenderJob> job_; // por último: ao fechar, ele para antes do resto sumir
};
