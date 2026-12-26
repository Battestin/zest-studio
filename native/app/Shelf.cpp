#include "Shelf.hpp"
#include "Catalog.hpp"
#include "I18n.hpp"

namespace shelf {
namespace {
constexpr juce::uint32 kProject = 0xffc49886, kRecent = 0xff93bc7b, kPlugins = 0xff7e99be, kPresets = 0xffa77597, kOwn = 0xff7fb198, kPlain = 0xff8198a4;

juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }

Node folder(const char* id, const char* text, const char* icon, juce::uint32 colour, bool tall = false) {
    Node n;
    n.id = id;
    n.text = utf8(text);
    n.icon = icon;
    n.colour = colour;
    n.tall = tall;
    return n;
}
Node item(Kind kind, const juce::String& id, const juce::String& text, const char* icon, int value = -1, int other = -1) {
    Node n;
    n.kind = kind;
    n.id = id;
    n.text = text;
    n.icon = icon;
    n.value = value;
    n.other = other;
    return n;
}

/** As pastas de dados do app, com o nome que têm no disco e o que aparece no browser. */
struct Place {
    const char* path;
    const char* text;
    const char* icon;
    juce::uint32 colour;
    bool tall;
};
constexpr Place kPlaces[] = {
    {"presets/mixer", "Modelos do mixer", "mixer", kPresets, true},
    {"presets/notas", "Notas guardadas", "note", kPresets, true},
    {"Backup", "Cópias de segurança", "folderback", kRecent, false},
    {"Copiados", "Arquivos copiados", "folderplus", kPlain, false},
    {"Impulsos", "Impulsos", "folderplus", kOwn, false},
    {"Projetos", "Meus projetos", "folderplus", kOwn, false},
    {"Pacotes", "Pacotes de sons", "pack", kPlugins, false},
    {"Gravados", "Gravados", "recorded", kPlain, false},
    {"Renderizados", "Renderizados", "rendered", kPlain, false},
    {"Modelos", "Modelos de projeto", "folderplus", kOwn, false},
};

template <typename Items, typename Same>
bool sameList(const Items& a, const Items& b, Same same) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (!same(a[i], b[i])) return false;
    return true;
}
bool sameNote(const zest::Note& a, const zest::Note& b) {
    return a.start == b.start && a.length == b.length && a.channel == b.channel && a.key == b.key && a.velocity == b.velocity && a.muted == b.muted && a.pan == b.pan && a.fine == b.fine
           && a.release == b.release && a.modX == b.modX && a.modY == b.modY && a.colour == b.colour && a.slide == b.slide && a.porta == b.porta && a.step == b.step && a.group == b.group
           && a.chance == b.chance && a.repeat == b.repeat;
}
bool sameClip(const Clip& a, const Clip& b) {
    return a.pattern == b.pattern && a.track == b.track && a.start == b.start && a.length == b.length && a.channel == b.channel && a.skip == b.skip && a.offset == b.offset && a.duration == b.duration
           && a.muted == b.muted && a.group == b.group && a.gain == b.gain && a.pan == b.pan && a.pitch == b.pitch && a.reverse == b.reverse && a.stretch == b.stretch && a.automation == b.automation
           && a.in.seconds == b.in.seconds && a.out.seconds == b.out.seconds;
}
const char* changeInNotes(const std::vector<zest::Note>& before, const std::vector<zest::Note>& after) {
    if (after.size() > before.size()) return "Notas adicionadas";
    if (after.size() < before.size()) return "Notas apagadas";
    return sameList(before, after, sameNote) ? nullptr : "Notas mudadas";
}
} // namespace

Type typeOf(const juce::File& file) {
    const auto end = file.getFileExtension().toLowerCase();
    const auto among = [&](const char* list) { return end.isNotEmpty() && juce::StringArray::fromTokens(list, " ", "").contains(end); };
    if (among(".wav .aif .aiff .flac .ogg .mp3")) return Type::Sample;
    if (among(".mid .midi")) return Type::Midi;
    if (among(".zestpreset .zestmix")) return Type::Preset;
    if (among(".zestproj .zest")) return Type::Project;
    if (among(".zscore")) return Type::Score;
    if (among(".png .jpg .jpeg .gif")) return Type::Image;
    return Type::Other;
}

bool matches(const juce::String& name, const juce::StringArray& words) {
    return std::all_of(words.begin(), words.end(), [&](const juce::String& word) { return name.containsIgnoreCase(word); });
}

// ---------------- o que há em cada lugar ----------------

/** A cor e o desenho que a pessoa escolheu para a pasta. */
Node Shelf::dressed(Node node) const {
    if (!node.folder()) return node;
    const auto look = library_.look(node.id);
    if (look.colour != 0) node.colour = look.colour;
    if (look.icon.isNotEmpty()) node.icon = look.icon;
    return node;
}

Node Shelf::ofFolder(const juce::File& file) const {
    Node n;
    n.kind = Kind::Directory;
    n.id = "file:" + file.getFullPathName();
    n.text = file.getFileName();
    n.file = file;
    n.icon = "folder";
    n.colour = kPlain;
    if (const auto base = documents != juce::File() && file.isAChildOf(documents) ? documents : home; base != juce::File() && file.isAChildOf(base)) {
        const auto path = file.getRelativePathFrom(base).replaceCharacter('\\', '/');
        for (const auto& place : kPlaces) {
            const juce::String own(place.path);
            if (path != own && !path.startsWith(own + "/")) continue;
            n.colour = place.colour;
            n.icon = path == own || juce::String(place.icon) == "pack" ? place.icon : "folder";
            if (path == own) n.text = utf8(place.text), n.tall = place.tall;
        }
    } else if (file == home) {
        n.text = utf8("Dados do usuário");
        n.icon = "user";
        n.colour = kOwn;
    }
    for (const auto& own : library_.folders())
        if (file == own || file.isAChildOf(own)) n.colour = kOwn, n.icon = file == own ? "user" : "folder";
    return dressed(n);
}

Node Shelf::ofFile(const juce::File& file, const Rules& rules) const {
    static constexpr const char* icons[] = {"page", "soundfile", "note", "presetfile", "page", "note", "picture", "automation"};
    const auto type = typeOf(file);
    Node n = item(Kind::File, "file:" + file.getFullPathName(), rules.extensions || type == Type::Other ? file.getFileName() : file.getFileNameWithoutExtension(), icons[static_cast<int>(type)]);
    n.file = file;
    return n;
}

Nodes Shelf::roots(Tab tab) const {
    Nodes out;
    const auto fixed = [&](const char* id) { out.push_back(find(id)); };
    const auto data = [&](std::initializer_list<const char*> paths) {
        if (home == juce::File()) return;
        for (const auto* path : paths)
            for (const auto& base : {documents, home})
                if (base != juce::File() && base.getChildFile(path).isDirectory()) {
                    out.push_back(ofFolder(base.getChildFile(path)));
                    break;
                }
    };
    const auto own = [&] {
        for (const auto& folder : library_.folders()) out.push_back(ofFolder(folder));
    };
    if (tab == Tab::All) {
        for (const auto* id : {"project", "recent", "plugins", "models", "channels"}) fixed(id);
        data({"presets/mixer", "presets/notas"});
        own();
        data({"Backup", "Copiados", "Impulsos", "Projetos", "Pacotes", "Gravados", "Renderizados", "Modelos"});
        if (home.isDirectory()) out.push_back(ofFolder(home));
    } else if (tab == Tab::Project) {
        fixed("project");
    } else if (tab == Tab::Plugins) {
        fixed("plugins");
    } else if (tab == Tab::Presets) {
        for (const auto* id : {"models", "channels"}) fixed(id);
        data({"presets/mixer", "presets/notas"});
    } else if (tab == Tab::Sounds) {
        own();
        data({"Copiados", "Impulsos", "Pacotes", "Gravados", "Renderizados"});
    } else if (tab == Tab::Starred) {
        starred(out, {});
    }
    return out;
}

void Shelf::starred(Nodes& out, const Rules& rules) const {
    for (const auto& id : library_.favorites())
        if (auto node = find(id, rules); node.text.isNotEmpty()) out.push_back(std::move(node));
    std::stable_partition(out.begin(), out.end(), [](const Node& n) { return n.folder(); });
}

Node Shelf::find(const juce::String& id, const Rules& rules) const {
    static const Nodes fixed{
        folder("project", "Projeto atual", "project", kProject),
        folder("project/history", "Histórico¦pasta", "historyfolder", kProject),
        folder("project/patterns", "Patterns", "note", kProject),
        folder("project/effects", "Efeitos¦pasta", "valve", kProject),
        folder("project/generators", "Geradores", "instrument", kProject),
        folder("project/remote", "Controle remoto", "joystick", kProject),
        folder("project/samples", "Áudios", "recorded", kProject),
        folder("recent", "Arquivos recentes", "folderback", kRecent),
        folder("plugins", "Banco de plugins", "plugside", kPlugins, true),
        folder("plugins/effects", "Efeitos¦pasta", "valve", kPlugins),
        folder("plugins/generators", "Geradores", "instrument", kPlugins),
        folder("plugins/installed", "Instalados", "plugside", kPlugins),
        folder("plugins/installed/effects", "Efeitos¦pasta", "valve", kPlugins),
        folder("plugins/installed/generators", "Geradores", "instrument", kPlugins),
        folder("models", "Modelos dos instrumentos", "plugside", kPresets, true),
        folder("channels", "Modelos de canal", "channelpreset", kPresets, true),
    };
    for (const auto& node : fixed)
        if (node.id == id) return dressed(node);
    const auto rest = id.fromFirstOccurrenceOf(":", false, false);
    const int number = rest.getIntValue();
    if (id.startsWith("file:") && juce::File::isAbsolutePath(rest)) {
        const juce::File file(rest);
        return file.isDirectory() ? ofFolder(file) : file.existsAsFile() ? ofFile(file, rules) : Node();
    }
    if (id.startsWith("inst:") && number >= 0 && number < static_cast<int>(zest::Instrument::External))
        return item(Kind::Instrument, id, i18n::tr(instrumentName(static_cast<zest::Instrument>(number))), "instrument", number);
    if (id.startsWith("fx:") && number >= 0 && number < zest::kEffectTypes)
        return item(Kind::Effect, id, i18n::tr(zest::effectInfo(static_cast<zest::EffectType>(number)).name), "effect", number);
    if (id.startsWith("group:")) { // uma categoria de instrumentos ou de efeitos
        const auto& synths_ = catalog::instruments();
        const auto& effects_ = catalog::effects();
        const bool synth = rest.startsWith("i");
        const auto at = static_cast<size_t>(rest.substring(1).getIntValue());
        if (synth ? at < synths_.size() : at < effects_.size()) {
            auto node = folder("", synth ? synths_[at].name : effects_[at].name, "folder", kPlugins);
            node.id = id;
            return dressed(node);
        }
    }
    if (id.startsWith("model:")) { // os modelos de um instrumento embutido
        auto node = folder("", "", "instrument", kPresets);
        node.id = id;
        node.value = number;
        if (number >= 0 && number < static_cast<int>(zest::Instrument::External)) node.text = i18n::tr(instrumentName(static_cast<zest::Instrument>(number)));
        return dressed(node);
    }
    return {};
}

Nodes Shelf::children(const Node& node, const Rules& rules) const {
    Nodes out;
    if (node.kind == Kind::Directory) {
        const auto& here = read(node.file);
        for (const auto& file : here.folders) out.push_back(ofFolder(file));
        auto files = here.files;
        std::stable_sort(files.begin(), files.end(), [&](const juce::File& a, const juce::File& b) {
            if (rules.group || rules.sort == Rules::ByType) {
                const int x = static_cast<int>(typeOf(a)), y = static_cast<int>(typeOf(b));
                if (x != y) return x < y;
                if (const int ends = a.getFileExtension().compareIgnoreCase(b.getFileExtension()); ends != 0 && rules.sort == Rules::ByType) return ends < 0;
            }
            if (rules.sort == Rules::Date) return a.getLastModificationTime() > b.getLastModificationTime();
            return a.getFileName().compareNatural(b.getFileName()) < 0;
        });
        for (const auto& file : files)
            if (rules.unknown || known(file)) out.push_back(ofFile(file, rules));
        return out;
    }
    if (node.kind == Kind::Pattern) {
        const auto& notes = project_.patterns[static_cast<size_t>(node.value)].notes;
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
            if (std::any_of(notes.begin(), notes.end(), [c](const zest::Note& n) { return n.channel == c; }))
                out.push_back(item(Kind::Part, "part:" + juce::String(node.value) + "/" + juce::String(c), i18n::tr(project_.channels[static_cast<size_t>(c)].name) + " - Piano roll", "instrument", node.value, c));
        return out;
    }
    if (node.kind != Kind::Folder) return out;
    if (node.id.startsWith("project")) ofProject(node.id, out);
    else if (node.id.startsWith("plugins") || node.id.startsWith("group:")) ofPlugins(node.id, out);
    else if (node.id.startsWith("model") || node.id == "channels") ofPresets(node.id, out);
    else if (node.id == "recent" && recent)
        for (const auto& path : recent())
            if (juce::File::isAbsolutePath(path) && juce::File(path).existsAsFile()) out.push_back(ofFile(juce::File(path), rules));
    return out;
}

void Shelf::ofProject(const juce::String& id, Nodes& out) const {
    if (id == "project") {
        for (const auto* part : {"history", "patterns", "effects", "generators", "remote", "samples"}) out.push_back(find("project/" + juce::String(part)));
    } else if (id.endsWith("history")) {
        if (!moments) return;
        int i = 0;
        for (const auto& m : moments()) {
            auto node = item(Kind::Step, "step:" + juce::String(i), i18n::tr(m.text), m.undone ? "redo" : "undo", i, m.now ? 1 : 0);
            if (m.undone) node.aside = " "; // apagado: já foi desfeito
            out.push_back(std::move(node));
            ++i;
        }
        if (prefs::flag("desfazer.novas")) std::reverse(out.begin(), out.end()); // o mais novo em cima
    } else if (id.endsWith("patterns")) {
        const bool all = prefs::flag("browser.patterns.vazios");
        for (int i = 0; i < static_cast<int>(project_.patterns.size()); ++i)
            if (const auto& p = project_.patterns[static_cast<size_t>(i)]; all || !p.notes.empty() || i == project_.currentPattern) {
                auto node = item(Kind::Pattern, "pattern:" + juce::String(i), p.name, "note", i);
                const juce::Colour own(p.colour != 0 ? p.colour : 0xffa4b4bb); // a cor dele, clareada para ser lida no fundo escuro
                node.colour = own.withSaturation(own.getSaturation() * 0.6f).withBrightness(0.7f).getARGB();
                out.push_back(std::move(node));
            }
    } else if (id.endsWith("effects")) {
        for (int i = 0; i < static_cast<int>(project_.inserts.size()); ++i)
            for (const auto& slot : project_.insert(i).slots) {
                if (slot.id == 0) continue;
                const auto name = slot.type == zest::EffectType::External ? slot.pluginName : juce::String(zest::effectInfo(slot.type).name);
                auto node = item(Kind::Slot, "slot:" + juce::String(slot.id), i18n::tr(name), "effect", i, slot.id);
                node.aside = " (" + project_.insertName(i) + ")";
                out.push_back(std::move(node));
            }
    } else if (id.endsWith("generators")) {
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
            const auto& channel = project_.channels[static_cast<size_t>(c)];
            if (channel.clip) continue;
            auto node = item(Kind::Channel, "channel:" + juce::String(channel.id), i18n::tr(channel.name), channel.config.type == zest::Instrument::Sampler ? "soundfile" : "instrument", c);
            node.aside = " (" + project_.insertName(channel.config.insert) + ")";
            out.push_back(std::move(node));
        }
    } else if (id.endsWith("remote")) {
        for (int i = 0; i < static_cast<int>(project_.midiLinks.size()); ++i) {
            const auto& link = project_.midiLinks[static_cast<size_t>(i)];
            auto node = item(Kind::Remote, "remote:" + juce::String(i), controlName ? controlName(link) : juce::String(link.controller), "remote", i);
            node.aside = link.controller >= kFirstMacro ? " (Macro " + juce::String(link.controller - kFirstMacro + 1) + ")" : " (CC " + juce::String(link.controller) + ")";
            out.push_back(std::move(node));
        }
    } else if (id.endsWith("samples")) {
        for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
            const auto& channel = project_.channels[static_cast<size_t>(c)];
            if (channel.sample == nullptr) continue;
            out.push_back(item(Kind::Sound, "sound:" + juce::String(channel.id), channel.sampleName.isNotEmpty() ? channel.sampleName : i18n::tr(channel.name), "soundfile", c));
        }
    }
}

void Shelf::ofPlugins(const juce::String& id, Nodes& out) const {
    const auto installed = [&](const std::function<juce::StringArray()>& names, Kind kind, const char* icon) {
        if (!names) return;
        const auto all = names();
        for (int i = 0; i < all.size(); ++i) out.push_back(item(kind, "plugin:" + juce::String(kind == Kind::PluginSynth ? "i/" : "e/") + all[i], all[i], icon, i));
        std::sort(out.begin(), out.end(), [](const Node& a, const Node& b) { return a.text.compareNatural(b.text) < 0; });
    };
    if (id == "plugins") {
        for (const auto* part : {"plugins/effects", "plugins/generators", "plugins/installed"}) out.push_back(find(part));
    } else if (id == "plugins/effects") {
        for (size_t i = 0; i < catalog::effects().size(); ++i) out.push_back(find("group:e" + juce::String(static_cast<int>(i))));
    } else if (id == "plugins/generators") {
        for (size_t i = 0; i < catalog::instruments().size(); ++i) out.push_back(find("group:i" + juce::String(static_cast<int>(i))));
    } else if (id == "plugins/installed") {
        for (const auto* part : {"plugins/installed/effects", "plugins/installed/generators"}) out.push_back(find(part));
    } else if (id == "plugins/installed/effects") {
        installed(effects, Kind::PluginEffect, "effect");
    } else if (id == "plugins/installed/generators") {
        installed(synths, Kind::PluginSynth, "instrument");
    } else if (id.startsWith("group:")) {
        const auto at = static_cast<size_t>(id.substring(7).getIntValue());
        if (id[6] == 'i' && at < catalog::instruments().size())
            for (const auto type : catalog::instruments()[at].types) out.push_back(find("inst:" + juce::String(static_cast<int>(type))));
        else if (id[6] == 'e' && at < catalog::effects().size())
            for (const auto type : catalog::effects()[at].types) out.push_back(find("fx:" + juce::String(static_cast<int>(type))));
        std::sort(out.begin(), out.end(), [](const Node& a, const Node& b) { return a.text.compareNatural(b.text) < 0; });
    }
}

void Shelf::ofPresets(const juce::String& id, Nodes& out) const {
    const auto& made = presets::factory();
    if (id == "models") { // só os instrumentos que têm algum modelo de fábrica
        for (int type = 0; type < static_cast<int>(zest::Instrument::External); ++type)
            if (std::any_of(made.begin(), made.end(), [type](const presets::Factory& f) { return static_cast<int>(f.type) == type; })) out.push_back(find("model:" + juce::String(type)));
    } else if (id.startsWith("model:")) {
        const int type = id.fromFirstOccurrenceOf(":", false, false).getIntValue();
        for (int i = 0; i < static_cast<int>(made.size()); ++i)
            if (static_cast<int>(made[static_cast<size_t>(i)].type) == type) out.push_back(item(Kind::Preset, "preset:" + juce::String(i), i18n::tr(utf8(made[static_cast<size_t>(i)].name)), "presetfile", i));
    } else if (id == "channels" && home != juce::File()) { // os que a pessoa guardou, uma pasta por instrumento
        for (const auto& own : read(home.getChildFile("presets")).folders) {
            const auto name = own.getFileName();
            if (name == "mixer" || name == "notas" || name == "cores" || name == "teclas" || read(own).files.isEmpty()) continue;
            auto node = ofFolder(own);
            node.colour = kPresets;
            for (int type = 0; type < static_cast<int>(zest::Instrument::External); ++type)
                if (typeKey(static_cast<zest::Instrument>(type)) == name) node.text = i18n::tr(instrumentName(static_cast<zest::Instrument>(type)));
            out.push_back(std::move(node));
        }
    }
}

const Shelf::Listing& Shelf::read(const juce::File& folder) const {
    auto& kept = listings_[folder.getFullPathName()];
    const auto changed = folder.getLastModificationTime();
    if (kept.changed == changed && changed != juce::Time()) return kept;
    kept = {changed, {}, {}};
    for (const auto& entry : juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
        (entry.isDirectory() ? kept.folders : kept.files).add(entry.getFile());
    std::sort(kept.folders.begin(), kept.folders.end(), [](const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural(b.getFileName()) < 0; });
    return kept;
}

juce::Array<juce::File> Shelf::places() const {
    auto out = library_.folders();
    for (const auto& base : {documents, home})
        if (base.isDirectory()) out.add(base);
    return out;
}

// ---------------- a busca ----------------

void Index::start(const juce::Array<juce::File>& places) {
    stopThread(4000);
    places_ = places;
    startThread(juce::Thread::Priority::low);
}

void Index::run() {
    std::vector<Entry> found;
    for (const auto& place : places_) {
        for (const auto& entry : juce::RangedDirectoryIterator(place, true, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles, juce::File::FollowSymlinks::noCycles)) {
            if (threadShouldExit()) return;
            if (entry.isDirectory() || known(entry.getFile())) found.push_back({entry.getFile(), entry.isDirectory()});
            if (found.size() >= static_cast<size_t>(kMost)) break;
        }
    }
    std::sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return a.file.getFileName().compareNatural(b.file.getFileName()) < 0; });
    {
        const juce::ScopedLock hold(lock_);
        entries_ = std::move(found);
    }
    juce::MessageManager::callAsync([safe = juce::WeakReference<Index>(this)] {
        if (safe != nullptr && safe->onReady) safe->onReady();
    });
}

// ---------------- o histórico ----------------

juce::String changeName(const Project& a, const Project& b) {
    const auto same = [](const auto& x, const auto& y, auto field) { return x.*field == y.*field; };
    if (b.channels.size() > a.channels.size()) return "Canal adicionado";
    if (b.channels.size() < a.channels.size()) return "Canal apagado";
    if (b.patterns.size() > a.patterns.size()) return "Pattern adicionado";
    if (b.patterns.size() < a.patterns.size()) return "Pattern apagado";
    for (size_t i = 0; i < a.patterns.size(); ++i) {
        if (const char* change = changeInNotes(a.patterns[i].notes, b.patterns[i].notes)) return change;
        if (a.patterns[i].name != b.patterns[i].name) return "Pattern renomeado";
        if (a.patterns[i].colour != b.patterns[i].colour) return "Cor do pattern";
        if (a.patterns[i].steps != b.patterns[i].steps) return "Tamanho do pattern";
    }
    if (b.arrangements.size() != a.arrangements.size() || a.currentArrangement != b.currentArrangement) return "Arranjo";
    if (b.clips.size() > a.clips.size()) return "Clipes adicionados";
    if (b.clips.size() < a.clips.size()) return "Clipes apagados";
    if (!sameList(a.clips, b.clips, sameClip)) return "Clipes mudados";
    if (a.markers.size() != b.markers.size()) return utf8("Marcadores de tempo");
    if (!sameList(a.automation, b.automation, [](const AutomationLane& x, const AutomationLane& y) {
            return x.points.size() == y.points.size()
                   && sameList(x.points, y.points, [](const auto& p, const auto& q) { return p.step == q.step && p.value == q.value && p.curve == q.curve; });
        }))
        return utf8("Automação");
    if (a.tempo != b.tempo) return "Andamento";
    if (a.swing != b.swing) return "Swing";
    if (a.pitch != b.pitch) return "Tom geral";
    for (size_t i = 0; i < a.channels.size(); ++i) {
        const auto& x = a.channels[i];
        const auto& y = b.channels[i];
        if (x.id != y.id) return "Ordem dos canais";
        if (!same(x, y, &ChannelData::name)) return "Canal renomeado";
        if (!same(x, y, &ChannelData::colour)) return "Cor do canal";
        if (!same(x, y, &ChannelData::muted)) return "Canal silenciado";
        if (x.config.volume != y.config.volume) return "Volume do canal";
        if (x.config.pan != y.config.pan) return "Pan do canal";
        if (x.config.insert != y.config.insert) return "Destino do canal no mixer";
        if (x.config.type != y.config.type) return "Instrumento trocado";
        if (x.sample != y.sample) return utf8("Áudio do canal");
    }
    for (size_t i = 0; i < juce::jmin(a.inserts.size(), b.inserts.size()); ++i) {
        const auto& x = a.inserts[i];
        const auto& y = b.inserts[i];
        const auto effects = [](const MixerInsert& s) { return std::count_if(s.slots.begin(), s.slots.end(), [](const auto& slot) { return slot.id != 0; }); };
        if (effects(y) > effects(x)) return "Efeito adicionado";
        if (effects(y) < effects(x)) return "Efeito tirado";
        if (x.name != y.name) return "Pista do mixer renomeada";
        if (x.volume != y.volume) return "Volume do mixer";
        if (x.pan != y.pan) return "Pan do mixer";
        if (!(x.routes == y.routes)) return "Caminhos do mixer";
        if (!sameList(x.slots, y.slots, [](const auto& p, const auto& q) { return p.id == q.id && p.mix == q.mix && p.params == q.params; })) return "Ajuste de efeito";
    }
    if (a.midiLinks.size() != b.midiLinks.size()) return "Controle remoto";
    return utf8("Outra mudança");
}

} // namespace shelf
