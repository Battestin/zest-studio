// As ferramentas de notas do Piano roll: quantizar, picar, arpejar, dedilhar, sortear... Sem interface, para poder ser
// testado sozinho. Todas seguem a mesma regra: recebem as notas do pattern e quais estão escolhidas (nenhuma = todas as
// do canal), mudam a lista e devolvem as que ficaram escolhidas.
#pragma once
#include "Editing.hpp"
#include <array>

namespace tools {
using edit::Notes;
using edit::Selection;

constexpr float kTick = 1.0f / 24;       // um passo tem 24 tiques
constexpr float kUsual = 100 / 127.0f;   // a força de uma nota comum
constexpr size_t kMaxNotes = 8192;       // o que cabe num pattern
constexpr int kNoScale = 2;              // o "(nenhum)" de zest::kArpChords, a lista de acordes e escalas das ferramentas

/** Onde a ferramenta trabalha. Tudo em passos. */
struct Place {
    int channel = 0;
    float snap = 1; // 0: sem grade
    float beat = 4, bar = 16;
    float whole = 16;         // o tamanho do pattern
    float from = 0, to = 0;   // o tempo escolhido na régua; iguais: nada escolhido
    float tempo = 120;
    bool chosen() const { return to > from + 0.001f; }
};

/** Os seis níveis de uma nota, na ordem dos botões. */
enum Level { Pan, Velocity, Release, ModX, ModY, Fine, kLevels };
using Levels = std::array<float, kLevels>;
/** O nível de 0 a 1 (nos que têm dois lados, 0,5 é o meio), como trocá-lo e o valor de fábrica. */
float levelOf(const zest::Note& note, int which);
void setLevel(zest::Note& note, int which, float value);
float usualLevel(int which);

/** As notas em que a ferramenta trabalha: as escolhidas ou, sem nenhuma, todas as do canal. */
Selection targets(const Notes& notes, const Selection& chosen, int channel);
/** Um número de grupo que nenhuma nota usa. */
int freeGroup(const Notes& notes);
/** Tensão: curva de 0 a 1 que sobe mais depressa no começo (positivo) ou no fim (negativo). */
float bend(float x, float amount);

/**
 * Um modelo de ritmo, de corte ou de arpejo: notas comuns, lidas de um jeito especial. A altura conta a partir do C5 e a
 * cor diz o papel da nota: verde corta, azul fica inteira, rosa não muda de oitava e amarela marca o tamanho.
 */
struct Motif {
    juce::String name; // em português; a tela traduz
    Notes notes;
    /** Até a nota amarela ou, sem ela, até o fim do compasso. */
    float length() const;
};
enum Role { Slices = 0, Whole = 4, Fixed = 8, Size = 12 };
/** Os prontos; o primeiro de cada lista é o padrão. */
const std::vector<Motif>& grooves();
const std::vector<Motif>& cuts();
const std::vector<Motif>& arps();
/** Os da máquina de riffs: por onde anda o baixo, compasso a compasso, e que acorde vai em cima de cada nota dele. */
const std::vector<Motif>& paths();
const std::vector<Motif>& stacks();

/** Tamanho das notas: ligadas, separadas, curtas... */
struct Articulate {
    float multiply = 1, gap = 0, variation = 0;
    int seed = 1;
    bool chop = false;    // corta o que está preso quando entra outra nota
    bool lengths = false; // conta a partir do tamanho que a nota tem; senão, vai até a próxima
    bool alone = true;    // a "próxima" é só entre as escolhidas
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Articulate& how);

/** Leva as notas para uma grade ou para o ritmo de um modelo. */
struct Quantize {
    enum Ends { LeaveLength, LeaveEnd, ToLength, ToEnd };
    Motif groove; // vazio: a grade
    float start = 0.5f, reach = 0.75f, length = 0.5f; // `reach`: a que distância da linha uma nota ainda é puxada
    int ends = ToEnd;
    Levels levels{1, 1, 1, 1, 1, 1};
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Quantize& how);
/** Onde ficam as linhas do ritmo entre dois passos, para mostrar na grade. */
std::vector<float> lines(const Quantize& how, const Place& place, float from, float to);

/** Pica as notas no desenho do modelo. */
struct Chop {
    Motif pattern;
    float time = 1;
    Levels levels{1, 1, 1, 1, 1, 1};
    bool absolute = true; // o modelo segue a grade; senão, o começo de cada nota
    bool group = false;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Chop& how);

/** Toca as notas de cada acorde na ordem do modelo. */
struct Arpeggiate {
    enum Way { Normal, Flip, Alternate };
    enum Sync { Time, Block, Chord };
    Motif pattern;
    int way = Normal;
    float time = 1;
    int range = 1, rangeWay = Normal; // oitavas, uma por volta do modelo
    int sync = Time;
    float gate = 1;
    Levels levels{1, 1, 1, 1, 1, 1};
    bool group = false;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Arpeggiate& how);

/** A nota de que um riff parte: um dó grave de `length` passos, a partir de `from`. Devolve só ela. */
Selection seedling(Notes& notes, const Place& place, float from, float length);

/** Dedilha: as notas de cada acorde entram uma depois da outra. */
struct Strum {
    bool start = true;
    float time = 0, timeBend = 0, velocity = 0, velocityBend = 0;
    bool keepEnd = false, ahead = false; // `ahead`: o acorde termina de entrar onde começava
    bool end = true;
    float endTime = 0, endBend = 0;
    bool chop = false, alternate = false;
};
constexpr float kMostStrum = 32 * kTick; // 1:08
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Strum& how);

/** Uma batida curta junto de cada nota. */
struct Flam {
    float time = -0.33f; // de -1 a 1; negativo: a curta vem primeiro
    bool absolute = true; // 1 = 100 ms; senão, 1 = um passo
    bool before = false;
    float velocity = 0.66f;
    bool group = true;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Flam& how);

/** Tira uma fatia de cada período e junta o que sobra. */
struct Claw {
    float period = 4;
    int trash = 1, of = 4; // a fatia 1 de 4; `of` 0: nenhuma
    float bend = 0;
    bool stretch = true, clean = true;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Claw& how);

/** Prende as notas numa escala e numa faixa do teclado. */
struct Limit {
    enum Snap { Above, Under, Alternate };
    int root = 0, scale = kNoScale;
    int snap = Above;
    int low = 0, high = 127;
    bool wrap = false;
    int transpose = 0;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Limit& how);

struct Flip {
    bool time = true, keepStarts = true, keys = false;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Flip& how);

/** Muda um nível (o que a faixa de controle mostra) de todas as notas na mesma proporção. */
struct Scale {
    int level = Velocity;
    float centre = 0, bend = 0, multiply = 1, offset = 0;
};
float scaled(float value, const Scale& how);
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Scale& how);

/** Uma onda desenhada na faixa de controle, no tempo escolhido ou no primeiro compasso. */
struct Lfo {
    enum Shape { Sine, Triangle, Square };
    int level = Velocity;
    float value = 0.5f, range = 0.25f, speed = 16; // `speed`: passos por volta
    bool end = false;                              // termina com outros valores
    float endValue = 0.5f, endRange = 0.25f, endSpeed = 16;
    bool smooth = false; // a velocidade muda em proporção, e não em passos iguais
    int shape = Sine;
    float phase = 0;
};
/** A onda a `at` passos do começo de um trecho de `length` passos, de 0 a 1. */
float waveAt(const Lfo& how, float at, float length);
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Lfo& how);

/** Notas sorteadas dentro de uma escala, e níveis sorteados. */
struct Randomize {
    bool pattern = true;
    int octave = 4, range = 3, root = 0, scale = kNoScale;
    float length = 1, variation = 0, population = 1;
    int stack = 1;
    bool porta = false, glue = true;
    int seed = 1;
    bool levels = true;
    Levels amount{};
    bool reset = false, bipolar = true;
    int levelSeed = 1;
};
Selection run(Notes& notes, const Selection& chosen, const Place& place, const Randomize& how);

// ---------------- menus Editar, Escolher e Grupo ----------------

/** Abre (ou tira) o espaço entre `from` e `to`. Com `cut`, as notas que atravessam são cortadas. */
void insertSpace(Notes& notes, int channel, float from, float to, bool cut);
void deleteSpace(Notes& notes, int channel, float from, float to);
/** Fica só o que está entre `from` e `to`, levado para o começo. */
void trim(Notes& notes, int channel, float from, float to);
/** As notas andam e dão a volta dentro dos compassos em que estão. */
void rotate(Notes& notes, const Selection& chosen, float steps, float bar);
/** Junta num grupo, ou desfaz os grupos. */
void group(Notes& notes, const Selection& chosen);
void ungroup(Notes& notes, const Selection& chosen);
/** Completa a escolha com o resto dos grupos dela. */
Selection wholeGroups(const Notes& notes, Selection chosen);

enum class Pick { One, More, Odd, Muted, Overlapping, Stacked, Colour };
Selection pick(const Notes& notes, const Selection& chosen, int channel, Pick what, juce::int64 seed = 0, int colour = 0);
Selection inverted(const Notes& notes, const Selection& chosen, int channel);

} // namespace tools
