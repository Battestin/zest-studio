// "Exportando para…": modo, formato, qualidade e o botão Começar. Aparece depois de escolher o arquivo.
#pragma once
#include "Dialog.hpp"
#include "Prefs.hpp"
#include "Project.hpp"

class RenderBox final : public Dialog {
public:
    RenderBox(const Project& project, const juce::File& file, Mode mode)
        : Dialog("Exportando para", file.getFileName()), project_(project), file_(file) {
        const auto list = [this](juce::Component& in, juce::ComboBox& box, std::initializer_list<const char*> names, int chosen) {
            int id = 0;
            for (const auto* name : names) box.addItem(i18n::tr(theme::utf8(name)), ++id);
            box.setSelectedId(chosen, juce::dontSendNotification);
            box.setWantsKeyboardFocus(false);
            box.onChange = [this] { update(); };
            in.addAndMakeVisible(box);
        };
        for (auto* g : {&type_, &format_, &quality_, &extra_}) addAndMakeVisible(*g);
        list(type_, mode_, {"Pattern", "Música inteira"}, mode == Mode::Song ? 2 : 1);
        list(type_, tail_, {"Cortar", "Deixar terminar", "Juntar no começo"}, prefs::number("exportar.fim", 2));
        list(format_, bits_, {"16 bits", "24 bits", "32 bits float"}, prefs::number("exportar.bits", 1));
        list(format_, flac_, {"16 bits", "24 bits"}, prefs::number("exportar.flac", 2));
        list(quality_, rate_, {"44100 Hz", "48000 Hz", "88200 Hz", "96000 Hz"}, prefs::number("exportar.taxa", 2));
        list(type_, repeats_, {"1 vez", "2 vezes", "4 vezes", "8 vezes"}, prefs::number("exportar.vezes", 1));
        const char* const names[] = {"WAV", "MP3", "OGG", "FLAC", "AIFF", "MID"};
        const juce::StringArray types{"wav", "mp3", "ogg", "flac", "aiff", "mid"};
        const auto extension = file.getFileExtension().trimCharactersAtStart(".").toLowerCase();
        for (int i = 0; i < 6; ++i) {
            auto& b = kinds_[static_cast<size_t>(i)];
            b.setButtonText(names[i]);
            b.setRadioGroupId(71);
            b.setToggleState(types[i] == extension, juce::dontSendNotification);
            b.setWantsKeyboardFocus(false);
            b.onClick = [this, ext = types[i]] {
                file_ = file_.withFileExtension(ext);
                setTitle("Exportando para", file_.getFileName());
                update();
            };
            format_.addAndMakeVisible(b);
        }
        const auto slider = [this](juce::Slider& s, double low, double high, double step, double value) {
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(low, high, step);
            s.setValue(value, juce::dontSendNotification);
            s.setWantsKeyboardFocus(false);
            s.onValueChange = [this] { update(); };
            format_.addAndMakeVisible(s);
        };
        slider(mp3_, 0, 6, 1, prefs::number("exportar.mp3", 6));
        slider(ogg_, 0, 10, 1, prefs::number("exportar.ogg", 8));
        const auto toggle = [this](juce::ToggleButton& b, juce::Component& in, const char* text, bool on) {
            b.setButtonText(theme::utf8(text));
            b.setToggleState(on, juce::dontSendNotification);
            b.setWantsKeyboardFocus(false);
            b.onClick = [this] { update(); };
            in.addAndMakeVisible(b);
        };
        toggle(split_, extra_, "Um arquivo por canal", false);
        toggle(buses_, extra_, "Um arquivo por grupo do mixer", false);
        toggle(inserts_, extra_, "Usar os efeitos dos canais do mixer", true);
        toggle(master_, extra_, "Usar os efeitos do Master", true);
        toggle(show_, *this, "Mostrar os arquivos no fim", prefs::flag("exportar.mostrar"));
        split_.onClick = [this] { if (split_.getToggleState()) buses_.setToggleState(false, juce::dontSendNotification); update(); };
        buses_.onClick = [this] { if (buses_.getToggleState()) split_.setToggleState(false, juce::dontSendNotification); update(); };
        for (auto* t : {&modeText_, &tailText_, &repeatsText_, &length_, &time_, &space_}) type_.addAndMakeVisible(*t);
        for (auto* t : {&bitsText_, &mp3Text_, &oggText_, &flacText_, &mp3Value_, &oggValue_}) format_.addAndMakeVisible(*t);
        quality_.addAndMakeVisible(rateText_);
        start_.setButtonText(i18n::tr(theme::utf8("Começar")));
        darken(start_);
        start_.onClick = [this] { begin(); };
        onEnter = start_.onClick;
        addAndMakeVisible(start_);
        setSize(433, 500);
        update();
    }

    /** Recebe o arquivo e o que fazer. A janela fecha sozinha depois. */
    struct Choice {
        juce::File file;
        ExportOptions options;
        bool channels = false, buses = false, inserts = true, master = true, show = false;
    };
    std::function<void(const Choice&)> onStart;
    juce::Button& startButton() { return start_; }

    void layout() override {
        const int w = getWidth() - 2 * kEdge;
        type_.setBounds(kEdge, kTitle, w, 90);
        modeText_.setBounds(8, 30, 40, 20);
        mode_.setBounds(50, 29, 102, 22);
        tailText_.setBounds(166, 30, 32, 20);
        tail_.setBounds(200, 29, 114, 22);
        repeatsText_.setBounds(322, 30, 10, 20);
        repeats_.setBounds(322, 29, 78, 22);
        length_.setBounds(8, 62, 120, 18);
        time_.setBounds(130, 62, 120, 18);
        space_.setBounds(252, 62, 160, 18);
        format_.setBounds(kEdge, 124, w, 141);
        int x = 4;
        for (auto& b : kinds_) {
            b.setBounds(x, 0, 52, 20);
            x += 52;
        }
        bitsText_.setBounds(4, 32, 80, 20);
        bits_.setBounds(90, 31, 98, 22);
        flacText_.setBounds(200, 32, 80, 20);
        flac_.setBounds(284, 31, 78, 22);
        mp3Text_.setBounds(4, 66, 80, 16);
        mp3Value_.setBounds(4, 82, 80, 14);
        mp3_.setBounds(90, 64, 100, 26);
        oggText_.setBounds(200, 66, 80, 16);
        oggValue_.setBounds(200, 82, 80, 14);
        ogg_.setBounds(284, 64, 100, 26);
        quality_.setBounds(kEdge, 271, w, 62);
        rateText_.setBounds(8, 30, 116, 20);
        rate_.setBounds(128, 29, 110, 22);
        extra_.setBounds(kEdge, 339, w, 84);
        split_.setBounds(6, 28, 200, 20);
        buses_.setBounds(6, 49, 200, 20);
        inserts_.setBounds(210, 28, 206, 20);
        master_.setBounds(210, 49, 206, 20);
        show_.setBounds(8, 456, 220, 20);
        start_.setBounds(getWidth() - 76, 447, 68, 33);
    }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        // a barra de andamento, que termina em ponta
        juce::Path bar;
        const float l = 7.5f, r = static_cast<float>(getWidth()) - 7.5f, t = 429.5f, b = 441.5f;
        bar.startNewSubPath(l, t);
        bar.lineTo(r - 5, t);
        bar.lineTo(r, (t + b) / 2);
        bar.lineTo(r - 5, b);
        bar.lineTo(l, b);
        bar.closeSubPath();
        g.setColour(juce::Colour(0xff373d41));
        g.fillPath(bar);
        if (working_) {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(bar);
            g.setColour(theme::accent);
            g.fillRect(l, t, (r - l), b - t);
        }
        g.setColour(juce::Colour(0xff20282d));
        g.strokePath(bar, juce::PathStrokeType(1.0f));
    }

private:
    static constexpr int kKbps[7] = {96, 128, 160, 192, 224, 256, 320};
    juce::String kind() const { return file_.getFileExtension().trimCharactersAtStart(".").toLowerCase(); }
    void update() {
        const auto ext = kind();
        const bool song = mode_.getSelectedId() == 2, midi = ext == "mid";
        repeats_.setVisible(!song);
        repeatsText_.setVisible(false);
        const double steps = song ? project_.songLength() : project_.lengthOf(project_.pattern()) * times();
        double seconds = zest::secondsAt(project_.tempo, song ? project_.tempoChanges : std::vector<zest::TempoChange>{}, steps);
        if (tail_.getSelectedId() == 2 && !midi) seconds += 2;
        const int bars = juce::roundToInt(std::ceil(steps / project_.barSteps() - 0.01));
        length_.set(theme::utf8("Tamanho: ") + juce::String(bars) + (bars == 1 ? " compasso" : " compassos"));
        time_.set(theme::utf8("Duração: ") + juce::String(static_cast<int>(seconds) / 60) + "'" + juce::String(static_cast<int>(seconds) % 60).paddedLeft('0', 2) + "''");
        double bytes = 0;
        if (ext == "wav" || ext == "aiff") bytes = seconds * rate() * 2 * depth() / 8;
        else if (ext == "flac") bytes = seconds * rate() * 2 * depth() / 8 * 0.6;
        else if (ext == "mp3") bytes = seconds * kKbps[static_cast<int>(mp3_.getValue())] * 125;
        else if (ext == "ogg") bytes = seconds * (64 + ogg_.getValue() * 40) * 125;
        space_.set(midi ? juce::String() : theme::utf8("Espaço: ") + juce::File::descriptionOfSizeInBytes(static_cast<juce::int64>(bytes)));
        const auto on = [](std::initializer_list<juce::Component*> list, bool enabled) { for (auto* c : list) { c->setEnabled(enabled); c->repaint(); } };
        on({&bits_, &bitsText_}, ext == "wav" || ext == "aiff");
        on({&flac_, &flacText_}, ext == "flac");
        on({&mp3_, &mp3Text_, &mp3Value_}, ext == "mp3");
        on({&ogg_, &oggText_, &oggValue_}, ext == "ogg");
        on({&rate_, &rateText_, &tail_, &tailText_, &inserts_, &master_, &split_, &buses_}, !midi);
        mp3Value_.set(juce::String(kKbps[static_cast<int>(mp3_.getValue())]) + " kbps");
        oggValue_.set(theme::utf8("nível ") + juce::String(static_cast<int>(ogg_.getValue())));
    }
    int times() const { return 1 << (repeats_.getSelectedId() - 1); }
    double rate() const { return std::array<double, 4>{44100, 48000, 88200, 96000}[static_cast<size_t>(juce::jlimit(0, 3, rate_.getSelectedId() - 1))]; }
    int depth() const {
        if (kind() == "flac") return flac_.getSelectedId() == 1 ? 16 : 24;
        return bits_.getSelectedId() == 1 ? 16 : bits_.getSelectedId() == 3 ? 32 : 24;
    }
    void begin() {
        if (working_) return;
        working_ = true;
        start_.setEnabled(false);
        repaint();
        prefs::set("exportar.fim", tail_.getSelectedId());
        prefs::set("exportar.bits", bits_.getSelectedId());
        prefs::set("exportar.flac", flac_.getSelectedId());
        prefs::set("exportar.taxa", rate_.getSelectedId());
        prefs::set("exportar.vezes", repeats_.getSelectedId());
        prefs::set("exportar.mp3", static_cast<int>(mp3_.getValue()));
        prefs::set("exportar.ogg", static_cast<int>(ogg_.getValue()));
        prefs::set("exportar.mostrar", show_.getToggleState());
        prefs::set("exportar.ultimo", kind());
        Choice c;
        c.file = file_;
        c.options.mode = mode_.getSelectedId() == 2 ? Mode::Song : Mode::Pattern;
        c.options.repeats = times();
        c.options.bits = depth();
        c.options.tail = tail_.getSelectedId() == 1 ? ExportTail::Cut : tail_.getSelectedId() == 3 ? ExportTail::Wrap : ExportTail::Leave;
        c.options.rate = rate();
        c.options.kbps = kKbps[static_cast<int>(mp3_.getValue())];
        c.options.quality = static_cast<int>(ogg_.getValue());
        c.channels = split_.getToggleState();
        c.buses = buses_.getToggleState();
        c.inserts = inserts_.getToggleState();
        c.master = master_.getToggleState();
        c.show = show_.getToggleState();
        // a janela se pinta com a barra acesa antes do trabalho pesado
        juce::Timer::callAfterDelay(60, [safe = juce::Component::SafePointer<RenderBox>(this), c] {
            if (safe == nullptr) return;
            if (safe->onStart) safe->onStart(c);
            if (safe != nullptr) safe->dismiss();
        });
    }

    const Project& project_;
    juce::File file_;
    Group type_{"Tipo do projeto"}, format_{"Formato de saída", true}, quality_{"Qualidade"}, extra_{"Diversos"};
    juce::ComboBox mode_, tail_, bits_, flac_, rate_, repeats_;
    std::array<juce::ToggleButton, 6> kinds_;
    juce::Slider mp3_, ogg_;
    juce::ToggleButton split_, buses_, inserts_, master_, show_;
    Text modeText_{"Modo", juce::Justification::centredRight}, tailText_{"Fim", juce::Justification::centredRight}, repeatsText_, length_, time_, space_;
    Text bitsText_{"Bits (WAV)", juce::Justification::centredRight}, flacText_{"Bits (FLAC)", juce::Justification::centredRight};
    Text mp3Text_{"Taxa (MP3)", juce::Justification::centredRight}, oggText_{"Qualidade (OGG)", juce::Justification::centredRight};
    Text mp3Value_{{}, juce::Justification::centredRight, 9.5f}, oggValue_{{}, juce::Justification::centredRight, 9.5f};
    Text rateText_{"Taxa de amostragem"};
    juce::TextButton start_;
    bool working_ = false;
};
