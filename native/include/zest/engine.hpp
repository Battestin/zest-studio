// Motor de áudio do Zest Studio.
//
// Duas threads: a de CONTROLE (interface) chama os métodos de controle; a de ÁUDIO chama
// somente process(). process() não aloca memória, não usa mutex e não faz E/S.
#pragma once
#include "dsp.hpp"
#include "effects.hpp"
#include "eq.hpp"
#include "queue.hpp"
#include "resample.hpp"
#include "routing.hpp"
#include "timeline.hpp"
#include "voice.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

namespace zest {

constexpr int kMaxChannels = 256;
constexpr int kVoices = 128;
constexpr int kBlock = 64;        // tamanho máximo de cada fatia interna
constexpr int kClickSounds = 5;
constexpr float kMaxTrackDelay = 5; // atraso manual de um insert, em segundos, para mais ou para menos

/** Os controles de um canal do mixer que automações e controladores mexem. Os números vão nos arquivos. */
enum StripControl {
    kStripVolume, kStripPan, kStripSeparation, kStripOn, // 1 soando, 0 mudo
    kStripEqGain = 4, kStripEqFrequency = 7, kStripEqWidth = 10, // uma de cada faixa
    kStripRoute = 1000,                                          // + o insert que recebe
};
/** O mesmo para um efeito, depois dos parâmetros dele. */
enum SlotControl { kSlotMix = 100, kSlotOn = 101 };

/** Em que ponto do canal se ouve o que ele grava. */
enum class Pickup {
    Input,   // só o que entra pela placa
    Mixed,   // isso e o que o projeto manda para o canal
    Effects, // depois dos efeitos
    Eq,      // depois do equalizador
    Fader,   // depois do volume e do panorama
    Track,   // o que sai do canal, com o mudo
};
/** Quando a compensação de atraso de um canal é ignorada. */
enum class LatencyBypass { Never, Always, Live }; // Live: gravando ou com a música parada

enum class Instrument { Kick, Snare, Hat, Clap, Synth, Bass808, FM, Pluck, Sampler, Tom, Rim, Cowbell, Cymbal, Organ, Grand, External };
constexpr int kInstruments = 15; // os embutidos; novos só no fim, antes de External

/**
 * Um instrumento de fora do motor (um VST3). prepare() é chamado na thread de controle;
 * o resto, só na thread de áudio. Quem implementa não pode alocar nem travar ali.
 */
/** Quem quer ouvir um insert do mixer (o analisador). Chamado na thread de áudio: não pode alocar. */
class Tap {
public:
    virtual ~Tap() = default;
    virtual void push(const float* left, const float* right, int frames) = 0;
};

class Generator {
public:
    virtual ~Generator() = default;
    virtual void prepare(float sampleRate) = 0;
    /** `offset` é a amostra, dentro do próximo render(), em que a nota começa ou termina. `port` é o canal MIDI, de 1 a 16; 0: o de costume. */
    virtual void noteOn(int key, float velocity, int offset, int port) = 0;
    virtual void noteOff(int key, int offset, int port) = 0;
    /** Outras mensagens MIDI do teclado (pitch bend, aftertouch, controles), repassadas ao plugin. */
    virtual void midi(int /*status*/, int /*data1*/, int /*data2*/) {}
    /** Esquece o que estava soando, como se tivesse acabado de abrir. Na thread de áudio: não aloca. */
    virtual void reset() {}
    /** Preenche os dois canais (no máximo kBlock amostras). */
    virtual void render(float* left, float* right, int frames) = 0;
};

/** Áudio carregado para o Sampler. Imutável depois de criado, então várias threads podem ler. */
struct SampleData {
    std::vector<float> left, right; // mesmo tamanho
    float rate = 44100;
};

/** Uma gravação do piano: a nota em que foi tocado e com que força (0 a 1). */
struct PianoZone {
    int root = 60;
    float velocity = 0.6f;
    std::shared_ptr<const SampleData> data;
};
using PianoBank = std::vector<PianoZone>;
/** De onde vêm as gravações do Zest Grand (o app as traz embutidas). Sem isto o piano fica mudo. */
void setPianoSource(std::function<PianoBank()> source);
/** Carrega na primeira chamada; só fora da thread de áudio. */
const PianoBank& pianoBank();

/** Como o sampler toca: o arquivo inteiro, uma fatia por tecla ou uma nuvem de pedacinhos. O número vai nos arquivos. */
enum class SampleMode { Whole = 0, Slices = 3, Granular = 4 };
constexpr int kMaxSlices = 32, kMaxZones = 32;
constexpr float kNoFilter = 18000;

/** Em passos: `gate` e o tempo do arpejo, daqui para cima, não têm fim. */
constexpr float kLongestNote = 8;

/** O que a força ou a tecla de uma nota muda nela; no meio, nada. */
struct Tracking {
    float middle = 0, pan = 0, x = 0, y = 0; // as mudanças vão de -1 a 1
};

/** As notas presas viram uma escada, uma a cada `time` passos. */
struct Arpeggio {
    enum Direction { Off, Up, Down, Bounce, Sticky, Random };
    enum { Auto, Sustain, Octaves }; // os três primeiros de `chord`; os outros são de kArpChords
    int direction = Off;
    float time = 1;   // em passos; em kLongestNote, a nota inteira
    float gate = 1;   // quanto de cada nota soa
    bool slide = false;
    int range = 1;    // oitavas
    int repeat = 1;   // quantas vezes antes de mudar de oitava
    int chord = Sustain;
};
/** Um acorde ou uma escala do arpejador; `title` separa os grupos da lista e `line` põe um traço antes. */
struct ArpChord {
    const char* name;
    int size;
    int notes[12];
    int group; // 0 os automáticos, 1 acordes, 2 escalas; negativo: depois de um traço
};
extern const ArpChord kArpChords[];
extern const int kArpChordCount;

/** Repete cada nota, mudando um pouco mais a cada vez. */
struct Echo {
    float feedback = 0; // volume de cada repetição: 0 desliga, 1 igual, até 2
    float pan = 0, x = 0, y = 0;
    float pitch = 0;    // semitons
    float time = 3;     // passos entre elas
    int count = 4;
    bool pingPong = false; // o panorama volta quando chega na ponta
    bool fat = false;      // as repetições soam juntas, aos pares, uma de cada lado
};

struct Channel {
    Instrument type = Instrument::Synth;
    float volume = 0.8f, pan = 0;
    int insert = 0;
    Wave wave = Wave::Saw;
    float attack = 0.005f, decay = 0.2f, sustain = 0.6f, release = 0.15f;
    float cutoff = 5000, resonance = 1;
    float detune = 8;              // synth, em cents
    float ratio = 2, amount = 3;   // FM: razão e intensidade da moduladora
    float damping = 0.5f;          // pluck: abafamento da corda
    float drive = 0.3f, length = 0.9f; // 808: distorção e duração em segundos
    // sampler
    SampleMode sampleMode = SampleMode::Whole;
    float sampleCutoff = kNoFilter;    // passa-baixa; em kNoFilter fica desligado
    float loopStart = 0, loopEnd = 0;  // frações do áudio; iguais: sem loop
    int slices = 0;                    // quantas fatias; a nota 60 + n toca a fatia n
    float slice[kMaxSlices] = {};      // onde cada uma começa, em fração do áudio
    // multisample: vários arquivos emendados num áudio só, cada um com a sua nota
    int zones = 0;                     // 0: um arquivo só
    float zoneStart[kMaxZones] = {};   // onde cada um começa, em fração do áudio
    int zoneRoot[kMaxZones] = {};      // a tecla em que ele toca no tom original
    // sampler granular: nuvem de pedacinhos
    float grainSize = 0.08f;           // segundos
    float grainPosition = 0.2f;        // de onde começa, em fração do áudio
    float grainScan = 0.5f;            // quanto a posição anda: 0 congela, 1 velocidade normal
    // synth
    float unison = 1;                  // 1 a 7 vozes desafinadas
    float noise = 0;                   // ruído misturado
    float shape = 0.5f;                // posição na wavetable
    int filterType = 0;                // um FilterKind; vale para qualquer instrumento
    float filterEnvelope = 0;          // -1 a 1: quanto o envelope abre o filtro
    float lfoRate = 4, lfoDepth = 0;
    int lfoTarget = 0;                 // 0 nada, 1 filtro, 2 afinação, 3 volume, 4 forma
    // órgão aditivo: força de cada harmônico
    float h2 = 0.6f, h3 = 0.4f, h4 = 0.3f, h6 = 0.2f;
    float tune = 0;   // afinação do canal, em semitons

    // ---- o que vale para qualquer instrumento ----
    Envelope envelopes[kTargets]; // na ordem de Target
    Lfo lfos[kTargets];
    float panOffset = 0, volumeOffset = 1, xOffset = 0, yOffset = 0; // somam-se aos outros; o volume é um botão de 0 a 2
    int polyphony = 0;            // quantas notas ao mesmo tempo; 0: quantas vierem
    bool mono = false, porta = false;
    bool fullPorta = true;        // as notas com portamento ignoram `gate`
    float portaTime = 0.5f;       // em passos
    float gate = kLongestNote;    // a maior duração de uma nota, em passos
    float shift = 0;              // atraso de cada nota da música, em passos
    Tracking byVelocity{0.5f}, byKey{60};
    int cutGroup = 0, cutBy = 0;  // cada nota corta os canais que são cortados pelo grupo dela; 0: nenhum
    Arpeggio arp;
    Echo echo;
    int root = 60, lowKey = 0, highKey = 127; // a nota do tom original e a faixa que toca
    float fine = 0;               // semitons, de -1 a 1
    bool keyFirst = false;        // a nota-base muda a tecla antes de escolher o arquivo do multisample
    // sampler
    float startOffset = 0;        // fração do áudio pulada
    bool loopOn = true, pingPong = false;
    int declick = 0;              // uma de kDeclicks
    bool midiThrough = false;     // o canal MIDI (ou a cor da nota) chega ao plugin
    float speed = 1;              // mais rápido e mais agudo, como uma fita
    float stretch = 0;            // duração em vezes a do arquivo, em qualquer tecla; 0: a tecla muda a duração
    float fit = 0;                // o andamento para o qual os dois foram calculados; 0: não o seguem
};
/** Como cada nota do sampler entra e sai sem estalo, em segundos. */
struct Declick {
    float in, out;
};
constexpr Declick kDeclicks[] = {{0, 0.01f}, {0.0003f, 0.01f}, {0.0003f, 0.02f}, {0.02f, 0.02f}, {0.1f, 0.1f}, {0.2f, 0.2f}};

/** Um controle de um instrumento, para a automação e os botões MIDI. */
using ChannelField = float& (*)(Channel&);

constexpr float kMostFine = 12; // o quanto uma nota pode ser desafinada
/** start e length em passos (1/16). */
struct Note {
    float start = 0, length = 1;
    int channel = 0, key = 60;
    float velocity = 0.8f;
    bool muted = false;
    float pan = 0;    // -1 esquerda, 1 direita
    float chance = 1; // probabilidade de tocar a cada volta
    float repeat = 0; // toca de novo a cada tantos passos, dentro da própria duração (0 = uma vez só)
    float fine = 0;   // ajuste da afinação, em semitons (até kMostFine para cada lado)
    // notas do mesmo grupo são escolhidas juntas na tela, e a cor separa as vozes (0 a 15)
    int group = 0, colour = 0;
    float release = 0.5f;       // 0 solta mais seco, 1 mais demorado; no meio não muda nada
    float modX = 0, modY = 0;   // filtro e ressonância só desta nota, de -1 a 1
    bool slide = false;         // não toca: leva as notas da mesma cor que estão soando até a tecla dela
    bool porta = false;         // começa na altura da nota anterior do canal
    bool step = false;          // só para a tela: feita nos passos do channel rack
};

/** Onde está a linha curva entre dois pontos: `part` e o resultado vão de 0 a 1. */
inline float bendCurve(float part, float curve) { return curve == 0 ? part : std::pow(part, std::pow(6.0f, curve)); }

/** Formato dos fades: reto ou suave (em S). Dois iguais, um saindo e outro entrando, somam sempre 1. */
enum class FadeCurve { Linear, Smooth };
inline float shapeFade(float x, FadeCurve curve) { return curve == FadeCurve::Smooth ? x * x * (3 - 2 * x) : x; }
/** Como um trecho de áudio entra ou sai. */
struct Fade {
    double seconds = 0;
    FadeCurve curve = FadeCurve::Linear;
    float tension = 0;   // -1 a 1: abre logo ou só no fim
    bool declick = true; // mesmo sem fade, dois milésimos para não estalar
    /** O volume a `t` segundos da ponta. */
    float level(double t) const {
        if (!(t < seconds)) return 1;
        return shapeFade(bendCurve(static_cast<float>(std::max(0.0, t) / seconds), -tension), curve);
    }
};

/** O som que está no segundo `from` do arquivo é ouvido no segundo `to` da linha do tempo dele. */
struct WarpPoint {
    double to = 0, from = 0;
};
/** Onde ler no arquivo para o instante `x`; os pontos vêm em ordem. */
inline double warped(const std::vector<WarpPoint>& points, double x) {
    if (points.empty()) return x;
    std::size_t low = 0, high = points.size();
    while (low < high) { // o primeiro ponto depois de x
        const std::size_t middle = (low + high) / 2;
        if (points[middle].to <= x) low = middle + 1;
        else high = middle;
    }
    if (low == 0) return points.front().from + (x - points.front().to);
    if (low == points.size()) return points.back().from + (x - points.back().to);
    const auto &a = points[low - 1], &b = points[low];
    return a.from + (x - a.to) * (b.from - a.from) / (b.to - a.to);
}

/** Um trecho de um arquivo de áudio tocando na música, pelo volume e insert de um canal. */
struct AudioRegion {
    int channel = 0;
    float start = 0;      // passo onde começa
    double offset = 0;    // segundos pulados no começo do arquivo
    double duration = 0;  // segundos que toca
    std::shared_ptr<const SampleData> sample;
    Fade in{}, out{};
    float gain = 1, pan = 0;
    float pitch = 0;      // semitons, sem mudar a duração
    bool reverse = false; // o trecho toca de trás para a frente
    // esticar em tempo real, sem mudar o tom
    double speed = 1;            // segundos do arquivo por segundo de música
    std::vector<WarpPoint> warp{}; // batidas movidas para a grade
};

/** O caminho de um ponto da automação até o próximo. */
enum class Bend { Single, Single2, Single3, Double, Double2, Double3, HalfSine, Smooth, Hold, Stairs, SmoothStairs, Pulse, Wave };
constexpr int kBends = 13;

struct AutomationPoint {
    float step = 0, value = 0;
    float curve = 0; // -1 a 1: entorta a linha até o próximo ponto (0 = reta); nas escadas e ondas, quantas são
    Bend bend = Bend::Single;
};

/** Quantos degraus ou voltas um trecho tem, de 1 a 64. */
inline int turnsOf(float curve) { return static_cast<int>(std::lround(std::pow(2.0f, 3 + 3 * std::clamp(curve, -1.0f, 1.0f)))); }
/** Quanto do caminho já foi andado em `x`, de 0 a 1; os dois vão de 0 a 1. */
inline float bent(float x, float curve, Bend shape) {
    const auto rise = [curve](float v) { // exponencial
        const float k = 6 * curve;
        return std::fabs(k) < 0.01f ? v : (std::exp(k * v) - 1) / (std::exp(k) - 1);
    };
    const auto smooth = [](float v) { return v * v * (3 - 2 * v); };
    const auto both = [x](auto&& half) { return x < 0.5f ? 0.5f * half(2 * x) : 1 - 0.5f * half(2 - 2 * x); };
    const float turns = static_cast<float>(turnsOf(curve)), turn = x * turns, part = turn - std::floor(turn);
    switch (shape) {
        case Bend::Single2: return smooth(bendCurve(x, curve));
        case Bend::Single3: return rise(x);
        case Bend::Double: return both([curve](float v) { return bendCurve(v, curve); });
        case Bend::Double2: return x < 0.5f ? 0.5f * bendCurve(2 * x, curve) : 0.5f + 0.5f * bendCurve(2 * x - 1, curve);
        case Bend::Double3: return both(rise);
        case Bend::HalfSine: return 0.5f - 0.5f * std::cos(kPi * bendCurve(x, curve));
        case Bend::Smooth: return smooth(x);
        case Bend::Hold: return x < 1 ? 0.0f : 1.0f;
        case Bend::Stairs: return x < 1 ? std::floor(turn) / turns : 1.0f;
        case Bend::SmoothStairs: return x < 1 ? (std::floor(turn) + smooth(part)) / turns : 1.0f;
        case Bend::Pulse: return x < 1 && part < 0.5f ? 0.0f : 1.0f;
        case Bend::Wave: return x < 1 ? 0.5f - 0.5f * std::cos(2 * kPi * turn) : 1.0f;
        default: return bendCurve(x, curve);
    }
}
/** O valor da linha naquele passo; antes do primeiro ponto e depois do último, ela fica parada. */
inline float valueAt(const std::vector<AutomationPoint>& points, double step) {
    if (points.empty()) return 0;
    // busca binária, porque uma onda tem milhares de pontos
    const auto next = std::upper_bound(points.begin(), points.end(), step, [](double at, const AutomationPoint& p) { return at < p.step; });
    if (next == points.begin()) return next->value;
    const auto& a = *(next - 1);
    if (next == points.end()) return a.value;
    const double length = static_cast<double>(next->step) - a.step;
    const float x = length > 0 ? static_cast<float>(std::clamp((step - a.step) / length, 0.0, 1.0)) : 1.0f;
    return a.value + (next->value - a.value) * bent(x, a.curve, a.bend);
}
/** Um pedaço de uma linha de automação que toca num lugar da música. */
struct AutomationWindow {
    float start = 0, length = 0;
    float skip = 0; // passos da linha antes dele
};

/** Um movimento automático no lugar dos pontos. Vale também no modo Pattern e com a música parada. */
enum class Modulator { None, Sine, Triangle, Ramp, Square, Random, Follower };

/** O que os números de uma automação são: o valor do controle ou a posição do botão dele, que segue uma curva. */
enum class Scale { Value, Volume, EqFrequency };

/** Um controle que muda ao longo da música, em linha reta (ou curva) entre os pontos. */
struct Automation {
    int insert = 0; // em controles de instrumento (slot -2), o canal
    int slot = -1; // -1: o próprio insert (um StripControl); -2: um instrumento; senão, o efeito naquela posição
    int param = 0; // do efeito, ou um SlotControl
    float rest = 0; // valor com a música parada
    std::vector<AutomationPoint> points; // em ordem de passo
    std::vector<AutomationWindow> windows; // em ordem; sem nenhuma, os pontos valem na música toda. Entre uma e outra o valor fica parado
    ChannelField field = nullptr; // instrumento: qual controle (nulo: param 0 = volume, 1 = pan)
    Modulator modulator = Modulator::None;
    float period = 16;       // do LFO, em passos
    float low = 0, high = 1; // entre quais valores o modulador anda
    int source = 0;          // seguidor: o insert cujo volume ele acompanha
    Scale scale = Scale::Value; // de `rest`, dos pontos e de `low` e `high`
    float follow = 0;        // uso interno
    // uso interno do motor: o último valor aplicado
    float applied = 0;
    bool isApplied = false;
};

/** Quando a música chega em `at`, segue em `to`; com `to` negativo, ela pausa ali. */
struct Jump {
    float at = 0, to = 0;
};

struct Sequence {
    std::vector<Note> notes; // o motor ordena por start
    float length = 16;
    Meter meter;
    std::vector<TempoChange> tempo; // mudanças de BPM; antes da primeira vale setTempo()
    std::vector<MeterChange> meters; // mudanças de compasso; antes da primeira vale `meter`
    float loopStart = 0, loopEnd = 0; // trecho repetido; só vale se loopEnd > loopStart
    float restart = 0;                // para onde volta quando chega ao fim
    std::vector<Jump> jumps;          // em ordem; não valem dentro do trecho repetido
    std::vector<AudioRegion> audio;
    std::vector<Automation> automation;
};

struct SampleHolder { std::shared_ptr<const SampleData> data; };

class Engine {
public:
    /** Chame antes de iniciar o áudio (ou com ele parado). */
    explicit Engine(float sampleRate);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // ---- thread de controle ----
    // Todos devolvem false se a fila estiver cheia; tente de novo depois.
    bool setTempo(float bpm);
    bool setChannel(int index, const Channel& channel);
    /** Áudio do Sampler naquele canal (nullptr remove). Trocar corta as notas que o usavam. */
    bool setSample(int channel, std::shared_ptr<const SampleData> sample);
    /** Toca um áudio uma vez, direto na saída, sem usar canal (nullptr para). Para ouvir antes de importar. `from`: de que
        ponto dele, de 0 a 1. */
    bool audition(std::shared_ptr<const SampleData> sample, float from = 0);
    /** O insert por onde passam a prévia do Browser e o metrônomo; 0 = direto na saída. */
    void setSideInserts(int audition, int click) {
        auditionInsert_.store(audition, std::memory_order_relaxed);
        clickInsert_.store(click, std::memory_order_relaxed);
        replan(); // um insert sem nada ligado fica fora da conta até alguém usar
    }
    /** Como ler os áudios fora do tom deles: um lugar de kReadPoints. */
    void setQuality(int quality) { read_.choose(quality); }
    /** Ao tocar ou pular para o meio de uma nota, ela soa dali; e se os plugins recomeçam do zero nessas horas. */
    void setTransport(bool cutNotes, bool resets) {
        cutNotes_.store(cutNotes, std::memory_order_relaxed);
        resets_.store(resets, std::memory_order_relaxed);
    }
    /** Escolhas do projeto. Depois de mudar a lei do panorama, mande de novo os canais e os inserts. */
    void setPanLaw(bool flat) { flatPan_.store(flat, std::memory_order_relaxed); }
    void setFastCut(bool on) { fastCut_.store(on, std::memory_order_relaxed); }
    /** O volume com que ele toca (1 = como no arquivo). */
    void setAuditionGain(float gain) { auditionGain_.store(gain, std::memory_order_relaxed); }
    /** Até onde esse áudio já tocou, de 0 a 1, ou -1 quando nenhum está tocando. */
    float auditionPlace() const { return auditionPlace_.load(std::memory_order_relaxed); }
    /** O instrumento externo daquele canal (nullptr remove). Só toca se o tipo for External. */
    bool setGenerator(int channel, std::unique_ptr<Generator> generator);
    /** O canal deixou de existir: corta as notas dele e solta o sample. */
    bool clearChannel(int channel);
    bool setInsert(int index, float volume, float pan);
    /** Muda deslizando: girar um botão não estala. */
    bool setEq(int index, const EqCurve& eq);
    bool setEffect(int insert, int slot, std::unique_ptr<Effect> effect); // nullptr remove
    /** Ajusta um parâmetro sem recriar o efeito (o rabo do reverb continua). */
    bool setEffectParam(int insert, int slot, int param, float value);
    bool setEffectBypass(int insert, int slot, bool bypassed);
    /** Desliga ou religa todos os efeitos do insert de uma vez, sem mudar o botão de cada um. */
    bool setEffectsOn(int insert, bool on);
    /** Quanto do efeito se ouve: 0 só o som de antes dele, 1 só o som dele. */
    bool setEffectMix(int insert, int slot, float mix);
    /**
     * Fase invertida, lados trocados e largura do estéreo daquele insert. `separation` vai de -1 (mais
     * aberto) a 1 (mono); 0 não mexe.
     */
    bool setShape(int insert, bool invert, bool swap, float separation);
    /** Muda um efeito de posição na cadeia, deslocando os que estão no meio. */
    bool moveEffect(int insert, int from, int to);
    /** Troca todas as ligações do mixer de uma vez. Recusa (false) ligações inválidas ou em ciclo. */
    bool setRouting(const Routing& routing);
    /** Só o volume de uma ligação que já existe. */
    bool setRouteLevel(int from, int to, float level);
    /** Silencia também as ligações antes do fader (o volume já é zerado por setInsert). */
    bool setMute(int insert, bool muted);
    /** O insert que o "Atual" (kCurrent) ouve; -1: nenhum. */
    bool setCurrent(int insert);
    /**
     * Atraso manual do insert, em amostras: positivo atrasa o som dele, negativo atrasa o de todos os
     * outros. Soma-se à compensação automática.
     */
    bool setDelay(int insert, int samples, LatencyBypass bypass = LatencyBypass::Never);
    /** Se os outros caminhos esperam pelos plugins que atrasam o som (ligado no começo). */
    bool setCompensation(bool automatic);
    /** Se as automações também esperam, para chegarem junto com o som (ligado no começo). */
    bool setLateAutomation(bool on);
    /** Está gravando? Para os inserts que ignoram a compensação nessa hora. */
    bool setRecording(bool on);
    /** Quanto o som do insert chega atrasado por causa dos plugins, em amostras. */
    int latencyOf(int insert) const { return delays_.leaves[static_cast<std::size_t>(insert)]; }
    /**
     * Manda o insert também para um par de saídas da placa (-1: só pelas ligações dele). `together`: espera
     * pelos plugins que atrasam os outros, para sair junto com o Master.
     */
    bool setDevice(int insert, int pair, bool together = true);
    /** De que canais da placa o insert ouve (-1: de nenhum) e se eles passam pelo mixer. */
    bool setInput(int insert, int left, int right, bool heard);
    /**
     * Copia o som do insert para `tap`, tirado de `where`, enquanto a música anda; com `always`,
     * parada também. nullptr para. `tap` precisa viver mais que o motor.
     */
    bool record(int insert, Tap* tap, Pickup where = Pickup::Eq, bool always = false);
    /** Com a thread de áudio parada: ela já aplicou tudo o que foi pedido? */
    bool settled() const { return commands_.empty(); }
    bool setSequence(std::unique_ptr<Sequence> sequence);
    /**
     * Marca a troca para a próxima divisão de `grid` passos (0 = já). A sequência nova começa
     * do início. Parado, troca na hora. Uma nova chamada substitui a que estava esperando.
     */
    /** Com `legato`, a sequência nova continua do mesmo ponto da volta em vez de recomeçar. */
    bool queueSequence(std::unique_ptr<Sequence> sequence, float grid, bool legato = false);
    /** Quantas trocas marcadas já aconteceram. */
    int switches() const { return switches_.load(std::memory_order_relaxed); }
    /** Com `countIn`, dá esse tanto de compassos de cliques antes de a música começar. */
    bool play(int countIn = 0);
    bool stop();
    /** Move o cursor de reprodução (em passos). */
    bool seek(float step);
    /** Tocando: quando a música chegar ao passo `at`, segue de `to`. Um pedido novo, seek() ou stop() o substituem. */
    bool jumpWhen(float at, float to);
    bool trigger(int channel, int key, float velocity, float seconds);
    // Teclado ao vivo: a nota dura até a tecla ser solta. `midi` é o canal MIDI (1 a 16); no MPE cada
    // nota vem num canal, e o que chega no canal 1 vale para todas.
    /** `fine`: semitons fora da tecla. */
    bool noteOn(int channel, int key, float velocity, int midi = 1, float fine = 0);
    bool noteOff(int key, int midi = 1);
    bool pitchBend(float semitones, int midi = 1);
    /** Aftertouch de 0 a 1: aumenta o volume da nota. `key` -1 vale para todas as do canal MIDI. */
    bool pressure(float value, int key = -1, int midi = 1);
    bool modWheel(float value); // vibrato nas notas tocadas ao vivo
    bool sustainPedal(bool down);
    bool allNotesOff();
    bool pluginMidi(int channel, int status, int data1, int data2);
    /** Clique em cada tempo enquanto toca, mais forte no começo do compasso. Não passa pelo mixer. */
    bool setMetronome(bool on);
    /** Som do clique (0 bip, 1 tique, 2 pulso, 3 chimbal, 4 cowbell) e volume (0 a 1). */
    bool setClickSound(int sound, float volume);
    /** Mede quanto tempo cada efeito gasta (desligado, não custa nada). */
    void measure(bool on) { measuring_.store(on, std::memory_order_relaxed); }
    /** Nanossegundos gastos por aquele efeito desde a última chamada. */
    std::uint32_t takeCost(int insert, int slot) {
        return cost_[static_cast<std::size_t>(insert)][static_cast<std::size_t>(slot)].exchange(0, std::memory_order_relaxed);
    }
    /** Só com o áudio travado: corta tudo o que soa, até a cauda dos reverbs e delays. */
    void silence();
    /** Libera objetos que a thread de áudio já largou e acompanha os plugins que mudam de atraso. Chame periodicamente. */
    void collectGarbage();
    /** Só sem áudio rodando: aplica já tudo o que foi pedido, para caber mais na fila. */
    void flush();
    /** Só fora da thread de áudio, com o motor parado: avisa cada nota que começa, já arpejada e repetida. */
    std::function<void(const Note&)> onNote;

    float position() const { return position_.load(std::memory_order_relaxed); }
    /** A contagem inicial está em andamento? A posição só anda depois dela. */
    /**
     * Só na thread de áudio, logo depois de process(): em que amostra daquele bloco a música
     * já estava andando (parado ou na contagem). Igual ao tamanho do bloco se não estava.
     */
    int songFrom() const { return songFrom_; }
    bool countingIn() const { return countingIn_.load(std::memory_order_relaxed); }
    /** A música chegou a um marcador de pausa desde a última chamada? Ela fica parada ali até play(). */
    bool pausedItself() { return paused_.exchange(false, std::memory_order_relaxed); }
    /** Maior pico desde a última chamada (para medidores). */
    /** Copia o som que sai daquele insert para `tap`; -1 desliga. `tap` precisa viver mais que o motor. */
    void setTap(Tap* tap, int insert);
    float takePeak(int insert) {
        const auto p = takePeaks(insert);
        return std::max(p.left, p.right);
    }
    struct Peaks {
        float left = 0, right = 0;
    };
    Peaks takePeaks(int insert) {
        auto& p = peaks_[static_cast<std::size_t>(insert)];
        return {p[0].exchange(0, std::memory_order_relaxed), p[1].exchange(0, std::memory_order_relaxed)};
    }
    /** O quanto o limiter de proteção mais abaixou a saída principal desde a última chamada; 1: nada. */
    float takeLimit() { return lowest_.exchange(1, std::memory_order_relaxed); }
    float sampleRate() const { return sampleRate_; }
    int activeVoices() const { return voiceCount_.load(std::memory_order_relaxed); }
    /** Este canal está soando agora? */
    bool sounding(int channel) const { return (sounding_[static_cast<std::size_t>(channel / 64)].load(std::memory_order_relaxed) >> (channel % 64) & 1) != 0; }

    // ---- thread de áudio ----
    /** Antes de process(): o que a placa captou neste bloco (o microfone), um ponteiro por canal. */
    void hear(const float* const* inputs, int count) {
        in_ = inputs;
        ins_ = count;
    }
    /** Antes de process(): os outros pares de saídas da placa, zerados; o motor soma neles. O par 0 é o de process(). */
    void playTo(float* const* outputs, int pairs) {
        out_ = outputs;
        outs_ = pairs;
    }
    void process(float* left, float* right, int frames);

private:
    const float* const* in_ = nullptr;
    float* const* out_ = nullptr;
    int ins_ = 0, outs_ = 0, offset_ = 0;
    struct Plan;
    struct Command {
        enum class Type { Tempo, Channel, Insert, Eq, Shape, Effect, Param, Bypass, Chain, Mix, Move, Sample, Clear, Sequence, Play, Stop, Trigger, Seek, JumpWhen, Metronome, ClickSound, Plan, RouteLevel, Mute, Current, LateAutomation, Recording, Device, Input, Record, Generator, Queue, Audition, NoteOn, NoteOff, Bend, Pressure, ModWheel, Pedal, NotesOff, PluginMidi } type;
        int index = 0, slot = 0, key = 0;
        float a = 0, b = 0, c = 0;
        zest::Channel channel{};
        zest::Effect* effect = nullptr;
        zest::Sequence* sequence = nullptr;
        struct SampleHolder* sample = nullptr;
        Plan* plan = nullptr;
        zest::Generator* generator = nullptr;
        EqCurve eq = flatEq();
        zest::Tap* tap = nullptr;
    };
    // O áudio nunca solta a última referência: devolve o "porta-sample" para o controle apagar.
    struct Garbage {
        zest::Effect* effect = nullptr;
        zest::Sequence* sequence = nullptr;
        struct SampleHolder* sample = nullptr;
        Plan* plan = nullptr;
        zest::Generator* generator = nullptr;
    };
    /** Segura um som por algumas amostras, para dois caminhos chegarem juntos. */
    struct DelayLine {
        std::vector<float> left, right; // do tamanho exato da espera
        std::size_t at = 0;
        int quiet = 0; // amostras seguidas de silêncio guardadas
        bool empty() const { return quiet >= static_cast<int>(left.size()); }
        /** Troca o som que chega pelo de antes; com `through`, só o guarda. Falso se saiu silêncio. */
        bool process(float* l, float* r, int frames, bool through = false);
    };
    /** Quem precisa esperar, e quanto. Calculado fora do áudio. */
    struct Delays {
        struct Wait {
            enum Kind { Direct, Late, Path, Key, Dry, Device } kind = Direct;
            int insert = 0, other = 0; // `other`: o destino da ligação ou o slot
            int samples = 0;
            bool sameUse(const Wait& w) const { return kind == w.kind && insert == w.insert && other == w.other; }
        };
        std::vector<Wait> waits;                                                // na ordem dos inserts
        std::vector<int> arrives = std::vector<int>(kStrips), leaves = arrives; // atraso acumulado na entrada e na saída
        std::vector<bool> used = std::vector<bool>(kStrips);                    // os inserts que podem ter som
    };
    /** As ligações do mixer prontas para o áudio usar, com as linhas de atraso já do tamanho certo. */
    struct Plan {
        struct Path {
            int to = 0;
            bool pre = false;
            Smoothed level;
            DelayLine* line = nullptr;
        };
        struct Key {
            int slot = 0, source = 0;
            DelayLine* line = nullptr;
        };
        struct Dry {
            int slot = 0;
            DelayLine* line = nullptr;
        };
        struct Strip {
            std::vector<Path> paths;
            std::vector<Key> keys;
            std::vector<Dry> dries;
            DelayLine* direct = nullptr; // do que nasce no próprio insert
            DelayLine* late = nullptr;   // o atraso manual
            DelayLine* device = nullptr;
            int arrives = 0, leaves = 0;
            bool silent = false, live = false; // `live`: ignora a compensação gravando ou parado
        };
        std::vector<Strip> strips = std::vector<Strip>(kStrips);
        std::vector<int> order; // só os inserts que podem ter som
        std::vector<Delays::Wait> waits;
        std::vector<DelayLine> lines; // uma por espera
    };

    std::atomic<const PianoBank*> piano_{nullptr};
    /** Quanto os envelopes e LFOs estão mexendo numa nota. */
    struct Moves {
        float pan = 0, level = 1, x = 0, y = 0, semitones = 0;
    };
    struct Voice {
        bool active = false;
        int channel = 0;
        Instrument type = Instrument::Synth;
        float velocity = 0, freq = 0, ratio = 1;
        long age = 0, gate = 0;
        float envelope = 0, releaseLevel = 0;
        Oscillator osc1, osc2;
        Oscillator stack[7]; // uníssono
        Biquad filter;
        Noise noise;
        const SampleData* sample = nullptr;
        const SampleData* sample2 = nullptr; // piano: a camada mais forte, misturada com a outra
        float mix2 = 0;
        double samplePosition = 0, sampleStep = 0;
        double sampleEnd = 0, loopFrom = 0, loopTo = 0; // em amostras do arquivo
        float pan = 0;
        int key = 60;   // instrumento externo: a nota que precisa ser solta
        int period = 0; // pluck: tamanho da linha de atraso
        float modPhase = 0;
        // nota tocada ao vivo (midi 0 = nota da música)
        int midi = 0;
        bool down = false; // a tecla ainda está apertada
        float writtenAt = -1, writtenLength = 0; // nota da música: onde ela começa e quanto dura na sequência, em passos
        float baseFreq = 0, baseRatio = 1, baseVelocity = 0;
        double baseSampleStep = 0;
        float keyPressure = 0;
        // ajustes da própria nota
        int colour = 0, port = 0; // port: o canal MIDI mandado ao plugin
        float releaseScale = 1, modX = 0, modY = 0;
        float glideFrom = 0, glideTo = 0, glide = 0; // em semitons
        long glideAge = 0, glideLength = 0;
        int choke = 0, chokeLength = 0; // cortada por outra nota: amostras até o silêncio
        // o que o canal faz com a nota
        long hold = 0;                 // amostras até ser solta; com o envelope de volume, `gate` não acaba
        float steps[2] = {};           // passos desde o começo: a 120 BPM e no andamento da música
        float freed[2] = {-1, -1};     // quando foi solta, nas mesmas medidas
        Moves now;                     // onde os envelopes e LFOs estavam no fim da última fatia
        float extraX = 0, extraY = 0, tuned = 0;
        VoiceFilter shaper;
        float shapedX = -1, shapedY = -1;
        FilterKind shapedKind = FilterKind::Fast;
        bool shaping = false;
        int source = 0, echo = 0;      // a tecla que a pediu e qual das repetições ela é
        double direction = 1;          // sampler: indo ou voltando
        double fileFrom = 0;           // sampler: onde a nota começa, em amostras do arquivo
        double stretch = 1;            // sampler: a duração, no andamento em que a nota começou
    };
    struct Strip {
        Smoothed left, right;
        FineBiquad filters[2][kEqBands];
        EqCurve eq = flatEq(), wanted = flatEq(); // o de agora e o pedido: um desliza até o outro
        bool eqOn = false, eqMoving = false;
        std::array<zest::Effect*, kSlots> effects{};
        std::array<bool, kSlots> bypass{};
        std::array<Smoothed, kSlots> mix{};
        std::array<float, kSlots> mixWanted{};  // o do botão
        std::array<bool, kSlots> hushed{};      // calado por uma automação: continua rodando, para voltar sem estalo
        bool chain = true; // os efeitos ligados, todos
        int running = 0;   // quantos efeitos estão tocando
        std::array<float, kBlock> bufferL{}, bufferR{};
        float volume = 1, pan = 0;
        Smoothed audible; // 0 quando mudo; vale para as ligações antes do fader
        bool invert = false, swap = false;
        Smoothed separation;
        int device = -1;                     // o par de saídas da placa
        int inLeft = -1, inRight = -1;       // os canais da placa que ele ouve
        bool heard = false;                  // e se eles passam pelo mixer
        zest::Tap* recorder = nullptr;
        Pickup pickup = Pickup::Eq;
        bool recordAlways = false;
        float ringing = 0;  // o maior som que saiu do equalizador na fatia passada
        int turn = 0;       // o último plano em que ele entrou
        bool fed = false;   // chegou som nesta fatia
        bool dirty = false; // o que ficou nos buffers da fatia passada precisa ser apagado
        void count() {
            running = 0;
            for (std::size_t e = 0; e < effects.size(); ++e) running += chain && effects[e] && !bypass[e];
        }
        /** Volta de fora do plano: recomeça do silêncio, com os botões já no lugar. */
        void wake() {
            bufferL.fill(0);
            bufferR.fill(0);
            for (auto* knob : {&left, &right, &audible, &separation}) knob->snap(knob->target);
            for (auto& level : mix) level.snap(level.target);
            for (auto& side : filters)
                for (auto& band : side) band.reset();
        }
        void setMix(int slot, bool snap) {
            const auto e = static_cast<std::size_t>(slot);
            mix[e].target = hushed[e] ? 0.0f : mixWanted[e];
            if (snap) mix[e].snap(mix[e].target);
        }
    };
    /** Uma nota presa no arpejador. */
    struct Held {
        Note note;
        double until = 0; // passo em que acaba; as do teclado não têm
        int midi = 0;
        double next = 0;  // acordes prontos: cada nota tem o próprio relógio
        int turn = 0;
    };
    struct ChannelState {
        zest::Channel config;
        Smoothed left, right;
        bool used = false;
        int lastKey = -1; // a última nota que tocou, para o portamento
        // refeito quando `config` muda
        EnvelopeSteps envelopes[kTargets];
        LfoSteps lfos[kTargets];
        bool moves = false;    // algum envelope ou LFO ligado
        bool filtered = false; // o filtro do canal faz alguma coisa
        std::vector<Held> held;
        double arpNext = 0;
        int arpTurn = 0;
        SampleHolder* sample = nullptr;
        zest::Generator* generator = nullptr;
    };

    /** Uma nota que ainda vai começar (um eco), ou o aviso de que a tecla dela foi solta. */
    struct Later {
        double at = 0;
        std::uint32_t order = 0;
        Note note;
        long samples = 0;
        int midi = 0, echo = 0;
        bool shifted = false, off = false;
        bool operator<(const Later& o) const { return at > o.at || (!(at < o.at) && order > o.order); } // a primeira no topo
    };

    bool send(const Command& command);
    bool sendTo(Command::Type type, int insert, int slot = 0, int key = 0, float a = 0, float b = 0);
    void sweep();
    void applyCommands();
    void prepareChannel(ChannelState& state, bool snap);
    /** Uma nota que começa agora: faixa de teclas e arpejador. */
    void enter(const Note& note, long samples, int midi);
    /** A nota já arpejada: duração máxima e ecos. */
    void sound(const Note& note, long samples, int midi);
    void schedule(const Later& later);
    void arpeggiate();
    void arpNote(ChannelState& state, Held& from, int key, double steps);
    void expireArps();
    void playLater();
    /** O passo da próxima nota do arpejador ou dos ecos. */
    double nextEvent() const;
    void forgetNotes();
    Moves movesOf(const Voice& voice, const ChannelState& state) const;
    /** Ajusta o filtro da nota; `octaves` é o que só o sintetizador soma. Falso: não há o que filtrar. */
    bool tuneFilter(Voice& voice, const Channel& config, const Moves& moves, float octaves);
    void choke(Voice& voice);
    std::vector<Later> later_;
    std::uint32_t laterOrder_ = 0;
    int held_ = 0; // notas presas em todos os arpejadores
    double clock_ = 0;                 // passos desde sempre
    double stepsPerSample_ = 0;
    /** Com `live`, põe cada controle automatizado no valor do passo atual; sem, no valor de repouso. */
    void automate(bool live);
    void setAutomated(const Automation& lane, float value, bool snap);
    float modulate(Automation& lane, bool live);
    std::vector<float> stripLevel_ = std::vector<float>(kStrips); // pico da última fatia, para o seguidor de volume
    void forgetChannel(int channel);
    /** Alguém mexeu no insert: a automação dele precisa se impor de novo. */
    void forgetAutomated(int insert);
    bool automating_ = false;
    void skipToStep();
    void moved();
    void resumeNotes();
    void renderAudition(float* left, float* right, int frames);
    void renderClick(float* left, float* right, int frames);
    void click(bool strong);
    void followTempo(float bpm);
    Voice* startVoice(const Note& note, long samples, int midi, int echo = 0);
    void slideTo(const Note& note, long samples);
    /** Devolve o canal esquerdo; `right` só difere dele no Sampler estéreo. */
    void startPiano(Voice& v, int key, float velocity);
    float renderPiano(Voice& v, float& right);
    float renderVoice(Voice& voice, float& right);
    bool renderStretched(const Voice& voice, bool looping, float& left, float& right) const;
    float renderMono(Voice& voice);
    float renderSynth(Voice& voice);
    void renderGrains(Voice& voice, const Channel& config, float& left, float& right);
    bool sendSequence(std::unique_ptr<zest::Sequence> sequence, float grid, bool legato = false);
    void adopt(zest::Sequence* next);
    void shortenVoices();
    void dropPending();
    void takePending();
    void dropSample(int channel);
    void dropGenerator(int channel);
    /** Cala uma voz; num instrumento externo, solta a nota dele. */
    void release(Voice& voice, int offset = 0);
    void letGo(Voice& voice); // tecla solta: começa o release
    void shapeLive(Voice& voice); // aplica bend, vibrato e aftertouch
    std::array<float, 17> bend_{}, pressure_{};
    float modWheel_ = 0;
    bool pedal_ = false;
    double vibratoPhase_ = 0;
    float envelopeOf(Voice& voice, const Channel& config);
    Noise dice_; // sorteia as notas com probabilidade
    void renderSlice(float* left, float* right, int frames);
    void mixAudio(int frames);

    // ---- mixer (mixer.cpp), na thread de controle ----
    /** O que o motor já recebeu, para calcular as esperas sem perguntar ao áudio. */
    struct Known {
        std::array<zest::Effect*, kSlots> effects{};
        std::array<bool, kSlots> bypass{};
        bool chain = true;
        int delay = 0;
        LatencyBypass live = LatencyBypass::Never;
        int device = -1;
        bool together = true; // a saída da placa espera pelos outros
        bool input = false, watched = false; // ouve a placa; alguém ouve o que sai dele
    };
    std::vector<Known> known_ = std::vector<Known>(kStrips);
    zest::Routing routing_;
    std::vector<int> order_;
    Delays delays_;
    std::vector<int> channelInsert_ = std::vector<int>(kMaxChannels, -1);
    int coming_ = -1; // o insert para onde um canal está indo
    bool automatic_ = true, stale_ = false; // `stale_`: o plano novo não coube na fila
    Delays delaysNow() const;
    /** Recalcula as esperas e, se mudaram, manda o plano novo. */
    bool replan(bool routed = false);
    bool watch(int insert);

    // ---- mixer, na thread de áudio ----
    void adopt(Plan* next);
    void clearStrips();
    void mixStrips(float* left, float* right, int frames);
    void mixStrip(int index, int frames);
    void runEffects(int index, float* l, float* r, int frames);
    void runEq(Strip& strip, float* l, float* r, int frames);
    void tuneEq(Strip& strip, bool snap);
    void takeInputs(int frames);
    void sendOut(int index, const float* l, const float* r, int frames);
    /** Entrega ao gravador do canal o som daquele ponto; a entrada que não se ouve vai junto, sem efeitos. */
    void capture(const Strip& strip, Pickup where, const float* l, const float* r, int frames);
    const float* input(int channel) const { return in_ != nullptr && channel >= 0 && channel < ins_ ? in_[channel] + offset_ : nullptr; }
    float *mainL_ = nullptr, *mainR_ = nullptr;
    /** Toma o valor de um controle do canal, vindo de uma automação. */
    void setStripControl(int insert, int control, float value, bool snap);
    /** Quantos passos o som daquele efeito (-1: do canal) chega atrasado ali. */
    double lateSteps(int insert, int slot) const;
    Plan* plan_ = nullptr;
    int turn_ = 1, current_ = -1;
    bool lateAutomation_ = true, recording_ = false, rolling_ = false;
    std::vector<float> outLimit_ = std::vector<float>(64, 1.0f); // o limiter de cada par de saídas da placa
    std::atomic<float> lowest_{1};
    std::array<float, kBlock> keyL_{}, keyR_{};

    const float sampleRate_;
    SpscQueue<Command, 1024> commands_;
    SpscQueue<Garbage, 1024> garbage_;
    SampleHolder* audition_ = nullptr;
    double auditionAt_ = 0;
    std::atomic<float> auditionGain_{0.8f}, auditionPlace_{-1};
    std::atomic<int> auditionInsert_{0}, clickInsert_{0};
    std::atomic<bool> cutNotes_{false}, resets_{false}, flatPan_{false}, fastCut_{false};
    bool resuming_ = false; // acabou de tocar ou pular: as notas já começadas ainda não entraram
    Reader read_;

    // de tamanho fixo desde a criação; fora do objeto para um motor caber em qualquer pilha
    std::vector<ChannelState> channels_ = std::vector<ChannelState>(kMaxChannels);
    std::vector<Strip> strips_ = std::vector<Strip>(kStrips);
    std::vector<Voice> voices_ = std::vector<Voice>(kVoices);
    std::array<float, kBlock> voiceBuffer_{}, voiceRight_{};
    std::array<std::vector<float>, kVoices> strings_; // uma linha de atraso por voz, para o pluck
    zest::Sequence* sequence_ = nullptr;
    zest::Sequence* pending_ = nullptr; // espera a hora de entrar
    double pendingGrid_ = 0;
    bool pendingLegato_ = false;
    std::atomic<int> switches_{0};
    std::array<float, kBlock> sendL_{}, sendR_{}, preL_{}, preR_{}, dryL_{}, dryR_{};
    std::atomic<bool> measuring_{false};
    std::vector<std::array<std::atomic<std::uint32_t>, kSlots>> cost_ = std::vector<std::array<std::atomic<std::uint32_t>, kSlots>>(kStrips);
    bool started_ = false; // já gerou som? antes disso, os faders vão direto para a posição
    std::size_t nextNote_ = 0;
    bool playing_ = false;
    double step_ = 0;
    double onceAt_ = -1, onceTo_ = 0; // o salto pedido por jumpWhen(); -1: nenhum
    float bpm_ = 128;
    float effectsBpm_ = 128;     // o tempo que os efeitos sincronizados estão usando
    int songFrom_ = 0;
    bool mixingAudio_ = false; // esta fatia toca os trechos de áudio
    double countSteps_ = 0, countDone_ = 0; // contagem inicial: tamanho e quanto já passou
    bool metronome_ = false;
    std::atomic<Tap*> tap_{nullptr};
    std::atomic<int> tapInsert_{-1};
    double clickPhase_ = 0, clickPhase2_ = 0;
    float clickNoise_ = 0;
    float clickFrequency_ = 0, clickLevel_ = 0, clickVolume_ = 0.5f;
    int clickSound_ = 0;
    float limiterGain_ = 1;

    std::atomic<float> position_{0};
    std::atomic<bool> countingIn_{false}, paused_{false};
    std::vector<std::array<std::atomic<float>, 2>> peaks_ = std::vector<std::array<std::atomic<float>, 2>>(kStrips);
    std::atomic<int> voiceCount_{0};
    std::array<std::atomic<std::uint64_t>, kMaxChannels / 64> sounding_{}; // um bit por canal com vozes
};

} // namespace zest
