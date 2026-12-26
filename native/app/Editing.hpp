// Edição de notas e desfazer/refazer. Sem interface, para poder ser testado sozinho.
#pragma once
#include "Prefs.hpp"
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
    /** Quantos momentos há antes do de agora. */
    int past() const { return static_cast<int>(undo_.size()); }
    /** Todos os momentos, do mais antigo ao último desfeito; `now` é o projeto como está. */
    std::vector<const Project*> states(const Project& now) const;

private:
    static bool travel(Project& project, std::vector<Project>& from, std::vector<Project>& to);
    std::vector<Project> undo_, redo_;
};

/** "Bumbo", "Bumbo #3" ou "Bumbo #3 (junto)" viram "Bumbo #2", "Bumbo #4"...: o primeiro número livre entre os nomes em uso. */
juce::String nextName(const juce::String& name, const juce::StringArray& used);

/** Com "voltar ao estado de antes", tirar o solo devolve os mudos que havia; sem ela, tudo volta a soar. */
struct SoloMemory {
    enum Kind { Channels, Inserts, Tracks };
    SoloMemory(Project& project, Kind kind, bool leaving) {
        auto& kept = project.beforeSolo[kind];
        if (leaving && prefs::flag("solo.voltar")) old_ = kept;
        if (leaving) kept.clear();
    }
    bool before(int id) const {
        const auto found = old_.find(id);
        return found != old_.end() && found->second;
    }
    /** Só na entrada do primeiro solo: trocar de solo não apaga a lembrança. */
    template <typename F>
    static void keep(Project& project, Kind kind, F&& each) {
        auto& kept = project.beforeSolo[kind];
        if (kept.empty()) each([&](int id, bool muted) { kept[id] = muted; });
    }

private:
    std::map<int, bool> old_;
};

namespace edit {
constexpr int kKeys = 128;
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
/** Cria um canal no fim, ou no lugar de `at`, e o seleciona. Ele sai no Master. false se a lista está cheia. */
bool add(Project& project, zest::Instrument type, int at = -1);
/** Remove o canal e as notas dele em todos os patterns. O último canal não pode ser removido. */
bool remove(Project& project, int index);
bool remove(Project& project, const std::vector<int>& which);
/** Muda os canais de lugar: `to[i]` é a nova posição do canal i, ou -1 para apagar. O que aponta para eles acompanha. */
void remap(Project& project, const std::vector<int>& to);
/** Os canais escolhidos; se nenhum foi marcado, o que está em foco. */
std::vector<int> selected(const Project& project);
void select(Project& project, const std::vector<int>& which);
/** Sobe (-1) ou desce (1) os canais escolhidos. */
bool move(Project& project, int delta);
enum class Order { Colour, Name, Insert, Type };
/** Com `among`, só esses canais mudam de lugar, entre eles. */
void sort(Project& project, Order by, std::vector<int> among = {});
/** O lugar de uma cor no arco-íris, de 0 a 6; -1 nas que não têm nenhuma. */
float hueOf(juce::uint32 colour);
/** Copia os canais escolhidos, sem as notas, logo depois deles; com `links`, os controles MIDI ligados também. */
bool clone(Project& project, bool links = false);
/** Copia um canal sem mexer em quais estão escolhidos. Devolve o índice da cópia, ou -1. */
int cloneOne(Project& project, int channel);
juce::String nextName(const Project& project, const juce::String& name);
/** Liga cada canal escolhido ao próximo canal livre do mixer. */
void toFreeInserts(Project& project);
/** O primeiro insert que nenhum canal nem pista usa, sem efeitos; 0 se não há. */
int freeInsert(const Project& project);
/** Troca dois canais de lugar na lista. */
void swap(Project& project, int a, int b);
/** Onde a volta deste canal termina: um Pattern::LoopPoint ou um número de passos. */
void setLoopPoint(Pattern& pattern, int channel, int point);
/** As notas do canal andam no pattern atual e dão a volta no fim. */
void rotate(Project& project, int channel, int steps);
/** Troca as notas do canal por um passo a cada `every`. */
void fill(Project& project, int channel, int every, int offset = 0, float velocity = 0.8f);
/** As notas do canal no pattern atual; put() troca todas. */
std::vector<zest::Note> take(const Project& project, int channel);
void put(Project& project, int channel, std::vector<zest::Note> notes);
/** Escreve no pattern as repetições destes canais, ou o que o acorde, o arpejo e o eco do canal tocam. */
void burnLoops(Project& project, const std::vector<int>& which);
void burnEffects(Project& project, int channel);
/** Deixa só este canal soando; se já estava assim, liga todos. Quem está travado não muda. */
void solo(Project& project, int index);
/** Cada nota do canal corta a anterior: ele entra sozinho num grupo de corte que ninguém usa. De novo, sai dele. */
void cutItself(Project& project, int channel);

/** Os canais de uma camada, na ordem da lista. */
std::vector<int> children(const Project& project, int layer);
/** Uma tecla para cada canal da camada, a partir da nota base dela; sem `split`, todos voltam ao teclado inteiro. */
void splitChildren(Project& project, int layer, bool split);

/** Um estilo do "Ritmo pronto": uma linha por instrumento, com um sinal por passo. */
struct Style {
    const char* name;
    struct Part {
        zest::Instrument type;
        const char* steps; // . nada, o fraco, x normal, X forte, 2 a 4 repetido dentro do passo
    };
    std::vector<Part> parts;
};
const std::vector<Style>& styles();
/** Preenche o pattern atual com o estilo; cria só os canais que faltam. */
void startBeat(Project& project, const Style& style);
} // namespace rack

/** Edição da lista de patterns. Clipes e cenas continuam apontando para o mesmo pattern quando a ordem muda. */
namespace patterns {
/** Põe `pattern` na posição `at` e o seleciona. Devolve o índice, ou -1 se já há 999. */
int insert(Project& project, int at, Pattern pattern);
/** Apaga o pattern e os clipes dele. O último que sobra só é esvaziado. */
void remove(Project& project, int index);
/** Troca de lugar com o vizinho (`delta` -1 ou 1). */
bool move(Project& project, int index, int delta);
/** Pelo nome ou pela cor. */
void sort(Project& project, rack::Order by);
juce::String nextName(const Project& project, const juce::String& name);
/** Algum clipe, em qualquer arranjo, toca este pattern? */
bool used(const Project& project, int index);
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
