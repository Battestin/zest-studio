// O menu PATTERNS (também no ▸ e no botão direito do nome do pattern) e o que ele faz.
#include "Ask.hpp"
#include "MainComponent.hpp"

using theme::utf8;

namespace {
/** "Refrão" vira "Refrão #2", "#3"... o primeiro número livre. */
juce::String copyName(const Project& project, const juce::String& name) {
    const auto tail = name.fromLastOccurrenceOf(" #", false, false);
    const auto base = name.contains(" #") && tail.isNotEmpty() && tail.containsOnly("0123456789") ? name.upToLastOccurrenceOf(" #", false, false) : name;
    for (int n = 2;; ++n) {
        const auto wanted = base + " #" + juce::String(n);
        if (std::none_of(project.patterns.begin(), project.patterns.end(), [&](const Pattern& p) { return p.name == wanted; })) return wanted;
    }
}
} // namespace

void MainComponent::fillPatternMenu(MenuBuilder& m) {
    for (int i = 0; i < patternCount(); ++i) {
        const auto& p = project_.patterns[static_cast<size_t>(i)];
        m.swatch(p.name, p.colour == 0 ? juce::Colour(0xff5c6a73) : juce::Colour(p.colour), i == project_.currentPattern, [this, i] { selectPattern(i); });
    }
    const int now = project_.currentPattern;
    m.column()
        .item(utf8("Achar o primeiro vazio…"), "Shift+F4", [this] { findEmptyPattern(true, true); })
        .item(utf8("Achar o próximo vazio…"), "F4", [this] { findEmptyPattern(false, true); })
        .item(utf8("Achar o próximo vazio (sem dar nome)"), "Ctrl+F4", [this] { findEmptyPattern(false, false); })
        .line()
        .item("Selecionar na playlist", [this, now] {
            playlistPanel_.open();
            playlist_.selectPattern(now);
        })
        .item(utf8("Renomear e colorir…"), "F2", [this] { renamePattern(); });
    palette::fill(m, juce::Colour(project_.pattern().colour), &patternBox_, [this](juce::Colour c) { setPatternColour(c); });
    m.item("Abrir no browser", "Shift+Ctrl+P", [this] { showInBrowser(Browser::Tab::Project, "patterns"); })
        .item(utf8("Escolher o compasso…"), [this] { askPatternMeter(); })
        .item(utf8("Transpor…"), [this] {
            ask::number("Transpor o pattern", "Quantos semitons (-48 a 48):", 0, -48, 48, 0, [this](double by) { transposePattern(juce::roundToInt(by)); });
        })
        .line()
        .item("Inserir um", "Shift+Ctrl+Ins", [this] { insertPattern(); })
        .item("Clonar", "Shift+Ctrl+C", [this] { addPattern(true); })
        .item("Excluir", "Shift+Ctrl+Del", [this] { deletePattern(); })
        .line()
        .item("Mover para cima", "Shift+Ctrl+Up", [this] { movePattern(-1); }, now > 0)
        .item("Mover para baixo", "Shift+Ctrl+Down", [this] { movePattern(1); }, now + 1 < patternCount())
        .line()
        .item("Separar por canal", [this] { splitPattern(); })
        .item(utf8("Virar clipe de áudio (rápido)"), [this] { patternToAudio({}, false); })
        .item(utf8("Virar clipe de áudio…"), [this] {
            chooseSave(utf8("Salvar o clipe de áudio"), project_.pattern().name + ".wav", "wav", [this](const juce::File& file) { patternToAudio(file, false); });
        })
        .item(utf8("Virar áudio e trocar na playlist…"), [this] {
            chooseSave(utf8("Salvar o clipe de áudio"), project_.pattern().name + ".wav", "wav", [this](const juce::File& file) { patternToAudio(file, true); });
        });
}

void MainComponent::showPatternMenu(juce::Component& target) {
    MenuBuilder m;
    fillPatternMenu(m);
    m.show(&target);
}

/** A lista de patterns mudou: tudo o que mostra patterns se refaz. */
void MainComponent::patternsChanged() {
    performance_.clear();
    refreshPatternViews();
    sequenceDirty_ = true;
    touched();
}

/** F4 vai para o próximo pattern sem notas; se não há nenhum, cria um no fim. */
void MainComponent::findEmptyPattern(bool first, bool naming) {
    const int found = patterns::nextEmpty(project_, first ? -1 : project_.currentPattern);
    if (found < 0) addPattern(false);
    else selectPattern(found);
    if (naming) renamePattern();
}

/** O nome e a cor do pattern atual, digitados por cima da barra. */
void MainComponent::renamePattern() {
    const int index = project_.currentPattern;
    const auto& p = project_.pattern();
    nameBox_.open(patternBox_.getBounds().getBottomLeft().translated(0, 4), i18n::tr(p.name), i18n::tr("Nome do pattern"),
                  p.colour == 0 ? juce::Colour() : juce::Colour(p.colour), [this, index](const juce::String& name, juce::Colour colour) {
                      if (index >= patternCount()) return;
                      checkpoint();
                      auto& changed = project_.patterns[static_cast<size_t>(index)];
                      changed.name = name.substring(0, 64);
                      changed.colour = colour.isTransparent() ? 0 : colour.getARGB();
                      patternsChanged();
                  });
}

void MainComponent::setPatternColour(juce::Colour colour) {
    checkpoint();
    project_.pattern().colour = colour.isTransparent() ? 0 : colour.getARGB();
    patternsChanged();
}

/** Vazio no fim da lista ou, com `clone`, uma cópia logo depois do original. */
void MainComponent::addPattern(bool clone) {
    if (patternCount() >= 999) return;
    checkpoint();
    if (clone) {
        auto next = project_.pattern();
        next.name = copyName(project_, next.name);
        patterns::insert(project_, project_.currentPattern + 1, next);
    } else {
        Pattern next;
        next.name = "Pattern " + juce::String(patternCount() + 1);
        patterns::insert(project_, patternCount(), next);
    }
    patternsChanged();
}
/** Um pattern vazio no lugar do atual, que vai para baixo. */
void MainComponent::insertPattern() {
    if (patternCount() >= 999) return;
    checkpoint();
    Pattern next;
    next.name = "Pattern " + juce::String(patternCount() + 1);
    patterns::insert(project_, project_.currentPattern, next);
    patternsChanged();
}
void MainComponent::deletePattern() {
    checkpoint();
    patterns::remove(project_, project_.currentPattern);
    patternsChanged();
}
void MainComponent::movePattern(int delta) {
    const int to = project_.currentPattern + delta;
    if (to < 0 || to >= patternCount()) return;
    checkpoint();
    patterns::move(project_, project_.currentPattern, delta);
    patternsChanged();
}

void MainComponent::askPatternMeter() {
    const auto& p = project_.pattern();
    const auto now = project_.meterOf(p);
    juce::StringArray tops, bottoms{"2", "4", "8", "16"};
    for (int i = 1; i <= 16; ++i) tops.add(juce::String(i));
    ask::form("Compasso do pattern", juce::String(), {{"Tempos por compasso", juce::String(now.numerator), tops}, {"Valor de cada tempo", juce::String(now.denominator), bottoms},
                                          {utf8("Tamanho em passos (0: até a última nota)"), juce::String(p.steps), {}}},
              [this, index = project_.currentPattern](const juce::StringArray& v) {
                  if (index >= patternCount()) return;
                  checkpoint();
                  auto& changed = project_.patterns[static_cast<size_t>(index)];
                  const zest::Meter chosen{v[0].getIntValue() + 1, 2 << v[1].getIntValue()};
                  const bool same = chosen.numerator == project_.meter.numerator && chosen.denominator == project_.meter.denominator;
                  changed.numerator = same ? 0 : chosen.numerator;
                  changed.denominator = same ? 4 : chosen.denominator;
                  changed.steps = juce::jlimit(0, static_cast<int>(kMaxSteps), v[2].getIntValue());
                  patternsChanged();
              });
}

void MainComponent::transposePattern(int semitones) {
    if (semitones == 0) return;
    checkpoint();
    for (auto& n : project_.pattern().notes) n.key = juce::jlimit(0, edit::kKeys - 1, n.key + semitones);
    patternsChanged();
}

void MainComponent::splitPattern() {
    Project next = project_;
    const int made = patterns::splitByChannel(next, project_.currentPattern);
    if (made == 0) {
        report(juce::Result::ok(), utf8("Este pattern já usa um canal só."));
        return;
    }
    checkpoint();
    project_ = std::move(next);
    patternsChanged();
    report(juce::Result::ok(), utf8("Patterns criados: ") + juce::String(made));
}

/**
 * O pattern tocado vira um áudio num canal novo, pronto no seletor da Playlist. Com `file`, também é
 * gravado ali. Com `replace`, os clipes do pattern viram clipes desse áudio.
 */
void MainComponent::patternToAudio(const juce::File& file, bool replace) {
    if (static_cast<int>(project_.channels.size()) >= zest::kMaxChannels) {
        reportFull();
        return;
    }
    capturePlugins(); // com o que está nas janelas dos plugins
    const int index = project_.currentPattern;
    const auto sound = project_.pattern().notes.empty() ? nullptr : renderPattern(project_, index);
    if (sound == nullptr || sound->left.size() < 2) {
        report(juce::Result::ok(), utf8("O pattern está vazio."));
        return;
    }
    if (file != juce::File())
        if (const auto saved = saveSound(*sound, file); saved.failed()) {
            report(saved, {});
            return;
        }
    checkpoint();
    rack::add(project_, zest::Instrument::Sampler);
    auto& channel = project_.channels.back();
    const int made = static_cast<int>(project_.channels.size()) - 1;
    channel.name = project_.pattern().name;
    channel.sample = sound;
    channel.sampleName = file == juce::File() ? channel.name + ".wav" : file.getFileName();
    channel.config.insert = 0; // os efeitos do mixer já estão no áudio
    channel.config.volume = 1;
    channel.clip = true;
    if (replace) {
        const float loop = project_.lengthOf(project_.pattern());
        std::vector<Clip> kept;
        for (const auto& c : project_.clips) {
            if (!c.isPattern() || c.pattern != index) {
                kept.push_back(c);
                continue;
            }
            for (float at = 0; at < c.length - 0.01f; at += loop) { // cada volta do pattern é um clipe
                Clip audio = c;
                audio.channel = made;
                audio.start = c.start + at;
                const double room = project_.secondsAt(c.start + juce::jmin(c.length, at + loop), Mode::Song) - project_.secondsAt(audio.start, Mode::Song);
                const bool last = at + loop >= c.length - 0.01f, whole = at + loop <= c.length + 0.01f;
                audio.duration = last && whole ? secondsOf(*sound) : juce::jmin(room, secondsOf(*sound)); // a última volta soa até o fim
                kept.push_back(audio);
            }
        }
        project_.clips = std::move(kept);
    }
    channelListChanged();
    playlist_.chooseChannel(made);
    playlist_.refresh();
    touched();
    report(juce::Result::ok(), utf8(replace ? "Os clipes deste pattern agora são áudio: " : "Clipe de áudio pronto na playlist: ") + channel.name);
}
