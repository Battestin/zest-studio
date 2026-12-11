// Modelo do projeto, independente da interface. Mesmo formato da versão web:
// uma lista de canais e uma lista de patterns, cada um com suas notas.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "zest/demo.hpp"

/** As cores de canal da versão web. */
constexpr juce::uint32 kChannelColours[8] = {0xffff9f43, 0xff4bd0a0, 0xff5aa9ff, 0xffe86a92,
                                             0xffc28bff, 0xfff4d35e, 0xff5ee0e6, 0xffff6b6b};

struct ChannelData {
    juce::String name;
    zest::Channel config;
    bool muted = false;
    juce::uint32 colour = kChannelColours[0];
    int id = 0; // distingue os canais quando um é removido e os índices mudam
    // O áudio é compartilhado: as cópias do desfazer não duplicam o arquivo na memória.
    std::shared_ptr<const zest::SampleData> sample;
    juce::String sampleName;
    // só para instrumentos VST3: como achá-lo, o nome e os ajustes feitos dentro dele
    juce::String plugin, pluginName, pluginState;
    // efeitos de nota: mudam o que toca, sem mexer nas notas escritas
    // efeitos de notas: mudam o que toca sem mudar o que está escrito
    int scaleLock = -1;  // -1 nenhum; 0 a 11 maiores, 12 a 23 menores
    int echo = 0;        // repetições depois de cada nota
    float echoStep = 2;  // passos entre elas
    float random = 0;    // 0 a 1: quanto a força de cada nota varia
    int chord = 0;   // índice em kChords; 0 = desligado
    float arp = 0;   // arpejador: uma nota a cada tantos passos; 0 = desligado
};

struct ChordType {
    const char* name;
    int notes;
    int intervals[3]; // semitons somados à nota escrita
};
inline constexpr ChordType kChords[] = {{"Sem acorde", 0, {}},          {"Acorde maior", 2, {4, 7}},
                                        {"Acorde menor", 2, {3, 7}},    {"Quinta (power)", 2, {7, 12}},
                                        {"Dobrar uma oitava", 1, {12}}};
constexpr int kChordTypes = 5;

constexpr int kMacros = 4, kFirstMacro = 1000;

/** Um botão ou knob do controlador MIDI (ou uma macro) ligado a um controle do app. */
struct MidiLink {
    // novos valores só no fim: os arquivos guardam o número
    enum Target { MasterVolume, ChannelVolume, ChannelPan, Tempo, ChannelParam, InsertVolume, InsertPan,
                  InsertEq, SendLevel, EffectParam, MasterPitch, MasterSwing, Macro, kTargets };
    int controller = 0; // número do CC, ou kFirstMacro + n quando quem manda é uma macro
    int target = MasterVolume;
    int channel = 0;    // canal do rack, insert do mixer ou, em EffectParam, o id do plugin
    int extra = 0;      // qual controle: parâmetro, banda do EQ ou send
    float low = 0, high = 0; // faixa que o botão percorre; iguais = a faixa inteira
    bool logarithmic = false;
    bool ofChannel() const { return target == ChannelVolume || target == ChannelPan || target == ChannelParam; }
    /** O mesmo knob na tela, ligado a qualquer botão. */
    bool sameKnob(const MidiLink& o) const {
        const bool global = target == MasterVolume || target == Tempo || target == MasterPitch || target == MasterSwing;
        return target == o.target && (global || (channel == o.channel && extra == o.extra));
    }
};

/** Número que identifica um parâmetro de instrumento nos arquivos, ou -1. */
int channelParamIndex(float zest::Channel::*field);
float zest::Channel::*channelParamField(int index); // o inverso; nulo se não existe

/** Um canal novo; `index` escolhe a cor. */
ChannelData makeChannel(zest::Instrument type, int index);
juce::String instrumentName(zest::Instrument type);

constexpr double kMaxSampleSeconds = 60;
constexpr double kMaxClipSeconds = 600; // áudio na Playlist e gravações
/** Lê um arquivo de áudio (WAV, AIFF, FLAC, OGG, MP3) para o Sampler ou para a Playlist. */
juce::Result loadSample(const juce::File& file, std::shared_ptr<const zest::SampleData>& out,
                        double maxSeconds = kMaxSampleSeconds);
/**
 * Junta vários arquivos num sampler só (multisample). A nota de cada um vem do nome ("Piano C4");
 * sem nota no nome, eles vão um por tecla a partir do dó central, na ordem dada.
 */
juce::Result loadMultisample(const juce::Array<juce::File>& files, ChannelData& channel);
/** Duração de um áudio carregado, em segundos. */
inline double secondsOf(const zest::SampleData& s) { return s.rate > 0 ? static_cast<double>(s.left.size()) / s.rate : 0; }

struct Pattern {
    juce::String name;
    std::vector<zest::Note> notes;
    // modo performance: o que este botão faz de diferente (0 = igual ao geral)
    int padGrid = 0;      // 1 na hora, 2 no tempo, 3 no compasso, 4 a cada 2, 5 a cada 4
    int padFollow = 0;    // 1 repetir, 2 próximo, 3 anterior, 4 sortear, 5 parar
    int padTimes = 0;     // voltas antes da ação
    int padChance = 100;  // chance, em %, de a ação acontecer; senão repete
    bool padLegato = false;
    int padAudio = -1;    // canal cujo áudio toca em loop junto com o pattern
};

/** Um conjunto de patterns que entram juntos no modo performance. */
struct Scene {
    juce::String name;
    std::vector<int> patterns;
};

/**
 * Um bloco da Playlist. De pattern: repete o conteúdo até completar `length`. De áudio
 * (`channel` >= 0): toca o arquivo daquele canal; o tamanho vem de `duration`, em segundos,
 * porque o áudio não muda de velocidade com o BPM.
 */
struct Clip {
    int pattern = 0, track = 0;
    float start = 0, length = 16; // em passos
    int channel = -1;
    double offset = 0, duration = 0; // segundos pulados no começo do arquivo e segundos que toca
    double fadeIn = 0, fadeOut = 0;  // segundos
    bool muted = false;
    float gain = 1; // só áudio: 0 a 4 (+12 dB)
    zest::FadeCurve curve = zest::FadeCurve::Linear;
    // só áudio. Com sourceBpm, o bloco acompanha o BPM da música; offset e duration são no tempo do arquivo.
    float sourceBpm = 0;
    std::vector<zest::WarpPoint> warp;
    int take = 0; // blocos com o mesmo número são tentativas do mesmo trecho
    int automation = 0; // bloco de automação: o `id` da linha. Os pontos dela contam a partir do começo do bloco
    bool isAudio() const { return channel >= 0; }
    bool isAutomation() const { return automation > 0; }
    bool isPattern() const { return !isAudio() && !isAutomation(); }
};

/**
 * Uma linha de automação: qual controle e como ele muda. `slot` é o id do plugin, 0 para o insert ou
 * kInstrumentSlot para um instrumento (aí `insert` é o canal e `param` é 0 = volume, 1 = pan, 2+ = controles).
 */
struct AutomationLane {
    int insert = 0, slot = 0, param = 0;
    std::vector<zest::AutomationPoint> points;
    int id = 0; // só precisa de um quando a linha vira bloco na Playlist
    // um modulador (LFO ou seguidor de volume) no lugar dos pontos
    zest::Modulator modulator = zest::Modulator::None;
    float period = 16, low = 0, high = 1;
    int source = 0;
};
constexpr int kInstrumentSlot = -1;

/** O nome, a cor e o grupo de uma pista da Playlist. */
struct TrackInfo {
    juce::String name;
    juce::uint32 colour = 0; // 0: sem cor
    bool grouped = false;    // faz parte do grupo da pista de cima
};

/** Um nome num ponto da música ("Refrão"), mostrado na régua da Playlist. */
struct Marker {
    float step = 0;
    juce::String name;
};

/** Pattern: toca o pattern atual em loop. Song: toca a Playlist. */
enum class Mode { Pattern, Song };

constexpr int kStepsPerBar = 16;
constexpr float kMaxSteps = 1024;      // tamanho máximo de um pattern: 64 compassos
constexpr float kMaxSongSteps = 16000; // tamanho máximo da música: 1000 compassos
constexpr int kTracks = 24;
constexpr float kMaxVolume = 1.25f, kMaxEqDb = 18;

/** Um plugin na cadeia de um insert. `id` identifica o efeito para ele não ser recriado à toa. */
struct PluginSlot {
    int id = 0;
    zest::EffectType type = zest::EffectType::Reverb;
    bool on = true;
    std::array<float, zest::kMaxParams> params{};
    int sidechain = -1; // insert que comanda o compressor, ou -1
    // só para plugins VST3: como achá-lo, o nome e os ajustes feitos dentro dele
    juce::String plugin, pluginName, pluginState;
    // só para o reverb por convolução: a resposta do ambiente (vazio = a sala embutida)
    std::shared_ptr<const zest::SampleData> impulse;
    juce::String impulseName;
};
/** Um plugin novo, com os valores padrão. */
PluginSlot makeSlot(zest::EffectType type);

/** Uma cópia do som de um insert mandada para outro. */
struct MixerSend {
    int to = 0;
    float level = 0.8f; // 0 a kMaxVolume
    bool pre = false;   // antes do fader
};

struct MixerInsert {
    juce::String name;
    float volume = 1, pan = 0;
    bool muted = false;
    float low = 0, mid = 0, high = 0; // equalizador, em dB
    std::vector<PluginSlot> slots;    // no máximo zest::kSlots
    int output = 0;                   // insert que recebe o som; 0 = Master
    std::vector<MixerSend> sends;     // no máximo zest::kSends
    bool bus = false;                 // criado para juntar outros canais
    bool silent = false;              // só durante a exportação de um stem; não é salvo
};

/** Nota usada nos passos do Channel Rack e na pré-escuta. */
int defaultKey(const zest::Channel& channel);
/** Tamanho do pattern: o fim da última nota arredondado para compassos inteiros. */
/** Tamanho do pattern em passos, arredondado para compassos inteiros. */
float patternLength(const Pattern& pattern, int barSteps = kStepsPerBar);

struct Project {
    Project(); // beat de demonstração
    /** Projeto novo: os mesmos canais da demonstração, sem notas, clipes nem plugins. */
    static Project blank();

    std::vector<ChannelData> channels;
    std::vector<Pattern> patterns;
    std::vector<Clip> clips;
    std::vector<Marker> markers;
    int clickSound = 0;      // metrônomo
    float clickVolume = 0.5f;
    std::vector<MidiLink> midiLinks;
    std::array<float, kMacros> macros{}; // posição de cada macro, 0 a 1
    std::vector<Scene> scenes;
    std::vector<AutomationLane> automation;
    std::array<bool, kTracks> mutedTracks{};
    std::array<TrackInfo, kTracks> tracks{};
    int soloTrack = -1; // só durante o uso; não é salvo
    /** A pista que comanda o grupo desta (ela mesma, se não faz parte de um). */
    int groupOf(int track) const {
        while (track > 0 && tracks[static_cast<size_t>(track)].grouped) --track;
        return track;
    }
    /** Muda por ela, pelo grupo dela ou porque outra está em solo. */
    bool trackMuted(int track) const {
        const int group = groupOf(track);
        if (soloTrack >= 0 && soloTrack != track && soloTrack != group) return true;
        return mutedTracks[static_cast<size_t>(track)] || mutedTracks[static_cast<size_t>(group)];
    }
    juce::String trackName(int track) const {
        const auto& name = tracks[static_cast<size_t>(track)].name;
        return name.isNotEmpty() ? name : "Track " + juce::String(track + 1);
    }
    int currentPattern = 0;
    int currentChannel = 0;
    std::array<MixerInsert, zest::kInserts> inserts; // 0 = Master
    float tempo = zest::kDemoTempo;
    float swing = 0; // 0 a 1: atrasa os passos pares (até meio passo)
    int pitch = 0;   // transposição geral, em semitons (-12 a 12)
    zest::Meter meter;                           // fórmula de compasso
    std::vector<zest::TempoChange> tempoChanges; // mudanças de BPM na música (modo Song)
    std::vector<zest::MeterChange> meterChanges; // mudanças de compasso na música
    bool loopOn = false;                         // repetir um trecho da música
    float loopStart = 0, loopEnd = 0;            // em passos

    int barSteps() const { return meter.barSteps(); }
    zest::MeterSection meterAt(double step) const { return zest::meterAt(meter, meterChanges, step); }
    /** O começo do compasso da música em que o passo está. */
    float barStart(float step) const {
        const auto s = meterAt(step);
        const double bar = s.meter.barSteps();
        return static_cast<float>(s.start + std::floor((step - s.start) / bar) * bar);
    }
    /** O número do compasso (o primeiro é 1). */
    int barNumber(float step) const {
        const auto s = meterAt(step);
        return s.firstBar + static_cast<int>(std::floor((step - s.start) / s.meter.barSteps() + 0.001)) + 1;
    }
    float lengthOf(const Pattern& p) const { return patternLength(p, barSteps()); }
    /** Segundos até o passo; as mudanças de tempo só existem no modo Song. */
    double secondsAt(double step, Mode mode) const {
        static const std::vector<zest::TempoChange> none;
        return zest::secondsAt(tempo, mode == Mode::Song ? tempoChanges : none, step);
    }

    /** Tamanho de um bloco em passos, no andamento em que ele está. */
    /** Quantos segundos do arquivo passam a cada segundo de música. */
    double clipSpeed(const Clip& c) const { return c.sourceBpm > 0 ? static_cast<double>(tempo) / c.sourceBpm : 1.0; }
    /** Quanto o bloco de áudio dura na música. */
    double clipSeconds(const Clip& c) const { return c.duration / clipSpeed(c); }
    float clipLength(const Clip& c) const {
        if (!c.isAudio()) return c.length;
        const double end = zest::stepAt(tempo, tempoChanges, secondsAt(c.start, Mode::Song) + clipSeconds(c));
        return static_cast<float>(end - c.start);
    }

    /** Liga o controlador ao controle; cada um fica com uma ligação só. */
    void linkController(MidiLink link);
    /** Move o que estiver ligado ao controlador. `value` de 0 a 1. false se não há ligação. */
    bool applyLink(const MidiLink& link, float value);
    bool applyController(int controller, float value);

    /** Tecla como vai soar, já com o pitch geral. */
    int soundingKey(int key) const { return juce::jlimit(0, 127, key + pitch); }

    Pattern& pattern() { return patterns[static_cast<size_t>(currentPattern)]; }
    const Pattern& pattern() const { return patterns[static_cast<size_t>(currentPattern)]; }

    /** Canal como deve soar (volume zero se estiver silenciado). */
    zest::Channel effectiveChannel(int index) const;
    /** Fim do último clipe, em compassos inteiros. */
    float songLength() const;
    /** O que o motor toca, já achatado em uma lista de notas. O motor não sabe o que é um pattern. */
    zest::Sequence sequence(Mode mode = Mode::Pattern) const;
    /** Vários patterns tocando juntos (modo performance); os curtos se repetem. */
    zest::Sequence layered(const std::vector<int>& which) const;
    /** Para o motor: o controle de uma linha de automação. Falso se ele não existe mais. */
    bool aim(const AutomationLane& lane, zest::Automation& out) const;
    /** A linha com aquele id, ou nulo. */
    const AutomationLane* laneWithId(int id) const;
    /** Transforma a linha num bloco na Playlist (ou só põe mais um). Devolve falso se não deu. */
    bool addAutomationBlock(size_t lane);
    /** As ligações do mixer como o motor as usa. Ligações inválidas ou em ciclo ficam de fora. */
    zest::Routing routing() const;
    /** Remove do projeto o que routing() deixaria de fora. Devolve quantas ligações saíram. */
    int repairRouting();
    /** Nome padrão de um insert: o do primeiro canal ligado nele. */
    juce::String defaultInsertName(int insert) const;
    /** Envia canais, andamento e notas. O mixer vai por MixerSync. */
    void sendMusic(zest::Engine& engine, Mode mode = Mode::Pattern) const;
    /** Envia o projeto inteiro para um motor recém-criado. */
    void sendTo(zest::Engine& engine, Mode mode = Mode::Pattern) const;

    juce::Result save(const juce::File& file) const;
    /** Abre as versões 1 a 9 do formato. Só altera o projeto se o arquivo for válido. */
    /** Também abre os projetos `.zest` da versão web; `warning` recebe o que não pôde ser trazido. */
    juce::Result load(const juce::File& file, juce::String* warning = nullptr);
};

struct ExportFormat {
    const char* extension;
    const char* label;
};
extern const std::array<ExportFormat, 6> kExportFormats;

struct ExportOptions {
    int repeats = 4; // vezes que o pattern toca
    int bits = 24;   // 16 (com dithering), 24 ou 32 (ponto flutuante, só WAV)
    Mode mode = Mode::Pattern; // Song exporta a música inteira, uma vez
};

/** Exporta para o formato indicado pela extensão do arquivo. */
juce::Result exportProject(const Project& project, const juce::File& file, ExportOptions options = {});

/** Um WAV por canal que está soando, todos do mesmo tamanho. `written` recebe os arquivos criados. */
/**
 * Um .zip com tudo para levar a música para outro lugar: o projeto, a música pronta em WAV,
 * as notas em MIDI e cada áudio usado.
 */
juce::Result exportPackage(const Project& project, const juce::File& zip, Mode mode);
/** Um WAV por grupo do mixer: tudo o que passa pelo mesmo canal antes do Master sai junto. */
juce::Result exportBusStems(const Project& project, const juce::File& folder, ExportOptions options = {},
                            juce::Array<juce::File>* written = nullptr);
juce::Result exportStems(const Project& project, const juce::File& folder, ExportOptions options = {},
                         juce::Array<juce::File>* written = nullptr);
