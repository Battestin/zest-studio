// Edição da Playlist: blocos, pistas, marcadores e versões da música. Sem interface, para poder ser testado sozinho.
#pragma once
#include "Editing.hpp"
#include <functional>

namespace arrange {
using Chosen = std::vector<size_t>; // índices dos blocos

// ---------------- blocos ----------------

/**
 * O bloco naquele ponto, ou -1. Na frente ficam os do tipo em foco (um ClipSource::Kind) e, entre eles, o que
 * começa depois.
 */
int clipAt(const Project& project, float step, int track, int focus = ClipSource::Nothing);
/** O bloco `b` fica na frente do `a`, que vem antes dele na lista? */
bool inFront(const Clip& a, const Clip& b, int focus);
bool exists(const Project& project, const ClipSource& source);
/** Um bloco com o conteúdo inteiro. */
Clip fresh(const Project& project, const ClipSource& source, int track, float start);
/** Põe o bloco na Playlist e devolve o índice, ou -1 se não cabe mais nenhum. */
int add(Project& project, const Clip& clip);
void erase(Project& project, const Chosen& which);
/** A primeira pista sem nada entre `start` e `end` (a última, se todas estiverem ocupadas), a partir de `from`. */
int freeTrack(const Project& project, float start, float end, int from = 0);
/** A primeira pista solta, sem blocos e sem nome. */
int emptyTrack(const Project& project);

/** O passo da música que toca o passo `step` do pattern: no bloco dele em que `now` está, no próximo ou no primeiro. -1: não há nenhum. */
float songStep(const Project& project, int pattern, float step, float now);
/** Em que passo do pattern a música está em `now`; -1 se nenhum bloco dele toca ali. */
float patternStep(const Project& project, int pattern, float now);

/** Leva os blocos para o lado e para outra pista, juntos, sem sair da grade. `origin`: como cada um era. */
void move(Project& project, const Chosen& which, const std::vector<Clip>& origin, float steps, int tracks);
/** Desliza o conteúdo sem mexer nas pontas. */
void slip(Project& project, const Chosen& which, const std::vector<Clip>& origin, float steps);
/** Uma ponta de bloco que anda com o mouse. */
struct Edge {
    size_t clip = 0;
    bool end = true;
    int joint = 0; // as que têm o mesmo número param juntas
    Clip origin{};
};
/** A mesma ponta de cada bloco; com `joined`, também a dos vizinhos encostados nela. */
std::vector<Edge> edges(const Project& project, const Chosen& which, bool end, bool joined);
/**
 * Leva as pontas `steps` passos para o lado, sem o conteúdo andar: não passam do começo dele nem, no áudio, do fim.
 * Com `stretch`, o áudio estica em vez de aparecer mais ou menos dele.
 */
void drag(Project& project, const std::vector<Edge>& which, float steps, bool stretch = false);
/** Arrasta o fim do fade de entrada (ou o começo do de saída) até o passo dado; ele passa a ser manual. */
void fade(const Project& project, Clip& clip, const Clip& origin, float step, bool out);

/** Uma cópia só com o pedaço do bloco entre dois passos da música. */
Clip between(const Project& project, const Clip& clip, float from, float to);
/** Corta um bloco em dois no passo dado; a segunda parte vai para o fim da lista. Falso se não dá para cortar ali. */
bool split(Project& project, size_t index, float step);
/** Corta cada bloco no passo que `at` diz para a pista dele. Devolve as partes da direita. */
Chosen slice(Project& project, const Chosen& which, const std::function<float(int track)>& at);
/** O passo mais perto em que o som deste bloco cruza o zero, para cortar sem estalo. */
float quietNear(const Project& project, const Clip& clip, float step);

/** O começo do primeiro bloco e o fim do último. */
std::pair<float, float> extent(const Project& project, const Chosen& which);
/** Repete os blocos `interval` passos adiante e devolve as cópias. */
Chosen duplicate(Project& project, const Chosen& which, float interval);
std::vector<Clip> copy(const Project& project, const Chosen& which);
/** Cola com o compasso do primeiro bloco em `at`; o que não existe mais no projeto fica de fora. */
Chosen paste(Project& project, std::vector<Clip> clips, float at);
/** Leva o começo de cada bloco para a linha de grade mais próxima, contada do compasso. */
void quantize(Project& project, const Chosen& which, float grid);
void group(Project& project, const Chosen& which);
void ungroup(Project& project, const Chosen& which);
/** Os blocos escolhidos e os outros dos grupos deles. */
Chosen wholeGroups(const Project& project, const Chosen& which);

Chosen all(const Project& project);
Chosen inverted(const Project& project, const Chosen& which);
Chosen similar(const Project& project, const ClipSource& source);
Chosen muted(const Project& project);
/** Os que tocam em algum ponto do trecho. */
Chosen within(const Project& project, float from, float to);
/** De cada pilha na mesma pista, todos menos o de trás; com `exact`, só os que têm o mesmo lugar e o mesmo tamanho. */
Chosen overlapping(const Project& project, bool exact);

/** Uma linha de automação nova. Devolve o `id` dela, ou 0 se não cabem mais. */
int addLane(Project& project, AutomationLane lane);
juce::String nextLaneName(const Project& project, const juce::String& name);
/** Põe as linhas em ordem, pelo nome ou pela cor. */
void sortLanes(Project& project, rack::Order by);
/** Tira a linha do projeto, com os blocos dela em todas as versões da música. */
void removeLane(Project& project, size_t index);
/** Tira das linhas de automação os controles que somem. A linha que fica sem nenhum sai, com os blocos dela. */
void dropControls(Project& project, const std::function<bool(const AutomationLane::Control&)>& lost);
/** Cada conteúdo destes blocos ganha uma cópia só para eles: um pattern, um canal ou uma linha de automação. Falso se não cabe. */
bool makeUnique(Project& project, const Chosen& which);
/**
 * Junta os blocos de pattern num pattern novo, com as notas no lugar, e põe um bloco dele no lugar deles. Com `similar`,
 * o mesmo vale onde os mesmos blocos se repetem na música. `tag` vai no fim do nome. Devolve os blocos novos (nenhum, se
 * não havia dois ou se ficaria maior que um pattern).
 */
Chosen merge(Project& project, const Chosen& which, bool similar, const juce::String& tag);
/** O que a linha juntada move: o mesmo que o primeiro bloco, o de todos ou nada. */
enum class Links { First, All, None };
/** Junta blocos de automação numa linha nova. Devolve o bloco dela, ou -1. */
int mergeAutomation(Project& project, const Chosen& which, Links links);

/** Um jeito de fatiar um bloco. */
struct Chop {
    const char* group;
    const char* name;
};
const std::vector<Chop>& chops();
/** Devolve as fatias (nenhuma, se seriam blocos demais). */
Chosen chop(Project& project, const Chosen& which, size_t how, juce::Random& random);
/** Corta o áudio onde começa cada batida (de 0, só as fortes, a 1) ou onde o arquivo marca os trechos dele. */
Chosen chopBeats(Project& project, const Chosen& which, float sensitivity);
Chosen chopRegions(Project& project, const Chosen& which);

/**
 * Abre um espaço do tamanho do trecho: o que começa nele ou depois anda, com os marcadores. Com `cut`, corta antes o que
 * passa por ali. Devolve os blocos que andaram.
 */
Chosen insertSpace(Project& project, float from, float to, bool cut);
/** Apaga o que está no trecho e puxa o resto. */
Chosen deleteSpace(Project& project, float from, float to);
/** Deixa só o trecho, no começo da música. */
void trim(Project& project, float from, float to);
/** Tira destes blocos o que está fora do trecho. */
void trimOutside(Project& project, const Chosen& which, float from, float to);

// ---------------- pistas ----------------

/** A primeira e a última pista do grupo desta. */
std::pair<int, int> family(const Arrangement& a, int track);
/** Uma pista vazia nesse lugar; as de baixo descem. Falso se a última está ocupada. */
bool insertTrack(Project& project, int at);
void deleteTracks(Project& project, const std::vector<int>& which);
/** Troca a pista (com o grupo que ela comanda) de lugar com a vizinha. Devolve onde ela ficou. */
int moveTrack(Project& project, int track, int delta);
/** Só esta pista toca ou, com `group`, só o grupo dela; se já era assim, todas voltam. As de mudo travado não mudam. */
void solo(Project& project, int track, bool group);
/** O que ganha uma cópia própria quando uma pista é copiada; o resto continua o mesmo nas duas. */
struct Copies {
    bool patterns = true, audio = true, automation = true;
    bool effects = true, routing = false; // das pistas de áudio e de instrumento: a cópia tem o próprio canal do mixer
    bool family = false;                  // com todas as pistas do grupo de cada uma
};
/** Copia as pistas para logo abaixo da última delas. Devolve a primeira cópia, ou -1 se não cabem. */
int cloneTracks(Project& project, std::vector<int> which, const Copies& what);
/** O conteúdo que mais aparece na pista. */
ClipSource commonContent(const Arrangement& a, int track);
juce::String nameOf(const Project& project, const ClipSource& source);
juce::uint32 colourOf(const Project& project, const ClipSource& source);
/** A cor em que ele aparece: sem uma escolhida, o cinza dos canais. */
inline juce::uint32 shownColour(const Project& project, const ClipSource& source) {
    const auto colour = colourOf(project, source);
    return colour == 0 ? 0xff5c676du : colour;
}
void setSource(Project& project, const ClipSource& source, const juce::String& name, juce::uint32 colour);
/** O símbolo dele (os patterns não têm). */
juce::String iconOf(const Project& project, const ClipSource& source);
void setIcon(Project& project, const ClipSource& source, const juce::String& icon);
/**
 * A pista passa a ser de áudio, deste insert do mixer ou, com 0, de um que ninguém usa; os áudios dela vão para ele. Falso se
 * não sobra nenhum.
 */
bool linkAudio(Project& project, int track, int insert);
/** Uma pista de áudio ou de instrumento tem o nome e a cor do insert ou do canal dela: leva os dela para ele. */
void spread(Project& project, int track);
/** E o contrário, para todas as pistas. */
void gather(Project& project);

// ---------------- marcadores ----------------

/** Põe o marcador em ordem, no lugar de outro do mesmo tipo que esteja no mesmo passo. Devolve a posição dele. */
size_t put(std::vector<Marker>& markers, const Marker& marker);
/** A fórmula vale a partir de `from`; com `to` depois dele, a de antes volta ali. */
void setMeter(Project& project, float from, float to, const zest::Meter& meter);
/** Troca o trecho deste marcador (até o próximo) de lugar com o de antes ou o de depois, cortando o que passa pelas bordas. */
bool moveSection(Project& project, size_t marker, int delta);

// ---------------- versões da música ----------------

constexpr size_t kMaxArrangements = 99;
/** Uma versão nova, vazia ou igual à atual, já aberta. */
bool addArrangement(Project& project, bool clone);
/** Apaga a versão atual; a última que sobra só é esvaziada. */
void removeArrangement(Project& project);
enum class Blend { Insert, Merge, Replace };
/** Traz os blocos e os marcadores de outra versão para esta, a partir de `at`. */
void bring(Project& project, int from, float at, Blend how);

// ---------------- áudio ----------------

/** Cria um canal com o áudio e um bloco com ele inteiro. -1 se não cabe mais canal. */
int addAudio(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, int track, float start);
/** O pico do trecho do arquivo que o clipe toca, sem os níveis dele. */
float peakOf(const Project& project, const Clip& clip);
/**
 * O som do canal, que durava `before` segundos, mudou de tamanho: os blocos que o tocavam inteiro continuam inteiros e
 * nenhum passa do fim dele. `scaled`: é o mesmo som mais longo ou mais curto, e os pedaços mudam na mesma medida.
 */
void keepWhole(Project& project, int channel, double before, bool scaled = false);
/** O BPM mais provável de um loop com essa duração (um número inteiro de compassos), perto de `near`. */
float guessTempo(double seconds, int beatsPerBar, float near);
/** Estica o áudio entre as batidas para cada uma cair na grade. Devolve quantas foram alinhadas. */
int quantizeAudio(Project& project, size_t index, int gridSteps);
/** Onde uma gravação entra na playlist. */
struct TakePlace {
    float start = 0;
    bool looped = false; // com um trecho repetindo, cada volta é uma tentativa
    float loopFrom = 0, loopTo = 0;
    int insert = 0;       // o canal do mixer que gravou: a pista de áudio dele é a preferida
    bool nested = false;  // as outras tentativas ficam em pistas dentro da primeira
    juce::String title;   // o nome da pista que ainda não tem nenhum; vazio não mexe
};
/** Um canal de sampler novo com este áudio, sem clipe. Devolve o índice dele, ou -1 se não há mais canais. */
int addAudioChannel(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name);
/**
 * Põe uma gravação na playlist. Se foi feita com um trecho repetindo, cada volta vira uma tentativa numa pista, e só
 * a última completa fica tocando. Devolve quantas tentativas entraram (0: sem canal livre).
 */
int addTakes(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, const TakePlace& place);
/** Este bloco passa a ser o que toca no trecho dele; as outras tentativas se calam ali. */
bool useTake(Project& project, size_t index);
} // namespace arrange
