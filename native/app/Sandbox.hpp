// Plugin isolado: ele roda em outro processo (o próprio app, aberto com --plugin-host). Se o plugin
// travar ou fechar, o app continua e o som passa direto por ele. Os dois lados conversam por um
// arquivo mapeado na memória. Incluído só por Vst.cpp.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cstring>
#include <thread>

namespace sandbox {

constexpr int kRoom = 1024, kMidiRoom = 2048, kStateRoom = 4 * 1024 * 1024;
enum Command { Process = 1, Prepare, GetState, SetState, ShowWindow };

struct Shared {
    std::atomic<std::uint32_t> request, reply, ready /* 1 abriu, 2 falhou */, quit, heartbeat;
    int command, frames, midiBytes, stateBytes, latency, fresh; // fresh: recomeçar do zero antes desta fatia
    double rate;
    float left[kRoom], right[kRoom];
    unsigned char midi[kMidiRoom];
    char state[kStateRoom];
};
static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "atômicos entre processos");

/** O lado do app: parece um plugin comum, mas só repassa tudo para o outro processo. */
class Instance final : public juce::AudioPluginInstance, private juce::HighResolutionTimer {
public:
    static std::unique_ptr<Instance> create(const juce::PluginDescription& d) {
        std::unique_ptr<Instance> out(new Instance(d));
        return out->start() ? std::move(out) : nullptr;
    }
    ~Instance() override {
        stopTimer();
        if (shared_ != nullptr) shared_->quit = 1;
        if (!child_.waitForProcessToFinish(1500)) child_.kill();
        map_.reset();
        file_.deleteFile();
        file_.withFileExtension("xml").deleteFile();
    }

    bool dead() const { return dead_; }
    void killForTest() { child_.kill(); }

    const juce::String getName() const override { return description_.name; }
    void fillInPluginDescription(juce::PluginDescription& d) const override { d = description_; }
    void prepareToPlay(double rate, int) override {
        const juce::SpinLock::ScopedLockType lock(lock_);
        if (!idle(3000)) return;
        shared_->rate = rate;
        if (call(Prepare, 5000)) setLatencySamples(shared_->latency);
    }
    void releaseResources() override {}

    void reset() override { fresh_ = true; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        const int frames = juce::jmin(audio.getNumSamples(), kRoom);
        bool done = false;
        const juce::SpinLock::ScopedTryLockType lock(lock_);
        if (lock.isLocked() && !dead_ && audio.getNumChannels() >= 2 && idle(0)) {
            shared_->frames = frames;
            std::memcpy(shared_->left, audio.getReadPointer(0), sizeof(float) * static_cast<size_t>(frames));
            std::memcpy(shared_->right, audio.getReadPointer(1), sizeof(float) * static_cast<size_t>(frames));
            int used = 0;
            for (const auto m : midi) { // cada mensagem: posição (2 bytes), tamanho (1) e os bytes
                if (m.numBytes > 3 || used + 3 + m.numBytes > kMidiRoom) continue;
                shared_->midi[used++] = static_cast<unsigned char>(m.samplePosition & 255);
                shared_->midi[used++] = static_cast<unsigned char>((m.samplePosition >> 8) & 255);
                shared_->midi[used++] = static_cast<unsigned char>(m.numBytes);
                std::memcpy(shared_->midi + used, m.data, static_cast<size_t>(m.numBytes));
                used += m.numBytes;
            }
            shared_->midiBytes = used;
            shared_->fresh = std::exchange(fresh_, false) ? 1 : 0;
            if (call(Process, 40)) {
                std::memcpy(audio.getWritePointer(0), shared_->left, sizeof(float) * static_cast<size_t>(frames));
                std::memcpy(audio.getWritePointer(1), shared_->right, sizeof(float) * static_cast<size_t>(frames));
                done = true;
            }
        }
        midi.clear();
        // sem resposta: um efeito deixa o som passar; um instrumento fica em silêncio
        if (!done && description_.isInstrument) audio.clear();
    }

    void getStateInformation(juce::MemoryBlock& state) override {
        const juce::SpinLock::ScopedLockType lock(lock_);
        if (idle(1000) && call(GetState, 3000) && shared_->stateBytes > 0 && shared_->stateBytes <= kStateRoom)
            state.replaceAll(shared_->state, static_cast<size_t>(shared_->stateBytes));
        else
            state = lastState_; // o plugin caiu: não perde os ajustes que já tinha
        lastState_ = state;
    }
    void setStateInformation(const void* data, int size) override {
        if (size <= 0 || size > kStateRoom) return;
        const juce::SpinLock::ScopedLockType lock(lock_);
        lastState_.replaceAll(data, static_cast<size_t>(size));
        if (!idle(1000)) return;
        std::memcpy(shared_->state, data, static_cast<size_t>(size));
        shared_->stateBytes = size;
        call(SetState, 3000);
    }
    void showWindow() {
        const juce::SpinLock::ScopedLockType lock(lock_);
        if (idle(500)) call(ShowWindow, 1000);
    }

    juce::AudioProcessorEditor* createEditor() override { return new Panel(*this); }
    bool hasEditor() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

private:
    /** A janela no app: o plugin desenha a dele no outro processo. */
    struct Panel final : public juce::AudioProcessorEditor {
        explicit Panel(Instance& i) : juce::AudioProcessorEditor(i), owner(i) {
            open.setButtonText("Abrir a janela do plugin");
            open.onClick = [this] { owner.showWindow(); };
            addAndMakeVisible(open);
            setSize(340, 90);
        }
        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xff23262d));
            g.setColour(juce::Colours::white);
            g.drawText(owner.dead() ? juce::String("O plugin parou de responder. Reabra o projeto.")
                                    : juce::String("Este plugin roda isolado do app."),
                       getLocalBounds().removeFromTop(40), juce::Justification::centred);
        }
        void resized() override { open.setBounds(getLocalBounds().withTrimmedTop(44).reduced(60, 6)); }
        Instance& owner;
        juce::TextButton open;
    };

    explicit Instance(const juce::PluginDescription& d)
        : AudioPluginInstance(BusesProperties()
                                  .withInput("Input", juce::AudioChannelSet::stereo(), true)
                                  .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          description_(d) {}

    bool start() {
        file_ = juce::File::createTempFile("zestplugin");
        {
            juce::FileOutputStream out(file_);
            if (!out.openedOk() || !out.writeRepeatedByte(0, sizeof(Shared))) return false;
        }
        const auto xml = description_.createXml();
        if (xml == nullptr || !xml->writeTo(file_.withFileExtension("xml"))) return false;
        map_ = std::make_unique<juce::MemoryMappedFile>(file_, juce::MemoryMappedFile::readWrite, false);
        if (map_->getData() == nullptr || map_->getSize() < sizeof(Shared)) return false;
        shared_ = static_cast<Shared*>(map_->getData());
        const auto self = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();
        if (!child_.start(juce::StringArray{self, "--plugin-host", file_.getFullPathName()}, 0)) return false;
        startTimer(500);
        const auto limit = juce::Time::getMillisecondCounter() + 15000;
        while (shared_->ready == 0 && juce::Time::getMillisecondCounter() < limit && child_.isRunning()) juce::Thread::sleep(5);
        return shared_->ready == 1;
    }
    void hiResTimerCallback() override { ++shared_->heartbeat; } // sem isto o filho se fecha sozinho

    /** O pedido anterior já foi respondido? Espera até `ms`. */
    bool idle(int ms) {
        if (dead_ || shared_ == nullptr) return false;
        const auto limit = juce::Time::getMillisecondCounterHiRes() + ms;
        while (shared_->reply.load(std::memory_order_acquire) != sent_) {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (now >= limit) {
                // atrasado há muito tempo ou processo morto: desiste dele
                if (now - sentAt_ > 3000 || !child_.isRunning()) dead_ = true;
                return false;
            }
            std::this_thread::yield();
        }
        return true;
    }
    bool call(Command command, int ms) {
        shared_->command = command;
        sentAt_ = juce::Time::getMillisecondCounterHiRes();
        shared_->request.store(++sent_, std::memory_order_release);
        return idle(ms);
    }

    juce::PluginDescription description_;
    juce::File file_;
    std::unique_ptr<juce::MemoryMappedFile> map_;
    Shared* shared_ = nullptr;
    juce::ChildProcess child_;
    juce::SpinLock lock_;
    std::uint32_t sent_ = 0;
    double sentAt_ = 0;
    std::atomic<bool> dead_{false};
    bool fresh_ = false;
    juce::MemoryBlock lastState_;
};

/** O lado do outro processo: abre o plugin e atende os pedidos numa thread própria. */
class Host final : private juce::Thread {
public:
    using Open = std::function<std::shared_ptr<juce::AudioPluginInstance>(const juce::PluginDescription&)>;
    using Show = std::function<std::shared_ptr<void>(std::shared_ptr<juce::AudioPluginInstance>)>;

    Host(const juce::File& file, const Open& open, Show show) : juce::Thread("plugin"), show_(std::move(show)) {
        map_ = std::make_unique<juce::MemoryMappedFile>(file, juce::MemoryMappedFile::readWrite, false);
        if (map_->getData() == nullptr || map_->getSize() < sizeof(Shared)) return;
        shared_ = static_cast<Shared*>(map_->getData());
        juce::PluginDescription description;
        if (const auto xml = juce::parseXML(file.withFileExtension("xml")); xml != nullptr && description.loadFromXml(*xml))
            plugin_ = open(description);
        if (plugin_ == nullptr) {
            shared_->ready = 2;
            return;
        }
        plugin_->enableAllBuses();
        shared_->ready = 1;
        startThread(juce::Thread::Priority::highest);
    }
    ~Host() override { stopThread(2000); }
    bool ok() const { return plugin_ != nullptr; }

private:
    /** O que não pode rodar na thread do áudio vai para a thread das mensagens. */
    void onMessageThread(std::function<void()> work) {
        auto done = std::make_shared<juce::WaitableEvent>();
        juce::MessageManager::callAsync([work = std::move(work), done] {
            work();
            done->signal();
        });
        while (!done->wait(20))
            if (threadShouldExit()) return;
    }

    void run() override {
        std::uint32_t served = 0, beat = 0;
        double lastWork = 0, lastBeat = juce::Time::getMillisecondCounterHiRes();
        juce::MidiBuffer midi;
        midi.ensureSize(4096);
        while (!threadShouldExit() && shared_->quit == 0) {
            const auto request = shared_->request.load(std::memory_order_acquire);
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (request != served) {
                served = request;
                handle(midi);
                shared_->reply.store(request, std::memory_order_release);
                lastWork = now;
                continue;
            }
            if (shared_->heartbeat != beat) {
                beat = shared_->heartbeat;
                lastBeat = now;
            } else if (now - lastBeat > 10000) {
                break; // o app sumiu
            }
            // tocando, fica acordado para responder na hora; parado, descansa
            if (now - lastWork < 100) std::this_thread::yield();
            else juce::Thread::sleep(1);
        }
        juce::MessageManager::callAsync([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    }

    void handle(juce::MidiBuffer& midi) {
        switch (shared_->command) {
            case Process: {
                const int frames = juce::jlimit(0, kRoom, shared_->frames);
                buffer_.setSize(buffer_.getNumChannels(), frames, false, false, true);
                if (buffer_.getNumChannels() < 2) return;
                buffer_.clear();
                buffer_.copyFrom(0, 0, shared_->left, frames);
                buffer_.copyFrom(1, 0, shared_->right, frames);
                midi.clear();
                for (int at = 0; at + 3 <= juce::jmin(shared_->midiBytes, kMidiRoom);) {
                    const int position = shared_->midi[at] | shared_->midi[at + 1] << 8, size = shared_->midi[at + 2];
                    at += 3;
                    if (size < 1 || size > 3 || at + size > kMidiRoom) break;
                    midi.addEvent(shared_->midi + at, size, position);
                    at += size;
                }
                if (shared_->fresh != 0) plugin_->reset();
                plugin_->processBlock(buffer_, midi);
                const int second = plugin_->getTotalNumOutputChannels() > 1 ? 1 : 0;
                std::memcpy(shared_->left, buffer_.getReadPointer(0), sizeof(float) * static_cast<size_t>(frames));
                std::memcpy(shared_->right, buffer_.getReadPointer(second), sizeof(float) * static_cast<size_t>(frames));
                break;
            }
            case Prepare:
                onMessageThread([this] {
                    plugin_->setRateAndBufferSizeDetails(shared_->rate, kRoom);
                    plugin_->prepareToPlay(shared_->rate, kRoom);
                    buffer_.setSize(juce::jlimit(2, 32, juce::jmax(plugin_->getTotalNumInputChannels(),
                                                                   plugin_->getTotalNumOutputChannels())),
                                    kRoom);
                    shared_->latency = plugin_->getLatencySamples();
                });
                break;
            case GetState:
                onMessageThread([this] {
                    juce::MemoryBlock state;
                    plugin_->getStateInformation(state);
                    const bool fits = state.getSize() <= static_cast<size_t>(kStateRoom);
                    if (fits) std::memcpy(shared_->state, state.getData(), state.getSize());
                    shared_->stateBytes = fits ? static_cast<int>(state.getSize()) : 0;
                });
                break;
            case SetState:
                onMessageThread([this] {
                    plugin_->setStateInformation(shared_->state, juce::jlimit(0, kStateRoom, shared_->stateBytes));
                });
                break;
            case ShowWindow:
                juce::MessageManager::callAsync([this] { window_ = show_(plugin_); });
                break;
            default: break;
        }
    }

    Show show_;
    std::unique_ptr<juce::MemoryMappedFile> map_;
    Shared* shared_ = nullptr;
    std::shared_ptr<juce::AudioPluginInstance> plugin_;
    std::shared_ptr<void> window_;
    juce::AudioBuffer<float> buffer_{2, kRoom};
};

} // namespace sandbox
