#include "Editing.hpp"
#include <cstring>
#include "SampleEdit.hpp"
#include <map>
#include <set>
#include <tuple>

void History::checkpoint(const Project& project) {
    undo_.push_back(project);
    if (undo_.size() > 100) undo_.erase(undo_.begin());
    redo_.clear();
}

bool History::travel(Project& project, std::vector<Project>& from, std::vector<Project>& to) {
    if (from.empty()) return false;
    to.push_back(project);
    // canal e pattern selecionados são da interface: desfazer não deve trocá-los
    const int channel = project.currentChannel, pattern = project.currentPattern;
    project = from.back();
    from.pop_back();
    project.currentChannel = juce::jmin(channel, static_cast<int>(project.channels.size()) - 1);
    project.currentPattern = juce::jmin(pattern, static_cast<int>(project.patterns.size()) - 1);
    return true;
}

bool History::undo(Project& project) { return travel(project, undo_, redo_); }
bool History::redo(Project& project) { return travel(project, redo_, undo_); }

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
    for (size_t i = project.clips.size(); i-- > 0;) {
        auto& clip = project.clips[i];
        if (!clip.isPattern()) continue;
        clip.pattern = moved(clip.pattern);
        if (clip.pattern < 0) project.clips.erase(project.clips.begin() + static_cast<std::ptrdiff_t>(i));
    }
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
    const auto clips = project.clips;
    const int length = juce::roundToInt(project.lengthOf(source));
    for (size_t u = 0; u < used.size(); ++u) {
        const int channel = used[u];
        Pattern part = source;
        part.steps = length; // as partes curtas continuam repetindo junto com a mais longa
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
        for (auto clip : clips) {
            if (!clip.isPattern() || clip.pattern != index) continue;
            clip.pattern = static_cast<int>(project.patterns.size()) - 1;
            for (int t = clip.track + 1; t < kTracks; ++t) { // a primeira pista livre abaixo
                bool busy = false;
                for (const auto& c : project.clips)
                    busy = busy || (c.track == t && c.start < clip.start + clip.length && c.start + project.clipLength(c) > clip.start);
                clip.track = t;
                if (!busy) break;
            }
            project.clips.push_back(clip);
        }
    }
    return made;
}
} // namespace patterns

namespace arrange {

bool split(Project& project, size_t index, float step);

int clipAt(const Project& project, float step, int track) {
    for (int i = static_cast<int>(project.clips.size()) - 1; i >= 0; --i) {
        const auto& c = project.clips[static_cast<size_t>(i)];
        if (c.track == track && step >= c.start && step < c.start + project.clipLength(c)) return i;
    }
    return -1;
}

size_t insert(Project& project, float step, int track) {
    const float length = project.lengthOf(project.pattern());
    const float start = juce::jlimit(0.0f, kMaxSongSteps - length, project.barStart(step));
    project.clips.push_back({project.currentPattern, juce::jlimit(0, kTracks - 1, track), start, length});
    return project.clips.size() - 1;
}

void move(Clip& clip, const Clip& origin, float steps, int tracks) {
    clip.start = juce::jlimit(0.0f, kMaxSongSteps - origin.length, origin.start + steps);
    clip.track = juce::jlimit(0, kTracks - 1, origin.track + tracks);
}

void resize(const Project& project, Clip& clip, const Clip& origin, float steps, float minimum) {
    if (!origin.isAudio()) {
        clip.length = juce::jlimit(minimum, kMaxSongSteps - origin.start, origin.length + steps);
        return;
    }
    const auto& sample = project.channels[static_cast<size_t>(origin.channel)].sample;
    const double most = juce::jmax(0.05, sample != nullptr ? secondsOf(*sample) - origin.offset : origin.duration);
    const double end = juce::jmax(static_cast<double>(origin.start),
                                  static_cast<double>(origin.start + project.clipLength(origin) + steps));
    const double seconds = project.secondsAt(end, Mode::Song) - project.secondsAt(origin.start, Mode::Song);
    clip.duration = juce::jlimit(0.05, most, seconds * project.clipSpeed(origin));
}

void fade(const Project& project, Clip& clip, const Clip& origin, float step, bool out) {
    const double begin = project.secondsAt(origin.start, Mode::Song);
    const double at = project.secondsAt(juce::jmax(0.0f, step), Mode::Song) - begin;
    // os dois fades nunca se cruzam
    const double length = project.clipSeconds(origin);
    if (out) clip.fadeOut = juce::jlimit(0.0, juce::jmax(0.0, length - origin.fadeIn), length - at);
    else clip.fadeIn = juce::jlimit(0.0, juce::jmax(0.0, length - origin.fadeOut), at);
}

void trimStart(const Project& project, Clip& clip, const Clip& origin, float steps) {
    const double from = project.secondsAt(origin.start, Mode::Song);
    const double wanted = project.secondsAt(juce::jmax(0.0f, origin.start + steps), Mode::Song) - from;
    // não volta antes do começo do arquivo nem passa do fim do bloco
    const double speed = project.clipSpeed(origin);
    const double moved = juce::jlimit(juce::jmax(-origin.offset / speed, -from), juce::jmax(0.0, project.clipSeconds(origin) - 0.05), wanted);
    clip.offset = juce::jmax(0.0, origin.offset + moved * speed);
    clip.duration = origin.duration - moved * speed;
    clip.start = static_cast<float>(zest::stepAt(project.tempo, project.tempoChanges, from + moved));
}

int freeTrack(const Project& project, float start, float end) {
    for (int t = 0; t < kTracks; ++t) {
        bool busy = false;
        for (const auto& c : project.clips)
            busy = busy || (c.track == t && c.start < end && c.start + project.clipLength(c) > start);
        if (!busy) return t;
    }
    return kTracks - 1;
}

int addAudio(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, int track,
             float start) {
    if (sample == nullptr || !rack::add(project, zest::Instrument::Sampler)) return -1;
    auto& channel = project.channels.back();
    channel.name = name.substring(0, 64);
    channel.sampleName = channel.name;
    channel.config.volume = 1;
    channel.clip = true;
    channel.sample = std::move(sample);
    Clip clip{-1, juce::jlimit(0, kTracks - 1, track), juce::jlimit(0.0f, kMaxSongSteps - 1, start)};
    clip.channel = static_cast<int>(project.channels.size()) - 1;
    clip.duration = juce::jmin(kMaxClipSeconds, secondsOf(*channel.sample));
    project.clips.push_back(clip);
    return static_cast<int>(project.clips.size()) - 1;
}

int consolidate(Project& project, int track) {
    std::vector<Clip> parts;
    for (const auto& c : project.clips)
        if (c.track == track && c.isAudio() && !c.muted && c.channel < static_cast<int>(project.channels.size())
            && project.channels[static_cast<size_t>(c.channel)].sample != nullptr)
            parts.push_back(c);
    if (parts.empty()) return -1;
    for (const auto& c : parts) // um bloco esticado teria que ser gravado esticado; ainda não fazemos isso
        if (std::abs(project.clipSpeed(c) - 1) > 1e-6 || !c.warp.empty()) return -1;
    std::sort(parts.begin(), parts.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
    const double from = project.secondsAt(parts.front().start, Mode::Song);
    double to = from;
    for (const auto& c : parts) to = juce::jmax(to, project.secondsAt(c.start, Mode::Song) + c.duration);
    if (to - from > kMaxClipSeconds) return -1;
    // um bloco só tem um pan e um insert: se eles mudam o som de jeitos diferentes, não dá para juntar
    const auto untouched = [&](int i) {
        const auto& m = project.inserts[static_cast<size_t>(i)];
        return m.slots.empty() && m.sends.empty() && !m.muted && m.output == 0 && std::abs(m.volume - 1) < 0.001f
               && std::abs(m.pan) < 0.001f && std::abs(m.low) + std::abs(m.mid) + std::abs(m.high) < 0.001f;
    };
    float loudest = 0;
    const auto& reference = project.channels[static_cast<size_t>(parts.front().channel)].config;
    for (const auto& c : parts) {
        const auto& other = project.channels[static_cast<size_t>(c.channel)].config;
        const bool sameRoute = other.insert == reference.insert || (untouched(other.insert) && untouched(reference.insert));
        if (!sameRoute || std::abs(other.pan - reference.pan) > 0.001f) return -1;
        loudest = juce::jmax(loudest, other.volume);
    }
    const float rate = project.channels[static_cast<size_t>(parts.front().channel)].sample->rate;
    zest::SampleData mix;
    mix.rate = rate;
    mix.left.assign(static_cast<size_t>((to - from) * rate) + 1, 0.0f);
    mix.right = mix.left;
    for (const auto& c : parts) {
        const auto& source = *project.channels[static_cast<size_t>(c.channel)].sample;
        const auto first = static_cast<size_t>((project.secondsAt(c.start, Mode::Song) - from) * rate);
        const auto count = static_cast<size_t>(c.duration * rate);
        for (size_t i = 0; i < count && first + i < mix.left.size(); ++i) {
            const double t = static_cast<double>(i) / rate;
            const double at = (c.offset + t) * source.rate;
            const auto n = static_cast<size_t>(at);
            if (n + 1 >= source.left.size()) break;
            const float part = static_cast<float>(at - static_cast<double>(n));
            const float volume = project.channels[static_cast<size_t>(c.channel)].config.volume;
            float level = c.gain * (loudest > 0 ? volume / loudest : 0.0f);
            if (c.fadeIn > 0) level *= zest::shapeFade(static_cast<float>(juce::jmin(1.0, t / c.fadeIn)), c.curve);
            if (c.fadeOut > 0) level *= zest::shapeFade(static_cast<float>(juce::jmin(1.0, (c.duration - t) / c.fadeOut)), c.curve);
            mix.left[first + i] += (source.left[n] + (source.left[n + 1] - source.left[n]) * part) * level;
            mix.right[first + i] += (source.right[n] + (source.right[n + 1] - source.right[n]) * part) * level;
        }
    }
    const auto config = project.channels[static_cast<size_t>(parts.front().channel)].config;
    const float start = parts.front().start;
    const int added = addAudio(project, std::make_shared<const zest::SampleData>(std::move(mix)),
                               "Juntado " + juce::String(track + 1), track, start);
    if (added < 0) return -1;
    const int channel = project.clips[static_cast<size_t>(added)].channel;
    auto& target = project.channels[static_cast<size_t>(channel)].config;
    target.insert = config.insert;
    target.volume = loudest;
    target.pan = config.pan;
    // os blocos antigos saem; o novo fica no fim da lista
    const Clip fresh = project.clips[static_cast<size_t>(added)];
    project.clips.erase(std::remove_if(project.clips.begin(), project.clips.end(),
                                       [&](const Clip& c) { return c.track == track && c.isAudio() && !c.muted && c.channel != channel; }),
                        project.clips.end());
    for (size_t i = 0; i < project.clips.size(); ++i)
        if (project.clips[i].channel == fresh.channel) return static_cast<int>(i);
    return -1;
}

int addTakes(Project& project, std::shared_ptr<const zest::SampleData> sample, const juce::String& name, float start,
             bool looped, float loopFrom, float loopTo) {
    if (sample == nullptr) return 0;
    const double total = secondsOf(*sample);
    const double first = project.secondsAt(loopTo, Mode::Song) - project.secondsAt(start, Mode::Song);
    const double lap = project.secondsAt(loopTo, Mode::Song) - project.secondsAt(loopFrom, Mode::Song);
    const bool several = looped && first > 0.1 && lap > 0.25 && total > first + 0.25;
    const double end = zest::stepAt(project.tempo, project.tempoChanges, project.secondsAt(start, Mode::Song) + total);
    const int track = freeTrack(project, start, several ? loopTo : static_cast<float>(end));
    const int added = addAudio(project, std::move(sample), name, track, start);
    if (added < 0) return 0;
    if (!several) return 1;
    int group = 1;
    for (const auto& c : project.clips) group = juce::jmax(group, c.take + 1);
    const auto base = static_cast<size_t>(added);
    project.clips[base].duration = first;
    project.clips[base].take = group;
    std::vector<size_t> takes{base};
    for (double offset = first; offset < total - 0.25 && takes.size() < 32; offset += lap) {
        Clip next = project.clips[base];
        next.start = loopFrom;
        next.offset = offset;
        next.duration = juce::jmin(lap, total - offset);
        next.track = freeTrack(project, loopFrom, loopTo);
        project.clips.push_back(next);
        takes.push_back(project.clips.size() - 1);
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
    const float from = project.clips[index].start;
    const float to = from + project.clipLength(project.clips[index]);
    for (size_t i = 0; i < project.clips.size(); ++i) { // cresce enquanto corta
        if (i == index || project.clips[i].take != group) continue;
        split(project, i, from);
        split(project, i, to);
    }
    for (size_t i = 0; i < project.clips.size(); ++i) {
        auto& c = project.clips[i];
        if (i == index || c.take != group) continue;
        const float middle = c.start + project.clipLength(c) * 0.5f;
        if (middle > from && middle < to) c.muted = true;
    }
    project.clips[index].muted = false;
    return true;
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

void erase(std::vector<Clip>& clips, size_t index) { clips.erase(clips.begin() + static_cast<std::ptrdiff_t>(index)); }

bool split(Project& project, size_t index, float step) {
    if (index >= project.clips.size() || project.clips.size() >= 4096) return false;
    Clip first = project.clips[index], second = first;
    if (first.isAudio()) {
        const double at = project.secondsAt(step, Mode::Song) - project.secondsAt(first.start, Mode::Song);
        const double length = project.clipSeconds(first), inFile = at * project.clipSpeed(first);
        if (at < 0.05 || at > length - 0.05) return false;
        first.duration = inFile;
        first.fadeOut = 0; // o corte não ganha fade
        first.fadeIn = juce::jmin(first.fadeIn, at);
        second.fadeIn = 0;
        second.fadeOut = juce::jmin(second.fadeOut, length - at);
        second.offset += inFile;
        second.duration -= inFile;
        second.start = step;
    } else if (first.isAutomation()) {
        return false; // os pontos contam do começo do bloco: a segunda metade repetiria o desenho
    } else {
        const float loop = project.lengthOf(project.patterns[static_cast<size_t>(first.pattern)]);
        const float at = std::round((step - first.start) / loop) * loop;
        if (at < 1 || at > first.length - 1) return false;
        first.length = at;
        second.length -= at;
        second.start += at;
    }
    project.clips[index] = first;
    project.clips.push_back(second);
    return true;
}

} // namespace arrange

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
    std::vector<ChannelData> channels(static_cast<size_t>(std::count_if(to.begin(), to.end(), [](int at) { return at >= 0; })));
    for (int c = 0; c < count; ++c)
        if (!gone(c)) channels[static_cast<size_t>(place(c))] = std::move(project.channels[static_cast<size_t>(c)]);
    project.channels = std::move(channels);
    const auto prune = [](auto& list, auto dead) { list.erase(std::remove_if(list.begin(), list.end(), dead), list.end()); };
    for (auto& pattern : project.patterns) {
        prune(pattern.notes, [&](const zest::Note& n) { return gone(n.channel); });
        for (auto& n : pattern.notes) n.channel = place(n.channel);
        prune(pattern.loops, [&](const auto& loop) { return gone(loop.first); });
        for (auto& loop : pattern.loops) loop.first = place(loop.first);
        if (pattern.padAudio >= 0) pattern.padAudio = place(pattern.padAudio); // o áudio de um botão do modo performance acompanha
    }
    // os blocos de áudio e a automação de um canal apagado saem junto
    auto& clips = project.clips;
    prune(clips, [&](const Clip& c) { return c.isAudio() && gone(c.channel); });
    for (auto& c : clips)
        if (c.isAudio()) c.channel = place(c.channel);
    auto& lanes = project.automation;
    const auto dead = [&](const AutomationLane& l) { return l.slot == kInstrumentSlot && gone(l.insert); };
    for (const auto& lane : lanes)
        if (dead(lane) && lane.id > 0) prune(clips, [&](const Clip& c) { return c.automation == lane.id; });
    prune(lanes, dead);
    for (auto& lane : lanes)
        if (lane.slot == kInstrumentSlot) lane.insert = place(lane.insert);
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
static float hueOf(juce::uint32 colour) {
    const auto part = [colour](int shift) { return static_cast<float>(colour >> shift & 0xff); };
    const float r = part(16), g = part(8), b = part(0), high = juce::jmax(r, g, b), range = high - juce::jmin(r, g, b);
    if (colour == 0 || range <= 0) return -1;
    if (high <= r) return std::fmod((g - b) / range + 6, 6.0f);
    return high <= g ? (b - r) / range + 2 : (r - g) / range + 4;
}

void sort(Project& project, Order by) {
    std::vector<int> order(project.channels.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const auto &x = project.channels[static_cast<size_t>(a)], &y = project.channels[static_cast<size_t>(b)];
        switch (by) {
            case Order::Colour: return hueOf(x.colour) < hueOf(y.colour);
            case Order::Name: return x.name.compareNatural(y.name) < 0;
            case Order::Insert: return x.config.insert < y.config.insert;
            case Order::Type: return x.config.type < y.config.type;
        }
        return false;
    });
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

juce::String nextName(const Project& project, const juce::String& name) {
    const auto base = name.upToLastOccurrenceOf(" #", false, false);
    for (int n = 2;; ++n) {
        const auto wanted = base + " #" + juce::String(n);
        if (std::none_of(project.channels.begin(), project.channels.end(), [&](const ChannelData& c) { return c.name == wanted; })) return wanted;
    }
}

void toFreeInserts(Project& project) {
    std::set<int> busy;
    const auto which = selected(project);
    for (int c = 0; c < static_cast<int>(project.channels.size()); ++c)
        if (std::find(which.begin(), which.end(), c) == which.end()) busy.insert(project.channels[static_cast<size_t>(c)].config.insert);
    int next = 1;
    for (const int c : which) {
        while (next < zest::kInserts - 1 && (busy.count(next) > 0 || !project.inserts[static_cast<size_t>(next)].slots.empty())) ++next;
        project.channels[static_cast<size_t>(c)].config.insert = next;
        project.strips = juce::jmax(project.strips, next);
        busy.insert(next);
    }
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
    each([&](int i, ChannelData& c) { c.muted = !already && i != index; });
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
