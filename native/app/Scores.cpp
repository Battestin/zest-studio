#include "Scores.hpp"

namespace scores {
namespace {
constexpr int kPerQuarter = 960, kPerStep = kPerQuarter / 4;
constexpr juce::int64 kLargest = 16 * 1024 * 1024;  // bytes de um arquivo
constexpr const char* kMark = "zest-midi:";         // com que o texto da área de transferência começa

juce::Result fail(const char* why) { return juce::Result::fail(juce::String::fromUTF8(why)); }

/** A cor da nota é o canal MIDI dela. */
juce::MidiFile toMidi(Notes notes, float tempo, zest::Meter meter) {
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(kPerQuarter);
    juce::MidiMessageSequence track;
    track.addEvent(juce::MidiMessage::timeSignatureMetaEvent(meter.numerator, meter.denominator), 0);
    track.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / tempo)), 0);
    notes.erase(std::remove_if(notes.begin(), notes.end(), [](const zest::Note& n) { return n.muted || n.slide; }), notes.end());
    expandRepeats(notes, kMaxSteps);
    const auto byte = [](float value) { return static_cast<juce::uint8>(juce::jlimit(0, 127, juce::roundToInt(value * 127))); };
    for (const auto& n : notes) {
        const int channel = juce::jlimit(0, 15, n.colour) + 1;
        const double start = std::round(n.start * kPerStep);
        track.addEvent(juce::MidiMessage::noteOn(channel, n.key, juce::jmax<juce::uint8>(1, byte(n.velocity))), start);
        track.addEvent(juce::MidiMessage::noteOff(channel, n.key, byte(n.release)), juce::jmax(start + 1, std::round(static_cast<double>(n.start + n.length) * kPerStep)));
    }
    track.updateMatchedPairs();
    midi.addTrack(track);
    return midi;
}
/** Só um canal de MIDI no arquivo inteiro não quer dizer nada: as notas ficam na primeira cor. */
void plainColours(Notes& notes) {
    if (notes.empty()) return;
    const int first = notes.front().colour;
    if (std::all_of(notes.begin(), notes.end(), [first](const zest::Note& n) { return n.colour == first; }))
        for (auto& n : notes) n.colour = 0;
}
} // namespace

juce::Result save(const Notes& notes, const juce::File& file, float tempo, zest::Meter meter) {
    juce::MemoryOutputStream bytes;
    if (file.hasFileExtension("mid;midi")) {
        if (!toMidi(notes, tempo, meter).writeTo(bytes, 0)) return fail("Não foi possível gravar o MIDI.");
    } else {
        juce::Array<juce::var> list;
        for (const auto& n : notes) list.add(noteState(n, false));
        auto* root = new juce::DynamicObject();
        const juce::var state(root);
        root->setProperty("format", "zest-score");
        root->setProperty("version", 1);
        root->setProperty("notes", list);
        bytes << juce::JSON::toString(state, true);
    }
    return file.replaceWithData(bytes.getData(), bytes.getDataSize()) ? juce::Result::ok() : fail("Não foi possível salvar o arquivo.");
}

Notes notesOf(const midi::Song& song, int channel) {
    Notes out;
    for (const auto& e : song.notes) {
        out.push_back(e.note);
        out.back().channel = channel;
    }
    plainColours(out);
    return out;
}

juce::Result load(const juce::File& file, int channel, Notes& out) {
    out.clear();
    if (file.getSize() > kLargest) return fail("Este arquivo é grande demais.");
    juce::FileInputStream stream(file);
    if (!stream.openedOk()) return fail("Não foi possível abrir o arquivo.");
    if (file.hasFileExtension("mid;midi")) {
        midi::Song song;
        const auto result = midi::read(stream, false, song);
        out = notesOf(song, channel);
        return result;
    }
    const auto state = juce::JSON::parse(stream.readEntireStreamAsString());
    if (state.getProperty("format", {}).toString() != "zest-score" || !readNotes(state.getProperty("notes", {}), 1, out))
        return fail("Este arquivo não tem notas do Zest Studio.");
    for (auto& n : out) n.channel = channel, n.step = false;
    return juce::Result::ok();
}

juce::String toText(const Notes& notes, float tempo, zest::Meter meter) {
    juce::MemoryOutputStream bytes;
    toMidi(notes, tempo, meter).writeTo(bytes, 0);
    return kMark + juce::Base64::toBase64(bytes.getData(), bytes.getDataSize());
}
bool fromText(const juce::String& text, int channel, Notes& out) {
    out.clear();
    const auto trimmed = text.trim();
    if (!trimmed.startsWith(kMark) || trimmed.length() > 4 * 1024 * 1024) return false;
    juce::MemoryOutputStream bytes;
    if (!juce::Base64::convertFromBase64(bytes, trimmed.substring(static_cast<int>(std::strlen(kMark))))) return false;
    juce::MemoryInputStream stream(bytes.getData(), bytes.getDataSize(), false);
    midi::Song song;
    if (midi::read(stream, false, song).failed()) return false;
    for (const auto& e : song.notes) out.push_back(e.note), out.back().channel = channel;
    return true;
}
} // namespace scores
