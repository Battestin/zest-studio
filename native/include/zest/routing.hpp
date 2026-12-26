// Para onde vai o som de cada insert do mixer, e quem comanda os plugins com sidechain.
#pragma once
#include <vector>

namespace zest {

constexpr int kInserts = 501;       // 0 = Master
constexpr int kCurrent = kInserts;  // o "Atual": recebe uma cópia do canal escolhido e não manda para lugar nenhum
constexpr int kStrips = kInserts + 1;
constexpr int kSlots = 25;          // plugins por insert
constexpr float kMaxRoute = 1.9033f; // 125% num botão de volume

/** Uma ligação para outro insert. */
struct Route {
    int to = 0;
    float level = 1;  // 0 a kMaxRoute; em 0 nada passa, e ela só serve para comandar um sidechain
    bool pre = false; // antes do fader
};
inline bool operator==(const Route& a, const Route& b) { return a.to == b.to && a.level == b.level && a.pre == b.pre; }

struct Routing {
    struct Link : Route {
        int from = 0;
    };
    /** O plugin daquele slot reage ao som de `source`. */
    struct Key {
        int insert = 0, slot = 0, source = 0;
    };
    /** Todos os inserts no Master, a 100%. */
    Routing();
    /** Troca todas as ligações que saem de um insert. */
    Routing& route(int from, const std::vector<Route>& to);
    const Link* find(int from, int to) const;

    std::vector<Link> links; // agrupadas por `from`, em ordem
    std::vector<Key> keys;
    std::vector<int> silent; // processam (para comandar um sidechain) mas não saem; usado nos stems
};
bool operator==(const Routing& a, const Routing& b);

/**
 * Calcula a ordem em que os inserts devem ser processados: quem alimenta vem antes de quem recebe,
 * o Master depois de todos e o Atual por último. Falso se houver uma ligação inválida ou um ciclo.
 */
bool routingOrder(const Routing& routing, std::vector<int>& order);

/** Quem manda som para `to`, direto ou passando por outros; ele mesmo incluído. Um por insert. */
std::vector<bool> feeders(const Routing& routing, int to);

/** Ligar o som de `from` até `to` fecharia um ciclo? (também verdadeiro se a ligação for inválida) */
bool wouldLoop(const Routing& routing, int from, int to);

} // namespace zest
