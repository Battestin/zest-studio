#include "zest/engine.hpp"
#include <chrono>

namespace zest {
namespace {

float midiToHz(int key) { return 440.0f * std::pow(2.0f, (key - 69) / 12.0f); }
/** Queda exponencial até -60 dB em `seconds`. */
float fall(float t, float seconds) { return std::exp(-6.9f * t / seconds); }
/** Panorama com potência constante. */
void panGains(float volume, float pan, float& left, float& right) {
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1) * kPi / 4;
    left = volume * std::cos(angle) * 1.41421356f;
    right = volume * std::sin(angle) * 1.41421356f;
}

constexpr long kForever = 1L << 30; // amostras: a nota não acaba sozinha

/** Volta para dentro de -1 a 1 como uma bola que bate nas paredes. */
float bounce(float x) {
    x = std::fmod(x + 1, 4.0f);
    if (x < 0) x += 4;
    return x <= 2 ? x - 1 : 3 - x;
}

} // namespace

const ArpChord kArpChords[] = {
    {"Automático", 0, {}, 0}, {"Automático (sustentado)", 0, {}, 0}, {"(nenhum)", 1, {0}, 0},
    {"Maior", 3, {0, 4, 7}, 1}, {"sus2", 3, {0, 2, 7}, 1}, {"sus4", 3, {0, 5, 7}, 1}, {"Maj♭5", 3, {0, 4, 6}, 1}, {"menor", 3, {0, 3, 7}, 1},
    {"m♭5", 3, {0, 3, 6}, 1}, {"aum", 3, {0, 4, 8}, 1}, {"aum sus4", 3, {0, 5, 8}, 1}, {"tri", 4, {0, 3, 6, 9}, 1},
    {"6", 4, {0, 4, 7, 9}, -1}, {"6sus4", 4, {0, 5, 7, 9}, 1}, {"6add9", 5, {0, 4, 7, 9, 14}, 1}, {"m6", 4, {0, 3, 7, 9}, 1}, {"m6add9", 5, {0, 3, 7, 9, 14}, 1},
    {"7", 4, {0, 4, 7, 10}, -1}, {"7sus4", 4, {0, 5, 7, 10}, 1}, {"7♯5", 4, {0, 4, 8, 10}, 1}, {"7♭5", 4, {0, 4, 6, 10}, 1}, {"7♯9", 5, {0, 4, 7, 10, 15}, 1},
    {"7♭9", 5, {0, 4, 7, 10, 13}, 1}, {"7♯5♯9", 5, {0, 4, 8, 10, 15}, 1}, {"7♯5♭9", 5, {0, 4, 8, 10, 13}, 1}, {"7♭5♭9", 5, {0, 4, 6, 10, 13}, 1},
    {"7add11", 5, {0, 4, 7, 10, 17}, 1}, {"7add13", 5, {0, 4, 7, 10, 21}, 1}, {"7♯11", 5, {0, 4, 7, 10, 18}, 1}, {"Maj7", 4, {0, 4, 7, 11}, 1},
    {"Maj7♭5", 4, {0, 4, 6, 11}, 1}, {"Maj7♯5", 4, {0, 4, 8, 11}, 1}, {"Maj7♯11", 5, {0, 4, 7, 11, 18}, 1}, {"Maj7add13", 5, {0, 4, 7, 11, 21}, 1},
    {"m7", 4, {0, 3, 7, 10}, 1}, {"m7♭5", 4, {0, 3, 6, 10}, 1}, {"m7♭9", 5, {0, 3, 7, 10, 13}, 1}, {"m7add11", 5, {0, 3, 7, 10, 17}, 1},
    {"m7add13", 5, {0, 3, 7, 10, 21}, 1}, {"m-Maj7", 4, {0, 3, 7, 11}, 1}, {"m-Maj7add11", 5, {0, 3, 7, 11, 17}, 1}, {"m-Maj7add13", 5, {0, 3, 7, 11, 21}, 1},
    {"9", 5, {0, 4, 7, 10, 14}, -1}, {"9sus4", 5, {0, 5, 7, 10, 14}, 1}, {"add9", 4, {0, 4, 7, 14}, 1}, {"9♯5", 5, {0, 4, 8, 10, 14}, 1},
    {"9♭5", 5, {0, 4, 6, 10, 14}, 1}, {"9♯11", 6, {0, 4, 7, 10, 14, 18}, 1}, {"9♭13", 6, {0, 4, 7, 10, 14, 20}, 1}, {"Maj9", 5, {0, 4, 7, 11, 14}, 1},
    {"Maj9sus4", 5, {0, 5, 7, 11, 14}, 1}, {"Maj9♯5", 5, {0, 4, 8, 11, 14}, 1}, {"Maj9♯11", 6, {0, 4, 7, 11, 14, 18}, 1}, {"m9", 5, {0, 3, 7, 10, 14}, 1},
    {"madd9", 4, {0, 3, 7, 14}, 1}, {"m9♭5", 5, {0, 3, 6, 10, 14}, 1}, {"m9-Maj7", 5, {0, 3, 7, 11, 14}, 1},
    {"11", 6, {0, 4, 7, 10, 14, 17}, -1}, {"11♭9", 6, {0, 4, 7, 10, 13, 17}, 1}, {"Maj11", 6, {0, 4, 7, 11, 14, 17}, 1}, {"m11", 6, {0, 3, 7, 10, 14, 17}, 1},
    {"m-Maj11", 6, {0, 3, 7, 11, 14, 17}, 1},
    {"13", 6, {0, 4, 7, 10, 14, 21}, -1}, {"13♯9", 6, {0, 4, 7, 10, 15, 21}, 1}, {"13♭9", 6, {0, 4, 7, 10, 13, 21}, 1},
    {"13♭5♭9", 6, {0, 4, 6, 10, 13, 21}, 1}, {"Maj13", 6, {0, 4, 7, 11, 14, 21}, 1}, {"m13", 6, {0, 3, 7, 10, 14, 21}, 1},
    {"m-Maj13", 6, {0, 3, 7, 11, 14, 21}, 1},
    {"Maior", 7, {0, 2, 4, 5, 7, 9, 11}, 2}, {"Pentatônica maior", 5, {0, 2, 4, 7, 9}, 2}, {"Bebop maior", 8, {0, 2, 4, 5, 7, 8, 9, 11}, 2},
    {"Menor harmônica", 7, {0, 2, 3, 5, 7, 8, 11}, 2}, {"Menor melódica", 7, {0, 2, 3, 5, 7, 9, 11}, 2}, {"Pentatônica menor", 5, {0, 3, 5, 7, 10}, 2},
    {"Menor natural (eólia)", 7, {0, 2, 3, 5, 7, 8, 10}, 2}, {"Menor napolitana", 7, {0, 1, 3, 5, 7, 8, 11}, 2}, {"Menor húngara", 7, {0, 2, 3, 6, 7, 8, 11}, 2},
    {"Tons inteiros", 6, {0, 2, 4, 6, 8, 10}, 2}, {"Diminuta", 8, {0, 2, 3, 5, 6, 8, 9, 11}, 2}, {"Bebop dominante", 8, {0, 2, 4, 5, 7, 9, 10, 11}, 2},
    {"Japonesa in sen", 5, {0, 1, 5, 7, 10}, 2}, {"Blues", 6, {0, 3, 5, 6, 7, 10}, 2}, {"Árabe", 7, {0, 1, 4, 5, 7, 8, 11}, 2},
    {"Enigmática", 7, {0, 1, 4, 6, 8, 10, 11}, 2}, {"Napolitana", 7, {0, 1, 3, 5, 7, 9, 11}, 2}, {"Dórica", 7, {0, 2, 3, 5, 7, 9, 10}, 2},
    {"Frígia", 7, {0, 1, 3, 5, 7, 8, 10}, 2}, {"Lídia", 7, {0, 2, 4, 6, 7, 9, 11}, 2}, {"Mixolídia", 7, {0, 2, 4, 5, 7, 9, 10}, 2},
    {"Lócria", 7, {0, 1, 3, 5, 6, 8, 10}, 2}};
const int kArpChordCount = static_cast<int>(sizeof(kArpChords) / sizeof(kArpChords[0]));

Engine::Engine(float sampleRate) : sampleRate_(sampleRate) {
    routing_ = new Routing();
    routingOrder(*routing_, routing_->order);
    for (auto& s : strips_) {
        for (auto* line : {&s.direct, &s.out, &s.sends[0], &s.sends[1], &s.sends[2], &s.sends[3]}) line->reserve();
        for (auto& line : s.keys) line.reserve();
        for (auto& line : s.dry) line.reserve();
        for (auto& mix : s.mix) {
            mix.prepare(sampleRate);
            mix.snap(1);
        }
        s.separation.prepare(sampleRate);
        for (auto& level : s.sendLevel) {
            level.prepare(sampleRate);
            level.snap(0);
        }
        s.audible.prepare(sampleRate);
        s.audible.snap(1);
        s.left.prepare(sampleRate);
        s.right.prepare(sampleRate);
        s.left.snap(1);
        s.right.snap(1);
    }
    for (auto& c : channels_) {
        c.left.prepare(sampleRate);
        c.right.prepare(sampleRate);
        c.held.reserve(24);
    }
    later_.reserve(4096);
    for (auto& s : strings_) s.assign(static_cast<std::size_t>(sampleRate / 20) + 2, 0.0f); // até 20 Hz
}

Engine::~Engine() {
    Command command;
    while (commands_.pop(command)) {
        delete command.effect;
        delete command.sequence;
        delete command.sample;
        delete command.routing;
        delete command.generator;
    }
    collectGarbage();
    delete audition_;
    delete pending_;
    delete routing_;
    for (auto& c : channels_) {
        delete c.sample;
        delete c.generator;
    }
    for (auto& s : strips_)
        for (auto* e : s.effects) delete e;
    delete sequence_;
}

// ---------------- controle ----------------

bool Engine::send(const Command& command) { return commands_.push(command); }

bool Engine::setTempo(float bpm) {
    Command c{Command::Type::Tempo};
    c.a = std::clamp(bpm, kMinTempo, kMaxTempo);
    return send(c);
}
namespace {
std::function<PianoBank()>& pianoSource() {
    static std::function<PianoBank()> source;
    return source;
}
} // namespace

void setPianoSource(std::function<PianoBank()> source) { pianoSource() = std::move(source); }

const PianoBank& pianoBank() {
    static const PianoBank empty;
    if (!pianoSource()) return empty;
    static const PianoBank bank = pianoSource()(); // uma vez só, para todos os motores
    return bank;
}

bool Engine::setChannel(int index, const Channel& channel) {
    if (index < 0 || index >= kMaxChannels) return false;
    if (channel.type == Instrument::Grand) piano_.store(&pianoBank(), std::memory_order_release);
    Command c{Command::Type::Channel};
    c.index = index;
    c.channel = channel;
    c.channel.insert = std::clamp(channel.insert, 0, kInserts - 1);
    return send(c);
}
bool Engine::setSample(int channel, std::shared_ptr<const SampleData> sample) {
    if (channel < 0 || channel >= kMaxChannels) return false;
    std::unique_ptr<SampleHolder> holder;
    if (sample) holder = std::make_unique<SampleHolder>(SampleHolder{std::move(sample)});
    Command c{Command::Type::Sample};
    c.index = channel;
    c.sample = holder.get();
    if (!send(c)) return false;
    holder.release();
    return true;
}
bool Engine::audition(std::shared_ptr<const SampleData> sample) {
    std::unique_ptr<SampleHolder> holder;
    if (sample) holder = std::make_unique<SampleHolder>(SampleHolder{std::move(sample)});
    Command c{Command::Type::Audition};
    c.sample = holder.get();
    if (!send(c)) return false;
    holder.release();
    return true;
}
bool Engine::setGenerator(int channel, std::unique_ptr<Generator> generator) {
    if (channel < 0 || channel >= kMaxChannels) return false;
    if (generator) generator->prepare(sampleRate_);
    Command c{Command::Type::Generator};
    c.index = channel;
    c.generator = generator.get();
    if (!send(c)) return false;
    generator.release();
    return true;
}
bool Engine::clearChannel(int channel) {
    if (channel < 0 || channel >= kMaxChannels) return false;
    Command c{Command::Type::Clear};
    c.index = channel;
    return send(c);
}
bool Engine::setInsert(int index, float volume, float pan) {
    if (index < 0 || index >= kInserts) return false;
    Command c{Command::Type::Insert};
    c.index = index;
    c.a = volume;
    c.b = pan;
    return send(c);
}
bool Engine::setEq(int index, float lowDb, float midDb, float highDb) {
    if (index < 0 || index >= kInserts) return false;
    Command c{Command::Type::Eq};
    c.index = index;
    c.a = lowDb;
    c.b = midDb;
    c.c = highDb;
    return send(c);
}
bool Engine::setEffect(int insert, int slot, std::unique_ptr<Effect> effect) {
    if (insert < 0 || insert >= kInserts || slot < 0 || slot >= kSlots) return false;
    if (effect) effect->prepare(sampleRate_);
    Command c{Command::Type::Effect};
    c.index = insert;
    c.slot = slot;
    c.effect = effect.get();
    if (!send(c)) return false;
    effect.release();
    return true;
}
bool Engine::setEffectParam(int insert, int slot, int param, float value) {
    if (insert < 0 || insert >= kInserts || slot < 0 || slot >= kSlots) return false;
    Command c{Command::Type::Param};
    c.index = insert;
    c.slot = slot;
    c.key = param;
    c.a = value;
    return send(c);
}
bool Engine::setEffectBypass(int insert, int slot, bool bypassed) {
    if (insert < 0 || insert >= kInserts || slot < 0 || slot >= kSlots) return false;
    Command c{Command::Type::Bypass};
    c.index = insert;
    c.slot = slot;
    c.key = bypassed ? 1 : 0;
    return send(c);
}
bool Engine::setEffectMix(int insert, int slot, float mix) {
    if (insert < 0 || insert >= kInserts || slot < 0 || slot >= kSlots) return false;
    Command c{Command::Type::Mix};
    c.index = insert;
    c.slot = slot;
    c.a = std::clamp(mix, 0.0f, 1.0f);
    return send(c);
}
bool Engine::setShape(int insert, bool invert, bool swap, float separation) {
    if (insert < 0 || insert >= kInserts) return false;
    Command c{Command::Type::Shape};
    c.index = insert;
    c.slot = invert ? 1 : 0;
    c.key = swap ? 1 : 0;
    c.a = std::clamp(separation, -1.0f, 1.0f);
    return send(c);
}
bool Engine::moveEffect(int insert, int from, int to) {
    if (insert < 0 || insert >= kInserts || from < 0 || from >= kSlots || to < 0 || to >= kSlots) return false;
    Command c{Command::Type::Move};
    c.index = insert;
    c.slot = from;
    c.key = to;
    return send(c);
}
bool Engine::setSequence(std::unique_ptr<Sequence> sequence) {
    return sendSequence(std::move(sequence), -1);
}
bool Engine::queueSequence(std::unique_ptr<Sequence> sequence, float grid, bool legato) {
    return sendSequence(std::move(sequence), std::max(0.0f, grid), legato);
}
bool Engine::sendSequence(std::unique_ptr<Sequence> sequence, float grid, bool legato) {
    if (!sequence) return false;
    sequence->length = std::max(1.0f, sequence->length);
    if (!sequence->meter.valid()) sequence->meter = {};
    cleanTempo(sequence->tempo);
    cleanMeters(sequence->meters);
    sequence->loopStart = std::clamp(sequence->loopStart, 0.0f, sequence->length);
    sequence->loopEnd = std::clamp(sequence->loopEnd, 0.0f, sequence->length);
    if (sequence->loopEnd - sequence->loopStart < 1.0f) sequence->loopStart = sequence->loopEnd = 0;
    sequence->restart = sequence->restart > 0 && sequence->restart < sequence->length - 0.5f ? sequence->restart : 0.0f;
    auto& jumps = sequence->jumps;
    jumps.erase(std::remove_if(jumps.begin(), jumps.end(), [&](const Jump& j) { return !(j.at > 0) || !(j.to < sequence->length) || std::fabs(j.to - j.at) < 0.5f; }), jumps.end());
    std::stable_sort(jumps.begin(), jumps.end(), [](const Jump& a, const Jump& b) { return a.at < b.at; });
    auto& audio = sequence->audio;
    audio.erase(std::remove_if(audio.begin(), audio.end(),
                               [](const AudioRegion& r) {
                                   return r.channel < 0 || r.channel >= kMaxChannels || !r.sample || r.sample->left.size() < 2
                                          || r.sample->right.size() != r.sample->left.size() || r.sample->rate <= 0
                                          || !(r.start >= 0) || !(r.offset >= 0) || !(r.duration > 0);
                               }),
                audio.end());
    std::stable_sort(sequence->notes.begin(), sequence->notes.end(),
                     [](const Note& a, const Note& b) { return a.start < b.start; });
    Command c{grid < 0 ? Command::Type::Sequence : Command::Type::Queue};
    c.sequence = sequence.get();
    c.a = grid;
    c.b = legato ? 1.0f : 0.0f;
    if (!send(c)) return false;
    sequence.release();
    return true;
}
bool Engine::play(int countIn) {
    Command c{Command::Type::Play};
    c.key = std::clamp(countIn, 0, 8);
    return send(c);
}
bool Engine::stop() { return send(Command{Command::Type::Stop}); }
bool Engine::seek(float step) {
    Command c{Command::Type::Seek};
    c.a = std::max(0.0f, step);
    return send(c);
}
bool Engine::jumpWhen(float at, float to) {
    Command c{Command::Type::JumpWhen};
    c.a = std::max(0.0f, at);
    c.b = std::max(0.0f, to);
    return send(c);
}
bool Engine::trigger(int channel, int key, float velocity, float seconds) {
    if (channel < 0 || channel >= kMaxChannels) return false;
    Command c{Command::Type::Trigger};
    c.index = channel;
    c.key = key;
    c.a = velocity;
    c.b = seconds;
    return send(c);
}
bool Engine::noteOn(int channel, int key, float velocity, int midi, float fine) {
    if (channel < 0 || channel >= kMaxChannels || key < 0 || key > 127) return false;
    Command c{Command::Type::NoteOn};
    c.index = channel;
    c.key = key;
    c.a = velocity;
    c.b = fine;
    c.slot = std::clamp(midi, 1, 16);
    return send(c);
}
bool Engine::noteOff(int key, int midi) {
    Command c{Command::Type::NoteOff};
    c.key = key;
    c.slot = std::clamp(midi, 1, 16);
    return send(c);
}
bool Engine::pitchBend(float semitones, int midi) {
    Command c{Command::Type::Bend};
    c.a = std::isfinite(semitones) ? std::clamp(semitones, -96.0f, 96.0f) : 0.0f;
    c.slot = std::clamp(midi, 1, 16);
    return send(c);
}
bool Engine::pressure(float value, int key, int midi) {
    Command c{Command::Type::Pressure};
    c.a = std::clamp(value, 0.0f, 1.0f);
    c.key = key;
    c.slot = std::clamp(midi, 1, 16);
    return send(c);
}
bool Engine::modWheel(float value) {
    Command c{Command::Type::ModWheel};
    c.a = std::clamp(value, 0.0f, 1.0f);
    return send(c);
}
bool Engine::sustainPedal(bool down) {
    Command c{Command::Type::Pedal};
    c.a = down ? 1.0f : 0.0f;
    return send(c);
}
bool Engine::allNotesOff() { return send(Command{Command::Type::NotesOff}); }
bool Engine::pluginMidi(int channel, int status, int data1, int data2) {
    if (channel < 0 || channel >= kMaxChannels) return false;
    Command c{Command::Type::PluginMidi};
    c.index = channel;
    c.key = status;
    c.a = static_cast<float>(data1);
    c.b = static_cast<float>(data2);
    return send(c);
}
bool Engine::setMetronome(bool on) {
    Command c{Command::Type::Metronome};
    c.key = on ? 1 : 0;
    return send(c);
}
bool Engine::setClickSound(int sound, float volume) {
    Command c{Command::Type::ClickSound};
    c.key = std::clamp(sound, 0, kClickSounds - 1);
    c.a = std::clamp(volume, 0.0f, 1.0f);
    return send(c);
}
void Engine::collectGarbage() {
    Garbage g;
    while (garbage_.pop(g)) {
        delete g.effect;
        delete g.sequence;
        delete g.sample;
        delete g.routing;
        delete g.generator;
    }
}

bool Engine::setRouting(const Routing& routing) {
    auto next = std::make_unique<Routing>(routing);
    if (!routingOrder(*next, next->order)) return false;
    Command c{Command::Type::Routing};
    c.routing = next.get();
    if (!send(c)) return false;
    next.release();
    return true;
}
bool Engine::setSendLevel(int insert, int index, float level) {
    if (insert < 0 || insert >= kInserts || index < 0 || index >= kSends) return false;
    Command c{Command::Type::SendLevel};
    c.index = insert;
    c.slot = index;
    c.a = std::clamp(level, 0.0f, 1.25f);
    return send(c);
}
bool Engine::setMute(int insert, bool muted) {
    if (insert < 0 || insert >= kInserts) return false;
    Command c{Command::Type::Mute};
    c.index = insert;
    c.key = muted ? 1 : 0;
    return send(c);
}

// ---------------- áudio ----------------

void Engine::applyCommands() {
    Command c;
    // Só consome se houver espaço para devolver o objeto antigo; assim nada vaza nem é apagado aqui.
    // (um comando pode devolver até dois objetos, daí a folga)
    while (!garbage_.nearlyFull() && commands_.pop(c)) {
        switch (c.type) {
            case Command::Type::Tempo:
                bpm_ = c.a;
                effectsBpm_ = 0; // força o aviso aos efeitos
                followTempo(bpm_);
                break;
            case Command::Type::Channel: {
                auto& state = channels_[c.index];
                state.config = c.channel;
                forgetChannel(c.index); // o que a automação mexe volta a ser aplicado
                prepareChannel(state, !state.used);
                state.used = true;
                break;
            }
            case Command::Type::Sample:
                dropSample(c.index);
                channels_[c.index].sample = c.sample;
                break;
            case Command::Type::Audition:
                if (audition_ != nullptr) {
                    garbage_.push({nullptr, nullptr, audition_});
                }
                audition_ = c.sample;
                auditionAt_ = 0;
                break;
            case Command::Type::Generator:
                dropGenerator(c.index);
                channels_[c.index].generator = c.generator;
                break;
            case Command::Type::Clear:
                dropSample(c.index);
                dropGenerator(c.index);
                for (auto& v : voices_)
                    if (v.channel == c.index) v.active = false;
                held_ -= static_cast<int>(channels_[c.index].held.size());
                channels_[c.index].held.clear();
                channels_[c.index].used = false;
                break;
            case Command::Type::Insert: {
                forgetAutomated(c.index);
                auto& s = strips_[c.index];
                s.volume = c.a;
                s.pan = c.b;
                panGains(c.a, c.b, s.left.target, s.right.target);
                if (!started_) { // senão uma exportação começaria com um estalo do fader descendo
                    s.left.snap(s.left.target);
                    s.right.snap(s.right.target);
                }
                break;
            }
            case Command::Type::Eq: {
                auto& s = strips_[c.index];
                s.eqOn = c.a != 0 || c.b != 0 || c.c != 0;
                for (auto& eq : s.eq) {
                    eq[0].set(Biquad::Type::LowShelf, sampleRate_, 150, 0.707f, c.a);
                    eq[1].set(Biquad::Type::Peak, sampleRate_, 1000, 0.8f, c.b);
                    eq[2].set(Biquad::Type::HighShelf, sampleRate_, 6000, 0.707f, c.c);
                }
                break;
            }
            case Command::Type::Effect: {
                forgetAutomated(c.index);
                auto*& slot = strips_[c.index].effects[c.slot];
                if (slot) garbage_.push({slot, nullptr});
                slot = c.effect;
                if (slot) slot->setTempo(effectsBpm_);
                strips_[c.index].bypass[c.slot] = false;
                strips_[c.index].mix[c.slot].snap(1);
                compensationDirty_ = true;
                break;
            }
            case Command::Type::Routing:
                garbage_.push({nullptr, nullptr, nullptr, routing_});
                routing_ = c.routing;
                compensationDirty_ = true;
                break;
            case Command::Type::SendLevel: {
                auto& level = strips_[c.index].sendLevel[c.slot];
                if (started_) level.target = c.a;
                else level.snap(c.a);
                break;
            }
            case Command::Type::Mute:
                if (started_) strips_[c.index].audible.target = c.key ? 0.0f : 1.0f;
                else strips_[c.index].audible.snap(c.key ? 0.0f : 1.0f);
                break;
            case Command::Type::Param:
                forgetAutomated(c.index);
                if (auto* e = strips_[c.index].effects[c.slot]) e->setParam(c.key, c.a);
                break;
            case Command::Type::Bypass:
                strips_[c.index].bypass[c.slot] = c.key != 0;
                compensationDirty_ = true;
                break;
            case Command::Type::Mix: {
                auto& mix = strips_[c.index].mix[c.slot];
                if (started_) mix.target = c.a;
                else mix.snap(c.a);
                break;
            }
            case Command::Type::Shape: {
                auto& s = strips_[c.index];
                s.invert = c.slot != 0;
                s.swap = c.key != 0;
                if (started_) s.separation.target = c.a;
                else s.separation.snap(c.a);
                break;
            }
            case Command::Type::Move: {
                forgetAutomated(c.index);
                auto& s = strips_[c.index];
                const int step = c.key > c.slot ? 1 : -1;
                for (int i = c.slot; i != c.key; i += step) {
                    std::swap(s.effects[i], s.effects[i + step]);
                    std::swap(s.bypass[i], s.bypass[i + step]);
                    std::swap(s.mix[i], s.mix[i + step]);
                }
                compensationDirty_ = true;
                break;
            }
            case Command::Type::Sequence:
                dropPending(); // uma sequência nova na hora cancela a troca marcada
                adopt(c.sequence);
                skipToStep();
                break;
            case Command::Type::Queue:
                dropPending();
                if (playing_ && sequence_) {
                    pending_ = c.sequence;
                    pendingGrid_ = c.a;
                    pendingLegato_ = c.b > 0;
                } else { // parado não há o que esperar
                    adopt(c.sequence);
                    switches_.fetch_add(1, std::memory_order_relaxed);
                    skipToStep();
                }
                break;
            case Command::Type::JumpWhen:
                onceAt_ = c.a;
                onceTo_ = c.b;
                break;
            case Command::Type::Seek:
                step_ = c.a;
                onceAt_ = -1;
                skipToStep();
                forgetNotes();
                for (auto& v : voices_) release(v);
                position_.store(static_cast<float>(step_), std::memory_order_relaxed);
                break;
            case Command::Type::ClickSound:
                clickSound_ = std::clamp(c.key, 0, kClickSounds - 1);
                clickVolume_ = c.a;
                break;
            case Command::Type::Metronome:
                metronome_ = c.key != 0;
                if (!metronome_ && countSteps_ <= 0) clickLevel_ = 0;
                break;
            case Command::Type::Play:
                if (c.key != 0 && !playing_ && sequence_) {
                    countSteps_ = sequence_->meter.barSteps() * c.key;
                    countDone_ = 0;
                    countingIn_.store(true, std::memory_order_relaxed);
                }
                playing_ = true;
                break;
            case Command::Type::Stop:
                if (pending_) takePending();
                playing_ = false;
                countSteps_ = countDone_ = 0;
                countingIn_.store(false, std::memory_order_relaxed);
                followTempo(bpm_); // parado, os delays voltam ao tempo do projeto
                clickLevel_ = 0;
                step_ = 0;
                onceAt_ = -1;
                nextNote_ = 0;
                forgetNotes();
                for (auto& v : voices_) release(v);
                break;
            case Command::Type::Trigger: {
                Note note;
                note.channel = c.index;
                note.key = c.key;
                note.velocity = c.a;
                enter(note, std::max(1L, static_cast<long>(c.b * sampleRate_)), 0);
                break;
            }
            case Command::Type::NoteOn: {
                Note note;
                note.channel = c.index;
                note.key = c.key;
                note.velocity = c.a;
                note.fine = c.b;
                // um minuto é o teto: se o aviso de soltar se perder, a nota não fica para sempre
                enter(note, static_cast<long>(60 * sampleRate_), c.slot);
                break;
            }
            case Command::Type::NoteOff:
                for (auto& v : voices_)
                    if (v.active && v.down && v.midi == c.slot && v.source == c.key) {
                        v.down = false;
                        if (!pedal_) letGo(v);
                    }
                for (auto& state : channels_)
                    for (auto h = state.held.begin(); h != state.held.end();) {
                        const bool released = h->midi == c.slot && h->note.key == c.key;
                        h = released ? state.held.erase(h) : h + 1;
                        held_ -= released;
                    }
                for (int i = 0; i < kMaxChannels; ++i) { // os ecos também são soltos, cada um na hora dele
                    const auto& echo = channels_[i].config.echo;
                    if (!channels_[i].used || echo.feedback <= 0) continue;
                    for (int k = 1; k <= echo.count; ++k) {
                        Later l;
                        l.at = clock_ + echo.time * static_cast<double>(k);
                        l.note.channel = i;
                        l.note.key = c.key;
                        l.midi = c.slot;
                        l.echo = k;
                        l.off = true;
                        schedule(l);
                    }
                }
                break;
            case Command::Type::Bend: bend_[static_cast<std::size_t>(c.slot)] = c.a; break;
            case Command::Type::Pressure:
                if (c.key < 0) pressure_[static_cast<std::size_t>(c.slot)] = c.a;
                else
                    for (auto& v : voices_)
                        if (v.active && v.midi == c.slot && v.key == c.key) v.keyPressure = c.a;
                break;
            case Command::Type::ModWheel: modWheel_ = c.a; break;
            case Command::Type::Pedal:
                pedal_ = c.a > 0;
                if (!pedal_)
                    for (auto& v : voices_)
                        if (v.active && v.midi > 0 && !v.down) letGo(v);
                break;
            case Command::Type::NotesOff:
                pedal_ = false;
                forgetNotes();
                modWheel_ = 0;
                bend_.fill(0);
                pressure_.fill(0);
                for (auto& v : voices_)
                    if (v.active && v.midi > 0) {
                        v.down = false;
                        letGo(v);
                    }
                break;
            case Command::Type::PluginMidi:
                if (auto* generator = channels_[c.index].generator)
                    generator->midi(c.key, static_cast<int>(c.a), static_cast<int>(c.b));
                break;
        }
    }
    if (compensationDirty_) compensate();
}

void Engine::DelayLine::reserve() {
    left.reset(static_cast<float*>(std::calloc(kMaxCompensation, sizeof(float))));
    right.reset(static_cast<float*>(std::calloc(kMaxCompensation, sizeof(float))));
}

void Engine::DelayLine::set(int samples) {
    samples = std::clamp(samples, 0, kMaxCompensation - 1);
    if (samples == delay) return;
    delay = samples;
    std::fill_n(left.get(), kMaxCompensation, 0.0f);
    std::fill_n(right.get(), kMaxCompensation, 0.0f);
}

void Engine::DelayLine::process(float* l, float* r, int frames) {
    for (int i = 0; i < frames; ++i) {
        left[static_cast<std::size_t>(position)] = l[i];
        right[static_cast<std::size_t>(position)] = r[i];
        const auto from = static_cast<std::size_t>((position - delay + kMaxCompensation) % kMaxCompensation);
        l[i] = left[from];
        r[i] = right[from];
        position = (position + 1) % kMaxCompensation;
    }
}

/**
 * Compensação de atraso: se um caminho passa por um plugin que atrasa o som, os outros caminhos
 * que se juntam a ele são atrasados o mesmo tanto.
 */
void Engine::compensate() {
    compensationDirty_ = false;
    std::array<int, kInserts> arrives{}, leaves{}; // atraso acumulado na entrada e na saída de cada insert
    for (const int i : routing_->order) {
        auto& strip = strips_[i];
        const auto own = [&](int e) {
            return strip.effects[e] && !strip.bypass[e] ? std::max(0, strip.effects[e]->latency()) : 0;
        };
        // se o sinal que comanda um plugin chega mais atrasado, o insert inteiro espera por ele
        int before = 0;
        for (int e = 0; e < kSlots; ++e) {
            const int source = routing_->sidechain[i][e];
            if (source >= 0 && strip.effects[e]) arrives[i] = std::max(arrives[i], leaves[source] - before);
            before += own(e);
        }
        leaves[i] = arrives[i] + before;
        const int total = leaves[i];
        before = 0;
        for (int e = 0; e < kSlots; ++e) {
            const int source = routing_->sidechain[i][e];
            strip.keys[e].set(source >= 0 ? arrives[i] + before - leaves[source] : 0);
            strip.dry[e].set(own(e));
            before += own(e);
        }
        if (i == 0 || routing_->silent[i]) continue;
        auto& to = arrives[routing_->output[i]];
        to = std::max(to, total);
        for (const auto& send : routing_->sends[i])
            if (send.to >= 0) arrives[send.to] = std::max(arrives[send.to], total);
    }
    for (int i = 0; i < kInserts; ++i) {
        auto& s = strips_[i];
        s.direct.set(arrives[i]);
        if (i == 0) continue;
        s.out.set(arrives[routing_->output[i]] - leaves[i]);
        for (int k = 0; k < kSends; ++k) {
            const int to = routing_->sends[i][k].to;
            s.sends[k].set(to >= 0 ? arrives[to] - leaves[i] : 0);
        }
    }
}

/** Soma um som na entrada de outro insert, com o atraso de compensação daquele caminho. */
void Engine::feed(int destination, const float* l, const float* r, Smoothed& gain, DelayLine& line, int frames) {
    for (int i = 0; i < frames; ++i) {
        const float g = gain.next();
        sendL_[i] = l[i] * g;
        sendR_[i] = r[i] * g;
    }
    feed(destination, sendL_.data(), sendR_.data(), 1.0f, line, frames);
}

void Engine::feed(int destination, const float* l, const float* r, float gain, DelayLine& line, int frames) {
    auto& to = strips_[destination];
    to.fed = true;
    if (line.delay > 0) {
        if (l != sendL_.data()) {
            std::copy_n(l, frames, sendL_.begin());
            std::copy_n(r, frames, sendR_.begin());
        }
        line.process(sendL_.data(), sendR_.data(), frames);
        l = sendL_.data();
        r = sendR_.data();
    }
    for (int i = 0; i < frames; ++i) {
        to.bufferL[i] += l[i] * gain;
        to.bufferR[i] += r[i] * gain;
    }
}

/** Cala quem estiver lendo o sample atual e o manda para ser apagado fora do áudio. */
void Engine::dropSample(int channel) {
    auto*& holder = channels_[channel].sample;
    if (!holder) return;
    for (auto& v : voices_)
        if (v.sample == holder->data.get()) v.active = false;
    garbage_.push({nullptr, nullptr, holder});
    holder = nullptr;
}

/** Passa a tocar outra sequência; a antiga vai para o lixo. */
void Engine::adopt(Sequence* next) {
    if (automating_ && sequence_)
        for (const auto& old : sequence_->automation) {
            Automation* same = nullptr;
            for (auto& now : next->automation)
                if (now.insert == old.insert && now.slot == old.slot && now.param == old.param) same = &now;
            if (same) { // a mesma linha continua: não mexe no som
                same->applied = old.applied;
                same->isApplied = old.isApplied;
            } else { // uma automação apagada não deixa o controle preso
                setAutomated(old, old.rest, false);
            }
        }
    if (sequence_) garbage_.push({nullptr, sequence_});
    sequence_ = next;
}

void Engine::dropPending() {
    if (!pending_) return;
    garbage_.push({nullptr, pending_});
    pending_ = nullptr;
}

/** Faz a troca marcada: a sequência nova começa do início ou, em legato, no mesmo ponto da volta. */
void Engine::takePending() {
    adopt(pending_);
    pending_ = nullptr;
    step_ = pendingLegato_ && sequence_->length > 0 ? std::fmod(step_, static_cast<double>(sequence_->length)) : 0.0;
    nextNote_ = 0;
    while (nextNote_ < sequence_->notes.size() && sequence_->notes[nextNote_].start < step_ - 0.001) ++nextNote_;
    switches_.fetch_add(1, std::memory_order_relaxed);
}

void Engine::dropGenerator(int channel) {
    auto*& generator = channels_[channel].generator;
    if (!generator) return;
    for (auto& v : voices_)
        if (v.channel == channel && v.type == Instrument::External) v.active = false;
    Garbage g;
    g.generator = generator;
    garbage_.push(g);
    generator = nullptr;
}

void Engine::release(Voice& v, int offset) {
    if (!v.active) return;
    v.active = false;
    if (v.type != Instrument::External) return;
    if (auto* generator = channels_[v.channel].generator) generator->noteOff(v.key, offset);
}

void Engine::silence() {
    for (auto& v : voices_) release(v);
    const auto clear = [](DelayLine& line) {
        if (line.delay == 0) return;
        std::fill_n(line.left.get(), kMaxCompensation, 0.0f);
        std::fill_n(line.right.get(), kMaxCompensation, 0.0f);
    };
    for (auto& s : strips_) {
        for (auto* e : s.effects) {
            if (!e) continue;
            e->prepare(sampleRate_); // recomeça com a memória vazia; os controles ficam como estão
            e->setTempo(effectsBpm_);
        }
        for (auto& side : s.eq)
            for (auto& band : side) band.z1 = band.z2 = 0;
        clear(s.direct);
        clear(s.out);
        for (auto& line : s.sends) clear(line);
        for (auto& line : s.keys) clear(line);
        for (auto& line : s.dry) clear(line);
    }
    clickLevel_ = 0;
}

void Engine::letGo(Voice& v) {
    v.hold = std::min(v.hold, std::max(1L, v.age));
    if (v.gate < kForever) v.gate = v.hold;
}

/** Cala a nota sem estalo; a que tem envelope de volume termina por ele. */
void Engine::choke(Voice& v) {
    if (!v.active || v.choke > 0) return;
    if (v.type == Instrument::External) return release(v);
    const auto& cfg = channels_[v.channel].config;
    if (cfg.envelopes[static_cast<int>(Target::Volume)].on) return letGo(v);
    const float seconds = v.type == Instrument::Sampler ? kDeclicks[std::clamp(cfg.declick, 0, 5)].out : 0.003f;
    v.choke = v.chokeLength = std::max(1, static_cast<int>(seconds * sampleRate_));
}

void Engine::shapeLive(Voice& v) {
    const auto m = static_cast<std::size_t>(v.midi);
    const bool live = v.midi > 0;
    const auto& cfg = channels_[v.channel].config;
    const float vibrato = live ? modWheel_ * 0.5f * static_cast<float>(std::sin(2 * kPi * vibratoPhase_)) : 0.0f;
    const float semitones = v.glide + v.now.semitones + cfg.tune + cfg.fine - v.tuned
                            + (live ? bend_[m] + (v.midi != 1 ? bend_[1] : 0.0f) + vibrato : 0.0f);
    const float factor = std::pow(2.0f, semitones / 12.0f);
    v.freq = v.baseFreq * factor;
    v.ratio = v.baseRatio * factor;
    v.sampleStep = v.baseSampleStep * factor;
    if (!live) return;
    const float push = std::max({v.keyPressure, pressure_[m], v.midi != 1 ? pressure_[1] : 0.0f});
    v.velocity = v.baseVelocity * (1 + 0.6f * push);
}

/** O que só depende dos ajustes do canal, para não refazer a conta a cada nota. */
void Engine::prepareChannel(ChannelState& state, bool snap) {
    const auto& cfg = state.config;
    state.moves = false;
    for (int t = 0; t < kTargets; ++t) {
        state.envelopes[t] = EnvelopeSteps(cfg.envelopes[t]);
        state.lfos[t] = LfoSteps(cfg.lfos[t]);
        const bool shaped = cfg.envelopes[t].on && (t == static_cast<int>(Target::Volume) || cfg.envelopes[t].amount != 0);
        state.moves = state.moves || shaped || cfg.lfos[t].amount != 0;
    }
    const auto shapes = [&](Target target) {
        const auto t = static_cast<int>(target);
        return cfg.lfos[t].amount != 0 || (cfg.envelopes[t].on && cfg.envelopes[t].amount != 0);
    };
    state.filtered = (cfg.filterType >= 1 && cfg.filterType <= 3) || cfg.sampleCutoff < kNoFilter - 1 || cfg.xOffset != 0 || cfg.yOffset != 0
                     || shapes(Target::ModX) || shapes(Target::ModY);
    panGains(cfg.volume * volumeGain(cfg.volumeOffset), cfg.pan + cfg.panOffset, state.left.target, state.right.target);
    if (!snap) return;
    state.left.snap(state.left.target);
    state.right.snap(state.right.target);
}

Engine::Moves Engine::movesOf(const Voice& v, const ChannelState& state) const {
    Moves m;
    if (!state.moves) return m;
    const auto& cfg = state.config;
    const auto lfo = [&](Target target) {
        const auto t = static_cast<int>(target);
        return state.lfos[t].at(cfg.lfos[t], v.steps[cfg.lfos[t].tempo], cfg.lfos[t].tempo ? clock_ : clock_ * kFreeSteps * 15 / bpm_);
    };
    const auto both = [&](Target target) {
        const auto t = static_cast<int>(target);
        const auto& e = cfg.envelopes[t];
        return lfo(target) + (e.on && e.amount != 0 ? state.envelopes[t].at(e, v.steps[e.tempo], v.freed[e.tempo]) * e.amount : 0.0f);
    };
    const auto& volume = cfg.envelopes[static_cast<int>(Target::Volume)];
    m.pan = lfo(Target::Pan);
    m.level = std::max(0.0f, 1 + lfo(Target::Volume));
    if (volume.on) m.level *= state.envelopes[static_cast<int>(Target::Volume)].at(volume, v.steps[volume.tempo], v.freed[volume.tempo]);
    m.x = both(Target::ModX);
    m.y = both(Target::ModY);
    m.semitones = both(Target::Pitch) * kPitchReach;
    return m;
}

bool Engine::tuneFilter(Voice& v, const Channel& cfg, const Moves& m, float octaves) {
    const bool synth = v.type == Instrument::Synth;
    const float x = cutoffKnob(synth ? cfg.cutoff : cfg.sampleCutoff) + v.extraX + cfg.xOffset + m.x + octaves / 9.23f;
    // aqui a ressonância pode ficar abaixo do zero do botão: é o que os projetos antigos guardam
    const float y = std::log(cfg.resonance / kLowQ) / std::log(kHighQ / kLowQ) + v.extraY + cfg.yOffset + m.y;
    const auto kind = static_cast<FilterKind>(std::clamp(cfg.filterType, 0, kFilterKinds - 1));
    const bool low = kind != FilterKind::HighPass && kind != FilterKind::BandPass && kind != FilterKind::BandStop;
    if (!synth && !v.shaping && low && x >= 0.9999f && (y <= 0.0001f || cfg.sampleCutoff >= kNoFilter - 1) && v.extraY + cfg.yOffset + m.y <= 0) return false;
    v.shaping = true;
    if (x == v.shapedX && y == v.shapedY && kind == v.shapedKind) return true;
    v.shapedX = x;
    v.shapedY = y;
    v.shapedKind = kind;
    v.shaper.set(kind, sampleRate_, std::clamp(cutoffAt(x), kLowCutoff, kHighCutoff), std::clamp(resonanceAt(y), 0.1f, 24.0f));
    return true;
}

/** Depois de trocar a sequência ou pular: aponta para a primeira nota a partir do cursor. */
void Engine::skipToStep() {
    if (!sequence_) return;
    if (step_ >= sequence_->length) step_ = 0;
    nextNote_ = 0;
    while (nextNote_ < sequence_->notes.size() && sequence_->notes[nextNote_].start < step_) ++nextNote_;
}

void Engine::click(bool strong) {
    static const float high[kClickSounds] = {1600, 2600, 700, 9000, 880}, low[kClickSounds] = {1000, 1900, 480, 6000, 587};
    clickFrequency_ = strong ? high[clickSound_] : low[clickSound_];
    clickLevel_ = 0.3f * clickVolume_ * (clickSound_ == 3 && !strong ? 0.6f : 1.0f);
    clickPhase_ = 0;
}

/** Delays sincronizados acompanham as mudanças de tempo da música. */
void Engine::followTempo(float bpm) {
    if (bpm == effectsBpm_) return;
    effectsBpm_ = bpm;
    for (auto& s : strips_)
        for (auto* e : s.effects)
            if (e) e->setTempo(bpm);
}

/** Uma nota de slide leva as que estão soando (da mesma cor) até a tecla dela, no tempo que ela dura. */
void Engine::slideTo(const Note& note, long samples) {
    for (auto& v : voices_) {
        if (!v.active || v.channel != note.channel || v.midi != 0 || v.colour != note.colour || v.age > v.hold) continue;
        v.glideFrom = v.glide;
        v.glideTo = static_cast<float>(note.key - v.key);
        v.glideAge = 0;
        v.glideLength = std::max(1L, samples);
    }
}

// ---------------- antes de virar som ----------------

void Engine::schedule(const Later& later) {
    if (later_.size() == later_.capacity()) return; // cheio: a repetição se perde, mas nada é alocado aqui
    later_.push_back(later);
    later_.back().order = laterOrder_++;
    std::push_heap(later_.begin(), later_.end());
}

void Engine::forgetNotes() {
    later_.clear();
    if (held_ > 0)
        for (auto& state : channels_) state.held.clear();
    held_ = 0;
}

double Engine::nextEvent() const {
    double next = 1.0e300;
    if (!later_.empty()) next = later_.front().at;
    if (held_ > 0)
        for (const auto& state : channels_) {
            if (state.held.empty()) continue;
            if (state.config.arp.chord < Arpeggio::Octaves) next = std::min(next, state.arpNext);
            else
                for (const auto& h : state.held) next = std::min(next, h.next);
        }
    return next;
}

void Engine::enter(const Note& note, long samples, int midi) {
    if (note.channel < 0 || note.channel >= kMaxChannels || !channels_[note.channel].used) return;
    auto& state = channels_[note.channel];
    if (note.key < state.config.lowKey || note.key > state.config.highKey) return;
    if (state.config.arp.direction == Arpeggio::Off) return sound(note, samples, midi);
    if (state.held.size() == state.held.capacity()) return;
    // com o acorde das próprias notas, uma nota nova só recomeça a escada se ela estava parada
    if (state.held.empty() || state.arpNext > 1.0e200) {
        state.arpNext = clock_;
        state.arpTurn = 0;
    }
    state.held.push_back({note, midi > 0 ? 1.0e300 : clock_ + static_cast<double>(samples) * stepsPerSample_, midi, clock_, 0});
    ++held_;
}

void Engine::expireArps() {
    for (auto& state : channels_) {
        for (auto h = state.held.begin(); h != state.held.end();)
            if (state.config.arp.direction == Arpeggio::Off || h->until <= clock_ + stepsPerSample_ * 0.5) {
                h = state.held.erase(h);
                --held_;
            } else {
                ++h;
            }
    }
}

void Engine::arpNote(ChannelState& state, Held& from, int key, double steps) {
    const auto& a = state.config.arp;
    Note n = from.note;
    n.key = key;
    n.porta = n.porta || a.slide;
    if (key < 0 || key > 131) return;
    double length = from.until - clock_;
    if (steps > 0) length = std::min(length, steps * std::max(0.03, static_cast<double>(a.gate)));
    sound(n, static_cast<long>(std::min(length / stepsPerSample_, 60.0 * sampleRate_)), from.midi);
}

void Engine::arpeggiate() {
    const double now = clock_ + stepsPerSample_ * 0.5;
    // onde a escada está na volta `turn`; `size` é o tamanho dela
    const auto rung = [this](int direction, int turn, int size) {
        if (size < 2) return 0;
        switch (direction) {
            case Arpeggio::Down: return size - 1 - turn % size;
            case Arpeggio::Bounce: turn %= 2 * size - 2; return turn < size ? turn : 2 * size - 2 - turn;
            case Arpeggio::Sticky: turn %= 2 * size; return turn < size ? turn : 2 * size - 1 - turn;
            case Arpeggio::Random: return std::min(size - 1, static_cast<int>((dice_.next() * 0.5f + 0.5f) * static_cast<float>(size)));
            default: return turn % size;
        }
    };
    for (auto& state : channels_) {
        if (state.held.empty()) continue;
        const auto& a = state.config.arp;
        const bool endless = a.time >= kLongestNote;
        const double step = endless ? 1.0e300 : std::max(0.05, static_cast<double>(a.time));
        const int range = std::clamp(a.range, 1, 6), repeat = std::clamp(a.repeat, 1, 6);
        const auto play = [&](Held* const* notes, const int* intervals, int size, int turn) {
            const int at = rung(a.direction, turn, size * repeat * range), octave = at / (size * repeat), which = at % size;
            Held& from = *notes[intervals == nullptr ? which : 0];
            arpNote(state, from, from.note.key + (intervals == nullptr ? 0 : intervals[which]) + octave * 12, endless ? 0 : step);
        };
        if (a.chord >= Arpeggio::Octaves) { // cada nota sobe pelo acorde escolhido
            const auto& chord = kArpChords[std::clamp(a.chord, 0, kArpChordCount - 1)];
            for (auto& h : state.held) {
                if (h.next > now) continue;
                Held* one[1] = {&h};
                play(one, chord.notes, chord.size, h.turn++);
                h.next += step;
            }
            continue;
        }
        if (state.arpNext > now) continue;
        Held* sorted[24];
        int count = 0;
        for (auto& h : state.held) { // as teclas presas, da mais grave para a mais aguda, sem repetir
            int at = count;
            while (at > 0 && sorted[at - 1]->note.key > h.note.key) --at;
            if (at > 0 && sorted[at - 1]->note.key == h.note.key) continue;
            for (int i = count; i > at; --i) sorted[i] = sorted[i - 1];
            sorted[at] = &h;
            ++count;
        }
        if (a.chord == Arpeggio::Sustain && count == 1 && range == 1) { // uma nota só não tem o que arpejar
            arpNote(state, *sorted[0], sorted[0]->note.key, 0);
            state.arpNext = 1.0e300;
            continue;
        }
        play(sorted, nullptr, count, state.arpTurn++);
        state.arpNext += step;
    }
}

void Engine::sound(const Note& note, long samples, int midi) {
    const auto& cfg = channels_[note.channel].config;
    if (cfg.gate < kLongestNote && !((note.porta || cfg.porta) && cfg.fullPorta))
        samples = std::min(samples, std::max(1L, static_cast<long>(cfg.gate / stepsPerSample_)));
    const auto& echo = cfg.echo;
    if (echo.feedback <= 0 || echo.count <= 0) {
        startVoice(note, samples, midi);
        return;
    }
    Note first = note;
    // cópias que soam junto: o volume do conjunto fica parecido com o de uma nota só
    const float level = echo.feedback * 0.5f, together = 1 / std::sqrt(1 + 2 * static_cast<float>(echo.count) * level * level);
    if (echo.fat) first.velocity *= together;
    startVoice(first, samples, midi);
    for (int k = 1; k <= std::min(echo.count, 10); ++k)
        for (const int side : {1, -1}) {
            if (side < 0 && !echo.fat) break;
            const float far = static_cast<float>(k * side);
            Later l;
            l.at = clock_ + echo.time * static_cast<double>(k);
            l.note = note;
            const float pan = note.pan + echo.pan * far;
            l.note.pan = echo.pingPong ? bounce(pan) : std::clamp(pan, -1.0f, 1.0f);
            l.note.modX = note.modX + echo.x * far;
            l.note.modY = note.modY + echo.y * far;
            l.note.fine = note.fine + echo.pitch * far;
            l.note.velocity = echo.fat ? first.velocity * level : std::min(1.0f, note.velocity * std::pow(echo.feedback, static_cast<float>(k)));
            if (l.note.velocity < 0.004f) continue;
            l.samples = samples;
            l.midi = midi;
            l.echo = k;
            if (l.at <= clock_ + stepsPerSample_ * 0.5) startVoice(l.note, samples, midi, k);
            else schedule(l);
        }
}

void Engine::playLater() {
    while (!later_.empty() && later_.front().at <= clock_ + stepsPerSample_ * 0.5) {
        const Later l = later_.front();
        std::pop_heap(later_.begin(), later_.end());
        later_.pop_back();
        if (l.shifted) enter(l.note, l.samples, l.midi);
        else if (!l.off) startVoice(l.note, l.samples, l.midi, l.echo);
        else
            for (auto& v : voices_)
                if (v.active && v.echo == l.echo && v.midi == l.midi && v.source == l.note.key && v.channel == l.note.channel) letGo(v);
    }
}

Engine::Voice* Engine::startVoice(const Note& note, long gateSamples, int midi, int echo) {
    const int channel = note.channel;
    if (channel < 0 || channel >= kMaxChannels || !channels_[channel].used) return nullptr;
    auto& state = channels_[channel];
    const Channel& cfg = state.config;
    const bool external = cfg.type == Instrument::External;
    const int offKey = cfg.root - 60; // quanto a nota-base sobe, a tecla desce
    const int key = external || cfg.keyFirst ? note.key - offKey : note.key;
    const float velocity = note.velocity;
    if (external && (!state.generator || key < 0 || key > 127)) return nullptr;
    if (onNote) {
        Note played = note;
        played.start = static_cast<float>(step_);
        played.length = static_cast<float>(static_cast<double>(gateSamples) * stepsPerSample_);
        onNote(played);
    }
    if (external) // a mesma nota ainda presa soltaria a nova quando acabasse
        for (auto& v : voices_)
            if (v.active && v.type == Instrument::External && v.channel == channel && v.key == key) release(v);
    if (cfg.cutGroup > 0)
        for (auto& v : voices_) // as que começam junto fazem parte do mesmo acorde
            if (v.active && v.age > 0 && channels_[v.channel].config.cutBy == cfg.cutGroup) choke(v);
    if (cfg.mono) {
        for (auto& v : voices_) {
            if (!v.active || v.channel != channel || v.choke > 0 || v.age >= v.hold || v.echo != echo) continue;
            if (external) {
                release(v);
                continue;
            }
            if (v.age == 0) return &v; // duas notas ao mesmo tempo: fica a primeira
            // a que estava soando desliza até a tecla nova
            const float factor = std::pow(2.0f, static_cast<float>(key - v.key) / 12.0f);
            v.glideFrom = v.glide += static_cast<float>(v.key - key);
            v.glideTo = 0;
            v.glideAge = 0;
            v.glideLength = std::max(1L, static_cast<long>(cfg.portaTime / stepsPerSample_));
            v.baseFreq *= factor;
            v.baseRatio *= factor;
            v.baseSampleStep *= factor;
            v.key = key;
            v.source = note.key;
            v.midi = midi;
            v.down = midi > 0;
            v.now.level *= velocity > 0.001f ? v.velocity / velocity : 1.0f; // o volume também desliza, sem degrau
            v.velocity = v.baseVelocity = velocity;
            v.pan = std::clamp(note.pan, -1.0f, 1.0f);
            v.hold = v.age + std::max(1L, gateSamples);
            if (v.gate < kForever) v.gate = v.hold;
            v.freed[0] = v.freed[1] = -1;
            state.lastKey = key;
            return &v;
        }
    }
    if (cfg.polyphony > 0) { // a mais antiga dá lugar à nova
        int count = 0;
        Voice* oldest = nullptr;
        for (auto& v : voices_)
            if (v.active && v.channel == channel && v.choke == 0) {
                ++count;
                if (oldest == nullptr || v.age > oldest->age) oldest = &v;
            }
        if (count >= cfg.polyphony && oldest != nullptr) {
            if (external) release(*oldest);
            else {
                choke(*oldest);
                if (oldest->choke == 0) oldest->choke = oldest->chokeLength = std::max(1, static_cast<int>(0.003f * sampleRate_));
            }
        }
    }
    // Usa uma voz livre; se não houver, rouba a mais antiga.
    Voice* voice = &voices_[0];
    for (auto& v : voices_) {
        if (!v.active) { voice = &v; break; }
        if (v.age > voice->age) voice = &v;
    }
    const SampleData* sample = state.sample ? state.sample->data.get() : nullptr;
    if (cfg.type == Instrument::Sampler && (!sample || sample->left.size() < 2)) return nullptr;
    const int sliceCount = std::clamp(cfg.slices, 0, kMaxSlices);
    if (cfg.type == Instrument::Sampler && cfg.sampleMode == SampleMode::Slices && (key < 60 || key >= 60 + sliceCount)) return nullptr;
    release(*voice); // a voz roubada pode estar segurando uma nota externa
    *voice = Voice{};
    voice->active = true;
    voice->key = key;
    voice->source = note.key;
    voice->channel = channel;
    voice->type = cfg.type;
    voice->velocity = voice->baseVelocity = velocity;
    voice->midi = midi;
    voice->down = midi > 0;
    voice->echo = echo;
    voice->tuned = cfg.tune + cfg.fine;
    const float off = note.fine + voice->tuned - (external || cfg.keyFirst ? 0.0f : static_cast<float>(offKey));
    const float tune = off == 0 ? 1.0f : std::pow(2.0f, off / 12.0f);
    voice->colour = note.colour;
    voice->releaseScale = std::pow(4.0f, note.release * 2 - 1);
    voice->modX = note.modX;
    voice->modY = note.modY;
    // a força e a tecla também mexem no som, para um lado e para o outro do valor do meio
    const float force = (velocity - cfg.byVelocity.middle) * 2, height = (static_cast<float>(note.key) - cfg.byKey.middle) / 60;
    voice->pan = std::clamp(note.pan + force * cfg.byVelocity.pan + height * cfg.byKey.pan, -1.0f, 1.0f);
    // cinco oitavas para cada lado é o que a nota sempre pôde mexer no filtro (quatro no sintetizador)
    voice->extraX = note.modX * (cfg.type == Instrument::Synth ? 4 : 5) / 9.23f + force * cfg.byVelocity.x + height * cfg.byKey.x;
    voice->extraY = note.modY * 3 / 4.84f + force * cfg.byVelocity.y + height * cfg.byKey.y;
    if (const int last = state.lastKey; (note.porta || cfg.porta) && last >= 0 && last != key && !external) {
        voice->glideFrom = voice->glide = static_cast<float>(last - key);
        voice->glideLength = std::max(1L, static_cast<long>(cfg.portaTime / stepsPerSample_));
    }
    state.lastKey = key;
    voice->freq = midiToHz(key) * tune;
    voice->ratio = std::pow(2.0f, (key - 60) / 12.0f) * tune;
    voice->hold = std::max(1L, gateSamples);
    voice->gate = !external && cfg.envelopes[static_cast<int>(Target::Volume)].on ? kForever : voice->hold;
    voice->osc2.phase = 0.37f;
    voice->noise.state = 0x9E3779B9u + static_cast<std::uint32_t>(key) * 2654435761u + static_cast<std::uint32_t>(channel);
    switch (cfg.type) {
        case Instrument::Snare: voice->filter.set(Biquad::Type::HighPass, sampleRate_, 1500 * voice->ratio, 0.7f); break;
        case Instrument::Hat:   voice->filter.set(Biquad::Type::HighPass, sampleRate_, 7000 * voice->ratio, 0.7f); break;
        case Instrument::Clap:  voice->filter.set(Biquad::Type::BandPass, sampleRate_, 1300 * voice->ratio, 1.0f); break;
        case Instrument::Rim:     voice->filter.set(Biquad::Type::BandPass, sampleRate_, 1700 * voice->ratio, 3.0f); break;
        case Instrument::Cowbell: voice->filter.set(Biquad::Type::BandPass, sampleRate_, 800 * voice->ratio, 1.5f); break;
        case Instrument::Cymbal:  voice->filter.set(Biquad::Type::HighPass, sampleRate_, 5000 * voice->ratio, 0.7f); break;
        case Instrument::Synth: {
            for (int i = 0; i < 7; ++i) voice->stack[i].phase = std::fmod(0.137f + 0.618f * static_cast<float>(i), 1.0f);
            break;
        }
        case Instrument::Pluck: { // corda pulsada (Karplus-Strong): começa cheia de ruído
            auto& line = strings_[static_cast<std::size_t>(voice - voices_.data())];
            voice->period = std::clamp(static_cast<int>(std::lround(sampleRate_ / voice->freq)), 2,
                                       static_cast<int>(line.size()));
            for (int i = 0; i < voice->period; ++i) line[static_cast<std::size_t>(i)] = voice->noise.next();
            break;
        }
        case Instrument::Sampler: {
            voice->sample = sample;
            const float hurry = cfg.fit > 0 && effectsBpm_ > 0 ? effectsBpm_ / cfg.fit : 1.0f; // o andamento mudou desde a conta
            const float quick = std::max(0.01f, cfg.speed * (cfg.stretch > 0 ? 1.0f : hurry)); // esticado como uma fita: mais curto é mais agudo
            voice->stretch = std::max(0.01f, cfg.stretch / hurry);
            voice->ratio *= quick;
            voice->sampleStep = sample->rate / sampleRate_ * voice->ratio;
            const double size = static_cast<double>(sample->left.size());
            voice->sampleEnd = size;
            double from = 0, to = size; // o pedaço do áudio que esta nota usa
            const int zones = std::min(cfg.zones, kMaxZones);
            if (zones > 0 && cfg.sampleMode != SampleMode::Slices) { // o arquivo de nota mais próxima
                int best = 0;
                for (int i = 1; i < zones; ++i)
                    if (std::abs(key - cfg.zoneRoot[i]) < std::abs(key - cfg.zoneRoot[best])) best = i;
                from = std::clamp(static_cast<double>(cfg.zoneStart[best]), 0.0, 1.0) * size;
                if (best + 1 < zones) to = std::clamp(static_cast<double>(cfg.zoneStart[best + 1]), 0.0, 1.0) * size;
                voice->samplePosition = from;
                voice->sampleEnd = to;
                voice->ratio = std::pow(2.0f, static_cast<float>(key - cfg.zoneRoot[best]) / 12.0f) * tune * quick;
                voice->sampleStep = sample->rate / sampleRate_ * voice->ratio;
            }
            if (cfg.sampleMode == SampleMode::Slices) { // cada tecla é um pedaço, no tom original
                const int n = key - 60;
                voice->sampleStep = sample->rate / sampleRate_ * tune * quick;
                voice->samplePosition = std::clamp(static_cast<double>(cfg.slice[n]), 0.0, 1.0) * size;
                if (n + 1 < sliceCount) voice->sampleEnd = std::clamp(static_cast<double>(cfg.slice[n + 1]), 0.0, 1.0) * size;
            } else if (cfg.sampleMode != SampleMode::Granular && cfg.loopOn) {
                voice->loopFrom = from + std::clamp(static_cast<double>(cfg.loopStart), 0.0, 1.0) * (to - from);
                voice->loopTo = std::min(size - 1, from + std::clamp(static_cast<double>(cfg.loopEnd), 0.0, 1.0) * (to - from));
            }
            if (cfg.startOffset > 0 && cfg.sampleMode != SampleMode::Slices)
                voice->samplePosition = from + std::clamp(static_cast<double>(cfg.startOffset), 0.0, 1.0) * (to - from);
            voice->fileFrom = voice->samplePosition;
            break;
        }
        case Instrument::External: state.generator->noteOn(key, velocity, 0); break;
        case Instrument::Grand:
            startPiano(*voice, key, velocity);
            voice->ratio *= tune;
            voice->sampleStep *= tune;
            break;
        default: break;
    }
    voice->baseFreq = voice->freq;
    voice->baseRatio = voice->ratio;
    voice->baseSampleStep = voice->sampleStep;
    voice->now = movesOf(*voice, state);
    if (voice->glideLength > 0 || voice->now.semitones != 0 || midi > 0) shapeLive(*voice);
    return voice;
}

/** Ataque, decay e sustain enquanto a nota dura; depois, release. Desliga a voz no fim. */
float Engine::envelopeOf(Voice& v, const Channel& cfg) {
    const float t = static_cast<float>(v.age - 1) / sampleRate_;
    if (v.age <= v.gate) {
        if (t < cfg.attack) v.envelope = t / cfg.attack;
        else v.envelope = cfg.sustain + (1 - cfg.sustain) * fall(t - cfg.attack, std::max(0.01f, cfg.decay) * 2);
        v.releaseLevel = v.envelope;
    } else {
        const float since = static_cast<float>(v.age - v.gate) / sampleRate_;
        const float release = cfg.release * v.releaseScale;
        v.envelope = v.releaseLevel * fall(since, std::max(0.005f, release));
        if (since > release) v.active = false;
    }
    return v.envelope;
}

float Engine::renderSynth(Voice& v) {
    const Channel& cfg = channels_[v.channel].config;
    const float t = static_cast<float>(v.age - 1) / sampleRate_;
    envelopeOf(v, cfg);
    const int target = cfg.lfoDepth > 0 ? cfg.lfoTarget : 0;
    const float lfo = target != 0 ? std::sin(2 * kPi * std::fmod(cfg.lfoRate * t, 1.0f)) * cfg.lfoDepth : 0.0f;
    float dt = v.freq / sampleRate_;
    if (target == 2) dt *= std::pow(2.0f, lfo / 6.0f); // até dois semitons
    const float shape = target == 4 ? cfg.shape + lfo * 0.5f : cfg.shape;
    const auto sound = [&](Oscillator& osc, float step) {
        return cfg.wave == Wave::Table ? osc.morph(shape, step) : osc.next(cfg.wave, step);
    };
    const int voices = std::clamp(static_cast<int>(std::lround(cfg.unison)), 1, 7);
    float mix = 0;
    if (voices == 1) {
        const float spread = std::pow(2.0f, cfg.detune / 1200.0f);
        mix = (sound(v.osc1, dt / spread) + sound(v.osc2, dt * spread)) * 0.5f;
    } else {
        for (int i = 0; i < voices; ++i) { // espalhadas por igual para os dois lados da nota
            const float cents = cfg.detune * 2 * (static_cast<float>(i) / static_cast<float>(voices - 1) - 0.5f);
            mix += sound(v.stack[i], dt * std::pow(2.0f, cents / 1200.0f));
        }
        mix /= std::sqrt(static_cast<float>(voices)) * 1.2f;
    }
    if (cfg.noise > 0) mix += v.noise.next() * cfg.noise * 0.6f;
    if ((v.age & 15) == 1) // o filtro se mexe
        tuneFilter(v, cfg, v.now, cfg.filterEnvelope * v.envelope * 4 + (target == 1 ? lfo * 3 : 0.0f));
    float amp = v.envelope * v.velocity * 0.4f;
    if (target == 3) amp *= std::max(0.0f, 1 - cfg.lfoDepth * 0.5f - lfo * 0.5f);
    return v.shaper.process(mix, 0) * amp;
}

/** Toca pedacinhos sobrepostos do áudio, a partir de um ponto que pode andar ou ficar parado. */
void Engine::renderGrains(Voice& v, const Channel& cfg, float& left, float& right) {
    const auto& data = *v.sample;
    const double size = std::clamp(static_cast<double>(cfg.grainSize), 0.01, 0.5), hop = size / 2;
    const double length = static_cast<double>(data.left.size() - 1) / data.rate;
    const double t = static_cast<double>(v.age - 1) / sampleRate_;
    const auto now = static_cast<long>(std::floor(t / hop));
    left = right = 0;
    for (long g = std::max(0L, now - 1); g <= now; ++g) {
        const double age = t - static_cast<double>(g) * hop;
        if (age >= size) continue;
        const float window = static_cast<float>(std::sin(kPi * age / size));
        // um pequeno sorteio por grão evita o som de metralhadora
        const auto roll = static_cast<std::uint32_t>(g + 1) * 2654435761u + static_cast<std::uint32_t>(v.key) * 40503u;
        const double jitter = (static_cast<double>(roll >> 16) / 65535.0 - 0.5) * size * 0.5;
        double at = cfg.grainPosition * length + static_cast<double>(g) * hop * cfg.grainScan + jitter + age * v.ratio;
        at = std::fmod(at, length);
        if (at < 0) at += length;
        const double frames = at * data.rate;
        const auto index = std::min(static_cast<std::size_t>(frames), data.left.size() - 2);
        const float part = static_cast<float>(frames - static_cast<double>(index));
        left += cubicAt(data.left, index, part) * window * window;
        right += cubicAt(data.right, index, part) * window * window;
    }
}

/** Escolhe a gravação da nota mais próxima e mistura as duas camadas de força em volta de `velocity`. */
void Engine::startPiano(Voice& v, int key, float velocity) {
    const auto* bank = piano_.load(std::memory_order_acquire);
    if (bank == nullptr || bank->empty()) {
        v.active = false;
        return;
    }
    int root = bank->front().root;
    for (const auto& z : *bank)
        if (std::abs(key - z.root) < std::abs(key - root)) root = z.root;
    const PianoZone* soft = nullptr;
    const PianoZone* hard = nullptr;
    for (const auto& z : *bank) {
        if (z.root != root) continue;
        if (z.velocity <= velocity && (soft == nullptr || z.velocity > soft->velocity)) soft = &z;
        if (z.velocity > velocity && (hard == nullptr || z.velocity < hard->velocity)) hard = &z;
    }
    if (soft == nullptr) std::swap(soft, hard);
    v.sample = soft->data.get();
    if (hard != nullptr) {
        v.sample2 = hard->data.get();
        v.mix2 = std::clamp((velocity - soft->velocity) / (hard->velocity - soft->velocity), 0.0f, 1.0f);
    }
    v.ratio = std::pow(2.0f, static_cast<float>(key - root) / 12.0f);
    v.sampleStep = v.sample->rate / sampleRate_ * v.ratio;
}

float Engine::renderPiano(Voice& v, float& right) {
    const Channel& cfg = channels_[v.channel].config;
    const float t = static_cast<float>(v.age) / sampleRate_;
    ++v.age;
    const auto at = static_cast<std::size_t>(v.samplePosition);
    if (v.sample == nullptr || at + 2 > v.sample->left.size()) {
        v.active = false;
        return right = 0;
    }
    const float part = static_cast<float>(v.samplePosition - static_cast<double>(at));
    v.samplePosition += v.sampleStep;
    float l = cubicAt(v.sample->left, at, part), r = cubicAt(v.sample->right, at, part);
    if (v.sample2 != nullptr && at + 2 <= v.sample2->left.size()) {
        l += (cubicAt(v.sample2->left, at, part) - l) * v.mix2;
        r += (cubicAt(v.sample2->right, at, part) - r) * v.mix2;
    }
    // as gravações vêm no mesmo volume: a força da tecla é que dá a dinâmica
    float level = v.velocity * std::sqrt(v.velocity) * 0.6f * std::min(1.0f, t / 0.002f);
    const float hold = static_cast<float>(v.gate) / sampleRate_;
    if (t > hold && v.key < 90) { // o abafador; as notas muito agudas não têm
        const float release = std::max(0.02f, cfg.release * v.releaseScale);
        level *= std::exp(-(t - hold) / (release / 4));
        if (t > hold + release) v.active = false;
    }
    right = r * level;
    return l * level;
}

float Engine::renderVoice(Voice& v, float& right) {
    if (v.type == Instrument::Grand) return renderPiano(v, right);
    if (v.type != Instrument::Sampler) return right = renderMono(v);
    const auto& data = *v.sample;
    const Channel& cfg = channels_[v.channel].config;
    if (cfg.sampleMode == SampleMode::Granular) {
        ++v.age;
        const float level = v.velocity * envelopeOf(v, cfg);
        float l = 0, r = 0;
        renderGrains(v, cfg, l, r);
        right = r * level;
        return l * level;
    }
    float l = 0, r = 0, level = v.velocity;
    const float age = static_cast<float>(v.age) / sampleRate_;
    // solta a tecla, o loop acaba e o resto do áudio toca; com envelope de volume, é ele que termina a nota
    const bool looping = v.loopTo > v.loopFrom + 1 && (v.age < v.hold || cfg.envelopes[static_cast<int>(Target::Volume)].on);
    if (cfg.stretch > 0 && cfg.sampleMode != SampleMode::Slices) {
        if (!renderStretched(v, looping, l, r)) {
            v.active = false;
            return right = 0;
        }
    } else {
        if (!looping) v.direction = 1;
        else if (!cfg.pingPong) {
            if (v.samplePosition >= v.loopTo) v.samplePosition = v.loopFrom + std::fmod(v.samplePosition - v.loopFrom, v.loopTo - v.loopFrom);
        } else if (v.direction > 0 && v.samplePosition >= v.loopTo) {
            v.samplePosition = std::max(v.loopFrom, 2 * v.loopTo - v.samplePosition);
            v.direction = -1;
        } else if (v.direction < 0 && v.samplePosition <= v.loopFrom) {
            v.samplePosition = std::min(v.loopTo, 2 * v.loopFrom - v.samplePosition);
            v.direction = 1;
        }
        const auto at = static_cast<std::size_t>(std::max(0.0, v.samplePosition));
        if (at + 1 >= data.left.size() || v.samplePosition >= v.sampleEnd) {
            v.active = false;
            return right = 0;
        }
        const float part = static_cast<float>(v.samplePosition - static_cast<double>(at));
        if (cfg.sampleMode == SampleMode::Slices) { // o fim da fatia não estala
            const double left = (v.sampleEnd - v.samplePosition) / v.sampleStep;
            level *= static_cast<float>(std::min(1.0, left / (0.002 * sampleRate_)));
        }
        v.samplePosition += v.sampleStep * v.direction;
        l = cubicAt(data.left, at, part);
        r = cubicAt(data.right, at, part);
    }
    ++v.age;
    if (const float in = kDeclicks[std::clamp(cfg.declick, 0, 5)].in; age < in) level *= shapeFade(age / in, FadeCurve::Smooth);
    right = r * level;
    return l * level;
}

/**
 * Muda a duração em tempo real, sem mudar o tom: pedacinhos de 60 ms, um a cada 30 ms, cada um
 * começando onde a música deve estar. Falso quando o áudio acaba.
 */
bool Engine::renderStretched(const Voice& v, bool looping, float& left, float& right) const {
    constexpr double kHop = 0.03;
    const auto& data = *v.sample;
    const double t = static_cast<double>(v.age) / sampleRate_, rate = data.rate / v.stretch;
    if (!looping && v.fileFrom + t * rate >= v.sampleEnd) return false;
    const auto grain = static_cast<long>(std::floor(t / kHop));
    for (long g = std::max(0L, grain - 1); g <= grain; ++g) {
        const double age = t - static_cast<double>(g) * kHop;
        float window = static_cast<float>(std::sin(kPi * age / (2 * kHop)));
        window = grain == 0 ? 1.0f : window * window; // o começo, que é a batida, fica inteiro
        double begins = v.fileFrom + static_cast<double>(g) * kHop * rate;
        if (looping && begins >= v.loopTo) begins = v.loopFrom + std::fmod(begins - v.loopFrom, v.loopTo - v.loopFrom);
        const double at = begins + age * sampleRate_ * v.sampleStep;
        const auto index = static_cast<std::size_t>(std::max(0.0, at));
        if (index + 1 >= data.left.size()) continue;
        const float part = static_cast<float>(at - static_cast<double>(index));
        left += cubicAt(data.left, index, part) * window;
        right += cubicAt(data.right, index, part) * window;
    }
    return true;
}

float Engine::renderMono(Voice& v) {
    const float t = static_cast<float>(v.age) / sampleRate_;
    ++v.age;
    switch (v.type) {
        case Instrument::Kick: {
            const float freq = (45 + 115 * fall(t, 0.12f)) * v.ratio;
            if (t > 0.4f) v.active = false;
            return v.osc1.next(Wave::Sine, freq / sampleRate_) * fall(t, 0.4f) * v.velocity * 0.9f;
        }
        case Instrument::Snare: {
            const float body = v.osc1.next(Wave::Sine, (120 + 100 * fall(t, 0.1f)) * v.ratio / sampleRate_) * fall(t, 0.12f);
            const float noise = v.filter.process(v.noise.next()) * fall(t, 0.18f);
            if (t > 0.2f) v.active = false;
            return (body + noise) * v.velocity * 0.45f;
        }
        case Instrument::Hat:
            if (t > 0.06f) v.active = false;
            return v.filter.process(v.noise.next()) * fall(t, 0.05f) * v.velocity * 0.45f;
        case Instrument::Clap: {
            const float env = t < 0.024f ? fall(std::fmod(t, 0.012f), 0.02f) : fall(t - 0.024f, 0.16f);
            if (t > 0.2f) v.active = false;
            return v.filter.process(v.noise.next()) * env * v.velocity * 0.9f;
        }
        case Instrument::Bass808: {
            const Channel& cfg = channels_[v.channel].config;
            const float length = std::max(0.05f, cfg.length);
            const float glide = t < 0.04f ? std::pow(3.0f, 1 - t / 0.04f) : 1.0f;
            if (t > length) v.active = false;
            const float x = v.osc1.next(Wave::Sine, v.freq * glide / sampleRate_) * fall(t, length) * v.velocity * 0.8f;
            const float k = cfg.drive * 10;
            return (1 + k) * x / (1 + k * std::fabs(x)) * 0.55f;
        }
        case Instrument::FM: {
            const Channel& cfg = channels_[v.channel].config;
            const float hold = std::max(0.01f, static_cast<float>(v.gate) / sampleRate_);
            const float depth = v.freq * cfg.amount * (0.15f + 0.85f * std::exp(-t / std::max(0.01f, cfg.decay / 3)));
            const float modulator = std::sin(2 * kPi * v.modPhase);
            v.modPhase += v.freq * cfg.ratio / sampleRate_;
            v.modPhase -= std::floor(v.modPhase);
            const float out = std::sin(2 * kPi * v.osc1.phase);
            v.osc1.phase += (v.freq + modulator * depth) / sampleRate_;
            v.osc1.phase -= std::floor(v.osc1.phase);
            float amp = std::min(1.0f, t / 0.005f);
            if (t > hold) amp *= std::exp(-(t - hold) / std::max(0.005f, cfg.release / 4));
            if (t > hold + cfg.release + 0.05f) v.active = false;
            return out * amp * v.velocity * 0.4f;
        }
        case Instrument::Pluck: {
            const Channel& cfg = channels_[v.channel].config;
            auto& line = strings_[static_cast<std::size_t>(&v - voices_.data())];
            const long n = v.age - 1;
            const int at = static_cast<int>(n % v.period);
            if (n >= v.period) {
                const float blend = 0.5f - cfg.damping * 0.45f;
                line[static_cast<std::size_t>(at)] =
                    0.996f * ((1 - blend) * line[static_cast<std::size_t>(at)]
                              + blend * line[static_cast<std::size_t>((at + 1) % v.period)]);
            }
            const float hold = static_cast<float>(v.gate) / sampleRate_;
            float amp = v.velocity * 0.6f;
            if (t > hold) amp *= std::exp(-(t - hold) / std::max(0.005f, cfg.release / 2));
            if (t > std::min(2.0f, hold + cfg.release * 3)) v.active = false;
            return line[static_cast<std::size_t>(at)] * amp;
        }
        case Instrument::Tom: {
            const float freq = (90 + 80 * fall(t, 0.15f)) * v.ratio;
            if (t > 0.35f) v.active = false;
            return v.osc1.next(Wave::Sine, freq / sampleRate_) * fall(t, 0.35f) * v.velocity * 0.7f;
        }
        case Instrument::Rim: {
            if (t > 0.04f) v.active = false;
            const float tone = v.osc1.next(Wave::Sine, 1000 * v.ratio / sampleRate_);
            return (v.filter.process(v.noise.next()) * 1.5f + tone * 0.5f) * fall(t, 0.03f) * v.velocity * 0.5f;
        }
        case Instrument::Cowbell: {
            if (t > 0.35f) v.active = false;
            const float mix = v.osc1.next(Wave::Square, 540 * v.ratio / sampleRate_)
                              + v.osc2.next(Wave::Square, 800 * v.ratio / sampleRate_);
            return v.filter.process(mix) * fall(t, 0.3f) * v.velocity * 0.35f;
        }
        case Instrument::Cymbal:
            if (t > 1.4f) v.active = false;
            return v.filter.process(v.noise.next()) * fall(t, 1.2f) * v.velocity * 0.35f;
        case Instrument::Organ: { // síntese aditiva: a fundamental mais alguns harmônicos
            const Channel& cfg = channels_[v.channel].config;
            const float hold = std::max(0.01f, static_cast<float>(v.gate) / sampleRate_);
            const float phase = v.osc1.phase;
            v.osc1.phase += v.freq / sampleRate_;
            v.osc1.phase -= std::floor(v.osc1.phase);
            constexpr int harmonic[5] = {1, 2, 3, 4, 6};
            const Channel& organ = channels_[v.channel].config;
            const float level[5] = {1.0f, organ.h2, organ.h3, organ.h4, organ.h6};
            float out = 0;
            for (int i = 0; i < 5; ++i) {
                if (v.freq * harmonic[i] > sampleRate_ * 0.45f) break; // evita aliasing
                const float bright = i == 0 ? 1.0f : 1.0f - cfg.damping * 0.9f;
                out += std::sin(2 * kPi * phase * harmonic[i]) * level[i] * bright;
            }
            float amp = std::min(1.0f, t / 0.008f);
            if (t > hold) amp *= std::max(0.0f, 1 - (t - hold) / std::max(0.01f, cfg.release));
            if (t > hold + std::max(0.01f, cfg.release)) v.active = false;
            return out * amp * v.velocity * 0.18f;
        }
        case Instrument::Sampler:
        case Instrument::External:
        case Instrument::Grand: break; // tratados em renderVoice
        case Instrument::Synth: return renderSynth(v);
    }
    return 0;
}

/**
 * Soma os trechos de áudio que estão tocando. A posição no arquivo sai direto do cursor da
 * música, então pular, repetir um trecho ou trocar a sequência não precisam de nada especial.
 */
void Engine::mixAudio(int frames) {
    const auto& changes = sequence_->tempo;
    const double now = secondsAt(bpm_, changes, step_);
    const double halfSample = 0.5 / sampleRate_;
    constexpr double kFade = 0.002;
    for (const auto& region : sequence_->audio) {
        auto& channel = channels_[region.channel];
        if (!channel.used) continue;
        const double elapsed = now - secondsAt(bpm_, changes, region.start);
        if (elapsed < -halfSample || elapsed >= region.duration - halfSample) continue;
        const auto& data = *region.sample;
        const std::size_t last = data.left.size() - 1;
        auto& strip = strips_[channel.config.insert];
        strip.fed = true;
        Smoothed l = channel.left, r = channel.right;
        const bool grains = region.speed != 1 || region.pitch != 0 || !region.warp.empty();
        const double ratio = std::pow(2.0, region.pitch / 12.0), way = region.reverse ? -1.0 : 1.0;
        // o segundo do arquivo que se ouve no instante t do trecho
        const auto place = [&](double t) { return region.offset + (region.reverse ? region.duration - t : t) * region.speed; };
        const float panL = std::min(1.0f, 1 - region.pan) * region.gain, panR = std::min(1.0f, 1 + region.pan) * region.gain;
        // soma o arquivo no segundo dado, com o peso dado
        const auto read = [&](double seconds, float weight, float& outL, float& outR) {
            const double at = seconds * data.rate;
            if (at < 0 || at >= static_cast<double>(last)) return;
            const auto index = static_cast<std::size_t>(at);
            const float part = static_cast<float>(at - static_cast<double>(index));
            outL += cubicAt(data.left, index, part) * weight;
            outR += cubicAt(data.right, index, part) * weight;
        };
        for (int i = 0; i < frames; ++i) {
            const double t = std::max(0.0, elapsed + static_cast<double>(i) / sampleRate_);
            const float gainL = l.next(), gainR = r.next();
            if (t >= region.duration) break;
            float soundL = 0, soundR = 0;
            if (!grains) {
                if (!region.reverse && place(t) * data.rate >= static_cast<double>(last)) break;
                read(place(t), 1, soundL, soundR);
            } else {
                // Esticar sem mudar o tom: pedacinhos de 60 ms no tom original, um a cada 30 ms,
                // cada um começando onde a música deve estar. Não guarda nada entre blocos.
                constexpr double kHop = 0.03;
                const auto grain = static_cast<long>(std::floor(t / kHop));
                for (long g = grain - 1; g <= grain; ++g) {
                    const double age = t - static_cast<double>(g) * kHop;
                    const float window = static_cast<float>(std::sin(kPi * age / (2 * kHop)));
                    const double begins = warped(region.warp, place(static_cast<double>(g) * kHop));
                    read(begins + age * ratio * way, window * window, soundL, soundR);
                }
            }
            float fade = 1; // cada ponta entra e sai em dois milésimos, para não estalar
            if (region.in.declick) fade = static_cast<float>(std::min(1.0, (t + halfSample) / kFade));
            if (region.out.declick) fade = std::min(fade, static_cast<float>((region.duration - t) / kFade));
            fade *= region.in.level(t) * region.out.level(region.duration - t);
            strip.bufferL[i] += soundL * gainL * panL * fade;
            strip.bufferR[i] += soundR * gainR * panR * fade;
        }
    }
}

bool Engine::idle(const Strip& s) {
    if (s.fed || s.eqOn || s.direct.delay > 0 || s.out.delay > 0) return false;
    for (int e = 0; e < kSlots; ++e)
        if (s.effects[e] && !s.bypass[e]) return false;
    for (const auto& line : s.sends)
        if (line.delay > 0) return false;
    return true;
}

void Engine::renderSlice(float* left, float* right, int frames) {
    for (auto& s : strips_) {
        std::fill_n(s.bufferL.begin(), frames, 0.0f);
        std::fill_n(s.bufferR.begin(), frames, 0.0f);
        s.fed = false;
    }

    vibratoPhase_ = std::fmod(vibratoPhase_ + 5.5 * frames / sampleRate_, 1.0);
    int count = 0;
    std::array<std::uint64_t, kMaxChannels / 64> sounding{};
    for (auto& v : voices_) {
        if (!v.active) continue;
        ++count;
        sounding[static_cast<std::size_t>(v.channel / 64)] |= std::uint64_t{1} << (v.channel % 64);
        auto& state = channels_[v.channel];
        const auto& cfg = state.config;
        const auto& volume = cfg.envelopes[static_cast<int>(Target::Volume)];
        const float per[2] = {kFreeSteps / sampleRate_, static_cast<float>(stepsPerSample_)};
        if (!volume.on && v.gate >= kForever) v.gate = v.hold;
        const Moves before = v.now;
        if (state.moves) {
            for (int k = 0; k < 2; ++k) {
                if (v.freed[k] < 0 && v.hold <= v.age + frames) v.freed[k] = v.steps[k] + static_cast<float>(std::max(0L, v.hold - v.age)) * per[k];
                v.steps[k] += static_cast<float>(frames) * per[k];
            }
            v.now = movesOf(v, state); // onde os envelopes e LFOs estarão no fim da fatia
        } else {
            v.now = Moves{};
        }
        if (v.glideLength > 0) { // slide e portamento
            v.glideAge += frames;
            const float part = std::min(1.0f, static_cast<float>(v.glideAge) / static_cast<float>(v.glideLength));
            v.glide = v.glideFrom + (v.glideTo - v.glideFrom) * part;
        }
        if (v.type != Instrument::External
            && (v.midi > 0 || v.glideLength > 0 || v.now.semitones != 0 || before.semitones != 0 || cfg.tune + cfg.fine != v.tuned))
            shapeLive(v);
        if (v.glideLength > 0 && v.glideAge >= v.glideLength) v.glideLength = 0;
        if (v.type == Instrument::External) { // quem faz o som é o plugin; aqui só se conta a duração
            const long left = std::max(0L, v.hold - v.age);
            v.age += frames;
            if (left < frames) release(v, static_cast<int>(left));
            continue;
        }
        auto& strip = strips_[cfg.insert];
        strip.fed = true;
        int n = 0;
        while (n < frames && v.active) {
            voiceBuffer_[n] = renderVoice(v, voiceRight_[n]);
            ++n;
        }
        const float whole = static_cast<float>(frames);
        if (v.type != Instrument::Synth && (state.filtered || v.shaping || v.extraX != 0 || v.extraY != 0))
            for (int from = 0; from < n; from += 16) {
                const float part = std::min(1.0f, static_cast<float>(from + 8) / whole);
                Moves m = v.now;
                m.x = before.x + (v.now.x - before.x) * part;
                m.y = before.y + (v.now.y - before.y) * part;
                if (!tuneFilter(v, cfg, m, 0)) break;
                for (int i = from; i < std::min(n, from + 16); ++i) {
                    voiceBuffer_[i] = v.shaper.process(voiceBuffer_[i], 0);
                    voiceRight_[i] = v.shaper.process(voiceRight_[i], 1);
                }
            }
        if (before.level != 1 || v.now.level != 1)
            for (int i = 0; i < n; ++i) {
                const float level = before.level + (v.now.level - before.level) * static_cast<float>(i + 1) / whole;
                voiceBuffer_[i] *= level;
                voiceRight_[i] *= level;
            }
        if (volume.on && v.freed[volume.tempo] >= 0
            && v.steps[volume.tempo] - v.freed[volume.tempo] >= state.envelopes[static_cast<int>(Target::Volume)].release)
            v.active = false;
        if (v.choke > 0) { // some em poucos milésimos, sem estalo
            for (int i = 0; i < n; ++i) {
                const float level = shapeFade(static_cast<float>(std::max(0, v.choke - i)) / static_cast<float>(v.chokeLength), FadeCurve::Smooth);
                voiceBuffer_[i] *= level;
                voiceRight_[i] *= level;
            }
            v.choke -= n;
            if (v.choke <= 0) v.active = false;
        }
        Smoothed l = state.left, r = state.right;
        for (int i = 0; i < n; ++i) { // o panorama da própria nota
            const float pan = std::clamp(v.pan + before.pan + (v.now.pan - before.pan) * static_cast<float>(i + 1) / whole, -1.0f, 1.0f);
            strip.bufferL[i] += voiceBuffer_[i] * l.next() * (pan > 0 ? 1 - pan : 1.0f);
            strip.bufferR[i] += voiceRight_[i] * r.next() * (pan < 0 ? 1 + pan : 1.0f);
        }
    }
    // roda mesmo sem notas: o plugin tem as próprias caudas
    for (auto& channel : channels_) {
        if (!channel.used || !channel.generator) continue;
        channel.generator->render(voiceBuffer_.data(), voiceRight_.data(), frames);
        auto& strip = strips_[channel.config.insert];
        strip.fed = true;
        Smoothed l = channel.left, r = channel.right;
        for (int i = 0; i < frames; ++i) {
            strip.bufferL[i] += voiceBuffer_[i] * l.next();
            strip.bufferR[i] += voiceRight_[i] * r.next();
        }
    }
    if (mixingAudio_) mixAudio(frames);
    if (inL_ != nullptr && inInsert_ >= 0 && inInsert_ < static_cast<int>(strips_.size())) {
        strips_[inInsert_].fed = true;
        for (int i = 0; i < frames; ++i) {
            strips_[inInsert_].bufferL[i] += inL_[inOffset_ + i];
            strips_[inInsert_].bufferR[i] += inR_[inOffset_ + i];
        }
    }
    for (auto& channel : channels_) {
        if (!channel.used) continue;
        for (int i = 0; i < frames; ++i) { channel.left.next(); channel.right.next(); }
    }
    voiceCount_.store(count, std::memory_order_relaxed);
    for (std::size_t i = 0; i < sounding.size(); ++i) sounding_[i].store(sounding[i], std::memory_order_relaxed);

    for (auto& s : strips_)
        if (s.direct.delay > 0) s.direct.process(s.bufferL.data(), s.bufferR.data(), frames);

    // Cada insert é processado depois de tudo o que o alimenta; o Master é o último.
    auto& master = strips_[0];
    for (const int index : routing_->order) {
        auto& s = strips_[index];
        float* l = s.bufferL.data();
        float* r = s.bufferR.data();
        if (idle(s)) { // a maioria dos canais do mixer passa quase o tempo todo assim
            for (auto* fader : {&s.left, &s.right, &s.audible, &s.separation}) fader->snap(fader->target);
            for (auto& level : s.sendLevel) level.snap(level.target);
            stripLevel_[static_cast<std::size_t>(index)] = 0;
            if (index != 0 && index == tapInsert_.load(std::memory_order_acquire))
                if (Tap* tap = tap_.load(std::memory_order_acquire)) tap->push(l, r, frames);
            continue;
        }
        for (int e = 0; e < kSlots; ++e) {
            if (!s.effects[e] || s.bypass[e]) continue;
            const bool blend = s.mix[e].target < 1 || s.mix[e].current < 0.9999f;
            if (blend) {
                std::copy_n(l, frames, dryL_.begin());
                std::copy_n(r, frames, dryR_.begin());
                if (s.dry[e].delay > 0) s.dry[e].process(dryL_.data(), dryR_.data(), frames);
            }
            const bool timed = measuring_.load(std::memory_order_relaxed);
            const auto began = timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            const int source = routing_->sidechain[index][e];
            if (source >= 0) {
                const float* keyL = strips_[source].bufferL.data();
                const float* keyR = strips_[source].bufferR.data();
                if (s.keys[e].delay > 0) {
                    std::copy_n(keyL, frames, keyL_.begin());
                    std::copy_n(keyR, frames, keyR_.begin());
                    s.keys[e].process(keyL_.data(), keyR_.data(), frames);
                    keyL = keyL_.data();
                    keyR = keyR_.data();
                }
                s.effects[e]->processKeyed(l, r, keyL, keyR, frames);
            } else {
                s.effects[e]->process(l, r, frames);
            }
            if (timed) {
                const auto spent = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began).count();
                cost_[static_cast<std::size_t>(index)][static_cast<std::size_t>(e)].fetch_add(static_cast<std::uint32_t>(spent), std::memory_order_relaxed);
            }
            if (blend)
                for (int i = 0; i < frames; ++i) {
                    const float m = s.mix[e].next();
                    l[i] = dryL_[i] + (l[i] - dryL_[i]) * m;
                    r[i] = dryR_[i] + (r[i] - dryR_[i]) * m;
                }
        }
        if (s.swap)
            for (int i = 0; i < frames; ++i) std::swap(l[i], r[i]);
        if (s.invert)
            for (int i = 0; i < frames; ++i) l[i] = -l[i], r[i] = -r[i];
        if (s.separation.target != 0 || std::fabs(s.separation.current) > 0.0001f)
            for (int i = 0; i < frames; ++i) {
                const float middle = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f * (1 - s.separation.next());
                l[i] = middle + side;
                r[i] = middle - side;
            }
        float peak = 0;
        for (int i = 0; i < frames; ++i) {
            if (s.eqOn) {
                for (int b = 0; b < 3; ++b) { l[i] = s.eq[0][b].process(l[i]); r[i] = s.eq[1][b].process(r[i]); }
            }
            const float audible = s.audible.next();
            preL_[i] = l[i] * audible;
            preR_[i] = r[i] * audible;
            l[i] *= s.left.next();
            r[i] *= s.right.next();
            peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])});
        }
        stripLevel_[static_cast<std::size_t>(index)] = peak;
        if (peak > peaks_[index].load(std::memory_order_relaxed)) peaks_[index].store(peak, std::memory_order_relaxed);
        if (index == 0) continue;
        if (index == tapInsert_.load(std::memory_order_acquire))
            if (Tap* tap = tap_.load(std::memory_order_acquire)) tap->push(l, r, frames);
        if (routing_->silent[index]) continue;
        feed(routing_->output[index], l, r, 1.0f, s.out, frames);
        for (int k = 0; k < kSends; ++k) {
            const auto& send = routing_->sends[index][k];
            if (send.to >= 0)
                feed(send.to, send.pre ? preL_.data() : l, send.pre ? preR_.data() : r, s.sendLevel[k], s.sends[k], frames);
        }
    }

    // Limiter de proteção: ataque instantâneo, liberação suave, teto em 0,98.
    const float release = 1.0f - std::exp(-1.0f / (0.1f * sampleRate_));
    for (int i = 0; i < frames; ++i) {
        const float level = std::max(std::fabs(master.bufferL[i]), std::fabs(master.bufferR[i]));
        const float wanted = level > 0.98f ? 0.98f / level : 1.0f;
        limiterGain_ = wanted < limiterGain_ ? wanted : limiterGain_ + (wanted - limiterGain_) * release;
        left[i] = master.bufferL[i] * limiterGain_;
        right[i] = master.bufferR[i] * limiterGain_;
    }
}

void Engine::setAutomated(const Automation& lane, float value, bool snap) {
    if (lane.slot == -2) {
        if (lane.insert < 0 || lane.insert >= kMaxChannels) return;
        auto& state = channels_[lane.insert];
        if (lane.field != nullptr) lane.field(state.config) = value;
        else (lane.param == 0 ? state.config.volume : state.config.pan) = value;
        prepareChannel(state, snap);
        return;
    }
    if (lane.insert < 0 || lane.insert >= kInserts) return;
    auto& s = strips_[lane.insert];
    if (lane.slot < 0) {
        (lane.param == 0 ? s.volume : s.pan) = value;
        panGains(s.volume, s.pan, s.left.target, s.right.target);
        if (snap) {
            s.left.snap(s.left.target);
            s.right.snap(s.right.target);
        }
    } else if (lane.slot < kSlots && s.effects[lane.slot]) {
        s.effects[lane.slot]->setParam(lane.param, value);
    }
}

void Engine::automate(bool live) {
    if (!sequence_) return;
    for (auto& lane : sequence_->automation) {
        if (lane.modulator != Modulator::None) {
            const float value = modulate(lane, live);
            if (lane.isApplied && value == lane.applied) continue;
            lane.applied = value;
            lane.isApplied = true;
            setAutomated(lane, value, false);
            continue;
        }
        if (lane.points.empty() || (!live && !automating_)) continue;
        float value = lane.rest;
        if (live) {
            double at = step_;
            if (!lane.windows.empty()) { // onde a música está dentro da última janela que já começou
                auto w = std::upper_bound(lane.windows.begin(), lane.windows.end(), at, [](double step, const AutomationWindow& next) { return step < next.start; });
                if (w != lane.windows.begin()) --w;
                at = std::clamp(at - w->start, 0.0, static_cast<double>(w->length)) + w->skip;
            }
            value = valueAt(lane.points, at);
            if (lane.isApplied && value == lane.applied) continue;
        }
        lane.applied = value;
        lane.isApplied = live;
        setAutomated(lane, value, live && !automating_); // ao dar play, já começa no valor certo
    }
}

void Engine::forgetAutomated(int insert) {
    if (sequence_)
        for (auto& lane : sequence_->automation)
            if (lane.slot != -2 && lane.insert == insert) lane.isApplied = false;
}

void Engine::forgetChannel(int channel) {
    if (sequence_)
        for (auto& lane : sequence_->automation)
            if (lane.slot == -2 && lane.insert == channel) lane.isApplied = false;
}

float Engine::modulate(Automation& lane, bool live) {
    if (lane.modulator == Modulator::Follower) {
        const float level = stripLevel_[static_cast<std::size_t>(std::clamp(lane.source, 0, kInserts - 1))];
        // sobe depressa e desce devagar, senão o controle tremeria
        lane.follow += (level - lane.follow) * (level > lane.follow ? 0.4f : 0.02f);
        return lane.low + (lane.high - lane.low) * std::min(1.0f, lane.follow * 2);
    }
    const double period = std::max(0.25f, lane.period);
    const double at = (live ? step_ : clock_) / period;
    const float part = static_cast<float>(at - std::floor(at));
    float wave = 0; // de 0 a 1
    switch (lane.modulator) {
        case Modulator::Sine: wave = 0.5f - 0.5f * std::cos(2 * kPi * part); break;
        case Modulator::Triangle: wave = part < 0.5f ? part * 2 : 2 - part * 2; break;
        case Modulator::Ramp: wave = part; break;
        case Modulator::Square: wave = part < 0.5f ? 1.0f : 0.0f; break;
        case Modulator::Random: { // um sorteio por volta, sempre o mesmo para a mesma volta
            auto seed = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::floor(at))) * 2654435761u + 12345u;
            seed ^= seed >> 15;
            seed *= 2246822519u;
            wave = static_cast<float>(seed >> 16) / 65535.0f;
            break;
        }
        default: break;
    }
    return lane.low + (lane.high - lane.low) * wave;
}

void Engine::process(float* left, float* right, int frames) {
    const ScopedFlushDenormals noDenormals;
    applyCommands();
    started_ = true;
    songFrom_ = frames;
    int done = 0;
    while (done < frames) {
        int slice = std::min(kBlock, frames - done);
        inOffset_ = done;
        mixingAudio_ = false;
        const bool counting = playing_ && sequence_ && countSteps_ > 0;
        const bool live = playing_ && sequence_ && !counting;
        automate(live);
        automating_ = live;
        if (playing_ && sequence_ && !counting) songFrom_ = std::min(songFrom_, done);
        double stepsPerSample = bpm_ * 4.0 / (60.0 * sampleRate_);
        stepsPerSample_ = stepsPerSample;
        if (held_ > 0) expireArps();
        double end = 0, back = 0; // onde a música salta (o fim do trecho repetido ou da sequência, ou um marcador) e para onde
        bool once = false;        // o salto é o que foi pedido, e não se repete
        // a troca marcada acontece na primeira amostra de uma divisão da grade
        if (live && pending_ && !garbage_.full()) {
            const double line = pendingGrid_ > 0 ? std::floor((step_ + stepsPerSample * 0.5) / pendingGrid_) * pendingGrid_ : step_;
            if (step_ - line < stepsPerSample) takePending();
        }
        if (playing_ && sequence_) {
            const auto& notes = sequence_->notes;
            const auto& meter = sequence_->meter;
            const auto& changes = sequence_->tempo;
            // a mesma folga de meia amostra das notas, senão a mudança de tempo atrasaria uma fatia
            const float bpm = tempoAt(bpm_, changes, step_ + stepsPerSample * 0.5);
            followTempo(bpm);
            stepsPerSample = stepsPerSample_ = bpm * 4.0 / (60.0 * sampleRate_);
            const double beatSteps = meter.beatSteps();
            if (counting) { // um compasso de cliques, sem notas
                const double beat = std::floor((countDone_ + stepsPerSample * 0.5) / beatSteps) * beatSteps;
                if (countDone_ - beat < stepsPerSample * 0.5) click(std::lround(beat) % meter.barSteps() == 0);
                const double next = std::min(countSteps_, beat + beatSteps);
                const double until = std::ceil((next - countDone_) / stepsPerSample - 0.5);
                slice = std::max(1, static_cast<int>(std::min<double>(slice, until)));
            } else {
                const bool looping = sequence_->loopEnd > 0 && step_ < sequence_->loopEnd;
                end = looping ? sequence_->loopEnd : sequence_->length;
                back = looping ? sequence_->loopStart : sequence_->restart;
                for (const auto& jump : sequence_->jumps) {
                    if (looping || jump.at >= end) break;
                    if (jump.at <= step_ + stepsPerSample * 0.5) continue; // saindo do próprio marcador, segue em frente
                    end = jump.at;
                    back = jump.to;
                    break;
                }
                if (onceAt_ >= 0) { // se a hora dele já passou, salta na próxima amostra
                    once = true;
                    end = std::min(end, std::max(onceAt_, step_ + stepsPerSample));
                    back = onceTo_;
                }
                // Dispara tudo o que começa nesta amostra...
                while (nextNote_ < notes.size() && notes[nextNote_].start <= step_ + stepsPerSample * 0.5
                       && notes[nextNote_].start < end) {
                    const Note& n = notes[nextNote_++];
                    if (n.muted || (n.chance < 1 && dice_.next() * 0.5f + 0.5f >= n.chance)) continue;
                    const double samples = changes.empty()
                                               ? n.length / stepsPerSample
                                               : (secondsAt(bpm_, changes, n.start + n.length) - secondsAt(bpm_, changes, n.start)) * sampleRate_;
                    if (n.slide) {
                        slideTo(n, static_cast<long>(samples));
                        continue;
                    }
                    const float shift = n.channel >= 0 && n.channel < kMaxChannels ? channels_[n.channel].config.shift : 0.0f;
                    if (shift <= 0) {
                        enter(n, static_cast<long>(samples), 0);
                        continue;
                    }
                    Later later;
                    later.at = clock_ + shift;
                    later.note = n;
                    later.samples = static_cast<long>(samples);
                    later.shifted = true;
                    schedule(later);
                }
                // ...e corta a fatia exatamente na próxima nota, mudança de tempo ou fim do loop.
                double next = end;
                if (nextNote_ < notes.size()) next = std::min<double>(next, notes[nextNote_].start);
                if (pending_ && pendingGrid_ > 0)
                    next = std::min(next, (std::floor((step_ + stepsPerSample * 0.5) / pendingGrid_) + 1) * pendingGrid_);
                for (const auto& c : changes)
                    if (c.step > step_ + stepsPerSample * 0.5) {
                        next = std::min<double>(next, c.step);
                        break;
                    }
                // os trechos de áudio começam e terminam em fatias exatas
                for (const auto& r : sequence_->audio) {
                    const double limit = step_ + stepsPerSample * 0.5;
                    if (r.start > limit) {
                        next = std::min<double>(next, r.start);
                        continue;
                    }
                    const double stop = stepAt(bpm_, changes, secondsAt(bpm_, changes, r.start) + r.duration);
                    if (stop > limit) next = std::min(next, stop);
                }
                mixingAudio_ = !sequence_->audio.empty();
                if (metronome_) {
                    // o tempo do compasso que começa nesta amostra, se houver
                    const auto section = meterAt(meter, sequence_->meters, step_ + stepsPerSample * 0.5);
                    const double each = section.meter.beatSteps();
                    const double beat = section.start + std::floor((step_ + stepsPerSample * 0.5 - section.start) / each) * each;
                    if (step_ - beat < stepsPerSample * 0.5)
                        click(std::lround(beat - section.start) % section.meter.barSteps() == 0);
                    next = std::min({next, beat + each, section.end});
                }
                const double until = std::ceil((next - step_) / stepsPerSample - 0.5);
                slice = std::max(1, static_cast<int>(std::min<double>(slice, until)));
            }
        }
        if (!later_.empty()) playLater();
        if (held_ > 0) arpeggiate();
        if (held_ > 0 || !later_.empty()) // a próxima nota do arpejador ou do eco também começa na amostra certa
            slice = std::max(1, static_cast<int>(std::min<double>(slice, std::ceil((nextEvent() - clock_) / stepsPerSample - 0.5))));
        renderSlice(left + done, right + done, slice);
        clock_ += slice * stepsPerSample;
        if (audition_ != nullptr) {
            const auto& d = *audition_->data;
            const double step = d.rate / sampleRate_;
            for (int i = done; i < done + slice && auditionAt_ + 1 < static_cast<double>(d.left.size()); ++i, auditionAt_ += step) {
                const auto n = static_cast<std::size_t>(auditionAt_);
                const float t = static_cast<float>(auditionAt_ - static_cast<double>(n));
                left[i] = std::clamp(left[i] + (d.left[n] + (d.left[n + 1] - d.left[n]) * t) * 0.8f, -1.0f, 1.0f);
                right[i] = std::clamp(right[i] + (d.right[n] + (d.right[n + 1] - d.right[n]) * t) * 0.8f, -1.0f, 1.0f);
            }
        }
        if (clickLevel_ > 0) {
            static const float lasts[kClickSounds] = {0.008f, 0.004f, 0.014f, 0.012f, 0.03f};
            const float fade = std::exp(-1.0f / (lasts[clickSound_] * sampleRate_));
            for (int i = done; i < done + slice; ++i) {
                float shape = clickPhase_ < 0.5 ? 1.0f : -1.0f;
                if (clickSound_ == 3) { // chimbal: ruído sem os graves
                    const float hiss = dice_.next();
                    shape = hiss - clickNoise_;
                    clickNoise_ = hiss;
                } else if (clickSound_ == 4) { // cowbell: duas ondas quadradas desencontradas
                    clickPhase2_ += clickFrequency_ * 1.481 / sampleRate_;
                    clickPhase2_ -= std::floor(clickPhase2_);
                    shape = (shape + (clickPhase2_ < 0.5 ? 1.0f : -1.0f)) * 0.6f;
                }
                const float click = clickLevel_ * shape;
                left[i] = std::clamp(left[i] + click, -1.0f, 1.0f);
                right[i] = std::clamp(right[i] + click, -1.0f, 1.0f);
                clickPhase_ += clickFrequency_ / sampleRate_;
                clickPhase_ -= std::floor(clickPhase_);
                clickLevel_ *= fade;
                if (clickLevel_ < 0.0005f) clickLevel_ = 0; // aqui dentro: não depende do tamanho do buffer
            }
        }
        done += slice;
        if (counting) {
            countDone_ += slice * stepsPerSample;
            if (countDone_ >= countSteps_ - stepsPerSample * 0.5) {
                countSteps_ = countDone_ = 0;
                countingIn_.store(false, std::memory_order_relaxed);
            }
        } else if (playing_ && sequence_) {
            step_ += slice * stepsPerSample;
            if (step_ >= end - stepsPerSample * 0.5 && back < 0) { // um marcador de pausa
                step_ = end;
                playing_ = false;
                paused_.store(true, std::memory_order_relaxed);
                clickLevel_ = 0;
                skipToStep();
                forgetNotes();
                for (auto& v : voices_) release(v);
            } else if (step_ >= end - stepsPerSample * 0.5) {
                step_ = back + std::max(0.0, step_ - end);
                if (once) onceAt_ = -1;
                // volta para a primeira nota do trecho; as anteriores não tocam de novo
                nextNote_ = 0;
                while (nextNote_ < sequence_->notes.size() && sequence_->notes[nextNote_].start < back) ++nextNote_;
            }
        }
    }
    position_.store(static_cast<float>(step_), std::memory_order_relaxed);
    inL_ = inR_ = nullptr; // vale só para este bloco
}

} // namespace zest
