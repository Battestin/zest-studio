#include "Arrange.hpp"
#include <map>
#include <set>
#include "NoteTools.hpp"
#include "SampleEdit.hpp"

namespace arrange {
namespace {
constexpr float kHair = 0.01f; // dois lugares mais próximos que isto, em passos, são o mesmo

double secondsBetween(const Project& p, double from, double to) { return p.secondsAt(to, Mode::Song) - p.secondsAt(from, Mode::Song); }
/** O passo que fica `seconds` depois (ou antes) deste. */
double stepAfter(const Project& p, double step, double seconds) { return zest::stepAt(p.tempo, p.tempoChanges, juce::jmax(0.0, p.secondsAt(step, Mode::Song) + seconds)); }

/** Só índices que existem, em ordem e sem repetir. */
Chosen clean(const Project& p, Chosen which) {
    std::sort(which.begin(), which.end());
    which.erase(std::unique(which.begin(), which.end()), which.end());
    which.erase(std::lower_bound(which.begin(), which.end(), p.clips.size()), which.end());
    return which;
}
template <class Test>
Chosen where(const Project& p, Test&& test) {
    Chosen out;
    for (size_t i = 0; i < p.clips.size(); ++i)
        if (test(p.clips[i])) out.push_back(i);
    return out;
}
/** Os que são só deste tipo. */
Chosen only(const Project& p, const Chosen& which, int kind) {
    auto out = clean(p, which);
    out.erase(std::remove_if(out.begin(), out.end(), [&](size_t i) { return sourceOf(p.clips[i]).kind != kind; }), out.end());
    return out;
}
/** Tira estes blocos e põe os novos no fim da lista. Devolve onde eles ficaram; nada muda se seriam demais. */
Chosen replace(Project& p, const Chosen& which, const std::vector<Clip>& made) {
    const auto gone = clean(p, which);
    if (p.clips.size() - gone.size() + made.size() > kMaxClips) return {};
    erase(p, gone);
    Chosen out;
    for (const auto& c : made) {
        out.push_back(p.clips.size());
        p.clips.push_back(c);
    }
    return out;
}

/** Uma ponta que nasceu de um corte: sem fade e, se o som continua no bloco do lado, sem amaciar. */
ClipFade cutEdge() {
    ClipFade f;
    f.declick = ClipFade::Automatic;
    return f;
}
/** Leva uma ponta para outro passo, com o conteúdo parado. Sem conferir os limites. */
void moveEdge(const Project& p, Clip& c, bool end, float to) {
    const float from = end ? p.clipEnd(c) : c.start;
    if (c.isAudio()) {
        const double file = secondsBetween(p, from, to) * p.clipSpeed(c); // de trás para a frente, o começo do bloco é o fim do arquivo
        c.duration = juce::jmax(0.001, c.duration + (end ? file : -file));
        if (end == c.reverse) c.offset = juce::jmax(0.0, c.offset + (end ? -file : file));
    } else {
        c.length += end ? to - from : from - to;
        if (!end) c.skip = juce::jmax(0.0f, c.skip + to - from);
    }
    if (!end) c.start = to;
}
/** O pedaço do bloco entre dois passos da música. */
Clip piece(const Project& p, Clip c, float from, float to) {
    if (to < p.clipEnd(c) - kHair) {
        moveEdge(p, c, true, to);
        c.out = cutEdge();
    }
    if (from > c.start + kHair) {
        moveEdge(p, c, false, from);
        c.in = cutEdge();
    }
    if (c.isAudio()) { // o fade que ficou não passa do pedaço
        const double length = p.clipSeconds(c);
        c.in.seconds = juce::jmin(c.in.seconds, length);
        c.out.seconds = juce::jmin(c.out.seconds, length - c.in.seconds);
    }
    return c;
}
double fileSeconds(const Project& p, const Clip& c) {
    const auto& sample = p.channels[static_cast<size_t>(c.channel)].sample;
    return sample != nullptr ? secondsOf(*sample) : c.offset + c.duration;
}
int highest(const Project& p, int Clip::*field) {
    int most = 0;
    for (const auto& c : p.clips) most = juce::jmax(most, c.*field);
    return most;
}
/** Os grupos e as tentativas destas cópias não se misturam com os dos originais. */
void separate(const Project& p, std::vector<Clip>& clips) {
    for (const auto field : {&Clip::group, &Clip::take}) {
        std::map<int, int> fresh;
        int next = highest(p, field);
        for (auto& c : clips)
            if (c.*field > 0) c.*field = fresh.try_emplace(c.*field, ++next).first->second;
    }
}
} // namespace

// ---------------- blocos ----------------

bool inFront(const Clip& a, const Clip& b, int focus) {
    const bool first = sourceOf(a).kind == focus, second = sourceOf(b).kind == focus;
    return first != second ? second : b.start >= a.start;
}

int clipAt(const Project& project, float step, int track, int focus) {
    int best = -1;
    for (size_t i = 0; i < project.clips.size(); ++i) {
        const auto& c = project.clips[i];
        if (c.track != track || step < c.start || step >= project.clipEnd(c)) continue;
        if (best < 0 || inFront(project.clips[static_cast<size_t>(best)], c, focus)) best = static_cast<int>(i);
    }
    return best;
}

bool exists(const Project& project, const ClipSource& source) {
    if (source.index < 0) return false;
    const auto at = static_cast<size_t>(source.index);
    switch (source.kind) {
        case ClipSource::Pattern: return at < project.patterns.size();
        case ClipSource::Audio: return at < project.channels.size() && project.channels[at].sample != nullptr;
        case ClipSource::Automation: return project.laneWithId(source.index) != nullptr;
        default: return false;
    }
}

int emptyTrack(const Project& project) {
    std::array<bool, kTracks> busy{};
    for (const auto& c : project.clips) busy[static_cast<size_t>(c.track)] = true;
    for (int t = 0; t < kTracks; ++t) {
        const auto& info = project.tracks[static_cast<size_t>(t)];
        if (!busy[static_cast<size_t>(t)] && info.name.isEmpty() && info.mode == TrackInfo::Free && !info.grouped) return t;
    }
    return kTracks - 1;
}
namespace {
/** O bloco do pattern que toca em `now`; se são vários, o que começou por último. */
const Clip* playingAt(const Project& project, int pattern, float now) {
    const Clip* found = nullptr;
    for (const auto& c : project.clips)
        if (c.isPattern() && c.pattern == pattern && now >= c.start && now < c.start + c.length && (found == nullptr || c.start > found->start)) found = &c;
    return found;
}
} // namespace
float songStep(const Project& project, int pattern, float step, float now) {
    const Clip *next = nullptr, *first = nullptr;
    for (const auto& c : project.clips) {
        if (!c.isPattern() || c.pattern != pattern) continue;
        if (c.start >= now && (next == nullptr || c.start < next->start)) next = &c;
        if (first == nullptr || c.start < first->start) first = &c;
    }
    const auto* clip = playingAt(project, pattern, now);
    if (clip == nullptr) clip = next != nullptr ? next : first;
    return clip == nullptr ? -1.0f : juce::jmax(0.0f, clip->start - clip->skip + step);
}
float patternStep(const Project& project, int pattern, float now) {
    const auto* clip = playingAt(project, pattern, now);
    return clip == nullptr ? -1.0f : now - clip->start + clip->skip;
}
Clip fresh(const Project& project, const ClipSource& source, int track, float start) {
    Clip c;
    c.track = juce::jlimit(0, kTracks - 1, track);
    c.start = juce::jlimit(0.0f, kMaxSongSteps - 1, start);
    if (source.kind == ClipSource::Audio) {
        c.pattern = -1;
        c.channel = source.index;
        c.duration = kMaxClipSeconds;
        c.duration = juce::jlimit(0.001, kMaxClipSeconds, fileSeconds(project, c));
        return c;
    }
    if (source.kind == ClipSource::Pattern) {
        c.pattern = source.index;
        c.length = project.lengthOf(project.patterns[static_cast<size_t>(source.index)]);
    } else {
        c.automation = source.index;
        const auto* lane = project.laneWithId(source.index);
        c.length = lane != nullptr && !lane->points.empty() ? lane->points.back().step : 0;
        if (c.length < kShortest) c.length = static_cast<float>(project.barSteps());
    }
    c.length = juce::jmin(c.length, kMaxSongSteps - c.start);
    return c;
}

int add(Project& project, const Clip& clip) {
    if (project.clips.size() >= kMaxClips) return -1;
    if (auto& t = project.tracks[static_cast<size_t>(clip.track)]; t.content.kind == ClipSource::Next) t.content = sourceOf(clip);
    project.clips.push_back(clip);
    return static_cast<int>(project.clips.size()) - 1;
}

void erase(Project& project, const Chosen& which) {
    const auto gone = clean(project, which);
    if (gone.empty()) return;
    size_t kept = 0, next = 0;
    for (size_t i = 0; i < project.clips.size(); ++i) {
        if (next < gone.size() && gone[next] == i) {
            ++next;
            continue;
        }
        if (kept != i) project.clips[kept] = std::move(project.clips[i]);
        ++kept;
    }
    project.clips.resize(kept);
}

int freeTrack(const Project& project, float start, float end, int from) {
    for (int t = juce::jmax(0, from); t < kTracks; ++t)
        if (std::none_of(project.clips.begin(), project.clips.end(), [&](const Clip& c) { return c.track == t && c.start < end - kHair && project.clipEnd(c) > start + kHair; })) return t;
    return kTracks - 1;
}

void move(Project& project, const Chosen& which, const std::vector<Clip>& origin, float steps, int tracks) {
    if (which.empty() || which.size() != origin.size()) return;
    float first = kMaxSongSteps, last = 0;
    int top = kTracks - 1, bottom = 0;
    for (const auto& c : origin) {
        first = juce::jmin(first, c.start);
        last = juce::jmax(last, project.clipEnd(c));
        top = juce::jmin(top, c.track);
        bottom = juce::jmax(bottom, c.track);
    }
    steps = juce::jlimit(-first, juce::jmax(-first, kMaxSongSteps - last), steps);
    tracks = juce::jlimit(-top, kTracks - 1 - bottom, tracks);
    for (size_t i = 0; i < which.size(); ++i) {
        auto& c = project.clips[which[i]];
        c.start = origin[i].start + steps;
        c.track = origin[i].track + tracks;
    }
}

void slip(Project& project, const Chosen& which, const std::vector<Clip>& origin, float steps) {
    for (size_t i = 0; i < juce::jmin(which.size(), origin.size()); ++i) {
        const auto& was = origin[i];
        auto& c = project.clips[which[i]];
        if (!was.isAudio()) {
            c.skip = juce::jlimit(0.0f, kMaxSongSteps, was.skip - steps);
            continue;
        }
        const double file = steps * 15.0 / zest::tempoAt(project.tempo, project.tempoChanges, was.start) * project.clipSpeed(was);
        c.offset = juce::jlimit(0.0, juce::jmax(0.0, fileSeconds(project, was) - was.duration), was.offset + (was.reverse ? file : -file));
    }
}

std::vector<Edge> edges(const Project& project, const Chosen& which, bool end, bool joined) {
    std::vector<Edge> out;
    const auto chosen = clean(project, which);
    for (const auto i : chosen) {
        const auto& c = project.clips[i];
        const int joint = static_cast<int>(out.size());
        out.push_back({i, end, joint, c});
        if (!joined) continue;
        const float at = end ? project.clipEnd(c) : c.start;
        for (size_t k = 0; k < project.clips.size(); ++k) {
            const auto& other = project.clips[k];
            if (other.track != c.track || std::binary_search(chosen.begin(), chosen.end(), k)) continue;
            if (std::abs((end ? other.start : project.clipEnd(other)) - at) > kHair) continue;
            if (std::none_of(out.begin(), out.end(), [&](const Edge& e) { return e.clip == k; })) out.push_back({k, !end, joint, other});
        }
    }
    return out;
}

/** Quanto uma ponta pode ir para a esquerda e para a direita, em passos. */
static std::pair<float, float> roomOf(const Project& p, const Edge& e, bool stretch) {
    const auto& c = e.origin;
    const float end = p.clipEnd(c), length = end - c.start, inward = juce::jmax(0.0f, length - kShortest);
    const float outside = e.end ? kMaxSongSteps - end : c.start; // até onde a música vai
    float outward = outside, most = inward;
    if (c.isAudio() && stretch) {
        outward = juce::jmin(outside, length * (20 / c.stretch - 1));
        most = juce::jmin(inward, length * (1 - 0.05f / c.stretch));
    } else if (c.isAudio()) {
        const bool tail = e.end != c.reverse; // esta ponta mostra o fim do arquivo?
        const double left = juce::jmax(0.0, tail ? fileSeconds(p, c) - c.offset - c.duration : c.offset) / p.clipSpeed(c);
        const float at = e.end ? end : c.start, limit = static_cast<float>(stepAfter(p, at, e.end ? left : -left));
        outward = juce::jmin(outside, std::abs(limit - at));
    } else if (!e.end) {
        outward = juce::jmin(outside, c.skip);
    }
    return e.end ? std::pair{-most, outward} : std::pair{-outward, most};
}

void drag(Project& project, const std::vector<Edge>& which, float steps, bool stretch) {
    std::map<int, std::pair<float, float>> room;
    for (const auto& e : which) {
        const auto own = roomOf(project, e, stretch);
        const auto [joint, first] = room.try_emplace(e.joint, own);
        if (!first) joint->second = {juce::jmax(joint->second.first, own.first), juce::jmin(joint->second.second, own.second)};
    }
    for (const auto& e : which) {
        const auto [low, high] = room[e.joint];
        const float by = low > high ? 0.0f : juce::jlimit(low, high, steps);
        auto& c = project.clips[e.clip];
        c = e.origin;
        const float end = project.clipEnd(c);
        if (c.isAudio() && stretch) {
            const double before = project.clipSeconds(c), after = e.end ? secondsBetween(project, c.start, end + by) : secondsBetween(project, c.start + by, end);
            c.stretch = juce::jlimit(0.05f, 20.0f, static_cast<float>(c.stretch * after / before));
            if (!e.end) c.start += by;
        } else {
            moveEdge(project, c, e.end, (e.end ? end : c.start) + by);
        }
    }
}

void fade(const Project& project, Clip& clip, const Clip& origin, float step, bool out) {
    const double length = project.clipSeconds(origin), at = secondsBetween(project, origin.start, juce::jmax(0.0f, step));
    const double other = (out ? origin.in : origin.out).seconds; // os dois nunca se cruzam
    auto& f = out ? clip.out : clip.in;
    f.seconds = juce::jlimit(0.0, juce::jmax(0.0, length - other), out ? length - at : at);
    f.manual = true;
}

Clip between(const Project& project, const Clip& clip, float from, float to) { return piece(project, clip, from, to); }

bool split(Project& project, size_t index, float step) {
    if (index >= project.clips.size() || project.clips.size() >= kMaxClips) return false;
    const Clip whole = project.clips[index];
    const float end = project.clipEnd(whole);
    if (step < whole.start + kShortest * 0.9f || step > end - kShortest * 0.9f) return false;
    project.clips[index] = piece(project, whole, whole.start, step);
    project.clips.push_back(piece(project, whole, step, end));
    return true;
}

Chosen slice(Project& project, const Chosen& which, const std::function<float(int track)>& at) {
    Chosen out;
    for (const auto i : clean(project, which))
        if (split(project, i, at(project.clips[i].track))) out.push_back(project.clips.size() - 1);
    return out;
}

float quietNear(const Project& project, const Clip& clip, float step) {
    if (!clip.isAudio() || !clip.warp.empty()) return step;
    const auto& sample = project.channels[static_cast<size_t>(clip.channel)].sample;
    if (sample == nullptr || sample->left.size() < 2) return step;
    const double passed = secondsBetween(project, clip.start, step) * project.clipSpeed(clip);
    const double at = (clip.reverse ? clip.offset + clip.duration - passed : clip.offset + passed) * sample->rate;
    const auto level = [&](int i) { return sample->left[static_cast<size_t>(i)] + sample->right[static_cast<size_t>(i)]; };
    const int size = static_cast<int>(sample->left.size()), centre = juce::jlimit(1, size - 1, juce::roundToInt(at)), reach = juce::roundToInt(sample->rate * 0.01f);
    for (int away = 0; away <= reach; ++away)
        for (const int i : {centre - away, centre + away}) {
            if (i < 1 || i >= size || (level(i - 1) < 0) == (level(i) < 0)) continue;
            const double moved = (i - at) / sample->rate / project.clipSpeed(clip) * (clip.reverse ? -1 : 1);
            return static_cast<float>(stepAfter(project, step, moved));
        }
    return step;
}

std::pair<float, float> extent(const Project& project, const Chosen& which) {
    float from = kMaxSongSteps, to = 0;
    for (const auto i : clean(project, which)) {
        from = juce::jmin(from, project.clips[i].start);
        to = juce::jmax(to, project.clipEnd(project.clips[i]));
    }
    return {juce::jmin(from, to), to};
}

Chosen duplicate(Project& project, const Chosen& which, float interval) {
    auto copies = copy(project, which);
    for (auto& c : copies) c.start += interval;
    copies.erase(std::remove_if(copies.begin(), copies.end(), [&](const Clip& c) { return c.start < 0 || project.clipEnd(c) > kMaxSongSteps; }), copies.end());
    separate(project, copies);
    return replace(project, {}, copies);
}

std::vector<Clip> copy(const Project& project, const Chosen& which) {
    std::vector<Clip> out;
    for (const auto i : clean(project, which)) out.push_back(project.clips[i]);
    return out;
}

Chosen paste(Project& project, std::vector<Clip> clips, float at) {
    clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return !exists(project, sourceOf(c)); }), clips.end());
    if (clips.empty()) return {};
    float first = kMaxSongSteps;
    for (const auto& c : clips) first = juce::jmin(first, c.start);
    const float by = at - project.barStart(first);
    for (auto& c : clips) c.start += by;
    clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return project.clipEnd(c) > kMaxSongSteps; }), clips.end());
    separate(project, clips);
    return replace(project, {}, clips);
}

void quantize(Project& project, const Chosen& which, float grid) {
    if (grid <= 0) return;
    for (const auto i : clean(project, which)) {
        auto& c = project.clips[i];
        const float bar = project.barStart(c.start);
        c.start = juce::jlimit(0.0f, kMaxSongSteps - kShortest, bar + std::round((c.start - bar) / grid) * grid);
    }
}

void group(Project& project, const Chosen& which) {
    const int number = highest(project, &Clip::group) + 1;
    for (const auto i : wholeGroups(project, which)) project.clips[i].group = number;
}
void ungroup(Project& project, const Chosen& which) {
    for (const auto i : wholeGroups(project, which)) project.clips[i].group = 0;
}
Chosen wholeGroups(const Project& project, const Chosen& which) {
    const auto chosen = clean(project, which);
    std::set<int> groups;
    for (const auto i : chosen)
        if (project.clips[i].group > 0) groups.insert(project.clips[i].group);
    if (groups.empty()) return chosen;
    Chosen out;
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (std::binary_search(chosen.begin(), chosen.end(), i) || groups.count(project.clips[i].group) > 0) out.push_back(i);
    return out;
}

Chosen all(const Project& project) {
    return where(project, [](const Clip&) { return true; });
}
Chosen inverted(const Project& project, const Chosen& which) {
    const auto chosen = clean(project, which);
    Chosen out;
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (!std::binary_search(chosen.begin(), chosen.end(), i)) out.push_back(i);
    return out;
}
Chosen similar(const Project& project, const ClipSource& source) {
    return where(project, [&](const Clip& c) { return sourceOf(c) == source; });
}
Chosen muted(const Project& project) {
    return where(project, [](const Clip& c) { return c.muted; });
}
Chosen within(const Project& project, float from, float to) {
    return where(project, [&](const Clip& c) { return c.start < to - kHair && project.clipEnd(c) > from + kHair; });
}
Chosen overlapping(const Project& project, bool exact) {
    auto order = all(project);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const auto &one = project.clips[a], &two = project.clips[b];
        return one.track != two.track ? one.track < two.track : one.start < two.start;
    });
    Chosen out;
    std::map<int, std::pair<float, float>> behind; // em cada pista, o bloco de trás com que os próximos são comparados
    for (const auto i : order) {
        const auto& c = project.clips[i];
        const float end = project.clipEnd(c);
        const auto [last, first] = behind.try_emplace(c.track, std::pair{c.start, end});
        if (first) continue;
        const auto [from, to] = last->second;
        const bool same = std::abs(from - c.start) < kHair && std::abs(to - end) < kHair;
        if (exact ? same : c.start < to - kHair) out.push_back(i);
        if (exact ? !same : c.start >= to - kHair) last->second = {c.start, end};
        else last->second.second = exact ? to : juce::jmax(to, end);
    }
    return clean(project, out);
}

// ---------------- conteúdo ----------------

int addLane(Project& project, AutomationLane lane) {
    if (project.automation.size() >= kMaxLanes) return 0;
    lane.id = 1;
    for (const auto& l : project.automation) lane.id = juce::jmax(lane.id, l.id + 1);
    project.automation.push_back(std::move(lane));
    return project.automation.back().id;
}
juce::String nextLaneName(const Project& project, const juce::String& name) {
    juce::StringArray used;
    for (const auto& l : project.automation) used.add(nameOf(project, {ClipSource::Automation, l.id}));
    return nextName(name, used);
}
void sortLanes(Project& project, rack::Order by) {
    std::stable_sort(project.automation.begin(), project.automation.end(), [&](const AutomationLane& a, const AutomationLane& b) {
        const ClipSource x{ClipSource::Automation, a.id}, y{ClipSource::Automation, b.id};
        if (by == rack::Order::Colour) return rack::hueOf(colourOf(project, x)) < rack::hueOf(colourOf(project, y));
        return nameOf(project, x).compareNatural(nameOf(project, y)) < 0;
    });
}
void removeLane(Project& project, size_t index) {
    if (index >= project.automation.size()) return;
    const int id = project.automation[index].id;
    project.automation.erase(project.automation.begin() + static_cast<std::ptrdiff_t>(index));
    if (id <= 0) return;
    project.eachArrangement([id](Arrangement& a) {
        a.clips.erase(std::remove_if(a.clips.begin(), a.clips.end(), [id](const Clip& c) { return c.automation == id; }), a.clips.end());
        for (auto& t : a.tracks)
            if (t.content == ClipSource{ClipSource::Automation, id}) t.content = {};
    });
}

void dropControls(Project& project, const std::function<bool(const AutomationLane::Control&)>& lost) {
    for (size_t i = project.automation.size(); i-- > 0;) {
        auto& lane = project.automation[i];
        lane.others.erase(std::remove_if(lane.others.begin(), lane.others.end(), lost), lane.others.end());
        if (!lost(lane.control())) continue;
        if (lane.others.empty()) {
            removeLane(project, i);
        } else { // a faixa do controle antigo ainda existe
            project.retarget(lane, lane.others.front());
            lane.others.erase(lane.others.begin());
        }
    }
}

/** Copia um conteúdo. A cópia da automação não move nada até alguém escolher o quê. */
static ClipSource twin(Project& project, const ClipSource& source) {
    if (source.kind == ClipSource::Pattern) {
        auto pattern = project.patterns[static_cast<size_t>(source.index)];
        pattern.name = patterns::nextName(project, pattern.name);
        const int made = patterns::insert(project, source.index + 1, std::move(pattern));
        return made < 0 ? ClipSource{} : ClipSource{source.kind, made};
    }
    if (source.kind == ClipSource::Audio) {
        const int made = rack::cloneOne(project, source.index);
        return made < 0 ? ClipSource{} : ClipSource{source.kind, made};
    }
    const auto* lane = project.laneWithId(source.index);
    if (lane == nullptr) return {};
    auto copy = *lane;
    project.retarget(copy, {0, kNoSlot, 0});
    copy.others.clear();
    juce::StringArray used;
    for (const auto& l : project.automation) used.add(l.name);
    copy.name = nextName(nameOf(project, source), used);
    const int made = addLane(project, std::move(copy));
    return made == 0 ? ClipSource{} : ClipSource{source.kind, made};
}
static void point(Clip& clip, const ClipSource& source) {
    if (source.kind == ClipSource::Pattern) clip.pattern = source.index;
    else if (source.kind == ClipSource::Audio) clip.channel = source.index;
    else clip.automation = source.index;
}

bool makeUnique(Project& project, const Chosen& which) {
    const auto chosen = clean(project, which);
    std::vector<std::pair<ClipSource, Chosen>> parts;
    for (const auto i : chosen) {
        const auto source = sourceOf(project.clips[i]);
        auto at = std::find_if(parts.begin(), parts.end(), [&](const auto& p) { return p.first == source; });
        if (at == parts.end()) at = parts.insert(parts.end(), {source, {}});
        at->second.push_back(i);
    }
    const auto count = [&](int kind) { return static_cast<size_t>(std::count_if(parts.begin(), parts.end(), [&](const auto& p) { return p.first.kind == kind; })); };
    if (project.patterns.size() + count(ClipSource::Pattern) > 999 || project.automation.size() + count(ClipSource::Automation) > kMaxLanes
        || project.channels.size() + count(ClipSource::Audio) > static_cast<size_t>(zest::kMaxChannels))
        return false;
    for (const auto& part : parts) { // o índice de um pattern ou canal muda quando entra outro antes dele
        const auto made = twin(project, sourceOf(project.clips[part.second.front()]));
        if (made.kind == ClipSource::Nothing) return false;
        for (const auto i : part.second) point(project.clips[i], made);
    }
    return true;
}

Chosen merge(Project& project, const Chosen& which, bool similar, const juce::String& tag) {
    auto parts = only(project, which, ClipSource::Pattern);
    if (parts.size() < 2 || project.patterns.size() >= 999) return {};
    const auto& clips = project.clips;
    std::stable_sort(parts.begin(), parts.end(), [&](size_t a, size_t b) { return clips[a].start != clips[b].start ? clips[a].start < clips[b].start : clips[a].track < clips[b].track; });
    const auto [from, to] = extent(project, parts);
    if (to - from > kMaxSteps) return {};

    const Clip first = clips[parts.front()];
    Pattern made;
    const auto& source = project.patterns[static_cast<size_t>(first.pattern)];
    made.name = (patterns::nextName(project, source.name) + tag).substring(0, 64);
    made.colour = source.colour;
    made.numerator = source.numerator;
    made.denominator = source.denominator;
    int groups = 0;
    for (const auto i : parts) {
        const auto& c = clips[i];
        std::map<int, int> own; // os grupos de notas de cada bloco continuam separados
        for (auto n : cutNotes(project.playedNotes(project.patterns[static_cast<size_t>(c.pattern)]), c.skip, c.length, project.playCut)) {
            if (made.notes.size() >= tools::kMaxNotes) return {};
            n.start += c.start - from;
            n.muted = n.muted || c.muted;
            if (n.group > 0) {
                const auto [number, fresh] = own.try_emplace(n.group, groups + 1);
                if (fresh) ++groups;
                n.group = number->second;
            }
            made.notes.push_back(n);
        }
    }

    // cada lugar da música com estes mesmos blocos, na mesma ordem
    std::vector<Chosen> places{parts};
    if (similar) {
        std::set<size_t> taken(parts.begin(), parts.end());
        const auto alike = [](const Clip& a, const Clip& b) {
            return b.isPattern() && a.pattern == b.pattern && a.muted == b.muted && std::abs(a.skip - b.skip) < kHair && std::abs(a.length - b.length) < kHair;
        };
        for (size_t i = 0; i < clips.size(); ++i) {
            if (taken.count(i) > 0 || !alike(first, clips[i])) continue;
            const float by = clips[i].start - first.start;
            const int down = clips[i].track - first.track;
            Chosen found;
            for (const auto k : parts) {
                const auto& wanted = clips[k];
                for (size_t n = 0; n < clips.size(); ++n)
                    if (clips[n].track == wanted.track + down && std::abs(clips[n].start - wanted.start - by) < kHair && alike(wanted, clips[n]) && taken.count(n) == 0
                        && std::find(found.begin(), found.end(), n) == found.end()) {
                        found.push_back(n);
                        break;
                    }
            }
            if (found.size() != parts.size()) continue;
            taken.insert(found.begin(), found.end());
            places.push_back(std::move(found));
        }
    }
    std::vector<Clip> blocks;
    Chosen gone;
    for (const auto& place : places) {
        Clip c;
        c.track = clips[place.front()].track;
        c.start = clips[place.front()].start;
        c.length = to - from;
        blocks.push_back(c);
        gone.insert(gone.end(), place.begin(), place.end());
    }
    const int at = patterns::insert(project, project.currentPattern + 1, std::move(made));
    for (auto& c : blocks) c.pattern = at;
    return replace(project, gone, blocks);
}

/** Os pontos entre dois passos, contados a partir do primeiro. Uma curva cortada no meio vira uma fileira de retas. */
static std::vector<zest::AutomationPoint> window(const std::vector<zest::AutomationPoint>& points, float from, float to) {
    std::vector<zest::AutomationPoint> out;
    if (points.empty()) return out;
    const auto put = [&](float step) { out.push_back({step - from, zest::valueAt(points, step)}); };
    put(from);
    for (size_t i = 0; i < points.size(); ++i) {
        const auto& p = points[i];
        if (p.step >= to) break;
        const float next = i + 1 < points.size() ? points[i + 1].step : to;
        if (p.step >= from) {
            if (p.step < from + 0.001f) out.pop_back();
            out.push_back(p);
            out.back().step -= from;
        }
        const float a = juce::jmax(from, p.step), b = juce::jmin(to, next);
        if (b <= a || (p.step >= from && next <= to)) continue; // fora do trecho, ou inteiro dentro dele
        const bool straight = p.bend == zest::Bend::Single && std::abs(p.curve) < 0.01f;
        out.back().curve = 0;
        out.back().bend = p.bend == zest::Bend::Hold ? zest::Bend::Hold : zest::Bend::Single;
        if (straight || p.bend == zest::Bend::Hold) continue;
        const int pieces = p.bend < zest::Bend::Hold ? 16 : 128; // degraus e ondas precisam de mais pontos
        for (int k = 1; k < pieces; ++k) put(a + (b - a) * static_cast<float>(k) / static_cast<float>(pieces));
    }
    put(to);
    return out;
}

int mergeAutomation(Project& project, const Chosen& which, Links links) {
    auto parts = only(project, which, ClipSource::Automation);
    if (parts.size() < 2 || project.automation.size() >= kMaxLanes) return -1;
    const auto& clips = project.clips;
    std::stable_sort(parts.begin(), parts.end(), [&](size_t a, size_t b) { return clips[a].start < clips[b].start; });
    const auto [from, to] = extent(project, parts);
    const Clip first = clips[parts.front()];
    const auto* source = project.laneWithId(first.automation);
    if (source == nullptr) return -1;
    AutomationLane made = *source;
    made.points.clear();
    made.others.clear();
    juce::StringArray used;
    for (const auto& l : project.automation) used.add(l.name);
    made.name = nextName(nameOf(project, sourceOf(first)), used);
    made.aimAt({0, kNoSlot, 0}); // os pontos ficam de 0 a 1 até o fim
    std::vector<AutomationLane::Control> controls;
    for (size_t k = 0; k < parts.size(); ++k) {
        const auto& c = clips[parts[k]];
        const auto* own = project.laneWithId(c.automation);
        if (own == nullptr) continue;
        auto lane = *own;
        project.retarget(lane, {0, kNoSlot, 0});
        if (links == Links::All || (links == Links::First && k == 0)) {
            controls.push_back(own->control());
            controls.insert(controls.end(), own->others.begin(), own->others.end());
        }
        const float end = k + 1 < parts.size() ? juce::jmin(c.start + c.length, juce::jmax(c.start, clips[parts[k + 1]].start)) : c.start + c.length;
        auto points = window(lane.points, c.skip, c.skip + end - c.start);
        for (auto& p : points) p.step += c.start - from;
        if (!points.empty()) points.back().bend = zest::Bend::Hold, points.back().curve = 0; // no vazio até o próximo, o valor fica parado
        made.points.insert(made.points.end(), points.begin(), points.end());
    }
    std::vector<AutomationLane::Control> targets;
    for (const auto& c : controls)
        if (c.slot != kNoSlot && std::none_of(targets.begin(), targets.end(), [&](const auto& t) { return t.insert == c.insert && t.slot == c.slot && t.param == c.param; }))
            targets.push_back(c);
    if (!targets.empty()) {
        project.retarget(made, targets.front());
        made.others.assign(targets.begin() + 1, targets.end());
        if (made.others.size() > kMaxOthers) made.others.resize(kMaxOthers);
    }
    const int id = addLane(project, std::move(made));
    Clip block = first;
    block.automation = id;
    block.skip = 0;
    block.length = to - from;
    const auto put = replace(project, parts, {block});
    return put.empty() ? -1 : static_cast<int>(put.front());
}

// ---------------- fatias ----------------

const std::vector<Chop>& chops() {
    static const std::vector<Chop> list{
        {"Por tempo", "Em compassos"}, {"Por tempo", "Em tempos"}, {"Por tempo", "Em meios tempos"}, {"Por tempo", "Em quartos de tempo"},
        {"Por tempo", "Em oitavos de tempo"}, {"Por tempo", "Em 16 avos de tempo"}, {"Por tempo", "Em 32 avos de tempo"},
        {"Repetindo", "Volta de 1/16"}, {"Repetindo", "Volta de 1/12"}, {"Repetindo", "Volta de 1/8"}, {"Repetindo", "Volta de 1/6"},
        {"Repetindo", "Volta de 1/4"}, {"Repetindo", "Volta de 1/3"}, {"Repetindo", "Volta de 1/2"},
        {"Marchando", "Volta de 1/16"}, {"Marchando", "Volta de 1/12"}, {"Marchando", "Volta de 1/8"}, {"Marchando", "Volta de 1/6"},
        {"Ritmos", "Drum and bass"}, {"Ritmos", "Drum and bass (var)"}, {"Ritmos", "Drum and bass (meio tempo)"}, {"Ritmos", "Hitmaker"},
        {"Ritmos", "Moombah"}, {"Ritmos", "Breakdown 1"}, {"Ritmos", "Breakdown 2"},
        {"Elaborados", "Embaralhar os tempos"}, {"Elaborados", "Gago 1"}, {"Elaborados", "Gago 2"}, {"Elaborados", "Gago 3"},
        {"Elaborados", "Tercinas¦fatiar"}, {"Elaborados", "Perdendo o passo"},
    };
    return list;
}

namespace {
/** Em `at` toca o pedaço do bloco que começa em `from`, tudo em passos contados do começo dele. */
struct Part {
    float at, from, length;
};

/** Os desenhos que se repetem a cada compasso, na ordem de chops() a partir de "Drum and bass". */
const std::vector<Part>& barOf(size_t which) {
    static const std::vector<std::vector<Part>> list{
        {{0, 0, 2}, {2, 0, 2}, {4, 4, 3}, {7, 4, 2}, {9, 4, 1}, {10, 0, 2}, {12, 12, 4}},
        {{0, 0, 3}, {3, 2, 1}, {4, 4, 2}, {6, 4, 1}, {7, 4, 1}, {8, 6, 2}, {10, 0, 2}, {12, 12, 2}, {14, 4, 1}, {15, 12, 1}},
        {{0, 0, 2}, {2, 2, 2}, {4, 4, 2}, {6, 2, 2}, {8, 6, 2}, {10, 0, 2}, {12, 12, 2}, {14, 10, 2}},
        {{0, 0, 3}, {3, 0, 3}, {6, 0, 2}, {8, 8, 3}, {11, 8, 3}, {14, 12, 2}},
        {{0, 0, 3}, {3, 0, 1}, {4, 4, 2}, {6, 4, 2}, {8, 8, 3}, {11, 4, 1}, {12, 12, 2}, {14, 4, 2}},
        {{0, 0, 4}, {4, 4, 4}, {8, 0, 2}, {10, 0, 2}, {12, 0, 1}, {13, 0, 1}, {14, 0, 0.5f}, {14.5f, 0, 0.5f}, {15, 0, 0.5f}, {15.5f, 0, 0.5f}},
        {{0, 0, 3}, {3, 0, 3}, {6, 0, 3}, {9, 0, 3}, {12, 12, 1}, {13, 12, 1}, {14, 12, 1}, {15, 12, 1}},
        {}, // embaralhar os tempos: sorteado
        {{0, 0, 4}, {4, 0, 4}, {8, 8, 2}, {10, 8, 2}, {12, 12, 1}, {13, 12, 1}, {14, 12, 1}, {15, 12, 1}},
        {{0, 0, 4}, {4, 4, 2}, {6, 4, 2}, {8, 8, 1}, {9, 8, 1}, {10, 8, 1}, {11, 8, 1}, {12, 12, 0.5f}, {12.5f, 12, 0.5f}, {13, 12, 0.5f}, {13.5f, 12, 0.5f},
         {14, 12, 0.5f}, {14.5f, 12, 0.5f}, {15, 12, 0.5f}, {15.5f, 12, 0.5f}},
        {{0, 0, 1}, {1, 0, 1}, {2, 0, 1}, {3, 0, 1}, {4, 4, 2}, {6, 4, 2}, {8, 8, 4}, {12, 12, 2}, {14, 12, 2}},
        {{0, 0, 4}, {4, 4, 2 / 3.0f}, {14 / 3.0f, 4, 2 / 3.0f}, {16 / 3.0f, 4, 4 / 3.0f}, {20 / 3.0f, 4, 4 / 3.0f}, {8, 8, 4 / 3.0f}, {28 / 3.0f, 8, 4 / 3.0f},
         {32 / 3.0f, 8, 4 / 3.0f}, {12, 12, 4 / 3.0f}, {40 / 3.0f, 12, 4 / 3.0f}, {44 / 3.0f, 12, 4 / 3.0f}},
        {{0, 0, 2}, {2, 0, 1}, {3, 2, 2}, {5, 2, 1}, {6, 6, 2}, {8, 6, 1}, {9, 8, 2}, {11, 8, 1}, {12, 12, 2}, {14, 12, 1}, {15, 14, 1}},
    };
    return list[which];
}

std::vector<Part> partsOf(size_t how, float length, juce::Random& random) {
    std::vector<Part> out;
    const auto put = [&](float at, float from, float size) {
        size = juce::jmin(size, length - at);
        if (size < kHair) return;
        if (from + size > length + kHair) from = at; // num bloco curto, o pedaço pedido pode não existir
        out.push_back({at, from, size});
    };
    constexpr float kEven[] = {16, 4, 2, 1, 0.5f, 0.25f, 0.125f}, kLoops[] = {1, 4 / 3.0f, 2, 8 / 3.0f, 4, 16 / 3.0f, 8};
    if (how < 18) { // pedaços iguais: seguidos, sempre do começo ou do começo de cada tempo
        const float size = how < 7 ? kEven[how] : how < 14 ? kLoops[how - 7] : kLoops[how - 14];
        const int turns = how < 14 ? 0 : juce::roundToInt((size * 3 > 7 ? 8 : 4) / size); // 1/6 só fecha a cada dois tempos
        for (int i = 0; static_cast<float>(i) * size < length - kHair && out.size() <= kMaxClips; ++i) {
            const float at = static_cast<float>(i) * size;
            put(at, how < 7 ? at : how < 14 ? 0 : static_cast<float>(i / turns * turns) * size, size);
        }
        return out;
    }
    if (how == 25) { // os tempos inteiros, fora de ordem
        std::vector<int> order;
        for (int beat = 0; static_cast<float>(beat + 1) * 4 <= length + kHair; ++beat) order.push_back(beat);
        const int whole = static_cast<int>(order.size());
        for (int i = whole; i-- > 1;) std::swap(order[static_cast<size_t>(i)], order[static_cast<size_t>(random.nextInt(i + 1))]);
        for (int i = 0; i < whole; ++i) put(static_cast<float>(i) * 4, static_cast<float>(order[static_cast<size_t>(i)]) * 4, 4);
        put(static_cast<float>(whole) * 4, static_cast<float>(whole) * 4, 4);
        return out;
    }
    for (float bar = 0; bar < length - kHair && out.size() <= kMaxClips; bar += 16)
        for (const auto& p : barOf(how - 18)) put(bar + p.at, bar + p.from, p.length);
    return out;
}

/** O mesmo bloco cortado nestes passos da música. */
std::vector<Clip> cutAt(const Project& p, const Clip& clip, std::vector<float> steps) {
    const float end = p.clipEnd(clip);
    std::sort(steps.begin(), steps.end());
    std::vector<Clip> out;
    float from = clip.start;
    for (const float at : steps) {
        if (at < from + 0.1f || at > end - 0.1f) continue;
        out.push_back(piece(p, clip, from, at));
        from = at;
    }
    out.push_back(piece(p, clip, from, end));
    return out;
}
/** Em que passos da música este bloco toca estes segundos do arquivo. */
std::vector<float> stepsOf(const Project& p, const Clip& c, const std::vector<double>& seconds) {
    std::vector<float> out;
    for (double at : seconds) {
        for (size_t i = 1; i < c.warp.size(); ++i) { // uma batida que foi levada para a grade
            const auto &a = c.warp[i - 1], &b = c.warp[i];
            if (at < a.from || (at > b.from && i + 1 < c.warp.size())) continue;
            at = at > b.from ? at + b.to - b.from : a.to + (at - a.from) * (b.to - a.to) / juce::jmax(1e-6, b.from - a.from);
            break;
        }
        const double passed = c.reverse ? c.offset + c.duration - at : at - c.offset;
        if (passed > 0 && passed < c.duration) out.push_back(static_cast<float>(stepAfter(p, c.start, passed / p.clipSpeed(c))));
    }
    return out;
}
template <class Marks>
Chosen chopAudio(Project& project, const Chosen& which, Marks&& marksOf) {
    std::vector<Clip> made;
    const auto chosen = only(project, which, ClipSource::Audio);
    for (const auto i : chosen) {
        const auto& c = project.clips[i];
        const auto parts = cutAt(project, c, stepsOf(project, c, marksOf(project.channels[static_cast<size_t>(c.channel)])));
        made.insert(made.end(), parts.begin(), parts.end());
    }
    return replace(project, chosen, made);
}
} // namespace

Chosen chop(Project& project, const Chosen& which, size_t how, juce::Random& random) {
    if (how >= chops().size()) return {};
    std::vector<Clip> made;
    const auto chosen = clean(project, which);
    for (const auto i : chosen) {
        const auto& c = project.clips[i];
        for (const auto& p : partsOf(how, project.clipLength(c), random)) {
            if (made.size() >= kMaxClips) return {};
            made.push_back(piece(project, c, c.start + p.from, c.start + p.from + p.length));
            made.back().start = c.start + p.at;
        }
    }
    return replace(project, chosen, made);
}

Chosen chopBeats(Project& project, const Chosen& which, float sensitivity) {
    return chopAudio(project, which, [&](const ChannelData& channel) {
        std::vector<double> out;
        if (channel.sample != nullptr)
            for (const auto at : sample::onsets(*channel.sample, sensitivity, 1024)) out.push_back(static_cast<double>(at) / channel.sample->rate);
        return out;
    });
}

Chosen chopRegions(Project& project, const Chosen& which) {
    return chopAudio(project, which, [](const ChannelData& channel) {
        std::vector<double> out;
        if (channel.sample != nullptr)
            for (const float at : channel.file.regions) out.push_back(at * secondsOf(*channel.sample));
        return out;
    });
}

// ---------------- tempo ----------------

/** Corta neste passo todos os blocos que passam por ele. */
static void cutAll(Project& project, float step) {
    for (size_t i = 0, before = project.clips.size(); i < before; ++i) split(project, i, step);
}

Chosen insertSpace(Project& project, float from, float to, bool cut) {
    const float space = to - from;
    if (space <= 0 || extent(project, all(project)).second + space > kMaxSongSteps) return {};
    if (cut) cutAll(project, from);
    const auto moved = where(project, [&](const Clip& c) { return c.start > from - kHair; });
    for (const auto i : moved) project.clips[i].start += space;
    for (auto& m : project.markers)
        if (m.step > from - kHair) m.step += space;
    for (auto& t : project.tempoChanges)
        if (t.step > from - kHair) t.step += space;
    return moved;
}

Chosen deleteSpace(Project& project, float from, float to) {
    const float space = to - from;
    if (space <= 0) return {};
    cutAll(project, from);
    cutAll(project, to);
    erase(project, where(project, [&](const Clip& c) { return c.start > from - kHair && c.start < to - kHair; }));
    const auto moved = where(project, [&](const Clip& c) { return c.start > to - kHair; });
    for (const auto i : moved) project.clips[i].start -= space;
    // o que vinha depois continua no tempo e no compasso em que estava
    const auto inside = [&](float step) { return step > from - kHair && step < to - kHair; };
    if (std::any_of(project.tempoChanges.begin(), project.tempoChanges.end(), [&](const auto& t) { return inside(t.step); })) {
        const float bpm = zest::tempoAt(project.tempo, project.tempoChanges, to);
        bool ramp = false;
        for (const auto& t : project.tempoChanges)
            if (t.step < to + kHair) ramp = t.ramp;
        project.tempoChanges.push_back({to, bpm, ramp});
    }
    const auto meter = project.meterAt(to - kHair).meter;
    const bool changed = std::any_of(project.markers.begin(), project.markers.end(), [&](const Marker& m) { return m.kind == Marker::Signature && inside(m.step); });
    const auto shut = [&](auto& list) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& x) { return inside(x.step); }), list.end());
        for (auto& x : list)
            if (x.step > to - kHair) x.step -= space;
    };
    shut(project.markers);
    shut(project.tempoChanges);
    zest::cleanTempo(project.tempoChanges);
    if (changed && std::none_of(project.markers.begin(), project.markers.end(), [&](const Marker& m) { return m.kind == Marker::Signature && std::abs(m.step - from) < kHair; }))
        put(project.markers, {from, {}, Marker::Signature, meter.numerator, meter.denominator});
    return moved;
}

void trim(Project& project, float from, float to) {
    if (to <= from) return;
    cutAll(project, to);
    erase(project, where(project, [&](const Clip& c) { return c.start > to - kHair; }));
    const auto drop = [&](auto& list) { list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& x) { return x.step > to - kHair; }), list.end()); };
    drop(project.markers);
    drop(project.tempoChanges);
    if (from > 0) {
        const float bpm = zest::tempoAt(project.tempo, project.tempoChanges, from);
        const auto meter = project.meterAt(from).meter;
        deleteSpace(project, 0, from);
        if (std::abs(zest::tempoAt(project.tempo, project.tempoChanges, 0) - bpm) > 0.001f) {
            project.tempoChanges.insert(project.tempoChanges.begin(), {0, bpm});
            zest::cleanTempo(project.tempoChanges);
        }
        const auto now = project.meterAt(0).meter;
        if (now.numerator != meter.numerator || now.denominator != meter.denominator) put(project.markers, {0, {}, Marker::Signature, meter.numerator, meter.denominator});
    }
}

void trimOutside(Project& project, const Chosen& which, float from, float to) {
    for (const auto i : clean(project, which)) {
        auto& c = project.clips[i];
        const float start = juce::jmax(from, c.start), end = juce::jmin(to, project.clipEnd(c));
        if (end - start > kHair) c = piece(project, c, start, end);
    }
}

// ---------------- pistas ----------------

std::pair<int, int> family(const Arrangement& a, int track) {
    const int first = a.groupOf(track);
    int last = first;
    while (last + 1 < kTracks && a.tracks[static_cast<size_t>(last + 1)].grouped) ++last;
    return {first, last};
}

void solo(Project& project, int track, bool group) {
    const auto [first, last] = group ? family(project, track) : std::pair{track, track};
    const auto mine = [first = first, last = last](int t) { return t >= first && t <= last; };
    auto& muted = project.mutedTracks;
    bool alone = true;
    for (int t = 0; t < kTracks; ++t)
        if (mine(t) || !project.tracks[static_cast<size_t>(t)].lockMute) alone = alone && muted[static_cast<size_t>(t)] != mine(t);
    if (!alone) SoloMemory::keep(project, SoloMemory::Tracks, [&](const auto& put) { for (int t = 0; t < kTracks; ++t) put(t, muted[static_cast<size_t>(t)]); });
    const SoloMemory memory(project, SoloMemory::Tracks, alone);
    for (int t = 0; t < kTracks; ++t)
        if (mine(t) || !project.tracks[static_cast<size_t>(t)].lockMute) muted[static_cast<size_t>(t)] = alone ? memory.before(t) : !mine(t);
}

/** Põe as pistas em outro lugar: `to[t]` é a nova posição, ou -1 para apagar a pista com o que há nela. */
static void relocate(Project& project, const std::vector<int>& to) {
    std::array<TrackInfo, kTracks> tracks{};
    std::array<bool, kTracks> silent{};
    for (size_t t = 0; t < tracks.size(); ++t)
        if (to[t] >= 0) {
            tracks[static_cast<size_t>(to[t])] = std::move(project.tracks[t]);
            silent[static_cast<size_t>(to[t])] = project.mutedTracks[t];
        }
    project.tracks = std::move(tracks);
    project.mutedTracks = silent;
    const auto place = [&](int track) { return to[static_cast<size_t>(track)]; };
    auto& clips = project.clips;
    clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return place(c.track) < 0; }), clips.end());
    for (auto& c : clips) c.track = place(c.track);
}

/** Abre `count` pistas vazias em `at`. Falso se as últimas, que saem, estão ocupadas. */
static bool open(Project& project, int at, int count) {
    if (std::any_of(project.clips.begin(), project.clips.end(), [&](const Clip& c) { return c.track >= at && c.track + count >= kTracks; })) return false;
    const bool inside = project.tracks[static_cast<size_t>(at)].grouped; // no meio de um grupo, entra nele
    std::vector<int> to(kTracks);
    for (int t = 0; t < kTracks; ++t) to[static_cast<size_t>(t)] = t < at ? t : t + count < kTracks ? t + count : -1;
    relocate(project, to);
    for (int t = at; t < juce::jmin(kTracks, at + count); ++t) project.tracks[static_cast<size_t>(t)].grouped = inside;
    return true;
}

bool insertTrack(Project& project, int at) { return at >= 0 && at < kTracks && open(project, at, 1); }

void deleteTracks(Project& project, const std::vector<int>& which) {
    std::vector<int> to(kTracks);
    int next = 0;
    bool headless = false; // a pista que comandava o grupo saiu: a primeira que sobrou passa a comandar
    for (int t = 0; t < kTracks; ++t) {
        auto& info = project.tracks[static_cast<size_t>(t)];
        const bool gone = std::find(which.begin(), which.end(), t) != which.end();
        if (!info.grouped) headless = gone;
        else if (!gone && headless) info.grouped = headless = false;
        to[static_cast<size_t>(t)] = gone ? -1 : next++;
    }
    relocate(project, to);
}

int moveTrack(Project& project, int track, int delta) {
    const auto [first, last] = family(project, track);
    int top = track, bottom = track, above = track, below = track; // o que anda e com quem troca
    if (track == first) { // comanda o grupo, ou está sozinha: pula o grupo vizinho inteiro
        bottom = last;
        if (delta < 0 ? first == 0 : last == kTracks - 1) return track;
        std::tie(above, below) = family(project, delta < 0 ? first - 1 : last + 1);
    } else {
        above = below = track + (delta < 0 ? -1 : 1);
        if (above <= first || above > last) return track; // não sai do grupo
    }
    std::vector<int> to(kTracks);
    for (int t = 0; t < kTracks; ++t) to[static_cast<size_t>(t)] = t;
    for (int t = top; t <= bottom; ++t) to[static_cast<size_t>(t)] += delta < 0 ? above - top : below - bottom;
    for (int t = above; t <= below; ++t) to[static_cast<size_t>(t)] += delta < 0 ? bottom - below : top - above;
    relocate(project, to);
    return to[static_cast<size_t>(track)];
}

/** Um insert livre com o nome e a cor deste e, se pedido, os efeitos e as saídas dele. Sem nenhum livre, o mesmo. */
static int cloneInsert(Project& project, int from, const Copies& what) {
    const int to = from > 0 ? rack::freeInsert(project) : 0;
    if (to <= 0) return from;
    juce::StringArray used;
    for (const auto& insert : project.inserts) used.add(insert.name);
    auto made = copyOf(project.insert(from));
    if (made.name.isNotEmpty()) made.name = nextName(made.name, used);
    const MixerInsert usual;
    if (!what.effects) {
        made.slots.clear();
        made.eq = usual.eq;
    }
    if (!what.routing) made.routes = usual.routes;
    made.unroute(to);
    made.divider = false;
    project.insert(to) = std::move(made);
    project.strips = juce::jmax(project.strips, to);
    return to;
}
/** A cópia de uma pista de áudio ou de instrumento deixa de dividir o canal e o insert com a original. */
static void cloneLinks(Project& project, int track, const Copies& what) {
    auto& t = project.tracks[static_cast<size_t>(track)];
    if (t.mode == TrackInfo::Audio) {
        t.target = cloneInsert(project, t.target, what);
        for (const auto& c : project.clips)
            if (c.track == track && c.isAudio() && what.audio) project.channels[static_cast<size_t>(c.channel)].config.insert = t.target;
    }
    if (t.mode != TrackInfo::Instrument || !what.patterns || t.target >= static_cast<int>(project.channels.size())) return;
    const int from = t.target, to = rack::cloneOne(project, from);
    if (to < 0) return;
    t.target = to;
    auto& insert = project.channels[static_cast<size_t>(to)].config.insert;
    insert = cloneInsert(project, insert, what);
    for (const auto& c : project.clips) {
        if (c.track != track || !c.isPattern()) continue;
        auto& p = project.patterns[static_cast<size_t>(c.pattern)];
        for (auto& n : p.notes)
            if (n.channel == from) n.channel = to;
        for (auto& [channel, point] : p.loops)
            if (channel == from) channel = to;
    }
    rack::select(project, {to});
    project.currentChannel = to;
}

int cloneTracks(Project& project, std::vector<int> which, const Copies& what) {
    if (what.family)
        for (const int t : std::vector<int>(which))
            for (auto [at, last] = family(project, t); at <= last; ++at) which.push_back(at);
    std::sort(which.begin(), which.end());
    which.erase(std::unique(which.begin(), which.end()), which.end());
    if (which.empty()) return -1;
    const auto [head, tail] = family(project, which.back());
    const bool inside = which.front() > head; // cópias de pistas de um grupo entram nele; as outras vão depois dele
    const int at = (inside ? which.back() : tail) + 1, count = static_cast<int>(which.size());
    std::vector<Clip> made;
    std::vector<TrackInfo> infos;
    for (int k = 0; k < count; ++k) {
        const int from = which[static_cast<size_t>(k)];
        infos.push_back(project.tracks[static_cast<size_t>(from)]);
        for (const auto& c : project.clips)
            if (c.track == from) {
                made.push_back(c);
                made.back().track = at + k;
            }
    }
    if (at + count > kTracks || project.clips.size() + made.size() > kMaxClips || !open(project, at, count)) return -1;
    if (!inside) infos.front().grouped = false;
    for (int k = 0; k < count; ++k) project.tracks[static_cast<size_t>(at + k)] = infos[static_cast<size_t>(k)];
    separate(project, made);
    const auto added = replace(project, {}, made);
    const auto own = [&](int kind) { return kind == ClipSource::Pattern ? what.patterns : kind == ClipSource::Audio ? what.audio : what.automation; };
    Chosen fresh;
    for (const auto i : added)
        if (own(sourceOf(project.clips[i]).kind)) fresh.push_back(i);
    makeUnique(project, fresh);
    for (int t = at; t < at + count; ++t) { // presa ao mesmo conteúdo que a original: agora, à cópia dele
        if (auto& content = project.tracks[static_cast<size_t>(t)].content; exists(project, content) && own(content.kind))
            if (const auto now = commonContent(project, t); now.kind != ClipSource::Nothing) content = now;
        cloneLinks(project, t, what);
    }
    gather(project);
    return at;
}

ClipSource commonContent(const Arrangement& a, int track) {
    std::vector<std::pair<ClipSource, int>> seen; // na ordem da música: no empate, o primeiro
    std::vector<const Clip*> clips;
    for (const auto& c : a.clips)
        if (c.track == track) clips.push_back(&c);
    std::stable_sort(clips.begin(), clips.end(), [](const Clip* one, const Clip* two) { return one->start < two->start; });
    for (const auto* c : clips) {
        const auto source = sourceOf(*c);
        const auto at = std::find_if(seen.begin(), seen.end(), [&](const auto& s) { return s.first == source; });
        if (at == seen.end()) seen.emplace_back(source, 1);
        else ++at->second;
    }
    const auto most = std::max_element(seen.begin(), seen.end(), [](const auto& one, const auto& two) { return one.second < two.second; });
    return most == seen.end() ? ClipSource{} : most->first;
}

juce::String nameOf(const Project& project, const ClipSource& source) {
    if (source.kind == ClipSource::Pattern && source.index >= 0 && source.index < static_cast<int>(project.patterns.size())) return project.patterns[static_cast<size_t>(source.index)].name;
    if (source.kind == ClipSource::Audio && source.index >= 0 && source.index < static_cast<int>(project.channels.size())) return project.channels[static_cast<size_t>(source.index)].name;
    if (source.kind != ClipSource::Automation) return {};
    const auto* lane = project.laneWithId(source.index);
    return lane != nullptr && lane->name.isNotEmpty() ? lane->name : juce::String::fromUTF8("Automação ") + juce::String(source.index);
}
juce::uint32 colourOf(const Project& project, const ClipSource& source) {
    if (source.kind == ClipSource::Pattern && source.index >= 0 && source.index < static_cast<int>(project.patterns.size())) return project.patterns[static_cast<size_t>(source.index)].colour;
    if (source.kind == ClipSource::Audio && source.index >= 0 && source.index < static_cast<int>(project.channels.size())) return project.channels[static_cast<size_t>(source.index)].colour;
    const auto* lane = source.kind == ClipSource::Automation ? project.laneWithId(source.index) : nullptr;
    return lane != nullptr ? lane->colour : 0;
}
void setSource(Project& project, const ClipSource& source, const juce::String& name, juce::uint32 colour) {
    const auto text = name.trim().substring(0, 64);
    const auto give = [&](auto& to) {
        if (text.isNotEmpty()) to.name = text;
        to.colour = colour;
    };
    if (source.kind == ClipSource::Pattern && exists(project, source)) give(project.patterns[static_cast<size_t>(source.index)]);
    if (source.kind == ClipSource::Audio && source.index < static_cast<int>(project.channels.size())) give(project.channels[static_cast<size_t>(source.index)]);
    if (source.kind == ClipSource::Automation)
        for (auto& lane : project.automation)
            if (lane.id == source.index) give(lane);
    gather(project);
}

juce::String iconOf(const Project& project, const ClipSource& source) {
    if (source.kind == ClipSource::Audio && source.index >= 0 && source.index < static_cast<int>(project.channels.size())) return project.channels[static_cast<size_t>(source.index)].icon;
    const auto* lane = source.kind == ClipSource::Automation ? project.laneWithId(source.index) : nullptr;
    return lane != nullptr ? lane->icon : juce::String();
}
void setIcon(Project& project, const ClipSource& source, const juce::String& icon) {
    if (source.kind == ClipSource::Audio && exists(project, source)) project.channels[static_cast<size_t>(source.index)].icon = icon;
    if (source.kind == ClipSource::Automation)
        for (auto& lane : project.automation)
            if (lane.id == source.index) lane.icon = icon;
    gather(project);
}

bool linkAudio(Project& project, int track, int insert) {
    if (insert <= 0) insert = rack::freeInsert(project);
    if (insert <= 0) return false;
    auto& t = project.tracks[static_cast<size_t>(track)];
    project.strips = juce::jmax(project.strips, insert);
    t.mode = TrackInfo::Audio;
    t.target = insert;
    for (const auto& c : project.clips)
        if (c.track == track && c.isAudio()) project.channels[static_cast<size_t>(c.channel)].config.insert = insert;
    if (t.name.isNotEmpty() || t.colour != 0 || t.icon.isNotEmpty()) spread(project, track); // quem já tem nome fica com ele
    gather(project);
    return true;
}

void spread(Project& project, int track) {
    const auto& t = project.tracks[static_cast<size_t>(track)];
    int insert = t.mode == TrackInfo::Audio ? t.target : 0;
    if (t.mode == TrackInfo::Instrument && t.target < static_cast<int>(project.channels.size())) {
        auto& channel = project.channels[static_cast<size_t>(t.target)];
        if (t.name.isNotEmpty()) channel.name = t.name;
        channel.colour = t.colour;
        channel.icon = t.icon;
        insert = channel.config.insert;
    }
    if (insert <= 0 || insert >= zest::kInserts) return;
    auto& strip = project.insert(insert);
    if (t.name.isNotEmpty() && t.name != project.insertName(insert)) strip.name = t.name;
    strip.colour = t.colour;
    strip.icon = t.icon;
}
void gather(Project& project) {
    project.eachArrangement([&](Arrangement& a) {
        for (auto& t : a.tracks) {
            if (t.mode == TrackInfo::Instrument && t.target < static_cast<int>(project.channels.size())) {
                t.name = project.channels[static_cast<size_t>(t.target)].name;
                t.colour = project.channels[static_cast<size_t>(t.target)].colour;
                t.icon = project.channels[static_cast<size_t>(t.target)].icon;
            } else if (t.mode == TrackInfo::Audio && t.target > 0) {
                t.name = project.insertName(t.target);
                t.colour = project.insert(t.target).colour;
                t.icon = project.insert(t.target).icon;
            }
        }
    });
}

// ---------------- marcadores ----------------

size_t put(std::vector<Marker>& markers, const Marker& marker) {
    const auto same = std::find_if(markers.begin(), markers.end(), [&](const Marker& m) { return m.kind == marker.kind && std::abs(m.step - marker.step) < kHair; });
    if (same != markers.end()) {
        *same = marker;
        return static_cast<size_t>(same - markers.begin());
    }
    const auto at = std::upper_bound(markers.begin(), markers.end(), marker, [](const Marker& a, const Marker& b) { return a.step < b.step; });
    return static_cast<size_t>(markers.insert(at, marker) - markers.begin());
}

void setMeter(Project& project, float from, float to, const zest::Meter& meter) {
    const auto before = project.meterAt(to).meter;
    const auto starts = [&](float step) {
        return std::any_of(project.markers.begin(), project.markers.end(), [&](const Marker& m) { return m.kind == Marker::Signature && std::abs(m.step - step) < kHair; });
    };
    const bool closed = to <= from + kHair || starts(to);
    put(project.markers, {from, {}, Marker::Signature, meter.numerator, meter.denominator});
    if (!closed) put(project.markers, {to, {}, Marker::Signature, before.numerator, before.denominator});
}

bool moveSection(Project& project, size_t marker, int delta) {
    auto& markers = project.markers;
    const size_t left = delta < 0 ? marker - 1 : marker; // o primeiro dos dois trechos que trocam de lugar
    if (marker >= markers.size() || (delta < 0 && marker == 0) || left + 1 >= markers.size()) return false;
    const float from = markers[left].step, middle = markers[left + 1].step;
    const float to = left + 2 < markers.size() ? markers[left + 2].step : juce::jmax(middle, extent(project, all(project)).second);
    if (middle - from < kHair || to - middle < kHair) return false;
    for (const float at : {from, middle, to}) cutAll(project, at);
    const auto shift = [&](float& step) {
        if (step < from - kHair || step > to - kHair) return;
        step += step < middle - kHair ? to - middle : from - middle;
    };
    for (auto& c : project.clips) shift(c.start);
    for (auto& m : markers) shift(m.step);
    for (auto& t : project.tempoChanges) shift(t.step);
    sortMarkers(markers);
    zest::cleanTempo(project.tempoChanges);
    return true;
}

// ---------------- versões da música ----------------

bool addArrangement(Project& project, bool clone) {
    if (project.arrangements.size() >= kMaxArrangements) return false;
    Arrangement made;
    if (clone) made = project;
    juce::StringArray used;
    for (int i = 0; i < static_cast<int>(project.arrangements.size()); ++i) used.add(project.arrangementName(i));
    made.versionName = clone ? nextName(project.arrangementName(project.currentArrangement), used) : nextName("Arrangement", used);
    project.arrangements.push_back(std::move(made));
    project.useArrangement(static_cast<int>(project.arrangements.size()) - 1);
    return true;
}

void removeArrangement(Project& project) {
    const int gone = project.currentArrangement;
    if (project.arrangements.size() < 2) {
        static_cast<Arrangement&>(project) = {};
        return;
    }
    project.useArrangement(gone == 0 ? 1 : gone - 1);
    project.arrangements.erase(project.arrangements.begin() + gone);
    if (project.currentArrangement > gone) --project.currentArrangement;
}

void bring(Project& project, int from, float at, Blend how) {
    if (from < 0 || from >= static_cast<int>(project.arrangements.size()) || from == project.currentArrangement) return;
    const Arrangement source = project.arrangements[static_cast<size_t>(from)];
    if (how == Blend::Replace) {
        project.clips.clear();
        project.markers.clear();
        project.tempoChanges.clear();
    }
    if (how == Blend::Insert) {
        float length = 0;
        for (const auto& c : source.clips) length = juce::jmax(length, project.clipEnd(c));
        const float bar = static_cast<float>(project.meterAt(at).meter.barSteps());
        insertSpace(project, at, at + std::ceil(length / bar - 0.001f) * bar, true);
    }
    auto clips = source.clips;
    separate(project, clips);
    for (auto& c : clips) {
        c.start += at;
        if (project.clipEnd(c) > kMaxSongSteps || project.clips.size() >= kMaxClips) continue;
        project.clips.push_back(c);
    }
    for (auto m : source.markers)
        if ((m.step += at) < kMaxSongSteps) put(project.markers, m);
    for (auto t : source.tempoChanges) {
        t.step += at;
        project.tempoChanges.push_back(t);
    }
    zest::cleanTempo(project.tempoChanges);
    for (size_t t = 0; t < kTracks; ++t) // uma pista que aqui ainda não foi arrumada ganha o nome e a cor da outra versão
        if (auto& own = project.tracks[t]; own.name.isEmpty() && own.colour == 0 && own.mode == TrackInfo::Free) {
            own.name = source.tracks[t].name;
            own.colour = source.tracks[t].colour;
            own.icon = source.tracks[t].icon;
        }
}

// ---------------- áudio ----------------

int addAudioChannel(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name) {
    if (sample == nullptr || !rack::add(project, zest::Instrument::Sampler)) return -1;
    auto& channel = project.channels.back();
    channel.name = name.substring(0, 64);
    channel.sampleName = channel.name;
    channel.config.volume = 1;
    channel.clip = true;
    channel.sample = std::move(sample);
    return static_cast<int>(project.channels.size()) - 1;
}

int addAudio(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, int track, float start) {
    const int channel = addAudioChannel(project, std::move(sample), name);
    if (channel < 0) return -1;
    if (track >= 0 && track < kTracks)
        if (const auto& t = project.tracks[static_cast<size_t>(track)]; t.mode == TrackInfo::Audio) project.channels.back().config.insert = t.target;
    return add(project, fresh(project, {ClipSource::Audio, channel}, track, start));
}

float peakOf(const Project& project, const Clip& clip) {
    const auto* sound = clip.isAudio() ? project.channels[static_cast<size_t>(clip.channel)].sample.get() : nullptr;
    if (sound == nullptr || sound->left.empty()) return 0;
    const auto at = [&](double seconds) { return static_cast<size_t>(juce::jmax(0.0, seconds) * sound->rate); };
    return sample::peak(*sound, {at(clip.offset), at(clip.offset + clip.duration)});
}

/** Uma pista livre naquele trecho dentro do grupo de `track`; sem nenhuma, abre outra no fim dele. */
static int childTrack(Project& project, int track, float start, float end) {
    const int last = family(project, track).second, free = freeTrack(project, start, end, track + 1);
    if (free <= last || last + 1 >= kTracks || !open(project, last + 1, 1)) return free;
    project.tracks[static_cast<size_t>(last + 1)].grouped = true;
    return last + 1;
}

int addTakes(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, const TakePlace& place) {
    if (sample == nullptr) return 0;
    const auto [start, looped, loopFrom, loopTo, insert, nested, title] = place;
    const double total = secondsOf(*sample), first = secondsBetween(project, start, loopTo), lap = secondsBetween(project, loopFrom, loopTo);
    const bool several = looped && first > 0.1 && lap > 0.25 && total > first + 0.25;
    int home = 0; // a pista de áudio deste insert, ou a primeira livre depois dela
    for (int t = 0; insert > 0 && t < kTracks; ++t)
        if (const auto& info = project.tracks[static_cast<size_t>(t)]; info.mode == TrackInfo::Audio && info.target == insert) {
            home = t;
            break;
        }
    const int track = freeTrack(project, start, several ? loopTo : static_cast<float>(stepAfter(project, start, total)), home);
    const int added = addAudio(project, std::move(sample), name, track, start);
    if (added < 0) return 0;
    if (insert > 0) project.channels.back().config.insert = insert;
    // a pista de áudio ligada ao canal já mostra o nome dele
    if (auto& t = project.tracks[static_cast<size_t>(track)]; t.name.isEmpty() && !(t.mode == TrackInfo::Audio && t.target == insert)) t.name = title;
    if (!several) return 1;
    const int group = highest(project, &Clip::take) + 1;
    const auto base = static_cast<size_t>(added);
    project.clips[base].duration = first;
    project.clips[base].take = group;
    Chosen takes{base};
    for (double offset = first; offset < total - 0.25 && takes.size() < 32; offset += lap) {
        Clip next = project.clips[base];
        next.start = loopFrom;
        next.offset = offset;
        next.duration = juce::jmin(lap, total - offset);
        next.track = nested ? childTrack(project, track, loopFrom, loopTo) : freeTrack(project, loopFrom, loopTo, home);
        const int at = add(project, next);
        if (at < 0) break;
        takes.push_back(static_cast<size_t>(at));
    }
    // toca a última volta que chegou até o fim; a interrompida no meio quase nunca é a boa
    size_t playing = takes.back();
    if (project.clips[playing].duration < lap * 0.9 && takes.size() > 2) playing = takes[takes.size() - 2];
    for (const auto i : takes) project.clips[i].muted = i != playing;
    return static_cast<int>(takes.size());
}

bool useTake(Project& project, size_t index) {
    if (index >= project.clips.size() || project.clips[index].take <= 0) return false;
    const int group = project.clips[index].take;
    const float from = project.clips[index].start, to = project.clipEnd(project.clips[index]);
    for (size_t i = 0; i < project.clips.size(); ++i) { // cresce enquanto corta
        if (i == index || project.clips[i].take != group) continue;
        split(project, i, from);
        split(project, i, to);
    }
    for (size_t i = 0; i < project.clips.size(); ++i) {
        auto& c = project.clips[i];
        const float middle = c.start + project.clipLength(c) * 0.5f;
        if (i != index && c.take == group && middle > from && middle < to) c.muted = true;
    }
    project.clips[index].muted = false;
    return true;
}

void keepWhole(Project& project, int channel, double before, bool scaled) {
    const auto& sound = project.channels[static_cast<size_t>(channel)].sample;
    if (sound == nullptr) return;
    const double now = secondsOf(*sound), by = scaled && before > 0 ? now / before : 1;
    project.eachArrangement([&](Arrangement& a) {
        for (auto& clip : a.clips) {
            if (clip.channel != channel) continue;
            if (clip.offset < 0.001 && std::abs(clip.duration - before) < 0.001) {
                clip.duration = now;
                continue;
            }
            clip.offset = juce::jlimit(0.0, juce::jmax(0.0, now - 0.01), clip.offset * by);
            clip.duration = juce::jlimit(0.001, juce::jmax(0.001, now - clip.offset), clip.duration * by);
        }
    });
}
float guessTempo(double seconds, int beatsPerBar, float near) {
    float best = near;
    double distance = 1e9;
    for (const int bars : {1, 2, 4, 8, 16, 32}) {
        const double bpm = bars * beatsPerBar * 60.0 / juce::jmax(0.01, seconds);
        const double off = std::abs(std::log(bpm / near)); // proporção: metade e dobro pesam igual
        if (bpm >= 40 && bpm <= 300 && off < distance) {
            distance = off;
            best = static_cast<float>(bpm);
        }
    }
    return best;
}

int quantizeAudio(Project& project, size_t index, int gridSteps) {
    if (index >= project.clips.size() || !project.clips[index].isAudio() || gridSteps < 1) return 0;
    auto& clip = project.clips[index];
    const auto& sample = project.channels[static_cast<size_t>(clip.channel)].sample;
    if (sample == nullptr) return 0;
    const float bpm = clip.sourceBpm > 0 ? clip.sourceBpm : project.tempo;
    const double grid = gridSteps * 15.0 / bpm; // um passo é uma semicolcheia
    std::vector<zest::WarpPoint> points{{clip.offset, clip.offset}};
    int moved = 0;
    for (const auto at : sample::onsets(*sample, 0.5f, 1024)) {
        const double from = static_cast<double>(at) / sample->rate;
        if (from <= clip.offset + 0.02 || from >= clip.offset + clip.duration - 0.02) continue;
        const double to = clip.offset + std::round((from - clip.offset) / grid) * grid;
        // duas batidas não podem ir para o mesmo lugar nem trocar de ordem
        if (to <= points.back().to + 0.02 || from <= points.back().from + 0.02) continue;
        points.push_back({to, from});
        ++moved;
    }
    clip.warp = moved > 0 ? points : std::vector<zest::WarpPoint>{};
    return moved;
}
} // namespace arrange
