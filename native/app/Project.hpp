// Modelo do projeto, independente da interface. Mesmo formato da versão web:
// uma lista de canais e uma lista de patterns, cada um com suas notas.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "MixerModel.hpp"
#include "SamplePrep.hpp"
#include "zest/demo.hpp"
#include <atomic>
#include <map>
#include <optional>

/** As cores de canal da versão web. */
constexpr juce::uint32 kChannelColours[8] = {0xffff9f43, 0xff4bd0a0, 0xff5aa9ff, 0xffe86a92,
                                             0xffc28bff, 0xfff4d35e, 0xff5ee0e6, 0xffff6b6b};

/** O que se sabe do arquivo de onde veio um áudio. */
struct SoundFile {
    juce::String path;
    int bits = 0;                          // 0: não veio de um arquivo
    std::vector<float> regions, markers;   // onde começam os trechos marcados nele, em fração do áudio
    float loopStart = 0, loopEnd = 0;      // o loop que já vem marcado
    int root = -1;                         // a nota e o andamento que ele diz ter, na abertura
    float tempo = 0;
};

/** Uma camada não tem som próprio: passa as notas que recebe para outros canais. */
struct Layering {
    enum Mode { All, Random, Sequential, Crossfade }; // todos juntos, um por nota ou uma mistura dos dois mais perto de `fade`
    bool on = false;
    int mode = All;
    float fade = 0; // 0 o primeiro canal, 1 o último
};

struct ChannelData {
    juce::String name;
    zest::Channel config;
    bool muted = false;
    juce::uint32 colour = kChannelColours[0];
    juce::String icon;   // o símbolo escolhido (Symbols.hpp); vazio: nenhum
    juce::String group; // o filtro do channel rack; vazio: sem grupo
    bool zipped = false; // recolhido no channel rack
    bool lockMute = false; // o solo dos outros não liga nem silencia este
    bool clip = false;   // só existe para os clipes de áudio da Playlist
    bool selected = false; // escolhido no channel rack; não é salvo
    int id = 0; // distingue os canais quando um é removido e os índices mudam
    // O áudio é compartilhado: as cópias do desfazer não duplicam o arquivo na memória.
    std::shared_ptr<const zest::SampleData> sample;   // o que toca
    std::shared_ptr<const zest::SampleData> original; // como veio, quando `sample` saiu dele com `prep`; senão, vazio
    ::sample::Preparation prep;
    float preparedFor = 0; // o andamento em que `sample` foi feito
    juce::String sampleName;
    SoundFile file;
    bool keepOnDisk = false;                          // o projeto guarda só o caminho do arquivo
    bool resample = true;                             // converter para a taxa do aparelho de som
    bool useRegions = true, useMarkers = false;       // as marcas do arquivo que o esticar segue
    // só para instrumentos VST3: como achá-lo, o nome e os ajustes feitos dentro dele
    juce::String plugin, pluginName, pluginState;
    // efeitos de nota: mudam o que toca, sem mexer nas notas escritas
    int scaleLock = -1;  // -1 nenhum; 0 a 11 maiores, 12 a 23 menores
    float random = 0;    // 0 a 1: quanto a força de cada nota varia
    int chord = 0;       // índice em kChords; 0 = desligado
    int pitchRange = 2;    // o botão de pitch no máximo, em semitons
    bool mainPitch = true; // segue o pitch geral
    float swingMix = 1;    // quanto do swing geral este canal segue
    bool swingCut = false; // a nota atrasada pelo swing continua terminando no mesmo lugar
    Layering layering;
    std::vector<int> layer; // os canais (pelo `id`) que tocam as notas desta camada
    juce::String receive;   // só toca com este teclado; vazio: com qualquer um quando está selecionado
    juce::String preset;    // o último modelo de som escolhido
    std::map<int, juce::String> keyNames; // o nome que a pessoa deu a uma tecla do piano roll

    bool isLayer() const { return layering.on || !layer.empty(); }
    /** O áudio como veio do arquivo. */
    const std::shared_ptr<const zest::SampleData>& source() const { return original != nullptr ? original : sample; }
};
/** A cor na tela; quem nunca escolheu uma fica no cinza padrão. */
inline juce::uint32 colourOf(const ChannelData& c) { return c.colour == 0 ? 0xff5c676du : c.colour; }

struct ChordType {
    const char* name;
    int notes;
    int intervals[3]; // semitons somados à nota escrita
};
inline constexpr ChordType kChords[] = {{"Sem acorde", 0, {}},          {"Acorde maior", 2, {4, 7}},
                                        {"Acorde menor", 2, {3, 7}},    {"Quinta (power)", 2, {7, 12}},
                                        {"Dobrar uma oitava", 1, {12}}};
constexpr int kChordTypes = 5;

/** Um som que sai de uma nota: em que canal, em que tecla, com quanto da força e quantos semitons fora dela. */
struct Sounding {
    int channel = 0, key = 60;
    float gain = 1, fine = 0;
};

constexpr int kMacros = 4, kFirstMacro = 1000;

/** Um botão ou knob do controlador MIDI (ou uma macro) ligado a um controle do app. */
struct MidiLink {
    // novos valores só no fim: os arquivos guardam o número. Os Older são de até a versão 12 e viram Strip
    enum Target { OlderMaster, ChannelVolume, ChannelPan, Tempo, ChannelParam, OlderVolume, OlderPan,
                  OlderEq, OlderSend, EffectParam, MasterPitch, MasterSwing, Macro, Strip, kTargets };
    int controller = 0; // número do CC, ou kFirstMacro + n quando quem manda é uma macro
    int target = Strip;
    int channel = 0;    // canal do rack, insert do mixer ou, em EffectParam, o id do efeito
    int extra = 0;      // qual controle: o parâmetro, um zest::StripControl ou um zest::SlotControl
    float low = 0, high = 0; // por onde o botão anda, na posição do controle; iguais = a faixa inteira
    bool logarithmic = false;
    bool ofChannel() const { return target == ChannelVolume || target == ChannelPan || target == ChannelParam; }
    /** O mesmo knob na tela, ligado a qualquer botão. */
    bool sameKnob(const MidiLink& o) const {
        const bool global = target == Tempo || target == MasterPitch || target == MasterSwing;
        return target == o.target && (global || (channel == o.channel && extra == o.extra));
    }
};

/** O volume de um canal novo: o botão em 78%, para sobrar um pouco acima. */
constexpr float kChannelVolume = 0.549f;
/** Um canal novo, na cor padrão. */
ChannelData makeChannel(zest::Instrument type);
/** Os ajustes com que um instrumento começa. */
zest::Channel standardConfig(zest::Instrument type);

constexpr int kFileVersion = 13;
/** Um canal inteiro, como vai no arquivo (menos os canais de uma camada, que são do projeto). Nulo se o áudio não pôde ser guardado. */
juce::var channelState(const ChannelData& channel);
/** Uma nota como vai no arquivo. `step`: guarda também que ela é um passo do rack. */
juce::Array<juce::var> noteState(const zest::Note& note, bool step);
/** O inverso, para uma lista de notas; falso se não é uma. Canais que não existem viram o último. */
bool readNotes(const juce::var& data, int channels, std::vector<zest::Note>& out);
/** Troca cada nota que repete pelas notas curtas que ela toca, sem passar de `end`. */
void expandRepeats(std::vector<zest::Note>& notes, float end);
/** O inverso; falso se não é um canal. `cutGroup`: o grupo dos que cortavam a si mesmos até a versão 11. */
bool readChannelState(const juce::var& state, ChannelData& channel, float tempo, int version = kFileVersion, int cutGroup = 0);
juce::String instrumentName(zest::Instrument type);
/** Como o tipo aparece nos arquivos. */
juce::String typeKey(zest::Instrument type);

constexpr double kMaxSampleSeconds = 60;
constexpr double kMaxClipSeconds = 600; // áudio na Playlist e gravações
/** Lê um arquivo de áudio (WAV, AIFF, FLAC, OGG, MP3) para o Sampler ou para a Playlist. */
juce::Result loadSample(const juce::File& file, std::shared_ptr<const zest::SampleData>& out,
                        double maxSeconds = kMaxSampleSeconds, SoundFile* about = nullptr);
/** Troca o som do canal, sem mexer nos ajustes dele. */
void setSound(ChannelData& channel, std::shared_ptr<const zest::SampleData> sound, float tempo);
/** Refaz `sample` a partir do original. Chame quando `prep` ou a taxa do aparelho mudar. */
void prepareSound(ChannelData& channel, float tempo);
/** O áudio foi feito para outro andamento e precisa ser refeito? */
bool outOfTempo(const ChannelData& channel, float tempo);
/** A taxa do aparelho de som; 0 enquanto não há um. */
inline std::atomic<float> deviceRate{0};
/**
 * Junta vários arquivos num sampler só (multisample). A nota de cada um vem do nome ("Piano C4");
 * sem nota no nome, eles vão um por tecla a partir do dó central, na ordem dada.
 */
juce::Result loadMultisample(const juce::Array<juce::File>& files, ChannelData& channel);
/** Duração de um áudio carregado, em segundos. */
inline double secondsOf(const zest::SampleData& s) { return s.rate > 0 ? static_cast<double>(s.left.size()) / s.rate : 0; }

/** Um ponto marcado na régua do Piano roll ou da Playlist: um nome ("Refrão") ou algo que acontece ali. */
struct Marker {
    enum Kind {
        Name, Length, Signature, StartRecording, StopRecording, Key,
        // só na Playlist: onde a música começa; para onde ela volta quando acaba; daqui ao próximo marcador ela repete, pula ou pausa
        Start, Loop, MarkerLoop, MarkerSkip, MarkerPause
    };
    float step = 0;
    juce::String name;
    int kind = Name;
    int a = 0, b = 0; // Signature: numerador e denominador. Key: tônica (0 a 11) e o que realçar (0 padrão, 1 pretas, 2 automático, 3 + escala)
};
inline void sortMarkers(std::vector<Marker>& markers) {
    std::stable_sort(markers.begin(), markers.end(), [](const Marker& a, const Marker& b) { return a.step < b.step; });
}

/** O que os marcadores de gravação mandam entre dois instantes: a posição do último cruzado e se ele liga ou desliga. */
struct RecordCue {
    float step = 0;
    bool on = false;
};
/** O último marcador de gravação depois de `from` e até `to`. */
inline std::optional<RecordCue> recordCue(const std::vector<Marker>& markers, float from, float to) {
    std::optional<RecordCue> cue;
    for (const auto& m : markers)
        if ((m.kind == Marker::StartRecording || m.kind == Marker::StopRecording) && m.step > from && m.step <= to) cue = RecordCue{m.step, m.kind == Marker::StartRecording};
    return cue;
}

struct Pattern {
    juce::String name;
    std::vector<zest::Note> notes;
    juce::uint32 colour = 0; // 0: a cor padrão
    // compasso próprio (0 = o do projeto) e tamanho fixo em passos (0 = até a última nota)
    int numerator = 0, denominator = 4;
    int steps = 0;
    // repetir os canais curtos até o fim do pattern
    enum Loop { NoLoop, LoopSteps, LoopAll, LoopAdvanced };
    int loop = NoLoop;
    // canal e onde a volta dele termina: um número de passos ou um destes. Sem nada aqui, no compasso
    enum LoopPoint { DontLoop = 0, NextStep = -1, NextBeat = -2, NextBar = -3 };
    std::vector<std::pair<int, int>> loops{};
    // modo performance: o que este botão faz de diferente (0 = igual ao geral)
    int padGrid = 0;      // 1 na hora, 2 no tempo, 3 no compasso, 4 a cada 2, 5 a cada 4
    int padFollow = 0;    // 1 repetir, 2 próximo, 3 anterior, 4 sortear, 5 parar
    int padTimes = 0;     // voltas antes da ação
    int padChance = 100;  // chance, em %, de a ação acontecer; senão repete
    bool padLegato = false;
    int padAudio = -1;    // canal cujo áudio toca em loop junto com o pattern
    std::vector<Marker> markers{}; // em ordem
};

/** Um conjunto de patterns que entram juntos no modo performance. */
struct Scene {
    juce::String name;
    std::vector<int> patterns;
};

/** Como um bloco de áudio entra ou sai. */
struct ClipFade {
    double seconds = 0;  // de música
    bool manual = false; // os fades automáticos não mexem nele
    zest::FadeCurve curve = zest::FadeCurve::Smooth;
    float tension = 0;   // -1 a 1: abre logo ou só no fim
    enum Declick { Automatic, Off, On };
    int declick = On;    // sem fade, um instante para não estalar; Automatic: menos onde outro bloco continua o mesmo som
};

/**
 * Um bloco da Playlist: uma janela para um pattern, um áudio ou uma linha de automação. O tamanho de um áudio
 * (`channel` >= 0) vem de `duration`, em segundos, porque ele não muda de velocidade com o BPM.
 */
struct Clip {
    int pattern = 0, track = 0;
    float start = 0, length = 16; // em passos
    int channel = -1;
    float skip = 0;                  // pattern e automação: passos do conteúdo antes do começo do bloco
    double offset = 0, duration = 0; // áudio: segundos do arquivo antes do bloco e dentro dele
    bool muted = false;
    int group = 0; // blocos com o mesmo número andam juntos
    // só áudio
    ClipFade in{}, out{};
    float gain = 1, pan = 0, pitch = 0; // até +36 dB; em semitons
    bool reverse = false;
    float stretch = 1;   // quantas vezes mais longo que o arquivo, sem mudar o tom
    float sourceBpm = 0; // com ele, o bloco acompanha o BPM da música
    std::vector<zest::WarpPoint> warp{};
    int take = 0;       // blocos com o mesmo número são tentativas do mesmo trecho
    int automation = 0; // o `id` da linha de automação; os pontos dela contam a partir do começo do conteúdo
    bool chosen = false; // escolhido na Playlist; só durante o uso, não é salvo
    bool isAudio() const { return channel >= 0; }
    bool isAutomation() const { return automation > 0; }
    bool isPattern() const { return !isAudio() && !isAutomation(); }
};
constexpr size_t kMaxClips = 8192;
constexpr float kShortest = 1 / 24.0f; // o menor bloco: um tique
constexpr float kMaxClipGain = 63.1f;  // +36 dB

/** O que um bloco mostra: um pattern ou um canal pela posição, ou uma linha de automação pelo `id`. */
struct ClipSource {
    enum Kind { Nothing, Pattern, Audio, Automation, Next }; // Next: só numa pista, que vai ficar presa ao próximo que entrar
    int kind = Nothing, index = 0;
    bool operator==(const ClipSource& o) const { return kind == o.kind && index == o.index; }
    bool operator!=(const ClipSource& o) const { return !(*this == o); }
};
inline ClipSource sourceOf(const Clip& c) {
    if (c.isAudio()) return {ClipSource::Audio, c.channel};
    return c.isAutomation() ? ClipSource{ClipSource::Automation, c.automation} : ClipSource{ClipSource::Pattern, c.pattern};
}

/**
 * Uma linha de automação: qual controle e como ele muda. `slot` é o id do efeito, 0 para o insert (aí `param` é
 * um zest::StripControl) ou kInstrumentSlot para um instrumento (`insert` é o canal e `param`, 0 = volume,
 * 1 = pan, 2+ = controles).
 */
struct AutomationLane {
    int insert = 0, slot = 0, param = 0;
    std::vector<zest::AutomationPoint> points; // o volume, pela posição do botão; o resto, no valor do controle
    int id = 0; // só precisa de um quando a linha vira bloco na Playlist
    juce::String name{};     // vazio: o do controle
    juce::uint32 colour = 0; // 0: a padrão
    juce::String icon{};     // o símbolo escolhido; vazio: nenhum
    // um modulador (LFO ou seguidor de volume) no lugar dos pontos
    zest::Modulator modulator = zest::Modulator::None;
    float period = 16, low = 0, high = 1;
    int source = 0;
    struct Control {
        int insert = 0, slot = 0, param = 0;
    };
    std::vector<Control> others{}; // mais controles que andam junto, cada um na faixa dele (no máximo kMaxOthers)
    Control control() const { return {insert, slot, param}; }
    void aimAt(const Control& c) { insert = c.insert, slot = c.slot, param = c.param; }
};
constexpr size_t kMaxLanes = 512, kMaxOthers = 64;
constexpr int kInstrumentSlot = -1, kNoSlot = -2; // kNoSlot: ainda não move nada, e os pontos vão de 0 a 1

/** Uma pista da Playlist. */
struct TrackInfo {
    juce::String name;
    juce::uint32 colour = 0; // 0: sem cor
    bool grouped = false;    // faz parte do grupo da pista de cima
    bool collapsed = false;  // as pistas do grupo dela ficam recolhidas
    bool lockMute = false;   // o solo das outras não silencia esta
    float size = 1;          // altura em relação às outras
    float height = 0;        // altura fixa, em pixels; 0: acompanha as outras
    ClipSource content{};    // presa a um conteúdo: só ele entra aqui
    enum Mode { Free, Audio, Instrument };
    int mode = Free, target = 0; // Audio: o insert do mixer; Instrument: o canal. O nome, a cor e o símbolo dos dois andam juntos
    bool ghosts = false;     // as notas dela aparecem, apagadas, no piano roll
    juce::String icon{};     // o símbolo escolhido (Symbols.hpp); vazio: nenhum
    // como os clipes dela respondem no modo performance (Live.hpp)
    enum Press { Retrigger, HoldStop, HoldMotion, Latch };
    enum Motion { Stay, OneShot, MarchWrap, MarchStay, MarchStop, Random, ExclusiveRandom };
    enum Sync { NoSync, QuarterBeat, HalfBeat, OneBeat, TwoBeats, FourBeats, AutoSync };
    struct Live {
        int press = Retrigger, motion = Stay, trigger = FourBeats, position = NoSync;
        bool queue = false, tolerant = true;
    } live{};
};

constexpr int kTracks = 500;

/** Uma versão da música na Playlist. Os canais, os patterns e o mixer são os mesmos em todas. */
struct Arrangement {
    juce::String versionName; // vazio: "Arrangement"
    std::vector<Clip> clips;
    std::vector<Marker> markers;                 // em ordem
    std::vector<zest::TempoChange> tempoChanges; // mudanças de BPM (modo Song)
    std::array<bool, kTracks> mutedTracks{};
    std::array<TrackInfo, kTracks> tracks{};
    bool loopOn = false;              // um trecho escolhido na régua: só ele toca, em volta
    float loopStart = 0, loopEnd = 0; // em passos
    /** A pista que comanda o grupo desta (ela mesma, se não faz parte de um). */
    int groupOf(int track) const {
        while (track > 0 && tracks[static_cast<size_t>(track)].grouped) --track;
        return track;
    }
    bool trackMuted(int track) const { return mutedTracks[static_cast<size_t>(track)]; }
    juce::String trackName(int track) const {
        const auto& name = tracks[static_cast<size_t>(track)].name;
        return name.isNotEmpty() ? name : "Track " + juce::String(track + 1);
    }
};

/** Sobre a música: aparece em OPÇÕES › Informações do projeto. */
struct ProjectInfo {
    juce::String title, author, genre, comments, link;
    bool showOnOpen = false;
    double minutes = 0; // tempo de trabalho no projeto
    juce::int64 started = 0; // quando ele começou, em milissegundos; 0: não se sabe
};

/** Pattern: toca o pattern atual em loop. Song: toca a Playlist. */
enum class Mode { Pattern, Song };

constexpr int kStepsPerBar = 16;
constexpr float kMaxSteps = 1024;      // tamanho máximo de um pattern: 64 compassos
constexpr float kMaxSongSteps = 16000; // tamanho máximo da música: 1000 compassos

/** Nota usada nos passos do Channel Rack e na pré-escuta. */
int defaultKey(const zest::Channel& channel);
/** As mudanças de compasso marcadas na régua. */
std::vector<zest::MeterChange> metersOf(const std::vector<Marker>& markers);
/** O trecho de compasso igual em que o passo está. */
inline zest::MeterSection meterIn(const std::vector<Marker>& markers, const zest::Meter& base, double step) {
    zest::MeterSection s;
    s.meter = base;
    for (const auto& m : markers)
        if (m.kind == Marker::Signature && !zest::enter(s, {m.step, {m.a, m.b}}, step)) break;
    return s;
}
/** As notas que um bloco mostra, contadas do começo dele: a cortada pelo fim encurta; a cortada pelo começo só toca com `cut`. */
std::vector<zest::Note> cutNotes(const std::vector<zest::Note>& notes, float skip, float length, bool cut);
/** Tamanho do pattern em passos: o fim da última nota arredondado para compassos inteiros, ou o marcador de fim. */
float patternLength(const Pattern& pattern, const zest::Meter& meter = {});

struct Project : Arrangement {
    Project(); // beat de demonstração
    /** Projeto novo: os mesmos canais da demonstração, sem notas, clipes nem plugins. */
    static Project blank();

    std::vector<ChannelData> channels;
    juce::StringArray groups; // os grupos de canais, inclusive os vazios
    std::vector<Pattern> patterns;
    // as versões da música; a que está aberta mora no próprio projeto, e aqui só fica o lugar dela
    std::vector<Arrangement> arrangements{1};
    int currentArrangement = 0;
    const Arrangement& arrangement(int i) const { return i == currentArrangement ? *this : arrangements[static_cast<size_t>(i)]; }
    juce::String arrangementName(int i) const {
        const auto& name = arrangement(i).versionName;
        return name.isNotEmpty() ? name : "Arrangement";
    }
    /** Abre outra versão. */
    void useArrangement(int i);
    /** Para o que mexe em todas as versões, como apagar um canal. */
    template <class Fn>
    void eachArrangement(Fn&& change) {
        for (size_t i = 0; i < arrangements.size(); ++i) change(static_cast<int>(i) == currentArrangement ? static_cast<Arrangement&>(*this) : arrangements[i]);
    }
    bool autoCrossfade = true; // dois áudios que se sobrepõem na mesma pista se emendam sozinhos
    bool playCut = true;       // uma nota cortada pelo começo do bloco toca o que sobrou dela
    bool flatPan = false;      // a lei do panorama: triangular em vez de circular
    bool fastCut = false;      // os grupos de corte calam a nota em um milésimo
    bool performing = false;   // modo performance: tocando, os clipes antes do marcador de começo são disparados na hora
    juce::String dataFolder{}; // onde ficam as gravações dele; vazio: na pasta do Zest; ".": ao lado do arquivo
    std::array<std::map<int, bool>, 3> beforeSolo{}; // só durante o uso: os mudos de antes do solo (canais, inserts e pistas)
    int clickSound = 0;      // metrônomo
    float clickVolume = 0.5f;
    std::vector<MidiLink> midiLinks;
    int soloClip = -1; // só durante o uso: a ferramenta de ouvir da Playlist toca só este bloco (e a automação)
    /** Este bloco da versão aberta não toca. */
    bool silent(const Clip& c) const {
        return c.muted || trackMuted(c.track) || (soloClip >= 0 && !c.isAutomation() && &c - clips.data() != soloClip);
    }
    std::array<float, kMacros> macros{}; // posição de cada macro, 0 a 1
    std::vector<Scene> scenes;
    std::vector<AutomationLane> automation;
    ProjectInfo info;
    int currentPattern = 0;
    int currentChannel = 0;
    std::vector<MixerInsert> inserts = freshMixer(); // 0 = Master; o último (zest::kCurrent) é o Atual
    int strips = kFirstStrips; // quantos inserts o mixer mostra, sem contar o Master
    int currentInsert = 0;     // o escolhido no mixer
    bool automaticDelay = true;  // os caminhos esperam pelos plugins que atrasam o som
    bool lateAutomation = true;  // e as automações também
    MixerInsert& insert(int i) { return inserts[static_cast<size_t>(i)]; }
    const MixerInsert& insert(int i) const { return inserts[static_cast<size_t>(i)]; }
    /** Todos os inserts, como num projeto novo. */
    static std::vector<MixerInsert> freshMixer();
    /** O nome que o mixer mostra: o que a pessoa deu ou "Insert 5". */
    juce::String insertName(int insert) const;
    float tempo = zest::kDemoTempo;
    float swing = 0; // 0 a 1: atrasa os passos pares (até meio passo)
    int pitch = 0;   // transposição geral, em semitons (-12 a 12)
    zest::Meter meter; // fórmula de compasso

    int barSteps() const { return meter.barSteps(); }
    zest::MeterSection meterAt(double step) const { return meterIn(markers, meter, step); }
    /** O começo do compasso da música em que o passo está. */
    float barStart(float step) const {
        const auto s = meterAt(step);
        const double bar = s.meter.barSteps();
        return static_cast<float>(s.start + std::floor((step - s.start) / bar) * bar);
    }
    /** O número do compasso. O primeiro é 1; com um marcador de começo, é o 1 que fica nele. */
    int shownBar(float step) const { return barNumber(step) - barsBefore(); }
    /** Quantos compassos há antes do marcador de começo. */
    int barsBefore() const {
        const float start = songStart();
        return start > 0 ? barNumber(start) - 1 : 0;
    }
    /** O número do compasso, contado do começo da playlist (o primeiro é 1). */
    int barNumber(float step) const {
        const auto s = meterAt(step);
        return s.firstBar + static_cast<int>(std::floor((step - s.start) / s.meter.barSteps() + 0.001)) + 1;
    }
    /** O compasso daquele pattern: o dele ou o do projeto. */
    zest::Meter meterOf(const Pattern& p) const { return p.numerator > 0 ? zest::Meter{p.numerator, p.denominator} : meter; }
    float lengthOf(const Pattern& p) const { return patternLength(p, meterOf(p)); }
    /** O trecho de compasso igual em que um passo do pattern está. */
    zest::MeterSection meterAt(const Pattern& p, double step) const { return meterIn(p.markers, meterOf(p), step); }
    /** A nota cabe num passo do channel rack? As outras aparecem lá como um piano roll em miniatura. */
    bool isStep(const zest::Note& n) const {
        if (n.step) return true;
        return n.length <= 1.001f && n.start - std::floor(n.start) < 0.001f && !n.slide && !n.porta && n.channel < static_cast<int>(channels.size())
               && n.key == defaultKey(channels[static_cast<size_t>(n.channel)].config);
    }
    /** De quantos em quantos passos o canal se repete dentro do pattern; 0: não repete. */
    float loopOf(const Pattern& p, int channel) const;
    /** O que está escolhido para este canal: um Pattern::LoopPoint ou um número de passos. */
    int loopPoint(const Pattern& p, int channel) const;
    /** As notas deste canal são todas passos? */
    bool onlySteps(const Pattern& p, int channel) const;
    /** As notas do pattern como tocam: sem as mudas e com os canais que repetem já repetidos. */
    std::vector<zest::Note> playedNotes(const Pattern& p) const;
    /** Onde um passo cai na música: o compasso (a partir de 0) e o passo dentro dele. */
    struct Place {
        int bar = 0;
        float step = 0;
        zest::Meter meter;
    };
    Place placeAt(float step, Mode mode) const {
        if (mode == Mode::Song) return {barNumber(step) - 1, step - barStart(step), meterAt(step).meter};
        const auto s = meterAt(pattern(), static_cast<double>(step) + 0.0001);
        const auto bar = static_cast<float>(s.meter.barSteps()), start = static_cast<float>(s.start);
        const auto index = std::floor((step - start) / bar + 0.0001f);
        return {s.firstBar + static_cast<int>(index), juce::jmax(0.0f, step - start - index * bar), s.meter};
    }
    /** "compasso:passo:tique", contando a partir de 1 (os tiques, de 0 a 23). */
    juce::String placeText(float step, Mode mode) const {
        const auto place = placeAt(juce::jmax(0.0f, step), mode);
        const int whole = static_cast<int>(place.step + 0.0001f), tick = juce::jlimit(0, 23, juce::roundToInt((place.step - static_cast<float>(whole)) * 24));
        return juce::String(place.bar + 1 - (mode == Mode::Song ? barsBefore() : 0)) + ":" + juce::String(whole + 1).paddedLeft('0', 2) + ":" + juce::String(tick).paddedLeft('0', 2);
    }
    /** Segundos até o passo; as mudanças de tempo só existem no modo Song. */
    double secondsAt(double step, Mode mode) const {
        static const std::vector<zest::TempoChange> none;
        return zest::secondsAt(tempo, mode == Mode::Song ? tempoChanges : none, step);
    }

    /** Quantos segundos do arquivo passam a cada segundo de música. */
    double clipSpeed(const Clip& c) const { return (c.sourceBpm > 0 ? static_cast<double>(tempo) / c.sourceBpm : 1.0) / c.stretch; }
    /** Quanto o bloco de áudio dura na música. */
    double clipSeconds(const Clip& c) const { return c.duration / clipSpeed(c); }
    /** O tamanho de um bloco em passos, no andamento em que ele está. */
    float clipLength(const Clip& c) const {
        if (!c.isAudio()) return c.length;
        const double end = zest::stepAt(tempo, tempoChanges, secondsAt(c.start, Mode::Song) + clipSeconds(c));
        return static_cast<float>(end - c.start);
    }
    float clipEnd(const Clip& c) const { return c.start + clipLength(c); }
    /** As pontas de um bloco como tocam: o fade é o dele ou, onde dois áudios se sobrepõem, o tempo da emenda. */
    struct Edges {
        double in = 0, out = 0;                // segundos
        bool comesFrom = false, goesOn = false; // encosta num bloco que continua o mesmo som
    };
    /** Um para cada bloco da Playlist. */
    std::vector<Edges> edges() const;

    /** Liga o controlador ao controle; cada um fica com uma ligação só. */
    void linkController(MidiLink link);
    /** Move o que estiver ligado ao controlador. `value` de 0 a 1. false se não há ligação. */
    bool applyLink(const MidiLink& link, float value);
    /** Põe um controle do mixer ou de um efeito no valor dele, sem passar pela faixa da ligação. */
    bool putValue(const MidiLink& link, float value);
    bool applyController(int controller, float value);
    /** Onde aquele controle está agora, na mesma medida da automação; nada se ele não existe mais. */
    std::optional<float> valueOf(const MidiLink& link) const;
    /** Entre quais posições ele anda. Falso se ele não aceita automação. */
    bool rangeOf(const MidiLink& link, float& low, float& high) const;
    /** A linha de automação que mexe no mesmo controle. Falso se ele não aceita automação. */
    bool laneFor(const MidiLink& link, AutomationLane& lane) const;
    /** O índice da linha daquele controle, ou -1. */
    int findLane(const AutomationLane& like) const;

    /** Tecla como vai soar, já com o pitch geral. */
    int soundingKey(int key) const { return juce::jlimit(0, 127, key + pitch); }

    Pattern& pattern() { return patterns[static_cast<size_t>(currentPattern)]; }
    const Pattern& pattern() const { return patterns[static_cast<size_t>(currentPattern)]; }

    /**
     * O que uma nota escrita no canal faz soar: ele mesmo ou, numa camada, os canais dela. `turn` conta as notas,
     * para a camada que toca um canal de cada vez, e `dice` é o sorteio.
     */
    std::vector<Sounding> soundings(int channel, int key, juce::uint32 turn, juce::uint32 dice) const;
    /** Canal como deve soar (volume zero se estiver silenciado). */
    zest::Channel effectiveChannel(int index) const;
    /** Fim do último clipe, em compassos inteiros. */
    float songLength() const;
    /** Onde a música começa: 0 ou o marcador de início. */
    float songStart() const;
    /** O que o motor toca, já achatado em uma lista de notas. O motor não sabe o que é um pattern. */
    zest::Sequence sequence(Mode mode = Mode::Pattern) const;
    /** As notas de uma sequência depois do arpejo, do eco e da duração máxima dos canais, que são feitos pelo motor. */
    std::vector<zest::Note> afterEffects(const zest::Sequence& sequence) const;
    /** Vários patterns tocando juntos (modo performance); os curtos se repetem. */
    zest::Sequence layered(const std::vector<int>& which) const;
    /** Entre quais valores uma linha de automação anda. Falso se o controle dela não existe mais. */
    bool rangeOf(const AutomationLane& lane, float& low, float& high) const;
    /** Troca o controle da linha, levando os pontos para a faixa do novo. */
    void retarget(AutomationLane& lane, const AutomationLane::Control& to) const;
    /** Para o motor: o controle de uma linha de automação. Falso se ele não existe mais. */
    bool aim(const AutomationLane& lane, zest::Automation& out) const;
    /** A linha com aquele id, ou nulo. */
    const AutomationLane* laneWithId(int id) const;
    AutomationLane* laneWithId(int id) { return const_cast<AutomationLane*>(std::as_const(*this).laneWithId(id)); }
    /** Transforma a linha num bloco na Playlist (ou só põe mais um). Devolve falso se não deu. */
    bool addAutomationBlock(size_t lane);
    /** As ligações do mixer como o motor as usa. Ligações inválidas ou em ciclo ficam de fora. */
    zest::Routing routing() const;
    /** Remove do projeto o que routing() deixaria de fora. Devolve quantas ligações saíram. */
    int repairRouting();
    /** Envia canais, andamento e notas. O mixer vai por MixerSync. */
    void sendMusic(zest::Engine& engine, Mode mode = Mode::Pattern) const;
    /** Envia o projeto inteiro para um motor recém-criado. */
    void sendTo(zest::Engine& engine, Mode mode = Mode::Pattern) const;

    juce::Result save(const juce::File& file) const;
    /**
     * Abre qualquer versão do formato, e também os projetos `.zest` da versão web. Só altera o projeto se o
     * arquivo for válido; `warning` recebe o que não pôde ser trazido.
     */
    juce::Result load(const juce::File& file, juce::String* warning = nullptr);
};

struct ExportFormat {
    const char* extension;
    const char* label;
};
extern const std::array<ExportFormat, 7> kExportFormats;

/** O que fazer com o som que ainda soa depois do fim: deixar terminar, cortar ou somar no começo (loops). */
enum class ExportTail { Leave, Cut, Wrap };

/** Uma exportação em andamento, vista de fora: quanto já foi, o pedido de parar e a thread da interface. */
struct ExportWork {
    virtual ~ExportWork() = default;
    std::atomic<bool> stop{false};
    std::atomic<int> passes{1}, done{0}; // quantas vezes a música vai tocar e quantas já tocou
    std::atomic<double> pass{0};         // de 0 a 1, dentro da vez atual
    double progress() const { return juce::jlimit(0.0, 1.0, (done.load() + pass.load()) / juce::jmax(1, passes.load())); }
    /** Abrir e fechar plugins só vale na thread da interface. */
    virtual void onMain(const std::function<void()>& what) { what(); }
};
/** Os canais de um WAV: estéreo, os dois somados num só, ou apenas um deles. */
enum class ExportSides { Stereo, Merged, Left, Right };

struct ExportOptions {
    int repeats = 4; // vezes que o pattern toca
    int bits = 24;   // 16, 24 ou 32 (ponto flutuante, só WAV)
    Mode mode = Mode::Pattern; // Song exporta a música inteira, uma vez
    ExportTail tail = ExportTail::Leave;
    double rate = 48000;
    int kbps = 320;  // MP3
    int quality = 8; // OGG, de 0 a 10
    float from = -1; // o passo em que o arquivo começa; -1: o começo
    int flacBits = 0;             // 0: o mesmo que `bits`
    int flacEffort = 5;           // de 0 (rápido) a 8 (menor)
    ExportSides sides = ExportSides::Stereo; // só WAV
    int resampling = 4;           // zest::Reader: 32 pontos
    bool dither = true;           // ao reduzir para 16 bits
    bool allVoices = true;        // sem o limite de notas de cada canal
    bool pluginsAtBest = true;    // avisa os plugins de que não é ao vivo: eles podem caprichar
    bool trimDelay = true;        // sem o silêncio que a compensação dos plugins põe no começo
    // dentro do WAV: os marcadores, o trecho que repete, o começo de cada nota e o tempo
    bool markers = true, loops = true, noteMarkers = false, tempoInfo = false;
    int current = -1;             // o canal que o Atual do mixer está ouvindo
    ExportWork* work = nullptr;
};

/** Exporta para o formato indicado pela extensão do arquivo. */
juce::Result exportProject(const Project& project, const juce::File& file, ExportOptions options = {});
/** A mesma música em vários formatos, calculada uma vez só. */
juce::Result exportFiles(const Project& project, const juce::Array<juce::File>& files, ExportOptions options);
/** Os canais do mixer por onde passa algum som da música, com o volume aberto. */
std::vector<int> insertsInUse(const Project& project, Mode mode);

/** Um WAV por canal que está soando, todos do mesmo tamanho. `written` recebe os arquivos criados. */
/**
 * Um .zip com tudo para levar a música para outro lugar: o projeto, a música pronta em WAV,
 * as notas em MIDI e cada áudio usado.
 */
juce::Result exportPackage(const Project& project, const juce::File& zip, Mode mode, ExportWork* work = nullptr);
/** Um áudio sozinho, em WAV de 24 bits. */
juce::Result saveSound(const zest::SampleData& sound, const juce::File& file, int bits = 24);
/** Cada áudio usado no projeto, em WAV. */
juce::Result exportSamples(const Project& project, const juce::File& folder, juce::Array<juce::File>* written = nullptr);
/** O pattern como áudio, com os efeitos dos canais do mixer e sem os do Master. */
std::shared_ptr<const zest::SampleData> renderPattern(const Project& project, int index);
/** O mesmo com estes blocos da Playlist, de `start` até o fim do último. Vazio se nenhum tem som ou se passa do limite. */
std::shared_ptr<const zest::SampleData> renderClips(const Project& project, const std::vector<size_t>& which, float start);
/** De onde cada arquivo começa: do começo da música, do primeiro bloco da pista ou só o tempo escolhido na régua. */
enum class TrackSpan { Song, Track, Chosen };
/** Um arquivo por pista da Playlist (ou por grupo de pistas); todos acabam juntos. */
juce::Result exportTracks(const Project& project, const juce::File& folder, const juce::String& extension, ExportOptions options, bool byGroup,
                          juce::Array<juce::File>* written = nullptr, TrackSpan span = TrackSpan::Song);
/** Um WAV por canal do mixer, com o que sai dele: sem passar pelo Master, a não ser que ele seja o escolhido. */
juce::Result exportInserts(const Project& project, const std::vector<int>& which, const juce::File& folder, ExportOptions options = {},
                           juce::Array<juce::File>* written = nullptr);
/** Um WAV por grupo do mixer: tudo o que passa pelo mesmo canal antes do Master sai junto. */
juce::Result exportBusStems(const Project& project, const juce::File& folder, ExportOptions options = {},
                            juce::Array<juce::File>* written = nullptr);
juce::Result exportStems(const Project& project, const juce::File& folder, ExportOptions options = {},
                         juce::Array<juce::File>* written = nullptr);
