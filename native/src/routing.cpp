#include "zest/routing.hpp"
#include <algorithm>
#include <functional>
#include <queue>

namespace zest {
namespace {

bool valid(int from, int to) { return from > 0 && from < kInserts && to >= 0 && to < kInserts && from != to; }

/** Chama `use(origem, destino)` em cada dependência: quem comanda um plugin também vem antes dele. */
template <class Use>
void eachLink(const Routing& r, Use use) {
    for (const auto& link : r.links) use(link.from, link.to);
    for (const auto& key : r.keys) use(key.source, key.insert);
}

} // namespace

Routing::Routing() {
    links.reserve(static_cast<std::size_t>(kInserts) + 16);
    for (int i = 1; i < kInserts; ++i) links.push_back({{}, i});
}

Routing& Routing::route(int from, const std::vector<Route>& to) {
    const auto first = std::lower_bound(links.begin(), links.end(), from, [](const Link& link, int insert) { return link.from < insert; });
    auto last = first;
    while (last != links.end() && last->from == from) ++last;
    const auto at = links.erase(first, last);
    std::vector<Link> made;
    for (const auto& route : to) made.push_back({route, from});
    links.insert(at, made.begin(), made.end());
    return *this;
}

const Routing::Link* Routing::find(int from, int to) const {
    const auto first = std::lower_bound(links.begin(), links.end(), from, [](const Link& link, int insert) { return link.from < insert; });
    for (auto at = first; at != links.end() && at->from == from; ++at)
        if (at->to == to) return &*at;
    return nullptr;
}

bool operator==(const Routing& a, const Routing& b) {
    const auto sameLink = [](const Routing::Link& x, const Routing::Link& y) { return x.from == y.from && static_cast<const Route&>(x) == y; };
    const auto sameKey = [](const Routing::Key& x, const Routing::Key& y) { return x.insert == y.insert && x.slot == y.slot && x.source == y.source; };
    return a.silent == b.silent && std::equal(a.links.begin(), a.links.end(), b.links.begin(), b.links.end(), sameLink)
           && std::equal(a.keys.begin(), a.keys.end(), b.keys.begin(), b.keys.end(), sameKey);
}

bool routingOrder(const Routing& routing, std::vector<int>& order) {
    std::vector<std::vector<int>> next(static_cast<std::size_t>(kInserts));
    std::vector<int> waiting(static_cast<std::size_t>(kInserts)); // de quantos cada um ainda espera o som
    bool fine = true;
    eachLink(routing, [&](int from, int to) {
        fine = fine && valid(from, to);
        if (!fine) return;
        next[static_cast<std::size_t>(from)].push_back(to);
        ++waiting[static_cast<std::size_t>(to)];
    });
    if (!fine) return false;
    // sempre o menor número que já recebeu tudo; o Master, que não alimenta ninguém, fica para o fim
    std::priority_queue<int, std::vector<int>, std::greater<int>> ready;
    for (int i = 1; i < kInserts; ++i)
        if (waiting[static_cast<std::size_t>(i)] == 0) ready.push(i);
    order.clear();
    while (!ready.empty()) {
        const int i = ready.top();
        ready.pop();
        order.push_back(i);
        for (const int to : next[static_cast<std::size_t>(i)])
            if (--waiting[static_cast<std::size_t>(to)] == 0 && to != 0) ready.push(to);
    }
    if (static_cast<int>(order.size()) != kInserts - 1) return false; // sobrou um ciclo
    order.push_back(0);
    order.push_back(kCurrent);
    return true;
}

std::vector<bool> feeders(const Routing& routing, int to) {
    std::vector<std::vector<int>> from(static_cast<std::size_t>(kInserts));
    eachLink(routing, [&](int source, int insert) {
        if (valid(source, insert)) from[static_cast<std::size_t>(insert)].push_back(source);
    });
    std::vector<bool> found(static_cast<std::size_t>(kInserts));
    if (to < 0 || to >= kInserts) return found;
    std::vector<int> open{to};
    found[static_cast<std::size_t>(to)] = true;
    while (!open.empty()) {
        const int at = open.back();
        open.pop_back();
        for (const int source : from[static_cast<std::size_t>(at)])
            if (!found[static_cast<std::size_t>(source)]) {
                found[static_cast<std::size_t>(source)] = true;
                open.push_back(source);
            }
    }
    return found;
}

bool wouldLoop(const Routing& routing, int from, int to) {
    return !valid(from, to) || feeders(routing, from)[static_cast<std::size_t>(to)];
}

} // namespace zest
