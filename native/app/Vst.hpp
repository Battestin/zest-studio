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
    /** O plugin que está tocando naquele slot, para abrir a janela dele. */
    std::shared_ptr<juce::AudioPluginInstance> instanceOf(int slotId);
    /**
     * Copia para o projeto os ajustes feitos dentro de cada plugin. Chame antes de salvar.
     * Devolve true se algum mudou.
     */
    bool captureState(Project& project);
    const juce::String& lastError() const { return error_; }

private:
    juce::File listFile() const { return folder_.getChildFile("plugins.xml"); }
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
