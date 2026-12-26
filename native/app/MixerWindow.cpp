// O mixer visto pela janela principal: o que ele pede emprestado (placa, plugins, arquivos), o título e as janelas dos efeitos.
#include "Ask.hpp"
#include "MainComponent.hpp"
#include "MixerInspector.hpp"

using theme::utf8;

void MainComponent::connectMixer() {
    mixer_.onCheckpoint = [this] { checkpoint(); };
    mixer_.onChanged = [this] { mixerChanged(); };
    mixer_.onChannelsChanged = [this] { insertsMoved(); };
    mixer_.onSelect = [this] { titleMixer(); };
    mixer_.onTitle = [this] { titleMixer(); };
    mixer_.onMessage = [this](const juce::String& text) { report(juce::Result::ok(), text); };

    auto& host = mixer_.host;
    host.dialogs = &dialogs_;
    host.names = &nameBox_;
    host.detached = [this] { return mixerPanel_.detached(); };
    host.detach = [this](bool on) { mixerPanel_.setDetached(on); };
    host.open = [this](const juce::String& title, const juce::String& types, std::function<void(const juce::File&)> done) { chooseFile(title, {}, types, false, std::move(done)); };
    host.save = [this](const juce::String& title, const juce::String& name, const juce::String& extension, std::function<void(const juce::File&)> done) {
        chooseSave(title, name, extension, std::move(done));
    };
    host.grabbed = [this](const MidiLink& link) {
        turning_ = link;
        linkGrabbed(link);
    };
    host.moved = [this](const MidiLink& link, float position) {
        mixerDirty_ = true;
        recordMove(link, position);
    };
    host.fillControl = [this](MenuBuilder& m, const MidiLink& link) { fillControlMenu(m, controlOf(link)); };

    host.arm = [this](int insert, bool on) { armInsert(insert, on); };
    host.nameTake = [this](int insert) { nameTake(insert); };
    host.fillInputs = [this](MenuBuilder& m, int insert) { fillInputs(m, insert); };
    host.fillPickup = [this](MenuBuilder& m, int insert) { fillPickup(m, insert); };
    host.fillOutputs = [this](MenuBuilder& m, int insert) { fillOutputs(m, insert); };
    host.fillTakes = [this](MenuBuilder& m) { fillTakeOptions(m); };
    host.autoMap = [this](int insert, bool input) { autoMap(insert, input); };
    host.inputName = [this](int insert) {
        const auto& in = project_.insert(insert).input;
        if (!project_.insert(insert).hasInput()) return juce::String();
        const auto names = inputChannels_.load() > 0 ? channelNames(true) : juce::StringArray();
        if (in[0] < 0 || in[1] < 0 || in[0] >= names.size() || in[1] >= names.size()) return inputLabel(inputDevice_);
        return in[0] == in[1] ? names[in[0]] : names[in[0]] + " - " + names[in[1]];
    };
    host.outputName = [this](int insert) {
        const int pair = project_.insert(insert).device;
        const auto names = channelNames(false);
        if (pair < 0 || names.isEmpty()) return juce::String();
        if (2 * pair + 1 < names.size()) return names[2 * pair] + " - " + names[2 * pair + 1];
        return 2 * pair < names.size() ? names[2 * pair] : juce::String();
    };
    host.latency = [this](int insert) {
        const juce::ScopedLock lock(engineLock_);
        return engine_ && sampleRate_ > 0 ? engine_->latencyOf(insert) / sampleRate_ : 0.0;
    };
    host.sampleRate = [this] { return sampleRate_ > 0 ? sampleRate_ : 44100.0; };
    host.render = [this](const std::vector<int>& which) { renderInserts(which); };

    host.fillEffects = [this](MenuBuilder& m, std::function<void(PluginSlot)> put) {
        catalog::fillEffects(m, plugins_.names(), [put](zest::EffectType type) { put(makeSlot(type)); }, [this, put](int index) { backupBeforeRisk(); put(plugins_.slotFor(index)); },
                             [this, put] { pickEffect(put); });
    };
    host.pickEffect = [this](std::function<void(PluginSlot)> put) { pickEffect(std::move(put)); };
    host.showEffect = [this](int slot, bool open) { showEffect(slot, open); };
    host.fillPresets = [this](MenuBuilder& m, int slot) { fillEffectPresets(m, slot); };
    host.fillSpare = [this](MenuBuilder& m, int slot) { fillEffectSpare(m, slot); };
    host.savePreset = [this](int slot) { saveEffectPreset(slot); };
    host.browsePresets = [this](int) { showInBrowser(Browser::Tab::Presets); };
    host.namesShown = [this] {
        channelWindow_.presetBar().repaint();
        for (auto& [slot, window] : effects_) window->view.presetBar().repaint();
    };
    host.effectOpen = [this](int slot) { return effectOpen(slot); };
    host.showEq = [this](int insert) {
        refreshAnalyzer();
        analyzer_.choose(insert);
        analyzerPanel_.open();
    };
    host.openEditor = [this](int insert, bool record) { openEditorFor(insert, record); };
    host.capture = [this] { capturePlugins(); };
    host.beforeOrder = [this] {
        if (audioTake_) pause(); // a gravação é de um canal que vai mudar de número
        capturePlugins();
    };

    mixerPanel_.setBar(FloatingPanel::kBar, 11.2f, juce::Colours::transparentBlack);
    mixerPanel_.setFrame(7, 7, 7);
    mixerPanel_.paintRim = [this](juce::Graphics& g, juce::Rectangle<int> around) { mixer_.paintRim(g, around); };
    mixerPanel_.setOptions([this] {
        MenuBuilder m;
        mixer_.fillOptions(m);
        m.show(&mixerPanel_.optionsButton());
    }, "Opções do mixer");
    mixer_.refresh();
    titleMixer();
}

/** O inspetor pode ficar à esquerda: aí o título vai para lá e as ferramentas passam para a direita. */
void MainComponent::titleMixer() {
    mixerPanel_.setTitle(mixer_.title());
    if (mixer_.toolsOnRight()) mixerPanel_.setRightTools(mixer_.titleTools(), 2);
    else mixerPanel_.setLeftTools(mixer_.titleTools(), 25);
    mixerPanel_.setTitleAt(mixer_.titleX());
}

void MainComponent::mixerChanged() {
    mixerDirty_ = true;
    // a automação guarda o valor de repouso dos controles, e os nomes aparecem na lista dela
    if (!project_.automation.empty()) sequenceDirty_ = true;
    if (automationPanel_.isVisible()) automation_.refresh();
    if (channelPanel_.isVisible()) refreshChannelWindow();
    rack_.repaint();
    playlist_.repaint();
    refreshMasterControls();
    refreshEffects();
    titleMixer();
    touched();
}

void MainComponent::insertsMoved() {
    takeNames_.clear();
    sequenceDirty_ = channelsDirty_ = true;
    rack_.refresh();
    playlist_.refresh();
    refreshAnalyzer();
    inputsChanged();
    mixerChanged();
}

void MainComponent::nameTake(int insert) {
    const auto known = takeNames_.find(insert);
    nameBox_.open(getMouseXYRelative(), known != takeNames_.end() ? known->second : takeName(project_, insert), i18n::tr(utf8("Nome da gravação")), std::nullopt,
                  [this, insert](const juce::String& name, juce::Colour) {
                      if (name.trim().isEmpty()) takeNames_.erase(insert);
                      else takeNames_[insert] = name.trim().substring(0, 64);
                      armInsert(insert, true);
                  });
}

/** Cada canal, a partir deste, fica com um par da placa. */
void MainComponent::autoMap(int insert, bool input) {
    if (input) {
        const auto devices = audioInputs();
        if (chooseInput(inputDevice_.isEmpty() ? devices[0] : inputDevice_, insert, {0, 1}).failed()) return;
        const int pairs = cardChannels(true) / 2;
        for (int i = 1; i < pairs && insert + i <= project_.strips; ++i) chooseInput(inputDevice_, insert + i, {2 * i, 2 * i + 1});
        return;
    }
    const int pairs = cardChannels(false) / 2;
    if (pairs < 1) return;
    checkpoint();
    for (int i = 0; i < pairs && insert + i <= project_.strips; ++i) project_.insert(insert + i).device = i;
    openOutputs();
    mixerDirty_ = true;
    mixer_.refresh();
}

/** Um arquivo por canal do mixer, com o que sai dele. */
void MainComponent::renderInserts(const std::vector<int>& which) {
    if (which.empty()) return;
    chooseFile("Onde criar a pasta dos arquivos", {}, "", true, [this, which](const juce::File& parent) {
        const auto folder = parent.getNonexistentChildFile(i18n::tr("canais do mixer"), "");
        runExport(folder.getFullPathName(), [folder, which, mode = mode_](const Project& project, ExportWork& work) {
            ExportOptions options;
            options.mode = mode;
            options.work = &work;
            return exportInserts(project, which, folder, options);
        }, [this, folder, which](const juce::Result& result) {
            report(result, i18n::tr("Arquivos gravados: @, em #").replace("@", juce::String(static_cast<int>(which.size()))).replace("#", folder.getFullPathName()));
        });
    });
}

/** O editor de áudio; com `record`, já gravando o que passa pelo canal. */
void MainComponent::openEditorFor(int insert, bool record) {
    if (!record) {
        openSampleEditor();
        return;
    }
    if (audioTake_) return pause();
    if (project_.insert(insert).hasInput())
        if (const auto opened = openInput(); opened.failed()) return report(opened, {});
    if (beginTakes({insert}, true)) freeTake_ = true;
}

// ---------------- janelas dos efeitos ----------------

void MainComponent::pickEffect(std::function<void(PluginSlot)> put) { openPluginPicker(std::move(put)); }

bool MainComponent::effectOpen(int slot) const {
    for (auto* window : pluginWindows_)
        if (window->slotId == slot) return true;
    const auto found = effects_.find(slot);
    return found != effects_.end() && found->second->panel.isVisible();
}

void MainComponent::showEffect(int slot, bool open) {
    const PluginSlot* data = nullptr;
    for (const auto& m : project_.inserts)
        if (const auto* s = m.slot(slot)) data = s;
    if (data == nullptr) return;
    if (data->type == zest::EffectType::External) {
        if (open) return openPluginWindow(slot);
        capturePlugins();
        for (int i = pluginWindows_.size(); --i >= 0;)
            if (pluginWindows_[i]->slotId == slot) pluginWindows_.remove(i);
        mixer_.inspector().repaint();
        return;
    }
    auto found = effects_.find(slot);
    if (!open) {
        if (found != effects_.end()) found->second->panel.setVisible(false);
        return;
    }
    if (found == effects_.end()) {
        found = effects_.emplace(slot, std::make_unique<EffectWindow>(project_, slot)).first;
        auto& view = found->second->view;
        auto& panel = found->second->panel;
        view.onCheckpoint = [this] { checkpoint(); };
        view.onMoved = [this](const MidiLink&, float) { mixer_.valuesMoved(), mixerChanged(); };
        view.onEdited = [this] { mixer_.refresh(), mixerChanged(); };
        view.onLoadImpulse = [this, slot] {
            chooseFile(utf8("Ambiente do reverb"), {}, "*.wav;*.aif;*.aiff;*.flac;*.ogg", false, [this, slot](const juce::File& file) { loadImpulse(slot, file); });
        };
        panel.setPlain();
        panel.setBar(25, 11.2f, juce::Colour(0xff252b2f));
        panel.setFrame(5, 5, 5);
        panel.setButtons(true, false);
        panel.setLeftTools(view.gear(), 25, 3);
        panel.setTools(view.presetBar());
        view.onResize = [&view, &panel] { panel.wrap(view.size()); };
        view.onControlMenu = [this, &view](int control) {
            const auto* now = view.find();
            if (now == nullptr) return;
            MenuBuilder m;
            fillControlMenu(m, controlOf(Mixer::linkOf(*now, control)));
            m.show();
        };
        view.presetBar().onMenu = [this, &view, slot] {
            MenuBuilder m;
            fillEffectPresets(m, slot);
            m.show(&view.presetBar());
        };
        view.presetBar().onStep = [this, slot](int by) { stepEffectPreset(slot, by); };
        panel.setOptions([this, &view, &panel] {
            int insert = 0;
            const auto* now = view.find(&insert);
            if (now == nullptr) return;
            mixer_.select(insert);
            MenuBuilder m;
            mixer_.inspector().fillSlot(m, project_.insert(insert).placeOf(view.slotId));
            m.line().tick("Janela solta", panel.detached(), [&panel] { panel.setDetached(!panel.detached()); });
            m.show(&panel.optionsButton());
        }, "Opções do efeito");
        workspace_.addChildComponent(panel);
        panel.wrap(view.size());
        const int step = 24 * static_cast<int>(effects_.size() % 8);
        const auto room = workspace_.getLocalBounds();
        const auto kept = effectSpots_.find(slot);
        const auto spot = kept != effectSpots_.end() ? kept->second
                                                     : juce::Point<int>((room.getWidth() - panel.getWidth()) / 2 + step, (room.getHeight() - panel.getHeight()) / 3 + step);
        panel.setBounds(panel.getBounds().withPosition(spot).constrainedWithin(room));
        panel.onVisible = [this, slot] {
            const auto it = effects_.find(slot);
            if (it != effects_.end()) effectSpots_[slot] = it->second->panel.getPosition();
            mixer_.inspector().repaint();
        };
        titleEffect(slot);
    }
    found->second->view.refresh();
    found->second->panel.open();
}

/** "Reverb (Insert 3)". */
void MainComponent::titleEffect(int slot) {
    auto& window = *effects_.at(slot);
    int insert = 0;
    if (const auto* data = window.view.find(&insert)) window.panel.setTitle(slotName(*data) + " (" + project_.insertName(insert) + ")");
}

void MainComponent::refreshEffects() {
    for (auto& [slot, window] : effects_) {
        if (window->view.find() != nullptr) {
            window->view.refresh();
            titleEffect(slot);
            continue;
        }
        window->panel.setVisible(false);
        // o clique que apagou o efeito pode ter vindo desta janela: ela só some depois dele
        juce::MessageManager::callAsync([safe = self_, id = slot] {
            if (safe == nullptr) return;
            const auto found = safe->effects_.find(id);
            if (found != safe->effects_.end() && found->second->view.find() == nullptr) safe->effects_.erase(found);
        });
    }
}

void MainComponent::closeEffectWindows() {
    for (auto& [slot, window] : effects_) window->panel.setVisible(false);
}

/** O nome do canal, como aparece nas pistas e nos arquivos das gravações. */
juce::String MainComponent::insertLabel(int insert) const { return insert == zest::kCurrent ? i18n::tr("Atual¦canal") : project_.insertName(insert); }

/** O nível do microfone nos botões do rack. */
void MainComponent::showInputLevels() {
    for (int i = 0; i < InputFeed::kMost; ++i) inputLevels_[static_cast<size_t>(i)] = inputs_.takePeak(i);
    rack_.setMicrophone(liveInput().isNotEmpty(), *std::max_element(inputLevels_.begin(), inputLevels_.end()));
}
