// Carrega um VST3 de verdade, passa som por ele, salva e reabre.
//   zest_vst_test <pasta com o plugin de teste>
#include "../app/MixerSync.hpp"
#include "../app/Vst.hpp"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
    if (!ok) ++failures;
}

static float loudness(const Project& project) {
    zest::Engine engine(48000);
    project.sendTo(engine);
    engine.play();
    std::vector<float> l(256), r(256);
    float peak = 0;
    for (int b = 0; b < 200; ++b) {
        engine.process(l.data(), r.data(), 256);
        for (int i = 0; i < 256; ++i) peak = juce::jmax(peak, std::abs(l[static_cast<size_t>(i)]));
    }
    return peak;
}

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;
    const auto work = juce::File::getCurrentWorkingDirectory().getChildFile("vst-files");
    work.deleteRecursively();
    work.createDirectory();
    PluginLibrary library(work);
    const juce::FileSearchPath where{juce::String(juce::CharPointer_UTF8(argv[1]))};
    check(library.scan(&where) == 1 && library.names()[0].startsWith("Zest Test Gain"), "a busca acha o plugin VST3");
    check(PluginLibrary(work).names().size() == 1, "a lista fica guardada");
    if (failures) return 1;
    makeExternalPlugin = [&](const PluginSlot& slot) { return library.create(slot); };

    Project project;
    for (auto& insert : project.inserts) insert.slots.clear();
    project.inserts[0].volume = 0.5f; // longe do limiter, para o ganho aparecer inteiro
    const float dry = loudness(project);
    project.inserts[0].slots.push_back(library.slotFor(0));
    const float wet = loudness(project);
    check(dry > 0.05f && std::abs(wet / dry - 0.5f) < 0.05f, "o som passa pelo plugin (metade do volume)");

    {
        zest::Engine engine(48000);
        project.sendTo(engine);
        auto instance = library.instanceOf(project.inserts[0].slots[0].id);
        check(instance != nullptr, "dá para alcançar o plugin que está tocando");
        if (instance != nullptr) instance->getParameters()[0]->setValue(0.25f);
        check(library.captureState(project) && !library.captureState(project), "os ajustes vão para o projeto");
        if (instance != nullptr) {
            PluginWindow window(instance, project.inserts[0].slots[0].id);
            check(window.getWidth() > 100 && window.getContentComponent() != nullptr, "a janela do plugin abre e fecha");
        }
    }
    const auto file = work.getChildFile("com-plugin.zestproj");
    Project back;
    check(project.save(file).wasOk() && back.load(file).wasOk() && back.inserts[0].slots.size() == 1
              && back.inserts[0].slots[0].pluginName == "Zest Test Gain",
          "o plugin é salvo no projeto");
    back.inserts[0].volume = 0.5f;
    const float quieter = loudness(back);
    check(std::abs(quieter / dry - 0.25f) < 0.05f, "os ajustes do plugin voltam ao reabrir");

    const auto real = back.inserts[0].slots[0].plugin;
    auto moved = juce::parseXML(real);
    moved->setAttribute("file", "C:\\outro\\computador\\Zest Test Gain.vst3");
    back.inserts[0].slots[0].plugin = moved->toString();
    check(std::abs(loudness(back) / dry - 0.25f) < 0.05f, "acha o plugin mesmo se o caminho mudou de computador");

    back.inserts[0].slots[0].plugin = "<PLUGIN name=\"sumiu\" format=\"VST3\" file=\"/nao/existe.vst3\"/>";
    check(std::abs(loudness(back) / dry - 1.0f) < 0.05f && library.lastError().isNotEmpty(),
          "plugin que não está instalado é ignorado, e o som continua");

    makeExternalPlugin = nullptr;
    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
