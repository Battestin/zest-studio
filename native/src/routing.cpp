#include "zest/routing.hpp"

namespace zest {
namespace {

using Links = std::array<std::array<bool, kInserts>, kInserts>; // [origem][destino]

/** Todas as dependências entre inserts. false se alguma ligação for inválida. */
bool collect(const Routing& r, Links& links) {
    for (auto& row : links) row.fill(false);
    auto add = [&links](int from, int to) {
        if (from <= 0 || from >= kInserts || to < 0 || to >= kInserts || from == to) return false;
        links[from][to] = true;
        return true;
    };
    for (int i = 1; i < kInserts; ++i) {
        if (!add(i, r.output[i])) return false;
        for (const auto& send : r.sends[i])
            if (send.to != -1 && !add(i, send.to)) return false;
    }
    for (const auto& send : r.sends[0])
        if (send.to != -1) return false; // o Master é o fim do caminho
    for (int i = 0; i < kInserts; ++i)
        for (const int source : r.sidechain[i])
            if (source != -1 && !add(source, i)) return false; // quem comanda é processado antes
    return true;
}

bool reaches(const Links& links, int from, int to) {
    std::array<bool, kInserts> seen{};
    std::array<int, kInserts> pending{};
    int count = 0;
    pending[count++] = from;
    seen[from] = true;
    while (count > 0) {
        const int at = pending[--count];
        if (at == to) return true;
        for (int next = 0; next < kInserts; ++next)
            if (links[at][next] && !seen[next]) {
                seen[next] = true;
                pending[count++] = next;
            }
    }
    return false;
}

} // namespace

bool routingOrder(const Routing& routing, std::array<int, kInserts>& order) {
    Links links;
    if (!collect(routing, links)) return false;
    std::array<bool, kInserts> done{};
    for (int placed = 0; placed < kInserts; ++placed) {
        int next = -1;
        // o menor número que já recebeu tudo; o Master só quando não sobrar ninguém
        for (int k = 1; k <= kInserts && next < 0; ++k) {
            const int i = k % kInserts;
            if (done[i]) continue;
            bool ready = true;
            for (int from = 0; from < kInserts; ++from) ready = ready && (done[from] || !links[from][i]);
            if (ready) next = i;
        }
        if (next < 0) return false; // sobrou um ciclo
        done[next] = true;
        order[placed] = next;
    }
    return true;
}

bool wouldLoop(const Routing& routing, int from, int to) {
    if (from <= 0 || from >= kInserts || to < 0 || to >= kInserts || from == to) return true;
    Links links;
    collect(routing, links);
    return reaches(links, to, from);
}

} // namespace zest
