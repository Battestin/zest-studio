#include "MidiSong.hpp"
#include "Editing.hpp"

namespace midi {
namespace {
constexpr size_t kMost = 8192;                     // notas num pattern
constexpr juce::int64 kLargest = 16 * 1024 * 1024; // bytes de um arquivo

juce::Result fail(const char* why) { return juce::Result::fail(juce::String::fromUTF8(why)); }

/** Uma nota aberta espera o próximo "solta" da mesma tecla; a mais antiga fecha primeiro. */
void readTrack(const juce::MidiMessageSequence& track, int index, double perStep, bool zero, Song& out) {
    std::map<int, std::deque<size_t>> open; // canal e tecla -> as que ainda soam
    for (const auto* e : track) {
        const auto& m = e->message;
        const double at = m.getTimeStamp() / perStep;
        if (m.isTrackNameEvent()) out.tracks.set(index, m.getTextFromTextMetaEvent().trim().substring(0, 64));
        else if (m.isTempoMetaEvent() && out.tempo <= 0) out.tempo = static_cast<float>(60.0 / juce::jmax(1.0e-6, m.getTempoSecondsPerQuarterNote()));
        else if (m.isTimeSignatureMetaEvent()) {
            zest::MeterChange change;
            change.step = static_cast<decltype(change.step)>(at);
            m.getTimeSignatureInfo(change.meter.numerator, change.meter.denominator);
            if (change.meter.valid() && at < kMaxSteps) out.meters.push_back(change);
        } else if (m.isProgramChange()) {
            auto& program = out.programs[static_cast<size_t>(m.getChannel() - 1)];
            if (program < 0) program = m.getProgramChangeNumber();
        }
        if (!m.isNoteOnOrOff()) continue;
        const int place = m.getChannel() * 128 + m.getNoteNumber();
        if (m.isNoteOn(zero)) {
            if (at >= kMaxSteps - 0.25 || out.notes.size() >= kMost) {
                ++out.lost;
                continue;
            }
            open[place].push_back(out.notes.size());
            Song::Event found;
            found.note = {static_cast<float>(at), static_cast<float>(juce::jmin(1.0, kMaxSteps - at)), 0, m.getNoteNumber(), m.getFloatVelocity()};
            found.note.colour = m.getChannel() - 1;
            found.track = index, found.channel = m.getChannel();
            out.notes.push_back(found);
            out.used |= 1u << (m.getChannel() - 1);
        } else if (auto& waiting = open[place]; !waiting.empty()) {
            auto& n = out.notes[waiting.front()].note;
            waiting.pop_front();
            n.length = static_cast<float>(juce::jlimit(0.05, kMaxSteps - static_cast<double>(n.start), at - static_cast<double>(n.start)));
            // muitos programas mandam 0 ou 64 ao soltar, sem querer dizer nada
            if (m.getVelocity() > 0 && m.getVelocity() != 64) n.release = m.getFloatVelocity();
        }
    }
}
} // namespace

bool Song::mixed() const {
    std::set<std::pair<int, int>> parts;
    for (const auto& e : notes) parts.insert({e.track, e.channel});
    return parts.size() > 1;
}

juce::Result read(juce::InputStream& stream, bool zero, Song& out) {
    out = {};
    out.programs.fill(-1);
    juce::MidiFile file;
    if (!file.readFrom(stream, false)) return fail("Não foi possível ler este arquivo MIDI.");
    const int perQuarter = file.getTimeFormat();
    if (perQuarter <= 0) return fail("Este MIDI usa tempo em quadros (SMPTE), que ainda não é suportado.");
    for (int t = 0; t < file.getNumTracks(); ++t) {
        out.tracks.add({});
        readTrack(*file.getTrack(t), t, perQuarter / 4.0, zero, out);
    }
    return out.notes.empty() ? fail("O arquivo MIDI não tem notas que possam ser importadas.") : juce::Result::ok();
}
juce::Result read(const juce::File& file, bool zero, Song& out) {
    if (file.getSize() > kLargest) return fail("Este arquivo é grande demais.");
    juce::FileInputStream stream(file);
    return stream.openedOk() ? read(stream, zero, out) : fail("Não foi possível abrir o arquivo.");
}

Song picked(const Song& song, const Pick& pick) {
    auto out = song;
    out.notes.erase(std::remove_if(out.notes.begin(), out.notes.end(), [&](const Song::Event& e) { return !pick.takes(e.track, e.channel); }), out.notes.end());
    if (!pick.meters) out.meters.clear();
    if (!pick.realign || out.notes.empty()) return out;
    float first = kMaxSteps;
    for (const auto& e : out.notes) first = juce::jmin(first, e.note.start);
    for (auto& e : out.notes) e.note.start -= first;
    // o compasso que valia no novo começo continua valendo
    for (auto& c : out.meters) c.step = juce::jmax<decltype(c.step)>(0, c.step - static_cast<decltype(c.step)>(first));
    for (size_t i = out.meters.size(); i-- > 1;)
        if (out.meters[i].step <= 0) {
            out.meters.erase(out.meters.begin(), out.meters.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    return out;
}

void putMeters(std::vector<Marker>& markers, const std::vector<zest::MeterChange>& meters) {
    for (const auto& c : meters) {
        const auto step = static_cast<float>(c.step);
        markers.erase(std::remove_if(markers.begin(), markers.end(), [&](const Marker& m) { return m.kind == Marker::Signature && std::abs(m.step - step) < 0.01f; }), markers.end());
        markers.push_back({step, {}, Marker::Signature, c.meter.numerator, c.meter.denominator});
    }
    sortMarkers(markers);
}
} // namespace midi

namespace {
/** O instrumento do Zest mais perto do que o arquivo pede (as 16 famílias do General MIDI). */
zest::Instrument closest(int program) {
    using I = zest::Instrument;
    constexpr I kFamilies[] = {I::Grand, I::FM, I::Organ, I::Pluck, I::Bass808, I::Synth, I::Synth, I::Synth, I::Synth, I::Synth, I::Synth, I::Synth, I::Synth, I::Pluck, I::Tom, I::Synth};
    return program < 0 ? I::Synth : kFamilies[juce::jlimit(0, 15, program / 8)];
}
zest::Instrument drumFor(int key) {
    using I = zest::Instrument;
    switch (key) {
        case 35: case 36: return I::Kick;
        case 37: return I::Rim;
        case 38: case 40: return I::Snare;
        case 39: return I::Clap;
        case 41: case 43: case 45: case 47: case 48: case 50: return I::Tom;
        case 49: case 51: case 52: case 53: case 55: case 57: case 59: return I::Cymbal;
        case 56: return I::Cowbell;
        default: return I::Hat;
    }
}
} // namespace

juce::Result importMidi(Project& project, const midi::Song& song, const midi::Pick& pick, const juce::String& name, int* notes, int* left) {
    const auto chosen = midi::picked(song, pick);
    Project next = project; // só vale se pelo menos uma nota entrar
    if (pick.fresh) next.channels.clear();

    int insert = 0;
    for (const auto& c : next.channels) insert = juce::jmax(insert, c.config.insert);
    const auto add = [&](zest::Instrument type, const juce::String& called, int out) {
        if (!rack::add(next, type)) return -1;
        auto& made = next.channels.back();
        made.name = called.substring(0, 64);
        made.group = name;
        if (out > 0) made.plugin = "midi:" + juce::String(out), made.pluginName = juce::String::fromUTF8("Saída MIDI ") + juce::String(out);
        if (pick.mixer && insert < zest::kInserts - 1) {
            made.config.insert = ++insert;
            next.strips = juce::jmax(next.strips, insert);
        }
        return static_cast<int>(next.channels.size()) - 1;
    };

    Pattern pattern;
    std::map<std::pair<int, int>, int> made; // pista (ou canal MIDI) e instrumento de percussão -> canal criado
    int lost = chosen.lost;
    for (const auto& e : chosen.notes) {
        const bool drum = e.channel == 10 && pick.target == midi::Pick::Own;
        const auto type = drum ? drumFor(e.note.key) : pick.target == midi::Pick::Out ? zest::Instrument::External : closest(chosen.programs[static_cast<size_t>(e.channel - 1)]);
        const std::pair<int, int> part{drum ? -1 : pick.perTrack ? e.track : e.channel, drum ? static_cast<int>(type) : -1};
        auto found = made.find(part);
        if (found == made.end()) {
            const auto& title = chosen.tracks[e.track];
            const auto called = drum ? instrumentName(type) : !pick.perTrack ? "Canal " + juce::String(e.channel) : title.isNotEmpty() ? title : "MIDI " + juce::String(e.track + 1);
            found = made.emplace(part, add(type, called, pick.target == midi::Pick::Out ? e.channel : 0)).first;
        }
        if (found->second < 0) {
            ++lost;
            continue;
        }
        auto n = e.note;
        n.channel = found->second;
        n.colour = 0;
        if (drum) n.key = defaultKey(next.channels[static_cast<size_t>(n.channel)].config);
        pattern.notes.push_back(n);
    }
    if (pattern.notes.empty()) return juce::Result::fail(juce::String::fromUTF8("O arquivo MIDI não tem notas que possam ser importadas."));

    const int added = static_cast<int>(pattern.notes.size());
    pattern.name = name;
    next.currentChannel = pattern.notes.front().channel;
    rack::select(next, {next.currentChannel});
    midi::putMeters(pattern.markers, chosen.meters);
    next.groups.addIfNotAlreadyThere(name);
    if (chosen.tempo > 0) next.tempo = juce::jlimit(static_cast<float>(zest::kMinTempo), static_cast<float>(zest::kMaxTempo), chosen.tempo);
    if (pick.fresh && !chosen.meters.empty() && chosen.meters.front().step <= 0) next.meter = chosen.meters.front().meter;
    // um pattern ainda vazio recebe as notas; com notas, ele fica como está e nasce outro
    auto& now = next.pattern();
    if (now.notes.empty() && now.markers.empty()) now = std::move(pattern);
    else {
        next.patterns.push_back(std::move(pattern));
        next.currentPattern = static_cast<int>(next.patterns.size()) - 1;
    }
    project = std::move(next);
    if (notes != nullptr) *notes = added;
    if (left != nullptr) *left = lost;
    return juce::Result::ok();
}

juce::Result importMidi(Project& project, const juce::File& file, int* notes, int* left) {
    midi::Song song;
    const auto result = midi::read(file, false, song);
    midi::Pick pick;
    pick.fresh = false;
    return result.failed() ? result : importMidi(project, song, pick, file.getFileNameWithoutExtension().substring(0, 64), notes, left);
}
