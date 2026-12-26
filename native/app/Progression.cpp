#include "Progression.hpp"
#include "Scales.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>

namespace progression {
namespace {
int wrap(int key) { return (key % 12 + 12) % 12; }
juce::String u8(const char* text) { return juce::String::fromUTF8(text); }
bool minorScale(int scale) { return scales::contains(scale, 0, 3) && !scales::contains(scale, 0, 4); }

/** Um tipo de acorde: o nome depois da tônica e as notas. Os do mesmo desenho têm mais de um nome; vale o primeiro ao escrever. */
struct Type {
    const char* name;
    std::vector<int> notes;
};
const std::vector<Type>& types() {
    static const std::vector<Type> all = {
        {"", {0, 4, 7}}, {"m", {0, 3, 7}}, {"dim", {0, 3, 6}}, {"aug", {0, 4, 8}}, {"sus2", {0, 2, 7}}, {"sus4", {0, 5, 7}}, {"5", {0, 7}},
        {"6", {0, 4, 7, 9}}, {"m6", {0, 3, 7, 9}}, {"7", {0, 4, 7, 10}}, {"maj7", {0, 4, 7, 11}}, {"m7", {0, 3, 7, 10}}, {"m7b5", {0, 3, 6, 10}}, {"dim7", {0, 3, 6, 9}},
        {"mmaj7", {0, 3, 7, 11}}, {"7sus4", {0, 5, 7, 10}}, {"7sus2", {0, 2, 7, 10}}, {"maj7sus4", {0, 5, 7, 11}}, {"maj7sus2", {0, 2, 7, 11}}, {"7#5", {0, 4, 8, 10}}, {"7b5", {0, 4, 6, 10}},
        {"maj7#5", {0, 4, 8, 11}}, {"maj7b5", {0, 4, 6, 11}}, {"majb5", {0, 4, 6}}, {"augsus4", {0, 5, 8}}, {"6sus4", {0, 5, 7, 9}}, {"6sus2", {0, 2, 7, 9}},
        {"add9", {0, 4, 7, 14}}, {"madd9", {0, 3, 7, 14}}, {"sus4add9", {0, 5, 7, 14}}, {"add11", {0, 4, 7, 17}}, {"madd11", {0, 3, 7, 17}}, {"add13", {0, 4, 7, 21}}, {"madd13", {0, 3, 7, 21}},
        {"6add9", {0, 4, 7, 9, 14}}, {"m6add9", {0, 3, 7, 9, 14}}, {"9", {0, 4, 7, 10, 14}}, {"maj9", {0, 4, 7, 11, 14}}, {"m9", {0, 3, 7, 10, 14}}, {"mmaj9", {0, 3, 7, 11, 14}},
        {"9sus4", {0, 5, 7, 10, 14}}, {"maj9sus4", {0, 5, 7, 11, 14}}, {"7b9", {0, 4, 7, 10, 13}}, {"7#9", {0, 4, 7, 10, 15}}, {"7#11", {0, 4, 7, 10, 18}}, {"7#5#9", {0, 4, 8, 10, 15}},
        {"7#5b9", {0, 4, 8, 10, 13}}, {"7b5b9", {0, 4, 6, 10, 13}}, {"7add11", {0, 4, 7, 10, 17}}, {"7add13", {0, 4, 7, 10, 21}}, {"m7add11", {0, 3, 7, 10, 17}}, {"m7add13", {0, 3, 7, 10, 21}},
        {"m7b9", {0, 3, 7, 10, 13}}, {"m9b5", {0, 3, 6, 10, 14}}, {"9#5", {0, 4, 8, 10, 14}}, {"9b5", {0, 4, 6, 10, 14}}, {"9#11", {0, 4, 7, 10, 14, 18}}, {"9b13", {0, 4, 7, 10, 14, 20}},
        {"maj7#11", {0, 4, 7, 11, 18}}, {"maj7add13", {0, 4, 7, 11, 21}}, {"maj9#5", {0, 4, 8, 11, 14}}, {"maj9#11", {0, 4, 7, 11, 14, 18}}, {"mmaj7add11", {0, 3, 7, 11, 17}}, {"mmaj7add13", {0, 3, 7, 11, 21}},
        {"11", {0, 4, 7, 10, 14, 17}}, {"11b9", {0, 4, 7, 10, 13, 17}}, {"maj11", {0, 4, 7, 11, 14, 17}}, {"m11", {0, 3, 7, 10, 14, 17}}, {"mmaj11", {0, 3, 7, 11, 14, 17}},
        {"13", {0, 4, 7, 10, 14, 17, 21}}, {"13#9", {0, 4, 7, 10, 15, 17, 21}}, {"13b9", {0, 4, 7, 10, 13, 17, 21}}, {"13b5b9", {0, 4, 6, 10, 13, 17, 21}},
        {"maj13", {0, 4, 7, 11, 14, 17, 21}}, {"m13", {0, 3, 7, 10, 14, 17, 21}}, {"mmaj13", {0, 3, 7, 11, 14, 17, 21}},
        // outros jeitos de escrever os mesmos
        {"maj", {0, 4, 7}}, {"major", {0, 4, 7}}, {"tri", {0, 4, 7}}, {"min", {0, 3, 7}}, {"minor", {0, 3, 7}}, {"menor", {0, 3, 7}}, {"maior", {0, 4, 7}}, {"mb5", {0, 3, 6}}, {"m-5", {0, 3, 6}}, {"b5", {0, 4, 6}},
        {"#5", {0, 4, 8}}, {"+", {0, 4, 8}}, {"aum", {0, 4, 8}}, {"aumsus4", {0, 5, 8}}, {"sus", {0, 5, 7}}, {"69", {0, 4, 7, 9, 14}}, {"6/9", {0, 4, 7, 9, 14}}, {"m69", {0, 3, 7, 9, 14}}, {"add2", {0, 4, 7, 14}},
        {"add4", {0, 4, 7, 17}}, {"add6", {0, 4, 7, 9}}, {"madd6", {0, 3, 7, 9}}, {"min7", {0, 3, 7, 10}}, {"min9", {0, 3, 7, 10, 14}}, {"m7sus4", {0, 5, 7, 10}}, {"9sus", {0, 5, 7, 10, 14}},
    };
    return all;
}
/** Escreve os sinais do jeito da tabela: ♭ vira b, Δ vira maj7... */
juce::String plain(juce::String s) {
    s = s.replace(u8("♭"), "b").replace(u8("♯"), "#").replace(u8("°"), "dim").replace(u8("ø"), "m7b5").replace(u8("−"), "-").removeCharacters(" ()");
    for (const int more : {13, 11, 9, 7}) s = s.replace(u8("Δ") + juce::String(more), "maj" + juce::String(more)).replace("M" + juce::String(more), "maj" + juce::String(more));
    s = s.replace(u8("Δ"), "maj7").replace("mmaj", "m-maj").replace("mMaj", "m-maj").replace("m-Maj", "m-maj").toLowerCase();
    return s.replace("m-maj", "mmaj").replace("maj7b5", "maj7b5");
}
juce::String pretty(juce::String s) { return s.replace("b5", u8("♭5")).replace("b9", u8("♭9")).replace("b13", u8("♭13")).replace("#", u8("♯")); }

constexpr int kMajorSteps[7] = {0, 2, 4, 5, 7, 9, 11};
constexpr const char* kRoman[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};

/** Os tons escritos com bemóis. */
bool flats(harmony::Key key) {
    const int major = wrap(key.root + (minorScale(key.scale) ? 3 : 0));
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}
/** Um grau escrito em algarismos, com o sinal na frente. */
juce::String romanOf(int above) {
    static const char* const names[12] = {"I", "♭II", "II", "♭III", "III", "IV", "♯IV", "V", "♭VI", "VI", "♭VII", "VII"};
    return u8(names[wrap(above)]);
}
/** Lê a tônica no começo de `s` e tira o que leu. `low`: algarismos minúsculos pedem um acorde menor. */
std::optional<int> takeRoot(juce::String& s, harmony::Key key, bool& low) {
    low = false;
    int at = 0, sign = 0;
    const auto signOf = [](juce::juce_wchar c) { return c == 'b' || c == 0x266d ? -1 : c == '#' || c == 0x266f ? 1 : 0; };
    while (at < s.length() && signOf(s[at]) != 0 && (at + 1 < s.length() && juce::String("IiVv").containsChar(s[at + 1]))) sign += signOf(s[at++]);
    const auto rest = s.substring(at);
    for (const int i : {6, 2, 5, 3, 1, 4, 0}) { // os compridos primeiro: VII antes de VI e de V
        const juce::String big = kRoman[i], small = big.toLowerCase();
        if (!rest.startsWith(big) && !rest.startsWith(small)) continue;
        low = rest.startsWith(small);
        s = rest.substring(big.length());
        return wrap(key.root + kMajorSteps[i] + sign);
    }
    const auto letter = juce::CharacterFunctions::toUpperCase(s[0]);
    static const int naturals[7] = {9, 11, 0, 2, 4, 5, 7};
    if (letter < 'A' || letter > 'G') return {};
    int note = naturals[letter - 'A'];
    at = 1;
    while (at < s.length() && signOf(s[at]) != 0) note += signOf(s[at++]);
    s = s.substring(at);
    return wrap(note);
}
const juce::String& separators() {
    static const juce::String all = " ,|-\t\n" + u8("–—");
    return all;
}
float meanOf(const std::vector<int>& keys) { return keys.empty() ? 0.0f : static_cast<float>(std::accumulate(keys.begin(), keys.end(), 0)) / static_cast<float>(keys.size()); }
/** Um sorteio de 0 a 1 que é sempre o mesmo para os mesmos números. */
float chance(int seed, int a, int b) {
    auto x = static_cast<juce::uint32>(seed) * 73856093u ^ static_cast<juce::uint32>(a + 7) * 19349663u ^ static_cast<juce::uint32>(b + 13) * 83492791u;
    x ^= x >> 13;
    x *= 0x5bd1e995u;
    x ^= x >> 15;
    return static_cast<float>(x & 0xffffu) / 65536.0f;
}
} // namespace

std::array<float, kKnobs> usualKnobs(Kind kind) {
    switch (kind) {
        case Kind::Arp: return {0.75f, 0.2f, 0.52f, 0.95f, 0.85f, 0.05f};
        case Kind::Chop: return {0.5f, 0.42f, 0.54f, 0.5f, 0.75f, 0.05f};
        case Kind::Humanize: return {0.5f, 0.42f, 0.5f, 0.5f, 0.15f, 0.05f};
        case Kind::Bass: break;
    }
    return {0.25f, 0.5f, 0.54f, 0.15f, 0.75f, 0.05f};
}
void Taste::setDaring(float amount) {
    daring = juce::jlimit(0.0f, 1.0f, amount);
    extend = juce::jmax(0.0f, (daring - 0.365f) / 0.635f);
    outside = juce::jmin(1.0f, daring * 2.05f);
    heat = juce::jlimit(0.0f, 1.0f, 0.34f + daring * 0.33f);
    context = 0.1f + daring * 0.28f;
}

// ---------------- nomes ----------------

juce::String noteName(int key, harmony::Key tone) {
    static const char* const sharp[12] = {"C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"};
    static const char* const flat[12] = {"C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B"};
    return u8((flats(tone) ? flat : sharp)[wrap(key)]);
}

juce::String nameOf(const Block& block, harmony::Key key, bool relative) {
    juce::String kind;
    bool known = false;
    for (const auto& t : types())
        if (t.notes == block.notes) {
            kind = t.name;
            known = true;
            break;
        }
    if (!known) { // o acorde pronto que mais parece, com as notas que sobram contadas
        const Type* best = nullptr;
        for (const auto& t : types())
            if (std::includes(block.notes.begin(), block.notes.end(), t.notes.begin(), t.notes.end()) && (best == nullptr || t.notes.size() > best->notes.size())) best = &t;
        if (best != nullptr) kind = juce::String(best->name) + "+" + juce::String(static_cast<int>(block.notes.size() - best->notes.size()));
    }
    const bool low = kind.startsWith("m") && !kind.startsWith("maj"), dim = kind.startsWith("dim");
    auto root = relative ? romanOf(block.root - key.root) : noteName(block.root, key);
    if (low) kind = kind.substring(1);
    if (relative && (low || dim)) root = root.toLowerCase();
    if (relative && dim) kind = u8("°") + kind.substring(3);
    else if (low && !relative) root << "m";
    if (kind.startsWith("maj") && kind != "majb5") kind = u8("Δ") + (kind.startsWith("maj7") ? kind.substring(4) : kind.substring(3));
    kind = pretty(kind);
    if (kind.isNotEmpty() && (juce::CharacterFunctions::isDigit(kind[0]) || kind[0] == 0x394)) kind = " " + kind;
    auto name = root + kind;
    int bass = wrap(block.root);
    if (block.fixedBass >= 0) bass = block.fixedBass;
    if (bass != wrap(block.root)) name << (name.containsChar(' ') || !relative ? "/" : " /") << (relative ? romanOf(bass - key.root) : noteName(bass, key));
    return name;
}

std::optional<Named> parse(const juce::String& text, harmony::Key key) {
    auto s = text.trim();
    if (s.isEmpty()) return {};
    Named made;
    bool low = false, unused = false;
    if (const int slash = s.lastIndexOfChar('/'); slash > 0 && s.substring(slash + 1) != "9") {
        auto bass = s.substring(slash + 1).trim();
        const auto note = takeRoot(bass, key, unused);
        if (!note || bass.trim().isNotEmpty()) return {};
        made.bass = *note;
        s = s.substring(0, slash).trim();
    }
    const auto root = takeRoot(s, key, low);
    if (!root) return {};
    made.root = *root;
    auto kind = plain(s);
    if (low && !kind.startsWith("m") && !kind.startsWith("dim") && !kind.startsWith("sus")) kind = "m" + kind;
    else if (low && kind.startsWith("maj")) kind = "m" + kind;
    for (const auto& t : types())
        if (kind == t.name) {
            made.notes = t.notes;
            return made;
        }
    return {};
}
void rename(Block& block, const Named& name) {
    block.root = name.root;
    block.notes = name.notes;
    block.fixedBass = name.bass;
    block.turn = 0;
}
std::optional<Named> chordFrom(const std::vector<int>& keys) {
    std::set<int> tones;
    for (const int k : keys) tones.insert(wrap(k));
    if (tones.size() < 2) return {};
    const int low = wrap(*std::min_element(keys.begin(), keys.end()));
    std::vector<int> roots{low}; // a mais grave tem a preferência
    for (const int t : tones)
        if (t != low) roots.push_back(t);
    for (const int root : roots)
        for (const auto& t : types()) {
            std::set<int> own;
            for (const int n : t.notes) own.insert(wrap(root + n));
            if (own == tones) return Named{root, t.notes, root == low ? -1 : low};
        }
    Named made{low, {}, -1}; // sem nome: as notas como foram tocadas
    for (const int t : tones) made.notes.push_back(wrap(t - low));
    std::sort(made.notes.begin(), made.notes.end());
    return made;
}
std::vector<Word> readLine(const juce::String& line, harmony::Key key, juce::String* wrong) {
    // "-" separa, menos quando faz parte do nome (m-Maj7)
    juce::StringArray parts;
    for (const auto& piece : juce::StringArray::fromTokens(line.replace("m-Maj", "mMaj").replace("m-maj", "mmaj"), separators(), {})) {
        if (piece.isEmpty()) continue;
        const bool more = juce::CharacterFunctions::isDigit(piece[0]) || piece[0] == 0x394 || piece[0] == '/' || piece.startsWith("add") || piece.startsWith("sus") || piece.startsWith("aug");
        if (more && !parts.isEmpty()) parts.set(parts.size() - 1, parts[parts.size() - 1] + piece); // "B 7" é um acorde só
        else parts.add(piece);
    }
    std::vector<Word> words;
    for (const auto& p : parts) {
        Word w;
        if (p == "=") w.what = Word::Keep;
        else if (p == ".") w.what = Word::Repeat;
        else if (p == "?") w.what = Word::Draw;
        else if (const auto chord = parse(p, key)) w.chord = *chord;
        else {
            if (wrong != nullptr) *wrong = p;
            return {};
        }
        words.push_back(w);
    }
    return words;
}

// ---------------- notas ----------------

std::vector<int> keysOf(const Block& block) {
    const int base = 12 * block.octave + wrap(block.root) + block.shift;
    std::vector<int> keys;
    for (const int n : block.notes) keys.push_back(base + n);
    const float home = meanOf(keys);
    const int size = static_cast<int>(keys.size()), turn = size == 0 ? 0 : ((block.turn % size) + size) % size;
    for (int i = 0; i < turn; ++i) { // a mais grave sobe acima da mais aguda
        std::sort(keys.begin(), keys.end());
        while (keys.front() <= keys.back()) {
            keys.front() += 12;
            if (keys.front() > keys.back()) break;
        }
        std::rotate(keys.begin(), keys.begin() + 1, keys.end());
    }
    std::sort(keys.begin(), keys.end());
    while (turn > 0 && meanOf(keys) - home > 6) for (auto& k : keys) k -= 12;
    switch (block.voicing) {
        case Voicing::Block: break;
        case Voicing::Open: // uma sim, uma não, uma oitava acima
            for (size_t i = 1; i < keys.size(); i += 2) keys[i] += 12;
            break;
        case Voicing::Octave: if (!keys.empty()) keys.push_back(keys.front() + 12); break;
        case Voicing::Stacked:
            for (size_t i = 0, n = keys.size(); i < n; ++i) keys.push_back(keys[i] + 12);
            break;
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    keys.erase(std::remove_if(keys.begin(), keys.end(), [](int k) { return k < 0 || k >= edit::kKeys; }), keys.end());
    return keys;
}
int bassOf(const Block& block) {
    const int note = block.fixedBass >= 0 ? block.fixedBass : wrap(block.root);
    return juce::jlimit(0, edit::kKeys - 1, 12 * (block.octave - 2) + note + block.bassShift);
}
void settle(Block& block, const std::vector<int>& before) {
    block.turn = 0;
    if (before.empty()) return;
    const float aim = meanOf(before), home = 12.0f * static_cast<float>(block.octave) + 8;
    float best = 1.0e9f;
    int turn = 0;
    for (int i = 0; i < static_cast<int>(block.notes.size()); ++i) {
        block.turn = i;
        const float mean = meanOf(keysOf(block)), cost = std::abs(mean - aim) + 0.45f * std::abs(mean - home);
        if (cost < best - 0.01f) best = cost, turn = i;
    }
    block.turn = turn;
}
int extrasOf(const Block& block) { return static_cast<int>(block.notes.size()) - 3; }
void setExtras(Block& block, int count, harmony::Key key) {
    // a tríade e, por cima, a sétima, a nona e a décima terceira do tom
    std::vector<int> notes;
    for (const int n : block.notes)
        if (n <= 8) notes.push_back(n);
    if (notes.size() > 3) notes.resize(3);
    if (count < 0 && notes.size() == 3) notes.erase(notes.begin() + 1);
    const auto inside = [&](int a, int b) { return scales::contains(key.scale, key.root, block.root + a) ? a : b; };
    const bool major = notes.size() > 1 && notes[1] == 4;
    const int more[3] = {inside(major ? 11 : 10, major ? 10 : 11), inside(14, 13), inside(21, 20)};
    for (int i = 0; i < juce::jmin(3, count); ++i) notes.push_back(more[i]);
    block.notes = notes;
    if (block.turn >= static_cast<int>(notes.size())) block.turn = 0;
}

namespace {
constexpr int kCells = 16;
bool isTone(juce::juce_wchar c) { return c != '.' && c != '-'; }

/** O desenho do bloco `index`, com os ajustes aplicados. */
juce::String shapeOf(const Groove& g, int index) {
    const auto usual = [&]() -> juce::String {
        switch (g.kind) {
            case Kind::Arp: return "0-1-2-1-0-1-2-1-";
            case Kind::Chop: return "x---x---x---x---";
            case Kind::Bass: return "0---0---0---0---";
            case Kind::Humanize: break;
        }
        return {};
    }();
    auto base = g.cells.length() == kCells ? g.cells : usual;
    if (!g.shaped || g.kind == Kind::Humanize || base.isEmpty()) return base;
    const float density = g.knobs[0], second = g.knobs[1], beat = g.knobs[2], fourth = g.knobs[3], bias = g.knobs[4], morph = g.knobs[5];
    juce::String out;
    juce::juce_wchar last = '0';
    for (int i = 0; i < kCells; ++i) {
        const int own = chance(g.seed, i, 90) < morph ? index + 1 : 0; // as casas que mudam de um acorde para o outro
        const auto dice = [&](int what) { return chance(g.seed + own * 911, i, what); };
        auto c = base[i];
        const float strong = i % 4 == 0 ? 1.0f : i % 2 == 0 ? 0.45f : 0.12f;
        if (dice(1) > bias) c = dice(2) < 0.3f + 0.4f * strong ? (g.kind == Kind::Chop ? (strong > 0.4f ? 'x' : 'o') : static_cast<juce::juce_wchar>('0' + static_cast<int>(dice(3) * (g.kind == Kind::Bass ? 1.0f : 4.0f)))) : '.';
        const float here = juce::jmap(beat, 1.0f - strong, strong); // quanto o ajuste gosta desta casa
        if (isTone(c) && density < 0.5f && dice(4) < (0.5f - density) * 2 * (1 - here * 0.8f)) c = '-';
        if (!isTone(c) && density > 0.5f && dice(5) < (density - 0.5f) * 1.1f * here) c = g.kind == Kind::Chop ? 'o' : g.kind == Kind::Bass ? '0' : static_cast<juce::juce_wchar>('0' + static_cast<int>(dice(6) * 4));
        if (isTone(c)) {
            if (g.kind == Kind::Arp && dice(7) < second * 0.8f) c = last;
            if (g.kind == Kind::Bass && c == '0' && second > 0.5f && dice(8) < second - 0.5f) c = dice(9) < 0.5f ? '1' : '2';
            if (g.kind == Kind::Bass && c != '0' && second < 0.5f && dice(8) < (0.5f - second) * 2) c = '0';
            if (g.kind == Kind::Chop && std::abs(fourth - 0.5f) > 0.02f) { // corta de um lado da frase
                const float side = static_cast<float>(i) / (kCells - 1), wanted = fourth > 0.5f ? side : 1 - side;
                if (i > 0 && dice(10) > wanted + 1 - std::abs(fourth - 0.5f) * 2) c = '-';
            }
            last = c;
        }
        out << juce::String::charToString(c);
    }
    if (g.kind == Kind::Chop && second > 0.5f) { // o começo da frase se repete
        const auto piece = out.substring(0, second > 0.8f ? 4 : 8);
        out = piece;
        while (out.length() < kCells) out << piece;
    }
    if (g.kind == Kind::Bass && chance(g.seed, index, 91) < fourth) out = out.substring(0, kCells - 2) + "3-";
    if (!isTone(out[0])) out = (g.kind == Kind::Chop ? "x" : "0") + out.substring(1);
    return out;
}
struct Hit {
    float at, length;
    juce::juce_wchar what;
};
std::vector<Hit> hitsOf(const juce::String& cells, float phrase, float whole) {
    std::vector<Hit> hits;
    const float cell = phrase / kCells;
    const int count = static_cast<int>(std::ceil(whole / cell - 0.001f));
    for (int i = 0; i < count; ++i) {
        const auto c = cells[i % kCells];
        const float at = static_cast<float>(i) * cell;
        if (isTone(c)) hits.push_back({at, juce::jmin(cell, whole - at), c});
        else if (c == '-' && !hits.empty() && hits.back().at + hits.back().length > at - 0.001f) hits.back().length = juce::jmin(whole, at + cell) - hits.back().at;
    }
    return hits;
}
/** As notas de um bloco, sem as que já existiam. `next`: a tônica do acorde seguinte. */
edit::Notes play(const Song& song, int index, const tools::Place& place) {
    const auto& b = song.blocks[static_cast<size_t>(index)];
    const auto& g = b.groove;
    edit::Notes notes;
    const auto put = [&](int key, float at, float length, float velocity) {
        if (key < 0 || key >= edit::kKeys || length <= 0.01f) return;
        zest::Note n;
        n.channel = place.channel;
        n.key = key;
        n.start = juce::jmax(0.0f, b.start + at);
        n.length = length;
        n.velocity = juce::jlimit(0.05f, 1.0f, velocity);
        n.colour = b.colour;
        notes.push_back(n);
    };
    const bool main = song.main && b.main, bass = song.bass && b.bass;
    const auto keys = keysOf(b);
    const auto shape = g.on() ? shapeOf(g, index) : juce::String();
    if (g.on() && g.kind == Kind::Humanize) {
        const auto dice = [&](int i, int what) { return chance(g.seed + index * 911, i, what) * 2 - 1; };
        auto all = keys;
        if (!main) all.clear();
        if (bass) all.insert(all.begin(), bassOf(b));
        const float turns = b.start / juce::jmax(1.0f, g.phrase * static_cast<float>(song.taste.loop));
        const float wave = std::sin(juce::MathConstants<float>::twoPi * (turns + g.knobs[5])) * g.knobs[4] * 0.35f;
        for (size_t i = 0; i < all.size(); ++i) {
            const float part = all.size() > 1 ? static_cast<float>(i) / static_cast<float>(all.size() - 1) : 0.0f;
            const float strum = std::pow(part, std::exp2((g.knobs[3] - 0.5f) * 3)) * g.knobs[2] * place.beat * 0.25f;
            const float late = juce::jmax(0.0f, strum + dice(static_cast<int>(i), 1) * g.knobs[0] * place.beat * 0.06f);
            put(all[i], late, b.length - late - juce::jmax(0.0f, dice(static_cast<int>(i), 2)) * g.knobs[0] * place.beat * 0.1f, 0.8f + wave + dice(static_cast<int>(i), 3) * g.knobs[1] * 0.25f);
        }
        return notes;
    }
    const bool cut = g.on() && shape.isNotEmpty();
    if (main) {
        if (cut && g.kind == Kind::Arp && !keys.empty()) {
            const float hold = g.shaped ? juce::jmap(g.knobs[3], 0.2f, 1.0f) : 1.0f;
            const int size = static_cast<int>(keys.size());
            for (const auto& h : hitsOf(shape, g.phrase, b.length)) {
                const int tone = juce::jlimit(0, 15, static_cast<int>(h.what - '0'));
                put(keys[static_cast<size_t>(tone % size)] + 12 * (tone / size), h.at, h.length * hold, std::fmod(h.at, place.beat) < 0.01f ? 0.85f : 0.72f);
            }
        } else if (cut && g.kind == Kind::Chop) {
            for (const auto& h : hitsOf(shape, g.phrase, b.length))
                for (const int k : keys) put(k, h.at, h.length, h.what == 'x' ? 0.82f : 0.62f);
        } else {
            for (const int k : keys) put(k, 0, b.length, 0.8f);
        }
    }
    if (bass) {
        const int low = bassOf(b);
        if (cut && g.kind == Kind::Bass) {
            const auto next = static_cast<size_t>(index) + 1 < song.blocks.size() ? static_cast<size_t>(index) + 1 : 0;
            const int aim = bassOf(song.blocks[next]);
            const bool fifth = std::find(b.notes.begin(), b.notes.end(), 7) != b.notes.end();
            for (const auto& h : hitsOf(shape, g.phrase, b.length)) {
                const int key = h.what == '1' ? low + (fifth ? 7 : 12) : h.what == '2' ? low + 12 : h.what == '3' ? aim + (aim > low ? -1 : 1) : low;
                put(key, h.at, h.length * 0.95f, std::fmod(h.at, place.beat) < 0.01f ? 0.85f : 0.72f);
            }
        } else {
            put(low, 0, b.length, 0.8f);
        }
    }
    return notes;
}
/** O bloco em que o passo cai. */
int blockAt(const Song& song, float step) {
    for (size_t i = 0; i < song.blocks.size(); ++i)
        if (step >= song.blocks[i].start - 0.001f && step < song.blocks[i].end() - 0.001f) return static_cast<int>(i);
    return -1;
}
bool holds(const Block& b, int key) {
    return std::any_of(b.notes.begin(), b.notes.end(), [&](int n) { return wrap(b.root + n) == wrap(key); });
}
} // namespace

edit::Notes render(const Song& song, const edit::Notes& before, const tools::Place& place, std::vector<int>* owner) {
    edit::Notes out;
    std::vector<int> from;
    std::vector<edit::Notes> made;
    for (int i = 0; i < static_cast<int>(song.blocks.size()); ++i)
        made.push_back(song.blocks[static_cast<size_t>(i)].link == Link::Replace ? edit::Notes{} : play(song, i, place));
    for (auto n : before) {
        const bool here = n.channel == place.channel;
        const int at = here ? blockAt(song, n.start) : -1;
        const bool linked = at >= 0 && song.blocks[static_cast<size_t>(at)].link != Link::None;
        if (here && !linked) {
            if (song.others == Others::ReplaceAll) continue;
            if (song.others == Others::ReplaceClashing) {
                bool clash = false;
                for (size_t i = 0; i < song.blocks.size() && !clash; ++i) {
                    const auto& b = song.blocks[i];
                    if (n.start >= b.end() - 0.001f || n.start + n.length <= b.start + 0.001f) continue;
                    const auto keys = keysOf(b);
                    clash = (song.main && b.main && !keys.empty() && n.key >= keys.front() && n.key <= keys.back()) || (song.bass && b.bass && std::abs(n.key - bassOf(b)) <= 6);
                }
                if (clash) continue;
            }
            if (song.others == Others::Snap && at >= 0) {
                const auto& b = song.blocks[static_cast<size_t>(at)];
                for (int d = 0; d < 7; ++d) {
                    if (holds(b, n.key - d) && n.key - d >= 0) { n.key -= d; break; }
                    if (holds(b, n.key + d) && n.key + d < edit::kKeys) { n.key += d; break; }
                }
            }
        }
        out.push_back(n);
        from.push_back(linked ? at : -1);
    }
    int group = tools::freeGroup(out);
    for (size_t i = 0; i < made.size(); ++i) {
        bool any = false;
        for (size_t k = 0; k < out.size(); ++k)
            if (from[k] == static_cast<int>(i)) out[k].group = group, any = true;
        for (auto& n : made[i]) {
            n.group = group;
            out.push_back(n);
            from.push_back(static_cast<int>(i));
            any = true;
        }
        if (any) ++group;
    }
    if (owner != nullptr) *owner = std::move(from);
    return out;
}

// ---------------- sorteio ----------------

Maker::Maker(Song& song, const edit::Notes& before, int channel) : song_(song), before_(before), channel_(channel) {
    if (!song.taste.fixed) song.seed = juce::Random::getSystemRandom().nextInt();
    dice_.setSeed(song.seed);
}
Block Maker::fresh(int index) const {
    Block b;
    b.start = index > 0 ? song_.blocks[static_cast<size_t>(index - 1)].end() : 0;
    b.length = song_.length;
    b.octave = song_.octave;
    b.groove = song_.groove;
    return b;
}
int Maker::degreeOf(const Block& chord) const {
    int best = 0, away = 99;
    for (int d = 0; d < 7; ++d) {
        const int gap = std::abs(wrap(harmony::triad(song_.key, d).root - chord.root + 6) - 6);
        if (gap < away) away = gap, best = d;
    }
    return best;
}
/** Quanto do que já toca ali está no acorde, de 0 a 1; -1 quando não toca nada. */
float Maker::fits(const Block& chord, const Block& place) const {
    float inside = 0, whole = 0;
    const float reach = song_.taste.context * song_.length; // os vizinhos também contam, menos
    for (const auto& n : before_) {
        if (n.channel != channel_ || n.muted) continue;
        const auto part = [&](float from, float to) { return juce::jmax(0.0f, juce::jmin(n.start + n.length, to) - juce::jmax(n.start, from)); };
        const float weight = part(place.start, place.end()) + 0.25f * (part(place.start - reach, place.start) + part(place.end(), place.end() + reach));
        whole += weight;
        if (holds(chord, n.key)) inside += weight;
    }
    return whole <= 0 ? -1.0f : inside / whole;
}
std::vector<Maker::Option> Maker::options(int index) const {
    const auto& blocks = song_.blocks;
    const auto& taste = song_.taste;
    const auto& place = blocks[static_cast<size_t>(index)];
    const Block* before = index > 0 ? &blocks[static_cast<size_t>(index - 1)] : nullptr;
    const Block* after = static_cast<size_t>(index) + 1 < blocks.size() && blocks[static_cast<size_t>(index) + 1].locked ? &blocks[static_cast<size_t>(index) + 1] : nullptr;
    const Block* lap = index >= taste.loop ? &blocks[static_cast<size_t>(index - taste.loop)] : nullptr;
    const float cool = 1.0f / (0.35f + 1.4f * taste.heat);
    std::vector<Option> all;
    const auto add = [&](int root, std::vector<int> notes, int degree, float weight) {
        Option o;
        o.chord = place;
        o.chord.root = wrap(root);
        o.chord.notes = std::move(notes);
        o.chord.fixedBass = place.fixedBass;
        o.degree = degree;
        weight *= std::pow(harmony::flow(before != nullptr ? degreeOf(*before) : -1, degree) + 0.03f, cool);
        if (after != nullptr) weight *= std::pow(harmony::flow(degree, degreeOf(*after)) + 0.1f, cool);
        if (before != nullptr && before->root == o.chord.root) weight *= taste.repeats * taste.repeats * 8;
        if (lap != nullptr && lap->root == o.chord.root) weight *= std::exp((taste.looping - 0.5f) * 8);
        if (index % juce::jmax(1, taste.loop) == taste.loop - 1 && (degree == 4 || degree == 3)) weight *= 1.7f; // a volta costuma acabar pedindo o começo
        if (const float fit = fits(o.chord, place); fit >= 0) weight *= std::exp(fit * (song_.mode == Mode::Analyse ? 14.0f : 4.0f));
        o.weight = weight;
        all.push_back(std::move(o));
    };
    for (int d = 0; d < 7; ++d) {
        const auto t = harmony::triad(song_.key, d);
        add(t.root, t.notes, d, t.notes[2] == 7 ? 1.0f : 0.12f + 0.3f * taste.heat);
    }
    const float out = std::pow(taste.outside, 3.0f) * 0.045f; // os de fora do tom: emprestados e dominantes de passagem
    const int twin = minorScale(song_.key.scale) ? scales::kMajor : scales::kMinor; // o tom de mesmo nome
    if (out > 0.0001f && (before != nullptr || taste.daring > 0.6f))
        for (int root = 0; root < 12; ++root)
            for (const int third : {4, 3}) {
                const std::vector<int> notes{0, third, 7};
                bool own = true;
                bool lent = true;
                int shared = 0;
                for (const int n : notes) {
                    const bool in = scales::contains(song_.key.scale, song_.key.root, root + n);
                    own = own && in;
                    shared += in ? 1 : 0;
                    lent = lent && scales::contains(twin, song_.key.root, root + n);
                }
                if (own || shared == 0) continue;
                Block b;
                b.root = root;
                const bool leads = third == 4 && scales::contains(song_.key.scale, song_.key.root, root + 5); // dominante de um grau do tom
                add(root, notes, degreeOf(b), out * static_cast<float>(shared) * (lent || leads ? 1.0f : 0.25f * taste.daring));
            }
    return all;
}
/** As notas a mais, conforme o gosto. */
void Maker::dress(Block& chord) {
    const auto& taste = song_.taste;
    const bool plainTriad = chord.notes.size() == 3 && chord.notes[2] == 7;
    if (taste.most > 0 && plainTriad && dice_.nextFloat() < taste.extend) {
        int count = 1;
        while (count < taste.most && dice_.nextFloat() < taste.extend * 0.7f) ++count;
        const auto inside = [&](int n) { return scales::contains(song_.key.scale, song_.key.root, chord.root + n); };
        if (!taste.add && dice_.nextFloat() < 0.35f) { // troca a terça
            const int put = inside(5) && dice_.nextBool() ? 5 : inside(2) ? 2 : 5;
            chord.notes[1] = put;
            if (count > 1) chord.notes.push_back(inside(10) ? 10 : 11);
        } else if (taste.add && count == 1 && dice_.nextFloat() < 0.45f && inside(14)) {
            chord.notes.push_back(14);
        } else {
            setExtras(chord, count, song_.key);
        }
    }
}
void Maker::draw(int index) {
    auto all = options(index);
    float whole = 0;
    for (const auto& o : all) whole += o.weight;
    float roll = dice_.nextFloat() * whole;
    const Option* pick = &all.front();
    for (const auto& o : all) {
        pick = &o;
        if ((roll -= o.weight) <= 0) break;
    }
    auto& b = song_.blocks[static_cast<size_t>(index)];
    b = pick->chord;
    dress(b);
    settle(b, index > 0 ? keysOf(song_.blocks[static_cast<size_t>(index - 1)]) : std::vector<int>{});
}
void Maker::run() {
    if (song_.mode == Mode::Fresh) {
        const bool free = std::none_of(song_.blocks.begin(), song_.blocks.end(), [](const Block& b) { return b.locked; });
        if (free) song_.key = {dice_.nextInt(12), dice_.nextBool() ? scales::kMajor : scales::kMinor};
        for (size_t i = 0; i < song_.blocks.size(); ++i) {
            auto& b = song_.blocks[i];
            if (b.locked) continue;
            auto clean = fresh(static_cast<int>(i));
            clean.start = b.start;
            clean.length = b.length;
            b = clean;
        }
    }
    for (int i = 0; i < static_cast<int>(song_.blocks.size()); ++i)
        if (!song_.blocks[static_cast<size_t>(i)].locked) draw(i);
}
void Maker::again(int index) {
    if (!juce::isPositiveAndBelow(index, static_cast<int>(song_.blocks.size()))) return;
    const auto was = song_.blocks[static_cast<size_t>(index)];
    const bool last = static_cast<size_t>(index) + 1 >= song_.blocks.size();
    const bool held = !last && std::exchange(song_.blocks[static_cast<size_t>(index) + 1].locked, true); // o seguinte também conta
    for (int tries = 0; tries < 6; ++tries) {
        draw(index);
        if (!song_.blocks[static_cast<size_t>(index)].same(was)) break;
    }
    if (!last) song_.blocks[static_cast<size_t>(index) + 1].locked = held;
}
std::vector<Block> Maker::others(int index, int count) {
    auto all = options(index);
    const auto now = song_.blocks[static_cast<size_t>(index)];
    for (auto& o : all) o.weight *= 0.4f + dice_.nextFloat(); // cada pedido traz uma ordem um pouco diferente
    std::sort(all.begin(), all.end(), [](const Option& a, const Option& b) { return a.weight > b.weight; });
    std::vector<Block> out;
    const auto before = index > 0 ? keysOf(song_.blocks[static_cast<size_t>(index - 1)]) : keysOf(now);
    for (const auto& o : all) {
        if (static_cast<int>(out.size()) >= count) break;
        if (o.chord.same(now)) continue;
        auto b = o.chord;
        dress(b);
        settle(b, before);
        out.push_back(b);
    }
    return out;
}
void Maker::passing(int index) {
    auto& blocks = song_.blocks;
    auto first = blocks[static_cast<size_t>(index)];
    first.length /= 2;
    first.locked = false;
    first.fixedBass = -1;
    auto& second = blocks[static_cast<size_t>(index)];
    second.start += first.length;
    second.length -= first.length;
    const bool held = std::exchange(second.locked, true);
    blocks.insert(blocks.begin() + index, first);
    for (int tries = 0; tries < 8; ++tries) {
        draw(index);
        if (blocks[static_cast<size_t>(index)].root != blocks[static_cast<size_t>(index) + 1].root) break;
    }
    blocks[static_cast<size_t>(index) + 1].locked = held;
}
void Maker::setCount(int count) {
    count = juce::jlimit(1, 64, count);
    while (static_cast<int>(song_.blocks.size()) > count) song_.blocks.pop_back();
    while (static_cast<int>(song_.blocks.size()) < count) {
        song_.blocks.push_back(fresh(static_cast<int>(song_.blocks.size())));
        draw(static_cast<int>(song_.blocks.size()) - 1);
    }
}

std::optional<harmony::Key> keyOf(const edit::Notes& notes, int channel) {
    std::array<float, 12> heard{};
    for (const auto& n : notes)
        if (n.channel == channel && !n.muted) heard[static_cast<size_t>(wrap(n.key))] += n.length;
    if (std::count_if(heard.begin(), heard.end(), [](float v) { return v > 0; }) < 3) return {};
    // quanto cada grau costuma aparecer em músicas maiores e menores (Krumhansl e Kessler)
    static constexpr float major[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
    static constexpr float minor[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};
    harmony::Key best;
    float top = -1;
    for (int root = 0; root < 12; ++root)
        for (const bool low : {false, true}) {
            float sum = 0;
            for (int n = 0; n < 12; ++n) sum += heard[static_cast<size_t>(wrap(root + n))] * (low ? minor : major)[n];
            if (sum > top) top = sum, best = {root, low ? scales::kMinor : scales::kMajor};
        }
    return best;
}

// ---------------- modelos ----------------

const std::vector<Preset> kPresets = {
    {"I-V-vi-IV: Esperança", false}, {"I-IV-V-V: Festa", false}, {"I-vi-IV-V: Anos 50", false}, {"vi-IV-I-V: Coragem", false}, {"I-IV-vi-V: Caminho", false}, {"IV-I-V-vi: Voo", false},
    {"I-iii-IV-V: Subida", false}, {"I-V-IV-I: Estrada", false}, {"I-ii-IV-V: Manhã", false}, {"I-♭VII-IV-I: Rock", false}, {"IV-V-iii-vi: Janela", false}, {"I-V/VII-vi-IV: Passeio", false},
    {"I-IV-iv-I: Despedida", false}, {"I-III-IV-iv: Sonho", false}, {"IV-iv-I-vi: Saudade", false}, {"I-ii-iii-IV: Escada", false}, {"I-♭III-IV-♭VI: Aventura", false}, {"vi-ii-V-I: Roda", false},
    {"ii 7-V 7-I Δ-I Δ: Jazz", false}, {"I Δ-vi 7-ii 7-V 7: Volta", false}, {"I Δ-IV Δ-iii 7-vi 7: Tarde", false}, {"IV Δ-iii 7-ii 7-I Δ: Mar", false}, {"I Δ-II 7-ii 7-V 7: Bossa", false}, {"iii 7-VI 7-ii 7-V 7: Noite", false},
    {"I 7-IV 7-I 7-V 7: Blues", false}, {"Iadd9-V-vi 7-IVsus2: Luz", false}, {"IV Δ9-V-iii 7-vi 9: Neon", false}, {"I-Isus4-V-Vsus4: Aberto", false}, {"I-♭VI-♭VII-I: Vitória", false}, {"I-ii-I/III-IV: Coral", false},
    {"i-♭VI-♭III-♭VII: Épico", true}, {"i-iv-v-i: Sombra", true}, {"i-♭VII-♭VI-V: Andaluz", true}, {"i-♭VI-iv-V: Drama", true}, {"i-♭VII-♭VI-♭VII: Marcha", true}, {"i-iv-♭VII-♭III: Rua", true},
    {"i-♭III-♭VII-iv: Neblina", true}, {"♭VI-♭VII-i-i: Decisão", true}, {"i-v-♭VI-♭VII: Chuva", true}, {"i-♭VI-i-V: Suspense", true}, {"i-♭II-V-i: Lenda", true}, {"i-IV-i-IV: Dança", true},
    {"i-♭III-IV-♭VI: Deserto", true}, {"iv-♭VII-♭III-♭VI: Queda", true}, {"i-ii°-V-i: Teatro", true}, {"i-♭VI-♭VII-iv: Inverno", true}, {"i-iv-♭VI-V: Tango", true}, {"i-v-iv-♭VII: Vapor", true},
    {"i 7-iv 7-i 7-v 7: Fumaça", true}, {"i 9-iv 9-♭VII 7-♭III Δ: Veludo", true}, {"i 7-♭VI Δ-iv 7-V 7: Madrugada", true}, {"iv 7-♭VII 7-♭III Δ-♭VI Δ: Outono", true}, {"i 7-IV 7-i 7-IV 7: Groove", true}, {"i 9-♭VI Δ-♭VII-v 7: Cidade", true},
    {"iadd9-♭VI-♭III-♭VIIsus4: Vidro", true}, {"i-♭VIIsus4-♭VI Δ-V 7: Tempestade", true}, {"i 11-♭VII 9-♭VI Δ-V 7: Labirinto", true}, {"i-♭VI/I-iv/I-i: Pedal", true}, {"isus2-♭VI-♭VII-i: Aurora", true}, {"i-♭VII/I-♭VI-♭VII: Horizonte", true},
};
void usePreset(Song& song, const juce::String& chords, std::optional<bool> minor, Maker& maker) {
    if (minor && *minor != minorScale(song.key.scale)) song.key.scale = *minor ? scales::kMinor : scales::kMajor;
    const auto words = readLine(chords.upToFirstOccurrenceOf(":", false, false), song.key);
    if (words.empty()) return;
    int before = -1;
    std::vector<size_t> loose;
    for (size_t i = 0; i < song.blocks.size(); ++i) {
        auto& b = song.blocks[i];
        const int slot = static_cast<int>(std::floor(b.start / song.length + 0.01f));
        const bool lead = slot != std::exchange(before, slot); // o primeiro de cada tempo leva o acorde do modelo
        if (b.locked) continue;
        if (!lead) {
            loose.push_back(i);
            continue;
        }
        rename(b, words[static_cast<size_t>(slot) % words.size()].chord);
    }
    std::vector<int> keys;
    for (size_t i = 0; i < song.blocks.size(); ++i) {
        if (std::find(loose.begin(), loose.end(), i) != loose.end()) maker.again(static_cast<int>(i));
        else if (!song.blocks[i].locked) settle(song.blocks[i], keys);
        keys = keysOf(song.blocks[i]);
    }
}
const std::vector<Rhythm> kRhythms = {
    {"Normal¦ritmo", {{0, 1}, {1, 1}, {2, 1}, {3, 1}}},
    {"Acordes de 3/4 do tamanho", {{0, 0.75f}, {1, 0.75f}, {2, 0.75f}, {3, 0.75f}}},
    {"Acordes de 1/2 do tamanho", {{0, 0.5f}, {1, 0.5f}, {2, 0.5f}, {3, 0.5f}}},
    {"Acordes de 1/4 do tamanho", {{0, 0.25f}, {1, 0.25f}, {2, 0.25f}, {3, 0.25f}}},
    {"Shuffle 1", {{0, 1.5f}, {1.5f, 0.5f}, {2, 1.5f}, {3.5f, 0.5f}}},
    {"Shuffle 2", {{0, 0.75f}, {0.75f, 1.25f}, {2, 0.75f}, {2.75f, 1.25f}}},
    {"Shuffle 3", {{0, 1.25f}, {1.25f, 0.75f}, {2, 1.25f}, {3.25f, 0.75f}}},
    {"Contratempo", {{0.5f, 0.5f}, {1.5f, 0.5f}, {2.5f, 0.5f}, {3.5f, 0.5f}}},
    {"Puxa e empurra", {{0, 0.75f}, {0.75f, 1}, {1.75f, 1.25f}, {3, 1}}},
    {"Puxa e arrasta", {{0, 1.25f}, {1.25f, 0.75f}, {2, 0.75f}, {2.75f, 1.25f}}},
    {"Cha-cha-chá", {{0, 1}, {1, 1}, {2, 0.5f}, {2.5f, 0.5f}, {3, 1}}},
    {"Quebrado 1", {{0, 0.5f}, {0.5f, 1.5f}, {2, 1}, {3, 1}}},
    {"Quebrado 2", {{0, 1.5f}, {1.5f, 1}, {2.5f, 0.75f}, {3.25f, 0.75f}}},
};
void useRhythm(Song& song, const std::vector<std::pair<float, float>>& hits, Maker& maker) {
    if (hits.empty()) return;
    const int each = static_cast<int>(hits.size()), count = static_cast<int>(song.blocks.size());
    if (each > 4 && count % each != 0) maker.setCount((count / each + 1) * each);
    for (int i = 0; i < static_cast<int>(song.blocks.size()); ++i) {
        const auto& hit = hits[static_cast<size_t>(i % each)];
        auto& b = song.blocks[static_cast<size_t>(i)];
        b.start = (static_cast<float>(i / each) * 4 + hit.first) * song.length;
        b.length = hit.second * song.length;
    }
}
const std::vector<Pattern>& patternsOf(Kind kind) {
    static const std::vector<Pattern> arp = {
        {"Subir 3", "012012012012012-"}, {"Subir 4", "0123012301230123"}, {"Descer 3", "210210210210210-"}, {"Descer 4", "3210321032103210"}, {"Descer devagar", "3-2-1-0-3-2-1-0-"}, {"Subir e descer", "0123432101234321"},
        {"Balanço 1", "0-2-0-2-0-2-0-2-"}, {"Balanço 2", "0201020102010201"}, {"Balanço 3", "0-2-1-2-0-2-1-2-"}, {"Balanço 4", "0213021302130213"}, {"Balanço 5", "2-0-3-0-2-0-1-0-"}, {"Balanço 6", "0314031403140314"},
        {"Repetir 1", "00112233001122--"}, {"Repetir 2", "000-111-222-111-"}, {"Repetir 3", "0011002200110033"}, {"Ritmo 1", "0--1--2-0--1--2-"}, {"Ritmo 2", "0-.1.2-.0-.1.3-."}, {"Ritmo 3", "0..12.0.1.2.31.."}, {"Ritmo 4", "0-1-.2.10-1-.3.2"},
        {"Síncope 1", ".0.1.2.1.0.1.2.1"}, {"Síncope 2", "0..1..2..1..0.2."}, {"Síncope 3", "0.12..1.0.12..3."}, {"Floreio 1", "01234---2---1---"}, {"Floreio 2", "0---1---23454321"}, {"Floreio 3", "0123----3210----"},
        {"Onda 1", "0-00.0-00-00.0-0"}, {"Onda 2", "02.02.02.02.02.."}, {"Onda 3", "3.33.33.2.22.22."}, {"Onda 4", "0.3.0.3.1.3.1.3."}, {"House 1", "..0...1...2...1."}, {"House 2", "0..2..1.0..2..3."}, {"House 3", "..01..12..23..12"}, {"House 4", "0.2.1..2.0.2.1.."},
        {"Lento", "0---1---2---1---"}, {"Evoluir 1", "0-1-2-3-4-3-2-1-"}, {"Evoluir 2", "0-0-1-0-2-1-3-2-"}};
    static const std::vector<Pattern> chop = {
        {"3 notas", "x-----x-----x---"}, {"6 notas 1", "x--o--x--o--x-o-"}, {"6 notas 2", "x-o-x---x-o-x---"}, {"6 notas 3", "x--x--x-x--x--x-"}, {"Trance 1", "x.ox.ox.x.ox.ox."}, {"Trance 2", "xoxoxoxoxoxoxoxo"},
        {"Golpe 1", "x..............."}, {"Golpe 2", "x.......x......."}, {"Golpe 3", "x.....x.....x..."}, {"Almofada 1", "x---------------"}, {"Almofada 2", "x-------x-------"}, {"Almofada 3", "x-----------x---"},
        {"Almofada 4", "x---x-------x---"}, {"Almofada 5", "x---------x-----"}, {"Almofada 6", "x-------x---x---"}, {"Dobro", "x-x-x-x-x-x-x-x-"}, {"Triplo", "x-ox-ox-ox-ox-o-"}, {"Quádruplo", "xooooooxooooooox"}};
    static const std::vector<Pattern> bass = {
        {"Reto 1", "0-0-0-0-0-0-0-0-"}, {"Reto 2", "0---0---0---0---"}, {"Reto 3", "0-------0-------"}, {"Synth pop 1", "0-2-0-2-0-2-0-2-"}, {"Synth pop 2", "0.00.00.0.00.00."}, {"Synth pop 3", "0-0-2-0-0-0-2-0-"}, {"Synth pop 4", "..0-..0-..0-..0-"},
        {"Disco", "0-2-0-2-1-2-1-2-"}, {"Acelerado", "..0...0...0...0."}, {"Passeio funk", "0..0.2.0..0.1.2."}, {"Balada moderna", "0-----------0---"}, {"Balada suave", "0-------1-------"}, {"Pop", "0-----0-0-----0-"}, {"Pop alegre", "0---1---0---2---"},
        {"Calmo", "0-----1-----0---"}, {"Funk 1", "0..20.0...1.0.2."}, {"Funk 2", "0.0...2.0.0..12."}, {"Pontuado 1", "0--0--0-0--0--0-"}, {"Pontuado 2", "0-----0-----0---"}, {"Pontuado 3", "0--1--2-0--1--2-"}, {"Andando 1", "0---1---2---3---"},
        {"Andando 2", "0-1-2-1-0-1-2-3-"}, {"Oitavas 1", "0-2-0-2-0-2-0-2-"}, {"Oitavas 2", "0.2..0.20.2..0.2"}, {"Trap 1", "0-------..0-..0-"}, {"Trap 2", "0-----0-....0-2-"}, {"Beliscado", "0..0..0...0..0.."}};
    static const std::vector<Pattern> human = {{"Leve", "h232415"}, {"Pesado", "h776635"}, {"Dinâmica", "h284575"}, {"Dedilhado rápido", "h124420"}, {"Dedilhado lento", "h239420"}, {"Espalhado", "h649820"}};
    switch (kind) {
        case Kind::Arp: return arp;
        case Kind::Chop: return chop;
        case Kind::Humanize: return human;
        case Kind::Bass: break;
    }
    return bass;
}
juce::String learn(const Block& block, const edit::Notes& notes, int channel, Kind kind, float phrase) {
    const auto keys = keysOf(block);
    const float cell = phrase / kCells;
    std::array<int, kCells> low{};
    std::array<bool, kCells> begins{}, sounds{};
    low.fill(999);
    for (const auto& n : notes) {
        const float at = n.start - block.start;
        if (n.channel != channel || at < -0.001f || at >= juce::jmin(phrase, block.length) - 0.001f) continue;
        const int from = juce::jlimit(0, kCells - 1, juce::roundToInt(at / cell)), to = juce::jlimit(from, kCells - 1, juce::roundToInt((at + n.length) / cell) - 1);
        begins[static_cast<size_t>(from)] = true;
        low[static_cast<size_t>(from)] = juce::jmin(low[static_cast<size_t>(from)], n.key);
        for (int i = from; i <= to; ++i) sounds[static_cast<size_t>(i)] = true;
    }
    if (std::none_of(begins.begin(), begins.end(), [](bool b) { return b; })) return {};
    juce::String out;
    for (size_t i = 0; i < begins.size(); ++i) {
        if (!begins[i]) {
            out << (sounds[i] ? "-" : ".");
            continue;
        }
        if (kind == Kind::Chop) {
            out << "x";
            continue;
        }
        if (kind == Kind::Bass) {
            const int up = low[i] - bassOf(block);
            out << (up == 0 ? "0" : up == 7 ? "1" : up % 12 == 0 ? "2" : "3");
            continue;
        }
        int tone = 0, away = 999; // a nota do acorde mais perto, contando oitavas acima
        for (int t = 0; t < 10 && !keys.empty(); ++t) {
            const int key = keys[static_cast<size_t>(t) % keys.size()] + 12 * (t / static_cast<int>(keys.size()));
            if (std::abs(key - low[i]) < away) away = std::abs(key - low[i]), tone = t;
        }
        out << tone;
    }
    return out;
}

// ---------------- mudar os blocos ----------------

void slide(Song& song, int index, float by) {
    auto& blocks = song.blocks;
    const auto at = static_cast<size_t>(index);
    float room = 0; // o que os de antes ocupam, encostados no começo
    for (size_t i = 0; i < at; ++i) room += blocks[i].length;
    blocks[at].start = juce::jmax(room, blocks[at].start + by);
    for (size_t i = at + 1; i < blocks.size(); ++i) blocks[i].start = juce::jmax(blocks[i].start, blocks[i - 1].end());
    for (size_t i = at; i > 0; --i) blocks[i - 1].start = juce::jmin(blocks[i - 1].start, blocks[i].start - blocks[i - 1].length);
}
void resize(Song& song, int index, float length, bool pullNext) {
    auto& blocks = song.blocks;
    const auto at = static_cast<size_t>(index);
    const float end = blocks[at].end();
    length = juce::jmax(0.5f, length);
    if (pullNext && at + 1 < blocks.size() && std::abs(blocks[at + 1].start - end) < 0.01f) {
        auto& next = blocks[at + 1];
        length = juce::jmin(length, blocks[at].length + next.length - 0.5f);
        next.length -= length - blocks[at].length;
        next.start = blocks[at].start + length;
    }
    blocks[at].length = length;
    for (size_t i = at + 1; i < blocks.size(); ++i) blocks[i].start = juce::jmax(blocks[i].start, blocks[i - 1].end());
}
void swap(Song& song, int a, int b) {
    if (!juce::isPositiveAndBelow(a, static_cast<int>(song.blocks.size())) || !juce::isPositiveAndBelow(b, static_cast<int>(song.blocks.size()))) return;
    auto &x = song.blocks[static_cast<size_t>(a)], &y = song.blocks[static_cast<size_t>(b)];
    std::swap(x, y);
    std::swap(x.start, y.start);
    std::swap(x.length, y.length);
}
void erase(Song& song, int index) {
    if (song.blocks.size() < 2 || !juce::isPositiveAndBelow(index, static_cast<int>(song.blocks.size()))) return;
    const float length = song.blocks[static_cast<size_t>(index)].length;
    song.blocks.erase(song.blocks.begin() + index);
    for (size_t i = static_cast<size_t>(index); i < song.blocks.size(); ++i) song.blocks[i].start -= length;
}
} // namespace progression
