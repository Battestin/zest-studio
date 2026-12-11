// Plugins VST3 de outras empresas. O motor continua sem saber o que é JUCE: cada plugin
// entra no mixer embrulhado num zest::Effect.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include "Project.hpp"

class PluginLibrary {
public:
    /** `folder` guarda a lista encontrada, para não procurar de novo a cada abertura. */
    explicit PluginLibrary(juce::File folder);

    /**
     * Procura plugins nas pastas padrão do sistema (ou em `where`). Um plugin que derrubar
     * o app durante a busca é pulado da próxima vez. Devolve quantos há na lista.
     */
    int scan(const juce::FileSearchPath* where = nullptr);
    juce::StringArray names() const;
    /** Um slot do mixer com o plugin de número `index` da lista. */
    PluginSlot slotFor(int index) const;

    /** Abre o plugin do slot. nullptr se ele não está instalado; o motivo fica em lastError(). */
    std::unique_ptr<zest::Effect> create(const PluginSlot& slot);
    /** Os instrumentos da lista (names() só traz os efeitos). */
    juce::StringArray instrumentNames() const;
    /** Faz do canal um tocador do instrumento de número `index`. */
    void fillChannel(ChannelData& channel, int index) const;
    /** Abre o instrumento do canal, como create(). */
    std::unique_ptr<zest::Generator> createInstrument(const ChannelData& channel);
    /** Chave de um canal em instanceOf(): negativa, para não colidir com a dos slots do mixer. */
    static int channelKey(const ChannelData& channel) { return -channel.id; }
    /** O plugin que está tocando naquele slot, para abrir a janela dele. */
    std::shared_ptr<juce::AudioPluginInstance> instanceOf(int slotId);
    /**
     * Copia para o projeto os ajustes feitos dentro de cada plugin. Chame antes de salvar.
     * Devolve true se algum mudou.
     */
    bool captureState(Project& project);
    const juce::String& lastError() const { return error_; }
    /** Rodar cada plugin num processo separado (vale para os abertos daqui em diante). */
    bool isolated() const { return folder_.getChildFile("isolar-plugins").existsAsFile(); }
    void setIsolated(bool on) {
        folder_.createDirectory();
        if (on) folder_.getChildFile("isolar-plugins").create();
        else folder_.getChildFile("isolar-plugins").deleteFile();
    }
    /** O plugin isolado daquele slot parou? Só para os testes. */
    bool killIsolatedForTest(int slotId);

private:
    juce::File listFile() const { return folder_.getChildFile("plugins.xml"); }
    juce::StringArray namesOf(bool instruments) const;
    juce::String descriptionOf(bool instruments, int index, juce::String& name) const;
    std::shared_ptr<juce::AudioPluginInstance> open(const juce::String& plugin, const juce::String& name,
                                                    const juce::String& state, int key);
    juce::File folder_;
    juce::VST3PluginFormat format_;
    juce::KnownPluginList list_;
    std::map<int, std::vector<std::weak_ptr<juce::AudioPluginInstance>>> live_;
    juce::String error_;
};

/** A janela de um plugin. Ela segura o plugin vivo enquanto estiver aberta. */
class PluginWindow final : public juce::DocumentWindow {
public:
    PluginWindow(std::shared_ptr<juce::AudioPluginInstance> instance, int slotId);
    ~PluginWindow() override;
    void closeButtonPressed() override;
    const int slotId;
    std::function<void()> onClose;

private:
    std::shared_ptr<juce::AudioPluginInstance> instance_;
};

/** O outro lado do plugin isolado: roda quando o app é aberto com --plugin-host <arquivo>. */
std::shared_ptr<void> startPluginHost(const juce::File& file);
