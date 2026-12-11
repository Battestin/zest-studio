// Confere o Zest com efeitos VST3 de outras empresas. Não entra no ctest, porque o
// plugin precisa ser baixado à parte. Feito para reverbs, que deixam uma cauda.
//   zest_vst_externo <pasta com os .vst3> [--janela]
#include "../app/MixerSync.hpp"
#include "../app/Vst.hpp"
#include <cmath>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const juce::String& what);
static void check(bool ok, const char* what) { check(ok, juce::String::fromUTF8(what)); }
static void check(bool ok, const juce::String& what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what.toRawUTF8());
    if (!ok) ++failures;
}

struct Heard {
    float during = 0, tail = 0; // energia enquanto entra som, e depois que ele para
    bool finite = true;
};

/** Um estalo de ruído de 50 ms seguido de silêncio, em fatias como as do motor. */
static Heard burst(zest::Effect& effect) {
    Heard h;
    juce::Random random(7);
    float l[64], r[64];
    for (int block = 0; block < 750; ++block) { // 1 segundo
        const bool sounding = block < 38;
        for (int i = 0; i < 64; ++i) l[i] = r[i] = sounding ? random.nextFloat() - 0.5f : 0.0f;
        effect.process(l, r, 64);
        for (int i = 0; i < 64; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) h.finite = false;
            (sounding ? h.during : h.tail) += l[i] * l[i] + r[i] * r[i];
        }
    }
    return h;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;
    const bool window = argc > 2 && juce::String(argv[2]) == "--janela";
    const auto work = juce::File::getCurrentWorkingDirectory().getChildFile("vst-externo-files");
    work.deleteRecursively();
    work.createDirectory();
    PluginLibrary library(work);
    const juce::FileSearchPath where{juce::String(juce::CharPointer_UTF8(argv[1]))};
    library.scan(&where);
    const auto names = library.names();
    check(!names.isEmpty(), "a busca achou " + juce::String(names.size()) + " efeito(s)");

    for (int n = 0; n < names.size(); ++n) {
        std::printf("\n%s\n", names[n].toRawUTF8());
        Project project;
        for (auto& insert : project.inserts) insert.slots.clear();
        project.inserts[0].slots.push_back(library.slotFor(n));
        const auto slot = project.inserts[0].slots[0];
        auto effect = library.create(slot);
        check(effect != nullptr, "abre");
        if (effect == nullptr) { std::printf("      %s\n", library.lastError().toRawUTF8()); continue; }
        effect->prepare(48000);
        auto instance = library.instanceOf(slot.id);
        const auto first = burst(*effect);
        check(first.finite && first.during > 0.001f, "o som sai, sem valores inválidos");
        check(first.tail > 0.001f, "deixa cauda depois que a entrada para (está processando mesmo)");

        // zera o som direto: a energia durante o estalo tem que mudar
        auto& params = instance->getParameters();
        int dry = -1;
        for (int i = 0; i < params.size() && dry < 0; ++i)
            if (params[i]->getName(64).startsWithIgnoreCase("Dry")) dry = i;
        check(dry >= 0, "mostra os controles (" + juce::String(params.size()) + ")");
        if (dry < 0) continue;
        const float target = params[dry]->getValue() > 0.5f ? 0.0f : 1.0f;
        params[dry]->setValue(target);
        for (int i = 0; i < 4; ++i) burst(*effect); // deixa a cauda antiga morrer
        const auto changed = burst(*effect);
        check(std::abs(changed.during - first.during) > first.during * 0.1f, "mexer num controle muda o som");

        check(library.captureState(project), "os ajustes vão para o projeto");
        const auto file = work.getChildFile("externo.zestproj");
        Project back;
        check(project.save(file).wasOk() && back.load(file).wasOk() && back.inserts[0].slots.size() == 1, "salva e reabre");
        if (back.inserts[0].slots.size() == 1) {
            auto again = library.create(back.inserts[0].slots[0]);
            check(again != nullptr, "abre de novo");
            if (again != nullptr) {
                again->prepare(48000);
                burst(*again);
                auto reopened = library.instanceOf(back.inserts[0].slots[0].id);
                check(std::abs(reopened->getParameters()[dry]->getValue() - target) < 0.02f, "o ajuste volta ao reabrir");
            }
        }

        // o caminho inteiro, pelo motor do app
        makeExternalPlugin = [&](const PluginSlot& s) { return library.create(s); };
        {
            auto engine = std::make_unique<zest::Engine>(48000);
            project.sendTo(*engine);
            engine->play();
            std::vector<float> l(256), r(256);
            float peak = 0;
            bool finite = true;
            for (int b = 0; b < 400; ++b) {
                engine->process(l.data(), r.data(), 256);
                for (auto v : l) { finite = finite && std::isfinite(v); peak = juce::jmax(peak, std::abs(v)); }
            }
            check(finite && peak > 0.02f, "a música de exemplo toca passando por ele");
        }
        makeExternalPlugin = nullptr;

        if (window) {
            std::printf("      abrindo a janela...\n");
            PluginWindow shown(instance, slot.id);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(1500);
            auto* content = shown.getContentComponent();
            check(content != nullptr && dynamic_cast<juce::GenericAudioProcessorEditor*>(content) == nullptr
                      && content->getWidth() > 100,
                  "a janela própria do plugin abre");
        }
    }
    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
