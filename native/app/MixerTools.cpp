#include "MixerTools.hpp"
#include "Arrange.hpp"
#include <algorithm>
#include <numeric>
#include <set>

namespace mixer {
namespace {
bool has(const Chosen& list, int insert) { return std::find(list.begin(), list.end(), insert) != list.end(); }
template <typename List, typename Dead>
void prune(List& list, Dead dead) {
    list.erase(std::remove_if(list.begin(), list.end(), dead), list.end());
}

/** Os que podem andar, sair e mandar som: nem o Master nem o Atual. Em ordem e sem repetir. */
Chosen strips(const Project& project, const Chosen& which) {
    std::set<int> found;
    for (const int i : which)
        if (i > 0 && i <= project.strips) found.insert(i);
    return {found.begin(), found.end()};
}

/** O destino de um botão de envio, ou -1 se o controle é outro. */
int destination(int control) { return control >= zest::kStripRoute ? control - zest::kStripRoute : -1; }

/** A lista de efeitos acaba no último lugar usado. */
void trim(MixerInsert& insert) {
    while (!insert.slots.empty() && insert.slots.back().empty()) insert.slots.pop_back();
}

/** Os efeitos com esses ids vão embora: as automações e os controladores deles também. */
void forget(Project& project, const std::set<int>& effects) {
    if (effects.empty()) return;
    arrange::dropControls(project, [&](const AutomationLane::Control& c) { return c.slot > 0 && effects.count(c.slot) > 0; });
    prune(project.midiLinks, [&](const MidiLink& l) { return l.target == MidiLink::EffectParam && effects.count(l.channel) > 0; });
}
} // namespace

// ---------------- a mesa ----------------

Chosen docked(const Project& project, MixerInsert::Dock dock) {
    Chosen out;
    for (int i = 1; i <= project.strips; ++i)
        if (project.insert(i).dock == dock) out.push_back(i);
    return out;
}

void renumber(Project& project, const std::vector<int>& to) {
    const auto place = [&](int i) { return i >= 0 && i < zest::kInserts ? to[static_cast<size_t>(i)] : i; }; // o Atual não muda
    const auto gone = [&](int i) { return i >= 0 && place(i) < 0; };

    // o que move os controles do canal e os envios para ele
    const auto lost = [&](int insert, int slot, int control) { return slot >= 0 && (gone(insert) || (slot == 0 && gone(destination(control)))); };
    const auto follow = [&](int& insert, int slot, int& control) {
        if (slot < 0) return; // de um canal do rack
        insert = place(insert);
        if (const int target = slot == 0 ? destination(control) : -1; target >= 0) control = zest::kStripRoute + place(target);
    };
    arrange::dropControls(project, [&](const AutomationLane::Control& c) { return lost(c.insert, c.slot, c.param); });
    for (auto& lane : project.automation) {
        follow(lane.insert, lane.slot, lane.param);
        for (auto& c : lane.others) follow(c.insert, c.slot, c.param);
        if (gone(lane.source) && lane.modulator == zest::Modulator::Follower) lane.modulator = zest::Modulator::None; // não há mais o que seguir
        lane.source = juce::jmax(0, place(lane.source));
    }
    std::set<int> effects;
    for (int i = 0; i < zest::kInserts; ++i)
        if (gone(i))
            for (const auto& s : project.insert(i).slots) effects.insert(s.id);
    auto& links = project.midiLinks;
    prune(links, [&](const MidiLink& l) {
        return l.target == MidiLink::Strip ? lost(l.channel, 0, l.extra) : l.target == MidiLink::EffectParam && effects.count(l.channel) > 0;
    });
    for (auto& l : links)
        if (l.target == MidiLink::Strip) follow(l.channel, 0, l.extra);

    // quem manda som para ele: os canais do rack, as pistas de áudio e os outros inserts
    for (auto& c : project.channels) c.config.insert = juce::jmax(0, place(c.config.insert));
    project.eachArrangement([&](Arrangement& a) {
        for (auto& t : a.tracks) {
            if (t.mode != TrackInfo::Audio) continue;
            if (gone(t.target)) t.mode = TrackInfo::Free;
            t.target = juce::jmax(0, place(t.target));
        }
    });
    for (auto& insert : project.inserts) {
        const bool sent = !insert.routes.empty();
        prune(insert.routes, [&](const zest::Route& r) { return gone(r.to); });
        for (auto& r : insert.routes) r.to = place(r.to);
        if (sent && insert.routes.empty()) insert.routes = {zest::Route{}};
        for (auto& s : insert.slots) s.sidechain = place(s.sidechain);
    }

    auto fresh = Project::freshMixer();
    for (int i = 0; i < zest::kStrips; ++i)
        if (!gone(i)) fresh[static_cast<size_t>(place(i))] = std::move(project.insert(i));
    project.inserts = std::move(fresh);
    if (!gone(project.currentInsert)) project.currentInsert = place(project.currentInsert);
}

int insert(Project& project, int at, int count, MixerInsert::Dock dock) {
    count = juce::jlimit(0, zest::kInserts - 1 - project.strips, count);
    if (count == 0) return 0;
    at = juce::jlimit(1, project.strips + 1, at);
    std::vector<int> to(zest::kInserts);
    for (int i = 0; i < zest::kInserts; ++i) {
        const int next = i < at ? i : i + count;
        to[static_cast<size_t>(i)] = next < zest::kInserts ? next : -1;
    }
    renumber(project, to);
    project.strips += count;
    for (int i = at; i < at + count; ++i) project.insert(i).dock = dock;
    return count;
}

void remove(Project& project, const Chosen& chosen) {
    const auto which = strips(project, chosen);
    if (which.empty()) return;
    std::vector<int> to(zest::kInserts);
    int next = 0;
    for (int i = 0; i < zest::kInserts; ++i) to[static_cast<size_t>(i)] = has(which, i) ? -1 : next++;
    renumber(project, to);
    project.strips -= static_cast<int>(which.size());
    if (project.currentInsert != zest::kCurrent) project.currentInsert = juce::jmin(project.currentInsert, project.strips); // o que ficou no lugar dele
}

bool move(Project& project, Chosen& which, int by) {
    which = strips(project, which);
    const int step = by < 0 ? -1 : 1;
    auto order = which; // o da frente anda primeiro
    if (step > 0) std::reverse(order.begin(), order.end());
    std::vector<int> there(zest::kInserts); // quem está em cada lugar
    std::iota(there.begin(), there.end(), 0);
    Chosen done;
    bool any = false;
    for (const int i : order) {
        const auto side = project.insert(i).dock;
        int next = i + step;
        const auto inside = [&] { return next > 0 && next <= project.strips; };
        while (inside() && project.insert(there[static_cast<size_t>(next)]).dock != side) next += step;
        const bool free = inside() && !has(done, next);
        if (free) std::swap(there[static_cast<size_t>(i)], there[static_cast<size_t>(next)]);
        any = any || free;
        done.push_back(free ? next : i);
    }
    if (!any) return false;
    std::vector<int> to(zest::kInserts);
    for (int i = 0; i < zest::kInserts; ++i) to[static_cast<size_t>(there[static_cast<size_t>(i)])] = i;
    renumber(project, to);
    std::sort(done.begin(), done.end());
    which = std::move(done);
    return true;
}

Chosen unused(const Project& project, bool named) {
    std::set<int> busy;
    for (const auto& c : project.channels) busy.insert(c.config.insert);
    for (int i = 0; i < static_cast<int>(project.arrangements.size()); ++i)
        for (const auto& t : project.arrangement(i).tracks)
            if (t.mode == TrackInfo::Audio) busy.insert(t.target);
    for (int i = 1; i <= project.strips; ++i)
        for (const auto& r : project.insert(i).routes)
            if (r.to != 0) busy.insert({i, r.to});
    Chosen out;
    for (int i = 1; i <= project.strips; ++i) {
        const auto& insert = project.insert(i);
        if (busy.count(i) > 0 || insert.hasInput()) continue;
        const bool plain = insert.name.isEmpty() && insert.colour == 0 && insert.icon.isEmpty() && !insert.hasEffects();
        if (plain || named) out.push_back(i);
    }
    return out;
}

void reset(Project& project, const Chosen& which) {
    std::set<int> effects;
    for (const int i : which) {
        auto& insert = project.insert(i);
        for (const auto& s : insert.slots)
            if (!s.empty()) effects.insert(s.id);
        MixerInsert usual;
        usual.routes = std::move(insert.routes);
        usual.dock = insert.dock;
        if (i == 0) usual.device = 0;
        insert = std::move(usual);
    }
    forget(project, effects);
}

// ---------------- grupos e aparência ----------------

Chosen groupOf(const Project& project, int insert) {
    if (insert < 1 || insert > project.strips) return {insert};
    const auto all = docked(project, project.insert(insert).dock);
    auto first = std::find(all.begin(), all.end(), insert), last = first + 1;
    while (first != all.begin() && !project.insert(*first).divider) --first;
    while (last != all.end() && !project.insert(*last).divider) ++last;
    return {first, last};
}

void group(Project& project, const Chosen& chosen, const juce::String& name, juce::uint32 colour) {
    const auto which = strips(project, chosen);
    for (const int i : which) {
        auto& insert = project.insert(i);
        if (name.isNotEmpty()) insert.name = name;
        if (colour != 0) insert.colour = colour;
    }
    // um divisor onde o grupo começa e outro onde ele acaba, e nenhum no meio
    using Dock = MixerInsert::Dock;
    for (const auto dock : {Dock::Left, Dock::Middle, Dock::Right}) {
        bool before = false;
        for (const int i : docked(project, dock)) {
            const bool inside = has(which, i);
            if (inside || before) project.insert(i).divider = inside != before;
            before = inside;
        }
    }
}

void submix(Project& project, int bus, const Chosen& chosen, const juce::String& name, juce::uint32 colour) {
    if (bus < 1 || bus > project.strips) return;
    auto which = chosen;
    which.push_back(bus);
    which = strips(project, which);
    group(project, which, name, colour);
    if (name.isNotEmpty()) project.insert(bus).name = name + " master";
    for (const int i : which) project.insert(i).routes = {zest::Route{i == bus ? 0 : bus}};
}

void paintGroup(Project& project, int insert) {
    for (const int i : groupOf(project, insert)) project.insert(i).colour = project.insert(insert).colour;
}

void gradient(Project& project, const Chosen& which, juce::uint32 first, juce::uint32 last) {
    const auto steps = juce::jmax(1.0f, static_cast<float>(which.size()) - 1);
    for (size_t n = 0; n < which.size(); ++n) {
        juce::uint32 mixed = 0;
        for (const int shift : {0, 8, 16, 24}) {
            const auto from = static_cast<float>(first >> shift & 0xff), to = static_cast<float>(last >> shift & 0xff);
            mixed |= static_cast<juce::uint32>(juce::roundToInt(from + (to - from) * static_cast<float>(n) / steps)) << shift;
        }
        project.insert(which[n]).colour = mixed;
    }
}

// ---------------- ligações ----------------

bool canReach(const Project& project, int from, int to) {
    return from > 0 && from < zest::kInserts && to >= 0 && to < zest::kInserts && !zest::wouldLoop(project.routing(), from, to);
}

bool connect(Project& project, int from, int to, Link how, bool only) {
    if (!canReach(project, from, to)) return false;
    auto& insert = project.insert(from);
    zest::Route route{to};
    if (const auto* now = insert.routeTo(to); now != nullptr && now->level > 0) route = *now; // continua no nível em que estava
    if (how == Link::Key) route.level = 0;
    if (only) insert.routes.clear();
    insert.unroute(to);
    const auto after = std::find_if(insert.routes.begin(), insert.routes.end(), [to](const zest::Route& r) { return r.to > to; });
    insert.routes.insert(after, route);
    return true;
}

void disconnect(Project& project, int from, int to) { project.insert(from).unroute(to); }

void resetRoutes(Project& project, const Chosen& which) {
    for (const int i : strips(project, which)) project.insert(i).routes = {zest::Route{}};
}

void unrouteInto(Project& project, const Chosen& which) {
    for (auto& insert : project.inserts) prune(insert.routes, [&](const zest::Route& r) { return has(which, r.to); });
}

Chosen sources(const Project& project, int insert) {
    Chosen out;
    for (int i = 1; i <= project.strips; ++i)
        if (project.insert(i).routeTo(insert) != nullptr) out.push_back(i);
    return out;
}

Chosen targets(const Project& project, int insert) {
    Chosen out;
    for (const auto& r : project.insert(insert).routes) out.push_back(r.to);
    return out;
}

// ---------------- efeitos ----------------

void removeEffect(Project& project, int insert, int place) {
    auto& slots = project.insert(insert).slots;
    if (place < 0 || place >= static_cast<int>(slots.size())) return;
    const int id = slots[static_cast<size_t>(place)].id;
    project.insert(insert).clear(place);
    if (id != 0) forget(project, {id});
}

bool openPlace(Project& project, int at, int place) {
    auto& insert = project.insert(at);
    if (insert.places >= zest::kSlots || place < 0) return false;
    if (place < static_cast<int>(insert.slots.size())) insert.slots.insert(insert.slots.begin() + place, PluginSlot{});
    ++insert.places;
    return true;
}

void closePlace(Project& project, int at, int place) {
    removeEffect(project, at, place);
    auto& insert = project.insert(at);
    if (place >= 0 && place < static_cast<int>(insert.slots.size())) insert.slots.erase(insert.slots.begin() + place);
    trim(insert);
    insert.places = juce::jmax(1, insert.places - 1);
}

void swapPlaces(Project& project, int at, int a, int b) {
    auto& insert = project.insert(at);
    if (juce::jmin(a, b) < 0 || juce::jmax(a, b) >= insert.places || a == b) return;
    const auto take = [&](int place) { return place < static_cast<int>(insert.slots.size()) ? insert.slots[static_cast<size_t>(place)] : PluginSlot{}; };
    auto first = take(a), second = take(b);
    insert.put(a, std::move(second));
    insert.put(b, std::move(first));
    trim(insert);
}

// ---------------- som ----------------

/** Quem continua soando no solo. */
static std::vector<bool> heard(const Project& project, const Chosen& which, bool feeding) {
    std::vector<bool> on(zest::kInserts);
    std::vector<int> open;
    const auto reach = [&](int i) {
        if (i < 0 || i >= zest::kInserts || on[static_cast<size_t>(i)]) return;
        on[static_cast<size_t>(i)] = true;
        open.push_back(i);
    };
    for (const int i : which) reach(i);
    while (!open.empty()) {
        const int at = open.back();
        open.pop_back();
        for (const auto& r : project.insert(at).routes)
            if (r.level > 0) reach(r.to);
    }
    if (!feeding && !has(which, 0)) return on;
    const auto routing = project.routing();
    for (const int i : which) {
        const auto from = zest::feeders(routing, i);
        for (size_t s = 0; s < from.size(); ++s) on[s] = on[s] || from[s];
    }
    return on;
}

bool isSolo(const Project& project, const Chosen& which, bool feeding) {
    const auto on = heard(project, which, feeding);
    bool any = false;
    for (int i = 1; i <= project.strips; ++i) {
        const auto& insert = project.insert(i);
        if (insert.locked) continue;
        if (insert.muted == on[static_cast<size_t>(i)]) return false;
        any = any || insert.muted;
    }
    return any;
}

void solo(Project& project, const Chosen& which, bool feeding) {
    const bool all = isSolo(project, which, feeding);
    const auto on = heard(project, which, feeding);
    if (!all) SoloMemory::keep(project, SoloMemory::Inserts, [&](const auto& put) { for (int i = 1; i <= project.strips; ++i) put(i, project.insert(i).muted); });
    const SoloMemory memory(project, SoloMemory::Inserts, all);
    for (int i = 1; i <= project.strips; ++i)
        if (auto& insert = project.insert(i); !insert.locked) insert.muted = all ? memory.before(i) : !on[static_cast<size_t>(i)];
}

// ---------------- canais do rack ----------------

std::vector<int> channelsOf(const Project& project, int insert) {
    std::vector<int> out;
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (project.channels[static_cast<size_t>(c)].config.insert == insert) out.push_back(c);
    return out;
}

bool route(Project& project, const std::vector<int>& channels, int insert, bool spread) {
    const int last = insert + (spread ? static_cast<int>(channels.size()) - 1 : 0);
    if (channels.empty() || insert < 0 || last >= zest::kInserts) return false;
    project.strips = juce::jmax(project.strips, last);
    for (const int c : channels) {
        auto& channel = project.channels[static_cast<size_t>(c)];
        channel.config.insert = insert;
        if (auto& target = project.insert(insert); insert > 0 && target.name.isEmpty()) {
            target.name = channel.name;
            if (target.colour == 0 && channel.colour != kChannelColours[0]) target.colour = channel.colour;
        }
        if (spread) ++insert;
    }
    return true;
}
} // namespace mixer
