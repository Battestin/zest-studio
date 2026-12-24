// Edição de notas e desfazer/refazer. Sem interface, para poder ser testado sozinho.
#pragma once
#include "Project.hpp"

class History {
public:
    /** Chame ANTES de alterar o projeto. */
    void checkpoint(const Project& project);
    bool undo(Project& project);
    bool redo(Project& project);
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    void clear() { undo_.clear(); redo_.clear(); }

private:
    static bool travel(Project& project, std::vector<Project>& from, std::vector<Project>& to);
    std::vector<Project> undo_, redo_;
};

namespace edit {
constexpr int kKeys = 120;
using Notes = std::vector<zest::Note>;
using Selection = std::vector<size_t>; // índices dentro de Notes

/** Índice da nota do canal naquele ponto (a de cima, se houver várias), ou -1. */
int noteAt(const Notes& notes, int channel, float step, int key, float minWidth = 0);
Selection allOf(const Notes& notes, int channel);
size_t add(Notes& notes, int channel, float start, float length, int key, float velocity = 0.8f);
bool overlaps(const Notes& notes, int channel, int key, float start, float length);
/** Apaga as notas selecionadas. Os índices antigos deixam de valer. */
void erase(Notes& notes, const Selection& selection);
/** Move a partir das posições originais, sem deixar nada sair da grade. */
void move(Notes& notes, const Selection& selection, const Notes& origin, float steps, int keys);
void resize(Notes& notes, const Selection& selection, const Notes& origin, float steps, float minimum);
bool slice(Notes& notes, size_t index, float at);
void quantize(Notes& notes, const Selection& selection, float snap);
void transpose(Notes& notes, const Selection& selection, int semitones);
Notes copy(const Notes& notes, const Selection& selection);
Selection paste(Notes& notes, const Notes& clipboard, int channel);
/** Repete a seleção logo depois dela. */
Selection duplicate(Notes& notes, const Selection& selection);
} // namespace edit

/** Edição da lista de canais. */
namespace rack {
/** Cria um canal no fim, ligado ao próximo insert, e o seleciona. false se já há 32. */
bool add(Project& project, zest::Instrument type);
/** Remove o canal e as notas dele em todos os patterns. O último canal não pode ser removido. */
bool remove(Project& project, int index);
/** Deixa só este canal soando; se já estava assim, liga todos. */
void solo(Project& project, int index);
} // namespace rack

/** Edição da lista de patterns. Clipes e cenas continuam apontando para o mesmo pattern quando a ordem muda. */
namespace patterns {
/** Põe `pattern` na posição `at` e o seleciona. Devolve o índice, ou -1 se já há 999. */
int insert(Project& project, int at, Pattern pattern);
/** Apaga o pattern e os clipes dele. O último que sobra só é esvaziado. */
void remove(Project& project, int index);
/** Troca de lugar com o vizinho (`delta` -1 ou 1). */
bool move(Project& project, int index, int delta);
/** O próximo pattern sem notas depois de `from` (ou o primeiro, com -1); -1 se não há. */
int nextEmpty(const Project& project, int from);
/**
 * Um pattern para cada canal usado. O primeiro canal fica no próprio pattern; os clipes ganham cópias
 * nas pistas de baixo, no mesmo lugar da música. Devolve quantos patterns foram criados.
 */
int splitByChannel(Project& project, int index);
} // namespace patterns

namespace edit {
/** Tira o ar de máquina: varia um pouco a força e o instante de cada nota. */
void humanize(Notes& notes, const Selection& selection, juce::int64 seed);
/** Completa cada nota com as outras do acorde (intervalos em semitons). Devolve as notas do acorde. */
Selection chord(Notes& notes, const Selection& selection, std::initializer_list<int> intervals);
/** Toca as notas que começam juntas uma depois da outra, da grave para a aguda. */
void strum(Notes& notes, const Selection& selection);
/** Troca cada acorde pelas notas dele tocadas em sequência, subindo, de `step` em `step`. */
Selection arpeggiate(Notes& notes, const Selection& selection, float step);
/** A tecla pertence à escala? `root` vai de 0 (Dó) a 11 (Si). */
bool inScale(int key, int root, bool minor);
/** Leva cada nota fora da escala para a nota de baixo que está nela. */
void snapToScale(Notes& notes, const Selection& selection, int root, bool minor);
/** Estica cada nota até a próxima começar. */
void legato(Notes& notes, const Selection& selection);
/** Inversão de acorde: em cada grupo que começa junto, a nota mais grave sobe uma oitava. */
void invert(Notes& notes, const Selection& selection);
/** Vira a melodia de cabeça para baixo, entre a nota mais grave e a mais aguda dela. */
void mirror(Notes& notes, const Selection& selection);
/** Leva o fim de cada nota para a linha de grade mais próxima. */
void quantizeEnds(Notes& notes, const Selection& selection, float grid);
/** Quantizar pela metade: cada nota anda só parte do caminho até a grade (0 a 1). */
void quantizeBy(Notes& notes, const Selection& selection, float grid, float strength);
/** Uma batidinha mais fraca logo antes de cada nota. Devolve as notas criadas. */
Selection flam(Notes& notes, const Selection& selection);
/** Cola: notas da mesma tecla viram uma só, do começo da primeira ao fim da última. */
Selection glue(Notes& notes, const Selection& selection);
/** A escala que melhor explica as notas, pesando o tempo que cada uma dura. false se não há notas. */
bool detectScale(const Notes& notes, const Selection& selection, int& root, bool& minor);
/** Nome do acorde formado pelas teclas ("Dó maior", "Lá menor com sétima"), ou vazio. */
juce::String chordName(const Notes& notes, const Selection& selection);
} // namespace edit

/**
 * Traz um arquivo MIDI para um pattern novo: um canal por pista, e a bateria (canal 10) nos
 * instrumentos de percussão. `notes` recebe quantas notas entraram; `left` quantas não couberam.
 */
juce::Result importMidi(Project& project, const juce::File& file, int* notes = nullptr, int* left = nullptr);

/** Edição dos clipes da Playlist. */
namespace arrange {
/** Índice do clipe naquele ponto (o de cima, se houver vários), ou -1. */
int clipAt(const Project& project, float step, int track);
/** Coloca o pattern atual no começo do compasso clicado e devolve o índice. */
size_t insert(Project& project, float step, int track);
/** Move a partir da posição original, sem sair da grade. */
void move(Clip& clip, const Clip& origin, float steps, int tracks);
/** Arrasta o fim do bloco. O áudio não passa do fim do arquivo. */
void resize(const Project& project, Clip& clip, const Clip& origin, float steps, float minimum);
/** Arrasta o começo de um bloco de áudio: o que fica continua no mesmo lugar da música. */
void trimStart(const Project& project, Clip& clip, const Clip& origin, float steps);
/** A primeira pista sem nada entre `start` e `end` (a última, se todas estiverem ocupadas). */
int freeTrack(const Project& project, float start, float end);
/** Cria um canal com o áudio e um bloco com ele inteiro. -1 se não cabe mais canal. */
int addAudio(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, int track,
             float start);
void erase(std::vector<Clip>& clips, size_t index);
/** Arrasta o fim do fade de entrada (ou o começo do de saída) até o passo dado. */
void fade(const Project& project, Clip& clip, const Clip& origin, float step, bool out);
/**
 * Corta um bloco em dois no passo dado. Áudio corta em qualquer ponto; pattern, só onde ele
 * recomeça (senão a segunda metade tocaria diferente). false se não dá para cortar ali.
 */
bool split(Project& project, size_t index, float step);
/**
 * Junta todos os áudios de uma pista num bloco só (com ganhos, cortes e fades aplicados), num
 * canal novo no insert do primeiro. Não junta canais com pan ou efeitos de mixer diferentes. Devolve o índice do bloco, ou -1.
 */
int consolidate(Project& project, int track);
/** O BPM mais provável de um loop com essa duração (um número inteiro de compassos), perto de `near`. */
float guessTempo(double seconds, int beatsPerBar, float near);
/** Estica o áudio entre as batidas para cada uma cair na grade. Devolve quantas foram alinhadas. */
int quantizeAudio(Project& project, size_t index, int gridSteps);
/**
 * Põe uma gravação na Playlist. Se foi feita com um trecho repetindo, cada volta vira uma tentativa
 * numa pista, e só a última completa fica tocando. Devolve quantas tentativas entraram (0: sem canal livre).
 */
int addTakes(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, float start,
             bool looped, float loopFrom, float loopTo);
/** Este bloco passa a ser o que toca no trecho dele; as outras tentativas se calam ali. */
bool useTake(Project& project, size_t index);
} // namespace arrange
