// Para onde vai o som de cada insert do mixer: saída, sends e sidechain.
#pragma once
#include <array>

namespace zest {

constexpr int kInserts = 126; // 0 = Master
constexpr int kSlots = 10;   // plugins por insert
constexpr int kSends = 4;    // sends por insert

struct Routing {
    struct Send {
        int to = -1;      // -1 = vazio
        bool pre = false; // antes do fader
    };
    Routing() {
        for (auto& slots : sidechain) slots.fill(-1);
    }
    std::array<int, kInserts> output{}; // insert que recebe o som (0 = Master). O Master ignora.
    std::array<std::array<Send, kSends>, kInserts> sends{};
    std::array<std::array<int, kSlots>, kInserts> sidechain; // insert que comanda o plugin daquele slot, ou -1
    std::array<int, kInserts> order{};                       // ordem de processamento, preenchida pelo motor
    std::array<bool, kInserts> silent{}; // processa (para comandar um sidechain) mas não vai para a saída; usado nos stems
};

/**
 * Calcula a ordem em que os inserts devem ser processados: quem alimenta vem antes de quem recebe,
 * e o Master por último. Devolve false se houver uma ligação inválida ou um ciclo.
 */
bool routingOrder(const Routing& routing, std::array<int, kInserts>& order);

/** Ligar o som de `from` até `to` fecharia um ciclo? (também true se a ligação for inválida) */
bool wouldLoop(const Routing& routing, int from, int to);

} // namespace zest
