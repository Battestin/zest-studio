// Mantém o mixer do motor igual ao do projeto, enviando só o que mudou.
#pragma once
#include <functional>
#include "Project.hpp"

/** Abre um plugin VST3. Definido pelo app; vazio nos programas que não carregam plugins. */
inline std::function<std::unique_ptr<zest::Effect>(const PluginSlot&)> makeExternalPlugin;

/** O mesmo para os instrumentos VST3 dos canais. */
inline std::function<std::unique_ptr<zest::Generator>(const ChannelData&)> makeExternalInstrument;

/** O mesmo para os canais: configuração e áudio do Sampler. */
class ChannelSync {
public:
    void reset() { sent_ = {}; }
    bool sync(const Project& project, zest::Engine& engine);

private:
    struct Sent {
        int id = 0; // 0 = o motor não tem canal nesse índice
        std::shared_ptr<const zest::SampleData> sample;
        juce::String plugin; // o instrumento VST3 que o motor tem nesse canal
    };
    std::array<Sent, zest::kMaxChannels> sent_;
};

class MixerSync {
public:
    /** Esquece o que foi enviado: use quando o motor for recriado. */
    void reset() {
        inserts_ = {};
        routing_ = {};
    }
    /** Envia as diferenças. Devolve false se a fila do motor encheu; chame de novo depois. */
    bool sync(const Project& project, zest::Engine& engine);

    int effectsSent() const { return effectsSent_; } // efeitos criados ou removidos
    int paramsSent() const { return paramsSent_; }

private:
    // espelho do que o motor tem agora (começa igual a um motor recém-criado)
    struct Slot {
        int id = 0; // 0 = vazio
        bool on = true;
        float mix = 1;
        std::array<float, zest::kMaxParams> params{};
        std::shared_ptr<const zest::SampleData> impulse; // trocar o ambiente recria o reverb
    };
    struct Insert {
        float volume = 1, pan = 0, low = 0, mid = 0, high = 0;
        std::array<Slot, zest::kSlots> slots;
        std::array<float, zest::kSends> sends{};
        bool muted = false, invert = false, swap = false;
        float separation = 0;
    };
    bool syncSlots(int index, const MixerInsert& wanted, zest::Engine& engine);

    std::array<Insert, zest::kInserts> inserts_;
    zest::Routing routing_;
    int effectsSent_ = 0, paramsSent_ = 0;
};
