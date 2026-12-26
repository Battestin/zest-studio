#include "Vst.hpp"
#include "MixerSync.hpp"
#include "Clap.hpp"
#include "Sandbox.hpp"

namespace {
constexpr int kBlockRoom = 1024; // o motor processa em fatias menores que isto

class ExternalEffect final : public zest::Effect {
public:
    explicit ExternalEffect(std::shared_ptr<juce::AudioPluginInstance> instance)
        : Effect(zest::EffectType::External), plugin_(std::move(instance)) {}

    void prepare(float sampleRate) override {
        plugin_->setRateAndBufferSizeDetails(sampleRate, kBlockRoom);
        plugin_->prepareToPlay(sampleRate, kBlockRoom);
        const int channels = juce::jmax(2, plugin_->getTotalNumInputChannels(), plugin_->getTotalNumOutputChannels());
        buffer_.setSize(juce::jmin(32, channels), kBlockRoom);
        midi_.ensureSize(2048);
    }

    void process(float* left, float* right, int frames) override {
        const int n = juce::jmin(frames, kBlockRoom);
        buffer_.clear();
        buffer_.copyFrom(0, 0, left, n);
        buffer_.copyFrom(1, 0, right, n);
        // uma "janela" sobre o buffer, com o tamanho desta fatia: não aloca
        juce::AudioBuffer<float> view(buffer_.getArrayOfWritePointers(), buffer_.getNumChannels(), n);
        midi_.clear();
        plugin_->processBlock(view, midi_);
        const int second = plugin_->getTotalNumOutputChannels() > 1 ? 1 : 0;
        for (int i = 0; i < n; ++i) {
            const float l = view.getSample(0, i), r = view.getSample(second, i);
            // um plugin com defeito não pode estourar os ouvidos de ninguém
            left[i] = std::isfinite(l) ? juce::jlimit(-8.0f, 8.0f, l) : 0.0f;
            right[i] = std::isfinite(r) ? juce::jlimit(-8.0f, 8.0f, r) : 0.0f;
        }
    }

    int latency() const override { return plugin_->getLatencySamples(); }
    void reset() override { plugin_->reset(); }

private:
    std::shared_ptr<juce::AudioPluginInstance> plugin_;
    juce::AudioBuffer<float> buffer_;
    juce::MidiBuffer midi_;
};
class ExternalInstrument final : public zest::Generator {
public:
    explicit ExternalInstrument(std::shared_ptr<juce::AudioPluginInstance> instance) : plugin_(std::move(instance)) {}

    void prepare(float sampleRate) override {
        plugin_->setRateAndBufferSizeDetails(sampleRate, kBlockRoom);
        plugin_->prepareToPlay(sampleRate, kBlockRoom);
        const int channels = juce::jmax(2, plugin_->getTotalNumInputChannels(), plugin_->getTotalNumOutputChannels());
        buffer_.setSize(juce::jmin(32, channels), kBlockRoom);
        midi_.ensureSize(4096);
    }

    void noteOn(int key, float velocity, int offset, int port) override {
        const auto force = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(velocity * 127)));
        midi_.addEvent(juce::MidiMessage::noteOn(juce::jlimit(1, 16, port), juce::jlimit(0, 127, key), force), offset);
    }
    void noteOff(int key, int offset, int port) override {
        midi_.addEvent(juce::MidiMessage::noteOff(juce::jlimit(1, 16, port), juce::jlimit(0, 127, key)), offset);
    }

    void midi(int status, int data1, int data2) override {
        const juce::uint8 bytes[] = {static_cast<juce::uint8>(status), static_cast<juce::uint8>(data1 & 127),
                                     static_cast<juce::uint8>(data2 & 127)};
        const int size = (status & 0xe0) == 0xc0 ? 2 : 3; // troca de programa e pressão do canal têm 2 bytes
        if (status >= 0x80 && status < 0xf0) midi_.addEvent(bytes, size, 0);
    }

    void reset() override { plugin_->reset(); }
    void render(float* left, float* right, int frames) override {
        const int n = juce::jmin(frames, kBlockRoom);
        juce::AudioBuffer<float> view(buffer_.getArrayOfWritePointers(), buffer_.getNumChannels(), n);
        view.clear();
        plugin_->processBlock(view, midi_);
        midi_.clear();
        const int second = plugin_->getTotalNumOutputChannels() > 1 ? 1 : 0;
        for (int i = 0; i < n; ++i) {
            const float l = view.getSample(0, i), r = view.getSample(second, i);
            left[i] = std::isfinite(l) ? juce::jlimit(-8.0f, 8.0f, l) : 0.0f;
            right[i] = std::isfinite(r) ? juce::jlimit(-8.0f, 8.0f, r) : 0.0f;
        }
    }

private:
    std::shared_ptr<juce::AudioPluginInstance> plugin_;
    juce::AudioBuffer<float> buffer_;
    juce::MidiBuffer midi_;
};
} // namespace

PluginLibrary::PluginLibrary(juce::File folder) : folder_(std::move(folder)) {
    if (auto xml = juce::parseXML(listFile())) list_.recreateFromXml(*xml);
}

int PluginLibrary::scan(const juce::FileSearchPath* where) {
    folder_.createDirectory();
    const auto trying = folder_.getChildFile("plugin-sendo-testado.txt");
    if (trying.existsAsFile()) { // o app caiu com este na última busca
        list_.addToBlacklist(trying.loadFileAsString());
        trying.deleteFile();
    }
    const auto paths = where != nullptr ? *where : format_.getDefaultLocationsToSearch();
    for (const auto& file : format_.searchPathsForPlugins(paths, true, false)) {
        if (list_.getBlacklistedFiles().contains(file)) continue;
        trying.replaceWithText(file);
        juce::OwnedArray<juce::PluginDescription> found;
        list_.scanAndAddFile(file, true, found, format_);
        trying.deleteFile();
    }
#if ZEST_CLAP
    for (const auto& file : clapfmt::files(where != nullptr ? *where : clapfmt::defaultPaths())) {
        if (list_.getBlacklistedFiles().contains(file)) continue;
        trying.replaceWithText(file);
        for (const auto& found : clapfmt::describe(file)) list_.addType(found);
        trying.deleteFile();
    }
#endif
    if (auto xml = list_.createXml()) xml->writeTo(listFile());
    return list_.getNumTypes();
}

juce::StringArray PluginLibrary::namesOf(bool instruments) const {
    juce::StringArray out;
    for (const auto& d : list_.getTypes())
        if (d.isInstrument == instruments)
            out.add(d.name + (d.manufacturerName.isEmpty() ? juce::String() : "  (" + d.manufacturerName + ")"));
    return out;
}

juce::StringArray PluginLibrary::names() const { return namesOf(false); }
juce::StringArray PluginLibrary::instrumentNames() const { return namesOf(true); }

juce::String PluginLibrary::descriptionOf(bool instruments, int index, juce::String& name) const {
    int at = 0;
    for (const auto& d : list_.getTypes()) {
        if (d.isInstrument != instruments || at++ != index) continue;
        name = d.name;
        if (auto xml = d.createXml()) return xml->toString(juce::XmlElement::TextFormat().singleLine());
        break;
    }
    return {};
}

PluginSlot PluginLibrary::slotFor(int index) const {
    auto slot = makeSlot(zest::EffectType::External);
    slot.plugin = descriptionOf(false, index, slot.pluginName);
    return slot;
}

void PluginLibrary::fillChannel(ChannelData& channel, int index) const {
    channel.config.type = zest::Instrument::External;
    channel.plugin = descriptionOf(true, index, channel.pluginName);
    channel.name = channel.pluginName.substring(0, 64);
}

std::shared_ptr<juce::AudioPluginInstance> PluginLibrary::open(const juce::String& plugin, const juce::String& name,
                                                               const juce::String& savedState, int key) {
    juce::PluginDescription description;
    const auto xml = juce::parseXML(plugin);
    if (xml == nullptr || !description.loadFromXml(*xml)) {
        error_ = juce::String::fromUTF8("Os dados do plugin no projeto estão incompletos.");
        return nullptr;
    }
    juce::String why;
    const bool apart = isolated();
    const auto make = [&](const juce::PluginDescription& d) -> std::shared_ptr<juce::AudioPluginInstance> {
        if (apart) return sandbox::Instance::create(d);
#if ZEST_CLAP
        if (d.pluginFormatName == "CLAP") return clapfmt::Instance::create(d);
#endif
        return format_.createInstanceFromDescription(d, 48000, kBlockRoom, why);
    };
    std::shared_ptr<juce::AudioPluginInstance> instance = make(description);
    if (instance == nullptr) // projeto de outro computador: o mesmo plugin pode estar em outro lugar
        for (const auto& other : list_.getTypes()) {
            if (other.name != description.name || other.manufacturerName != description.manufacturerName) continue;
            instance = make(other);
            if (instance != nullptr) break;
        }
    if (instance == nullptr) {
        error_ = juce::String::fromUTF8("Não achei o plugin \"") + name
                 + juce::String::fromUTF8("\". Instale-o, use \"Procurar plugins\" e abra o projeto de novo. ") + why;
        return nullptr;
    }
    instance->enableAllBuses();
    juce::MemoryBlock state;
    if (savedState.isNotEmpty() && state.fromBase64Encoding(savedState))
        instance->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    if (OfflinePlugins::active) { // a de uma exportação não é a que a pessoa vê e ajusta
        instance->setNonRealtime(OfflinePlugins::best);
        return instance;
    }
    auto& copies = live_[key];
    copies.erase(std::remove_if(copies.begin(), copies.end(), [](const auto& w) { return w.expired(); }), copies.end());
    copies.push_back(instance);
    return instance;
}

std::unique_ptr<zest::Effect> PluginLibrary::create(const PluginSlot& slot) {
    auto instance = open(slot.plugin, slot.pluginName, slot.pluginState, slot.id);
    if (instance == nullptr) return nullptr;
    return std::make_unique<ExternalEffect>(std::move(instance));
}

std::unique_ptr<zest::Generator> PluginLibrary::createInstrument(const ChannelData& channel) {
    auto instance = open(channel.plugin, channel.pluginName, channel.pluginState, channelKey(channel));
    if (instance == nullptr) return nullptr;
    return std::make_unique<ExternalInstrument>(std::move(instance));
}

std::shared_ptr<juce::AudioPluginInstance> PluginLibrary::instanceOf(int slotId) {
    const auto found = live_.find(slotId);
    if (found == live_.end()) return nullptr;
    // o mais novo é o que está tocando
    for (auto w = found->second.rbegin(); w != found->second.rend(); ++w)
        if (auto p = w->lock()) return p;
    return nullptr;
}

bool PluginLibrary::captureState(Project& project) {
    bool changed = false;
    auto capture = [&](int key, juce::String& saved) {
        if (auto instance = instanceOf(key)) {
            juce::MemoryBlock state;
            instance->getStateInformation(state);
            const auto text = state.toBase64Encoding();
            changed = changed || text != saved;
            saved = text;
        }
    };
    for (auto& insert : project.inserts)
        for (auto& slot : insert.slots)
            if (slot.type == zest::EffectType::External) capture(slot.id, slot.pluginState);
    for (auto& channel : project.channels)
        if (channel.config.type == zest::Instrument::External) capture(channelKey(channel), channel.pluginState);
    return changed;
}

PluginWindow::PluginWindow(std::shared_ptr<juce::AudioPluginInstance> instance, int id)
    : DocumentWindow(instance->getName(), juce::Colour(0xff23262d), DocumentWindow::closeButton),
      slotId(id), instance_(std::move(instance)) {
    juce::AudioProcessorEditor* editor = instance_->hasEditor() ? instance_->createEditorIfNeeded() : nullptr;
    if (editor == nullptr) editor = new juce::GenericAudioProcessorEditor(*instance_);
    setUsingNativeTitleBar(true);
    setContentOwned(editor, true);
    setResizable(editor->isResizable(), false);
    centreWithSize(getWidth(), getHeight());
    setAlwaysOnTop(true);
    setVisible(true);
}

PluginWindow::~PluginWindow() { clearContentComponent(); } // a tela do plugin morre antes dele

void PluginWindow::closeButtonPressed() {
    if (onClose) onClose();
}

bool PluginLibrary::killIsolatedForTest(int slotId) {
    const auto instance = instanceOf(slotId);
    auto* apart = dynamic_cast<sandbox::Instance*>(instance.get());
    if (apart == nullptr) return false;
    apart->killForTest();
    return true;
}

std::shared_ptr<void> startPluginHost(const juce::File& file) {
    static juce::VST3PluginFormat format;
    const auto open = [](const juce::PluginDescription& d) -> std::shared_ptr<juce::AudioPluginInstance> {
#if ZEST_CLAP
        if (d.pluginFormatName == "CLAP") return clapfmt::Instance::create(d);
#endif
        juce::String why;
        return format.createInstanceFromDescription(d, 48000, sandbox::kRoom, why);
    };
    const auto show = [](std::shared_ptr<juce::AudioPluginInstance> instance) -> std::shared_ptr<void> {
        auto window = std::make_shared<PluginWindow>(std::move(instance), 0);
        window->onClose = [w = window.get()] { w->setVisible(false); };
        return window;
    };
    auto host = std::make_shared<sandbox::Host>(file, open, show);
    return host->ok() ? host : nullptr;
}
