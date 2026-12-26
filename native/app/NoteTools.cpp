#include "NoteTools.hpp"
#include <algorithm>
#include <cmath>

namespace tools {
namespace {

constexpr float kHair = 0.002f; // o que não conta como diferença de tempo

/** Tira da lista as notas em que a ferramenta trabalha. */
Notes take(Notes& notes, const Selection& target) {
    auto out = edit::copy(notes, target);
    edit::erase(notes, target);
    return out;
}

/** Devolve o resultado para a lista. Só ficam escolhidas se já havia escolha antes. */
Selection give(Notes& notes, const Notes& made, bool choose) {
    Selection chosen;
    for (const auto& n : made) {
        if (notes.size() >= kMaxNotes) break;
        if (n.start < 0 || n.start > kMaxSteps - 0.25f) continue;
        if (choose) chosen.push_back(notes.size());
        notes.push_back(n);
    }
    return chosen;
}

float endOf(const zest::Note& n) { return n.start + n.length; }

/** Os começos diferentes, em ordem. */
std::vector<float> startsOf(const Notes& notes) {
    std::vector<float> list;
    for (const auto& n : notes) list.push_back(n.start);
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end(), [](float a, float b) { return std::abs(a - b) < kHair; }), list.end());
    return list;
}

/** Corta o que ainda soa quando outra nota entra: cada entrada vira um acorde. */
Notes chopped(Notes mine) {
    for (const float at : startsOf(mine)) {
        const size_t count = mine.size();
        for (size_t i = 0; i < count && mine.size() < kMaxNotes; ++i) {
            if (mine[i].start > at - kHair || endOf(mine[i]) < at + kHair) continue;
            auto rest = mine[i];
            rest.start = at;
            rest.length = endOf(mine[i]) - at;
            mine[i].length = at - mine[i].start;
            mine.push_back(rest);
        }
    }
    return mine;
}

/** Mistura os níveis da nota com os do modelo. Uma nota comum no modelo não muda nada. */
void mix(zest::Note& note, const zest::Note& model, const Levels& amount) {
    for (int i = 0; i < kLevels; ++i) {
        const float k = amount[static_cast<size_t>(i)];
        if (k <= 0) continue;
        if (i == Velocity) note.velocity = juce::jlimit(0.0f, 1.0f, note.velocity * (1 + k * (model.velocity / kUsual - 1)));
        else setLevel(note, i, levelOf(note, i) + k * (levelOf(model, i) - usualLevel(i)));
    }
}

/** Sempre o mesmo sorteio para a mesma semente e a mesma vez. */
float dice(int seed, int turn) {
    auto x = static_cast<juce::uint32>(seed) * 2654435761u + static_cast<juce::uint32>(turn) * 1597334677u + 12345u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    x *= 3266489917u;
    x ^= x >> 16;
    return static_cast<float>(x >> 8) / 16777216.0f;
}

int wrapped(int value, int size) { return size > 0 ? ((value % size) + size) % size : 0; }

bool belongs(int key, int root, int scale) {
    const auto& c = zest::kArpChords[scale];
    for (int i = 0; i < c.size; ++i)
        if (wrapped(key - root - c.notes[i], 12) == 0) return true;
    return false;
}

// ---------------- modelos prontos ----------------

zest::Note noteAt(float start, float length, int key = 60, float velocity = kUsual, int colour = Slices) {
    zest::Note n{start, length, 0, key, velocity};
    n.colour = colour;
    return n;
}

/**
 * Um desenho escrito por extenso. Cada palavra dura `unit` passos: um número é a altura (0 é o C5; 0+1+2 toca as três
 * juntas), "." é silêncio e "_" segura a anterior. "!" no fim deixa mais forte e "?" mais fraco.
 */
Motif compose(const char* name, float unit, const char* text) {
    Motif m;
    m.name = juce::String::fromUTF8(name);
    float at = 0;
    size_t last = 0; // onde começam as notas da última palavra tocada
    for (const auto& word : juce::StringArray::fromTokens(text, " ", {})) {
        if (word == "_") {
            for (size_t i = last; i < m.notes.size(); ++i) m.notes[i].length += unit;
        } else if (word != ".") {
            last = m.notes.size();
            const float force = word.endsWithChar('!') ? 1.0f : word.endsWithChar('?') ? 0.5f : kUsual;
            for (const auto& part : juce::StringArray::fromTokens(word.trimCharactersAtEnd("!?"), "+", {}))
                m.notes.push_back(noteAt(at, unit, 60 + part.getIntValue(), force));
        }
        at += unit;
    }
    m.notes.push_back(noteAt(0, at, 59, kUsual, Size)); // até onde ele vai
    return m;
}

/** Um ritmo: onde caem as batidas de um compasso de 16 passos e a força de cada uma. */
Motif groove(const char* name, std::initializer_list<float> starts, std::initializer_list<float> forces = {}) {
    Motif m;
    m.name = juce::String::fromUTF8(name);
    auto force = forces.begin();
    for (auto s = starts.begin(); s != starts.end(); ++s) {
        const float next = s + 1 != starts.end() ? *(s + 1) : 16 + *starts.begin();
        m.notes.push_back(noteAt(*s, juce::jmax(kTick, next - *s), 60, force != forces.end() ? *force++ : kUsual));
    }
    return m;
}

/** O segundo de cada par de batidas atrasa: `late` 0,5 é reto e 0,667 é tercina. */
Motif swing(const char* name, float unit, float late) {
    Motif m;
    m.name = juce::String::fromUTF8(name);
    const float pair = unit * 2;
    for (float at = 0; at < 16; at += pair) {
        m.notes.push_back(noteAt(at, pair * late));
        m.notes.push_back(noteAt(at + pair * late, pair * (1 - late)));
    }
    return m;
}

} // namespace

// ---------------- níveis ----------------

float levelOf(const zest::Note& n, int which) {
    switch (which) {
        case Pan: return (n.pan + 1) / 2;
        case Velocity: return n.velocity;
        case Release: return n.release;
        case ModX: return (n.modX + 1) / 2;
        case ModY: return (n.modY + 1) / 2;
        default: return (n.fine / zest::kMostFine + 1) / 2;
    }
}

void setLevel(zest::Note& n, int which, float value) {
    const float v = juce::jlimit(0.0f, 1.0f, value), both = v * 2 - 1;
    switch (which) {
        case Pan: n.pan = both; break;
        case Velocity: n.velocity = v; break;
        case Release: n.release = v; break;
        case ModX: n.modX = both; break;
        case ModY: n.modY = both; break;
        default: n.fine = both * zest::kMostFine; break;
    }
}

float usualLevel(int which) { return which == Velocity ? kUsual : 0.5f; }

Selection targets(const Notes& notes, const Selection& chosen, int channel) {
    return chosen.empty() ? edit::allOf(notes, channel) : chosen;
}

int freeGroup(const Notes& notes) {
    int most = 0;
    for (const auto& n : notes) most = juce::jmax(most, n.group);
    return most + 1;
}

float bend(float x, float amount) {
    const float k = std::abs(amount);
    if (k < 0.001f) return x;
    if (amount > 0) return (1 - std::exp(-k * x)) / (1 - std::exp(-k));
    return (std::exp(k * x) - 1) / (std::exp(k) - 1);
}

// ---------------- modelos ----------------

float Motif::length() const {
    float end = 0;
    for (const auto& n : notes) {
        if (n.colour == Size) return juce::jmax(kTick, endOf(n));
        end = juce::jmax(end, endOf(n));
    }
    return juce::jmax(16.0f, std::ceil(end / 16 - 0.001f) * 16);
}

const std::vector<Motif>& grooves() {
    static const std::vector<Motif> list = [] {
        std::vector<Motif> l{{juce::String::fromUTF8("Padrão"), {}}};
        l.push_back(swing("1/8 reto", 2, 0.5f));
        l.push_back(swing("1/16 reto", 1, 0.5f));
        l.push_back(groove("1/8 em tercinas", {0, 4 / 3.0f, 8 / 3.0f, 4, 16 / 3.0f, 20 / 3.0f, 8, 28 / 3.0f, 32 / 3.0f, 12, 40 / 3.0f, 44 / 3.0f}));
        l.push_back(swing("Swing de 1/16, leve", 1, 0.54f));
        l.push_back(swing("Swing de 1/16, médio", 1, 0.58f));
        l.push_back(swing("Swing de 1/16, forte", 1, 0.64f));
        l.push_back(swing("Swing de 1/8, leve", 2, 0.56f));
        l.push_back(swing("Swing de 1/8, forte", 2, 0.66f));
        l.push_back(groove("Caixa atrasada", {0, 1, 2, 3, 4.12f, 5, 6, 7, 8, 9, 10, 11, 12.12f, 13, 14, 15}));
        l.push_back(groove("Tudo um pouco adiantado", {0, 0.92f, 1.94f, 2.92f, 3.96f, 4.92f, 5.94f, 6.92f, 7.96f, 8.92f, 9.94f, 10.92f, 11.96f, 12.92f, 13.94f, 14.92f}));
        l.push_back(groove("Samba", {0, 1.1f, 2.05f, 2.92f, 4, 5.1f, 6.05f, 6.92f, 8, 9.1f, 10.05f, 10.92f, 12, 13.1f, 14.05f, 14.92f},
                           {0.95f, 0.5f, 0.55f, 0.85f, 0.9f, 0.5f, 0.55f, 0.85f, 0.95f, 0.5f, 0.55f, 0.85f, 0.9f, 0.5f, 0.55f, 0.85f}));
        l.push_back(groove("Bossa nova", {0, 3, 6, 10, 12}, {0.9f, 0.75f, 0.8f, 0.85f, 0.7f}));
        l.push_back(groove("Baião", {0, 3, 4, 6, 8, 11, 12, 14}, {0.95f, 0.85f, 0.55f, 0.8f, 0.95f, 0.85f, 0.55f, 0.8f}));
        return l;
    }();
    return list;
}

const std::vector<Motif>& cuts() {
    static const std::vector<Motif> list = [] {
        std::vector<Motif> l;
        l.push_back(compose("Padrão", 1, "0"));
        l.push_back(compose("De 1/4 em 1/4", 4, "0"));
        l.push_back(compose("De 1/8 em 1/8", 2, "0"));
        l.push_back(compose("De 1/32 em 1/32", 0.5f, "0"));
        l.push_back(compose("Tercinas", 4 / 3.0f, "0"));
        l.push_back(compose("Portão de 1/8", 1, "0 ."));
        l.push_back(compose("Portão de 1/16", 0.5f, "0 ."));
        l.push_back(compose("Portão fora do tempo", 1, ". . 0 _"));
        l.push_back(compose("Portão com acentos", 1, "0! . 0? 0 . 0? 0 0? 0! . 0? 0 . 0 0? 0"));
        l.push_back(compose("Galope", 1, "0! _ 0 0"));
        l.push_back(compose("Galope ao contrário", 1, "0! 0 0 _"));
        l.push_back(compose("Três, três e dois", 1, "0! _ _ 0 _ _ 0 _"));
        l.push_back(compose("Sincopado", 1, "0! _ _ 0 . 0 _ . 0! . 0 _ _ 0 . 0"));
        l.push_back(compose("Rufo no fim", 0.5f, "0! _ _ _ 0 _ _ _ 0 _ _ _ 0 _ 0 _ 0! _ _ _ 0 _ _ _ 0 _ 0 _ 0 0 0 0!"));
        return l;
    }();
    return list;
}

const std::vector<Motif>& arps() {
    static const std::vector<Motif> list = [] {
        std::vector<Motif> l;
        l.push_back(compose("Padrão", 1, "0 1 2"));
        l.push_back(compose("Subindo", 1, "0 1 2 3"));
        l.push_back(compose("Descendo", 1, "3 2 1 0"));
        l.push_back(compose("Sobe e desce", 1, "0 1 2 3 2 1"));
        l.push_back(compose("Subindo em 1/8", 2, "0 1 2 3"));
        l.push_back(compose("Subindo em 1/32", 0.5f, "0 1 2 3"));
        l.push_back(compose("Baixo de Alberti", 2, "0 2 1 2"));
        l.push_back(compose("Aos pulos", 1, "0 2 1 3"));
        l.push_back(compose("Baixo e acorde", 2, "0! 1+2+3 0 1+2+3"));
        l.push_back(compose("Acorde fora do tempo", 1, ". . 0+1+2+3 ."));
        l.push_back(compose("Três, três e dois", 1, "0! 1 2 0! 1 2 0! 1"));
        l.push_back(compose("Trance", 1, "0! 0? 2 1? 0! 0? 3 1? 0! 2? 1 0? 3! 2? 1 2?"));
        l.push_back(compose("Balada", 2, "0! 1 2 3 2 1 2 1"));
        l.push_back(compose("Violão dedilhado", 1, "0! . 2 1 3 . 2 1 0! . 2 1 3 . 2 1"));
        l.push_back(compose("Rasgueado", 0.5f, "0 1 2 3 . . . . 3! 2 1 0 . . 0+1+2+3! ."));
        return l;
    }();
    return list;
}

const std::vector<Motif>& paths() {
    static const std::vector<Motif> list = [] {
        std::vector<Motif> l;
        l.push_back(compose("Padrão", 16, "0 -3 -7 -5"));
        l.push_back(compose("Uma nota só", 16, "0"));
        l.push_back(compose("Duas notas", 16, "0 -2"));
        l.push_back(compose("Pop", 16, "0 -5 -3 -7"));
        l.push_back(compose("Balada", 16, "-3 -7 0 -5"));
        l.push_back(compose("Menor", 16, "0 -4 3 -2"));
        l.push_back(compose("Andaluza", 16, "0 -2 -4 -5"));
        l.push_back(compose("Épica", 16, "0 0 -4 -2"));
        l.push_back(compose("Suspense", 16, "0 1 0 -1"));
        l.push_back(compose("Cânone", 8, "0 -5 -3 -8 -7 -12 -7 -5"));
        l.push_back(compose("Bossa", 16, "2 -5 0 -3"));
        l.push_back(compose("Blues de 12 compassos", 16, "0 0 0 0 5 5 0 0 7 5 0 7"));
        l.push_back(compose("Subindo a escala", 8, "0 2 4 5 7 5 4 2"));
        l.push_back(compose("Pergunta e resposta", 4, "0 _ 3 5 7 _ _ . 5 _ 3 -2 0 _ _ ."));
        l.push_back(compose("Linha de baixo", 2, "0 0 3 0 5 3 0 -2 0 0 3 0 7 5 3 -2"));
        l.push_back(compose("Baixo que caminha", 4, "0 4 7 9 -7 -3 0 2 -5 -1 2 5 0 7 4 -5"));
        l.push_back(compose("Pentatônica", 4, "0 3 5 7 10 7 5 3"));
        l.push_back(compose("Quebrada", 2, "0 _ _ 0 _ _ 3 _ -2 _ _ -2 _ _ -5 _"));
        return l;
    }();
    return list;
}

const std::vector<Motif>& stacks() {
    static const std::vector<Motif> list = [] {
        std::vector<Motif> l;
        l.push_back(compose("Padrão", 16, "0"));
        l.push_back(compose("Mais uma oitava", 16, "0+12"));
        l.push_back(compose("Com a quinta", 16, "0+7"));
        l.push_back(compose("Quinta e oitava", 16, "0+7+12"));
        l.push_back(compose("Maior", 16, "0+4+7"));
        l.push_back(compose("Menor", 16, "0+3+7"));
        l.push_back(compose("Maior com sétima", 16, "0+4+7+11"));
        l.push_back(compose("Menor com sétima", 16, "0+3+7+10"));
        l.push_back(compose("Aberto", 16, "0+7+16"));
        l.push_back(compose("Suspenso que resolve", 8, "0+5+7 0+4+7"));
        l.push_back(compose("Maior, menor, maior, maior", 16, "0+4+7 0+3+7 0+4+7 0+4+7"));
        l.push_back(compose("Maior, maior, menor, maior", 16, "0+4+7 0+4+7 0+3+7 0+4+7"));
        l.push_back(compose("Menor, maior, maior, maior", 16, "0+3+7 0+4+7 0+4+7 0+4+7"));
        l.push_back(compose("Baixo e acorde", 4, "0! 12+16+19 7 12+16+19"));
        l.push_back(compose("Duas vozes", 8, "0+7 0+9 0+7 0+5"));
        return l;
    }();
    return list;
}

Selection seedling(Notes& notes, const Place& place, float from, float length) {
    auto n = noteAt(from, length, 48);
    n.channel = place.channel;
    notes.push_back(n);
    return {notes.size() - 1};
}

// ---------------- articular ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Articulate& how) {
    const auto target = targets(notes, chosen, place.channel);
    auto mine = take(notes, target);
    if (how.chop) mine = chopped(mine);
    auto counted = mine; // quem conta como "a próxima"
    if (!how.alone)
        for (const auto& n : notes)
            if (n.channel == place.channel) counted.push_back(n);
    const auto starts = startsOf(counted);
    int turn = 0;
    for (auto& n : mine) {
        const auto next = std::upper_bound(starts.begin(), starts.end(), n.start + kHair);
        const float bar = juce::jmax(1.0f, place.bar);
        const float limit = next != starts.end() ? *next : juce::jmax(endOf(n), (std::floor(n.start / bar + 0.001f) + 1) * bar);
        const float whole = how.lengths ? n.length : limit - n.start;
        float length = whole * how.multiply * (1 - how.variation * dice(how.seed, turn++));
        if (how.gap > 0) length = juce::jmin(length, limit - how.gap - n.start);
        n.length = juce::jlimit(kTick, kMaxSteps, length);
    }
    return give(notes, mine, !chosen.empty());
}

// ---------------- quantizar ----------------

namespace {
struct Grid {
    std::vector<float> at; // dentro de uma volta
    float cycle = 1;

    /** A linha mais perto de `t`; `which` é a posição dela em `at`. */
    float nearest(float t, int& which) const {
        const float base = std::floor(t / cycle) * cycle;
        float best = 1.0e9f;
        for (int turn = -1; turn <= 1; ++turn)
            for (size_t i = 0; i < at.size(); ++i) {
                const float line = base + static_cast<float>(turn) * cycle + at[i];
                if (line > -kHair && std::abs(line - t) < std::abs(best - t) - 0.0001f) best = line, which = static_cast<int>(i);
            }
        return best;
    }
};
Grid startLines(const Quantize& how, float snap) {
    Grid g;
    if (how.groove.notes.empty()) {
        g.at = {0};
        g.cycle = snap;
        return g;
    }
    g.cycle = how.groove.length();
    for (const auto& n : how.groove.notes) g.at.push_back(n.start);
    return g;
}
} // namespace

std::vector<float> lines(const Quantize& how, const Place& place, float from, float to) {
    std::vector<float> list;
    const auto g = startLines(how, place.snap);
    if (g.cycle < kTick || to <= from) return list;
    for (float base = std::floor(from / g.cycle) * g.cycle; base < to && list.size() < 4096; base += g.cycle)
        for (size_t i = 0; i < g.at.size(); ++i)
            if ((how.groove.notes.empty() || how.groove.notes[i].colour != Size) && base + g.at[i] >= from && base + g.at[i] <= to) list.push_back(base + g.at[i]);
    return list;
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Quantize& how) {
    auto groove = how.groove;
    const float cycle = groove.notes.empty() ? place.snap : groove.length();
    if (cycle < kTick) return chosen; // sem grade não há para onde levar
    groove.notes.erase(std::remove_if(groove.notes.begin(), groove.notes.end(), [](const zest::Note& n) { return n.colour == Size; }), groove.notes.end());
    Quantize plain = how;
    plain.groove = groove;
    Grid begins = startLines(plain, place.snap), ends = begins;
    begins.cycle = ends.cycle = cycle;
    if (!groove.notes.empty()) {
        ends.at.clear();
        for (const auto& n : groove.notes) ends.at.push_back(endOf(n));
    }
    Selection gone;
    for (const size_t i : targets(notes, chosen, place.channel)) {
        auto& n = notes[i];
        const float end = endOf(n);
        int which = 0;
        const float line = begins.nearest(n.start, which);
        const bool pulled = std::abs(line - n.start) <= how.reach + 0.0001f;
        if (pulled) n.start += (line - n.start) * how.start;
        const auto* model = groove.notes.empty() ? nullptr : &groove.notes[static_cast<size_t>(which)];
        if (how.ends == Quantize::LeaveEnd) {
            n.length = juce::jmax(kTick, end - n.start);
        } else if (how.ends == Quantize::ToLength) {
            const float wanted = model != nullptr ? model->length : juce::jmax(1.0f, std::round(n.length / place.snap)) * place.snap;
            if (std::abs(wanted - n.length) <= how.reach + 0.0001f) n.length += (wanted - n.length) * how.length;
        } else if (how.ends == Quantize::ToEnd) {
            int other = 0;
            float wanted = ends.nearest(end, other);
            if (wanted < n.start + kTick) wanted = ends.nearest(n.start + cycle / static_cast<float>(ends.at.size()), other);
            const float to = std::abs(wanted - end) <= how.reach + 0.0001f ? end + (wanted - end) * how.length : end;
            n.length = juce::jmax(kTick, to - n.start);
        }
        if (model != nullptr && pulled) {
            if (model->velocity <= 0) gone.push_back(i); // no modelo, força zero apaga a nota
            else mix(n, *model, how.levels);
        }
    }
    if (gone.empty()) return chosen;
    Selection left;
    for (const size_t i : chosen)
        if (std::find(gone.begin(), gone.end(), i) == gone.end())
            left.push_back(i - static_cast<size_t>(std::count_if(gone.begin(), gone.end(), [i](size_t g) { return g < i; })));
    edit::erase(notes, gone);
    return left;
}

// ---------------- picar e arpejar ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Chop& how) {
    const float cycle = how.pattern.length() * how.time;
    if (cycle < kTick || how.pattern.notes.empty()) return chosen;
    int nextGroup = freeGroup(notes);
    const auto mine = take(notes, targets(notes, chosen, place.channel));
    Notes made;
    for (const auto& n : mine) {
        const float origin = how.absolute ? 0.0f : n.start, end = endOf(n);
        const int group = how.group ? nextGroup++ : 0;
        const auto put = [&](const zest::Note& model, float from, float to) {
            if (to - from < kTick * 0.5f || made.size() + notes.size() >= kMaxNotes) return;
            auto piece = n;
            piece.start = from;
            piece.length = to - from;
            piece.key = juce::jlimit(0, edit::kKeys - 1, n.key + model.key - 60);
            piece.porta = n.porta && from < n.start + kHair;
            if (how.group) piece.group = group;
            mix(piece, model, how.levels);
            made.push_back(piece);
        };
        for (const auto& model : how.pattern.notes)
            if (model.colour == Whole) put(model, n.start, end);
        for (float base = origin + std::floor((n.start - origin) / cycle + 0.0001f) * cycle; base < end - kHair; base += cycle)
            for (const auto& model : how.pattern.notes)
                if (model.colour != Whole && model.colour != Size)
                    put(model, juce::jmax(n.start, base + model.start * how.time), juce::jmin(end, base + endOf(model) * how.time));
    }
    return give(notes, made, !chosen.empty());
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Arpeggiate& how) {
    const float cycle = how.pattern.length() * how.time;
    if (cycle < kTick || how.pattern.notes.empty()) return chosen;
    const int firstGroup = freeGroup(notes);
    auto mine = take(notes, targets(notes, chosen, place.channel));
    std::stable_sort(mine.begin(), mine.end(), [](const zest::Note& a, const zest::Note& b) { return a.key != b.key ? a.key < b.key : a.start < b.start; });
    if (mine.empty()) return {};
    // os trechos em que o modelo recomeça
    std::vector<float> edges;
    float first = 1.0e9f, last = 0;
    for (const auto& n : mine) first = juce::jmin(first, n.start), last = juce::jmax(last, endOf(n));
    if (how.sync == Arpeggiate::Time) {
        edges = {std::floor(first / place.bar + 0.001f) * place.bar};
    } else {
        for (const auto& n : mine) edges.push_back(n.start), edges.push_back(endOf(n));
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end(), [](float a, float b) { return std::abs(a - b) < kHair; }), edges.end());
        const auto crossed = [&](float t) {
            return std::any_of(mine.begin(), mine.end(), [t](const zest::Note& n) { return n.start < t - kHair && endOf(n) > t + kHair; });
        };
        const auto released = [&](float t) {
            return std::any_of(mine.begin(), mine.end(), [t](const zest::Note& n) { return std::abs(endOf(n) - t) < kHair; });
        };
        edges.erase(std::remove_if(edges.begin(), edges.end(), [&](float t) { return crossed(t) && (how.sync == Arpeggiate::Block || !released(t)); }), edges.end());
        if (edges.empty() || edges.front() > first + kHair) edges.insert(edges.begin(), first);
        while (!edges.empty() && edges.back() > last - kHair) edges.pop_back();
    }
    Notes made;
    const int range = juce::jlimit(1, 6, how.range);
    const auto octaveOf = [&](int turn) {
        if (how.rangeWay == Arpeggiate::Flip) return range - 1 - turn % range;
        if (how.rangeWay == Arpeggiate::Alternate) return turn % (range * 2) < range ? turn % (range * 2) : range * 2 - 1 - turn % (range * 2);
        return turn % range;
    };
    for (size_t e = 0; e < edges.size(); ++e) {
        const float from = edges[e], to = e + 1 < edges.size() ? edges[e + 1] : last;
        int turn = 0;
        for (float base = from; base < to - kHair && made.size() + notes.size() < kMaxNotes; base += cycle, ++turn) {
            const bool flipped = how.way == Arpeggiate::Flip || (how.way == Arpeggiate::Alternate && turn % 2 == 1);
            for (const auto& model : how.pattern.notes) {
                if (model.colour == Size || model.colour == Whole) continue;
                float start = juce::jmax(from, base + model.start * how.time), end = juce::jmin(to, base + endOf(model) * how.time);
                if (start >= to - kHair) continue;
                std::vector<size_t> chord;
                const auto gather = [&](float t) {
                    for (size_t i = 0; i < mine.size(); ++i)
                        if (mine[i].start < t + kHair && endOf(mine[i]) > t + kHair) chord.push_back(i);
                };
                gather(start);
                if (chord.empty()) { // a primeira que entra no meio
                    float next = end;
                    for (const auto& n : mine)
                        if (n.start > start) next = juce::jmin(next, n.start);
                    if (next >= end - kHair) continue;
                    start = next;
                    gather(start);
                }
                const int size = static_cast<int>(chord.size());
                int index = wrapped(model.key - 60, size);
                if (flipped) index = size - 1 - index;
                const size_t source = chord[static_cast<size_t>(index)];
                auto n = mine[source];
                n.porta = n.porta && start < n.start + kHair;
                end = juce::jmin(end, endOf(n));
                n.start = start;
                n.length = juce::jmax(kTick, (end - start) * how.gate);
                if (model.colour != Fixed) n.key += 12 * octaveOf(turn);
                n.key = juce::jlimit(0, edit::kKeys - 1, n.key);
                if (how.group) n.group = firstGroup + static_cast<int>(source);
                mix(n, model, how.levels);
                made.push_back(n);
            }
        }
        for (const auto& model : how.pattern.notes) { // as que ficam inteiras
            if (model.colour != Whole) continue;
            std::vector<size_t> chord;
            for (size_t i = 0; i < mine.size(); ++i)
                if (mine[i].start < from + kHair && endOf(mine[i]) > from + kHair) chord.push_back(i);
            if (!chord.empty()) made.push_back(mine[chord[static_cast<size_t>(wrapped(model.key - 60, static_cast<int>(chord.size())))]]);
        }
    }
    return give(notes, made, !chosen.empty());
}

// ---------------- dedilhar e flam ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Strum& how) {
    auto mine = take(notes, targets(notes, chosen, place.channel));
    if (how.chop) mine = chopped(mine);
    std::stable_sort(mine.begin(), mine.end(), [](const zest::Note& a, const zest::Note& b) {
        return std::abs(a.start - b.start) > kHair ? a.start < b.start : a.key < b.key;
    });
    // quanto a nota `k` do acorde anda, em intervalos que crescem ou encolhem
    const auto walk = [](int k, float tension) {
        float sum = 0;
        for (int i = 0; i < k; ++i) sum += std::exp2(tension * static_cast<float>(i));
        return sum;
    };
    int turn = 0;
    for (size_t a = 0; a < mine.size();) {
        size_t b = a;
        while (b < mine.size() && std::abs(mine[b].start - mine[a].start) <= kHair) ++b;
        const int size = static_cast<int>(b - a);
        if (size > 1) {
            const bool down = (how.time < 0) != (how.alternate && turn++ % 2 == 1);
            const float time = std::abs(how.time), late = how.ahead ? time * walk(size - 1, how.timeBend) : 0;
            for (int k = 0; k < size; ++k) {
                auto& n = mine[down ? b - 1 - static_cast<size_t>(k) : a + static_cast<size_t>(k)];
                float end = endOf(n);
                if (how.start) {
                    const float before = n.start;
                    n.start = juce::jmax(0.0f, n.start + time * walk(k, how.timeBend) - late);
                    if (!how.keepEnd) end = n.start + (end - before);
                    const int place2 = how.velocity >= 0 ? k : size - 1 - k;
                    n.velocity = juce::jlimit(0.02f, 1.0f, n.velocity - 0.24f * std::abs(how.velocity) * walk(place2, how.velocityBend));
                }
                if (how.end) end += (how.endTime < 0 ? -1.0f : 1.0f) * std::abs(how.endTime) * walk(k, how.endBend);
                n.length = juce::jmax(kTick, end - n.start);
            }
        }
        a = b;
    }
    return give(notes, mine, !chosen.empty());
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Flam& how) {
    const float most = how.absolute ? 0.1f * place.tempo / 15 : 1.0f, time = std::abs(how.time) * most;
    if (time < kTick * 0.25f) return chosen;
    int nextGroup = freeGroup(notes);
    const auto mine = take(notes, targets(notes, chosen, place.channel));
    Notes made;
    for (auto n : mine) {
        auto quick = n;
        quick.velocity = juce::jlimit(0.0f, 1.0f, n.velocity * how.velocity);
        quick.porta = false;
        bool fits = true;
        if (how.time < 0) { // a curta vem primeiro
            quick.length = time;
            if (how.before) quick.start -= time, fits = quick.start > -kHair;
            else n.start += time;
        } else if (how.before) {
            fits = n.start - time > -kHair;
            if (fits) n.start -= time;
        } else {
            quick.start += time;
        }
        if (fits && how.group) {
            if (n.group == 0) n.group = nextGroup++;
            quick.group = n.group;
        }
        quick.start = juce::jmax(0.0f, quick.start);
        if (fits) made.push_back(quick);
        made.push_back(n);
    }
    return give(notes, made, !chosen.empty());
}

// ---------------- garra ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Claw& how) {
    auto mine = take(notes, targets(notes, chosen, place.channel));
    if (mine.empty() || how.period < kTick) return give(notes, mine, !chosen.empty());
    float first = 1.0e9f;
    for (const auto& n : mine) first = juce::jmin(first, n.start);
    const float period = how.period, origin = std::floor(first / period + 0.001f) * period;
    const float slice = how.of > 0 ? period / static_cast<float>(how.of) : 0, kept = period - slice;
    const float cut = slice * static_cast<float>(juce::jmax(1, how.trash) - 1), scale = how.stretch && kept > 0 ? period / kept : 1;
    const auto map = [&](float t) {
        // tira a fatia de cada período...
        const float x = t - origin, turn = std::floor(x / period + 0.00001f), inside = juce::jmax(0.0f, x - turn * period);
        const float y = (turn * kept + (inside <= cut ? inside : inside < cut + slice ? cut : inside - slice)) * scale;
        // ...e curva o tempo dentro dele
        const float lap = std::floor(y / period + 0.00001f), u = juce::jlimit(0.0f, 1.0f, y / period - lap);
        return origin + (lap + bend(u, how.bend * 4)) * period;
    };
    Notes made;
    for (auto n : mine) {
        const float start = map(n.start), end = map(endOf(n)), before = n.length;
        n.start = start;
        n.length = end - start;
        if (n.length < kTick * 0.5f || (how.clean && n.length < 4 * kTick - 0.0001f && n.length < before - kHair)) continue;
        made.push_back(n);
    }
    return give(notes, made, !chosen.empty());
}

// ---------------- limitar e virar ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Limit& how) {
    const int low = juce::jmin(how.low, how.high), high = juce::jmax(how.low, how.high);
    int turn = 0;
    auto order = targets(notes, chosen, place.channel);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return notes[a].start < notes[b].start; });
    for (const size_t i : order) {
        int key = notes[i].key;
        if (how.scale != kNoScale && !belongs(key, how.root, how.scale)) {
            const int way = how.snap == Limit::Above ? 1 : how.snap == Limit::Under ? -1 : turn++ % 2 == 0 ? 1 : -1;
            for (int tries = 0; tries < 12 && !belongs(key, how.root, how.scale); ++tries) key += way;
        }
        if (key < low) {
            while (key < low) key += 12;
            if (key > high) key = how.wrap ? low : high;
        } else if (key > high) {
            while (key > high) key -= 12;
            if (key < low) key = how.wrap ? high : low;
        }
        notes[i].key = juce::jlimit(0, edit::kKeys - 1, key + how.transpose);
    }
    return chosen;
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Flip& how) {
    const auto target = targets(notes, chosen, place.channel);
    if (target.empty()) return chosen;
    float first = 1.0e9f, lastStart = 0, end = 0;
    int low = 127, high = 0;
    for (const size_t i : target) {
        const auto& n = notes[i];
        first = juce::jmin(first, n.start);
        lastStart = juce::jmax(lastStart, n.start);
        end = juce::jmax(end, endOf(n));
        low = juce::jmin(low, n.key);
        high = juce::jmax(high, n.key);
    }
    for (const size_t i : target) {
        auto& n = notes[i];
        if (how.time) n.start = how.keepStarts ? first + lastStart - n.start : first + end - endOf(n);
        if (how.keys) n.key = low + high - n.key;
    }
    return chosen;
}

// ---------------- níveis ----------------

float scaled(float value, const Scale& how) {
    return juce::jlimit(0.0f, 1.0f, how.centre + (bend(value, how.bend * 6.6f) - how.centre) * how.multiply + how.offset);
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Scale& how) {
    for (const size_t i : targets(notes, chosen, place.channel)) setLevel(notes[i], how.level, scaled(levelOf(notes[i], how.level), how));
    return chosen;
}

float waveAt(const Lfo& how, float at, float length) {
    const float x = length > 0 ? juce::jlimit(0.0f, 1.0f, at / length) : 0;
    const float begin = 1 / juce::jmax(0.05f, how.speed), finish = how.end ? 1 / juce::jmax(0.05f, how.endSpeed) : begin;
    // quantas voltas já foram: a área debaixo da velocidade
    float turns = at * begin;
    if (how.end && std::abs(finish - begin) > 1.0e-6f) {
        const float ratio = finish / begin;
        turns = how.smooth ? length * begin * (std::pow(ratio, x) - 1) / std::log(ratio) : at * (begin + (finish - begin) * x / 2);
    }
    const float phase = turns + how.phase, u = phase - std::floor(phase);
    float shape = std::sin(u * juce::MathConstants<float>::twoPi);
    if (how.shape == Lfo::Triangle) shape = u < 0.25f ? u * 4 : u < 0.75f ? 2 - u * 4 : u * 4 - 4;
    if (how.shape == Lfo::Square) shape = u < 0.5f ? 1.0f : -1.0f;
    const float value = how.end ? how.value + (how.endValue - how.value) * x : how.value;
    const float range = how.end ? how.range + (how.endRange - how.range) * x : how.range;
    return juce::jlimit(0.0f, 1.0f, value + range * shape);
}

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Lfo& how) {
    const float from = place.chosen() ? place.from : 0, to = place.chosen() ? place.to : place.bar;
    for (const size_t i : targets(notes, chosen, place.channel))
        if (notes[i].start > from - kHair && notes[i].start < to - kHair) setLevel(notes[i], how.level, waveAt(how, notes[i].start - from, to - from));
    return chosen;
}

// ---------------- sortear ----------------

Selection run(Notes& notes, const Selection& chosen, const Place& place, const Randomize& how) {
    auto touched = chosen;
    if (how.pattern) {
        const float from = place.chosen() ? place.from : 0, to = place.chosen() ? place.to : juce::jmax(place.whole, 1.0f);
        const float grid = place.snap > 0 ? place.snap : 1;
        Selection old; // o que já estava ali dá lugar às novas
        for (const size_t i : edit::allOf(notes, place.channel))
            if (notes[i].start > from - kHair && notes[i].start < to - kHair) old.push_back(i);
        edit::erase(notes, old);
        const auto& chord = zest::kArpChords[how.scale];
        const bool free = how.scale == kNoScale;
        const int size = free ? 12 : chord.size, voices = juce::jlimit(1, 6, how.stack);
        Notes made;
        int turn = 0;
        for (float at = from; at < to - kHair; at += grid) {
            std::vector<int> used;
            for (int v = 0; v < voices; ++v) {
                const float a = dice(how.seed, turn), b = dice(how.seed, turn + 1), c = dice(how.seed, turn + 2), d = dice(how.seed, turn + 3), e = dice(how.seed, turn + 4);
                turn += 5;
                if (a >= how.population) continue;
                const int octave = juce::jmin(how.range - 1, static_cast<int>(b * static_cast<float>(how.range)));
                const int step = juce::jmin(size - 1, static_cast<int>(c * static_cast<float>(size)));
                const int key = juce::jlimit(0, edit::kKeys - 1, (how.octave + octave) * 12 + how.root + (free ? step : chord.notes[step]));
                if (std::find(used.begin(), used.end(), key) != used.end()) continue;
                used.push_back(key);
                const float stretched = grid * how.length * (1 + how.variation * d);
                auto n = noteAt(at, place.snap > 0 ? juce::jmax(4 * kTick, stretched) : 1.0f, key);
                n.channel = place.channel;
                n.porta = how.porta && e < 0.5f;
                made.push_back(n);
            }
        }
        if (how.glue) // iguais, uma logo depois da outra, viram uma só
            for (size_t i = 0; i < made.size(); ++i)
                for (size_t k = i + 1; k < made.size();) {
                    if (made[k].key == made[i].key && std::abs(endOf(made[i]) - made[k].start) < kHair) {
                        made[i].length += made[k].length;
                        made.erase(made.begin() + static_cast<std::ptrdiff_t>(k));
                    } else {
                        ++k;
                    }
                }
        touched = give(notes, made, true);
    }
    if (how.levels) {
        int turn = 0;
        for (const size_t i : targets(notes, touched, place.channel)) {
            for (int which = 0; which < kLevels; ++which) {
                const float amount = how.amount[static_cast<size_t>(which)], roll = dice(how.levelSeed + 7919, turn++);
                if (how.reset) setLevel(notes[i], which, usualLevel(which));
                if (std::abs(amount) > 0.001f) setLevel(notes[i], which, levelOf(notes[i], which) + amount * (how.bipolar ? roll - 0.5f : roll));
            }
        }
    }
    return touched;
}

// ---------------- espaço, grupos e escolha ----------------

void insertSpace(Notes& notes, int channel, float from, float to, bool cut) {
    const float space = to - from;
    if (space <= 0) return;
    if (cut)
        for (const size_t i : edit::allOf(notes, channel)) edit::slice(notes, i, from);
    for (const size_t i : edit::allOf(notes, channel))
        if (notes[i].start > from - kHair) notes[i].start += space;
    notes.erase(std::remove_if(notes.begin(), notes.end(), [](const zest::Note& n) { return n.start > kMaxSteps - 0.25f; }), notes.end());
}

void deleteSpace(Notes& notes, int channel, float from, float to) {
    if (to <= from) return;
    Selection gone;
    for (const size_t i : edit::allOf(notes, channel)) {
        auto& n = notes[i];
        const float end = endOf(n);
        // o começo e o fim que caem dentro do trecho encostam na beirada dele
        const auto moved = [&](float t) { return t <= from ? t : t >= to ? t - (to - from) : from; };
        n.start = moved(n.start);
        n.length = moved(end) - n.start;
        if (n.length < kTick * 0.5f) gone.push_back(i);
    }
    edit::erase(notes, gone);
}

void trim(Notes& notes, int channel, float from, float to) {
    if (to <= from) return;
    Selection gone;
    for (const size_t i : edit::allOf(notes, channel)) {
        auto& n = notes[i];
        const float start = juce::jmax(from, n.start), end = juce::jmin(to, endOf(n));
        if (end - start < kTick * 0.5f) gone.push_back(i);
        n.start = start - from;
        n.length = end - start;
    }
    edit::erase(notes, gone);
}

void rotate(Notes& notes, const Selection& chosen, float steps, float bar) {
    if (chosen.empty() || bar <= 0) return;
    float first = 1.0e9f, last = 0;
    for (const size_t i : chosen) first = juce::jmin(first, notes[i].start), last = juce::jmax(last, notes[i].start);
    first = std::floor(first / bar + 0.0001f) * bar;
    const float span = (std::floor((last - first) / bar + 0.0001f) + 1) * bar;
    for (const size_t i : chosen) {
        const float at = notes[i].start - first + steps;
        notes[i].start = first + at - std::floor(at / span + 0.00001f) * span;
    }
}

void group(Notes& notes, const Selection& chosen) {
    if (chosen.size() < 2) return;
    const int number = freeGroup(notes);
    for (const size_t i : chosen) notes[i].group = number;
}

void ungroup(Notes& notes, const Selection& chosen) {
    for (const size_t i : chosen) notes[i].group = 0;
}

Selection wholeGroups(const Notes& notes, Selection chosen) {
    std::vector<int> found;
    for (const size_t i : chosen)
        if (notes[i].group != 0 && std::find(found.begin(), found.end(), notes[i].group) == found.end()) found.push_back(notes[i].group);
    if (found.empty()) return chosen;
    std::vector<bool> in(notes.size(), false);
    for (const size_t i : chosen) in[i] = true;
    for (size_t i = 0; i < notes.size(); ++i)
        if (!in[i] && notes[i].group != 0 && std::find(found.begin(), found.end(), notes[i].group) != found.end()) chosen.push_back(i);
    return chosen;
}

Selection pick(const Notes& notes, const Selection& chosen, int channel, Pick what, juce::int64 seed, int colour) {
    auto all = edit::allOf(notes, channel);
    std::stable_sort(all.begin(), all.end(), [&](size_t a, size_t b) {
        return std::abs(notes[a].start - notes[b].start) > kHair ? notes[a].start < notes[b].start : notes[a].key < notes[b].key;
    });
    Selection out;
    if (what == Pick::One || what == Pick::More) {
        if (what == Pick::More) out = chosen;
        Selection left;
        for (const size_t i : all)
            if (std::find(out.begin(), out.end(), i) == out.end()) left.push_back(i);
        if (!left.empty()) out.push_back(left[static_cast<size_t>(juce::Random(seed).nextInt(static_cast<int>(left.size())))]);
        return out;
    }
    for (size_t k = 0; k < all.size(); ++k) {
        const auto& n = notes[all[k]];
        bool in = false;
        if (what == Pick::Odd) in = k % 2 == 0;
        if (what == Pick::Muted) in = n.muted;
        if (what == Pick::Colour) in = n.colour == colour;
        if (what == Pick::Overlapping || what == Pick::Stacked)
            for (size_t j = 0; j < all.size() && !in; ++j) {
                const auto& o = notes[all[j]];
                if (j == k || o.key != n.key) continue;
                const bool same = std::abs(o.start - n.start) < kHair && std::abs(o.length - n.length) < kHair;
                // a primeira fica de fora: assim, apagar as escolhidas deixa uma só
                if (what == Pick::Stacked) in = same && j < k;
                else in = j < k && o.start < endOf(n) - kHair && endOf(o) > n.start + kHair;
            }
        if (in) out.push_back(all[k]);
    }
    return out;
}

Selection inverted(const Notes& notes, const Selection& chosen, int channel) {
    Selection out;
    for (const size_t i : edit::allOf(notes, channel))
        if (std::find(chosen.begin(), chosen.end(), i) == chosen.end()) out.push_back(i);
    return out;
}

} // namespace tools
