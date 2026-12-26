#include "SilentAudio.hpp"
#include "Vst.hpp"
#include "I18n.hpp"
#include "Piano.hpp"
#include "LinkSync.hpp"
#include "MainComponent.hpp"
#include "RenderBox.hpp"
#include "Look.hpp"

class ZestApplication final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    /** --test-entradas: liga cada entrada pelo mesmo caminho da interface e mede o que chega (nada é gravado). */
    static void testInputs() {
        MainComponent studio;
        const auto names = studio.audioInputs();
        std::printf("%d entradas\n", names.size());
        for (const auto& name : names) {
            const auto result = studio.inputControl().devices().contains(name) ? studio.chooseInput(name, 1) : juce::Result::fail("sumiu");
            studio.inputPeakForTest();
            juce::Thread::sleep(700);
            std::printf("%s  %s | pico %.4f\n", result.wasOk() ? "ok " : "nao", name.toRawUTF8(),
                        static_cast<double>(studio.inputPeakForTest()));
            std::fflush(stdout);
            studio.chooseInput({}, 1);
        }
    }

    static bool testPiano() {
        constexpr float rate = 48000;
        bool ok = zest::pianoBank().size() >= 58;
        std::printf("%s  %d gravações do piano\n", ok ? "ok   " : "FALHA", static_cast<int>(zest::pianoBank().size()));
        for (const int key : {33, 45, 57, 69, 81, 93, 70}) {
            zest::Engine engine(rate);
            zest::Channel channel;
            channel.type = zest::Instrument::Grand;
            engine.setChannel(0, channel);
            engine.noteOn(0, key, 0.8f);
            std::vector<float> left(24000), right(24000);
            engine.process(left.data(), right.data(), 24000);
            // o período em que o som mais se parece com ele mesmo, perto do esperado
            const double expected = rate / (440.0 * std::pow(2.0, (key - 69) / 12.0));
            int best = 0;
            double most = 0;
            for (int lag = static_cast<int>(expected * 0.9); lag <= static_cast<int>(expected * 1.1) + 1; ++lag) {
                double sum = 0;
                for (int i = 4800; i < 16800; ++i) sum += static_cast<double>(left[static_cast<size_t>(i)]) * left[static_cast<size_t>(i + lag)];
                if (sum > most) most = sum, best = lag;
            }
            float peak = 0;
            for (const float x : left) peak = juce::jmax(peak, std::abs(x));
            const double cents = best > 0 ? 1200.0 * std::log2(expected / best) : 999.0;
            const bool good = peak > 0.03f && peak < 1.0f && std::abs(cents) < 45;
            std::printf("%s  nota %d: pico %.3f, desvio %.0f cents\n", good ? "ok   " : "FALHA", key, static_cast<double>(peak), cents);
            ok = ok && good;
        }
        return ok;
    }

    void initialise(const juce::String&) override {
        piano::install();
        // --test-piano: as gravações abrem e cada Lá sai afinado
        if (getCommandLineParameterArray().contains("--test-piano")) {
            setApplicationReturnValue(testPiano() ? 0 : 1);
            quit();
            return;
        }
        // --test-mp3 <arquivo>: exporta o beat de demonstração e sai; usado para conferir o FFmpeg que vai junto
        if (const auto args = getCommandLineParameterArray(); args.size() >= 2 && args[0] == "--test-mp3") {
            const auto result = exportProject(Project(), juce::File::getCurrentWorkingDirectory().getChildFile(args[1].unquoted()),
                                              {1, 24});
            if (result.failed()) std::printf("FALHA  %s\n", result.getErrorMessage().toRawUTF8());
            setApplicationReturnValue(result.wasOk() ? 0 : 1);
            quit();
            return;
        }
        if (getCommandLineParameterArray().contains("--test-entradas")) {
            testInputs();
            quit();
            return;
        }
        // aberto pelo próprio app para rodar um plugin isolado: sem janela principal
        if (const auto args = getCommandLineParameterArray(); args.size() >= 2 && args[0] == "--plugin-host") {
            pluginHost_ = startPluginHost(juce::File(args[1].unquoted()));
            if (pluginHost_ == nullptr) quit();
            return;
        }
        // --test-isolado <pasta com um .clap>: confere o plugin isolado usando o próprio app como hospedeiro
        if (const auto args = getCommandLineParameterArray(); args.size() >= 2 && args[0] == "--test-isolado") {
            testIsolated(juce::File::getCurrentWorkingDirectory().getChildFile(args[1].unquoted()));
            quit();
            return;
        }
        // os testes conferem os textos em português; ZEST_LANG=en deixa fotografar em inglês
        if (const auto flags = getCommandLineParameterArray(); (flags.contains("--selftest") || flags.contains("--screenshot"))
                                                               && juce::SystemStats::getEnvironmentVariable("ZEST_LANG", {}).isEmpty())
            i18n::set(i18n::Lang::Portuguese);
        i18n::set(i18n::current()); // os textos do próprio JUCE também mudam
        look_ = std::make_unique<theme::Look>();
        juce::LookAndFeel::setDefaultLookAndFeel(look_.get());
        const bool languageTest = getCommandLineParameterArray().contains("--test-idioma");
        MainComponent::rememberDevices = !getCommandLineParameterArray().contains("--selftest")
                                         && !getCommandLineParameterArray().contains("--screenshot") && !languageTest;
        // as preferências da interface: nos testes e nas fotos, sempre as de fábrica
        if (MainComponent::rememberDevices)
            prefs::open(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("ZestStudio/interface.json"));
        skin::restore();
        window_ = std::make_unique<Window>(getApplicationName());
        // --screenshot <arquivo.png>: fotografa só a própria janela e sai
        const auto args = getCommandLineParameterArray();
        if (!args.contains("--selftest") && !args.contains("--screenshot")) interfaceScale::restore();
        if (MainComponent::rememberDevices) dynamic_cast<MainComponent*>(window_->getContentComponent())->openStartupTools();
        if (args.contains("--selftest")) juce::Timer::callAfterDelay(800, [this] { selfTest(); });
        // o salvamento automático fica desligado nos testes, para nunca mexer no trabalho do usuário
        // --test-idioma: em inglês, nenhum item de menu pode ter sobrado em português, nem pela metade
        if (languageTest) {
            const auto portuguese = [](const juce::String& text) {
                for (const auto c : text)
                    if (c >= 0xc0 && c <= 0x17f) return true;
                for (const auto* word : {"da", "das", "dos", "para", "com", "uma", "nos", "nas", "passo", "grade", "nota", "notas", "pista", "pistas", "clipe", "clipes", "canal", "canais", "compasso"})
                    if (text.containsWholeWordIgnoreCase(word)) return true;
                return false;
            };
            int bad = 0;
            for (const auto& text : content()->allMenuTextsForTest())
                if (!text.startsWith(juce::String::fromUTF8("Português")) && portuguese(text)) {
                    std::printf("FALHA  texto sem tradução: %s\n", text.toRawUTF8());
                    ++bad;
                }
            std::printf("%s  menus em inglês sem português\n", bad == 0 ? "ok   " : "FALHA");
            setApplicationReturnValue(bad == 0 ? 0 : 1);
            quit();
            return;
        }
        const int folderFlag = args.indexOf("--autosave-dir");
        if (folderFlag >= 0 && folderFlag + 1 < args.size())
            content()->enableAutosave(juce::File::getCurrentWorkingDirectory().getChildFile(args[folderFlag + 1].unquoted()));
        else if (!args.contains("--selftest") && !args.contains("--screenshot"))
            content()->enableAutosave(
                juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Zest Studio"));
        // aberto por um arquivo: dois cliques nele, ou "abrir com"
        if (!args.isEmpty() && !args[0].startsWith("-"))
            if (const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(args[0].unquoted()); file.existsAsFile())
                juce::MessageManager::callAsync([this, file] { if (window_ != nullptr) content()->filesDropped({file.getFullPathName()}, 10, 10); });
        const int flag = args.indexOf("--screenshot");
        if (flag >= 0 && flag + 1 < args.size()) {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(args[flag + 1].unquoted());
            juce::Timer::callAfterDelay(800, [this, file] { takeScreenshot(file); });
        }
    }
    void shutdown() override {
        pluginHost_.reset();
        window_.reset();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
        look_.reset();
    }
    void systemRequestedQuit() override {
        if (window_ != nullptr) content()->requestClose([this] { quit(); });
        else quit();
    }

private:
    void testIsolated(const juce::File& plugins) {
        const auto folder = juce::File::createTempFile("zest-isolado");
        bool ok = false;
        {
            PluginLibrary library(folder);
            const juce::FileSearchPath where{plugins.getFullPathName()};
            library.scan(&where);
            library.setIsolated(true);
            if (!library.names().isEmpty())
                if (auto effect = library.create(library.slotFor(0))) {
                    effect->prepare(48000);
                    std::array<float, 64> l, r;
                    for (int i = 0; i < 2; ++i) {
                        l.fill(0.8f);
                        r.fill(0.8f);
                        effect->process(l.data(), r.data(), 64);
                    }
                    ok = std::abs(l[63] - 0.4f) < 0.001f;
                }
        }
        folder.deleteRecursively();
        std::printf("%s  o app roda um plugin isolado em outro processo dele mesmo\n", ok ? "ok   " : "FALHA");
        setApplicationReturnValue(ok ? 0 : 1);
    }

    MainComponent* content() { return dynamic_cast<MainComponent*>(window_->getContentComponent()); }

    /** --selftest: envia teclas pelo mesmo caminho do sistema e confere o efeito. */
    void selfTest() {
        auto* main = dynamic_cast<MainComponent*>(window_->getContentComponent());
        auto* peer = window_->getPeer();
        main->useTestInput(); // o autoteste nunca grava o microfone de verdade
        int failures = 0;
        auto check = [&](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++failures;
        };
        auto send = [&](int code, int mods = 0, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' '; // o sistema sempre manda o caractere
            peer->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(mods), typed));
        };
        const int ctrl = juce::ModifierKeys::ctrlModifier;
        auto run = [&](const char* where) {
            std::printf("-- %s\n", where);
            // se a janela está atrás de outra, o 1º toque só a traz para a frente
            auto toggles = [&](int key, auto visible) {
                const bool before = visible();
                send(key);
                if (visible() == before) send(key);
                const bool changed = visible() != before;
                send(key);
                return changed && visible() == before;
            };
            check(toggles(juce::KeyPress::F7Key, [&] { return main->pianoRollVisible(); }), "F7 abre/fecha o piano roll");
            send(juce::KeyPress::spaceKey);
            check(main->isPlaying(), "Espaço toca");
            send(juce::KeyPress::spaceKey);
            check(!main->isPlaying(), "Espaço para");
            const auto before = main->noteCount();
            main->addTestNote();
            send('Z', ctrl);
            check(main->noteCount() == before, "Ctrl+Z desfaz");
            send('Y', ctrl);
            check(main->noteCount() == before + 1, "Ctrl+Y refaz");
            send('Z', ctrl);

            check(toggles(juce::KeyPress::F5Key, [&] { return main->playlistVisible(); }), "F5 abre/fecha a Playlist");

            const bool song = main->songMode();
            send('L', 0, 'l');
            check(main->songMode() == song, "com o teclado-piano ligado, L é uma nota");
            main->typeForTest(false); // na Playlist e no piano roll, Ctrl+T é o marcador automático
            send('L', 0, 'l');
            check(main->songMode() != song, "L alterna Pattern/Song");
            send('L', 0, 'l');

            const int count = main->patternCount();
            send(juce::KeyPress::F4Key);
            check(main->patternCount() == count + 1 && main->currentPattern() == count && main->nameBox().isVisible(), "F4 cria um pattern e pede o nome");
            main->nameBox().editor().onEscapeKey(); // o campo de texto só atende o Esc na próxima volta da fila de mensagens
            check(!main->nameBox().isVisible() && main->patternCount() == count + 1, "Esc fecha a caixa do nome");
            send('-', 0, '-');
            check(main->currentPattern() == count - 1, "- volta um pattern");
            send('=', 0, '+');
            check(main->currentPattern() == count, "+ avança um pattern");
            main->typeForTest(true);
            send('Z', ctrl);
            check(main->patternCount() == count, "Ctrl+Z tira o pattern novo");
        };
        send('T', ctrl);
        send('L', 0, 'l');
        const bool song = main->songMode();
        send('L', 0, 'l');
        send('T', ctrl);
        check(song, "Ctrl+T desliga o teclado-piano e L passa ao modo SONG");
        run("logo ao abrir, sem clicar em nada");
        window_->grabKeyboardFocus();
        run("com o foco na janela");
        main->openPianoRoll(4);
        run("com o piano roll aberto e em foco");
        main->choosePatternInBox(0);
        check(main->currentPattern() == 0, "o seletor troca o pattern");
        run("depois de usar o seletor de pattern");
        std::printf("-- clonar e renomear\n");
        main->choosePatternInBox(0);
        const int count = main->patternCount();
        const auto notes = main->noteCount();
        main->cloneTestPattern();
        check(main->patternCount() == count + 1 && main->noteCount() == notes && notes > 0, "clonar copia as notas");

        send(juce::KeyPress::F2Key);
        check(main->nameBox().isVisible(), "F2 abre a caixa de renomear");
        for (const char c : {'R', 'e', 'f', 'r', 'a', 'o'}) send(c, 0, static_cast<juce::juce_wchar>(c));
        send(juce::KeyPress::returnKey);
        // a resposta da caixa chega depois, pela fila de mensagens
        juce::Timer::callAfterDelay(300, [this, main, failures] {
            const bool renamed = main->patternName() == "Refrao";
            std::printf("%s  o nome novo é aplicado\n", renamed ? "ok   " : "FALHA");
            testSongPlayback(failures + (renamed ? 0 : 1));
        });
    }

    /** Toca de verdade por um compasso e meio: no modo Song a posição passa do fim do pattern. */
    void testSongPlayback(int failures) {
        auto* main = dynamic_cast<MainComponent*>(window_->getContentComponent());
        if (!main->hasAudioDevice()) {
            std::printf("pulado: sem dispositivo de áudio para testar a reprodução\n");
            finishSelfTest(failures);
            return;
        }
        auto press = [this](int code, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' ';
            window_->getPeer()->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(), typed));
        };
        std::printf("-- reprodução\n");
        main->choosePatternInBox(0); // o pattern do demo, com um compasso
        if (!main->songMode()) main->setSongMode(true);
        press(juce::KeyPress::spaceKey);
        juce::Timer::callAfterDelay(2600, [this, main, press, failures] {
            const float song = main->playPosition();
            const bool songOk = song > 16;
            std::printf("%s  modo Song segue pela Playlist (passo %.1f)\n", songOk ? "ok   " : "FALHA", song);
            main->setSongMode(false); // volta ao modo Pattern, do começo
            juce::Timer::callAfterDelay(2600, [this, main, press, failures, songOk] {
                const float loop = main->playPosition();
                const bool loopOk = loop > 0 && loop < 16;
                std::printf("%s  modo Pattern repete o compasso (passo %.1f)\n", loopOk ? "ok   " : "FALHA", loop);
                press(juce::KeyPress::spaceKey);
                testMixer(failures + (songOk ? 0 : 1) + (loopOk ? 0 : 1));
            });
        });
    }

    /** Com a música tocando: adicionar plugin, mexer, desfazer e refazer. */
    void testMixer(int failures) {
        auto* main = dynamic_cast<MainComponent*>(window_->getContentComponent());
        auto total = std::make_shared<int>(failures);
        auto check = [total](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++*total;
        };
        auto press = [this](int code, int mods = 0, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' ';
            window_->getPeer()->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(mods), typed));
        };
        const int ctrl = juce::ModifierKeys::ctrlModifier;
        auto later = [](std::function<void()> f) { juce::Timer::callAfterDelay(700, std::move(f)); };
        std::printf("-- mixer, tocando\n");
        press(juce::KeyPress::F9Key);
        const auto nameBefore = main->project().insertName(1);
        press(juce::KeyPress::spaceKey);
        check(main->isPlaying() && main->project().insertName(1) == nameBefore && !main->nameBox().isVisible(),
              "depois de abrir o mixer (F9), Espaço toca e não digita no nome");
        main->mixer().select(1); // insert do bumbo
        const int effects = main->mixerSync().effectsSent();
        main->mixer().addEffect(makeSlot(zest::EffectType::Delay));
        auto loudest = std::make_shared<float>(0.0f);
        for (int i = 1; i <= 12; ++i)
            juce::Timer::callAfterDelay(i * 50, [main, loudest] { *loudest = juce::jmax(*loudest, main->mixer().levelOf(1)); });
        later([=] {
            check(main->mixerSync().effectsSent() == effects + 1, "o plugin novo chega ao motor");
            check(main->isPlaying() && *loudest > 0.1f, "o medidor do insert se mexe com o bumbo");
            const int params = main->mixerSync().paramsSent();
            auto* view = main->effectView(main->project().inserts[1].slots.back().id);
            check(view != nullptr && view->isShowing(), "pôr um efeito abre a janela dele");
            auto& knob = *view->knob(2);
            knob.onDragStart();
            knob.setValue(0.8, juce::sendNotificationSync);
            later([=] {
                check(main->mixerSync().paramsSent() == params + 1, "o knob ajusta o efeito sem recriar");
                press('Z', ctrl);
                later([=] {
                    check(main->mixerSync().paramsSent() == params + 2, "Ctrl+Z volta o knob");
                    press('Y', ctrl);
                    later([=] {
                        check(main->mixerSync().paramsSent() == params + 3
                                  && main->mixerSync().effectsSent() == effects + 1, "Ctrl+Y refaz, sem recriar o efeito");
                        press(juce::KeyPress::spaceKey);
                        main->openMixer();
                        press(juce::KeyPress::F2Key);
                        const bool song = main->songMode();
                        press('L', 0, 'l');
                        later([=] {
                            press(juce::KeyPress::returnKey);
                            check(!main->nameBox().isVisible() || main->songMode() == song,
                                  "digitar no nome do insert não dispara atalhos");
                            // mexer em outro controle encerra a digitação
                            const auto notes = main->noteCount();
                            main->addTestNote();
                            auto& mixer = main->mixer();
                            const auto from = mixer.pointFor(1, mixer::Part::Fader).toFloat();
                            const auto mouse = [&](float down, bool moved) {
                                const auto p = from.translated(0, down);
                                return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &mixer, &mixer,
                                                        juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, moved);
                            };
                            mixer.mouseDown(mouse(0, false));
                            mixer.mouseDrag(mouse(20, true));
                            mixer.mouseUp(mouse(20, true));
                            const float moved = main->project().inserts[1].volume;
                            press(juce::KeyPress::spaceKey);
                            check(main->isPlaying() && moved < 0.95f,
                                  "depois de mexer num fader, Espaço volta a tocar");
                            press(juce::KeyPress::spaceKey);
                            press('Z', ctrl);
                            check(std::abs(main->project().inserts[1].volume - 1.0f) < 0.001f && main->noteCount() == notes + 1,
                                  "e Ctrl+Z desfaz o projeto, não o texto");
                            // clicar num botão da barra também
                            main->openMixer();
                            press(juce::KeyPress::F2Key);
                            const bool naming = main->nameBox().isVisible();
                            main->clickRackButtonForTest();
                            check(naming && !main->nameBox().editor().hasKeyboardFocus(true), "clicar fora do nome tira o teclado dele");
                            main->nameBox().setVisible(false);
                            testChannels(*total);
                        });
                    });
                });
            });
        });
    }

    /** Soltar um áudio na janela, tocar, excluir tocando, desfazer, e soltar um projeto. */
    void testChannels(int failures) {
        auto* main = dynamic_cast<MainComponent*>(window_->getContentComponent());
        auto total = std::make_shared<int>(failures);
        auto check = [total](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++*total;
        };
        auto press = [this](int code, int mods = 0, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' ';
            window_->getPeer()->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(mods), typed));
        };
        const int ctrl = juce::ModifierKeys::ctrlModifier;
        std::printf("-- canais e sampler\n");

        const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getNonexistentChildFile("zest-selftest", "");
        folder.createDirectory();
        const auto wav = folder.getChildFile("apito.wav");
        {
            std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
            juce::WavAudioFormat format;
            auto writer = format.createWriterFor(
                stream, juce::AudioFormatWriterOptions{}.withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
            std::vector<float> tone(11025);
            for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.7f * std::sin(static_cast<float>(i) * 0.1f);
            const float* const data[1] = {tone.data()};
            writer->writeFromFloatArrays(data, 1, static_cast<int>(tone.size()));
        }
        const int channels = static_cast<int>(main->project().channels.size());
        main->filesDropped({wav.getFullPathName()}, 10, 10);
        const bool imported = static_cast<int>(main->project().channels.size()) == channels + 1
                              && main->project().channels.back().config.type == zest::Instrument::Sampler
                              && main->project().channels.back().name == "apito";
        check(imported, "soltar um WAV na janela cria um canal Sampler");
        if (!imported) {
            folder.deleteRecursively();
            finishSelfTest(*total);
            return;
        }
        const int insert = main->project().channels.back().config.insert;
        main->addTestStepsFor(channels);
        press(juce::KeyPress::spaceKey);
        auto loudest = std::make_shared<float>(0.0f);
        for (int i = 1; i <= 20; ++i)
            juce::Timer::callAfterDelay(i * 40, [main, loudest, insert] {
                *loudest = juce::jmax(*loudest, main->mixer().levelOf(insert));
            });
        juce::Timer::callAfterDelay(900, [=] {
            check(main->isPlaying() && *loudest > 0.1f, "o sample toca no canal do mixer dele");
            const auto notes = main->noteCount();
            const int count = static_cast<int>(main->project().channels.size());
            main->openChannel(2);
            main->deleteChannelForTest(2);
            const float at = main->playPosition();
            juce::Timer::callAfterDelay(300, [=] {
                check(static_cast<int>(main->project().channels.size()) == count - 1 && main->noteCount() < notes
                          && main->isPlaying() && std::abs(main->playPosition() - at) > 0.5f,
                      "excluir um canal com a música tocando");
                press('Z', ctrl);
                check(static_cast<int>(main->project().channels.size()) == count && main->noteCount() == notes,
                      "Ctrl+Z devolve o canal com as notas");
                press(juce::KeyPress::spaceKey);

                main->openChannel(0);
                press(juce::KeyPress::spaceKey);
                check(main->isPlaying() && main->channelPanel().isVisible(), "com a janela do canal aberta, Espaço toca");
                press(juce::KeyPress::spaceKey);

                const auto saved = folder.getChildFile("projeto.zestproj");
                const bool wrote = main->project().save(saved).wasOk();
                main->filesDropped({wav.getFullPathName()}, 10, 10);
                main->filesDropped({saved.getFullPathName()}, 10, 10);
                juce::Timer::callAfterDelay(200, [=] {
                    auto* question = dynamic_cast<ask::Box*>(juce::ModalComponentManager::getInstance()->getModalComponent(0));
                    check(question != nullptr && static_cast<int>(main->project().channels.size()) == count + 1, "soltar um projeto por cima do que não foi salvo pergunta antes");
                    if (question != nullptr) question->answer(1); // "Não": abre sem salvar
                });
                juce::Timer::callAfterDelay(500, [=] {
                    check(wrote && static_cast<int>(main->project().channels.size()) == count
                              && main->project().channels.back().sample != nullptr,
                          "soltar um projeto na janela abre, com o sample dentro");
                    folder.deleteRecursively();
                    testTransport(*total);
                });
            });
        });
    }

    /** Pausa, teclado-piano, gravação, controles gerais, projeto novo, salvamento automático e fechar. */
    void testTransport(int failures) {
        auto* main = content();
        auto total = std::make_shared<int>(failures);
        auto check = [total](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++*total;
        };
        auto press = [this](int code, int mods = 0, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' ';
            window_->getPeer()->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(mods), typed));
        };
        auto release = [this] { window_->getPeer()->handleKeyUpOrDown(false); };
        const int ctrl = juce::ModifierKeys::ctrlModifier;
        std::printf("-- transporte e projeto\n");

        main->newProjectForTest();
        check(main->noteCount() == 0 && main->patternCount() == 1 && !main->hasUnsavedChanges(), "projeto novo vem vazio");
        main->setSongMode(false);
        if (main->isPlaying()) press(juce::KeyPress::spaceKey);
        main->grabKeyboardFocus();

        if (main->typingOn()) press('t', ctrl); // ele vem ligado
        press('t', ctrl);
        check(main->typingOn(), "Ctrl+T liga o teclado como piano");
        press('z', 0, 'z');
        release();
        check(main->noteCount() == 0, "tocar sem gravar não escreve notas");
        main->toggleRecordForTest();
        check(main->recording() && main->typingOn(), "Gravar não mexe no teclado-piano");
        press('m', ctrl);
        check(main->metronomeOn(), "Ctrl+M liga o metrônomo");
        press(juce::KeyPress::spaceKey);
        juce::Timer::callAfterDelay(500, [=] {
            press('z', 0, 'z');
            press('z', 0, 'z'); // repetição do teclado, sem soltar
            check(main->noteCount() == 1, "gravar: uma tecla segurada escreve uma nota só");
            release();
            press('z', 0, 'z');
            release();
            check(main->noteCount() == 2, "soltar e apertar de novo escreve outra");
            press('z', ctrl);
            check(main->noteCount() == 1, "Ctrl+Z desfaz a gravação, mesmo com o teclado-piano ligado");

            main->openPianoRoll(0);
            press('c', 0, 'c');
            release();
            check(main->noteCount() == 2, "no piano roll, C toca uma nota em vez de trocar de ferramenta");

            main->clickPlayForTest(); // pausar
            juce::Timer::callAfterDelay(200, [=] {
                const float paused = main->playPosition();
                check(!main->isPlaying() && paused >= 1.0f, "pausar mantém a posição");
                main->clickPlayForTest();
                juce::Timer::callAfterDelay(250, [=] {
                    check(main->isPlaying() && main->playPosition() > paused, "tocar de novo continua de onde parou");
                    press(juce::KeyPress::spaceKey);
                    juce::Timer::callAfterDelay(200, [=] {
                        check(!main->isPlaying() && juce::exactlyEqual(main->playPosition(), 0.0f), "Espaço para e volta ao começo");
                        testSaving(*total);
                    });
                });
            });
        });
    }

    void testSaving(int failures) {
        auto* main = content();
        auto total = std::make_shared<int>(failures);
        auto check = [total](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++*total;
        };
        const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getNonexistentChildFile("zest-auto", "");
        main->enableAutosave(folder);
        main->setMasterForTest(0.5f, -2, 0.4f);
        check(juce::exactlyEqual(main->project().inserts[0].volume, zest::volumeGain(0.5f)) && main->project().pitch == -2
                  && juce::exactlyEqual(main->project().swing, 0.4f) && main->hasUnsavedChanges(),
              "volume, pitch e swing gerais");
        juce::Timer::callAfterDelay(1600, [=] {
            Project saved;
            bool matches = true;
            juce::String problem;
            check(Autosave(folder).restore(saved, matches, problem) && !matches && saved.pitch == -2,
                  "o salvamento automático grava sozinho depois de uma mudança");
            window_->closeButtonPressed(); // o mesmo caminho do X da janela
            check(main->askingToClose(), "fechar com mudanças não salvas pergunta antes");
            main->answerClose(2);
            juce::Timer::callAfterDelay(300, [=] {
                check(!main->askingToClose(), "Cancelar mantém o app aberto");
                main->disableAutosaveForTest();
                folder.deleteRecursively();
                testInterface(*total);
            });
        });
    }

    /** Roda os passos em sequência, dando tempo para a janela reagir entre eles. */
    void runSteps(std::shared_ptr<std::vector<std::function<void()>>> steps, size_t index = 0) {
        if (index >= steps->size()) return;
        (*steps)[index]();
        juce::Timer::callAfterDelay(350, [this, steps, index] { runSteps(steps, index + 1); });
    }

    /** Janelas, Esc, menus, ajuda, browser, dicas e projetos da versão web. */
    void testInterface(int failures) {
        auto* main = content();
        auto total = std::make_shared<int>(failures);
        auto check = [total](bool ok, const char* what) {
            std::printf("%s  %s\n", ok ? "ok   " : "FALHA", what);
            if (!ok) ++*total;
        };
        auto press = [this](int code, int mods = 0, juce::juce_wchar typed = 0) {
            if (code == juce::KeyPress::spaceKey) typed = ' ';
            window_->getPeer()->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(mods), typed));
        };
        /** Espaço toca e para: o teclado continua chegando aos atalhos. */
        auto spaceWorks = [main, press] {
            const bool before = main->isPlaying();
            press(juce::KeyPress::spaceKey);
            const bool changed = main->isPlaying() != before;
            press(juce::KeyPress::spaceKey);
            return changed;
        };
        std::printf("-- interface\n");
        const auto fixtures = juce::File(__FILE__).getParentDirectory().getSiblingFile("tests").getChildFile("fixtures");
        auto steps = std::make_shared<std::vector<std::function<void()>>>();
        auto step = [steps](std::function<void()> f) { steps->push_back(std::move(f)); };
        auto channels = [main] { return static_cast<int>(main->project().channels.size()); };

        step([=] {
            main->openFile(fixtures.getChildFile("web-demo.zest"));
            check(channels() == 5 && main->noteCount() > 10, "soltar um projeto .zest da web abre");
            if (main->typingOn()) press('t', juce::ModifierKeys::ctrlModifier);
        });
        step([=] {
            check(main->hintText().contains("web-demo.zest"), "a barra de dicas mostra a mensagem");
            main->rackPanel().open();
            main->openMixer();
            main->grabKeyboardFocus();
            press(juce::KeyPress::escapeKey);
            check(!main->mixerVisible() && main->rackVisible(), "Esc fecha só a janela da frente");
            check(spaceWorks(), "depois do Esc, o Espaço continua funcionando");
        });
        const auto before = std::make_shared<juce::Rectangle<int>>();
        step([=] {
            main->rackPanel().open();
            *before = main->rackPanel().getBounds();
            main->rackPanel().maximiseButton().onClick();
            check(main->rackPanel().getBounds() == main->workspaceBounds(), "maximizar ocupa a área toda");
            window_->setSize(window_->getWidth() + 80, window_->getHeight() + 40);
        });
        step([=] {
            check(main->rackPanel().getBounds() == main->workspaceBounds(), "a janela maximizada acompanha o redimensionamento");
            main->rackPanel().maximiseButton().onClick();
            check(main->rackPanel().getBounds() == *before, "restaurar volta para onde estava");
            window_->setSize(window_->getWidth() - 80, window_->getHeight() - 40);
        });
        step([=] {
            check(main->menuNamesForTest().size() == 8, "oito menus no topo");
            main->menuBar().showMenu(0);
        });
        step([] { juce::PopupMenu::dismissAllActiveMenus(); });
        step([=] {
            check(spaceWorks(), "depois de abrir um menu, o Espaço continua funcionando");
            const int count = channels();
            check(main->chooseMenuItemForTest(2, "Bumbo") && channels() == count + 1, "menu ADICIONAR cria um canal");
            check(main->chooseMenuItemForTest(4, "Mixer") && main->mixerVisible(), "menu VER abre o mixer");
            check(spaceWorks(), "depois de escolher no menu, o Espaço continua funcionando");
        });
        step([=] {
            main->grabKeyboardFocus();
            press(juce::KeyPress::F1Key);
        });
        step([=] {
            auto* help = main->helpWindow();
            check(help != nullptr && help->isVisible(), "F1 abre os atalhos");
            if (help != nullptr) press(juce::KeyPress::escapeKey);
        });
        step([=] {
            check(main->helpWindow() == nullptr || !main->helpWindow()->isVisible(), "Esc fecha os atalhos");
            main->grabKeyboardFocus();
            check(spaceWorks(), "depois dos atalhos, o Espaço funciona");
            int widest = 0;
            auto& bar = main->menuBar();
            const auto names = main->menuNamesForTest();
            for (int i = 0; i < names.size(); ++i)
                widest += bar.getLookAndFeel().getMenuBarItemWidth(bar, i, names[i]);
            check(widest <= main->menuBar().getWidth(), "os oito menus cabem na barra");
            check(main->browserVisible(), "o app abre com o browser, como na web");
            press(juce::KeyPress::F8Key, juce::ModifierKeys::altModifier);
            check(!main->browserVisible(), "Alt+F8 fecha o browser");
            press(juce::KeyPress::F8Key, juce::ModifierKeys::altModifier);
            check(main->browserVisible(), "Alt+F8 abre de novo");
            check(main->rackPanel().getRight() <= main->workspaceBounds().getRight(), "com o browser, as janelas continuam na tela");
        });
        step([=] {
            const int count = channels();
            main->browser().host.open(main->browser().shelf().find("inst:" + juce::String(static_cast<int>(zest::Instrument::Pluck))));
            check(channels() == count + 1 && spaceWorks(), "adicionar pelo browser, e o Espaço funciona");
            press(juce::KeyPress::F8Key, juce::ModifierKeys::altModifier);
            check(!main->browserVisible(), "Alt+F8 fecha o browser");
            main->openFile(fixtures.getChildFile("web-completo.zest"));
            check(channels() == 6 && main->project().channels.back().sample != nullptr && main->project().pitch == -3,
                  "projeto da web com sample abre");
        });
        step([] { juce::ModalComponentManager::getInstance()->cancelAllModalComponents(); }); // o aviso do que faltou
        step([=] {
            std::printf("-- buses, sends e sidechain\n");
            main->openFile(fixtures.getChildFile("web-demo.zest"));
            main->setSongMode(false);
            main->openMixer();
            main->mixer().select(1); // o bumbo
            const auto route = [main](int to, const char* text) {
                MenuBuilder m;
                main->mixer().fillRouting(m, to);
                for (juce::PopupMenu::MenuItemIterator item(m.menu); item.next();)
                    if (item.getItem().text == juce::String::fromUTF8(text) && item.getItem().action) item.getItem().action();
            };
            route(8, "Mandar só para este canal");
            route(7, "Mandar para este canal");
            const auto& routes = main->project().inserts[1].routes;
            check(routes.size() == 2 && main->project().inserts[1].routeTo(8) != nullptr && main->project().inserts[1].routeTo(7) != nullptr,
                  "ligar um canal do mixer só a outro, e depois a mais um");
        });
        const auto bus = std::make_shared<float>(0.0f), send = std::make_shared<float>(0.0f);
        step([=] {
            press(juce::KeyPress::spaceKey);
            check(main->isPlaying(), "depois das listas, o Espaço toca");
            for (int i = 1; i <= 12; ++i)
                juce::Timer::callAfterDelay(i * 25, [=] {
                    *bus = juce::jmax(*bus, main->mixer().levelOf(8));
                    *send = juce::jmax(*send, main->mixer().levelOf(7));
                });
        });
        step([=] {
            check(*bus > 0.1f, "o som do insert 1 passa pelo bus 8");
            check(*send > 0.05f, "e uma cópia chega pelo send no insert 7");
            press(juce::KeyPress::spaceKey);
            main->mixer().select(5);
            main->mixer().addEffect(makeSlot(zest::EffectType::Compressor));
            if (auto* view = main->effectView(main->project().inserts[5].slots.back().id)) {
                MenuBuilder m;
                view->fillKeys(m);
                for (juce::PopupMenu::MenuItemIterator item(m.menu); item.next();)
                    if (item.getItem().text == main->project().insertName(1) && item.getItem().action) item.getItem().action();
            }
            check(main->project().inserts[5].slots.back().sidechain == 1 && spaceWorks(),
                  "ligar o sidechain do bumbo no compressor do baixo");
            press('z', juce::ModifierKeys::ctrlModifier);
            check(main->project().inserts[5].slots.back().sidechain == -1, "Ctrl+Z desfaz o sidechain");
        });
        const auto label = [main]() -> juce::Label* {
            for (auto* child : main->tempoSlider().getChildren())
                if (auto* l = dynamic_cast<juce::Label*>(child)) return l;
            return nullptr;
        };
        const auto type = [this](const char* text) {
            if (auto* peer = window_->getPeer())
                for (const char* c = text; *c != 0; ++c)
                    peer->handleKeyPress(juce::KeyPress(*c, juce::ModifierKeys(), static_cast<juce::juce_wchar>(*c)));
        };
        const auto tempo = [main] { return juce::roundToInt(main->project().tempo); };
        const auto start = std::make_shared<int>(0);
        step([=] {
            std::printf("-- tempo\n");
            *start = tempo();
            auto& slider = main->tempoSlider();
            slider.onDragStart();
            slider.setValue(*start + 2, juce::sendNotificationSync);
            slider.setValue(*start + 12, juce::sendNotificationSync);
            slider.onDragEnd();
            const bool moved = tempo() == *start + 12;
            press('z', juce::ModifierKeys::ctrlModifier);
            check(moved && tempo() == *start, "arrastar o tempo e um Ctrl+Z volta tudo");
            auto* l = label();
            check(l != nullptr && l->isEditableOnSingleClick(), "clicar no tempo permite digitar");
            if (l != nullptr) l->showEditor();
        });
        step([=] {
            if (auto* l = label())
                if (auto* editor = l->getCurrentTextEditor()) editor->selectAll();
            type("140");
        });
        step([=] {
            if (auto* peer = window_->getPeer()) peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
        });
        step([=] {
            check(tempo() == 140, "digitar 140 e Enter muda o tempo");
            check(spaceWorks(), "depois de digitar o tempo, o Espaço funciona");
            if (auto* l = label()) l->showEditor();
        });
        step([=] {
            if (auto* peer = window_->getPeer()) peer->handleKeyPress(juce::KeyPress(juce::KeyPress::escapeKey));
        });
        step([=] {
            check(tempo() == 140 && spaceWorks(), "Esc no tempo cancela, e o Espaço funciona");
        });
        step([=] {
            std::printf("-- compasso, repetição e contagem\n");
            if (main->recording()) main->toggleRecordForTest();
            main->newProjectForTest();
            main->rackPanel().open();
            const auto bar = [main] { return juce::roundToInt(main->project().lengthOf(main->project().pattern())); };
            main->setMeter(3, 4);
            check(main->project().meter.numerator == 3 && bar() == 12 && spaceWorks(), "em 3/4 o pattern passa a ter 12 passos");
            press('z', juce::ModifierKeys::ctrlModifier);
            check(main->project().meter.numerator == 4 && bar() == 16, "Ctrl+Z volta para 4/4");
            main->openFile(fixtures.getChildFile("web-demo.zest"));
            main->setSongMode(true);
            main->playlist().getParentComponent()->setVisible(true);
        });
        step([=] {
            auto& list = main->playlist();
            const auto from = list.rulerPoint(1).toFloat(), to = list.rulerPoint(15).toFloat();
            auto source = juce::Desktop::getInstance().getMainMouseSource();
            auto at = [&](juce::Point<float> p) {
                return juce::MouseEvent(source, p, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier, 1.0f, 0, 0, 0, 0, &list, &list,
                                        juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, p != from);
            };
            list.mouseDown(at(from));
            list.mouseDrag(at(to));
            list.mouseUp(at(to));
            check(main->project().loopOn && main->project().loopEnd == 16, "Ctrl e arrastar na régua repete o primeiro compasso");
            press(juce::KeyPress::spaceKey);
        });
        for (int i = 0; i < 6; ++i) step([] {});
        step([=] {
            check(main->isPlaying() && main->playPosition() < 16, "tocando, o cursor fica no trecho repetido");
            press(juce::KeyPress::spaceKey);
            main->setTempoChange(16, 90);
            check(main->project().tempoChanges.size() == 1 && spaceWorks(), "mudança de tempo no compasso 2");
            main->askTempoChange(32);
        });
        const auto dialog = [] {
            return dynamic_cast<ask::Box*>(juce::ModalComponentManager::getInstance()->getModalComponent(0));
        };
        step([=] {
            auto* box = dialog();
            check(box != nullptr && box->editor(0) != nullptr, "a janela pede o BPM");
            if (box == nullptr || box->getPeer() == nullptr) return;
            auto* editor = box->editor(0);
            editor->grabKeyboardFocus();
            editor->selectAll();
            for (const char c : {'7', '5'}) box->getPeer()->handleKeyPress(juce::KeyPress(c, juce::ModifierKeys(), static_cast<juce::juce_wchar>(c)));
        });
        step([=] {
            if (auto* box = dialog(); box != nullptr && box->getPeer() != nullptr)
                box->getPeer()->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
        });
        step([=] {
            bool found = false;
            for (const auto& c : main->project().tempoChanges)
                found = found || (juce::exactlyEqual(c.step, 32.0f) && juce::exactlyEqual(c.bpm, 75.0f));
            check(found && dialog() == nullptr, "digitar 75 e Enter cria a mudança de tempo");
            check(spaceWorks(), "depois da janela de tempo, o Espaço funciona");
            for (int i = 0; i < 4; ++i) main->tapTempo(100.0 + i * 0.6);
            check(tempo() == 100, "quatro toques no TAP: 100 BPM");
            press('z', juce::ModifierKeys::ctrlModifier);
            check(tempo() != 100, "um Ctrl+Z desfaz a série de toques");
            main->tapButton().onClick();
            check(spaceWorks(), "depois do TAP, o Espaço funciona");
            check(main->chooseMenuItemForTest(5, "Contagem antes de gravar"), "ligar a contagem");
            if (!main->recording()) main->toggleRecordForTest();
            press(juce::KeyPress::spaceKey);
        });
        step([=] { check(main->countingIn() && main->playPosition() < 0.01f, "com gravação armada, conta antes de tocar"); });
        for (int i = 0; i < 12; ++i) step([] {});
        step([=] {
            check(!main->countingIn() && main->playPosition() > 0, "depois da contagem, a música anda");
            press(juce::KeyPress::spaceKey);
            main->toggleRecordForTest();
        });
        auto clips = std::make_shared<size_t>(0);
        auto recorded = std::make_shared<juce::File>(juce::File::getSpecialLocation(juce::File::tempDirectory)
                                                         .getChildFile("zest-selftest-audio.wav"));
        step([=] {
            std::printf("-- áudio e gravação\n");
            main->chooseMenuItemForTest(5, "Contagem antes de gravar"); // desliga a contagem ligada acima
            main->newProjectForTest();
            {
                recorded->deleteFile();
                juce::WavAudioFormat format;
                std::unique_ptr<juce::OutputStream> stream = recorded->createOutputStream();
                auto writer = format.createWriterFor(
                    stream, juce::AudioFormatWriterOptions{}.withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
                std::vector<float> tone(88200);
                for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin(static_cast<float>(i) * 0.06f);
                const float* const data[1] = {tone.data()};
                writer->writeFromFloatArrays(data, 1, static_cast<int>(tone.size()));
            }
            auto& list = main->playlist();
            list.getParentComponent()->toFront(false);
            const auto spot = main->getLocalPoint(&list, list.pointFor(17, 2));
            main->filesDropped({recorded->getFullPathName()}, spot.x, spot.y);
            const auto& all = main->project().clips;
            check(all.size() == 1 && all[0].isAudio() && all[0].track == 2 && juce::exactlyEqual(all[0].start, 16.0f)
                      && std::abs(all[0].duration - 2.0) < 0.01,
                  "soltar um WAV na playlist cria o clipe ali");
            main->setSongMode(true);
            main->seekForTest(16);
            press(juce::KeyPress::spaceKey);
        });
        auto heard = std::make_shared<float>(0.0f);
        step([=] {
            *heard = main->mixer().levelOf(main->project().channels.back().config.insert);
            check(main->isPlaying() && *heard > 0.1f, "o áudio da Playlist toca no insert dele");
            press(juce::KeyPress::spaceKey);
            main->setTempoForTest(120);
            main->seekForTest(0);
            *clips = main->project().clips.size();
            check(main->chooseInput("Teste", 3).wasOk() && main->project().inserts[3].armed, "escolher a entrada de um canal do mixer já o arma");
            main->toggleRecordForTest();
        });
        step([=] { press(juce::KeyPress::spaceKey); });
        step([=] { check(main->takingAudio() && main->isPlaying(), "armar e tocar no modo SONG grava"); });
        step([] {});
        step([=] {
            press(juce::KeyPress::spaceKey);
            const auto& all = main->project().clips;
            const bool made = all.size() == *clips + 1 && all.back().isAudio() && juce::exactlyEqual(all.back().start, 0.0f);
            check(!main->takingAudio() && made && all.back().duration > 0.2 && all.back().duration < 8
                      && main->project().channels.back().name.startsWith(juce::String::fromUTF8("Gravação")),
                  "parar põe a gravação na Playlist");
            const auto& sound = main->project().channels.back().sample;
            check(made && sound != nullptr
                      && std::abs(*std::max_element(sound->left.begin(), sound->left.end()) - 0.25f) < 0.01f,
                  "o que entrou é o que foi gravado");
            main->toggleRecordForTest();
            press('Z', juce::ModifierKeys::ctrlModifier);
            check(main->project().clips.size() == *clips && main->project().inserts[3].armed, "Ctrl+Z desfaz a gravação, e o canal continua armado");
            main->markRecordingForTest(3, 7);
            press(juce::KeyPress::spaceKey);
        });
        step([] {});
        step([] {});
        step([] {});
        step([=] {
            const auto& all = main->project().clips;
            check(main->isPlaying() && !main->recording() && !main->takingAudio() && all.size() == *clips + 1 && juce::exactlyEqual(all.back().start, 3.0f)
                      && std::abs(all.back().duration - 0.5) < 0.02,
                  "os marcadores ligam e desligam a gravação no lugar certo");
            press(juce::KeyPress::spaceKey);
            press('Z', juce::ModifierKeys::ctrlModifier);
            main->markRecordingForTest(-1, -1);
            main->chooseInput({}, -1);
        });
        const auto rendered = std::make_shared<juce::File>(juce::File::createTempFile(".wav"));
        step([=] { main->openRenderBox(*rendered).startButton().onClick(); });
        step([] {});
        step([] {});
        step([] {});
        step([=] {
            check(rendered->getSize() > 50000 && main->dialogs().current() == nullptr, "exportar corre por fora da janela, que fecha no fim");
            rendered->deleteFile();
            auto& box = main->openRenderBox(*rendered);
            box.startButton().onClick();
            box.startButton().onClick(); // agora o botão desiste
            main->dialogs().close();     // e fechar no meio não trava nem deixa arquivo
            check(!rendered->exists(), "desistir da exportação não deixa arquivo");
        });
        step([=] {
            const auto problem = main->tryInput();
            if (problem.isEmpty()) std::printf("ok     o microfone deste computador abre e fecha\n");
            else std::printf("aviso  microfone não testado: %s\n", problem.replace("\n", " ").toRawUTF8());
            press(juce::KeyPress::spaceKey);
        });
        step([=] {
            check(main->isPlaying() && main->playPosition() > 0, "depois do microfone, a música continua tocando");
            if (silent::wanted()) { // só na placa de mentira: nunca liga o microfone de ninguém sozinho
                auto& mic = main->rackView().microphoneButton();
                mic.onClick();
                juce::PopupMenu::dismissAllActiveMenus();
                check(main->mixerVisible() && !main->audioInputs().isEmpty(), "o botão Microfone do rack abre a lista de entradas");
                main->chooseInput(main->audioInputs()[0], main->mixer().selected());
                main->refreshMicrophoneForTest();
                check(main->liveInput().isNotEmpty() && mic.getToggleState(), "escolhida a entrada, o botão do rack acende");
                mic.onClick();
                main->refreshMicrophoneForTest();
                check(main->liveInput().isEmpty() && !mic.getToggleState(), "clicar no botão aceso desliga o microfone");
            }
            press(juce::KeyPress::spaceKey);
            recorded->deleteFile();
        });
        auto notes = std::make_shared<size_t>(0);
        step([=] {
            std::printf("-- sincronismo\n");
            main->followForTest(true, false);
            // 49 pulsos a 100 BPM, com a hora de cada um
            for (int i = 0; i < 49; ++i) {
                auto tick = juce::MidiMessage::midiClock();
                tick.setTimeStamp(10.0 + i * 0.025);
                main->sendMidiForTest(tick);
            }
            main->sendMidiForTest(juce::MidiMessage::midiStart());
        });
        step([=] {});
        step([=] {
            check(std::abs(main->tempoForTest() - 100.0f) < 0.5f, "segue o BPM do MIDI Clock de fora");
            check(main->playingForTest(), "o Start de fora dá play");
            main->sendMidiForTest(juce::MidiMessage::midiStop());
        });
        step([=] {});
        step([=] {
            check(!main->playingForTest(), "o Stop de fora para");
            main->followForTest(false, false);
        });
        auto other = std::make_shared<LinkSync>(); // um "outro programa" na mesma máquina
        step([=] {
            std::printf("-- Ableton Link\n");
            if (!LinkSync::available()) return;
            main->toggleLinkForTest();
            other->enable(true, 120);
        });
        for (int i = 0; i < 6; ++i) step([] {});
        step([=] {
            if (!LinkSync::available()) return;
            check(main->linkPeersForTest() > 0 && other->peers() > 0, "Link: os dois programas se encontram");
            other->setTempo(133);
        });
        for (int i = 0; i < 3; ++i) step([] {});
        step([=] {
            if (!LinkSync::available()) return;
            check(std::abs(main->tempoForTest() - 133.0f) < 0.1f, "Link: o tempo mudado fora chega no app");
            other->setPlaying(true);
        });
        for (int i = 0; i < 12; ++i) step([] {}); // o app espera o próximo compasso
        step([=] {
            if (!LinkSync::available()) return;
            check(main->playingForTest(), "Link: o play de fora dá play no app");
            other->setPlaying(false);
        });
        for (int i = 0; i < 2; ++i) step([] {});
        step([=] {
            if (!LinkSync::available()) return;
            check(!main->playingForTest(), "Link: o stop de fora para o app");
            other->enable(false, 0);
            main->toggleLinkForTest();
        });
        step([=] {
            std::printf("-- pistas\n");
            const auto before = main->project().channels.size();
            main->addInstrumentTrackForTest(7);
            check(main->project().channels.size() == before + 1 && main->project().trackName(7) != "Track 8",
                  "pista de instrumento cria canal, pattern e nome");
            main->undoForTest();
            main->addMidiChannelForTest();
            check(main->project().channels.back().plugin == "midi:1", "canal de saída MIDI é criado");
        });
        step([=] {
            main->sendMidiForTest(juce::MidiMessage::noteOn(1, 60, 0.8f));
        });
        step([=] { main->sendMidiForTest(juce::MidiMessage::noteOff(1, 60)); });
        step([=] { main->undoForTest(); });
        step([=] {
            std::printf("-- teclado MIDI e busca\n");
            main->setSongMode(false);
            if (!main->recording()) main->toggleRecordForTest();
            press(juce::KeyPress::spaceKey);
            *notes = main->noteCount();
        });
        step([=] { main->sendMidiForTest(juce::MidiMessage::noteOn(1, 64, 0.8f)); });
        step([=] {});
        step([=] {});
        step([=] { main->sendMidiForTest(juce::MidiMessage::noteOff(1, 64)); });
        step([=] {
            check(main->lastNoteLength() > 1.5f, "a nota gravada tem o tamanho do tempo em que a tecla ficou apertada");
            main->sendMidiForTest(juce::MidiMessage::pitchWheel(1, 12000));
            main->sendMidiForTest(juce::MidiMessage::controllerEvent(1, 64, 127));
            main->sendMidiForTest(juce::MidiMessage::channelPressureChange(1, 90));
            main->sendMidiForTest(juce::MidiMessage::controllerEvent(1, 64, 0));
            main->sendMidiForTest(juce::MidiMessage::pitchWheel(1, 8192));
        });
        step([=] {
            check(main->noteCount() == *notes + 1, "nota do teclado MIDI é gravada no pattern");
            press(juce::KeyPress::spaceKey);
            main->toggleRecordForTest();
            press(juce::KeyPress::F1Key, juce::ModifierKeys::altModifier);
        });
        step([=] {
            auto& search = main->commandSearch();
            check(search.isVisible() && search.matches() > 30, "Alt+F1 abre a busca com os comandos dos menus");
            search.editor().setText("zest reverb", false);
            search.editor().onTextChange();
            check(search.matches() == 1, "a busca acha um efeito pelo nome");
            search.editor().onEscapeKey();
            check(!search.isVisible(), "Esc fecha a busca");
        });
        auto project = std::make_shared<juce::File>(juce::File::getSpecialLocation(juce::File::tempDirectory)
                                                        .getChildFile("zest-selftest-salvar.zestproj"));
        step([=] {
            main->newProjectForTest();
            main->project().save(*project);
            main->filesDropped({project->getFullPathName()}, 10, 10);
            main->setTempoForTest(141);
            press('S', juce::ModifierKeys::ctrlModifier);
        });
        step([=] {
            Project saved;
            check(saved.load(*project).wasOk() && juce::exactlyEqual(saved.tempo, 141.0f) && !main->hasUnsavedChanges(),
                  "Ctrl+S salva no mesmo arquivo, sem perguntar de novo");
            project->deleteFile();
        });
        step([=] {
            std::printf("-- modo performance da Playlist\n");
            main->newProjectForTest();
            auto& p = main->editableProject();
            p.patterns.front().notes = {{0, 16, 0, 60, 0.9f}};
            check(live::prepare(p, 4, 16, "Pad"), "a área dos clipes é criada antes do começo da música");
            auto clip = arrange::fresh(p, {ClipSource::Pattern, 0}, 0, 16);
            clip.muted = true;
            p.clips = {clip};
            prefs::set("midi.performance", 2);
            main->setSongMode(true);
            main->setTempoForTest(240);
            main->seekForTest(p.songStart());
            main->playlist().refresh();
            press(juce::KeyPress::spaceKey);
        });
        const auto rack = std::make_shared<float>(0.0f);
        const auto listen = [=] { *rack = main->mixer().levelOf(main->project().channels.front().config.insert); };
        step([=] {
            listen();
            check(main->livePlayer().running() && main->livePlayer().heard(0) < 0 && *rack < 0.01f, "a música toca e o clipe mudo espera");
            main->sendMidiForTest(juce::MidiMessage::noteOn(2, 1, 0.8f)); // pista 1, coluna 2
        });
        step([] {});
        step([=] {
            listen();
            check(main->livePlayer().heard(0) == 0 && *rack > 0.02f, "o pad do controlador dispara o clipe, e ele se ouve");
            main->toggleRecordForTest();
        });
        step([] {});
        step([] {});
        step([=] {
            main->toggleRecordForTest();
            press(juce::KeyPress::spaceKey);
        });
        step([=] {
            const auto& p = main->project();
            check(!main->livePlayer().running() && p.clips.size() > 1 && std::all_of(p.clips.begin() + 1, p.clips.end(), [&](const Clip& c) { return c.start >= p.songStart() - 0.01f && c.track == 0 && !c.muted; }),
                  "o que foi disparado com a gravação ligada vira parte da música");
            main->undoForTest();
            check(main->project().clips.size() == 1, "e se desfaz de uma vez");
            prefs::set("midi.performance", juce::var());
        });
        step([=] {
            std::printf("-- modo performance\n");
            main->newProjectForTest();
            auto& p = main->editableProject();
            p.patterns.push_back({"B", {}});
            p.patterns.push_back({"C", {}});
            main->setTempoForTest(240); // um compasso por segundo
            main->performance().setFollow(Performance::Follow::Next, 1);
            main->performance().press(0, false);
        });
        step([] {});
        step([=] { check(main->performance().sounding() == std::vector<int>{0}, "o botão apertado começa a tocar"); });
        step([] {});
        step([=] { check(main->performance().sounding() == std::vector<int>{1}, "no fim da volta vai sozinho para o próximo"); });
        step([] {});
        step([] {});
        step([=] {
            check(main->performance().sounding() == std::vector<int>{2}, "e depois para o seguinte");
            main->performance().setFollow(Performance::Follow::Repeat, 1);
            press(juce::KeyPress::spaceKey);
        });
        step([=] {
            std::printf("-- cenas e pads no controlador\n");
            auto& perf = main->performance();
            perf.press(0, false);
            perf.press(1, true);
            perf.saveScene();
            perf.press(2, false);
            perf.setPadsFromController(true);
        });
        step([=] {
            check(!main->project().scenes.empty(), "a cena é guardada no projeto");
            main->performance().launchScene(static_cast<int>(main->project().scenes.size()) - 1);
        });
        step([=] {
            check(main->performance().layers() == std::vector<int>({0, 1}), "chamar a cena traz os patterns dela");
            main->sendMidiForTest(juce::MidiMessage::noteOn(1, Performance::kFirstPadNote + 2, 0.8f));
        });
        step([=] {
            check(main->performance().layers() == std::vector<int>{2}, "uma nota do controlador aperta o botão");
            main->performance().setPadsFromController(false);
            press(juce::KeyPress::spaceKey);
        });
        const auto loudness = [main] {
            juce::AudioBuffer<float> block(2, 512);
            block.clear();
            const juce::ScopedLock lock(main->audioCallbackLockForTest());
            main->getNextAudioBlock({&block, 0, 512});
            return block.getMagnitude(0, 512);
        };
        step([=] {
            std::printf("-- ouvir a entrada\n");
            main->setMonitoring(true);
        });
        step([=] {
            check(loudness() > 0.2f, "com o monitor ligado, a entrada sai nas caixas");
            main->setMonitoring(false);
        });
        step([=] {
            std::printf("-- botão do controlador MIDI\n");
            main->learnControllerForTest({0, MidiLink::Strip, 0, zest::kStripVolume});
            main->sendMidiForTest(juce::MidiMessage::controllerEvent(1, 20, 64));
        });
        step([=] {
            check(std::abs(main->project().inserts[0].volume - zest::volumeGain(1.25f * 64.0f / 127.0f)) < 0.01f,
                  "aprender um botão e girar mexe no volume geral");
            // o caminho do botão direito, num knob qualquer (aqui o BPM)
            auto menu = main->knobMenuForTest(main->tempoSlider());
            for (juce::PopupMenu::MenuItemIterator item(menu, true); item.next();)
                if (item.getItem().text.startsWith("Ligar ao controlador") && item.getItem().action) item.getItem().action();
            main->sendMidiForTest(juce::MidiMessage::controllerEvent(1, 21, 127));
        });
        step([=] {
            check(std::abs(main->project().tempo - 522.0f) < 0.5f, "botão direito num knob liga ele ao controlador");
        });
        step([this, total] { finishSelfTest(*total); });
        runSteps(steps);
    }

    void finishSelfTest(int failures) {
        std::printf("%s\n", failures ? "Há falhas." : "Tudo ok.");
        setApplicationReturnValue(failures ? 1 : 0);
        quit();
    }

    void takeScreenshot(const juce::File& file) {
        auto* content = dynamic_cast<MainComponent*>(window_->getContentComponent());
        if (getCommandLineParameterArray().contains("--help-window")) content->showHelp();
        if (getCommandLineParameterArray().contains("--narrow")) window_->setSize(1090, 700);
        if (const auto args = getCommandLineParameterArray(); args.contains("--tamanho")) { // --tamanho 1920x1080
            const auto size = juce::StringArray::fromTokens(args[args.indexOf("--tamanho") + 1], "x", {});
            window_->setSize(size[0].getIntValue(), size[1].getIntValue());
            content->windowReady();
        }
        if (getCommandLineParameterArray().contains("--grande")) { // interface em 125%, sem guardar
            interfaceScale::apply(125);
            window_->setSize(1100, 700);
        }
        if (getCommandLineParameterArray().contains("--automacao")) { // uma curva de volume no Master
            auto& p = content->editableProject();
            p.automation.push_back({0, 0, 0, {{0, 0.0f}, {16, 1.0f}, {40, 0.6f}, {64, 0.9f}}});
            content->openAutomation();
            content->automationEditor().refresh();
            if (getCommandLineParameterArray().contains("--onda")) content->automationEditor().generate(lfo::Shape::Sine);
        }
        if (getCommandLineParameterArray().contains("--audio")) { // um áudio "Voz.wav" ao lado da foto, na pista 2
            auto& list = content->playlist();
            const auto spot = content->getLocalPoint(&list, list.pointFor(16, 1));
            list.getParentComponent()->getParentComponent()->toFront(false);
            content->filesDropped({file.getSiblingFile("Voz.wav").getFullPathName()}, spot.x, spot.y);
            content->setSongMode(true);
        }
        if (getCommandLineParameterArray().contains("--editor")) { // o editor com o áudio de --audio, um trecho marcado
            content->editableProject().currentChannel = static_cast<int>(content->project().channels.size()) - 1;
            content->openSampleEditor();
            const auto& channels = content->project().channels;
            if (channels.back().sample != nullptr) {
                const auto length = channels.back().sample->left.size();
                content->sampleEditor().select({length / 5, length / 2});
            }
        }
        if (getCommandLineParameterArray().contains("--performance")) { // quatro patterns, dois tocando juntos
            auto& p = content->editableProject();
            for (const char* name : {"Verso", "Refrão", "Ponte"}) p.patterns.push_back({juce::String::fromUTF8(name), {}});
            content->openPerformance();
            content->performance().press(0, false);
            content->performance().press(2, true);
        }
        if (getCommandLineParameterArray().contains("--analisador")) { // tocando, com o analisador aberto
            content->openAnalyzer();
            content->performance().press(0, false);
        }
        if (getCommandLineParameterArray().contains("--timeline")) {
            content->setTempoChange(32, 90);
            auto& list = content->playlist();
            const auto from = list.rulerPoint(18).toFloat(), to = list.rulerPoint(30).toFloat();
            auto source = juce::Desktop::getInstance().getMainMouseSource();
            auto at = [&](juce::Point<float> p) {
                return juce::MouseEvent(source, p, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier, 1.0f, 0, 0, 0, 0, &list, &list,
                                        juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, p != from);
            };
            list.mouseDown(at(from));
            list.mouseDrag(at(to));
            list.mouseUp(at(to));
        }
        if (getCommandLineParameterArray().contains("--piano")) content->openPianoRoll(4);
        if (getCommandLineParameterArray().contains("--channels")) content->openChannel(4);
        if (const auto args = getCommandLineParameterArray(); args.contains("--canal")) { // --canal sample|envelope|misc|layer, com o áudio "Voz.wav" ao lado da foto
            const auto page = args[args.indexOf("--canal") + 1];
            if (page == "layer") {
                auto& p = content->editableProject();
                auto layer = makeChannel(p.channels[0].config.type);
                layer.name = "Layer";
                layer.layering.on = true;
                layer.layer = {p.channels[0].id, p.channels[1].id};
                p.channels.push_back(layer);
                content->openChannel(static_cast<int>(p.channels.size()) - 1);
            } else {
                content->filesDropped({file.getSiblingFile("Voz.wav").getFullPathName()}, 10, 10);
                content->channelWindow().open(page == "envelope" ? ChannelWindow::Page::Envelope : page == "misc" ? ChannelWindow::Page::Misc : ChannelWindow::Page::Sample);
            }
        }
        if (getCommandLineParameterArray().contains("--routing")) {
            auto& mixer = content->mixer();
            content->openMixer();
            auto& p = content->editableProject();
            for (const int from : {1, 2}) mixer::connect(p, from, 8, mixer::Link::Send, true);
            mixer::connect(p, 5, 7, mixer::Link::Send, false);
            mixer.select(5);
            mixer.addEffect(makeSlot(zest::EffectType::Compressor));
            p.inserts[5].slots.back().sidechain = 1;
            mixer.refresh();
        }
        if (getCommandLineParameterArray().contains("--mixer")) {
            content->openMixer();
            content->mixer().select(zest::kDemoReverbInsert);
            content->mixer().addEffect(makeSlot(zest::EffectType::Compressor)); // com a janela dele aberta
        }
        if (getCommandLineParameterArray().contains("--microfone")) { // mixer com a primeira entrada ligada
            content->addMicrophone();
            if (const auto names = content->audioInputs(); !names.isEmpty())
                content->chooseInput(names[0], content->mixer().selected());
            // a página de áudio das configurações, fotografada à parte
            InputSection page(content->inputControl());
            page.setSize(500, 160);
            const auto picture = page.createComponentSnapshot(page.getLocalBounds());
            juce::FileOutputStream out(file.getSiblingFile(file.getFileNameWithoutExtension() + "-config.png"));
            out.setPosition(0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream(picture, out);
        }
        for (int i = content->getNumChildComponents() - 1; i >= 0; --i) // sem dicas do mouse na foto
            if (auto* tip = dynamic_cast<juce::TooltipWindow*>(content->getChildComponent(i))) tip->setAlpha(0.0f);
        juce::Timer::callAfterDelay(300, [this, content, file] {
            juce::Component* target = content;
            if (auto* help = content->helpWindow()) target = help;
            const auto image = target->createComponentSnapshot(target->getLocalBounds());
            file.deleteFile();
            juce::FileOutputStream stream(file);
            if (stream.openedOk()) juce::PNGImageFormat().writeImageToStream(image, stream);
            stream.flush();
            quit();
        });
    }

    class Window final : public juce::DocumentWindow {
    public:
        explicit Window(const juce::String& name)
            : DocumentWindow(name, juce::Colour(0xff2f363d), DocumentWindow::allButtons) {
            // sem a barra do sistema: a barra de cima é a do próprio programa, igual no Windows e no Linux
            setUsingNativeTitleBar(false);
            theme::samePainter(*this);
            setTitleBarHeight(0);
            setDropShadowEnabled(false);
            setContentOwned(new MainComponent(), true);
            setResizable(true, false);
            setResizeLimits(1090, 560, 4096, 2160);
            // numa tela menor que a janela, ela encolhe para caber
            if (const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                screen != nullptr && !juce::JUCEApplication::getCommandLineParameterArray().contains("--screenshot")) {
                const auto room = screen->userBounds.toNearestInt().reduced(0, 20);
                setSize(juce::jmin(getWidth(), room.getWidth()), juce::jmin(getHeight(), room.getHeight()));
            }
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
            if (MainComponent::rememberDevices) { // abre como ficou da última vez; na primeira, na tela toda
                if (const auto last = prefs::get("janela").toString(); last.isEmpty()) setFullScreen(true);
                else restoreWindowStateFromString(last);
                dynamic_cast<MainComponent*>(getContentComponent())->windowReady();
            }
            getContentComponent()->grabKeyboardFocus();
        }
        ~Window() override {
            if (MainComponent::rememberDevices) prefs::set("janela", getWindowStateAsString());
        }
        // a borda de redimensionar fica por cima do conteúdo, sem tirar espaço dele
        juce::BorderSize<int> getBorderThickness() const override { return juce::BorderSize<int>(isFullScreen() ? 0 : 5); }
        juce::BorderSize<int> getContentComponentBorder() const override { return {}; }
        void resized() override {
            DocumentWindow::resized();
            if (resizableBorder != nullptr) resizableBorder->toFront(false);
        }
        // A janela do JUCE aceita o foco do teclado; sem isto, Espaço e teclas F se perderiam
        // sempre que ela (e não o conteúdo) estivesse com o foco.
        bool keyPressed(const juce::KeyPress& key) override {
            return getContentComponent()->keyPressed(key) || DocumentWindow::keyPressed(key);
        }
        bool keyStateChanged(bool isKeyDown) override {
            return getContentComponent()->keyStateChanged(isKeyDown) || DocumentWindow::keyStateChanged(isKeyDown);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<theme::Look> look_;
    std::shared_ptr<void> pluginHost_;
    std::unique_ptr<Window> window_;
};

START_JUCE_APPLICATION(ZestApplication)
