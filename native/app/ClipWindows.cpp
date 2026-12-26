#include "ClipWindows.hpp"
#include "Controls.hpp"
#include "Parts.hpp"
#include "ToolParts.hpp"

using theme::utf8;

namespace {
constexpr float kQuietest = -96; // dB: daí para baixo, silêncio
constexpr juce::uint32 kArc = 0xffffa830;

float gainOf(double db) { return db <= kQuietest ? 0.0f : juce::jmin(kMaxClipGain, juce::Decibels::decibelsToGain(static_cast<float>(db), kQuietest)); }
double dbOf(float gain) { return juce::jlimit<double>(kQuietest, 36, juce::Decibels::gainToDecibels(gain, kQuietest)); }

// ---------------- propriedades ----------------

/** Um clipe: os níveis, o lado em que toca e o tempo dele. Vários: quanto mudar os níveis e o que fazer com cada um. */
class PropertiesWindow final : public ClipProperties {
public:
    PropertiesWindow(Project& project, Host host) : ClipProperties(utf8("Propriedades do clipe -")), project_(project), host_(std::move(host)) {
        setSize(204, 417);
        addAndMakeVisible(levels_);
        addAndMakeVisible(time_);
        dial(gain_, 41, "Ganho do clipe", kQuietest, 36, 0, 1, [](double v) { return v <= kQuietest ? juce::String("-INF dB") : juce::String(v, 1) + "dB"; });
        dial(pan_, 82, "Pan do clipe", -1, 1, 0, 1 / 16.0, [](double v) { return i18n::tr(sideText(static_cast<float>(v))); });
        dial(pitch_, 123, "Tom do clipe (semitons)", -12, 12, 0, 1, [](double v) { return juce::String(juce::roundToInt(v)) + " " + i18n::tr("semitons"); });
        dial(fine_, 161, "Afinação fina do clipe (centésimos)", -100, 100, 0, 6, [](double v) { return juce::String(juce::roundToInt(v)) + " " + i18n::tr("centésimos"); });
        pitch_.setRange(-12, 12, 1);
        fine_.setRange(-100, 100, 1);
        gain_.aside = true;
        gain_.getProperties().set("menu", true);
        gain_.choices = {{"Zerar", 0, {}}, {"Normalizar", 0, [this] { normalise(); }}};
        lamp(mute_, 123, [](Clip& c) { c.muted = !c.muted; });
        lamp(reverse_, 144, [](Clip& c) { c.reverse = !c.reverse; });

        static constexpr const char* kLabels[] = {"Mudo", "Ao contrário", "Níveis"};
        for (int i = 0; i < 3; ++i) {
            auto& f = lists_[static_cast<size_t>(i)];
            f.fill = [this, i](MenuBuilder& m) {
                for (int k = 0; k < static_cast<int>(names(i).size()); ++k) m.pick(names(i)[static_cast<size_t>(k)], ways_[static_cast<size_t>(i)] == k, "", [this, i, k] { setWay(i, k); });
            };
            levels_.add(f, {20, 113 + i * 29, 90, 23});
            auto& label = labels_[static_cast<size_t>(i)];
            label.text = utf8(kLabels[i]);
            label.where = juce::Justification::centredRight;
            levels_.add(label, {112, 113 + i * 29, 65, 23});
        }
        for (auto* section : {&levels_, &time_})
            section->onFold = [this] {
                layout();
                show(which_); // só o que vale para estes clipes volta
            };

        parts::prepareButton(unstretch_, "Tirar o esticamento", "", "Voltar o clipe ao tamanho original");
        unstretch_.getProperties().set("dark", "light");
        unstretch_.onClick = [this] { change([](Clip& c) { c.stretch = 1; }); };
        time_.add(unstretch_, {40, 240, 124, 24});
        time_.label("Começo¦clipe", 131, 284, juce::Justification::centredLeft);
        time_.label("Duração¦clipe", 131, 314, juce::Justification::centredLeft);
        time_.add(start_, {20, 272, 105, 25});
        time_.add(length_, {20, 301, 105, 25});
        length_.low = 1;
        for (auto* box : {&start_, &length_}) box->notch = 4;
        start_.written = [this](int ticks) { return project_.placeText(static_cast<float>(ticks) / 24, Mode::Song); };
        start_.onStart = length_.onStart = [this] { before(); };
        start_.onChange = [this](int ticks) { onClip([&](Clip& c) { c.start = juce::jmin(static_cast<float>(ticks) / 24, kMaxSongSteps - 1); }); };
        length_.onChange = [this](int ticks) {
            onClip([&](Clip& c) {
                const auto all = arrange::edges(project_, {which_.front()}, true, false);
                arrange::drag(project_, all, static_cast<float>(ticks) / 24 - project_.clipLength(c));
            });
        };

        parts::prepareButton(channel_, "Configurações do canal", "", "Abrir as configurações do canal deste clipe");
        channel_.getProperties().set("dark", "light");
        channel_.onClick = [this] { if (valid() && host_.openChannel) host_.openChannel(clip().channel); };
        addAndMakeVisible(channel_);
        reset_.onClick = [this] {
            change([this](Clip& c) {
                auto made = arrange::fresh(project_, sourceOf(c), c.track, c.start);
                made.group = c.group;
                made.take = c.take;
                made.chosen = c.chosen;
                c = made;
            });
            show(which_);
        };
        addAndMakeVisible(reset_);
    }

    void show(const arrange::Chosen& which) override {
        arrange::Chosen sounds;
        for (const auto i : which)
            if (i < project_.clips.size() && project_.clips[i].isAudio()) sounds.push_back(i);
        if (sounds.empty()) { // nada escolhido: continua no de antes, se ele ainda existe
            if (which_.size() != 1 || !valid()) return;
            sounds = which_;
        }
        const bool other = sounds != which_;
        which_ = sounds;
        const auto& c = clip();
        const bool one = which_.size() == 1;
        if (other || one) origin_ = copies();
        setTitle(utf8("Propriedades do clipe -"), one ? project_.channels[static_cast<size_t>(c.channel)].name : i18n::tr("Seleção"));
        if (one) {
            const float whole = std::trunc(c.pitch);
            if (!held_) {
                gain_.setValue(dbOf(c.gain), juce::dontSendNotification);
                pan_.setValue(c.pan, juce::dontSendNotification);
                pitch_.setValue(whole, juce::dontSendNotification);
                fine_.setValue(std::round((c.pitch - whole) * 100), juce::dontSendNotification);
            }
            mute_.set(c.muted);
            reverse_.set(c.reverse);
            start_.bar = length_.bar = juce::jmax(24, juce::roundToInt(project_.meterAt(c.start).meter.barSteps() * 24));
            start_.set(juce::roundToInt(c.start * 24));
            length_.set(juce::roundToInt(project_.clipLength(c) * 24));
        } else if (other) {
            for (auto* knob : {&gain_, &pan_, &pitch_, &fine_}) knob->setValue(0, juce::dontSendNotification);
            ways_ = {0, 0, ways_[2]};
        }
        last_ = {gain_.getValue(), pan_.getValue(), pitch_.getValue(), fine_.getValue()};
        for (auto* lamp : {&mute_, &reverse_}) lamp->setVisible(one && !levels_.folded());
        for (int i = 0; i < 3; ++i) {
            lists_[static_cast<size_t>(i)].setText(i18n::tr(utf8(names(i)[static_cast<size_t>(ways_[static_cast<size_t>(i)])])));
            lists_[static_cast<size_t>(i)].setVisible(!one && !levels_.folded());
            labels_[static_cast<size_t>(i)].setVisible(!one && !levels_.folded());
        }
        for (juce::Component* part : {static_cast<juce::Component*>(&start_), static_cast<juce::Component*>(&length_), static_cast<juce::Component*>(&channel_)}) part->setEnabled(one);
        unstretch_.setEnabled(std::any_of(which_.begin(), which_.end(), [this](size_t i) { return std::abs(project_.clips[i].stretch - 1) > 0.0005f; }));
        repaint();
    }
    void layout() override {
        // o quadro de baixo sobe quando o de cima é recolhido
        int y = 28;
        levels_.setTopLeftPosition(7, y);
        y += levels_.getHeight() + 6;
        time_.setTopLeftPosition(7, y);
        y += time_.getHeight() + 7;
        channel_.setBounds(7, y, 190, 30);
        reset_.setBounds(7, y + 35, 60, 29);
        setSize(204, y + 71);
    }

private:
    using Way = std::array<int, 3>;
    static const std::vector<const char*>& names(int list) {
        static const std::vector<const char*> all[] = {{"Não mudar", "Silenciar todos", "Reativar todos", "Trocar o de cada um"},
                                                       {"Não mudar", "Todos ao contrário", "Todos para a frente", "Trocar o de cada um"},
                                                       {"Igualar", "Deslocar", "Somar¦clipes"}};
        return all[list];
    }
    Clip& clip() { return project_.clips[which_.front()]; }
    bool valid() const { return !which_.empty() && which_.front() < project_.clips.size() && project_.clips[which_.front()].isAudio(); }
    std::vector<Clip> copies() const {
        std::vector<Clip> out;
        for (const auto i : which_) out.push_back(project_.clips[i]);
        return out;
    }
    void before() { if (host_.before) host_.before(); }
    /** Muda cada clipe mostrado, dentro de um gesto que já guardou o desfazer. */
    void onClip(const std::function<void(Clip&)>& how) {
        for (const auto i : which_)
            if (i < project_.clips.size() && project_.clips[i].isAudio()) how(project_.clips[i]);
        if (host_.after) host_.after();
    }
    void change(const std::function<void(Clip&)>& how) {
        before();
        onClip(how);
    }
    void dial(FineSlider& s, int x, const char* name, double low, double high, double usual, double wheel, std::function<juce::String(double)> written) {
        const bool middle = low == -high;
        parts::prepareDial(s, {x, 72}, 32, kArc);
        s.getProperties().set("size", 32);
        if (middle) s.getProperties().set("middle", true);
        s.getProperties().set("wheel", wheel / (high - low));
        s.setRange(low, high);
        s.setValue(usual, juce::dontSendNotification);
        s.setDoubleClickReturnValue(true, usual);
        s.hint = [&s, name, written] { return i18n::tr(utf8(name)) + "\t" + written(s.getValue()); };
        s.written = written;
        s.onDragStart = [this] {
            held_ = true;
            before();
        };
        s.onDragEnd = [this] { held_ = false; };
        s.onValueChange = [this] { turn(); };
        levels_.add(s, s.getBounds().expanded(5));
    }
    void lamp(parts::Lamp& l, int y, void (*flip)(Clip&)) {
        l.onClick = [this, flip] { change(flip); };
        l.place(30, y);
        levels_.add(l, l.getBounds());
    }
    /** Um knob andou: num clipe só, o valor é o dele; em vários, a lista de níveis diz como. */
    void turn() {
        const std::array<double, 4> now{gain_.getValue(), pan_.getValue(), pitch_.getValue(), fine_.getValue()};
        const int way = which_.size() == 1 ? 0 : ways_[2];
        size_t at = 0;
        onClip([&](Clip& c) {
            const Clip& was = way == 1 && at < origin_.size() ? origin_[at] : c;
            ++at;
            if (way == 0) {
                c.gain = gainOf(now[0]);
                c.pan = static_cast<float>(now[1]);
                c.pitch = static_cast<float>(now[2] + now[3] / 100);
                return;
            }
            const auto by = [&](size_t k) { return way == 1 ? now[k] : now[k] - last_[k]; };
            c.gain = gainOf(juce::jlimit<double>(kQuietest, 36, dbOf(was.gain) + by(0)));
            c.pan = static_cast<float>(juce::jlimit(-1.0, 1.0, was.pan + by(1)));
            c.pitch = static_cast<float>(juce::jlimit(-13.0, 13.0, was.pitch + by(2) + by(3) / 100));
        });
        last_ = now;
    }
    void setWay(int list, int way) {
        ways_[static_cast<size_t>(list)] = way;
        if (list < 2 && way > 0)
            change([&](Clip& c) {
                bool& flag = list == 0 ? c.muted : c.reverse;
                flag = way == 1 || (way == 3 && !flag);
            });
        if (list == 2) { // a conta recomeça de como eles estão agora
            origin_ = copies();
            for (auto* knob : {&gain_, &pan_, &pitch_, &fine_}) knob->setValue(0, juce::dontSendNotification);
        }
        lists_[static_cast<size_t>(list)].setText(i18n::tr(utf8(names(list)[static_cast<size_t>(way)])));
        show(which_);
    }
    /** O pico de cada clipe vai para 0 dB. */
    void normalise() {
        change([this](Clip& c) {
            const float peak = arrange::peakOf(project_, c);
            if (peak > 0.00001f) c.gain = juce::jmin(kMaxClipGain, 1 / peak);
        });
        show(which_);
    }

    Project& project_;
    Host host_;
    arrange::Chosen which_;
    std::vector<Clip> origin_; // como cada um era quando a conta começou
    std::array<double, 4> last_{};
    Way ways_{0, 0, 1};
    bool held_ = false;
    parts::Section levels_{"Níveis", parts::Section::Head::Name, {7, 28, 190, 179}, true}, time_{"Tempo", parts::Section::Head::Name, {7, 213, 190, 126}, true};
    FineSlider gain_, pan_, pitch_, fine_;
    parts::Lamp mute_{"Mudo", "Silenciar o clipe"}, reverse_{"Ao contrário", "Tocar de trás para a frente"};
    std::array<parts::ListField, 3> lists_{parts::ListField("Mudo"), parts::ListField("Ao contrário"), parts::ListField("Níveis")};
    std::array<Text, 3> labels_;
    juce::TextButton unstretch_, channel_;
    parts::TimeBox start_{"Começo do clipe\tcompasso:passo:tique", true}, length_{"Duração do clipe\tcompasso:passo:tique", false};
    parts::EndButton reset_{"Restaurar¦ferramenta", false};
};

// ---------------- juntar arranjos ----------------

class BringWindow final : public Dialog {
public:
    BringWindow(const juce::StringArray& names, std::function<void(int, int, arrange::Blend)> done) : Dialog("Juntar arranjo"), done_(std::move(done)) {
        setSmallTitle();
        setSize(303, 143);
        addAndMakeVisible(group_);
        group_.label("Arranjo de origem", 121, 49);
        group_.label("Posição", 57, 80);
        group_.label("Modo", 204, 80);
        list(from_, {133, 38, 150, 23}, names, now_[0]);
        list(place_, {64, 69, 62, 23}, {utf8("Início"), utf8("Atual"), utf8("Fim¦posição")}, now_[1]);
        list(how_, {211, 69, 72, 23}, {"Inserir", "Juntar", utf8("Trocar¦arranjo")}, now_[2]);
        from_.plain = true;
        parts::prepareButton(accept_, "Aceitar", "", "");
        accept_.getProperties().set("dark", "light");
        accept_.setBounds(236, 107, 60, 29);
        accept_.onClick = [this] {
            if (done_) done_(now_[0], now_[1], static_cast<arrange::Blend>(now_[2]));
            dismiss();
        };
        addAndMakeVisible(accept_);
        onEnter = [this] { accept_.onClick(); };
    }

private:
    void list(parts::ListField& f, juce::Rectangle<int> area, const juce::StringArray& names, int& value) {
        f.setText(i18n::tr(names[value]));
        f.fill = [&f, &value, names](MenuBuilder& m) {
            for (int i = 0; i < names.size(); ++i)
                m.pick(names[i], i == value, "", [&f, &value, i, name = names[i]] {
                    value = i;
                    f.setText(i18n::tr(name));
                });
        };
        group_.add(f, area);
    }
    std::function<void(int, int, arrange::Blend)> done_;
    std::array<int, 3> now_{};
    parts::Section group_{"", parts::Section::Head::None, {7, 28, 289, 73}};
    parts::ListField from_{"Arranjo de origem"}, place_{"Posição"}, how_{"Modo"};
    juce::TextButton accept_;
};

// ---------------- marcadores da área de performance ----------------

class MarkersWindow final : public Dialog {
public:
    explicit MarkersWindow(std::function<void(int, float)> done) : Dialog(theme::utf8("Marcadores¦performance")), done_(std::move(done)) {
        setDark();
        setSmallTitle();
        setSize(156, 142);
        addAndMakeVisible(group_);
        group_.label("Quantos¦marcadores", 84, 49);
        group_.label("Distância¦marcadores", 84, 77);
        list(count_, {90, 38, 47, 23}, {"4", "8", "16", "32", "64"}, chosen_[0]);
        list(space_, {90, 66, 47, 23}, {"1 tempo", "2 tempos", "1 compasso", "2 compassos", "4 compassos", "8 compassos", "16 compassos", "32 compassos"}, chosen_[1]);
        parts::prepareButton(accept_, "Aceitar", "", "");
        accept_.getProperties().set("dark", "light");
        accept_.setBounds(89, 107, 60, 29);
        accept_.onClick = [this] {
            static constexpr float kBars[] = {0.25f, 0.5f, 1, 2, 4, 8, 16, 32};
            if (done_) done_(4 << chosen_[0], kBars[chosen_[1]]);
            dismiss();
        };
        addAndMakeVisible(accept_);
        onEnter = [this] { accept_.onClick(); };
    }

private:
    void list(parts::ListField& f, juce::Rectangle<int> area, const juce::StringArray& names, int& value) {
        f.setText(i18n::tr(names[value]));
        f.fill = [&f, &value, names](MenuBuilder& m) {
            for (int i = 0; i < names.size(); ++i)
                m.pick(names[i], i == value, "", [&f, &value, i, name = names[i]] {
                    value = i;
                    f.setText(i18n::tr(name));
                });
        };
        group_.add(f, area);
    }
    std::function<void(int, float)> done_;
    std::array<int, 2> chosen_{2, 4};
    parts::Section group_{"", parts::Section::Head::None, {7, 28, 142, 73}};
    parts::ListField count_{"Quantos marcadores"}, space_{"Distância entre os marcadores"};
    juce::TextButton accept_;
};
} // namespace

std::unique_ptr<ClipProperties> makeClipProperties(Project& project, ClipProperties::Host host) { return std::make_unique<PropertiesWindow>(project, std::move(host)); }
std::unique_ptr<Dialog> makeMarkersWindow(std::function<void(int, float)> done) { return std::make_unique<MarkersWindow>(std::move(done)); }
std::unique_ptr<Dialog> makeBringWindow(const juce::StringArray& names, std::function<void(int, int, arrange::Blend)> done) { return std::make_unique<BringWindow>(names, std::move(done)); }
