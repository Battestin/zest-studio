#include "Live.hpp"

namespace live {
namespace {
constexpr float kHair = 0.001f;

/** Em ordem de tempo. */
void sortByStart(const Project& p, Chosen& which) {
    std::stable_sort(which.begin(), which.end(), [&p](size_t a, size_t b) { return p.clips[a].start < p.clips[b].start; });
}
} // namespace

bool inZone(const Project& project, const Clip& clip) { return clip.start < project.songStart() - kHair; }

std::vector<juce::Range<float>> columns(const Project& project) {
    const float end = project.songStart();
    std::vector<float> cuts;
    for (const auto& m : project.markers)
        if (m.step < end - kHair && m.kind != Marker::Signature && (cuts.empty() || m.step > cuts.back() + kHair)) cuts.push_back(m.step);
    if (cuts.empty())
        for (float at = 0; at < end - kHair; at += static_cast<float>(project.meterAt(at).meter.barSteps())) cuts.push_back(at);
    std::vector<juce::Range<float>> out;
    for (size_t i = 0; i < cuts.size(); ++i) out.push_back({cuts[i], i + 1 < cuts.size() ? cuts[i + 1] : end});
    return out;
}

int columnAt(const Project& project, float step) {
    const auto all = columns(project);
    for (size_t i = 0; i < all.size(); ++i)
        if (step >= all[i].getStart() - kHair && step < all[i].getEnd() - kHair) return static_cast<int>(i);
    return -1;
}

Chosen inColumn(const Project& project, int column) {
    const auto all = columns(project);
    if (column < 0 || column >= static_cast<int>(all.size())) return {};
    const auto range = all[static_cast<size_t>(column)];
    Chosen out;
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (const float at = project.clips[i].start; at >= range.getStart() - kHair && at < range.getEnd() - kHair) out.push_back(i);
    sortByStart(project, out);
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) { return project.clips[a].track < project.clips[b].track; });
    return out;
}

Chosen sceneOf(const Project& project, size_t clip) {
    if (clip >= project.clips.size()) return {};
    const auto& c = project.clips[clip];
    Chosen out;
    if (c.group != 0) {
        for (size_t i = 0; i < project.clips.size(); ++i)
            if (project.clips[i].group == c.group && inZone(project, project.clips[i])) out.push_back(i);
        sortByStart(project, out);
        return out;
    }
    const auto [first, last] = arrange::family(project, c.track);
    out = inColumn(project, columnAt(project, c.start));
    if (last > first) out.erase(std::remove_if(out.begin(), out.end(), [&, from = first, to = last](size_t i) { return project.clips[i].track < from || project.clips[i].track > to; }), out.end());
    return out;
}

bool prepare(Project& project, int count, float spacing, const juce::String& name) {
    const float old = project.songStart(), bar = static_cast<float>(project.barSteps());
    const float start = std::ceil((static_cast<float>(count) * spacing + bar) / bar - kHair) * bar; // um compasso de folga antes da música
    if (start > old + kHair) {
        const auto [from, to] = arrange::extent(project, arrange::all(project));
        juce::ignoreUnused(from);
        if (to + start - old > kMaxSongSteps) return false;
        if (project.clips.empty()) {
            for (auto& m : project.markers)
                if (m.step > old - kHair) m.step += start - old;
            for (auto& t : project.tempoChanges)
                if (t.step > old - kHair) t.step += start - old;
        } else {
            arrange::insertSpace(project, old, start, false);
        }
    }
    auto& markers = project.markers;
    markers.erase(std::remove_if(markers.begin(), markers.end(), [&](const Marker& m) { return m.kind == Marker::Start || (m.step < start - kHair && m.kind != Marker::Signature); }), markers.end());
    for (int i = 0; i < count; ++i) markers.push_back({static_cast<float>(i) * spacing, name + " #" + juce::String(i + 1), Marker::Name});
    markers.push_back({start, {}, Marker::Start});
    sortMarkers(markers);
    project.loopOn = false;
    project.playCut = true; // um clipe disparado no meio de uma nota toca o que falta dela
    project.performing = true;
    return true;
}

// ---------------- quando ----------------

float Player::size(const Project& project, size_t clip) const { return juce::jmax(kShortest, project.clipEnd(project.clips[clip]) - project.clips[clip].start); }

/** De quantos em quantos passos a espera anda; 0: não espera. No automático, o tamanho do clipe, até quatro tempos. */
float Player::hop(const Project& project, int sync, size_t clip) const {
    const auto beat = static_cast<float>(project.meterAt(project.songStart()).meter.beatSteps());
    if (sync == TrackInfo::NoSync) return 0;
    if (sync != TrackInfo::AutoSync) return beat * 0.25f * static_cast<float>(1 << (sync - TrackInfo::QuarterBeat));
    float grid = beat * 0.25f;
    while (grid < beat * 4 - kHair && grid * 2 <= size(project, clip) + kHair) grid *= 2;
    return grid;
}

Player::Moment Player::moment(const Project& project, int track, size_t clip, float now, bool atOnce) const {
    const auto& how = project.tracks[static_cast<size_t>(track)].live;
    const float origin = project.songStart(), soon = now + margin(project), grid = atOnce ? 0 : hop(project, how.trigger, clip);
    const auto beat = static_cast<float>(project.meterAt(origin).meter.beatSteps());
    Moment m{soon, 0};
    float turn = soon; // a hora em que ele devia ter entrado
    if (grid > 0) {
        const float before = origin + std::floor((now - origin) / grid + kHair) * grid, after = before + grid;
        if (how.tolerant && soon - before <= juce::jmin(beat * 0.5f, grid * 0.25f) + margin(project)) turn = before; // um pouco atrasado: entra já, sem o começo
        else if (soon <= after) m.at = turn = after;
        else if (how.tolerant) turn = after;
        else m.at = turn = after + grid;
    }
    const float length = size(project, clip), place = std::fmod(juce::jmax(0.0f, turn - origin), length);
    if (how.position == TrackInfo::AutoSync) m.skip = place;
    else if (const float step = hop(project, how.position, clip); step > 0) m.skip = std::floor(place / step + kHair) * step;
    m.skip += m.at - turn;
    if (m.skip > length - kShortest * 2) m.skip = std::fmod(m.skip, length);
    if (m.skip > length - kShortest * 2) m.skip = 0;
    return m;
}

// ---------------- o que toca ----------------

void Player::cut(const Project& project, Track& track, float at) {
    auto& parts = track.parts;
    parts.erase(std::remove_if(parts.begin(), parts.end(), [at](const Part& p) { return p.clip.start > at - kShortest * 0.9f; }), parts.end());
    if (parts.empty() || parts.back().end <= at + kHair) return;
    auto& last = parts.back();
    last.clip = arrange::between(project, last.clip, last.clip.start, at);
    last.end = at;
}

void Player::place(const Project& project, int t, size_t source, Moment when, bool asked) {
    auto& track = tracks_[t];
    cut(project, track, when.at);
    track.stopping = false;
    Part part;
    part.source = source;
    part.asked = asked;
    part.clip = project.clips[source];
    part.clip.muted = part.clip.chosen = false;
    part.clip.group = 0;
    part.clip.start = when.at - when.skip;
    part.end = project.clipEnd(part.clip);
    if (when.skip > kHair) part.clip = arrange::between(project, part.clip, when.at, part.end);
    if (part.end - part.clip.start < kShortest * 0.9f) part.end = part.clip.start + kShortest;
    track.parts.push_back(std::move(part));
}

/** O clipe que vem depois de `after`; nenhum, se a pista para ali. `moving`: anda também no modo que espera soltar. */
std::optional<size_t> Player::next(const Project& project, int t, size_t after, bool moving) {
    const auto& how = project.tracks[static_cast<size_t>(t)].live;
    if (how.motion == TrackInfo::Stay || (!moving && tracks_[t].holding && how.press == TrackInfo::HoldMotion)) return after;
    if (how.motion == TrackInfo::OneShot) return {};
    // a fila dele: os da mesma pista e do mesmo grupo (ou sem grupo), só o primeiro de cada coluna
    const auto& c = project.clips[after];
    Chosen line;
    int column = -1;
    Chosen all;
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (const auto& other = project.clips[i]; other.track == t && other.group == c.group && inZone(project, other)) all.push_back(i);
    sortByStart(project, all);
    for (const auto i : all) {
        const int here = columnAt(project, project.clips[i].start);
        if (here == column && i != after) continue;
        if (here == column) line.back() = i;
        else line.push_back(i);
        column = here;
    }
    const auto at = std::find(line.begin(), line.end(), after);
    const bool last = at == line.end() || at + 1 == line.end();
    const int many = static_cast<int>(line.size());
    switch (how.motion) {
        case TrackInfo::MarchWrap: return last ? line.front() : *(at + 1);
        case TrackInfo::MarchStay: return last ? after : *(at + 1);
        case TrackInfo::MarchStop: return last ? std::optional<size_t>() : *(at + 1);
        case TrackInfo::Random: return line[static_cast<size_t>(dice.nextInt(many))];
        default: { // sem repetir o mesmo
            if (many < 2) return after;
            const int here = static_cast<int>(at - line.begin()), step = 1 + dice.nextInt(many - 1);
            return line[static_cast<size_t>((here + step) % many)];
        }
    }
}

/** Enche a pista até bem depois de agora. */
void Player::plan(const Project& project, int t) {
    auto& track = tracks_[t];
    if (track.stopping) return;
    while (!track.parts.empty() && track.parts.back().end > now_ - kHair && track.parts.back().end < juce::jmin(now_ + kAhead, kMaxSongSteps - 1)) {
        const auto last = track.parts.back();
        const auto then = next(project, t, last.source, false);
        if (!then) return;
        place(project, t, *then, {last.end, 0}, false);
    }
}

const Player::Part* Player::sounding(int t) const {
    const auto track = tracks_.find(t);
    if (track == tracks_.end()) return nullptr;
    for (const auto& p : track->second.parts)
        if (p.clip.start <= now_ + kHair && p.end > now_ + kHair) return &p;
    return nullptr;
}
int Player::heard(int t) const {
    const auto* p = sounding(t);
    return p != nullptr ? static_cast<int>(p->source) : -1;
}
float Player::progress(int t) const {
    const auto* p = sounding(t);
    return p != nullptr ? juce::jlimit(0.0f, 1.0f, (now_ - p->clip.start) / juce::jmax(kShortest, p->end - p->clip.start)) : 0.0f;
}

/** O que toca (ou acabou de ser disparado) fica aceso; o resto da área, mudo. */
void Player::show(Project& project) const {
    std::map<int, int> lit;
    for (const auto& [t, track] : tracks_) lit[t] = track.pressed >= 0 ? track.pressed : track.stopping ? -1 : heard(t);
    for (size_t i = 0; i < project.clips.size(); ++i) {
        auto& c = project.clips[i];
        if (!inZone(project, c)) continue;
        const auto one = lit.find(c.track);
        c.muted = one == lit.end() || one->second != static_cast<int>(i);
    }
}

bool Player::valid(const Project& project) const {
    for (const auto& [t, track] : tracks_) {
        const auto fits = [&project, at = t](size_t i) { return i < project.clips.size() && project.clips[i].track == at && inZone(project, project.clips[i]); };
        for (const auto& p : track.parts)
            if (p.end > now_ && (!fits(p.source) || sourceOf(project.clips[p.source]) != sourceOf(p.clip))) return false;
        if (track.pressed >= 0 && !fits(static_cast<size_t>(track.pressed))) return false;
    }
    return true;
}

void Player::start(Project& project, float at) {
    tracks_.clear();
    touched_.clear();
    now_ = at;
    running_ = true;
    for (size_t i = 0; i < project.clips.size(); ++i) {
        const auto& c = project.clips[i];
        if (!c.muted && inZone(project, c) && tracks_.find(c.track) == tracks_.end()) place(project, c.track, i, {at, 0}, true);
    }
    std::vector<int> which;
    for (const auto& [t, track] : tracks_) which.push_back(t);
    for (const int t : which) plan(project, t);
    show(project);
}

void Player::press(Project& project, size_t clip, float now, How how) {
    touched_.clear();
    if (!running_ || clip >= project.clips.size() || !inZone(project, project.clips[clip])) return;
    now_ = now;
    const int t = project.clips[clip].track;
    const auto& settings = project.tracks[static_cast<size_t>(t)].live;
    auto& track = tracks_[t];
    const int current = track.pressed >= 0 ? track.pressed : heard(t);
    const bool queued = (how.queue || settings.queue) && current >= 0;
    if (settings.press == TrackInfo::Latch && current == static_cast<int>(clip) && !queued) return halt(project, t, now, how.now);
    touched_ = {t};
    if (queued) { // depois do que toca agora e do que já estava na fila
        float end = now;
        for (const auto& p : track.parts)
            if (p.asked || p.clip.start <= now + margin(project)) end = juce::jmax(end, p.end);
        place(project, t, clip, {end, 0}, true);
    } else {
        const auto when = moment(project, t, clip, now, how.now);
        place(project, t, clip, when, true);
        track.pressed = static_cast<int>(clip);
        track.pressedAt = when.at;
        track.holding = settings.press == TrackInfo::HoldStop || settings.press == TrackInfo::HoldMotion;
    }
    plan(project, t);
    show(project);
}

void Player::scene(Project& project, const Chosen& which, float now, How how) {
    if (!running_) return;
    std::map<int, Chosen> rows;
    for (const auto i : which)
        if (i < project.clips.size() && inZone(project, project.clips[i])) rows[project.clips[i].track].push_back(i);
    now_ = now;
    if (how.alone) {
        std::vector<int> others;
        for (const auto& [t, track] : tracks_)
            if (rows.find(t) == rows.end() && (track.pressed >= 0 || heard(t) >= 0)) others.push_back(t);
        for (const int t : others) halt(project, t, now, how.now);
    }
    std::vector<int> all;
    for (const auto& [t, row] : rows) {
        const auto track = tracks_.find(t);
        const int current = track == tracks_.end() ? -1 : track->second.pressed >= 0 ? track->second.pressed : heard(t);
        const auto at = std::find(row.begin(), row.end(), static_cast<size_t>(juce::jmax(0, current)));
        press(project, current >= 0 && at != row.end() ? (at + 1 == row.end() ? row.front() : *(at + 1)) : row.front(), now, how);
        all.insert(all.end(), touched_.begin(), touched_.end());
    }
    touched_ = std::move(all);
}

void Player::release(Project& project, const std::vector<int>& which, float now) {
    if (!running_) return;
    now_ = now;
    for (const int t : which) {
        const auto found = tracks_.find(t);
        if (found == tracks_.end() || !found->second.holding) continue;
        auto& track = found->second;
        track.holding = false;
        const int current = track.pressed >= 0 ? track.pressed : heard(t);
        if (current < 0) continue;
        // solto antes de começar: toca pelo menos até a divisão seguinte
        const float from = track.pressed >= 0 && track.pressedAt > now ? track.pressedAt + kHair * 2 : now;
        const auto when = moment(project, t, static_cast<size_t>(current), from, false);
        if (project.tracks[static_cast<size_t>(t)].live.press == TrackInfo::HoldStop) {
            cut(project, track, when.at);
            track.stopping = true;
        } else if (const auto then = next(project, t, static_cast<size_t>(current), true)) {
            place(project, t, *then, when, true);
            plan(project, t);
        } else {
            cut(project, track, when.at);
            track.stopping = true;
        }
    }
    show(project);
}

void Player::halt(Project& project, int t, float now, bool atOnce) {
    const auto found = tracks_.find(t);
    if (!running_ || found == tracks_.end()) return;
    now_ = now;
    auto& track = found->second;
    const int current = track.pressed >= 0 ? track.pressed : heard(t);
    if (current < 0) return;
    cut(project, track, moment(project, t, static_cast<size_t>(current), now, atOnce).at);
    track.pressed = -1;
    track.holding = false;
    track.stopping = true;
    show(project);
}

void Player::replan(Project& project, int t) {
    const auto found = tracks_.find(t);
    if (!running_ || found == tracks_.end()) return;
    auto& parts = found->second.parts;
    parts.erase(std::remove_if(parts.begin(), parts.end(), [this](const Part& p) { return !p.asked && p.clip.start > now_ + kHair; }), parts.end());
    plan(project, t);
}

bool Player::advance(Project& project, float now) {
    if (!running_) return false;
    if (now < now_ - 1 || !valid(project)) { // a música pulou, ou os clipes mudaram por fora
        start(project, now);
        return true;
    }
    now_ = now;
    bool more = false;
    for (auto& [t, track] : tracks_) {
        if (track.pressed >= 0 && now >= track.pressedAt) track.pressed = -1;
        if (track.parts.empty() || track.parts.back().end > now + kLess) continue;
        const auto before = track.parts.size();
        plan(project, t);
        more = more || track.parts.size() != before;
    }
    show(project);
    return more;
}

void Player::forget(float before) {
    for (auto& [t, track] : tracks_) {
        auto& parts = track.parts;
        parts.erase(std::remove_if(parts.begin(), parts.end(), [before](const Part& p) { return p.end < before; }), parts.end());
    }
}

/** Os clipes depois do marcador, abertos onde houve disparo, e os disparos entre `from` e `to`. */
std::vector<Clip> Player::laid(const Project& project, float from, float to) const {
    std::vector<Clip> out;
    for (const auto& c : project.clips) {
        if (inZone(project, c)) continue;
        const auto track = tracks_.find(c.track);
        if (track == tracks_.end()) {
            out.push_back(c);
            continue;
        }
        float at = c.start;
        const float end = project.clipEnd(c);
        const auto keepUntil = [&](float stop) {
            if (stop > at + kShortest * 0.9f) out.push_back(at > c.start + kHair || stop < end - kHair ? arrange::between(project, c, at, stop) : c);
        };
        for (const auto& p : track->second.parts) {
            const float begin = juce::jmax(p.clip.start, from), stop = juce::jmin(p.end, to);
            if (stop <= at + kHair || begin >= end - kHair || stop <= begin) continue;
            keepUntil(begin);
            at = juce::jmax(at, stop);
        }
        keepUntil(end);
    }
    for (const auto& [t, track] : tracks_)
        for (const auto& p : track.parts) {
            const float begin = juce::jmax(p.clip.start, from), stop = juce::jmin(p.end, to);
            if (stop <= begin + kShortest * 0.9f) continue;
            out.push_back(begin > p.clip.start + kHair || stop < p.end - kHair ? arrange::between(project, p.clip, begin, stop) : p.clip);
        }
    return out;
}

void Player::keep(Project& project, float from, float to) {
    const auto rest = laid(project, from, to);
    std::vector<Clip> next;
    std::vector<size_t> moved(project.clips.size());
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (inZone(project, project.clips[i])) {
            moved[i] = next.size();
            next.push_back(project.clips[i]);
        }
    next.insert(next.end(), rest.begin(), rest.end());
    if (next.size() > kMaxClips) next.resize(kMaxClips);
    project.clips = std::move(next);
    for (auto& [t, track] : tracks_) { // os que ainda tocam mudaram de lugar na lista
        for (auto& p : track.parts) p.source = moved[p.source];
        if (track.pressed >= 0) track.pressed = static_cast<int>(moved[static_cast<size_t>(track.pressed)]);
    }
}
} // namespace live
