#include "Vst.hpp"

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
    if (auto xml = list_.createXml()) xml->writeTo(listFile());
    return list_.getNumTypes();
}

juce::StringArray PluginLibrary::names() const {
    juce::StringArray out;
    for (const auto& d : list_.getTypes())
        if (!d.isInstrument) out.add(d.name + (d.manufacturerName.isEmpty() ? juce::String() : "  (" + d.manufacturerName + ")"));
    return out;
}

PluginSlot PluginLibrary::slotFor(int index) const {
    auto slot = makeSlot(zest::EffectType::External);
    int at = 0;
    for (const auto& d : list_.getTypes()) {
        if (d.isInstrument || at++ != index) continue;
        if (auto xml = d.createXml()) slot.plugin = xml->toString(juce::XmlElement::TextFormat().singleLine());
        slot.pluginName = d.name;
        break;
    }
    return slot;
}

std::unique_ptr<zest::Effect> PluginLibrary::create(const PluginSlot& slot) {
    juce::PluginDescription description;
    const auto xml = juce::parseXML(slot.plugin);
    if (xml == nullptr || !description.loadFromXml(*xml)) {
        error_ = juce::String::fromUTF8("Os dados do plugin no projeto estão incompletos.");
        return nullptr;
    }
    juce::String why;
    std::shared_ptr<juce::AudioPluginInstance> instance = format_.createInstanceFromDescription(description, 48000, kBlockRoom, why);
    if (instance == nullptr) // projeto de outro computador: o mesmo plugin pode estar em outro lugar
        for (const auto& other : list_.getTypes()) {
            if (other.name != description.name || other.manufacturerName != description.manufacturerName) continue;
            instance = format_.createInstanceFromDescription(other, 48000, kBlockRoom, why);
            if (instance != nullptr) break;
        }
    if (instance == nullptr) {
        error_ = juce::String::fromUTF8("Não achei o plugin \"") + slot.pluginName
                 + juce::String::fromUTF8("\". Instale-o, use \"Procurar plugins VST3\" no mixer e abra o projeto de novo. ") + why;
        return nullptr;
    }
    instance->enableAllBuses();
    juce::MemoryBlock state;
    if (slot.pluginState.isNotEmpty() && state.fromBase64Encoding(slot.pluginState))
        instance->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    auto& copies = live_[slot.id];
    copies.erase(std::remove_if(copies.begin(), copies.end(), [](const auto& w) { return w.expired(); }), copies.end());
    copies.push_back(instance);
    return std::make_unique<ExternalEffect>(std::move(instance));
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
    for (auto& insert : project.inserts)
        for (auto& slot : insert.slots) {
            if (slot.type != zest::EffectType::External) continue;
            if (auto instance = instanceOf(slot.id)) {
                juce::MemoryBlock state;
                instance->getStateInformation(state);
                const auto text = state.toBase64Encoding();
                changed = changed || text != slot.pluginState;
                slot.pluginState = text;
            }
        }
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
