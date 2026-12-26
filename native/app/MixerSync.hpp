// Mantém o mixer do motor igual ao do projeto, enviando só o que mudou.
#pragma once
#include <functional>
#include "Project.hpp"

/** Ligado enquanto os plugins de uma exportação são abertos: são cópias, fora das que estão tocando. */
struct OfflinePlugins {
    static inline bool active = false, best = false;
    explicit OfflinePlugins(bool atBest) { active = true, best = atBest; }
    ~OfflinePlugins() { active = best = false; }
};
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
    void reset() { *this = {}; }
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
        std::array<float, 3> level{1, 0, 0}; // volume, panorama e separação
        zest::EqCurve eq = zest::flatEq();
        std::vector<Slot> slots; // vazio enquanto o canal não teve efeitos
        bool muted = false, invert = false, swap = false, effectsOn = true, heard = false, deviceWaits = true;
        int delay = 0, device = -1;
        zest::LatencyBypass bypass = zest::LatencyBypass::Never;
        std::array<int, 2> input{-1, -1};
    };
    bool syncInsert(int index, const MixerInsert& wanted, zest::Engine& engine);
    bool syncSlots(int index, const MixerInsert& wanted, zest::Engine& engine);
    bool create(int index, int place, const PluginSlot& plugin, zest::Engine& engine);
    bool syncRouting(const Project& project, zest::Engine& engine);

    static std::vector<Insert> fresh() {
        std::vector<Insert> all(zest::kStrips);
        all[0].device = 0; // o Master sai no primeiro par
        return all;
    }

    std::vector<Insert> inserts_ = fresh();
    zest::Routing routing_;
    int current_ = -1;
    bool automaticDelay_ = true, lateAutomation_ = true, flatPan_ = false;
    int effectsSent_ = 0, paramsSent_ = 0;
};
