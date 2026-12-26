// Os modelos e a versão reserva dos efeitos do mixer.
#include "Ask.hpp"
#include "EffectPresets.hpp"
#include "MainComponent.hpp"
#include "MixerInspector.hpp"

using theme::utf8;

PluginSlot* MainComponent::effectAt(int id, int* insert) {
    for (int i = 0; id != 0 && i < zest::kStrips; ++i)
        if (auto* slot = project_.insert(i).slot(id)) {
            if (insert != nullptr) *insert = i;
            return slot;
        }
    return nullptr;
}

void MainComponent::fillEffectPresets(MenuBuilder& m, int id) {
    const auto* slot = effectAt(id);
    if (slot == nullptr) return;
    m.item(utf8("Voltar ao padrão"), [this, id] {
        mixer_.edit([&] {
            if (auto* now = effectAt(id)) now->params = makeSlot(now->type).params, now->preset = {};
        });
    }, slot->type != zest::EffectType::External);
    int kind = -1;
    for (const auto& p : fxpresets::list(*slot, presetFolder())) {
        if (const int now = p.made != nullptr ? 0 : 1; now != kind) {
            kind = now;
            m.header(kind == 0 ? utf8("De fábrica") : juce::String("Meus modelos"));
        }
        m.pick(p.name, p.name == slot->preset, "", [this, id, p] { useEffectPreset(id, p); });
    }
    m.line().item(utf8("Sortear os ajustes"), [this, id] {
        mixer_.edit([&] {
            auto* now = effectAt(id);
            if (now == nullptr) return;
            const auto& about = zest::effectInfo(now->type);
            auto& dice = juce::Random::getSystemRandom();
            for (int p = 0; p < about.count; ++p) {
                const auto& param = about.params[p];
                const bool level = param.unit == zest::Unit::Decibels || param.unit == zest::Unit::Percent; // perto do que era: nada de susto no volume
                auto& value = now->params[static_cast<size_t>(p)];
                const float drawn = param.min + dice.nextFloat() * (param.max - param.min);
                value = zest::isChoice(param.unit) ? std::round(drawn) : level ? value + (drawn - value) * 0.25f : drawn;
            }
            now->preset = {};
        });
    }, slot->type != zest::EffectType::External);
}

void MainComponent::useEffectPreset(int id, const fxpresets::Preset& preset) {
    PluginSlot made;
    if (preset.made == nullptr)
        if (const auto result = fxpresets::read(preset.file, made); result.failed()) {
            report(result, {});
            return;
        }
    int insert = 0;
    const auto* slot = effectAt(id, &insert);
    if (slot == nullptr) return;
    if (slot->type == zest::EffectType::External) { // o plugin precisa abrir de novo, com os ajustes guardados
        if (made.type != slot->type || made.plugin != slot->plugin) {
            report(juce::Result::fail(utf8("Este modelo é de outro plugin.")), {});
            return;
        }
        made.name = slot->name, made.colour = slot->colour, made.on = slot->on, made.mix = slot->mix, made.sidechain = slot->sidechain;
        made.preset = preset.name;
        mixer_.select(insert);
        mixer_.inspector().putEffect(project_.insert(insert).placeOf(id), std::move(made));
        return;
    }
    mixer_.edit([&] {
        auto* now = effectAt(id);
        if (preset.made != nullptr) fxpresets::take(*now, *preset.made);
        else fxpresets::take(*now, made);
        now->preset = preset.name;
    });
}

void MainComponent::stepEffectPreset(int id, int by) {
    const auto* slot = effectAt(id);
    if (slot == nullptr) return;
    const auto all = fxpresets::list(*slot, presetFolder());
    if (all.empty()) {
        report(juce::Result::ok(), utf8("Este efeito ainda não tem modelos. Guarde o primeiro no menu dele."));
        return;
    }
    const auto found = std::find_if(all.begin(), all.end(), [&](const fxpresets::Preset& p) { return p.name == slot->preset; });
    const int count = static_cast<int>(all.size());
    const int next = found == all.end() ? (by > 0 ? 0 : count - 1) : (static_cast<int>(found - all.begin()) + by + count) % count;
    useEffectPreset(id, all[static_cast<size_t>(next)]);
}

void MainComponent::saveEffectPreset(int id) {
    const auto* slot = effectAt(id);
    if (slot == nullptr) return;
    ask::text("Guardar modelo", "Nome do modelo:", slot->preset.isEmpty() ? i18n::tr(slotName(*slot)) : i18n::tr(slot->preset), [this, id](const juce::String& typed) {
        const auto name = juce::File::createLegalFileName(typed.trim()).substring(0, 100);
        const auto* now = effectAt(id);
        if (name.isEmpty() || now == nullptr) return;
        const auto file = fxpresets::folderOf(*now, presetFolder()).getChildFile(name + fxpresets::kExtension);
        const auto save = [this, id, name, file] {
            capturePlugins();
            auto* chosen = effectAt(id);
            if (chosen == nullptr) return;
            chosen->preset = name;
            report(fxpresets::save(*chosen, file), "Modelo guardado: " + name);
            touched();
            refreshEffects();
        };
        if (file.existsAsFile()) ask::confirm(i18n::tr(utf8("Já existe um modelo chamado #. Trocar por este?")), {name}, this, save, "", '?');
        else save();
    });
}

void MainComponent::fillEffectSpare(MenuBuilder& m, int id) {
    m.item(utf8("Guardar na versão reserva"), [this, id] {
         capturePlugins();
         if (const auto* slot = effectAt(id)) spareEffects_[id] = *slot;
         report(juce::Result::ok(), utf8("Versão reserva guardada. Mexa à vontade e troque para comparar."));
     })
        .item(utf8("Trocar com a versão reserva"), [this, id] {
            capturePlugins();
            const auto kept = spareEffects_.find(id);
            int insert = 0;
            const auto* slot = effectAt(id, &insert);
            if (kept == spareEffects_.end() || slot == nullptr) return;
            auto other = kept->second;
            const auto now = *slot;
            if (slot->type == zest::EffectType::External) { // entra uma cópia do plugin, com outro número
                other.id = makeSlot(other.type).id;
                spareEffects_[other.id] = now;
                mixer_.select(insert);
                mixer_.inspector().putEffect(project_.insert(insert).placeOf(id), std::move(other));
                return;
            }
            kept->second = now;
            mixer_.edit([&] { *effectAt(id) = other; });
        }, spareEffects_.count(id) > 0);
}
