// A janela do canal vista pela janela principal: abrir, o menu ▸, os modelos de som e o que se faz com o áudio dele.
#include "Ask.hpp"
#include "MainComponent.hpp"
#include "Presets.hpp"

using theme::utf8;
using zest::Instrument;

void MainComponent::connectChannelWindow() {
    auto& w = channelWindow_;
    const auto here = [this] { return channelWindow_.index(); };
    w.onCheckpoint = [this] { checkpoint(); };
    w.onChanged = [this] {
        channelsDirty_ = true;
        if (!project_.automation.empty()) sequenceDirty_ = true; // a automação guarda o valor de repouso dos controles
        rack_.refresh();
        titleChannel();
        touched();
    };
    w.onNotes = [this] {
        channelsDirty_ = sequenceDirty_ = true;
        rack_.refresh();
        playlist_.repaint();
        touched();
    };
    w.onSound = [this, here](double before) {
        sampleChanged(here(), before);
        sampleEditor_.refresh();
        rack_.refresh();
    };
    w.onKeyDown = [this](int key, float velocity) { liveNoteOn(kWindowInput, key, velocity, "window"); };
    w.onKeyUp = [this](int key) { liveNoteOff(kWindowInput, key); };
    w.onLoad = [this, here] { rack_.onLoadSample(here()); };
    w.onLoadFile = [this, here](const juce::File& file) { loadIntoChannel(here(), file); };
    w.onLocate = [this] { showInBrowser(Browser::Tab::Project); };
    w.onEditSample = [this, here] {
        selectChannel(here());
        openSampleEditor();
    };
    w.onOpenPlugin = [this, here] { openPluginWindow(PluginLibrary::channelKey(project_.channels[static_cast<size_t>(here())])); };
    w.onTouchKeyboard = [this, here] {
        selectChannel(here());
        touchPanel_.toggle();
    };
    w.onGroupChildren = [this, here] {
        const auto& data = project_.channels[static_cast<size_t>(here())];
        ask::text(utf8("Juntar num grupo"), "Nome do grupo:", i18n::tr(data.name), [this, id = data.id](const juce::String& name) {
            if (name.isEmpty()) return;
            checkpoint();
            const auto group = name.substring(0, 32);
            for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c)
                if (project_.channels[static_cast<size_t>(c)].id == id)
                    for (const int child : rack::children(project_, c)) project_.channels[static_cast<size_t>(child)].group = group;
            if (!project_.groups.contains(group)) project_.groups.add(group);
            channelListChanged();
        });
    };
    w.fillSampleMenu = [this](MenuBuilder& m) { fillAudioMenu(m); };
    w.onSelectInsert = [this](int insert) {
        mixerPanel_.open();
        mixer_.select(insert);
    };
    w.onResize = [this] { channelPanel_.wrap(channelWindow_.preferredSize()); };
    w.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };
    w.onKey = [this](const juce::KeyPress& key) { return channelKey(key); };
    w.presetBar().onMenu = [this] {
        MenuBuilder m;
        fillPresets(m);
        m.show(&channelWindow_.presetBar());
    };
    w.presetBar().onStep = [this](int by) { stepPreset(by); };

    channelPanel_.setPlain();
    channelPanel_.setBar(25, 12.4f, juce::Colour(0xff252b2f));
    channelPanel_.setButtons(true, false);
    channelPanel_.setLeftTools(w.gear());
    channelPanel_.setTools(w.presetBar());
    channelPanel_.setOptions([this] {
        MenuBuilder m;
        fillWindowMenu(m);
        m.show(&channelPanel_.optionsButton());
    }, "Opções do canal");
    channelPanel_.onTitleMenu = [this, here] { renameChannel(here(), &channelPanel_); };
}

/** Mostra a janela de um canal, no lugar em que ela ficou da última vez. */
void MainComponent::openChannel(int index) {
    selectChannel(index);
    const auto& data = project_.channels[static_cast<size_t>(index)];
    if (channelWindow_.shownId() != 0) channelSpots_[channelWindow_.shownId()] = channelPanel_.getPosition();
    channelWindow_.show(index);
    if (const auto spot = channelSpots_.find(data.id); spot != channelSpots_.end()) {
        channelPanel_.setTopLeftPosition(spot->second);
    } else if (!channelPanel_.detached()) { // as novas abrem perto do meio, uma um pouco abaixo da outra
        const int step = 24 * static_cast<int>(channelSpots_.size() % 6);
        const auto room = workspace_.getLocalBounds();
        channelPanel_.setBounds(channelPanel_.getBounds().withPosition(juce::jmax(0, (room.getWidth() - channelPanel_.getWidth()) / 3) + step, juce::jmax(0, (room.getHeight() - channelPanel_.getHeight()) / 4) + step)
                                    .constrainedWithin(room));
    }
    titleChannel();
    channelPanel_.open();
    if (data.config.type == Instrument::External && !data.plugin.startsWith("midi:")) openPluginWindow(PluginLibrary::channelKey(data));
}

void MainComponent::titleChannel() {
    const auto& data = channelWindow_.channel();
    channelPanel_.setTitle(data.name + (data.isLayer() ? juce::String() : " (" + i18n::tr(project_.inserts[static_cast<size_t>(data.config.insert)].name) + ")"));
}

/** Depois de uma mudança que veio de fora: a janela acompanha o canal dela, ou fecha se ele não existe mais. */
void MainComponent::refreshChannelWindow() {
    if (!channelPanel_.isVisible()) return;
    const bool there = std::any_of(project_.channels.begin(), project_.channels.end(), [this](const ChannelData& c) { return c.id == channelWindow_.shownId(); });
    if (!there) {
        channelPanel_.setVisible(false);
        return;
    }
    channelWindow_.refresh();
    titleChannel();
}

// ---------------- o menu ▸ ----------------

void MainComponent::fillWindowMenu(MenuBuilder& m) {
    const int c = channelWindow_.index();
    const auto& data = channelWindow_.channel();
    const bool sampler = data.config.type == Instrument::Sampler && !data.isLayer();
    const auto change = [this](const std::function<void()>& how) {
        checkpoint();
        how();
        channelListChanged();
    };
    m.tick("Piano roll", "F7", pianoPanel_.isVisible() && project_.currentChannel == c, [this, c] { rack_.onOpenPianoRoll(c); })
        .sub("Trocar por", [this, c](MenuBuilder& s) {
            catalog::fillInstruments(s, plugins_.instrumentNames(), [this, c](const catalog::Source& what) { addSource(what, c, true); }, [this] { openPluginPicker(); });
        })
        .item(utf8("Apagar…"), [this, c] {
            ask::confirm(i18n::tr("Apagar ") + i18n::tr(project_.channels[static_cast<size_t>(c)].name) + "?", utf8("As notas dele em todos os patterns saem junto."), "Apagar", this, [this, c] { deleteChannel(c); });
        }, project_.channels.size() > 1)
        .header("Modelos")
        .sub("Modelos", [this](MenuBuilder& s) { fillPresets(s); }, !data.isLayer())
        .item("Procurar modelos", [this] { showInBrowser(Browser::Tab::Presets); })
        .item(utf8("Guardar como modelo…"), [this] { savePreset(); }, !data.isLayer())
        .tick("Mostrar o nome do modelo", prefs::flag("modelo.nome", true), [this] {
            prefs::toggle("modelo.nome", true);
            channelWindow_.presetBar().repaint();
        })
        .header(utf8("Versão reserva"))
        .item("Guardar", [this, c] {
            capturePlugins();
            reserve_[project_.channels[static_cast<size_t>(c)].id] = channelState(project_.channels[static_cast<size_t>(c)]);
            report(juce::Result::ok(), utf8("Versão reserva guardada. Mexa à vontade e use Alternar para comparar."));
        })
        .item("Alternar", [this, c] {
            capturePlugins();
            const auto now = channelState(project_.channels[static_cast<size_t>(c)]);
            ChannelData other;
            if (!readChannelState(reserve_[project_.channels[static_cast<size_t>(c)].id], other, project_.tempo)) return;
            useState(c, std::move(other));
            reserve_[project_.channels[static_cast<size_t>(c)].id] = now;
        }, reserve_.count(data.id) > 0)
        .line()
        .item(utf8("Renomear e escolher a cor…"), "F2", [this, c] { renameChannel(c, &channelPanel_); })
        .item(utf8("Mudar a cor…"), [this, c, change] {
            palette::choose()(juce::Colour(colourOf(project_.channels[static_cast<size_t>(c)])), &channelPanel_, [this, c, change](juce::Colour k) {
                change([&] { project_.channels[static_cast<size_t>(c)].colour = k.isTransparent() ? 0 : k.getARGB(); });
            });
        })
        .item(utf8("Cor aleatória"), [this, c, change] { change([&] { project_.channels[static_cast<size_t>(c)].colour = palette::any().getARGB(); }); })
        .tick("Janela solta", channelPanel_.detached(), [this] { channelPanel_.setDetached(!channelPanel_.detached()); });

    m.column()
        .header("Canal")
        .item(utf8("Guardar o canal como…"), [this, c] {
            chooseSave("Guardar o canal", juce::File::createLegalFileName(i18n::tr(project_.channels[static_cast<size_t>(c)].name)), juce::String(presets::kExtension).substring(1), [this, c](const juce::File& file) {
                capturePlugins();
                report(presets::save(project_.channels[static_cast<size_t>(c)], file), "Canal guardado: " + file.getFileName());
            });
        }, !data.isLayer())
        .item(utf8("Abrir um canal guardado…"), [this, c] {
            chooseFile("Abrir um canal guardado", {}, juce::String("*") + presets::kExtension, false, [this, c](const juce::File& file) {
                ChannelData state;
                const auto result = presets::read(file, state, project_.tempo);
                if (result.wasOk()) useState(c, std::move(state));
                report(result, "Canal aberto: " + file.getFileName());
            });
        }, !data.isLayer())
        .line()
        .item("Ligar a um canal livre do mixer", "Ctrl+L", [this, c] { toFreeInsert(c); }, !data.isLayer())
        .sub("Sample", [this](MenuBuilder& s) { fillAudioMenu(s); }, sampler)
        .line()
        .sub("Efeitos de nota", [this](MenuBuilder& s) { fillNoteEffects(s); }, !data.isLayer());
}

/** Os que mudam o que as notas tocam, sem mexer no que está escrito. */
void MainComponent::fillNoteEffects(MenuBuilder& m) {
    const int c = channelWindow_.index();
    const auto& data = channelWindow_.channel();
    const auto set = [this, c](std::function<void(ChannelData&)> how) {
        return [this, c, how = std::move(how)] {
            checkpoint();
            how(project_.channels[static_cast<size_t>(c)]);
            channelListChanged();
        };
    };
    m.sub("Virar acorde", [&](MenuBuilder& s) {
         for (int i = 0; i < kChordTypes; ++i) s.radio(utf8(kChords[i].name), data.chord == i, set([i](ChannelData& d) { d.chord = i; }));
     })
        .sub("Travar na escala", [&](MenuBuilder& s) {
            s.radio("Desligado", data.scaleLock < 0, set([](ChannelData& d) { d.scaleLock = -1; }));
            const char* const names[12] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
            for (int i = 0; i < 24; ++i) {
                if (i % 12 == 0) s.column();
                s.radio(i18n::tr(utf8(names[i % 12]) + (i < 12 ? " maior" : " menor")), data.scaleLock == i, set([i](ChannelData& d) { d.scaleLock = i; }));
            }
        })
        .sub(utf8("Variar a força"), [&](MenuBuilder& s) {
            for (const int percent : {0, 15, 30, 60})
                s.radio(percent == 0 ? juce::String("Desligada") : juce::String(percent) + "%", juce::roundToInt(data.random * 100) == percent,
                        set([percent](ChannelData& d) { d.random = static_cast<float>(percent) / 100.0f; }));
        });
}

// ---------------- os modelos de som ----------------

void MainComponent::fillPresets(MenuBuilder& m) {
    const int c = channelWindow_.index();
    const auto& data = channelWindow_.channel();
    m.item(utf8("Voltar ao padrão"), [this, c] {
        checkpoint();
        auto& channel = project_.channels[static_cast<size_t>(c)];
        auto next = standardConfig(channel.config.type);
        next.volume = channel.config.volume, next.pan = channel.config.pan, next.insert = channel.config.insert;
        channel.config = next;
        channel.preset = {};
        channelListChanged();
    }, data.config.type != Instrument::External && data.config.type != Instrument::Sampler)
        .item(utf8("Guardar como modelo…"), [this] { savePreset(); });
    const auto all = presets::list(data, presetFolder());
    int kind = -1;
    for (const auto& p : all) {
        if (const int now = p.made != nullptr ? 0 : 1; now != kind) {
            kind = now;
            m.header(kind == 0 ? utf8("De fábrica") : juce::String("Meus modelos"));
        }
        m.radio(p.name, p.name == data.preset, [this, c, p] { usePreset(c, p); });
    }
}

void MainComponent::usePreset(int index, const presets::Preset& preset) {
    if (preset.made != nullptr) {
        checkpoint();
        presets::take(project_.channels[static_cast<size_t>(index)], *preset.made);
        project_.channels[static_cast<size_t>(index)].preset = preset.name;
        channelListChanged();
        return;
    }
    ChannelData state;
    if (const auto result = presets::read(preset.file, state, project_.tempo); result.failed()) {
        report(result, {});
        return;
    }
    state.preset = preset.name;
    useState(index, std::move(state));
}

void MainComponent::stepPreset(int by) {
    const auto& data = channelWindow_.channel();
    const auto all = presets::list(data, presetFolder());
    if (all.empty()) {
        report(juce::Result::ok(), utf8("Este instrumento ainda não tem modelos. Guarde o primeiro no menu Modelos."));
        return;
    }
    const auto found = std::find_if(all.begin(), all.end(), [&](const presets::Preset& p) { return p.name == data.preset; });
    const int count = static_cast<int>(all.size());
    const int next = found == all.end() ? (by > 0 ? 0 : count - 1) : (static_cast<int>(found - all.begin()) + by + count) % count;
    usePreset(channelWindow_.index(), all[static_cast<size_t>(next)]);
}

void MainComponent::savePreset() {
    const auto& data = channelWindow_.channel();
    ask::text("Guardar modelo", "Nome do modelo:", data.preset.isEmpty() ? i18n::tr(data.name) : data.preset, [this, id = data.id](const juce::String& typed) {
        const auto name = juce::File::createLegalFileName(typed.trim()).substring(0, 100);
        if (name.isEmpty() || channelWindow_.shownId() != id) return;
        capturePlugins();
        auto& channel = channelWindow_.channel();
        const auto file = presets::folderOf(channel, presetFolder()).getChildFile(name + presets::kExtension);
        const auto save = [this, id, name, file] {
            if (channelWindow_.shownId() != id) return;
            channelWindow_.channel().preset = name;
            report(presets::save(channelWindow_.channel(), file), "Modelo guardado: " + name);
            channelWindow_.refresh();
        };
        if (file.existsAsFile()) ask::confirm(utf8("Já existe um modelo com este nome"), name, "Substituir", this, save);
        else save();
    });
}

/** O som de outro canal passa a ser o deste, que continua no mesmo lugar do projeto. */
void MainComponent::useState(int index, ChannelData state) {
    auto& channel = project_.channels[static_cast<size_t>(index)];
    if (channel.config.type == Instrument::External || state.config.type == Instrument::External) { // o plugin precisa abrir de novo
        state.name = channel.name;
        placeChannel(std::move(state), index, true);
        return;
    }
    checkpoint();
    presets::take(channel, std::move(state));
    channelListChanged();
}

// ---------------- o áudio do canal ----------------

void MainComponent::fillAudioMenu(MenuBuilder& m) {
    const int c = channelWindow_.index();
    const auto& data = channelWindow_.channel();
    const bool any = data.source() != nullptr;
    const juce::File file(juce::File::isAbsolutePath(data.file.path) ? data.file.path : juce::String());
    const bool onDisk = data.file.path.isNotEmpty() && file.existsAsFile();
    m.item("Recarregar do disco", [this, c, file] { loadIntoChannel(c, file); }, onDisk)
        .item(utf8("Guardar o áudio como…"), [this, c] {
            const auto& channel = project_.channels[static_cast<size_t>(c)];
            chooseSave(utf8("Guardar o áudio"), juce::File::createLegalFileName(channel.sampleName.upToLastOccurrenceOf(".", false, false).isEmpty() ? i18n::tr(channel.name) : channel.sampleName.upToLastOccurrenceOf(".", false, false)), "wav",
                       [this, sound = channel.sample](const juce::File& target) { report(saveSound(*sound, target), utf8("Áudio guardado: ") + target.getFileName()); });
        }, any)
        .item("Abrir a pasta do arquivo", [file] { file.revealToUser(); }, onDisk)
        .item(utf8("Copiar o áudio"), "Ctrl+C", [this, c] { copyAudio(c); }, any)
        .item(utf8("Colar o áudio"), "Ctrl+V", [this, c] { pasteAudio(c); }, copiedSound_ != nullptr)
        .line()
        .item(utf8("Editar no editor de áudio"), "Ctrl+E", [this] { channelWindow_.onEditSample(); }, any)
        .line()
        .item("Abrir num canal novo: Sampler", [this, c] { openAs(c, zest::SampleMode::Whole); }, any)
        .item("Abrir num canal novo: Granular", [this, c] { openAs(c, zest::SampleMode::Granular); }, any)
        .item("Abrir num canal novo: fatias", [this, c] { openAs(c, zest::SampleMode::Slices); }, any)
        .line()
        .item(utf8("Descobrir o andamento…"), [this, c] {
            const double seconds = secondsOf(*project_.channels[static_cast<size_t>(c)].source());
            ask::number(utf8("Andamento do áudio"), utf8("O áudio passa a durar o mesmo número de tempos no andamento da música. BPM dele:"), arrange::guessTempo(seconds, 4, project_.tempo), 20, 400, 2, [this, c, seconds](double bpm) {
                if (c >= static_cast<int>(project_.channels.size()) || project_.channels[static_cast<size_t>(c)].source() == nullptr) return;
                checkpoint();
                auto& channel = project_.channels[static_cast<size_t>(c)];
                const double before = secondsOf(*channel.sample);
                channel.prep.steps = juce::jmin(sample::kLongestSteps, static_cast<float>(seconds * bpm / 15));
                prepareSound(channel, project_.tempo);
                sampleChanged(c, before);
                refreshChannelWindow();
            });
        }, any)
        .item("Propriedades", [this, c] {
            const auto& channel = project_.channels[static_cast<size_t>(c)];
            const auto& sound = *channel.source();
            const bool two = sound.left != sound.right;
            juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                             .withIconType(juce::MessageBoxIconType::InfoIcon)
                                             .withTitle(channel.sampleName.isEmpty() ? i18n::tr(channel.name) : channel.sampleName)
                                             .withMessage((channel.file.path.isEmpty() ? juce::String() : channel.file.path + "\n") + juce::String(juce::roundToInt(sound.rate)) + " Hz, "
                                                          + (channel.file.bits > 0 ? juce::String(channel.file.bits) + " bits, " : juce::String()) + i18n::tr(utf8(two ? "estéreo" : "mono")) + "\n"
                                                          + juce::String(secondsOf(sound), 3) + " s, " + juce::String(static_cast<juce::int64>(sound.left.size())) + " " + i18n::tr("amostras"))
                                             .withButton(i18n::tr("OK"), 1),
                                         nullptr);
        }, any);
}

void MainComponent::copyAudio(int index) {
    const auto& channel = project_.channels[static_cast<size_t>(index)];
    if (channel.sample == nullptr) return;
    copiedSound_ = channel.sample;
    copiedName_ = channel.sampleName;
}

void MainComponent::pasteAudio(int index) {
    if (copiedSound_ == nullptr) return;
    checkpoint();
    auto& channel = project_.channels[static_cast<size_t>(index)];
    channel.file = {};
    channel.keepOnDisk = false;
    channel.prep = {};
    channel.config.zones = channel.config.slices = 0;
    channel.sampleName = copiedName_;
    setSound(channel, copiedSound_, project_.tempo);
    channelListChanged();
}

void MainComponent::toFreeInsert(int index) {
    checkpoint();
    rack::select(project_, {index});
    rack::toFreeInserts(project_);
    channelListChanged();
}

/** Os atalhos do menu ▸, com a janela do canal na frente. */
bool MainComponent::channelKey(const juce::KeyPress& key) {
    const int c = channelWindow_.index(), code = key.getKeyCode();
    const auto& data = channelWindow_.channel();
    const auto mods = key.getModifiers();
    if (!mods.isAnyModifierKeyDown()) {
        if (code == juce::KeyPress::F2Key) renameChannel(c, &channelPanel_);
        else if (code == juce::KeyPress::F7Key) rack_.onOpenPianoRoll(c);
        else return false;
        return true;
    }
    if (!mods.isCommandDown() || mods.isShiftDown() || mods.isAltDown()) return false;
    const int letter = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(code));
    const bool sampler = data.config.type == Instrument::Sampler && !data.isLayer();
    if (letter == 'L' && !data.isLayer()) toFreeInsert(c);
    else if (letter == 'C' && sampler) copyAudio(c);
    else if (letter == 'V' && sampler) pasteAudio(c);
    else if (letter == 'E' && sampler && data.source() != nullptr) channelWindow_.onEditSample();
    else return false;
    return true;
}

/** O mesmo áudio num canal novo, que o toca de outro jeito. */
void MainComponent::openAs(int index, zest::SampleMode mode) {
    const auto& from = project_.channels[static_cast<size_t>(index)];
    auto made = makeChannel(Instrument::Sampler);
    made.name = from.name;
    made.file = from.file;
    made.keepOnDisk = from.keepOnDisk;
    made.sampleName = from.sampleName;
    made.config.sampleMode = mode;
    if (mode == zest::SampleMode::Slices) {
        const auto& sound = *from.source();
        const auto starts = sample::onsets(sound, 0.5f, zest::kMaxSlices);
        made.config.slices = static_cast<int>(starts.size());
        for (size_t i = 0; i < starts.size(); ++i) made.config.slice[i] = static_cast<float>(starts[i]) / static_cast<float>(sound.left.size());
    }
    setSound(made, from.source(), project_.tempo);
    placeChannel(std::move(made), -1, false);
}

/** Os áudios que seguem o andamento, ou a taxa do aparelho de som, são refeitos quando o valor para de mudar. */
void MainComponent::refreshSounds() {
    const auto now = juce::Time::getMillisecondCounter();
    const auto rate = static_cast<float>(sampleRate_);
    if (!juce::exactlyEqual(project_.tempo, soundTempo_) || !juce::exactlyEqual(rate, deviceRate.load())) {
        soundTempo_ = project_.tempo;
        deviceRate = rate;
        soundsAt_ = juce::jmax<juce::uint32>(1, now + 300);
    }
    if (soundsAt_ == 0 || now < soundsAt_ || juce::Component::isMouseButtonDownAnywhere()) return;
    soundsAt_ = 0;
    for (int c = 0; c < static_cast<int>(project_.channels.size()); ++c) {
        auto& channel = project_.channels[static_cast<size_t>(c)];
        if (channel.sample == nullptr) continue;
        if (!outOfTempo(channel, project_.tempo) && (!channel.resample || std::abs(channel.sample->rate - rate) < 0.5f)) continue;
        const double before = secondsOf(*channel.sample);
        prepareSound(channel, project_.tempo);
        for (auto& clip : project_.clips) // os blocos inteiros continuam inteiros
            if (clip.channel == c && clip.isAudio() && clip.offset < 0.001 && std::abs(clip.duration - before) < 0.001) clip.duration = secondsOf(*channel.sample);
        channelsDirty_ = sequenceDirty_ = true;
    }
    sampleEditor_.refresh();
    refreshChannelWindow();
}
