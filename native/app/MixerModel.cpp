#include "MixerModel.hpp"
#include "FileValues.hpp"
#include <algorithm>

using namespace fileio;

// ---------------- efeitos ----------------

namespace {
int nextId() {
    static int last = 0; // só a thread da interface cria efeitos
    return ++last;
}
} // namespace

PluginSlot makeSlot(zest::EffectType type) {
    PluginSlot slot;
    slot.id = nextId();
    slot.type = type;
    const auto& info = zest::effectInfo(type);
    for (int p = 0; p < info.count; ++p) slot.params[static_cast<size_t>(p)] = info.params[p].def;
    return slot;
}

PluginSlot copyOf(const PluginSlot& slot) {
    auto copy = slot;
    if (!copy.empty()) copy.id = nextId();
    return copy;
}
MixerInsert copyOf(const MixerInsert& insert) {
    auto copy = insert;
    for (auto& slot : copy.slots) slot = copyOf(slot);
    copy.armed = false;
    return copy;
}

juce::String slotName(const PluginSlot& slot) {
    if (slot.name.isNotEmpty() || slot.empty()) return slot.name;
    return slot.type == zest::EffectType::External ? slot.pluginName : juce::String::fromUTF8(zest::effectInfo(slot.type).name);
}

// ---------------- canal ----------------

PluginSlot* MixerInsert::slot(int id) {
    const int place = placeOf(id);
    return place < 0 ? nullptr : &slots[static_cast<size_t>(place)];
}
int MixerInsert::placeOf(int id) const {
    for (size_t i = 0; i < slots.size(); ++i)
        if (id != 0 && slots[i].id == id) return static_cast<int>(i);
    return -1;
}
bool MixerInsert::hasEffects() const {
    return std::any_of(slots.begin(), slots.end(), [](const PluginSlot& s) { return !s.empty(); });
}
int MixerInsert::freePlace() const {
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].empty()) return static_cast<int>(i);
    return static_cast<int>(slots.size()) < zest::kSlots ? static_cast<int>(slots.size()) : -1;
}
void MixerInsert::put(int place, PluginSlot effect) {
    if (place < 0 || place >= zest::kSlots) return;
    if (static_cast<int>(slots.size()) <= place) slots.resize(static_cast<size_t>(place) + 1);
    slots[static_cast<size_t>(place)] = std::move(effect);
    places = juce::jmax(places, place + 1);
}
void MixerInsert::clear(int place) {
    if (place < 0 || place >= static_cast<int>(slots.size())) return;
    slots[static_cast<size_t>(place)] = {};
    while (!slots.empty() && slots.back().empty()) slots.pop_back();
}
bool MixerInsert::add(PluginSlot effect) {
    const int place = freePlace();
    if (place < 0) return false;
    put(place, std::move(effect));
    return true;
}
zest::Route* MixerInsert::routeTo(int insert) {
    const auto found = std::find_if(routes.begin(), routes.end(), [insert](const zest::Route& r) { return r.to == insert; });
    return found == routes.end() ? nullptr : &*found;
}
void MixerInsert::unroute(int insert) {
    routes.erase(std::remove_if(routes.begin(), routes.end(), [insert](const zest::Route& r) { return r.to == insert; }), routes.end());
}

// ---------------- controles ----------------

bool stripRange(int control, float& low, float& high) {
    low = 0;
    high = 1;
    if (control == zest::kStripVolume || control >= zest::kStripRoute) {
        high = kMaxVolumeKnob;
        return control < zest::kStripRoute + zest::kInserts;
    }
    if (control == zest::kStripPan || control == zest::kStripSeparation) {
        low = -1;
        return true;
    }
    if (control >= zest::kStripEqGain && control < zest::kStripEqGain + zest::kEqBands) {
        low = -zest::kMaxEqDb;
        high = zest::kMaxEqDb;
        return true;
    }
    return control == zest::kStripOn || (control >= zest::kStripEqFrequency && control < zest::kStripEqWidth + zest::kEqBands);
}

zest::Scale stripScale(int control) {
    if (control == zest::kStripVolume || control >= zest::kStripRoute) return zest::Scale::Volume;
    return control >= zest::kStripEqFrequency && control < zest::kStripEqWidth ? zest::Scale::EqFrequency : zest::Scale::Value;
}

namespace {
/** Qual faixa do equalizador e o que muda nela (0 ganho, 1 frequência, 2 largura); falso se não é do equalizador. */
bool eqControl(int control, size_t& band, int& what) {
    const int which = control - zest::kStripEqGain;
    if (which < 0 || which >= 3 * zest::kEqBands) return false;
    band = static_cast<size_t>(which % zest::kEqBands);
    what = which / zest::kEqBands;
    return true;
}
} // namespace

std::optional<float> stripValue(const MixerInsert& m, int control) {
    if (control >= zest::kStripRoute) {
        const auto* route = m.routeTo(control - zest::kStripRoute);
        if (route == nullptr) return {};
        return zest::volumeKnob(route->level);
    }
    size_t band = 0;
    int what = 0;
    if (eqControl(control, band, what)) return what == 0 ? m.eq[band].gain : what == 1 ? zest::eqTurn(m.eq[band].frequency) : m.eq[band].width;
    switch (control) {
        case zest::kStripVolume: return zest::volumeKnob(m.volume);
        case zest::kStripPan: return m.pan;
        case zest::kStripSeparation: return m.separation;
        case zest::kStripOn: return m.muted ? 0.0f : 1.0f;
        default: return {};
    }
}

bool setStripValue(MixerInsert& m, int control, float value) {
    float low = 0, high = 1;
    if (!stripRange(control, low, high)) return false;
    value = juce::jlimit(low, high, value);
    if (control >= zest::kStripRoute) {
        auto* route = m.routeTo(control - zest::kStripRoute);
        if (route != nullptr) route->level = zest::volumeGain(value);
        return route != nullptr;
    }
    size_t band = 0;
    int what = 0;
    if (eqControl(control, band, what)) (what == 0 ? m.eq[band].gain : what == 1 ? m.eq[band].frequency : m.eq[band].width) = what == 1 ? zest::eqFrequency(value) : value;
    else if (control == zest::kStripVolume) m.volume = zest::volumeGain(value);
    else if (control == zest::kStripPan) m.pan = value;
    else if (control == zest::kStripSeparation) m.separation = value;
    else m.muted = value < 0.5f;
    return true;
}

bool slotRange(const PluginSlot& slot, int control, float& low, float& high) {
    low = 0;
    high = 1;
    if (slot.empty()) return false;
    if (control == zest::kSlotMix || control == zest::kSlotOn) return true;
    const auto& about = zest::effectInfo(slot.type);
    if (control < 0 || control >= about.count) return false;
    low = about.params[control].min;
    high = about.params[control].max;
    return true;
}
std::optional<float> slotValue(const PluginSlot& slot, int control) {
    float low = 0, high = 1;
    if (!slotRange(slot, control, low, high)) return {};
    if (control == zest::kSlotMix) return slot.mix;
    if (control == zest::kSlotOn) return slot.on ? 1.0f : 0.0f;
    return slot.params[static_cast<size_t>(control)];
}
bool setSlotValue(PluginSlot& slot, int control, float value) {
    float low = 0, high = 1;
    if (!slotRange(slot, control, low, high)) return false;
    value = juce::jlimit(low, high, value);
    if (control == zest::kSlotMix) slot.mix = value;
    else if (control == zest::kSlotOn) slot.on = value >= 0.5f;
    else slot.params[static_cast<size_t>(control)] = value;
    return true;
}

// ---------------- arquivo ----------------

namespace {
/** Plugins gravados pelo nome ("reverb") e parâmetros por chave, para o formato aguentar mudanças. */
juce::var slotState(const PluginSlot& slot) {
    if (slot.empty()) return {};
    const auto& about = zest::effectInfo(slot.type);
    Differences d;
    d.object->setProperty("type", about.key);
    d.object->setProperty("on", slot.on);
    d.flag("locked", slot.locked);
    if (slot.type == zest::EffectType::External) {
        d.object->setProperty("plugin", slot.plugin);
        d.object->setProperty("name", slot.pluginName);
        d.object->setProperty("state", slot.pluginState);
    }
    if (slot.impulse != nullptr) {
        d.object->setProperty("impulse", encodeSample(slot.impulse));
        d.object->setProperty("impulseName", slot.impulseName);
    }
    d.whole("sidechain", slot.sidechain, -1);
    d.number("mix", slot.mix, 1);
    d.text("title", slot.name);
    d.text("preset", slot.preset);
    d.whole("colour", slot.colour, 0);
    auto* params = new juce::DynamicObject();
    for (int p = 0; p < about.count; ++p) params->setProperty(about.params[p].key, slot.params[static_cast<size_t>(p)]);
    d.object->setProperty("params", juce::var(params));
    return d.state;
}

/** Vazio se o tipo do efeito é desconhecido. */
PluginSlot readSlot(const juce::var& data) {
    const auto key = data.getProperty("type", {}).toString();
    PluginSlot slot;
    if (key == "external") {
        slot = makeSlot(zest::EffectType::External);
        slot.plugin = data.getProperty("plugin", {}).toString();
        slot.pluginName = data.getProperty("name", "Plugin").toString().substring(0, 128);
        slot.pluginState = data.getProperty("state", {}).toString();
    }
    for (int t = 0; t < zest::kEffectTypes && slot.empty(); ++t) {
        const auto type = static_cast<zest::EffectType>(t);
        const auto& info = zest::effectInfo(type);
        if (key != info.key) continue;
        slot = makeSlot(type);
        if (const auto sound = data.getProperty("impulse", {}).toString(); sound.isNotEmpty()) {
            slot.impulse = decodeSample(sound);
            slot.impulseName = data.getProperty("impulseName", {}).toString().substring(0, 128);
        }
        slot.sidechain = static_cast<int>(data.getProperty("sidechain", -1));
        const auto params = data.getProperty("params", {});
        for (int p = 0; p < info.count; ++p)
            slot.params[static_cast<size_t>(p)] = property(params, info.params[p].key, info.params[p].def, info.params[p].min, info.params[p].max);
    }
    slot.on = static_cast<bool>(data.getProperty("on", true));
    slot.locked = static_cast<bool>(data.getProperty("locked", false));
    slot.mix = property(data, "mix", 1, 0, 1);
    slot.name = data.getProperty("title", {}).toString().substring(0, 64);
    slot.preset = data.getProperty("preset", {}).toString().substring(0, 128);
    slot.colour = static_cast<juce::uint32>(static_cast<juce::int64>(data.getProperty("colour", 0)));
    return slot;
}

constexpr double kMostDelay = zest::kMaxTrackDelay;
double readSeconds(const juce::var& v) { return juce::jlimit(-kMostDelay, kMostDelay, static_cast<double>(v)); }

/** O número de uma escolha, preso às que existem. */
template <class Choice>
Choice readChoice(const juce::var& data, const char* key, Choice usual, Choice last) {
    return static_cast<Choice>(juce::jlimit(0, static_cast<int>(last), static_cast<int>(data.getProperty(key, static_cast<int>(usual)))));
}

/** Até a versão 12, uma saída e uma lista de envios; duas ligações com o mesmo destino viram uma. */
std::vector<zest::Route> olderRoutes(const juce::var& m) {
    std::vector<zest::Route> routes{{static_cast<int>(m.getProperty("output", 0))}};
    const auto sends = m.getProperty("sends", {});
    for (int k = 0; sends.isArray() && k < juce::jmin(64, sends.size()); ++k) {
        const auto s = sends[k];
        if (!s.isArray() || s.size() != 3) continue;
        const zest::Route send{static_cast<int>(s[0]), number(s[1], 0, 1.25f), static_cast<bool>(s[2])};
        const auto same = std::find_if(routes.begin(), routes.end(), [&send](const zest::Route& r) { return r.to == send.to; });
        if (same == routes.end()) routes.push_back(send);
        else same->level = juce::jmin(kMaxVolume, same->level + send.level);
    }
    return routes;
}
} // namespace

juce::var effectState(const PluginSlot& slot) { return slotState(slot); }
PluginSlot readEffect(const juce::var& state) { return state.isObject() ? readSlot(state) : PluginSlot{}; }

int readSlots(const juce::var& data, std::vector<PluginSlot>& out) {
    int lost = 0;
    out.clear();
    for (int i = 0; data.isArray() && i < juce::jmin(zest::kSlots, data.size()); ++i) {
        out.push_back(data[i].isObject() ? readSlot(data[i]) : PluginSlot{});
        lost += data[i].isObject() && out.back().empty();
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return lost;
}

zest::EqCurve olderEq(float low, float mid, float high) {
    auto eq = zest::flatEq();
    const float shelf = 0.88f / 1.87f; // a largura que dá a rampa de antes (Q 0,707)
    if (low != 0) eq[0] = {low, 150, shelf};
    if (mid != 0) eq[1] = {mid, 1000, std::log(0.8f / 0.097f) / 6.8f}; // Q 0,8
    if (high != 0) eq[2] = {high, 6000, shelf};
    return eq;
}

juce::var insertState(const MixerInsert& m) {
    const MixerInsert usual;
    Differences d;
    d.text("name", m.name);
    d.number("volume", m.volume, 1);
    d.number("pan", m.pan, 0);
    d.flag("muted", m.muted);
    d.flag("locked", m.locked);
    if (!(m.eq == usual.eq)) {
        juce::Array<juce::var> bands;
        for (const auto& band : m.eq) bands.add(juce::Array<juce::var>{band.gain, band.frequency, band.width});
        d.list("eq", bands);
    }
    juce::Array<juce::var> slots, routes;
    for (const auto& slot : m.slots) slots.add(slotState(slot));
    d.list("slots", slots);
    d.whole("places", m.places, usual.places);
    if (!m.effectsOn) d.object->setProperty("effects", false);
    if (!(m.routes == usual.routes)) {
        for (const auto& r : m.routes) routes.add(juce::Array<juce::var>{r.to, r.level, r.pre});
        d.object->setProperty("routes", routes);
    }
    if (m.invert || m.swap || !juce::exactlyEqual(m.separation, 0.0f)) d.list("shape", {m.invert, m.swap, m.separation});
    d.number("delay", m.delay, 0);
    d.whole("bypass", static_cast<int>(m.bypass), 0);
    if (m.hasInput()) d.list("input", {m.input[0], m.input[1]});
    d.whole("pickup", static_cast<int>(m.pickup), static_cast<int>(usual.pickup));
    d.whole("listen", static_cast<int>(m.listen), static_cast<int>(usual.listen));
    d.number("inputDelay", m.inputDelay, 0);
    if (!m.placeTakes) d.object->setProperty("placeTakes", false);
    d.whole("device", m.device, usual.device);
    if (!m.deviceWaits) d.object->setProperty("deviceWaits", false);
    d.whole("colour", m.colour, 0);
    d.text("icon", m.icon);
    d.whole("dock", static_cast<int>(m.dock), 0);
    d.flag("divider", m.divider);
    return d.state;
}

int readInsert(const juce::var& data, MixerInsert& m, int version) {
    m = {};
    const auto flag = [&data](const char* key, bool usual) { return static_cast<bool>(data.getProperty(key, usual)); };
    m.name = data.getProperty("name", {}).toString().substring(0, 64);
    m.volume = property(data, "volume", 1, 0, kMaxVolume);
    m.pan = property(data, "pan", 0, -1, 1);
    m.muted = flag("muted", false);
    m.locked = flag("locked", false);
    if (const auto eq = data.getProperty("eq", {}); eq.isArray() && eq.size() == zest::kEqBands) {
        const float most = zest::kMaxEqDb;
        if (version < 13) m.eq = olderEq(number(eq[0], -most, most), number(eq[1], -most, most), number(eq[2], -most, most));
        for (int b = 0; version >= 13 && b < zest::kEqBands; ++b)
            if (const auto band = eq[b]; band.isArray() && band.size() == 3)
                m.eq[static_cast<size_t>(b)] = {number(band[0], -most, most), number(band[1], zest::kEqLowest, zest::eqFrequency(1)), number(band[2], 0, 1)};
    }
    const int lost = readSlots(data.getProperty("slots", {}), m.slots);
    m.places = juce::jlimit(juce::jmax(1, static_cast<int>(m.slots.size())), zest::kSlots, static_cast<int>(data.getProperty("places", kFirstPlaces)));
    m.effectsOn = flag("effects", true);
    if (version < 13) m.routes = olderRoutes(data);
    else if (const auto routes = data.getProperty("routes", {}); routes.isArray()) {
        m.routes.clear();
        for (int k = 0; k < juce::jmin(zest::kInserts, routes.size()); ++k)
            if (const auto r = routes[k]; r.isArray() && r.size() == 3) m.routes.push_back({static_cast<int>(r[0]), number(r[1], 0, kMaxVolume), static_cast<bool>(r[2])});
    }
    if (const auto shape = data.getProperty("shape", {}); shape.isArray() && shape.size() == 3) {
        m.invert = static_cast<bool>(shape[0]);
        m.swap = static_cast<bool>(shape[1]);
        m.separation = number(shape[2], -1, 1);
    }
    m.delay = readSeconds(data.getProperty("delay", 0));
    m.bypass = readChoice(data, "bypass", m.bypass, zest::LatencyBypass::Live);
    if (const auto input = data.getProperty("input", {}); input.isArray() && input.size() == 2)
        for (int side = 0; side < 2; ++side) m.input[static_cast<size_t>(side)] = juce::jlimit(-1, 255, static_cast<int>(input[side]));
    m.pickup = readChoice(data, "pickup", m.pickup, zest::Pickup::Track);
    m.listen = readChoice(data, "listen", m.listen, MixerInsert::Listen::On);
    m.inputDelay = readSeconds(data.getProperty("inputDelay", 0));
    m.placeTakes = flag("placeTakes", true);
    m.device = juce::jlimit(-1, 63, static_cast<int>(data.getProperty("device", -1)));
    m.deviceWaits = flag("deviceWaits", true);
    m.colour = static_cast<juce::uint32>(static_cast<juce::int64>(data.getProperty("colour", 0)));
    m.icon = data.getProperty("icon", {}).toString().substring(0, 32);
    m.dock = readChoice(data, "dock", m.dock, MixerInsert::Dock::Right);
    m.divider = flag("divider", false);
    return lost;
}
