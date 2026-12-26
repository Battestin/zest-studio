// Os menus do botão direito em cima de um bloco, das alças e dos pontos dele e do cabeçalho de uma pista.
#include "Playlist.hpp"
#include "Ask.hpp"
#include "ClipWindows.hpp"
#include "Controls.hpp"
#include "Envelopes.hpp"

using theme::utf8;

namespace {
constexpr float kHair = 0.001f;
const std::pair<const char*, zest::Bend> kModes[] = {
    {"Suave", zest::Bend::Smooth},           {"Parada", zest::Bend::Hold},           {"Curva simples", zest::Bend::Single}, {"Curva simples 2", zest::Bend::Single2},
    {"Curva simples 3", zest::Bend::Single3}, {"Curva dupla", zest::Bend::Double},    {"Curva dupla 2", zest::Bend::Double2}, {"Curva dupla 3", zest::Bend::Double3},
    {"Meio seno", zest::Bend::HalfSine},     {"Escada", zest::Bend::Stairs},         {"Escada suave", zest::Bend::SmoothStairs}, {"Pulso", zest::Bend::Pulse},
    {"Onda", zest::Bend::Wave}};
/** O menu de um bloco escolhido tem a cor da escolha, não a dele. */
const juce::Colour kChosenTint(0xff8f4848);

juce::Colour colourOf(juce::uint32 c) { return c == 0 ? juce::Colour() : juce::Colour(c); }
} // namespace

/** Os blocos de que o menu deste fala: os escolhidos, se ele é um deles, ou o grupo dele. */
Playlist::Chosen Playlist::about(int clip) const {
    const auto i = static_cast<size_t>(clip);
    return clips()[i].chosen ? selected() : arrange::wholeGroups(project_, {i});
}

// ---------------- o menu de um bloco ----------------

void Playlist::clipMenu(int clip, juce::Rectangle<int> under) {
    if (clip < 0 || clip >= static_cast<int>(clips().size())) return;
    const auto& c = clips()[static_cast<size_t>(clip)];
    MenuBuilder m;
    m.header(c.isAudio() ? "Clipe de áudio" : c.isAutomation() ? "Clipe de automação" : "Clipe de pattern")
        .item("Ouvir", [this, clip] { hear(about(clip)); })
        .line()
        .tick("Mudo¦clipe", c.muted, [this, which = about(clip), mute = !c.muted] { onClips(which, [mute](Clip& one) { one.muted = mute; }); })
        .line();
    if (c.isAudio()) fillAudio(m, clip);
    else if (c.isAutomation()) fillAutomation(m, clip);
    else fillPattern(m, clip);
    m.tint(c.chosen ? kChosenTint : colourOf(arrange::colourOf(project_, sourceOf(c)))).showUnder(*this, under);
}
/** O nome, a cor e a fonte: o que todo bloco tem. `open`: abrir o que ele toca. */
void Playlist::fillClip(MenuBuilder& m, int clip, const char* open) {
    m.keysOf(keys::Place::Playlist);
    const auto& c = clips()[static_cast<size_t>(clip)];
    const auto which = about(clip);
    const auto s = sourceOf(c);
    m.item("Renomear e colorir…", [this, s] { nameSource(s, nullptr); });
    palette::fill(m, colourOf(arrange::colourOf(project_, s)), this, [this, which](juce::Colour colour) {
        std::vector<ClipSource> done;
        checkpoint();
        for (const auto i : which) {
            const auto one = i < clips().size() ? sourceOf(clips()[i]) : ClipSource{};
            if (!arrange::exists(project_, one) || std::find(done.begin(), done.end(), one) != done.end()) continue;
            done.push_back(one);
            arrange::setSource(project_, one, arrange::nameOf(project_, one), colour.isTransparent() ? 0 : colour.getARGB());
        }
        changed(true);
    }, false);
    if (s.kind != ClipSource::Pattern) iconMenu(m, s, this);
    const auto same = arrange::similar(project_, s);
    const bool shared = std::any_of(same.begin(), same.end(), [&](size_t i) { return std::find(which.begin(), which.end(), i) == which.end(); });
    m.line().sub(s.kind == ClipSource::Pattern ? "Escolher o pattern de origem" : "Escolher o canal de origem", [this, which, s](MenuBuilder& list) {
        for (const auto& other : picker_.itemsOf(s.kind)) list.radio(i18n::tr(arrange::nameOf(project_, other)), other == s, [this, which, other] { changeSource(which, other); });
    });
    m.item(open, [this, clip] { if (clip < static_cast<int>(clips().size())) openSource(clips()[static_cast<size_t>(clip)], 0, false); });
    if (s.kind == ClipSource::Automation) m.sub("Ferramentas dos pontos", [this, clip](MenuBuilder& tools) { fillPoints(tools, clip); });
    m.item("Tornar único", [this, which] { uniqueClips(which); }, shared)
        .item("Selecionar todos os clipes iguais", [this, s] { selectSource(s); })
        .item("Excluir", [this, which] { edit([&] { arrange::erase(project_, which); }); });
}
/** Os blocos passam a tocar outro conteúdo do mesmo tipo, inteiro; com Shift, o mesmo trecho dele. */
void Playlist::changeSource(const Chosen& which, const ClipSource& to) {
    const bool keep = juce::ModifierKeys::currentModifiers.isShiftDown();
    edit([&] {
        for (const auto i : which) {
            if (i >= clips().size() || sourceOf(clips()[i]).kind != to.kind) continue;
            auto& c = clips()[i];
            auto made = keep ? c : arrange::fresh(project_, to, c.track, c.start);
            if (to.kind == ClipSource::Pattern) made.pattern = to.index;
            else if (to.kind == ClipSource::Automation) made.automation = to.index;
            else made.channel = to.index;
            if (made.isAudio() && keep) { // o arquivo novo pode acabar antes
                const auto& sound = project_.channels[static_cast<size_t>(to.index)].sample;
                const double total = sound == nullptr ? 0 : secondsOf(*sound);
                made.offset = juce::jlimit(0.0, juce::jmax(0.0, total - 0.01), made.offset);
                made.duration = juce::jlimit(0.01, juce::jmax(0.01, total - made.offset), made.duration);
                made.warp.clear();
            }
            made.muted = c.muted;
            made.group = c.group;
            made.chosen = c.chosen;
            c = made;
        }
    });
}

void Playlist::fillPattern(MenuBuilder& m, int clip) {
    const auto which = about(clip);
    fillClip(m, clip, "Editar o pattern");
    m.line().sub("Usar a fórmula de compasso", [this, which](MenuBuilder& s) { fillMeters(s, which); });
    m.header("Região").sub("Escolher a região", [this, clip](MenuBuilder& s) { fillRegions(s, about(clip)); }).sub("Fatiar¦clipe", [this, which](MenuBuilder& s) { fillChop(s, which); });
}
/** O compasso de onde o bloco está passa a ser o do pattern, ou o contrário. */
void Playlist::fillMeters(MenuBuilder& m, const Chosen& which) {
    m.item("Da playlist no pattern", [this, which] {
         edit([&] {
             for (const auto i : which) {
                 const auto& c = clips()[i];
                 if (!c.isPattern()) continue;
                 const auto meter = project_.meterAt(c.start).meter;
                 auto& p = project_.patterns[static_cast<size_t>(c.pattern)];
                 p.numerator = meter.numerator;
                 p.denominator = meter.denominator;
             }
         });
     }).item("Do pattern na playlist", [this, which] {
        edit([&] {
            for (const auto i : which)
                if (const auto c = clips()[i]; c.isPattern()) arrange::setMeter(project_, c.start, project_.clipEnd(c), project_.meterOf(project_.patterns[static_cast<size_t>(c.pattern)]));
        });
    });
}

void Playlist::fillAudio(MenuBuilder& m, int clip) {
    const auto i = static_cast<size_t>(clip);
    const auto which = about(clip);
    const auto& c = clips()[i];
    const int channel = c.channel;
    const auto& sound = project_.channels[static_cast<size_t>(channel)].sample;
    fillClip(m, clip, "Configurações do canal");
    m.line().item("Propriedades…", [this, which] { clipWindow(which); });
    m.header("Região").sub("Escolher a região", [this, which](MenuBuilder& s) { fillRegions(s, which); }).sub("Fatiar¦clipe", [this, which](MenuBuilder& s) { fillChop(s, which); });

    const float guess = sound == nullptr ? 0 : arrange::guessTempo(secondsOf(*sound), project_.barSteps() / 4, project_.tempo);
    const auto follows = [this, which](float bpm) { return [this, which, bpm] { onClips(which, [bpm](Clip& one) { if (one.isAudio()) one.sourceBpm = bpm; }); }; };
    m.column()
        .header("Áudio¦clipe")
        .item("Tornar o áudio único", [this, which] { uniqueSample(which); })
        .item("Editar o áudio", [this, channel] { if (host.editSample) host.editSample(channel); })
        .item("Descobrir o andamento¦clipe", [this, channel] { if (host.findTempo) host.findTempo(channel); }, sound != nullptr)
        .item("Ajustar ao andamento", follows(guess), sound != nullptr);
    m.header("Automação")
        .sub("Automatizar", [this, channel](MenuBuilder& s) {
            s.item("Pan¦automação", [this, channel] { if (host.automate) host.automate(channel, true); }).item("Volume", [this, channel] { if (host.automate) host.automate(channel, false); });
        })
        .sub("Emendar com", [this, clip](MenuBuilder& s) {
            const auto& mine = clips()[static_cast<size_t>(clip)];
            for (size_t k = 0; k < clips().size(); ++k)
                if (const auto& o = clips()[k]; static_cast<int>(k) != clip && o.isAudio() && o.start < project_.clipEnd(mine) - kHair && project_.clipEnd(o) > mine.start + kHair)
                    s.item(i18n::tr(arrange::nameOf(project_, sourceOf(o))), [this, clip, other = static_cast<int>(k)] { crossfade(clip, other); });
        });
    m.header("Fades")
        .item("Zerar os fades", [this, which] { onClips(which, [](Clip& one) { one.in = one.out = {}; }); })
        .sub("Curva do fade de entrada", [this, which](MenuBuilder& s) { fillFade(s, which, false); })
        .sub("Curva do fade de saída", [this, which](MenuBuilder& s) { fillFade(s, which, true); });

    // o que o Zest tem a mais
    m.header("Mais");
    if (c.take > 0) m.item("Usar esta tentativa neste trecho", [this, i] { attempt([i](Project& p) { return arrange::useTake(p, i); }); });
    m.sub("Volume deste clipe", [this, which, gain = c.gain](MenuBuilder& s) {
         for (const int db : {12, 6, 3, 0, -3, -6, -12, -18}) {
             const float factor = juce::Decibels::decibelsToGain(static_cast<float>(db));
             s.radio((db > 0 ? "+" : "") + juce::String(db) + " dB", std::abs(gain - factor) < 0.01f, [this, which, factor] { onClips(which, [factor](Clip& one) { one.gain = factor; }); });
         }
     }).sub("Acompanhar o andamento", [&](MenuBuilder& s) {
          s.radio(i18n::tr(utf8("É um loop de ")) + juce::String(guess, 1) + " BPM", c.sourceBpm > 0 && std::abs(c.sourceBpm - guess) < 0.05f, follows(guess))
              .radio(i18n::tr("Foi gravado no andamento atual (") + juce::String(project_.tempo, 1) + ")", false, follows(project_.tempo))
              .radio("Não acompanhar", c.sourceBpm <= 0, follows(0));
      }, sound != nullptr)
        .sub("Alinhar as batidas", [&](MenuBuilder& s) {
            for (const auto& [name, steps] : {std::pair{"Na grade de 1/4", 4}, {"Na grade de 1/8", 2}, {"Na grade de 1/16", 1}})
                s.item(name, [this, which, steps = steps] {
                    int found = 0;
                    if (!attempt([&](Project& p) {
                            for (const auto k : which) found += arrange::quantizeAudio(p, k, steps);
                            return found > 0;
                        })) {
                        if (onMessage) onMessage(i18n::tr(utf8("Não achei batidas para alinhar neste clipe.")));
                    }
                });
            s.item("Voltar ao original", [this, which] { onClips(which, [](Clip& one) { one.warp.clear(); }); }, !c.warp.empty());
        }, sound != nullptr);
}

/** O trecho do conteúdo que o bloco mostra: ele inteiro ou um dos que o pattern ou o arquivo marca. */
void Playlist::fillRegions(MenuBuilder& m, const Chosen& which) {
    const auto& c = clips()[which.front()];
    const auto s = sourceOf(c);
    struct Region {
        juce::String name;
        double from, to; // em passos ou, no áudio, em segundos
    };
    std::vector<Region> regions;
    double whole = 0;
    if (s.kind == ClipSource::Pattern) {
        const auto& p = project_.patterns[static_cast<size_t>(s.index)];
        whole = project_.lengthOf(p);
        for (const auto& mark : p.markers)
            if (mark.kind == Marker::Name && mark.step < whole) regions.push_back({mark.name, mark.step, whole});
    } else if (s.kind == ClipSource::Audio) {
        const auto& channel = project_.channels[static_cast<size_t>(s.index)];
        whole = channel.sample == nullptr ? 0 : secondsOf(*channel.sample);
        for (const float at : channel.file.regions) regions.push_back({i18n::tr(utf8("Região")) + " #" + juce::String(regions.size() + 1), at * whole, whole});
    }
    for (size_t k = 0; k + 1 < regions.size(); ++k) regions[k].to = regions[k + 1].from;
    const double from = c.isAudio() ? c.offset : c.skip, size = c.isAudio() ? c.duration : static_cast<double>(c.length);
    const auto go = [this, which, s](double at, double to) {
        return [this, which, s, at, to] {
            onClips(which, [&](Clip& one) {
                if (sourceOf(one) != s) return;
                if (one.isAudio()) one.offset = at, one.duration = juce::jmax(0.01, to - at);
                else one.skip = static_cast<float>(at), one.length = juce::jmax(kShortest, static_cast<float>(to - at));
            });
        };
    };
    const auto near = [](double a, double b) { return std::abs(a - b) < 0.002; };
    m.radio("Inteiro", near(from, 0) && near(size, whole), go(0, whole), whole > 0);
    for (const auto& r : regions) m.radio(r.name, near(from, r.from) && near(from + size, r.to) && !near(size, whole), go(r.from, r.to));
}

void Playlist::fillChop(MenuBuilder& m, const Chosen& which) {
    if (std::any_of(which.begin(), which.end(), [this](size_t i) { return clips()[i].isAudio(); })) {
        const auto cut = [this](std::function<Chosen(Project&)> how) {
            return [this, how = std::move(how)] {
                Chosen made;
                if (attempt([&](Project& p) { return !(made = how(p)).empty(); })) select(made);
            };
        };
        const bool marked = std::any_of(which.begin(), which.end(), [this](size_t i) { return clips()[i].isAudio() && !project_.channels[static_cast<size_t>(clips()[i].channel)].file.regions.empty(); });
        m.item("Fatiar nas regiões", cut([which](Project& p) { return arrange::chopRegions(p, which); }), marked).line();
        for (const auto& [name, much] : {std::pair{"Corte automático: só as batidas fortes", 0.2f}, {"Corte automático: médio", 0.5f}, {"Corte automático: até as fracas", 0.8f}})
            m.item(name, cut([which, much = much](Project& p) { return arrange::chopBeats(p, which, much); }));
        m.line().item("Tirar o que está fora do tempo escolhido", [this, which] { edit([&] { arrange::trimOutside(project_, which, project_.loopStart, project_.loopEnd); }); }, timeChosen()).line();
    }
    const auto& all = arrange::chops();
    for (size_t from = 0; from < all.size();) {
        size_t to = from;
        while (to < all.size() && juce::String::fromUTF8(all[to].group) == juce::String::fromUTF8(all[from].group)) ++to;
        m.sub(all[from].group, [this, &all, which, from, to](MenuBuilder& s) {
            for (size_t how = from; how < to; ++how) s.item(all[how].name, [this, which, how] { chopClips(which, how); });
        });
        from = to;
    }
}

// ---------------- automação ----------------

void Playlist::fillAutomation(MenuBuilder& m, int clip) {
    const auto which = about(clip);
    fillClip(m, clip, "Configurações do canal");
    m.header("Região").sub("Escolher a região", [this, which](MenuBuilder& s) { fillRegions(s, which); }, false).sub("Fatiar¦clipe", [this, which](MenuBuilder& s) { fillChop(s, which); });
}
/** O que muda todos os pontos da linha de uma vez. */
void Playlist::fillPoints(MenuBuilder& m, int clip) {
    const auto id = clips()[static_cast<size_t>(clip)].automation;
    const auto* lane = project_.laneWithId(id);
    const bool drawn = lane != nullptr && lane->modulator == zest::Modulator::None && lane->points.size() > 1;
    const auto change = [this, id](std::function<void(envelope::Points&, envelope::Range)> how) {
        return [this, id, how = std::move(how)] {
            auto* now = project_.laneWithId(id);
            if (now == nullptr) return;
            const auto range = rangeOf(*now);
            edit([&] { how(now->points, {range.getStart(), range.getEnd()}); });
        };
    };
    m.item("Copiar o estado", [this, id] {
         const auto* now = project_.laneWithId(id);
         if (now == nullptr) return;
         const auto range = rangeOf(*now);
         copiedState_ = now->points; // de 0 a 1: outra linha pode ter outra faixa
         for (auto& p : copiedState_) p.value = (p.value - range.getStart()) / juce::jmax(1.0e-6f, range.getLength());
     }, drawn)
        .item("Colar o estado", change([this](envelope::Points& points, envelope::Range r) {
            points = copiedState_;
            for (auto& p : points) p.value = r.low + p.value * r.size();
        }), drawn && !copiedState_.empty())
        .line()
        .item("Virar de cabeça para baixo", change([](auto& points, auto r) { envelope::flip(points, r); }), drawn)
        .item("Normalizar os níveis", change([](auto& points, auto r) { envelope::normalise(points, r); }), drawn)
        .item("Suavizar as mudanças bruscas", change([](auto& points, auto) { envelope::soften(points); }), drawn)
        .item("Deixar todos os pontos suaves", change([](auto& points, auto) { envelope::roundAll(points); }), drawn)
        .item("Analisar um arquivo de áudio…", [this, id] {
            if (!host.open) return;
            const SafePointer<Playlist> safe(this);
            host.open(utf8("Áudio para analisar"), "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff", [safe, id](const juce::File& file) {
                std::shared_ptr<const zest::SampleData> sound;
                auto* now = safe == nullptr ? nullptr : safe->project_.laneWithId(id);
                if (now == nullptr || ::loadSample(file, sound).failed() || sound == nullptr) return;
                const auto range = safe->rangeOf(*now);
                const auto length = static_cast<float>(secondsOf(*sound) * safe->project_.tempo / 15);
                auto points = envelope::follow(*sound, juce::jlimit(1.0f, static_cast<float>(kMaxSteps), length), 4, {range.getStart(), range.getEnd()});
                if (points.size() > 1) safe->edit([&] { now->points = std::move(points); });
            });
        }, drawn);
}

void Playlist::pointMenu(const Spot& spot) {
    const auto& c = clips()[static_cast<size_t>(spot.clip)];
    const auto* lane = laneOf(c);
    if (lane == nullptr || spot.item >= static_cast<int>(lane->points.size())) return;
    const int id = lane->id, at = spot.item;
    const auto change = [this, id, at](std::function<void(std::vector<zest::AutomationPoint>&, juce::Range<float>)> how) {
        return [this, id, at, how = std::move(how)] {
            if (auto* now = project_.laneWithId(id); now != nullptr && at < static_cast<int>(now->points.size())) edit([&] { how(now->points, rangeOf(*now)); });
        };
    };
    const auto k = static_cast<size_t>(at);
    const auto range = rangeOf(*lane);
    const float part = (lane->points[k].value - range.getStart()) / juce::jmax(1.0e-6f, range.getLength());
    MenuBuilder m;
    m.header(i18n::tr("Ponto") + " " + juce::String(at + 1) + "/" + juce::String(lane->points.size()))
        .item("Excluir", [this, spot] { removePoint(spot.clip, spot.item); }, at > 0)
        .header("Modo");
    for (const auto& [name, bend] : kModes) // o jeito do caminho que chega neste ponto
        m.radio(name, at > 0 ? lane->points[k - 1].bend == bend : bend == zest::Bend::Single, change([k, bend = bend](auto& points, auto) { points[k - 1].bend = bend; }), at > 0);
    m.line()
        .item("Copiar o valor", [this, part] { copiedValue_ = part; })
        .item("Colar o valor", change([this, k](auto& points, auto r) { points[k].value = r.getStart() + juce::jlimit(0.0f, 1.0f, *copiedValue_) * r.getLength(); }), copiedValue_.has_value())
        .item("Digitar o valor…", [change, k, part] {
            ask::number("Digitar o valor", "Valor, em %:", part * 100, 0, 100, 1, [change, k](double typed) {
                change([k, typed](auto& points, auto r) { points[k].value = r.getStart() + static_cast<float>(typed / 100) * r.getLength(); })();
            });
        });
    m.tint(colourOf(arrange::colourOf(project_, sourceOf(c)))).show();
}

// ---------------- alças do áudio ----------------

/** O bloco com que este se mistura naquela ponta, ou -1. */
int Playlist::neighbour(int clip, bool out) const {
    const auto& c = clips()[static_cast<size_t>(clip)];
    const float end = project_.clipEnd(c);
    for (size_t i = 0; i < clips().size(); ++i) {
        const auto& o = clips()[i];
        const float from = o.start, to = project_.clipEnd(o);
        if (static_cast<int>(i) == clip || o.track != c.track || !o.isAudio()) continue;
        if (out ? from > c.start && from < end - kHair && to > end : to < end && to > c.start + kHair && from < c.start) return static_cast<int>(i);
    }
    return -1;
}
void Playlist::fillFade(MenuBuilder& m, const Chosen& which, bool out) {
    const auto& c = clips()[which.front()];
    const auto& fade = out ? c.out : c.in;
    const auto set = [this, which, out](std::function<void(ClipFade&)> how) {
        return [this, which, out, how = std::move(how)] { onClips(which, [&](Clip& one) { if (one.isAudio()) how(out ? one.out : one.in); }); };
    };
    const int clip = static_cast<int>(which.front()), other = neighbour(clip, out);
    m.item("Zerar", set([](ClipFade& f) { f = {}; })).item("Criar emenda", [this, clip, other] { crossfade(clip, other); }, other >= 0);
    fillCurve(m, fade, set, true);
}
/** Manual ou não, o que evita os estalos e o desenho da curva. */
void Playlist::fillCurve(MenuBuilder& m, const ClipFade& fade, const std::function<std::function<void()>(std::function<void(ClipFade&)>)>& set, bool whole) {
    if (whole) {
        m.tick("Manual", fade.manual, set([on = !fade.manual](ClipFade& f) { f.manual = on; })).header("Contra estalos");
        for (const auto& [name, how] : {std::pair{"Automático", ClipFade::Automatic}, {"Desligado¦estalos", ClipFade::Off}, {"Ligado", ClipFade::On}})
            m.radio(name, fade.declick == how, set([how = how](ClipFade& f) { f.declick = how; }));
    }
    m.header("Forma da curva");
    for (const auto& [name, how] : {std::pair{"Curva suave", zest::FadeCurve::Smooth}, {"Curva simples", zest::FadeCurve::Linear}})
        m.radio(name, fade.curve == how, set([how = how](ClipFade& f) { f.curve = how; }));
}

void Playlist::handleMenu(const Spot& spot) {
    const auto i = static_cast<size_t>(spot.clip);
    const auto& c = clips()[i];
    const auto one = [this, i](std::function<void(Clip&)> how) { return [this, i, how = std::move(how)] { onClips({i}, how); }; };
    MenuBuilder m;
    /** Copiar, colar e digitar: `get` lê e `put` escreve o número da alça, na unidade em que ele é digitado. */
    const auto values = [&](const char* label, double now, double low, double high, int decimals, std::function<void(Clip&, float)> put) {
        m.item("Copiar o valor", [this, now] { copiedValue_ = static_cast<float>(now); })
            .item("Colar o valor", one([this, put, low, high](Clip& clip) { put(clip, juce::jlimit(static_cast<float>(low), static_cast<float>(high), copiedValue_.value_or(0.0f))); }), copiedValue_.has_value())
            .item("Digitar o valor…", [one, label, now, low, high, decimals, put] {
                ask::number("Digitar o valor", label, now, low, high, decimals, [one, put](double typed) { one([put, typed](Clip& clip) { put(clip, static_cast<float>(typed)); })(); });
            });
    };
    if (spot.part == Part::Warp) {
        const auto k = static_cast<size_t>(spot.item);
        m.item("Excluir esta batida", one([k](Clip& clip) { if (k > 0 && k < clip.warp.size()) clip.warp.erase(clip.warp.begin() + static_cast<std::ptrdiff_t>(k)); }), k > 0)
            .item("Voltar ao original", one([](Clip& clip) { clip.warp.clear(); }));
    } else if (spot.part == Part::Gain) {
        m.item("Zerar o ganho", [this, spot] { resetHandle(spot); }).item("Normalizar", one([this](Clip& clip) {
            if (const float peak = arrange::peakOf(project_, clip); peak > 1.0e-5f) clip.gain = juce::jmin(kMaxClipGain, 1 / peak);
        }));
        values("Ganho, em dB:", juce::Decibels::gainToDecibels(c.gain, -96.0f), -96, 36, 1, [](Clip& clip, float v) { clip.gain = juce::jmin(kMaxClipGain, juce::Decibels::decibelsToGain(v, -96.0f)); });
    } else {
        const bool out = spot.part == Part::FadeOut || spot.part == Part::TensionOut, tension = spot.part == Part::TensionIn || spot.part == Part::TensionOut;
        const auto& fade = out ? c.out : c.in;
        const auto set = [one, out](std::function<void(ClipFade&)> how) { return one([out, how = std::move(how)](Clip& clip) { how(out ? clip.out : clip.in); }); };
        const int other = neighbour(spot.clip, out);
        m.item(tension ? (out ? "Zerar a tensão do fade de saída" : "Zerar a tensão do fade de entrada") : out ? "Zerar o fade de saída" : "Zerar o fade de entrada", [this, spot] { resetHandle(spot); })
            .item("Criar emenda", [this, clip = spot.clip, other] { crossfade(clip, other); }, other >= 0);
        if (tension) {
            values("Tensão, em %:", fade.tension * 100, -100, 100, 0, [out](Clip& clip, float v) { (out ? clip.out : clip.in).tension = v / 100; });
        } else {
            const auto& edge = edges_[i];
            values("Tempo, em segundos:", out ? edge.out : edge.in, 0, project_.clipSeconds(c), 3, [out](Clip& clip, float v) {
                auto& f = out ? clip.out : clip.in;
                f.seconds = v;
                f.manual = true;
            });
        }
        fillCurve(m, fade, set, !tension);
    }
    m.tint(c.chosen ? kChosenTint : colourOf(arrange::colourOf(project_, sourceOf(c)))).show();
}

// ---------------- pistas ----------------

void Playlist::trackMenu(int t) {
    if (!trackChosen(t)) chooseTrack(t);
    const auto& info = track(t);
    const auto [first, last] = arrange::family(project_, t);
    const bool family = last > first;
    const auto within = [this] {
        Chosen out;
        for (size_t i = 0; i < clips().size(); ++i)
            if (trackChosen(clips()[i].track)) out.push_back(i);
        return out;
    };
    const auto each = [this](std::function<void(TrackInfo&)> how) { return [this, how = std::move(how)] { editTracks([&](int k) { how(track(k)); }); }; };

    MenuBuilder m;
    m.item("Renomear, colorir e escolher o ícone…", [this, t] { nameTrack(t); });
    palette::fill(m, colourOf(info.colour), this, [each](juce::Colour c) { each([c](TrackInfo& one) { one.colour = c.isTransparent() ? 0 : c.getARGB(); })(); }, false);
    palette::fillIcon(m, info.icon, this, [safe = SafePointer<Playlist>(this)](const juce::String& icon) { if (safe != nullptr) safe->editTracks([&](int k) { safe->track(k).icon = icon; }); });
    m.item("Nome automático", [this] { editTracks([this](int k) { autoName(k); }); })
        .item("Dar o nome da pista aos clipes", [this] { editTracks([this](int k) { nameClipsAsTrack(k); }); })
        .item("Zerar", each([](TrackInfo& one) { one.name = {}, one.colour = 0, one.icon = {}; }))
        .line()
        .sub("Tipo da pista", [this, t](MenuBuilder& s) { fillMode(s, t); })
        .sub("Opções de performance", [this, t](MenuBuilder& s) { fillLive(s, t); }, project_.performing)
        .line()
        .sub("Tamanho", [&](MenuBuilder& s) {
            for (const int percent : kSizes)
                s.radio(juce::String(percent) + "%", info.height <= 0 && std::abs(info.size * 100 - static_cast<float>(percent)) < 0.5f, each([percent](TrackInfo& one) { one.size = static_cast<float>(percent) / 100, one.height = 0; }));
        })
        .tick("Travar neste tamanho", info.height > 0, [this, on = info.height <= 0] { editTracks([&](int k) { track(k).height = on ? static_cast<float>(heightOf(k)) : 0; }); })
        .line()
        .item("Agrupar com a pista de cima", [this] { editTracks([this](int k) { if (k > 0) track(k).grouped = true; }); }, t > 0)
        .item("Desagrupar", [this] {
            editTracks([this](int k) {
                const auto [head, end] = arrange::family(project_, k);
                if (k != head) track(k).grouped = false;
                else for (int i = head + 1; i <= end; ++i) track(i).grouped = false; // a que comanda solta as outras
            });
        }, family)
        .item("Usar esta cor no grupo", [this, t] {
            edit([&] {
                const auto [head, end] = arrange::family(project_, t);
                for (int i = head; i <= end; ++i) {
                    track(i).colour = track(t).colour;
                    if (track(i).mode != TrackInfo::Free) arrange::spread(project_, i);
                }
            });
        }, family)
        .item("Recolher as pistas do grupo", [this, head = first] { edit([&] { track(head).collapsed = !track(head).collapsed; }); }, family)
        .line();

    const bool any = std::any_of(clips().begin(), clips().end(), [t](const Clip& c) { return c.track == t; });
    m.sub("Fonte de clipes atual", [this, t](MenuBuilder& s) { fillSources(s, sourcesOn(t)); }, any)
        .tick("Travar no conteúdo", info.content.kind != ClipSource::Nothing, [this, on = info.content.kind == ClipSource::Nothing] {
            editTracks([&](int k) {
                const auto most = arrange::commonContent(project_, k);
                track(k).content = !on ? ClipSource{} : most.kind == ClipSource::Nothing ? ClipSource{ClipSource::Next, 0} : most;
            });
        })
        .item("Juntar os clipes", [this, within] { mergeClips(within(), false); }, any)
        .sub("Consolidar as pistas", [this](MenuBuilder& s) {
            s.item("Do começo da pista", "Ctrl+Alt+C", [this] { consolidateTracks(false); }).item("Do começo da música", "Shift+Ctrl+Alt+C", [this] { consolidateTracks(true); });
        }, any)
        .item("Silenciar todos os clipes", [this, within] { onClips(within(), [](Clip& c) { c.muted = true; }); }, any)
        .item("Reativar todos os clipes", [this, within] { onClips(within(), [](Clip& c) { c.muted = false; }); }, any)
        .line()
        .tick("Mostrar as notas dela no piano roll", info.ghosts, each([on = !info.ghosts](TrackInfo& one) { one.ghosts = on; }))
        .line()
        .item("Inserir uma", [this, t] { attempt([t](Project& p) { return arrange::insertTrack(p, t); }); })
        .item("Clonar…", [this] { cloneWindow(); })
        .item("Excluir", [this] { removeTracks(); })
        .line()
        .item("Mover para cima", [this] { moveTracks(-1); }, t > 0)
        .item("Mover para baixo", [this] { moveTracks(1); }, t + 1 < kTracks);
    m.tint(colourOf(info.colour)).showAt(*this, {mouse_.x, yFor(t) - 3});
}

/** Como os clipes da pista respondem no modo performance: o toque, o que vem depois, a espera e por onde eles entram. */
void Playlist::fillLive(MenuBuilder& m, int t) {
    using Live = TrackInfo::Live;
    const auto now = track(t).live;
    const auto set = [this](auto change) {
        return [this, change] {
            editTracks([this, change](int k) { change(track(k).live); });
            if (performing()) host.perform([this](live::Player& player, float) { for (const int k : chosenTracks()) player.replan(project_, k); });
        };
    };
    const auto list = [&](std::initializer_list<const char*> names, int Live::*field) {
        int i = 0;
        for (const auto* name : names) {
            m.radio(name, now.*field == i, set([field, i](Live& one) { one.*field = i; }));
            ++i;
        }
    };
    m.header("Toque");
    list({"Disparar de novo", "Segurar e parar", "Segurar e andar", "Alternar¦toque"}, &Live::press);
    m.header("Andamento¦clipes");
    list({"Ficar", "Uma vez só", "Marchar em volta", "Marchar e ficar", "Marchar e parar", "Sortear¦clipes", "Sortear sem repetir"}, &Live::motion);
    m.column().header("Espera do disparo");
    list({"Desligada¦espera", "1/4 de tempo", "1/2 tempo", "1 tempo", "2 tempos", "4 tempos", "Automática¦espera"}, &Live::trigger);
    m.line()
        .tick("Fila", now.queue, set([on = !now.queue](Live& one) { one.queue = on; }))
        .tick("Tolerante", now.tolerant, set([on = !now.tolerant](Live& one) { one.tolerant = on; }));
    m.column().header("Posição no clipe");
    list({"Desligada¦espera", "1/4 de tempo", "1/2 tempo", "1 tempo", "2 tempos", "4 tempos", "Automática¦espera"}, &Live::position);
}

/** Uma pista solta, de áudio (de um insert do mixer) ou de instrumento (de um canal). */
void Playlist::fillMode(MenuBuilder& m, int t) {
    const auto& info = track(t);
    const auto linked = [this, t](int insert) {
        for (int k = 0; k < kTracks; ++k)
            if (k != t && track(k).mode == TrackInfo::Audio && track(k).target == insert) return true;
        return false;
    };
    const MenuBuilder::Fill audio = [&](MenuBuilder& s) {
        s.item("Em canais novos do mixer", [this] { linkAudio(0); }).line();
        for (int i = 1; i <= project_.strips; ++i)
            s.tick(juce::String(i) + ". " + project_.insertName(i), info.mode == TrackInfo::Audio && info.target == i, [this, i] { linkAudio(i); }, !linked(i));
    };
    const MenuBuilder::Fill instrument = [&](MenuBuilder& s) {
        s.sub("Usar um canal que já existe", [this, t](MenuBuilder& list) {
            for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
                if (const auto& channel = project_.channels[static_cast<size_t>(c)]; !channel.clip)
                    list.swatch(channel.name, juce::Colour(::colourOf(channel)), false, [this, t, c] { if (host.linkInstrument) host.linkInstrument(t, c); });
        }).line();
        if (host.fillInstruments) host.fillInstruments(s, t);
    };
    m.tick("Solta", info.mode == TrackInfo::Free, [this] { editTracks([this](int k) { track(k).mode = TrackInfo::Free, track(k).target = 0; }); })
        .sub("Pista de áudio", audio)
        .sub("Pista de instrumento", instrument);
    if (info.mode != TrackInfo::Audio) return;
    const auto arm = [this](bool on) {
        return [this, on] {
            for (const int k : chosenTracks())
                if (const auto& one = track(k); one.mode == TrackInfo::Audio && host.inputLit && host.pressInput && host.inputLit(one.target, 2) != on) host.pressInput(one.target, 2);
        };
    };
    m.header("Opções da pista de áudio")
        .sub("Escolher a entrada de áudio", [&](MenuBuilder& s) { if (host.fillInputs) host.fillInputs(s, info.target); })
        .item("Armar a gravação", arm(true))
        .item("Desarmar a gravação", arm(false));
}
/** As pistas escolhidas passam a ser de áudio: a primeira neste insert ou, com 0, cada uma num livre. */
void Playlist::linkAudio(int insert) {
    const auto which = chosenTracks();
    const bool done = attempt([&](Project& p) {
        if (insert > 0) return arrange::linkAudio(p, which.front(), insert);
        return std::all_of(which.begin(), which.end(), [&p](int t) { return arrange::linkAudio(p, t, 0); });
    }, true);
    if (!done && onMessage) onMessage(i18n::tr(utf8("Todos os canais do mixer estão em uso.")));
}
/** Pergunta e apaga as pistas escolhidas. */
void Playlist::removeTracks() {
    const auto which = chosenTracks();
    const auto go = [safe = SafePointer<Playlist>(this), which](bool everything) {
        if (safe == nullptr) return;
        auto& p = safe->project_;
        safe->checkpoint();
        std::vector<int> channels, patterns;
        for (const int t : which)
            if (const auto& one = p.tracks[static_cast<size_t>(t)]; everything && one.mode == TrackInfo::Instrument) {
                channels.push_back(one.target);
                if (one.content.kind == ClipSource::Pattern) patterns.push_back(one.content.index);
            }
        arrange::deleteTracks(p, which);
        std::sort(patterns.rbegin(), patterns.rend());
        patterns.erase(std::unique(patterns.begin(), patterns.end()), patterns.end());
        for (const int i : patterns) patterns::remove(p, i);
        if (!channels.empty()) rack::remove(p, channels);
        safe->track_ = safe->trackEnd_ = juce::jmin(which.front(), kTracks - 1);
        safe->changed(true);
        safe->refresh();
    };
    const bool one = which.size() == 1;
    const auto question = i18n::tr(one ? "Quer mesmo apagar #?" : "Quer mesmo apagar as # pistas?");
    const auto name = one ? titleOf(which.front()) : juce::String(which.size());
    if (std::none_of(which.begin(), which.end(), [this](int t) { return track(t).mode == TrackInfo::Instrument; })) {
        ask::confirm(question, {name}, this, [go] { go(false); }, "pistas");
        return;
    }
    ask::Box::Shape s;
    s.title = i18n::tr("Confirmar"), s.message = question, s.names = {name}, s.sign = '!';
    s.lamp = "Apagar também o canal e o pattern dela";
    s.buttons = {i18n::tr("Ok"), i18n::tr("Cancelar")};
    ask::open(s, this, [go](int button, ask::Box& box) { if (button == 0) go(box.remembered()); });
}
