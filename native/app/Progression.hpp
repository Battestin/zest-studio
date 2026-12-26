// Uma progressão de acordes: os blocos, como eles se chamam, como são sorteados e que notas viram. Sem interface.
#pragma once
#include "Harmony.hpp"
#include "NoteTools.hpp"
#include <optional>

namespace progression {

enum class Voicing { Block, Open, Octave, Stacked };
/** As notas que já existiam dentro do acorde: soltas, tocando junto ou no lugar das dele. */
enum class Link { None, Join, Replace };
enum class Others { ReplaceAll, ReplaceClashing, Keep, Snap };
enum class Mode { Rework, Fresh, Analyse };
enum class Kind { Arp, Chop, Humanize, Bass };
constexpr int kKinds = 4, kKnobs = 6;

/** Como o acorde é tocado: um desenho que se repete a cada `phrase` passos e seis ajustes. */
struct Groove {
    Kind kind = Kind::Arp;
    juce::String cells;             // vazio: o acorde inteiro, parado
    std::array<float, kKnobs> knobs{};
    float phrase = 16;
    int seed = 1;
    bool shaped = false;            // os ajustes só valem depois que alguém mexe neles ou pede outra variação
    bool on() const { return cells.isNotEmpty() || shaped; }
};
std::array<float, kKnobs> usualKnobs(Kind kind);

struct Block {
    float start = 0, length = 16;
    int root = 0;                   // 0 a 11
    std::vector<int> notes{0, 4, 7}; // semitons acima da tônica
    int turn = 0;                   // inversão
    int fixedBass = -1;             // 0 a 11; -1: a tônica
    int shift = 0, bassShift = 0;   // semitons
    int octave = 5;
    Voicing voicing = Voicing::Block;
    bool main = true, bass = true, locked = false;
    int colour = 0;                 // 0 a 15, as cores das notas
    Link link = Link::None;
    Groove groove;
    float end() const { return start + length; }
    bool same(const Block& o) const { return root == o.root && notes == o.notes; }
};

/** Os gostos do sorteio, de 0 a 1. */
struct Taste {
    float daring = 0.365f;          // do comum ao ousado: mexe também em `extend`, `outside`, `heat` e `context`
    float extend = 0, outside = 0.75f, heat = 0.46f, repeats = 0.1f, context = 0.2f, looping = 0.5f;
    bool add = false, fixed = false; // somar notas ao acorde, em vez de trocar; repetir o sorteio
    int most = 2, loop = 4;
    void setDaring(float amount);
};

struct Song {
    harmony::Key key;
    std::vector<Block> blocks;
    int octave = 5;
    float length = 16;               // o tamanho de um acorde novo, em passos
    bool moveOctave = true, stretch = true;
    bool main = true, bass = true;
    Others others = Others::Keep;
    Mode mode = Mode::Rework;
    Taste taste;
    int seed = 1;
    Groove groove;                   // o que a aba de execução mostra
    float end() const { return blocks.empty() ? 0.0f : blocks.back().end(); }
};

// ---------------- nomes ----------------
struct Named {
    int root = 0;
    std::vector<int> notes;
    int bass = -1;
};
/** "Am7", "F♯", "C/E" ou, em relação ao tom, "ii 7", "♭VI". */
juce::String nameOf(const Block& block, harmony::Key key, bool relative);
juce::String noteName(int key, harmony::Key tone);
std::optional<Named> parse(const juce::String& text, harmony::Key key);
void rename(Block& block, const Named& name);
/** O acorde que estas teclas formam; vazio quando nenhum nome serve. */
std::optional<Named> chordFrom(const std::vector<int>& keys);
/** Uma sequência digitada. "=" deixa o acorde do lugar, "." repete o de antes e "?" sorteia. */
struct Word {
    enum { Chord, Keep, Repeat, Draw } what = Chord;
    Named chord;
};
/** Vazio quando algum pedaço não é um acorde; `wrong` diz qual. */
std::vector<Word> readLine(const juce::String& line, harmony::Key key, juce::String* wrong = nullptr);

// ---------------- notas ----------------
/** As teclas do acorde, do grave ao agudo, e a do baixo. */
std::vector<int> keysOf(const Block& block);
int bassOf(const Block& block);
/** A inversão que menos anda a partir de `before` (vazio: a posição fundamental). */
void settle(Block& block, const std::vector<int>& before);
/** Um a mais ou a menos entre as notas que completam o acorde; `by` 0 a 3, ou -1 para tirar uma. */
void setExtras(Block& block, int count, harmony::Key key);
int extrasOf(const Block& block);
/** As notas do piano roll: as de antes, tratadas como a pessoa pediu, e as da progressão. `owner`: de que bloco é cada uma (-1: nenhum). */
edit::Notes render(const Song& song, const edit::Notes& before, const tools::Place& place, std::vector<int>* owner = nullptr);

// ---------------- sorteio ----------------
class Maker {
public:
    /** `before`: as notas que já existiam, para combinar com elas. */
    Maker(Song& song, const edit::Notes& before, int channel);
    /** Sorteia os que não estão trancados. */
    void run();
    /** Refaz só um. */
    void again(int index);
    /** Outros acordes que cabem no lugar deste, os melhores primeiro. */
    std::vector<Block> others(int index, int count);
    /** Um acorde de passagem na primeira metade do bloco. */
    void passing(int index);
    void setCount(int count);

private:
    struct Option {
        Block chord;
        float weight = 0;
        int degree = 0;
    };
    std::vector<Option> options(int index) const;
    void draw(int index);
    float fits(const Block& chord, const Block& place) const;
    Block fresh(int index) const;
    void dress(Block& chord);
    int degreeOf(const Block& chord) const;
    Song& song_;
    const edit::Notes& before_;
    int channel_;
    juce::Random dice_;
};
/** Descobre o tom das notas; vazio quando há poucas. */
std::optional<harmony::Key> keyOf(const edit::Notes& notes, int channel);

// ---------------- modelos ----------------
struct Preset {
    const char* name; // os acordes em relação ao tom e, depois de ":", o clima
    bool minor;
};
extern const std::vector<Preset> kPresets;
void usePreset(Song& song, const juce::String& chords, std::optional<bool> minor, Maker& maker);
struct Rhythm {
    const char* name;
    std::vector<std::pair<float, float>> hits; // começo e duração, em acordes; o desenho dura quatro
};
extern const std::vector<Rhythm> kRhythms;
void useRhythm(Song& song, const std::vector<std::pair<float, float>>& hits, Maker& maker);
struct Pattern {
    const char* name;
    const char* cells;
};
/** 16 casas por frase. Arpejo: 0 a 7 a nota, "." silêncio, "-" segue. Corte: x forte, o fraco. Baixo: 0 a tônica, 1 a quinta, 2 a oitava, 3 a nota de aproximação. */
const std::vector<Pattern>& patternsOf(Kind kind);
/** O desenho das notas que já tocam dentro do bloco. */
juce::String learn(const Block& block, const edit::Notes& notes, int channel, Kind kind, float phrase);

// ---------------- mudar os blocos ----------------
/** Anda com um bloco e empurra os vizinhos; devolve quanto andou. */
void slide(Song& song, int index, float by);
void resize(Song& song, int index, float length, bool pullNext);
void swap(Song& song, int a, int b);
void erase(Song& song, int index);
} // namespace progression
