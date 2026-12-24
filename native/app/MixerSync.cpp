#include "MixerSync.hpp"
#include <algorithm>

namespace {
bool differs(float a, float b) { return !juce::exactlyEqual(a, b); }
bool sameRouting(const zest::Routing& a, const zest::Routing& b) {
    for (size_t i = 0; i < zest::kInserts; ++i) {
        if (a.output[i] != b.output[i] || a.sidechain[i] != b.sidechain[i] || a.silent[i] != b.silent[i]) return false;
        for (size_t k = 0; k < zest::kSends; ++k)
            if (a.sends[i][k].to != b.sends[i][k].to || a.sends[i][k].pre != b.sends[i][k].pre) return false;
    }
    return true;
}
} // namespace

bool ChannelSync::sync(const Project& project, zest::Engine& engine) {
    const int count = static_cast<int>(project.channels.size());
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
    for (int i = 0; i < zest::kInserts; ++i) {
        const auto& wanted = project.inserts[static_cast<size_t>(i)];
        auto& have = inserts_[static_cast<size_t>(i)];
        const float volume = wanted.muted ? 0.0f : wanted.volume;
        if (differs(volume, have.volume) || differs(wanted.pan, have.pan)) {
            if (!engine.setInsert(i, volume, wanted.pan)) return false;
            have.volume = volume;
            have.pan = wanted.pan;
        }
        if (differs(wanted.low, have.low) || differs(wanted.mid, have.mid) || differs(wanted.high, have.high)) {
            if (!engine.setEq(i, wanted.low, wanted.mid, wanted.high)) return false;
            have.low = wanted.low;
            have.mid = wanted.mid;
            have.high = wanted.high;
        }
        if (!syncSlots(i, wanted, engine)) return false;
        if (wanted.muted != have.muted) {
            if (!engine.setMute(i, wanted.muted)) return false;
            have.muted = wanted.muted;
        }
        if (wanted.invert != have.invert || wanted.swap != have.swap || differs(wanted.separation, have.separation)) {
            if (!engine.setShape(i, wanted.invert, wanted.swap, wanted.separation)) return false;
            have.invert = wanted.invert;
            have.swap = wanted.swap;
            have.separation = wanted.separation;
        }
        for (int k = 0; k < zest::kSends; ++k) {
            const float level = k < static_cast<int>(wanted.sends.size()) ? wanted.sends[static_cast<size_t>(k)].level : 0.0f;
            if (!differs(level, have.sends[static_cast<size_t>(k)])) continue;
            if (!engine.setSendLevel(i, k, level)) return false;
            have.sends[static_cast<size_t>(k)] = level;
        }
    }
    // depois dos plugins: o sidechain aponta para a posição em que cada um ficou
    const auto routing = project.routing();
    if (!sameRouting(routing, routing_)) {
        if (!engine.setRouting(routing)) return false;
        routing_ = routing;
    }
    return true;
}

bool MixerSync::syncSlots(int index, const MixerInsert& wanted, zest::Engine& engine) {
    auto& have = inserts_[static_cast<size_t>(index)].slots;
    const int count = juce::jmin(zest::kSlots, static_cast<int>(wanted.slots.size()));
    auto idAt = [&](int i) { return i < count ? wanted.slots[static_cast<size_t>(i)].id : 0; };

    // mesma troca de posições que o motor faz
    auto move = [&](int from, int to) {
        if (!engine.moveEffect(index, from, to)) return false;
        if (from < to) std::rotate(have.begin() + from, have.begin() + from + 1, have.begin() + to + 1);
        else std::rotate(have.begin() + to, have.begin() + from, have.begin() + from + 1);
        return true;
    };

    // 1. remove o que saiu do projeto
    for (int i = 0; i < zest::kSlots; ++i) {
        auto& slot = have[static_cast<size_t>(i)];
        if (slot.id == 0) continue;
        bool kept = false;
        for (int j = 0; j < count; ++j)
            kept = kept || (idAt(j) == slot.id && wanted.slots[static_cast<size_t>(j)].impulse == slot.impulse);
        if (kept) continue;
        if (!engine.setEffect(index, i, nullptr)) return false;
        ++effectsSent_;
        slot = {};
    }
    // 2. coloca cada plugin no lugar, movendo os que já existem (o som deles continua)
    for (int i = 0; i < count; ++i) {
        const auto& plugin = wanted.slots[static_cast<size_t>(i)];
        const int parameters = zest::effectInfo(plugin.type).count;
        if (have[static_cast<size_t>(i)].id != plugin.id) {
            int found = -1;
            for (int j = i + 1; j < zest::kSlots; ++j)
                if (have[static_cast<size_t>(j)].id == plugin.id) found = j;
            if (found >= 0) {
                if (!move(found, i)) return false;
            } else {
                if (have[static_cast<size_t>(i)].id != 0) { // abre espaço trazendo uma posição vazia
                    int empty = -1;
                    for (int j = zest::kSlots - 1; j > i; --j)
                        if (have[static_cast<size_t>(j)].id == 0) empty = j;
                    if (empty < 0 || !move(empty, i)) return false;
                }
                // um VST3 que não abre deixa a posição vazia: o som passa direto
                auto effect = plugin.type != zest::EffectType::External ? zest::makeEffect(plugin.type)
                              : makeExternalPlugin                      ? makeExternalPlugin(plugin)
                                                                        : nullptr;
                if (plugin.type == zest::EffectType::Convolution && plugin.impulse != nullptr) {
                    const auto& room = *plugin.impulse;
                    effect = zest::makeConvolution(room.left.data(), room.right.data(), static_cast<int>(room.left.size()), room.rate);
                }
                for (int p = 0; effect != nullptr && p < parameters; ++p) effect->setParam(p, plugin.params[static_cast<size_t>(p)]);
                if (!engine.setEffect(index, i, std::move(effect))) return false;
                ++effectsSent_;
                have[static_cast<size_t>(i)] = {plugin.id, true, 1.0f, plugin.params, plugin.impulse};
            }
        }
        auto& slot = have[static_cast<size_t>(i)];
        for (int p = 0; p < parameters; ++p) {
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
