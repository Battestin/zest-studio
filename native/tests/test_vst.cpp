// Carrega um VST3 de verdade, passa som por ele, salva e reabre.
//   zest_vst_test <pasta com o efeito de teste> <pasta com o instrumento de teste>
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

/** Um canal tocando um instrumento VST3: som só enquanto a nota dura, ajustes salvos e reabertos. */
static void testInstrument(PluginLibrary& library, const juce::FileSearchPath& where, const juce::File& work,
                           const juce::FileSearchPath& effects) {
    library.scan(&where);
    const auto names = library.instrumentNames();
    check(names.size() == 1 && names[0].startsWith("Zest Test Tone") && library.names().size() == 1,
          "o instrumento VST3 aparece separado dos efeitos");
    if (names.size() != 1) return;
    makeExternalInstrument = [&](const ChannelData& c) { return library.createInstrument(c); };

    Project project = Project::blank();
    for (auto& insert : project.inserts) insert.slots.clear();
    library.fillChannel(project.channels[0], 0);
    project.tempo = 120; // 6000 amostras por passo
    project.pattern().notes = {{0, 4, 0, 60, 1.0f, false}};
    // pico no meio da nota e depois que ela acaba
    const auto play = [](const Project& p) {
        auto engine = std::make_unique<zest::Engine>(48000);
        p.sendTo(*engine);
        engine->play();
        std::vector<float> l(256), r(256);
        std::pair<float, float> peaks{0.0f, 0.0f};
        for (int b = 0; b < 250; ++b) {
            engine->process(l.data(), r.data(), 256);
            for (int i = 0; i < 256; ++i) {
                const int at = b * 256 + i;
                const float v = std::abs(l[static_cast<size_t>(i)]);
                if (at > 1000 && at < 23000) peaks.first = juce::jmax(peaks.first, v);
                if (at > 30000 && at < 60000) peaks.second = juce::jmax(peaks.second, v);
            }
        }
        return peaks;
    };
    const auto first = play(project);
    check(first.first > 0.05f && first.second < 0.001f, "a nota toca no instrumento e para quando acaba");
    {
        zest::Engine engine(48000);
        project.sendTo(engine);
        auto instance = library.instanceOf(PluginLibrary::channelKey(project.channels[0]));
        check(instance != nullptr, "dá para alcançar o instrumento que está tocando");
        if (instance != nullptr) instance->getParameters()[0]->setValue(0.25f);
        check(library.captureState(project), "os ajustes do instrumento vão para o projeto");
    }
    const auto file = work.getChildFile("com-instrumento.zestproj");
    Project back;
    check(project.save(file).wasOk() && back.load(file).wasOk() && back.channels[0].config.type == zest::Instrument::External
              && back.channels[0].pluginName == "Zest Test Tone",
          "o instrumento é salvo no projeto");
    for (auto& insert : back.inserts) insert.slots.clear();
    const auto again = play(back);
    check(std::abs(again.first / first.first - 0.5f) < 0.05f, "os ajustes do instrumento voltam ao reabrir");
    { // exportar abre os plugins num motor próprio: o arquivo tem que sair com o instrumento e o efeito
        const auto level = [&](const Project& p, const char* name) {
            const auto wav = work.getChildFile(name);
            if (exportProject(p, wav, {1, 24, Mode::Pattern}).failed()) return -1.0f;
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(wav));
            if (reader == nullptr) return -1.0f;
            juce::AudioBuffer<float> audio(2, 20000);
            reader->read(&audio, 0, 20000, 1000, true, true);
            return audio.getMagnitude(0, 20000);
        };
        const float alone = level(back, "instrumento.wav");
        Project quieter = back;
        library.scan(&effects);
        makeExternalPlugin = [&](const PluginSlot& slot) { return library.create(slot); };
        quieter.inserts[static_cast<size_t>(quieter.channels[0].config.insert)].slots.push_back(library.slotFor(0));
        const float through = level(quieter, "instrumento-e-efeito.wav");
        makeExternalPlugin = nullptr;
        check(alone > 0.02f && std::abs(through / alone - 0.5f) < 0.05f, "exportar inclui o instrumento e o efeito VST3");
    }
    back.channels[0].plugin = "<PLUGIN name=\"sumiu\" format=\"VST3\" file=\"/nao/existe.vst3\"/>";
    back.channels[0].pluginName = "sumiu";
    check(play(back).first < 0.001f && library.lastError().isNotEmpty(), "instrumento que não está instalado fica mudo");
    makeExternalInstrument = nullptr;
}

#if ZEST_CLAP
static void testClap(const juce::File& work) {
    PluginLibrary library(work.getChildFile("clap"));
    const juce::FileSearchPath where{juce::String(ZEST_CLAP_DIR)};
    library.scan(&where);
    check(library.names().size() == 1 && library.names()[0].startsWith("Zest Clap Ganho") && library.instrumentNames().size() == 1,
          "CLAP: a busca acha o efeito e o instrumento");
    if (library.names().size() != 1 || library.instrumentNames().size() != 1) return;

    auto slot = library.slotFor(0);
    auto effect = library.create(slot);
    check(effect != nullptr, "CLAP: o efeito abre");
    if (effect == nullptr) return;
    effect->prepare(48000);
    const auto through = [](zest::Effect& e) {
        std::array<float, 64> l, r;
        l.fill(0.8f);
        r.fill(0.8f);
        e.process(l.data(), r.data(), 64);
        return l[63];
    };
    check(std::abs(through(*effect) - 0.4f) < 0.001f, "CLAP: o áudio passa pelo plugin");
    auto instance = library.instanceOf(slot.id);
    check(instance != nullptr && instance->getParameters().size() == 1, "CLAP: o controle aparece");
    if (instance == nullptr || instance->getParameters().size() != 1) return;
    instance->getParameters()[0]->setValueNotifyingHost(0.25f);
    check(std::abs(through(*effect) - 0.2f) < 0.001f, "CLAP: mexer no controle muda o som");
    juce::MemoryBlock state;
    instance->getStateInformation(state);
    slot.pluginState = state.toBase64Encoding();
    slot.id += 1000;
    auto again = library.create(slot);
    if (again != nullptr) again->prepare(48000);
    check(again != nullptr && std::abs(through(*again) - 0.2f) < 0.001f, "CLAP: o ajuste é salvo e volta");

    {   // a tela do próprio plugin
        const auto files = juce::File(ZEST_CLAP_DIR).findChildFiles(juce::File::findFiles, true, "*.clap");
        juce::DynamicLibrary module;
        int (*state)() = nullptr;
        if (!files.isEmpty() && module.open(files[0].getFullPathName())) state = reinterpret_cast<int (*)()>(module.getFunction("zestGuiState"));
        auto instance = library.instanceOf(slot.id);
        auto* editor = instance->createEditorIfNeeded();
        check(editor != nullptr && editor->getWidth() == 320 && editor->getHeight() == 180, "CLAP: a tela do plugin tem o tamanho que ele pediu");
        check(state != nullptr && state() == 1, "CLAP: a tela do plugin é criada");
        if (editor != nullptr && state != nullptr) {
            juce::DocumentWindow window("teste", juce::Colours::black, juce::DocumentWindow::closeButton);
            window.setUsingNativeTitleBar(true);
            window.setContentNonOwned(editor, true);
            window.setVisible(true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(600);
            check(state() == 3, "CLAP: a tela é encaixada na janela e mostrada");
            window.clearContentComponent();
            delete editor;
            editor = nullptr;
            check(state() == 0, "CLAP: fechar a janela destrói a tela do plugin");
        }
    }

    auto project = Project::blank();
    library.fillChannel(project.channels[0], 0);
    auto synth = library.createInstrument(project.channels[0]);
    check(synth != nullptr, "CLAP: o instrumento abre");
    if (synth == nullptr) return;
    synth->prepare(48000);
    std::array<float, 64> l{}, r{};
    const auto loudest = [&] {
        float peak = 0;
        for (int block = 0; block < 10; ++block) {
            synth->render(l.data(), r.data(), 64);
            for (const float v : l) peak = std::max(peak, std::abs(v));
        }
        return peak;
    };
    synth->noteOn(60, 0.8f, 0, 0);
    const float on = loudest();
    synth->noteOff(60, 0, 0);
    loudest();
    check(on > 0.2f && loudest() < 0.001f, "CLAP: a nota toca e para");
}
#endif

#if ZEST_CLAP
static void testSandbox(const juce::File& work) {
    PluginLibrary library(work.getChildFile("isolado"));
    const juce::FileSearchPath where{juce::String(ZEST_CLAP_DIR)};
    library.scan(&where);
    if (library.names().size() != 1) {
        check(false, "isolado: o plugin de teste aparece");
        return;
    }
    const auto through = [](zest::Effect& e) {
        std::array<float, 64> l, r;
        l.fill(0.8f);
        r.fill(0.8f);
        e.process(l.data(), r.data(), 64);
        return l[63];
    };
    library.setIsolated(true);
    auto slot = library.slotFor(0);
    auto effect = library.create(slot);
    check(effect != nullptr, "isolado: o plugin abre em outro processo");
    if (effect == nullptr) return;
    effect->prepare(48000);
    through(*effect);
    check(std::abs(through(*effect) - 0.4f) < 0.001f, "isolado: o áudio vai e volta");
    juce::MemoryBlock state;
    library.instanceOf(slot.id)->getStateInformation(state);
    check(state.getSize() == sizeof(double), "isolado: o ajuste pode ser salvo");
    const double quarter = 0.25;
    library.instanceOf(slot.id)->setStateInformation(&quarter, sizeof(quarter));
    check(std::abs(through(*effect) - 0.2f) < 0.001f, "isolado: o ajuste carregado vale no som");
    check(library.killIsolatedForTest(slot.id), "isolado: dá para derrubar o processo do plugin");
    juce::Thread::sleep(200);
    through(*effect);
    check(std::abs(through(*effect) - 0.8f) < 0.001f, "isolado: com o plugin morto o app segue e o som passa direto");
    library.setIsolated(false);
}
#endif

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 3 && juce::String(argv[1]) == "--plugin-host") {
        const auto host = startPluginHost(juce::File(juce::String::fromUTF8(argv[2])));
        if (host == nullptr) return 1;
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    if (argc < 2) return 2;
    const auto work = juce::File::getCurrentWorkingDirectory().getChildFile("vst-files");
    work.deleteRecursively();
    work.createDirectory();
    PluginLibrary library(work);
    const juce::FileSearchPath where{juce::String(juce::CharPointer_UTF8(argv[1]))};
    check(library.scan(&where) == 1 && library.names()[0].startsWith("Zest Test Gain"), "a busca acha o plugin VST3");
    check(PluginLibrary(work).names().size() == 1, "a lista fica guardada");
#if ZEST_CLAP
    testClap(work);
    testSandbox(work);
#endif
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
    if (argc > 2) testInstrument(library, juce::FileSearchPath{juce::String(juce::CharPointer_UTF8(argv[2]))}, work, where);
    std::printf("\n%s\n", failures ? "Há falhas." : "Todos os testes passaram.");
    return failures ? 1 : 0;
}
