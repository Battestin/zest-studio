#include "Editing.hpp"
#include "Arrange.hpp"
#include "SampleEdit.hpp"
#include <cstring>
#include <map>
#include <numeric>
#include <set>
#include <tuple>

void History::checkpoint(const Project& project) {
    undo_.push_back(project);
    const auto most = static_cast<size_t>(juce::jlimit(10, 999, prefs::number("desfazer.maximo", 100)));
    while (undo_.size() > most) undo_.erase(undo_.begin());
    redo_.clear();
}

bool History::travel(Project& project, std::vector<Project>& from, std::vector<Project>& to) {
    if (from.empty()) return false;
    to.push_back(project);
    // o que está escolhido (canal, pattern e trecho da música) é da interface: desfazer não deve trocá-lo
    const int channel = project.currentChannel, pattern = project.currentPattern, version = project.currentArrangement;
    const bool loop = project.loopOn;
    const float start = project.loopStart, end = project.loopEnd;
    project = from.back();
    from.pop_back();
    if (project.currentArrangement == version) project.loopOn = loop, project.loopStart = start, project.loopEnd = end;
    project.currentChannel = juce::jmin(channel, static_cast<int>(project.channels.size()) - 1);
    project.currentPattern = juce::jmin(pattern, static_cast<int>(project.patterns.size()) - 1);
    return true;
}

std::vector<const Project*> History::states(const Project& now) const {
    std::vector<const Project*> out;
    for (const auto& p : undo_) out.push_back(&p);
    out.push_back(&now);
    for (auto it = redo_.rbegin(); it != redo_.rend(); ++it) out.push_back(&*it);
    return out;
}

bool History::undo(Project& project) { return travel(project, undo_, redo_); }
bool History::redo(Project& project) { return travel(project, redo_, undo_); }

juce::String nextName(const juce::String& name, const juce::StringArray& used) {
    const int at = name.lastIndexOf(" #");
    const auto base = at > 0 && juce::CharacterFunctions::isDigit(name[at + 2]) ? name.substring(0, at) : name;
    for (int n = 2;; ++n) {
        const auto wanted = base + " #" + juce::String(n);
        if (std::none_of(used.begin(), used.end(), [&](const juce::String& other) { return other == wanted || other.startsWith(wanted + " "); })) return wanted;
    }
}

namespace edit {

int noteAt(const Notes& notes, int channel, float step, int key, float minWidth) {
    for (int i = static_cast<int>(notes.size()) - 1; i >= 0; --i) {
        const auto& n = notes[static_cast<size_t>(i)];
        if (n.channel == channel && n.key == key && step >= n.start && step < n.start + juce::jmax(n.length, minWidth))
            return i;
    }
    return -1;
}

Selection allOf(const Notes& notes, int channel) {
    Selection s;
    for (size_t i = 0; i < notes.size(); ++i)
        if (notes[i].channel == channel) s.push_back(i);
    return s;
}

size_t add(Notes& notes, int channel, float start, float length, int key, float velocity) {
    start = juce::jlimit(0.0f, kMaxSteps - 0.25f, start);
    notes.push_back({start, length, channel, juce::jlimit(0, kKeys - 1, key), velocity});
    return notes.size() - 1;
}

bool overlaps(const Notes& notes, int channel, int key, float start, float length) {
    for (const auto& n : notes)
        if (n.channel == channel && n.key == key && start < n.start + n.length && start + length > n.start) return true;
    return false;
}

void erase(Notes& notes, const Selection& selection) {
    Notes kept;
    kept.reserve(notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
        if (std::find(selection.begin(), selection.end(), i) == selection.end()) kept.push_back(notes[i]);
    notes.swap(kept);
}

void move(Notes& notes, const Selection& selection, const Notes& origin, float steps, int keys) {
    jassert(selection.size() == origin.size());
    // o grupo anda junto: o limite é dado pela nota mais próxima da borda
    for (const auto& n : origin) {
        steps = juce::jlimit(-n.start, kMaxSteps - 0.25f - n.start, steps);
        keys = juce::jlimit(-n.key, kKeys - 1 - n.key, keys);
    }
    for (size_t i = 0; i < selection.size(); ++i) {
        notes[selection[i]].start = origin[i].start + steps;
        notes[selection[i]].key = origin[i].key + keys;
    }
}

void resize(Notes& notes, const Selection& selection, const Notes& origin, float steps, float minimum) {
    jassert(selection.size() == origin.size());
    for (size_t i = 0; i < selection.size(); ++i)
        notes[selection[i]].length = juce::jlimit(minimum, kMaxSteps, origin[i].length + steps);
}

bool slice(Notes& notes, size_t index, float at) {
    const auto n = notes[index];
    if (at <= n.start || at >= n.start + n.length) return false;
    notes[index].length = at - n.start;
    auto rest = n;
    rest.start = at;
    rest.length = n.start + n.length - at;
    notes.push_back(rest);
    return true;
}

void quantize(Notes& notes, const Selection& selection, float snap) {
    for (auto i : selection) notes[i].start = std::round(notes[i].start / snap) * snap;
}

void transpose(Notes& notes, const Selection& selection, int semitones) {
    for (auto i : selection) notes[i].key = juce::jlimit(0, kKeys - 1, notes[i].key + semitones);
}

Notes copy(const Notes& notes, const Selection& selection) {
    Notes out;
    for (auto i : selection) out.push_back(notes[i]);
    return out;
}

Selection paste(Notes& notes, const Notes& clipboard, int channel) {
    Selection s;
    for (auto n : clipboard) {
        n.channel = channel;
        s.push_back(notes.size());
        notes.push_back(n);
    }
    return s;
}

Selection duplicate(Notes& notes, const Selection& selection) {
    if (selection.empty()) return {};
    auto copies = copy(notes, selection);
    float first = kMaxSteps, last = 0;
    for (const auto& n : copies) {
        first = juce::jmin(first, n.start);
        last = juce::jmax(last, n.start + n.length);
    }
    const float span = std::ceil(last - first);
    for (auto& n : copies) n.start = juce::jmin(kMaxSteps - 0.25f, n.start + span);
    return paste(notes, copies, copies.front().channel);
}

} // namespace edit

// ---------------- patterns ----------------

namespace patterns {
namespace {
/** Refaz as referências: `where[i]` é o novo índice do pattern i, ou -1 se ele saiu. */
void follow(Project& project, const std::vector<int>& where) {
    const auto moved = [&](int i) { return i >= 0 && i < static_cast<int>(where.size()) ? where[static_cast<size_t>(i)] : -1; };
    project.eachArrangement([&](Arrangement& a) {
        a.clips.erase(std::remove_if(a.clips.begin(), a.clips.end(), [&](const Clip& c) { return c.isPattern() && moved(c.pattern) < 0; }), a.clips.end());
        for (auto& c : a.clips)
            if (c.isPattern()) c.pattern = moved(c.pattern);
        for (auto& t : a.tracks)
            if (t.content.kind == ClipSource::Pattern) {
                t.content.index = moved(t.content.index);
                if (t.content.index < 0) t.content = {};
            }
    });
    for (size_t s = project.scenes.size(); s-- > 0;) {
        auto& list = project.scenes[s].patterns;
        for (auto& p : list) p = moved(p);
        list.erase(std::remove(list.begin(), list.end(), -1), list.end());
        if (list.empty()) project.scenes.erase(project.scenes.begin() + static_cast<std::ptrdiff_t>(s));
    }
}
std::vector<int> identity(const Project& project) {
    std::vector<int> where(project.patterns.size());
    for (size_t i = 0; i < where.size(); ++i) where[i] = static_cast<int>(i);
    return where;
}
} // namespace

int insert(Project& project, int at, Pattern pattern) {
    if (project.patterns.size() >= 999) return -1;
    at = juce::jlimit(0, static_cast<int>(project.patterns.size()), at);
    auto where = identity(project);
    for (auto& i : where)
        if (i >= at) ++i;
    follow(project, where);
    project.patterns.insert(project.patterns.begin() + at, std::move(pattern));
    project.currentPattern = at;
    return at;
}

void remove(Project& project, int index) {
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) return;
    auto where = identity(project);
    for (auto& i : where) i = i == index ? -1 : i > index ? i - 1 : i;
    follow(project, where);
    if (project.patterns.size() == 1) {
        project.patterns.front() = {};
        project.patterns.front().name = "Pattern 1";
    } else {
        project.patterns.erase(project.patterns.begin() + index);
    }
    if (project.currentPattern > index) --project.currentPattern;
    project.currentPattern = juce::jlimit(0, static_cast<int>(project.patterns.size()) - 1, project.currentPattern);
}

void sort(Project& project, rack::Order by) {
    std::vector<size_t> order(project.patterns.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const auto &x = project.patterns[a], &y = project.patterns[b];
        return by == rack::Order::Colour ? rack::hueOf(x.colour) < rack::hueOf(y.colour) : x.name.compareNatural(y.name) < 0;
    });
    auto where = identity(project);
    std::vector<Pattern> sorted;
    for (size_t i = 0; i < order.size(); ++i) {
        where[order[i]] = static_cast<int>(i);
        sorted.push_back(project.patterns[order[i]]);
    }
    follow(project, where);
    project.patterns = std::move(sorted);
    project.currentPattern = where[static_cast<size_t>(project.currentPattern)];
}
bool move(Project& project, int index, int delta) {
    const int other = index + delta, count = static_cast<int>(project.patterns.size());
    if (index < 0 || index >= count || other < 0 || other >= count || delta == 0) return false;
    auto where = identity(project);
    std::swap(where[static_cast<size_t>(index)], where[static_cast<size_t>(other)]);
    follow(project, where);
    std::swap(project.patterns[static_cast<size_t>(index)], project.patterns[static_cast<size_t>(other)]);
    if (project.currentPattern == index) project.currentPattern = other;
    else if (project.currentPattern == other) project.currentPattern = index;
    return true;
}

juce::String nextName(const Project& project, const juce::String& name) {
    juce::StringArray used;
    for (const auto& p : project.patterns) used.add(p.name);
    return ::nextName(name, used);
}

bool used(const Project& project, int index) {
    for (int i = 0; i < static_cast<int>(project.arrangements.size()); ++i) {
        const auto& clips = project.arrangement(i).clips;
        if (std::any_of(clips.begin(), clips.end(), [index](const Clip& c) { return c.isPattern() && c.pattern == index; })) return true;
    }
    return false;
}
int nextEmpty(const Project& project, int from) {
    for (int i = juce::jmax(0, from + 1); i < static_cast<int>(project.patterns.size()); ++i)
        if (project.patterns[static_cast<size_t>(i)].notes.empty()) return i;
    return -1;
}

int splitByChannel(Project& project, int index) {
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) return 0;
    const auto source = project.patterns[static_cast<size_t>(index)];
    std::vector<int> used;
    for (const auto& n : source.notes)
        if (std::find(used.begin(), used.end(), n.channel) == used.end()) used.push_back(n.channel);
    std::sort(used.begin(), used.end());
    int made = 0;
    const int length = juce::roundToInt(project.lengthOf(source));
    for (size_t u = 0; u < used.size(); ++u) {
        const int channel = used[u];
        Pattern part = source;
        part.steps = length; // todas do tamanho do original
        part.notes.clear();
        for (const auto& n : source.notes)
            if (n.channel == channel) part.notes.push_back(n);
        if (used.size() > 1) part.name = (source.name + " - " + project.channels[static_cast<size_t>(channel)].name).substring(0, 64);
        if (u == 0) {
            project.patterns[static_cast<size_t>(index)] = part;
            continue;
        }
        if (project.patterns.size() >= 999) break;
        project.patterns.push_back(part);
        ++made;
        project.eachArrangement([&](Arrangement& a) {
            for (size_t i = 0, before = a.clips.size(); i < before && a.clips.size() < kMaxClips; ++i) {
                auto clip = a.clips[i];
                if (!clip.isPattern() || clip.pattern != index) continue;
                clip.pattern = static_cast<int>(project.patterns.size()) - 1;
                for (int t = clip.track + 1; t < kTracks; ++t) { // a primeira pista livre abaixo
                    clip.track = t;
                    if (std::none_of(a.clips.begin(), a.clips.end(), [&](const Clip& c) {
                            return c.track == t && c.start < clip.start + clip.length && project.clipEnd(c) > clip.start;
                        }))
                        break;
                }
                a.clips.push_back(clip);
            }
        });
    }
    return made;
}
} // namespace patterns

namespace rack {

bool add(Project& project, zest::Instrument type, int at) {
    const int count = static_cast<int>(project.channels.size());
    if (count >= zest::kMaxChannels) return false;
    project.channels.push_back(makeChannel(type)); // sai direto no Master até alguém escolher um canal do mixer
    if (at >= 0 && at < count) { // no lugar do canal `at`, que desce
        std::vector<int> to;
        for (int c = 0; c < count; ++c) to.push_back(c < at ? c : c + 1);
        to.push_back(at);
        remap(project, to);
    } else {
        at = count;
    }
    project.currentChannel = at;
    select(project, {at});
    return true;
}

void remap(Project& project, const std::vector<int>& to) {
    const int count = static_cast<int>(project.channels.size());
    const auto place = [&](int c) { return c >= 0 && c < count ? to[static_cast<size_t>(c)] : -1; };
    const auto gone = [&](int c) { return place(c) < 0; };
    const auto prune = [](auto& list, auto dead) { list.erase(std::remove_if(list.begin(), list.end(), dead), list.end()); };
    // a automação de um canal apagado sai junto, a não ser que ela também mova outra coisa
    arrange::dropControls(project, [&](const AutomationLane::Control& c) { return c.slot == kInstrumentSlot && gone(c.insert); });
    for (auto& lane : project.automation) {
        if (lane.slot == kInstrumentSlot) lane.insert = place(lane.insert);
        for (auto& c : lane.others)
            if (c.slot == kInstrumentSlot) c.insert = place(c.insert);
    }

    std::vector<ChannelData> channels(static_cast<size_t>(std::count_if(to.begin(), to.end(), [](int at) { return at >= 0; })));
    for (int c = 0; c < count; ++c)
        if (!gone(c)) channels[static_cast<size_t>(place(c))] = std::move(project.channels[static_cast<size_t>(c)]);
    project.channels = std::move(channels);
    for (auto& pattern : project.patterns) {
        prune(pattern.notes, [&](const zest::Note& n) { return gone(n.channel); });
        for (auto& n : pattern.notes) n.channel = place(n.channel);
        prune(pattern.loops, [&](const auto& loop) { return gone(loop.first); });
        for (auto& loop : pattern.loops) loop.first = place(loop.first);
        if (pattern.padAudio >= 0) pattern.padAudio = place(pattern.padAudio); // o áudio de um botão do modo performance acompanha
    }
    const auto out = [&](const ClipSource& s) { return s.kind == ClipSource::Audio && gone(s.index); };
    project.eachArrangement([&](Arrangement& a) {
        prune(a.clips, [&](const Clip& c) { return out(sourceOf(c)); });
        for (auto& c : a.clips)
            if (c.isAudio()) c.channel = place(c.channel);
        for (auto& t : a.tracks) {
            if (out(t.content)) t.content = {};
            if (t.content.kind == ClipSource::Audio) t.content.index = place(t.content.index);
            if (t.mode != TrackInfo::Instrument) continue;
            if (gone(t.target)) t.mode = TrackInfo::Free, t.target = 0;
            else t.target = place(t.target);
        }
    });
    auto& links = project.midiLinks;
    prune(links, [&](const MidiLink& l) { return l.ofChannel() && gone(l.channel); });
    for (auto& l : links)
        if (l.ofChannel()) l.channel = place(l.channel);
    // o canal em foco: ele mesmo ou, se saiu, o que ficou no lugar
    int current = project.currentChannel;
    if (gone(current)) {
        current = 0;
        for (int c = 0; c < project.currentChannel; ++c) current += gone(c) ? 0 : 1;
    } else {
        current = place(current);
    }
    project.currentChannel = juce::jlimit(0, static_cast<int>(project.channels.size()) - 1, current);
}

bool remove(Project& project, int index) { return remove(project, std::vector<int>{index}); }

bool remove(Project& project, const std::vector<int>& which) {
    const int count = static_cast<int>(project.channels.size());
    std::vector<int> to;
    int next = 0;
    for (int c = 0; c < count; ++c) to.push_back(std::find(which.begin(), which.end(), c) != which.end() ? -1 : next++);
    if (next == 0 || next == count) return false;
    remap(project, to);
    return true;
}

std::vector<int> selected(const Project& project) {
    std::vector<int> out;
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (project.channels[static_cast<size_t>(c)].selected) out.push_back(c);
    if (out.empty()) out.push_back(project.currentChannel);
    return out;
}

void select(Project& project, const std::vector<int>& which) {
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        project.channels[static_cast<size_t>(c)].selected = std::find(which.begin(), which.end(), c) != which.end();
    if (!which.empty() && std::find(which.begin(), which.end(), project.currentChannel) == which.end()) project.currentChannel = which.front();
}

/** Põe os canais em outra ordem: `order[i]` é o canal que vai para a posição i. */
static void reorder(Project& project, const std::vector<int>& order) {
    std::vector<int> to(order.size());
    for (size_t i = 0; i < order.size(); ++i) to[static_cast<size_t>(order[i])] = static_cast<int>(i);
    remap(project, to);
}

bool move(Project& project, int delta) {
    const int count = static_cast<int>(project.channels.size());
    std::vector<int> order(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) order[static_cast<size_t>(i)] = i;
    const auto which = selected(project);
    const auto chosen = [&](int c) { return std::find(which.begin(), which.end(), c) != which.end(); };
    bool moved = false;
    for (int k = 0; k < count; ++k) { // o bloco escolhido troca de lugar com o vizinho
        const int i = delta < 0 ? k : count - 1 - k, other = i + (delta < 0 ? -1 : 1);
        if (other < 0 || other >= count || !chosen(order[static_cast<size_t>(i)]) || chosen(order[static_cast<size_t>(other)])) continue;
        std::swap(order[static_cast<size_t>(i)], order[static_cast<size_t>(other)]);
        moved = true;
    }
    if (moved) reorder(project, order);
    return moved;
}

/** Matiz da cor, de 0 a 6; as sem cor vêm antes. */
float hueOf(juce::uint32 colour) {
    const auto part = [colour](int shift) { return static_cast<float>(colour >> shift & 0xff); };
    const float r = part(16), g = part(8), b = part(0), high = juce::jmax(r, g, b), range = high - juce::jmin(r, g, b);
    if (colour == 0 || range <= 0) return -1;
    if (high <= r) return std::fmod((g - b) / range + 6, 6.0f);
    return high <= g ? (b - r) / range + 2 : (r - g) / range + 4;
}

void sort(Project& project, Order by, std::vector<int> among) {
    if (among.empty())
        for (size_t i = 0; i < project.channels.size(); ++i) among.push_back(static_cast<int>(i));
    auto sorted = among;
    std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) {
        const auto &x = project.channels[static_cast<size_t>(a)], &y = project.channels[static_cast<size_t>(b)];
        switch (by) {
            case Order::Colour: return hueOf(x.colour) < hueOf(y.colour);
            case Order::Name: return x.name.compareNatural(y.name) < 0;
            case Order::Insert: return x.config.insert < y.config.insert;
            case Order::Type: return x.config.type < y.config.type;
        }
        return false;
    });
    std::sort(among.begin(), among.end());
    std::vector<int> order(project.channels.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    for (size_t i = 0; i < among.size(); ++i) order[static_cast<size_t>(among[i])] = sorted[i];
    reorder(project, order);
}

bool clone(Project& project, bool links) {
    const auto which = selected(project);
    if (project.channels.size() + which.size() > static_cast<size_t>(zest::kMaxChannels)) return false;
    const int at = which.back() + 1, count = static_cast<int>(project.channels.size()), extra = static_cast<int>(which.size());
    for (const int c : which) {
        auto copy = project.channels[static_cast<size_t>(c)];
        copy.id = makeChannel(copy.config.type).id;
        copy.name = nextName(project, copy.name);
        project.channels.push_back(std::move(copy));
    }
    std::vector<int> to(project.channels.size());
    for (int c = 0; c < count; ++c) to[static_cast<size_t>(c)] = c < at ? c : c + extra;
    for (int i = 0; i < extra; ++i) to[static_cast<size_t>(count + i)] = at + i;
    remap(project, to);
    std::vector<int> fresh;
    for (int i = 0; i < extra; ++i) fresh.push_back(at + i);
    if (links)
        for (size_t i = 0, before = project.midiLinks.size(); i < before; ++i) {
            auto link = project.midiLinks[i];
            const auto source = std::find(which.begin(), which.end(), link.channel);
            if (!link.ofChannel() || source == which.end()) continue; // os originais ficam antes de `at`: o índice é o mesmo
            link.channel = at + static_cast<int>(source - which.begin());
            project.midiLinks.push_back(link);
        }
    select(project, fresh);
    project.currentChannel = at;
    return true;
}

int cloneOne(Project& project, int channel) {
    std::vector<int> chosen; // quem estava marcado, sem contar o que só está em foco
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (project.channels[static_cast<size_t>(c)].selected) chosen.push_back(c);
    const int current = project.currentChannel;
    select(project, {channel});
    const bool done = clone(project);
    const int made = done ? channel + 1 : static_cast<int>(project.channels.size());
    for (auto& c : chosen) c += c >= made ? 1 : 0;
    select(project, chosen);
    project.currentChannel = current >= made ? current + 1 : current;
    return done ? made : -1;
}

juce::String nextName(const Project& project, const juce::String& name) {
    juce::StringArray used;
    for (const auto& c : project.channels) used.add(c.name);
    return ::nextName(name, used);
}

/** Os inserts em uso: um canal ou uma pista de áudio toca nele, outro insert manda som para ele ou ele tem efeitos. */
static std::set<int> busyInserts(const Project& project, const std::vector<int>& without = {}) {
    std::set<int> busy;
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (std::find(without.begin(), without.end(), c) == without.end()) busy.insert(project.channels[static_cast<size_t>(c)].config.insert);
    for (int i = 0; i < static_cast<int>(project.arrangements.size()); ++i)
        for (const auto& t : project.arrangement(i).tracks)
            if (t.mode == TrackInfo::Audio) busy.insert(t.target);
    for (int i = 0; i < zest::kInserts; ++i) {
        if (project.insert(i).hasEffects()) busy.insert(i);
        for (const auto& route : project.insert(i).routes) busy.insert(route.to);
    }
    return busy;
}

void toFreeInserts(Project& project) {
    const auto which = selected(project);
    auto busy = busyInserts(project, which);
    int next = 1;
    for (const int c : which) {
        while (next < zest::kInserts - 1 && busy.count(next) > 0) ++next;
        project.channels[static_cast<size_t>(c)].config.insert = next;
        project.strips = juce::jmax(project.strips, next);
        busy.insert(next);
    }
}

int freeInsert(const Project& project) {
    const auto busy = busyInserts(project);
    for (int i = 1; i < zest::kInserts; ++i)
        if (busy.count(i) == 0) return i;
    return 0;
}

void swap(Project& project, int a, int b) {
    std::vector<int> to(project.channels.size());
    std::iota(to.begin(), to.end(), 0);
    std::swap(to[static_cast<size_t>(a)], to[static_cast<size_t>(b)]);
    remap(project, to);
}

void setLoopPoint(Pattern& pattern, int channel, int point) {
    auto& loops = pattern.loops;
    const auto at = std::find_if(loops.begin(), loops.end(), [=](const auto& l) { return l.first == channel; });
    if (at != loops.end()) at->second = point;
    else loops.emplace_back(channel, point);
}

void rotate(Project& project, int channel, int steps) {
    auto& pattern = project.pattern();
    const float length = project.lengthOf(pattern), turn = project.loopOf(pattern, channel) > 0 ? project.loopOf(pattern, channel) : length;
    for (auto& n : pattern.notes)
        if (n.channel == channel) n.start = std::fmod(n.start + static_cast<float>(steps) + turn, turn);
}

void fill(Project& project, int channel, int every, int offset, float velocity) {
    auto& pattern = project.pattern();
    const float length = project.lengthOf(pattern);
    auto& notes = pattern.notes;
    notes.erase(std::remove_if(notes.begin(), notes.end(), [=](const zest::Note& n) { return n.channel == channel; }), notes.end());
    const int key = defaultKey(project.channels[static_cast<size_t>(channel)].config);
    for (float at = static_cast<float>(offset); at < length; at += static_cast<float>(juce::jmax(1, every))) {
        zest::Note n{at, 1, channel, key, velocity};
        n.step = true;
        notes.push_back(n);
    }
}

std::vector<zest::Note> take(const Project& project, int channel) {
    std::vector<zest::Note> out;
    for (const auto& n : project.pattern().notes)
        if (n.channel == channel) out.push_back(n);
    return out;
}

void put(Project& project, int channel, std::vector<zest::Note> notes) {
    auto& all = project.pattern().notes;
    all.erase(std::remove_if(all.begin(), all.end(), [=](const zest::Note& n) { return n.channel == channel; }), all.end());
    for (auto& n : notes) {
        n.channel = channel;
        all.push_back(n);
    }
}

void burnLoops(Project& project, const std::vector<int>& which) {
    auto& pattern = project.pattern();
    const auto played = project.playedNotes(pattern);
    const float length = project.lengthOf(pattern);
    for (const int c : which) {
        if (project.loopOf(pattern, c) <= 0) continue;
        std::vector<zest::Note> notes;
        for (const auto& n : played)
            if (n.channel == c) notes.push_back(n);
        put(project, c, std::move(notes));
        auto& loops = pattern.loops;
        loops.erase(std::remove_if(loops.begin(), loops.end(), [=](const auto& l) { return l.first == c; }), loops.end());
    }
    pattern.steps = static_cast<int>(length); // o tamanho não muda por causa disso
}

void burnEffects(Project& project, int channel) {
    auto one = project;
    one.swing = 0;
    one.pitch = 0;
    auto& pattern = one.pattern();
    pattern.notes = take(project, channel);
    pattern.steps = static_cast<int>(project.lengthOf(project.pattern()));
    std::vector<zest::Note> notes;
    for (const auto& n : one.afterEffects(one.sequence(Mode::Pattern)))
        if (n.channel == channel) notes.push_back(n);
    put(project, channel, std::move(notes));
    auto& c = project.channels[static_cast<size_t>(channel)];
    c.chord = 0;
    c.random = 0;
    c.scaleLock = -1;
    c.config.arp = {};
    c.config.echo = {};
    c.config.gate = zest::kLongestNote;
}

void solo(Project& project, int index) {
    const auto each = [&](const auto& action) {
        for (int i = 0; i < static_cast<int>(project.channels.size()); ++i)
            if (auto& c = project.channels[static_cast<size_t>(i)]; i == index || !c.lockMute) action(i, c);
    };
    bool already = true;
    each([&](int i, const ChannelData& c) { already = already && c.muted == (i != index); });
    if (!already) SoloMemory::keep(project, SoloMemory::Channels, [&](const auto& put) { each([&](int, const ChannelData& c) { put(c.id, c.muted); }); });
    const SoloMemory memory(project, SoloMemory::Channels, already);
    each([&](int i, ChannelData& c) { c.muted = already ? memory.before(c.id) : i != index; });
}

void cutItself(Project& project, int channel) {
    auto& c = project.channels[static_cast<size_t>(channel)].config;
    if (c.cutGroup > 0 && c.cutGroup == c.cutBy) {
        c.cutGroup = c.cutBy = 0;
        return;
    }
    std::set<int> used;
    for (const auto& other : project.channels) used.insert({other.config.cutGroup, other.config.cutBy});
    int free = 1;
    while (free < 99 && used.count(free) > 0) ++free;
    c.cutGroup = c.cutBy = free;
}

std::vector<int> children(const Project& project, int layer) {
    const auto& ids = project.channels[static_cast<size_t>(layer)].layer;
    std::vector<int> out;
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (c != layer && std::find(ids.begin(), ids.end(), project.channels[static_cast<size_t>(c)].id) != ids.end()) out.push_back(c);
    return out;
}

void splitChildren(Project& project, int layer, bool split) {
    int key = project.channels[static_cast<size_t>(layer)].config.root;
    for (const int child : children(project, layer)) {
        auto& c = project.channels[static_cast<size_t>(child)].config;
        c.root = split ? key : 60;
        c.lowKey = split ? key : 0;
        c.highKey = split ? key : 127;
        key = juce::jmin(127, key + 1);
    }
}

const std::vector<Style>& styles() {
    using I = zest::Instrument;
    static const std::vector<Style> list = {
        {"House", {{I::Kick, "X...X...X...X..."}, {I::Clap, "....x.......x..."}, {I::Hat, "..x...x...x...x."}, {I::Rim, "...o..o....o..o."}}},
        {"Techno", {{I::Kick, "X...X...X...X..."}, {I::Hat, "o.x.o.x.o.x.o.x2"}, {I::Rim, "...x..x....x...."}, {I::Cymbal, "..o...o...o...o."}}},
        {"Trap", {{I::Kick, "X......x..X....."}, {I::Snare, "........X......."}, {I::Hat, "x.x.x.3.x.x.x2x4"}, {I::Bass808, "X......x..X....."}}},
        {"Hip hop", {{I::Kick, "X..x...x..X....."}, {I::Snare, "....X.......X..o"}, {I::Hat, "x.x.x.x.x.xox.x."}}},
        {"Drill", {{I::Kick, "X.....x...x....."}, {I::Snare, "......X.......X."}, {I::Hat, "x..x..x..x..x.x3"}, {I::Bass808, "X.....x...x....."}}},
        {"Reggaeton", {{I::Kick, "X...X...X...X..."}, {I::Snare, "...x..x....x..x."}, {I::Hat, "x.o.x.o.x.o.x.o."}}},
        {"Funk", {{I::Kick, "X..x..x.....x..."}, {I::Clap, "...x..x....x.x.."}, {I::Tom, "x.....o...x....."}, {I::Hat, "..x...x...x...x."}}},
        {"Drum and bass", {{I::Kick, "X.........x....."}, {I::Snare, "....X.......X..o"}, {I::Hat, "x.x.x.x.x.x.x.x."}, {I::Cymbal, "..o...o...o...o."}}},
        {"Rock", {{I::Kick, "X.....x.X......."}, {I::Snare, "....X.......X..."}, {I::Hat, "x.x.x.x.x.x.x.x."}, {I::Cymbal, "X..............."}}},
        {"Samba", {{I::Tom, "o...X..o...oX..o"}, {I::Rim, "x.xx.x.xx.x.xx.x"}, {I::Hat, "xoxxxoxxxoxxxoxx"}}},
    };
    return list;
}

void startBeat(Project& project, const Style& style) {
    std::vector<int> used;
    auto& pattern = project.pattern();
    const float length = project.lengthOf(pattern);
    for (const auto& part : style.parts) {
        int channel = -1;
        for (int c = 0; c < static_cast<int>(project.channels.size()) && channel < 0; ++c)
            if (project.channels[static_cast<size_t>(c)].config.type == part.type && std::find(used.begin(), used.end(), c) == used.end()) channel = c;
        if (channel < 0) {
            if (!add(project, part.type)) continue;
            channel = project.currentChannel;
        }
        used.push_back(channel);
        put(project, channel, {});
        const int key = defaultKey(project.channels[static_cast<size_t>(channel)].config), size = static_cast<int>(std::strlen(part.steps));
        for (int s = 0; s < static_cast<int>(length); ++s) {
            const char what = part.steps[s % size];
            if (what == '.') continue;
            zest::Note n{static_cast<float>(s), 1, channel, key, what == 'o' ? 0.45f : what == 'X' ? 1.0f : 0.78f};
            n.step = true;
            if (what >= '2' && what <= '4') n.repeat = 1.0f / static_cast<float>(what - '0');
            pattern.notes.push_back(n);
        }
    }
    if (!used.empty()) select(project, {used.front()});
}

} // namespace rack

juce::Result importMidi(Project& project, const juce::File& file, int* notes, int* left) {
    const auto fail = [](const char* why) { return juce::Result::fail(juce::String::fromUTF8(why)); };
    juce::FileInputStream stream(file);
    juce::MidiFile midi;
    if (!stream.openedOk() || file.getSize() > 16 * 1024 * 1024 || !midi.readFrom(stream))
        return fail("Não foi possível ler este arquivo MIDI.");
    const int perQuarter = midi.getTimeFormat();
    if (perQuarter <= 0) return fail("Este MIDI usa tempo em quadros (SMPTE), que ainda não é suportado.");
    const double perStep = perQuarter / 4.0;

    Project next = project; // só vale se pelo menos uma nota entrar
    Pattern pattern;
    pattern.name = file.getFileNameWithoutExtension().substring(0, 64);
    int added = 0, skipped = 0;
    std::map<int, int> drums; // instrumento de percussão -> canal criado

    auto channelFor = [&next](zest::Instrument type, const juce::String& name) {
        if (!rack::add(next, type)) return -1;
        auto& made = next.channels.back();
        made.name = name.substring(0, 64);
        made.config.insert = juce::jmin(zest::kInserts - 1, static_cast<int>(next.channels.size())); // cada parte num canal do mixer
        next.strips = juce::jmax(next.strips, made.config.insert);
        return static_cast<int>(next.channels.size()) - 1;
    };

    for (int t = 0; t < midi.getNumTracks(); ++t) {
        juce::MidiMessageSequence track(*midi.getTrack(t));
        track.updateMatchedPairs();
        juce::String name;
        for (const auto* e : track)
            if (e->message.isTrackNameEvent()) name = e->message.getTextFromTextMetaEvent();
        int melody = -1;
        for (const auto* e : track) {
            const auto& m = e->message;
            if (!m.isNoteOn()) continue;
            const double start = m.getTimeStamp() / perStep;
            const double end = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / perStep : start + 1;
            if (start >= kMaxSteps - 0.25 || pattern.notes.size() >= 8192) {
                ++skipped;
                continue;
            }
            int channel = -1, key = m.getNoteNumber();
            if (m.getChannel() == 10) {
                const auto type = key == 35 || key == 36                 ? zest::Instrument::Kick
                                  : key == 38 || key == 40               ? zest::Instrument::Snare
                                  : key == 39                            ? zest::Instrument::Clap
                                                                         : zest::Instrument::Hat;
                auto found = drums.find(static_cast<int>(type));
                if (found == drums.end()) {
                    const int made = channelFor(type, instrumentName(type));
                    found = drums.emplace(static_cast<int>(type), made).first;
                }
                channel = found->second;
                if (channel >= 0) key = defaultKey(next.channels[static_cast<size_t>(channel)].config);
            } else {
                if (melody < 0)
                    melody = channelFor(zest::Instrument::Synth,
                                        name.isNotEmpty() ? name : "MIDI " + juce::String(t + 1));
                channel = melody;
            }
            if (channel < 0) {
                ++skipped;
                continue;
            }
            const float length = static_cast<float>(juce::jlimit(0.05, static_cast<double>(kMaxSteps), end - start));
            pattern.notes.push_back({static_cast<float>(start), length, channel, key, m.getFloatVelocity()});
            ++added;
        }
    }
    if (added == 0) return fail("O arquivo MIDI não tem notas que possam ser importadas.");
    next.patterns.push_back(std::move(pattern));
    next.currentPattern = static_cast<int>(next.patterns.size()) - 1;
    project = std::move(next);
    if (notes != nullptr) *notes = added;
    if (left != nullptr) *left = skipped;
    return juce::Result::ok();
}

namespace edit {

void humanize(Notes& notes, const Selection& selection, juce::int64 seed) {
    juce::Random random(seed);
    for (const auto i : selection) {
        auto& n = notes[i];
        n.velocity = juce::jlimit(0.05f, 1.0f, n.velocity + (random.nextFloat() - 0.5f) * 0.2f);
        n.start = juce::jlimit(0.0f, kMaxSteps - 0.25f, n.start + (random.nextFloat() - 0.5f) * 0.12f);
    }
}

Selection chord(Notes& notes, const Selection& selection, std::initializer_list<int> intervals) {
    Selection out = selection;
    for (const auto i : selection) {
        const auto root = notes[i]; // cópia: a lista cresce
        for (const int interval : intervals) {
            const int key = root.key + interval;
            if (key > 127 || notes.size() >= 8192) continue;
            bool exists = false;
            for (const auto& n : notes)
                exists = exists || (n.channel == root.channel && n.key == key && std::abs(n.start - root.start) < 0.01f);
            if (exists) continue;
            auto added = root;
            added.key = key;
            out.push_back(notes.size());
            notes.push_back(added);
        }
    }
    return out;
}

void strum(Notes& notes, const Selection& selection) {
    const Notes before = notes;
    for (const auto i : selection) {
        int below = 0; // quantas notas mais graves começam junto
        for (const auto j : selection)
            if (j != i && std::abs(before[j].start - before[i].start) < 0.01f && before[j].key < before[i].key) ++below;
        const float shift = juce::jmin(0.2f * static_cast<float>(below), juce::jmax(0.0f, before[i].length - 0.1f));
        notes[i].start = before[i].start + shift;
        notes[i].length = before[i].length - shift;
    }
}

Selection arpeggiate(Notes& notes, const Selection& selection, float step) {
    if (selection.empty() || step <= 0) return selection;
    Notes chosen = copy(notes, selection);
    std::sort(chosen.begin(), chosen.end(), [](const zest::Note& a, const zest::Note& b) {
        if (a.channel != b.channel) return a.channel < b.channel;
        if (std::abs(a.start - b.start) >= 0.01f) return a.start < b.start;
        return a.key < b.key;
    });
    Notes made;
    for (size_t i = 0; i < chosen.size();) {
        size_t end = i + 1;
        while (end < chosen.size() && chosen[end].channel == chosen[i].channel
               && std::abs(chosen[end].start - chosen[i].start) < 0.01f)
            ++end;
        const size_t voices = end - i;
        if (voices < 2) { // nota sozinha fica como está
            made.push_back(chosen[i]);
        } else {
            float length = 0;
            for (size_t k = i; k < end; ++k) length = juce::jmax(length, chosen[k].length);
            size_t k = 0;
            for (float at = 0; at < length - 0.01f && made.size() < 8192; at += step, ++k) {
                auto n = chosen[i + k % voices];
                n.start = chosen[i].start + at;
                n.length = juce::jmin(step, length - at);
                made.push_back(n);
            }
        }
        i = end;
    }
    erase(notes, selection);
    Selection out;
    for (const auto& n : made) {
        out.push_back(notes.size());
        notes.push_back(n);
    }
    return out;
}

bool inScale(int key, int root, bool minor) {
    const int degree = ((key - root) % 12 + 12) % 12;
    constexpr int major = 0b101010110101, natural = 0b010110101101; // um bit por semitom, do 0 ao 11
    return ((minor ? natural : major) >> degree) & 1;
}

void snapToScale(Notes& notes, const Selection& selection, int root, bool minor) {
    for (const auto i : selection) // nestas escalas, quem está fora tem um vizinho de baixo dentro
        if (!inScale(notes[i].key, root, minor) && notes[i].key > 0) --notes[i].key;
}

void legato(Notes& notes, const Selection& selection) {
    for (const auto i : selection) {
        float next = kMaxSteps;
        for (const auto j : selection)
            if (notes[j].start > notes[i].start + 0.01f) next = juce::jmin(next, notes[j].start);
        if (next < kMaxSteps) notes[i].length = next - notes[i].start;
    }
}

void invert(Notes& notes, const Selection& selection) {
    std::vector<size_t> left(selection.begin(), selection.end());
    while (!left.empty()) {
        const float start = notes[left.front()].start;
        std::vector<size_t> group, rest;
        for (const auto i : left) (std::abs(notes[i].start - start) < 0.01f ? group : rest).push_back(i);
        left = rest;
        if (group.size() < 2) continue; // uma nota sozinha não é acorde
        size_t low = group.front();
        for (const auto i : group)
            if (notes[i].key < notes[low].key) low = i;
        if (notes[low].key + 12 <= 127) notes[low].key += 12;
    }
}

void mirror(Notes& notes, const Selection& selection) {
    int low = 127, high = 0;
    for (const auto i : selection) {
        low = juce::jmin(low, notes[i].key);
        high = juce::jmax(high, notes[i].key);
    }
    for (const auto i : selection) notes[i].key = low + high - notes[i].key;
}

void quantizeEnds(Notes& notes, const Selection& selection, float grid) {
    if (!(grid > 0)) return;
    for (const auto i : selection) {
        const float end = std::round((notes[i].start + notes[i].length) / grid) * grid;
        // uma nota curta não some: ela vai até a próxima linha
        const float line = end > notes[i].start + 0.01f ? end : (std::floor(notes[i].start / grid) + 1) * grid;
        notes[i].length = juce::jmax(0.01f, line - notes[i].start);
    }
}

} // namespace edit

namespace edit {

void quantizeBy(Notes& notes, const Selection& selection, float grid, float strength) {
    if (grid <= 0) return;
    for (const auto i : selection) {
        auto& n = notes[i];
        n.start = juce::jmax(0.0f, n.start + (std::round(n.start / grid) * grid - n.start) * strength);
    }
}

Selection flam(Notes& notes, const Selection& selection) {
    Selection added;
    for (const auto i : selection) {
        if (notes.size() >= 8192 || notes[i].start < 0.25f) continue;
        auto grace = notes[i];
        grace.start -= 0.25f;
        grace.length = 0.25f;
        grace.velocity *= 0.5f;
        notes.push_back(grace);
        added.push_back(notes.size() - 1);
    }
    return added;
}

Selection glue(Notes& notes, const Selection& selection) {
    Selection keep, drop;
    Selection order = selection;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const auto &x = notes[a], &y = notes[b];
        return std::tie(x.channel, x.key, x.start) < std::tie(y.channel, y.key, y.start);
    });
    for (const auto i : order) {
        if (!keep.empty()) {
            auto& last = notes[keep.back()];
            if (last.channel == notes[i].channel && last.key == notes[i].key) {
                last.length = juce::jmax(last.start + last.length, notes[i].start + notes[i].length) - last.start;
                drop.push_back(i);
                continue;
            }
        }
        keep.push_back(i);
    }
    std::vector<zest::Note> merged;
    for (const auto i : keep) merged.push_back(notes[i]);
    auto gone = selection;
    erase(notes, gone);
    Selection result;
    for (const auto& n : merged) {
        notes.push_back(n);
        result.push_back(notes.size() - 1);
    }
    return result;
}

bool detectScale(const Notes& notes, const Selection& selection, int& root, bool& minor) {
    double weight[12] = {};
    for (const auto i : selection) weight[notes[i].key % 12] += notes[i].length;
    if (selection.empty()) return false;
    const int first = notes[*std::min_element(selection.begin(), selection.end(),
                                              [&](size_t a, size_t b) { return notes[a].start < notes[b].start; })].key % 12;
    double best = -1e18;
    for (const bool isMinor : {false, true})
        for (int r = 0; r < 12; ++r) {
            double score = 0;
            for (int k = 0; k < 12; ++k) score += weight[k] * (inScale(k, r, isMinor) ? 1.0 : -2.0);
            // desempate entre relativas: a tônica e a quinta costumam aparecer mais, e a música começa nela
            score += 0.35 * weight[r] + 0.2 * weight[(r + 7) % 12] + (first == r ? 0.5 : 0.0);
            if (score > best) {
                best = score;
                root = r;
                minor = isMinor;
            }
        }
    return true;
}

juce::String chordName(const Notes& notes, const Selection& selection) {
    bool present[12] = {};
    int lowest = 128, count = 0;
    for (const auto i : selection) {
        if (!present[notes[i].key % 12]) ++count;
        present[notes[i].key % 12] = true;
        lowest = juce::jmin(lowest, notes[i].key);
    }
    struct Shape {
        const char* name;
        int size, steps[4];
    };
    static const Shape shapes[] = {{" maior", 3, {0, 4, 7}},          {" menor", 3, {0, 3, 7}},
                                   {" diminuto", 3, {0, 3, 6}},       {" aumentado", 3, {0, 4, 8}},
                                   {" suspenso (sus4)", 3, {0, 5, 7}}, {" suspenso (sus2)", 3, {0, 2, 7}},
                                   {" com sétima", 4, {0, 4, 7, 10}}, {" com sétima maior", 4, {0, 4, 7, 11}},
                                   {" menor com sétima", 4, {0, 3, 7, 10}}};
    static const char* const names[12] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
    for (int turn = 0; turn < 12; ++turn) { // começa pela nota mais grave: é a leitura mais provável
        const int r = (lowest + turn) % 12;
        for (const auto& shape : shapes) {
            if (shape.size != count) continue;
            bool all = true;
            for (int k = 0; k < shape.size; ++k) all = all && present[(r + shape.steps[k]) % 12];
            if (all) return juce::String::fromUTF8(names[r]) + juce::String::fromUTF8(shape.name);
        }
    }
    return {};
}

} // namespace edit
