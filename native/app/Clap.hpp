// Plugins CLAP (formato aberto, licença MIT). Cada um é embrulhado como um juce::AudioPluginInstance,
// o mesmo tipo dos VST3: mixer, instrumentos, janela e ajustes salvos funcionam sem mudar nada.
// A janela mostra os controles num painel nosso; a tela desenhada pelo próprio plugin não é aberta.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#if ZEST_CLAP
#include <clap/clap.h>

namespace clapfmt {

/** Um arquivo .clap carregado. Fica aberto enquanto houver um plugin dele vivo. */
struct Module {
    juce::DynamicLibrary library;
    const clap_plugin_entry_t* entry = nullptr;
    const clap_plugin_factory_t* factory = nullptr;
    ~Module() {
        if (entry != nullptr) entry->deinit();
    }
};

inline std::shared_ptr<Module> load(const juce::String& path) {
    static std::map<juce::String, std::weak_ptr<Module>> open;
    if (auto already = open[path].lock()) return already;
    auto module = std::make_shared<Module>();
    if (!module->library.open(path)) return nullptr;
    const auto* entry = static_cast<const clap_plugin_entry_t*>(module->library.getFunction("clap_entry"));
    if (entry == nullptr || !clap_version_is_compatible(entry->clap_version) || !entry->init(path.toRawUTF8())) return nullptr;
    module->entry = entry;
    module->factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    if (module->factory == nullptr) return nullptr;
    open[path] = module;
    return module;
}

inline juce::FileSearchPath defaultPaths() {
    juce::FileSearchPath paths;
    const auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
#if JUCE_WINDOWS
    paths.add(juce::File(juce::SystemStats::getEnvironmentVariable("COMMONPROGRAMFILES", "C:\\Program Files\\Common Files"))
                  .getChildFile("CLAP"));
    paths.add(juce::File(juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", home.getFullPathName()))
                  .getChildFile("Programs\\Common\\CLAP"));
#else
    paths.add(home.getChildFile(".clap"));
    paths.add(juce::File("/usr/lib/clap"));
    paths.add(juce::File("/usr/local/lib/clap"));
#endif
    return paths;
}

inline juce::StringArray files(const juce::FileSearchPath& paths) {
    juce::StringArray out;
    for (int i = 0; i < paths.getNumPaths(); ++i)
        for (const auto& f : paths[i].findChildFiles(juce::File::findFiles, true, "*.clap")) out.addIfNotAlreadyThere(f.getFullPathName());
    return out;
}

/** O que há dentro de um arquivo .clap. */
inline juce::Array<juce::PluginDescription> describe(const juce::String& path) {
    juce::Array<juce::PluginDescription> out;
    const auto module = load(path);
    if (module == nullptr) return out;
    for (uint32_t i = 0; i < module->factory->get_plugin_count(module->factory); ++i) {
        const auto* d = module->factory->get_plugin_descriptor(module->factory, i);
        if (d == nullptr || d->id == nullptr || d->name == nullptr) continue;
        juce::PluginDescription p;
        p.pluginFormatName = "CLAP";
        p.fileOrIdentifier = path;
        p.descriptiveName = juce::String::fromUTF8(d->id);
        p.name = juce::String::fromUTF8(d->name);
        p.manufacturerName = juce::String::fromUTF8(d->vendor != nullptr ? d->vendor : "");
        p.version = juce::String::fromUTF8(d->version != nullptr ? d->version : "");
        p.uniqueId = p.deprecatedUid = p.descriptiveName.hashCode();
        for (const char* const* f = d->features; f != nullptr && *f != nullptr; ++f)
            if (juce::String(*f) == CLAP_PLUGIN_FEATURE_INSTRUMENT) p.isInstrument = true;
        p.numInputChannels = p.isInstrument ? 0 : 2;
        p.numOutputChannels = 2;
        out.add(p);
    }
    return out;
}

class Instance final : public juce::AudioPluginInstance, private juce::AsyncUpdater {
public:
    static std::unique_ptr<Instance> create(const juce::PluginDescription& d) {
        auto module = load(d.fileOrIdentifier);
        if (module == nullptr) return nullptr;
        std::unique_ptr<Instance> instance(new Instance(module, d));
        instance->plugin_ = module->factory->create_plugin(module->factory, &instance->host_, d.descriptiveName.toRawUTF8());
        if (instance->plugin_ == nullptr || !instance->plugin_->init(instance->plugin_)) return nullptr;
        instance->readParameters();
        return instance;
    }

    ~Instance() override {
        cancelPendingUpdate();
        timers_.clear();
        if (plugin_ != nullptr) {
            releaseResources();
            plugin_->destroy(plugin_);
        }
    }

    const juce::String getName() const override { return description_.name; }
    void fillInPluginDescription(juce::PluginDescription& d) const override { d = description_; }

    void prepareToPlay(double rate, int block) override {
        releaseResources();
        const auto prepare = [this, block](bool input, Ports& ports) {
            ports.buffers.clear();
            ports.data.clear();
            ports.pointers.clear();
            std::vector<uint32_t> channels;
            const auto* ext = static_cast<const clap_plugin_audio_ports_t*>(plugin_->get_extension(plugin_, CLAP_EXT_AUDIO_PORTS));
            if (ext != nullptr)
                for (uint32_t i = 0; i < juce::jmin<uint32_t>(8, ext->count(plugin_, input)); ++i) {
                    clap_audio_port_info_t info{};
                    channels.push_back(ext->get(plugin_, i, input, &info) ? juce::jmin<uint32_t>(32, info.channel_count) : 2);
                }
            size_t total = 0;
            for (const auto c : channels) total += c;
            ports.data.assign(total, std::vector<float>(static_cast<size_t>(block), 0.0f));
            for (auto& d : ports.data) ports.pointers.push_back(d.data());
            size_t at = 0;
            for (const auto c : channels) {
                clap_audio_buffer_t b{};
                b.data32 = ports.pointers.data() + at;
                b.channel_count = c;
                ports.buffers.push_back(b);
                at += c;
            }
        };
        prepare(true, inputs_);
        prepare(false, outputs_);
        block_ = block;
        active_ = plugin_->activate(plugin_, rate, 1, static_cast<uint32_t>(block));
        if (active_)
            if (const auto* latency = static_cast<const clap_plugin_latency_t*>(plugin_->get_extension(plugin_, CLAP_EXT_LATENCY)))
                setLatencySamples(static_cast<int>(latency->get(plugin_)));
    }

    void releaseResources() override {
        if (!active_) return;
        if (processing_) plugin_->stop_processing(plugin_);
        processing_ = false;
        plugin_->deactivate(plugin_);
        active_ = false;
    }

    void reset() override { fresh_ = true; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        const int frames = juce::jmin(audio.getNumSamples(), block_);
        if (active_ && !processing_) processing_ = plugin_->start_processing(plugin_);
        if (processing_ && std::exchange(fresh_, false)) plugin_->reset(plugin_);
        if (!processing_) {
            audio.clear();
            return;
        }
        count_ = 0;
        for (auto* p : parameters_)
            if (p->dirty.exchange(false)) {
                clap_event_param_value_t e{};
                e.header = header(sizeof(e), 0, CLAP_EVENT_PARAM_VALUE);
                e.param_id = p->id;
                e.cookie = p->cookie;
                e.note_id = e.port_index = e.channel = e.key = -1;
                e.value = p->plain();
                if (count_ < events_.size()) events_[count_++].param = e;
            }
        for (const auto meta : midi) {
            if (count_ >= events_.size() || meta.numBytes > 3 || meta.numBytes < 1) continue;
            const auto message = meta.getMessage();
            const auto time = static_cast<uint32_t>(juce::jlimit(0, juce::jmax(0, frames - 1), meta.samplePosition));
            if (message.isNoteOnOrOff()) {
                clap_event_note_t e{};
                e.header = header(sizeof(e), time, message.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF);
                e.note_id = -1;
                e.port_index = 0;
                e.channel = static_cast<int16_t>(message.getChannel() - 1);
                e.key = static_cast<int16_t>(message.getNoteNumber());
                e.velocity = message.getFloatVelocity();
                events_[count_++].note = e;
            } else {
                clap_event_midi_t e{};
                e.header = header(sizeof(e), time, CLAP_EVENT_MIDI);
                for (int i = 0; i < meta.numBytes; ++i) e.data[i] = meta.data[i];
                events_[count_++].midi = e;
            }
        }
        for (size_t c = 0; c < inputs_.data.size(); ++c) {
            auto* to = inputs_.data[c].data();
            // só a primeira entrada recebe o som; as extras (sidechain do plugin) ficam em silêncio
            if (!inputs_.buffers.empty() && c < inputs_.buffers[0].channel_count && audio.getNumChannels() > 0)
                juce::FloatVectorOperations::copy(to, audio.getReadPointer(juce::jmin(static_cast<int>(c), audio.getNumChannels() - 1)), frames);
            else
                juce::FloatVectorOperations::clear(to, frames);
        }
        clap_input_events_t in{this, [](const clap_input_events_t* list) {
                                   return static_cast<uint32_t>(static_cast<Instance*>(list->ctx)->count_);
                               },
                               [](const clap_input_events_t* list, uint32_t i) -> const clap_event_header_t* {
                                   return &static_cast<Instance*>(list->ctx)->events_[i].header;
                               }};
        clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
        clap_process_t process{};
        process.steady_time = -1;
        process.frames_count = static_cast<uint32_t>(frames);
        process.audio_inputs = inputs_.buffers.data();
        process.audio_inputs_count = static_cast<uint32_t>(inputs_.buffers.size());
        process.audio_outputs = outputs_.buffers.data();
        process.audio_outputs_count = static_cast<uint32_t>(outputs_.buffers.size());
        process.in_events = &in;
        process.out_events = &out;
        const bool ok = plugin_->process(plugin_, &process) != CLAP_PROCESS_ERROR;
        midi.clear();
        for (int c = 0; c < audio.getNumChannels(); ++c) {
            if (ok && !outputs_.buffers.empty() && outputs_.buffers[0].channel_count > 0)
                audio.copyFrom(c, 0, outputs_.data[static_cast<size_t>(juce::jmin(c, static_cast<int>(outputs_.buffers[0].channel_count) - 1))].data(), frames);
            else
                audio.clear(c, 0, frames);
        }
    }

    void getStateInformation(juce::MemoryBlock& state) override {
        const auto* ext = static_cast<const clap_plugin_state_t*>(plugin_->get_extension(plugin_, CLAP_EXT_STATE));
        if (ext == nullptr) return;
        clap_ostream_t stream{&state, [](const clap_ostream_t* s, const void* data, uint64_t size) -> int64_t {
                                  static_cast<juce::MemoryBlock*>(s->ctx)->append(data, static_cast<size_t>(size));
                                  return static_cast<int64_t>(size);
                              }};
        state.reset();
        ext->save(plugin_, &stream);
    }
    void setStateInformation(const void* data, int size) override {
        const auto* ext = static_cast<const clap_plugin_state_t*>(plugin_->get_extension(plugin_, CLAP_EXT_STATE));
        if (ext == nullptr || size <= 0) return;
        juce::MemoryInputStream source(data, static_cast<size_t>(size), false);
        clap_istream_t stream{&source, [](const clap_istream_t* s, void* into, uint64_t wanted) -> int64_t {
                                  return static_cast<juce::MemoryInputStream*>(s->ctx)->read(
                                      into, static_cast<int>(juce::jmin<uint64_t>(wanted, 1 << 30)));
                              }};
        ext->load(plugin_, &stream);
        for (auto* p : parameters_) p->readBack();
    }

    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override {
        if (const auto* gui = guiExtension(); gui != nullptr && gui->is_api_supported(plugin_, api(), false))
            return new Screen(*this);
        return new juce::GenericAudioProcessorEditor(*this);
    }
    /** Para os testes: o plugin chegou a ser ligado à janela? */
    static bool screenReady(juce::AudioProcessorEditor* e) {
        auto* s = dynamic_cast<Screen*>(e);
        return s != nullptr && s->attached_;
    }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

private:
    static const char* api() {
#if JUCE_WINDOWS
        return CLAP_WINDOW_API_WIN32;
#else
        return CLAP_WINDOW_API_X11;
#endif
    }
    const clap_plugin_gui_t* guiExtension() const {
        return static_cast<const clap_plugin_gui_t*>(plugin_->get_extension(plugin_, CLAP_EXT_GUI));
    }

    /** Um timer pedido pelo plugin (a tela deles depende disto para se redesenhar). */
    struct PluginTimer final : juce::Timer {
        PluginTimer(Instance& o, clap_id i) : owner(o), id(i) {}
        void timerCallback() override {
            if (const auto* ext = static_cast<const clap_plugin_timer_support_t*>(
                    owner.plugin_->get_extension(owner.plugin_, CLAP_EXT_TIMER_SUPPORT)))
                ext->on_timer(owner.plugin_, id);
        }
        Instance& owner;
        const clap_id id;
    };

    /** A tela do próprio plugin, encaixada na janela do app. */
    struct Screen final : public juce::AudioProcessorEditor, private juce::Timer {
        explicit Screen(Instance& i) : juce::AudioProcessorEditor(i), owner(i) {
            const auto* gui = owner.guiExtension();
            created_ = gui->create(owner.plugin_, api(), false);
            uint32_t w = 400, h = 300;
            if (created_) gui->get_size(owner.plugin_, &w, &h);
            setResizable(created_ && gui->can_resize(owner.plugin_), false);
            setSize(static_cast<int>(juce::jlimit<uint32_t>(50, 4000, w)), static_cast<int>(juce::jlimit<uint32_t>(50, 4000, h)));
            owner.screen_ = this;
            startTimer(30);
        }
        ~Screen() override {
            stopTimer();
            owner.screen_ = nullptr;
            if (created_) {
                const auto* gui = owner.guiExtension();
                if (shown_) gui->hide(owner.plugin_);
                gui->destroy(owner.plugin_);
            }
        }
        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xff23262d));
            if (!created_) {
                g.setColour(juce::Colours::white);
                g.drawText(juce::String::fromUTF8("Este plugin não abriu a tela dele."), getLocalBounds(), juce::Justification::centred);
            }
        }
        void resized() override {
            if (!attached_ || resizing_) return;
            const auto* gui = owner.guiExtension();
            gui->set_size(owner.plugin_, static_cast<uint32_t>(getWidth()), static_cast<uint32_t>(getHeight()));
        }
        /** Só dá para encaixar o plugin depois que a janela existe de verdade. */
        void timerCallback() override {
            if (attached_ || !created_) return stopTimer();
            auto* peer = getPeer();
            if (peer == nullptr || peer->getNativeHandle() == nullptr) return;
            clap_window_t window{};
            window.api = api();
#if JUCE_WINDOWS
            window.win32 = peer->getNativeHandle();
#else
            window.x11 = reinterpret_cast<clap_xwnd>(peer->getNativeHandle());
#endif
            const auto* gui = owner.guiExtension();
            if (!gui->set_parent(owner.plugin_, &window)) {
                created_ = false;
                repaint();
                return stopTimer();
            }
            attached_ = true;
            shown_ = gui->show(owner.plugin_);
            stopTimer();
        }
        void request(int w, int h) {
            resizing_ = true;
            setSize(w, h);
            resizing_ = false;
        }
        Instance& owner;
        bool created_ = false, attached_ = false, shown_ = false, resizing_ = false;
    };

    /** Um controle do plugin, visto pelo JUCE com valores de 0 a 1. */
    struct Parameter final : public juce::HostedAudioProcessorParameter {
        Parameter(Instance& o, const clap_param_info_t& info)
            : owner(o), id(info.id), cookie(info.cookie), name(juce::String::fromUTF8(info.name)), low(info.min_value),
              high(info.max_value > info.min_value ? info.max_value : info.min_value + 1), initial(info.default_value),
              stepped((info.flags & CLAP_PARAM_IS_STEPPED) != 0) {
            value = static_cast<float>((initial - low) / (high - low));
        }
        double plain() const {
            const double v = low + static_cast<double>(value.load()) * (high - low);
            return stepped ? std::round(v) : v;
        }
        void readBack() {
            double now = 0;
            const auto* ext = static_cast<const clap_plugin_params_t*>(owner.plugin_->get_extension(owner.plugin_, CLAP_EXT_PARAMS));
            if (ext != nullptr && ext->get_value(owner.plugin_, id, &now)) value = static_cast<float>((now - low) / (high - low));
        }
        float getValue() const override { return value.load(); }
        void setValue(float v) override {
            value = v;
            dirty = true;
        }
        float getDefaultValue() const override { return static_cast<float>((initial - low) / (high - low)); }
        juce::String getName(int length) const override { return name.substring(0, length); }
        juce::String getLabel() const override { return {}; }
        juce::String getParameterID() const override { return juce::String(static_cast<juce::int64>(id)); }
        juce::String getText(float v, int) const override {
            const auto* ext = static_cast<const clap_plugin_params_t*>(owner.plugin_->get_extension(owner.plugin_, CLAP_EXT_PARAMS));
            char text[128] = {};
            const double at = low + static_cast<double>(v) * (high - low);
            if (ext != nullptr && ext->value_to_text(owner.plugin_, id, at, text, sizeof(text))) return juce::String::fromUTF8(text);
            return juce::String(at, 2);
        }
        float getValueForText(const juce::String& text) const override {
            return static_cast<float>(juce::jlimit(0.0, 1.0, (text.getDoubleValue() - low) / (high - low)));
        }
        Instance& owner;
        const clap_id id;
        void* const cookie;
        const juce::String name;
        const double low, high, initial;
        const bool stepped;
        std::atomic<float> value{0};
        std::atomic<bool> dirty{false};
    };
    struct Ports {
        std::vector<clap_audio_buffer_t> buffers;
        std::vector<std::vector<float>> data;
        std::vector<float*> pointers;
    };
    union Event {
        clap_event_header_t header;
        clap_event_note_t note;
        clap_event_midi_t midi;
        clap_event_param_value_t param;
    };

    Instance(std::shared_ptr<Module> module, const juce::PluginDescription& d)
        : AudioPluginInstance(BusesProperties()
                                  .withInput("Input", juce::AudioChannelSet::stereo(), true)
                                  .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          module_(std::move(module)), description_(d) {
        host_.clap_version = CLAP_VERSION;
        host_.host_data = this;
        host_.name = "Zest Studio";
        host_.vendor = "Zest Studio";
        host_.url = "https://github.com/Battestin/zest-studio";
        host_.version = "1";
        host_.get_extension = [](const clap_host_t*, const char* name) -> const void* {
            static const clap_host_gui_t gui{
                [](const clap_host_t*) {},
                [](const clap_host_t* h, uint32_t w, uint32_t hh) {
                    auto* self = static_cast<Instance*>(h->host_data);
                    if (self->screen_ == nullptr) return false;
                    self->screen_->request(static_cast<int>(w), static_cast<int>(hh));
                    return true;
                },
                [](const clap_host_t*) { return true; }, [](const clap_host_t*) { return true; }, [](const clap_host_t*, bool) {}};
            static const clap_host_timer_support_t timers{
                [](const clap_host_t* h, uint32_t period, clap_id* id) {
                    auto* self = static_cast<Instance*>(h->host_data);
                    *id = ++self->lastTimer_;
                    auto timer = std::make_unique<PluginTimer>(*self, *id);
                    timer->startTimer(static_cast<int>(juce::jmax<uint32_t>(10, period)));
                    self->timers_.push_back(std::move(timer));
                    return true;
                },
                [](const clap_host_t* h, clap_id id) {
                    auto* self = static_cast<Instance*>(h->host_data);
                    self->timers_.erase(std::remove_if(self->timers_.begin(), self->timers_.end(),
                                                       [id](const auto& t) { return t->id == id; }),
                                        self->timers_.end());
                    return true;
                }};
            if (juce::String(name) == CLAP_EXT_GUI) return &gui;
            if (juce::String(name) == CLAP_EXT_TIMER_SUPPORT) return &timers;
            return nullptr;
        };
        host_.request_restart = [](const clap_host_t*) {};
        host_.request_process = [](const clap_host_t*) {};
        host_.request_callback = [](const clap_host_t* h) { static_cast<Instance*>(h->host_data)->triggerAsyncUpdate(); };
    }
    void handleAsyncUpdate() override {
        if (plugin_ != nullptr) plugin_->on_main_thread(plugin_);
    }
    static clap_event_header_t header(size_t size, uint32_t time, uint16_t type) {
        return {static_cast<uint32_t>(size), time, CLAP_CORE_EVENT_SPACE_ID, type, 0};
    }
    void readParameters() {
        const auto* ext = static_cast<const clap_plugin_params_t*>(plugin_->get_extension(plugin_, CLAP_EXT_PARAMS));
        if (ext == nullptr) return;
        for (uint32_t i = 0; i < juce::jmin<uint32_t>(512, ext->count(plugin_)); ++i) {
            clap_param_info_t info{};
            if (!ext->get_info(plugin_, i, &info) || (info.flags & CLAP_PARAM_IS_HIDDEN) != 0) continue;
            auto parameter = std::make_unique<Parameter>(*this, info);
            parameters_.push_back(parameter.get());
            parameter->readBack();
            addHostedParameter(std::move(parameter));
        }
    }

    std::shared_ptr<Module> module_; // declarado antes: sai depois do plugin
    juce::PluginDescription description_;
    clap_host_t host_{};
    const clap_plugin_t* plugin_ = nullptr;
    std::vector<Parameter*> parameters_;
    std::vector<std::unique_ptr<PluginTimer>> timers_;
    clap_id lastTimer_ = 0;
    Screen* screen_ = nullptr;
    Ports inputs_, outputs_;
    std::array<Event, 1024> events_{};
    size_t count_ = 0;
    int block_ = 0;
    bool active_ = false, processing_ = false, fresh_ = false;
};

} // namespace clapfmt
#endif
