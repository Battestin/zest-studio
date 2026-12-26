#include "MixerSync.hpp"
#include <algorithm>

namespace {
bool differs(float a, float b) { return !juce::exactlyEqual(a, b); }
} // namespace

bool ChannelSync::sync(const Project& project, zest::Engine& engine) {
    const int count = static_cast<int>(project.channels.size());
    engine.setPanLaw(project.flatPan); // antes dos canais, que levam a lei nova
    engine.setFastCut(project.fastCut);
    for (int i = 0; i < zest::kMaxChannels; ++i) {
        auto& sent = sent_[static_cast<size_t>(i)];
        const ChannelData* channel = i < count ? &project.channels[static_cast<size_t>(i)] : nullptr;
        // outro canal passou a ocupar esse índice (ou nenhum): corta o que estava soando
        if (sent.id != 0 && (channel == nullptr || channel->id != sent.id)) {
            if (!engine.clearChannel(i)) return false;
            sent = {};
        }
        if (channel == nullptr) continue;
        if (!engine.setChannel(i, project.effectiveChannel(i))) return false;
        sent.id = channel->id;
        if (sent.sample != channel->sample) { // reenviar o mesmo áudio cortaria as notas
            if (!engine.setSample(i, channel->sample)) return false;
            sent.sample = channel->sample;
        }
        const auto plugin = channel->config.type == zest::Instrument::External ? channel->plugin : juce::String();
        if (sent.plugin != plugin) { // abrir de novo o mesmo plugin perderia o que ele está tocando
            std::unique_ptr<zest::Generator> generator;
            if (plugin.isNotEmpty() && makeExternalInstrument) generator = makeExternalInstrument(*channel);
            if (!engine.setGenerator(i, std::move(generator))) return false;
            sent.plugin = plugin;
        }
    }
    return true;
}

bool MixerSync::sync(const Project& project, zest::Engine& engine) {
    if (project.flatPan != flatPan_) { // os canais do mixer só mandam o que mudou: com outra lei, todos mudam
        engine.setPanLaw(project.flatPan);
        for (int i = 0; i < zest::kStrips; ++i)
            if (!engine.setInsert(i, project.insert(i).volume, project.insert(i).pan)) return false;
        flatPan_ = project.flatPan;
    }
    for (int i = 0; i < zest::kStrips; ++i)
        if (!syncInsert(i, project.insert(i), engine)) return false;
    if (!syncRouting(project, engine)) return false; // depois dos efeitos: o sidechain aponta para o lugar em que cada um ficou
    if (project.automaticDelay != automaticDelay_) {
        if (!engine.setCompensation(project.automaticDelay)) return false;
        automaticDelay_ = project.automaticDelay;
    }
    if (project.lateAutomation != lateAutomation_) {
        if (!engine.setLateAutomation(project.lateAutomation)) return false;
        lateAutomation_ = project.lateAutomation;
    }
    if (const int current = project.currentInsert < zest::kInserts ? project.currentInsert : -1; current != current_) {
        if (!engine.setCurrent(current)) return false;
        current_ = current;
    }
    return true;
}

bool MixerSync::syncInsert(int index, const MixerInsert& wanted, zest::Engine& engine) {
    auto& have = inserts_[static_cast<size_t>(index)];
    if (differs(wanted.volume, have.level[0]) || differs(wanted.pan, have.level[1])) {
        if (!engine.setInsert(index, wanted.volume, wanted.pan)) return false;
        have.level[0] = wanted.volume;
        have.level[1] = wanted.pan;
    }
    if (!(wanted.eq == have.eq)) {
        if (!engine.setEq(index, wanted.eq)) return false;
        have.eq = wanted.eq;
    }
    if (!syncSlots(index, wanted, engine)) return false;
    if (wanted.effectsOn != have.effectsOn) {
        if (!engine.setEffectsOn(index, wanted.effectsOn)) return false;
        have.effectsOn = wanted.effectsOn;
    }
    if (wanted.muted != have.muted) {
        if (!engine.setMute(index, wanted.muted)) return false;
        have.muted = wanted.muted;
    }
    if (wanted.invert != have.invert || wanted.swap != have.swap || differs(wanted.separation, have.level[2])) {
        if (!engine.setShape(index, wanted.invert, wanted.swap, wanted.separation)) return false;
        have.invert = wanted.invert;
        have.swap = wanted.swap;
        have.level[2] = wanted.separation;
    }
    const int delay = juce::roundToInt(wanted.delay * engine.sampleRate());
    if (delay != have.delay || wanted.bypass != have.bypass) {
        if (!engine.setDelay(index, delay, wanted.bypass)) return false;
        have.delay = delay;
        have.bypass = wanted.bypass;
    }
    if (wanted.device != have.device || wanted.deviceWaits != have.deviceWaits) {
        if (!engine.setDevice(index, wanted.device, wanted.deviceWaits)) return false;
        have.device = wanted.device;
        have.deviceWaits = wanted.deviceWaits;
    }
    if (wanted.input != have.input || wanted.hears() != have.heard) {
        if (!engine.setInput(index, wanted.input[0], wanted.input[1], wanted.hears())) return false;
        have.input = wanted.input;
        have.heard = wanted.hears();
    }
    return true;
}

bool MixerSync::syncRouting(const Project& project, zest::Engine& engine) {
    const auto routing = project.routing();
    if (routing == routing_) return true;
    const auto same = [](const zest::Routing::Link& a, const zest::Routing::Link& b) { return a.from == b.from && a.to == b.to && a.pre == b.pre; };
    auto level = routing_; // as de antes, com os volumes de agora: se for só isso, nada precisa ser refeito
    if (std::equal(routing.links.begin(), routing.links.end(), level.links.begin(), level.links.end(), same)) {
        for (size_t i = 0; i < level.links.size(); ++i) level.links[i].level = routing.links[i].level;
        if (level == routing) {
            for (size_t i = 0; i < routing.links.size(); ++i) {
                const auto& link = routing.links[i];
                if (!differs(link.level, routing_.links[i].level)) continue;
                if (!engine.setRouteLevel(link.from, link.to, link.level)) return false;
                routing_.links[i].level = link.level;
            }
            return true;
        }
    }
    if (!engine.setRouting(routing)) return false;
    routing_ = routing;
    return true;
}

bool MixerSync::syncSlots(int index, const MixerInsert& wanted, zest::Engine& engine) {
    auto& have = inserts_[static_cast<size_t>(index)].slots;
    if (have.empty() && wanted.slots.empty()) return true;
    if (have.empty()) have.resize(zest::kSlots);
    const auto idAt = [&](int i) { return i < static_cast<int>(wanted.slots.size()) ? wanted.slots[static_cast<size_t>(i)].id : 0; };
    const auto placed = [&](int i) -> Slot& { return have[static_cast<size_t>(i)]; };

    // mesma troca de posições que o motor faz
    const auto move = [&](int from, int to) {
        if (!engine.moveEffect(index, from, to)) return false;
        if (from < to) std::rotate(have.begin() + from, have.begin() + from + 1, have.begin() + to + 1);
        else std::rotate(have.begin() + to, have.begin() + from, have.begin() + from + 1);
        return true;
    };

    // 1. remove o que saiu do projeto
    for (int i = 0; i < zest::kSlots; ++i) {
        if (placed(i).id == 0) continue;
        const auto* kept = wanted.slot(placed(i).id);
        if (kept != nullptr && kept->impulse == placed(i).impulse) continue;
        if (!engine.setEffect(index, i, nullptr)) return false;
        ++effectsSent_;
        placed(i) = {};
    }
    // 2. do primeiro lugar em diante, traz para cada um o efeito dele; os que já existem só mudam de lugar (o som continua)
    for (int i = 0; i < zest::kSlots; ++i) {
        const int id = idAt(i);
        if (placed(i).id != id) {
            int from = -1;
            for (int j = i + 1; j < zest::kSlots && id != 0; ++j)
                if (placed(j).id == id) from = j;
            const bool made = from < 0;
            if (made && placed(i).id != 0) // abre espaço com o lugar vazio mais próximo
                for (int j = zest::kSlots - 1; j > i; --j)
                    if (placed(j).id == 0) from = j;
            if (from >= 0 && !move(from, i)) return false;
            if (made && id != 0 && !create(index, i, wanted.slots[static_cast<size_t>(i)], engine)) return false;
        }
        if (id == 0) continue;
        const auto& plugin = wanted.slots[static_cast<size_t>(i)];
        auto& slot = placed(i);
        for (int p = 0; p < zest::effectInfo(plugin.type).count; ++p) {
            const float value = plugin.params[static_cast<size_t>(p)];
            if (!differs(value, slot.params[static_cast<size_t>(p)])) continue;
            if (!engine.setEffectParam(index, i, p, value)) return false;
            ++paramsSent_;
            slot.params[static_cast<size_t>(p)] = value;
        }
        if (slot.on != plugin.on) {
            if (!engine.setEffectBypass(index, i, !plugin.on)) return false;
            slot.on = plugin.on;
        }
        if (differs(slot.mix, plugin.mix)) {
            if (!engine.setEffectMix(index, i, plugin.mix)) return false;
            slot.mix = plugin.mix;
        }
    }
    return true;
}

/** Um efeito novo num lugar vazio. Um VST3 que não abre deixa o lugar vazio: o som passa direto. */
bool MixerSync::create(int index, int place, const PluginSlot& plugin, zest::Engine& engine) {
    auto effect = plugin.type != zest::EffectType::External ? zest::makeEffect(plugin.type)
                  : makeExternalPlugin                      ? makeExternalPlugin(plugin)
                                                            : nullptr;
    if (plugin.type == zest::EffectType::Convolution && plugin.impulse != nullptr) {
        const auto& room = *plugin.impulse;
        effect = zest::makeConvolution(room.left.data(), room.right.data(), static_cast<int>(room.left.size()), room.rate);
    }
    for (int p = 0; effect != nullptr && p < zest::effectInfo(plugin.type).count; ++p) effect->setParam(p, plugin.params[static_cast<size_t>(p)]);
    if (!engine.setEffect(index, place, std::move(effect))) return false;
    ++effectsSent_;
    inserts_[static_cast<size_t>(index)].slots[static_cast<size_t>(place)] = {plugin.id, true, 1.0f, plugin.params, plugin.impulse};
    return true;
}
