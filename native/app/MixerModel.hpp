// Um canal do mixer como o projeto o guarda: efeitos, equalizador, ligações, entrada, saída e aparência.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "zest/engine.hpp"
#include <optional>

constexpr int kFirstStrips = 16;           // inserts de um projeto novo
constexpr int kFirstPlaces = 10;           // lugares de efeito que um canal novo mostra
constexpr float kMaxVolume = zest::kMaxRoute; // o ganho de um botão de volume no fim: 125%
constexpr float kMaxVolumeKnob = 1.25f;    // e a posição dele

/** Um efeito na cadeia de um insert. `id` identifica o efeito para ele não ser recriado à toa; 0: um lugar vazio. */
struct PluginSlot {
    int id = 0;
    zest::EffectType type = zest::EffectType::Reverb;
    bool on = true;
    bool locked = false; // o solo de outro efeito não mexe neste
    std::array<float, zest::kMaxParams> params{};
    int sidechain = -1; // insert que comanda o compressor, ou -1
    float mix = 1;      // quanto do efeito se ouve
    // só para plugins VST3: como achá-lo, o nome e os ajustes feitos dentro dele
    juce::String plugin, pluginName, pluginState;
    // só para o reverb por convolução: a resposta do ambiente (vazio = a sala embutida)
    std::shared_ptr<const zest::SampleData> impulse;
    juce::String impulseName;
    juce::String name;       // o que a pessoa deu; vazio: o do efeito
    juce::uint32 colour = 0; // 0: a padrão
    juce::String preset;     // o último modelo escolhido
    bool empty() const { return id == 0; }
};
/** Um plugin novo, com os valores padrão. */
PluginSlot makeSlot(zest::EffectType type);
/** Outro efeito igual a este, com um id só dele. */
PluginSlot copyOf(const PluginSlot& slot);
/** O nome que aparece na lista: o que a pessoa deu, o do plugin ou o do efeito. */
juce::String slotName(const PluginSlot& slot);

/** Um canal do mixer. */
struct MixerInsert {
    enum class Dock { Middle, Left, Right };
    enum class Listen { Off, Armed, On }; // quando o que a placa capta passa pelo mixer

    juce::String name; // vazio: o padrão (Project::insertName)
    float volume = 1, pan = 0;
    bool muted = false;
    bool locked = false; // o mudo e o solo dos outros não mexem neste
    zest::EqCurve eq = zest::flatEq();
    std::vector<PluginSlot> slots; // até o último lugar usado, com os vazios no meio; no máximo zest::kSlots
    int places = kFirstPlaces;     // quantos lugares o mixer mostra
    bool effectsOn = true;
    std::vector<zest::Route> routes{zest::Route{}}; // um por destino; o Master e o Atual não mandam para ninguém
    bool invert = false, swap = false;              // fase invertida, lados trocados
    float separation = 0;                           // -1 mais aberto, 1 mono

    double delay = 0; // atraso manual, em segundos; negativo adianta
    zest::LatencyBypass bypass = zest::LatencyBypass::Never;
    std::array<int, 2> input{-1, -1}; // os canais da placa que ele ouve; iguais: um som mono; -1: nenhum
    zest::Pickup pickup = zest::Pickup::Eq; // de que ponto a gravação é tirada
    Listen listen = Listen::Armed;
    double inputDelay = 0;  // o quanto a gravação é adiantada, além do atraso da placa, em segundos
    bool placeTakes = true; // a gravação vai para o lugar em que foi tocada, descontados os atrasos
    int device = -1;        // o par de saídas da placa, ou -1; o Master usa o 0
    bool deviceWaits = true; // essa saída espera pelos plugins que atrasam os outros canais
    bool armed = false;     // não é salvo: abrir um projeto não pode ligar o microfone

    juce::uint32 colour = 0; // 0: a padrão
    juce::String icon;
    Dock dock = Dock::Middle;
    bool divider = false; // uma linha de separação antes dele
    bool silent = false;  // só durante a exportação de um stem; não é salvo

    /** O efeito com aquele id, ou nulo. */
    PluginSlot* slot(int id);
    const PluginSlot* slot(int id) const { return const_cast<MixerInsert*>(this)->slot(id); }
    /** O lugar do efeito com aquele id, ou -1. */
    int placeOf(int id) const;
    /** Há algum efeito? */
    bool hasEffects() const;
    /** O primeiro lugar vazio, ou -1 se não há mais nenhum. */
    int freePlace() const;
    /** Põe um efeito num lugar (no lugar do que estiver lá). */
    void put(int place, PluginSlot effect);
    void clear(int place);
    /** Põe no primeiro lugar vazio; falso se não cabe. */
    bool add(PluginSlot effect);
    zest::Route* routeTo(int insert);
    const zest::Route* routeTo(int insert) const { return const_cast<MixerInsert*>(this)->routeTo(insert); }
    void unroute(int insert);
    bool hasInput() const { return input[0] >= 0 || input[1] >= 0; }
    /** O que a placa capta deve passar pelo mixer agora? */
    bool hears() const { return hasInput() && (listen == Listen::On || (listen == Listen::Armed && armed)); }
};

/** Um canal igual a este; os efeitos ganham ids novos. */
MixerInsert copyOf(const MixerInsert& insert);

// ---- os controles que automações e controladores mexem ----
// Um valor aqui é a posição do botão: 0 a 1,25 nos volumes, 0 a 1 na frequência do equalizador, dB nos ganhos.

/** Entre quais posições anda um controle do canal (zest::StripControl). Falso se ele não existe. */
bool stripRange(int control, float& low, float& high);
std::optional<float> stripValue(const MixerInsert& insert, int control);
bool setStripValue(MixerInsert& insert, int control, float value);
/** O que a posição quer dizer para o motor. */
zest::Scale stripScale(int control);
/** O mesmo para um efeito: os parâmetros dele e os botões do lugar (zest::SlotControl). */
bool slotRange(const PluginSlot& slot, int control, float& low, float& high);
std::optional<float> slotValue(const PluginSlot& slot, int control);
bool setSlotValue(PluginSlot& slot, int control, float value);

// ---- o arquivo ----

/** Um canal inteiro, como vai no arquivo. */
juce::var insertState(const MixerInsert& insert);
/** O inverso, para qualquer versão do projeto. Devolve quantos efeitos ficaram de fora por serem desconhecidos. */
int readInsert(const juce::var& state, MixerInsert& insert, int version);
/** Um efeito, como vai no arquivo, e o inverso (vazio se o tipo é desconhecido). */
juce::var effectState(const PluginSlot& slot);
PluginSlot readEffect(const juce::var& state);
/** Só os efeitos, como vão no arquivo. Um desconhecido deixa o lugar vazio e entra na conta devolvida. */
int readSlots(const juce::var& data, std::vector<PluginSlot>& out);
/** O equalizador das versões até a 12, que só tinha os ganhos: as mesmas faixas, com o mesmo som. */
zest::EqCurve olderEq(float low, float mid, float high);
