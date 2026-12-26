// O que cada aba das configurações mostra.
#include "Ask.hpp"
#include "InterfaceScale.hpp"
#include "Logbook.hpp"
#include "MainComponent.hpp"
#include "Outside.hpp"
#include "SettingsWindow.hpp"
#include <set>

using theme::utf8;

namespace {
juce::String bufferText(int size, double rate) { return juce::String(size) + " (" + juce::String(size * 1000.0 / juce::jmax(1.0, rate), 1) + " ms)"; }
juce::String channelText(int v) { return v == 0 ? juce::String("---") : juce::String(v); }
std::function<int()> saved(const char* key, int fallback = 0) {
    return [key, fallback] { return prefs::number(key, fallback); };
}
std::function<void(int)> save(const char* key) {
    return [key](int v) { prefs::set(key, v); };
}
/** Um traço de ponta a ponta do quadro. */
struct Rule final : juce::Component {
    Rule() { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff2d363c)); }
};
void rule(SettingsSheet& s, int y) { s.put(s.own<Rule>(), {36, y, 596, 1}); }
juce::String title(const char* text) { return i18n::tr(utf8(text)); }
constexpr juce::uint32 kSystem = 0xff3ea0ff, kProject = 0xffffb23e, kOther = 0xffbcff52;
} // namespace

void MainComponent::openSettings(SettingsTab tab) {
    if (auto* open = dynamic_cast<SettingsWindow*>(settings_.current())) {
        open->choose(static_cast<int>(tab));
        open->grabKeyboardFocus();
        return;
    }
    std::vector<SettingsWindow::Tab> tabs = {
        {"MIDI", "Aparelhos MIDI de entrada e saída", "midi", kSystem, 0, [this](SettingsSheet& s) { fillMidiSettings(s); }},
        {"Áudio", "Placas de som / mixer", "soundwave", kSystem, 0, [this](SettingsSheet& s) { fillAudioSettings(s); }},
        {"Geral", "Sistema / outros", "gear", kSystem, 0, [this](SettingsSheet& s) { fillGeneralSettings(s); }},
        {"Arquivo", "Arquivos e pastas", "folder", kSystem, 0, [this](SettingsSheet& s) { fillFileSettings(s); }},
        {"Tema", "Aparência", "gear", kSystem, 0, [this](SettingsSheet& s) { fillThemeSettings(s); }},
        {"Projeto", "Projeto atual", "pages", kProject, 15, [this](SettingsSheet& s) { fillProjectSettings(s); }},
        {"Info", "Créditos do projeto", "info", kProject, 0, [this](SettingsSheet& s) { fillInfoSettings(s); }},
        {"Registro", "Registro para diagnóstico", "lens", kOther, 15, [this](SettingsSheet& s) { fillDebugSettings(s); }},
        {"Sobre", "Sobre o Zest Studio", "slices", kOther, 0, [this](SettingsSheet& s) { fillAboutSettings(s); }},
    };
    settings_.show(std::make_unique<SettingsWindow>(std::move(tabs), static_cast<int>(tab), getHeight() - 8), false);
}

// ---------------- MIDI ----------------

void MainComponent::fillMidiSettings(SettingsSheet& s) {
    s.start(7);
    s.section("Saída¦midi", 281);
    auto& outputs = s.own<SettingsTable>("Por onde saem as notas dos canais de saída MIDI e o sincronismo", std::vector<SettingsTable::Column>{{"Nome", 420}, {"Estado", 170}});
    outputs.header = false;
    const auto ports = [] {
        std::vector<std::pair<juce::String, juce::String>> all; // nome e identificador
#if !JUCE_WINDOWS
        all.emplace_back("Zest Studio", "");
#endif
        for (const auto& device : juce::MidiOutput::getAvailableDevices()) all.emplace_back(device.name, device.identifier);
        return all;
    };
    outputs.rows = [this, ports] {
        std::vector<juce::StringArray> rows;
        for (const auto& [name, id] : ports()) rows.push_back({name, syncSender_.portName() == name ? title("Em uso") : juce::String()});
        return rows;
    };
    outputs.lit = [this, ports](int row) {
        const auto all = ports();
        return row < static_cast<int>(all.size()) && syncSender_.portName() == all[static_cast<size_t>(row)].first;
    };
    outputs.onPick = [this, ports, &s](int row) {
        const auto all = ports();
        if (row >= static_cast<int>(all.size())) return;
        if (syncSender_.open(all[static_cast<size_t>(row)].second)) prefs::set("midi.porta", all[static_cast<size_t>(row)].first);
        else report(juce::Result::fail(utf8("Não consegui abrir essa porta.")), {});
        s.sync();
    };
    s.put(outputs, {36, 27, 596, 177});
    s.follow([&outputs] { outputs.refresh(); });
    const auto type = [] { return juce::jlimit(0, 6, prefs::number("midi.sincronismo", 0)); };
    const auto send = [this, type](bool on) { toggleSend(on && type() == 0, on && type() > 0); };
    s.lamp(52, 219, "Enviar o sincronismo mestre", [this] { return syncSender_.clock() || syncSender_.timecode(); }, [this, send] { send(!(syncSender_.clock() || syncSender_.timecode())); });
    s.option(233, 219, "Enviar fim de todas as notas ao parar", "midi.calar", true);
    rule(s, 238);
    s.number(219, 257, 44, "Atraso do sincronismo (ms)", -500, 500, saved("midi.sincronismo.atraso"), [this](int v) {
        prefs::set("midi.sincronismo.atraso", v);
        syncSender_.setOffset(v);
    }, {}, true);
    static constexpr const char* kTypes[] = {"MIDI clock", "MTC 24 fps", "MTC 25 fps", "MTC 30 fps (drop)", "MTC 30 fps (non-drop)", "MTC 29.97 fps (drop)", "MTC 29.97 fps (non-drop)"};
    s.list(463, 257, 169, "", [type] { return juce::String(kTypes[type()]); }, [this, type, send](MenuBuilder& m) {
        for (int i = 0; i < 7; ++i) {
            if (i == 1) m.line();
            m.radio(kTypes[i], type() == i, [this, i, send] {
                const bool on = syncSender_.clock() || syncSender_.timecode();
                prefs::set("midi.sincronismo", i);
                syncSender_.setRate(i);
                if (on) send(true);
            });
        }
    });
    s.label("Tipo de sincronismo", 457, 257, juce::Justification::centredRight);

    s.section("Entrada¦midi", 387);
    auto& inputs = s.own<SettingsTable>("Teclados e controladores ligados ao computador", std::vector<SettingsTable::Column>{{"Nome", 420}, {"Estado", 170}});
    inputs.header = false;
    const auto devices = [] { return juce::MidiInput::getAvailableDevices(); };
    const auto on = [this, devices](int row) {
        const auto all = devices();
        return juce::isPositiveAndBelow(row, all.size()) && deviceManager.isMidiInputDeviceEnabled(all[row].identifier);
    };
    inputs.rows = [devices, on] {
        std::vector<juce::StringArray> rows;
        const auto all = devices();
        for (int i = 0; i < all.size(); ++i) rows.push_back({all[i].name, title(on(i) ? "Ligado" : "Desligado")});
        return rows;
    };
    inputs.lit = on;
    inputs.onPick = [&s](int) { s.sync(); };
    const auto flip = [this, devices, &inputs](int row) {
        const auto all = devices();
        if (juce::isPositiveAndBelow(row, all.size())) useMidiInput(all[row], !deviceManager.isMidiInputDeviceEnabled(all[row].identifier));
        inputs.refresh();
    };
    inputs.onOpen = [flip, &s](int row) {
        flip(row);
        s.sync();
    };
    s.put(inputs, {36, 26, 596, 181});
    s.follow([&inputs] {
        inputs.refresh();
        if (inputs.chosen() < 0) inputs.choose(0);
    });
    s.lamp(52, 221, "Ligar¦aparelho", [on, &inputs] { return on(inputs.chosen()); }, [flip, &inputs] { flip(inputs.chosen()); }, "Ouvir o aparelho escolhido na lista");
    rule(s, 240);
    s.choice(42, 257, 104, "A força da nota controla", "midi.velocidade", 1, {"(nada)", "Velocidade¦nota", "Mod X", "Mod Y"});
    s.choice(42, 286, 104, "A força ao soltar controla", "midi.soltura", 1, {"(nada)", "Soltura"});
    s.option(52, 314, "Pegar o controle só ao passar por ele (takeover)", "midi.pegar", false);
    s.option(52, 335, "Aceitar o controlador assim que ele se mexe", "midi.aceitar", true);
    s.option(52, 356, "O pedal segura o fim das notas", "midi.pedal", true);
    const auto channel = [&s](int y, const char* name, const char* key) { s.number(600, y, 32, name, 0, 16, saved(key), save(key), channelText, true); };
    channel(256, "Canal MIDI para tocar cada canal do rack", "midi.omni");
    channel(285, "Canal MIDI para pular entre marcadores", "midi.marcadores");
    channel(314, "Canal MIDI do modo performance", "midi.performance");
    channel(343, "Canal MIDI para calar canais do rack", "midi.mudos");
    s.option(595, 365, "", "midi.mudos.soltar", false).small = true;
    s.label("Mudar ao soltar", 587, 365, juce::Justification::centredRight, true);

    s.section("Sincronismo externo", 84);
    const auto follow = [this] { return followClock_ ? 1 : followTimecode_ ? 2 : 0; };
    static constexpr const char* kFollow[] = {"Desligado", "MIDI clock", "MIDI timecode (MTC)"};
    s.list(42, 39, 170, "Seguir um relógio de fora", [follow] { return title(kFollow[follow()]); }, [this, follow](MenuBuilder& m) {
        for (int i = 0; i < 3; ++i)
            m.radio(kFollow[i], follow() == i, [this, i] {
                followClock_ = i == 1;
                followTimecode_ = i == 2;
                lastTimecode_ = 0;
            });
    });
    s.number(585, 39, 45, "Atraso externo (milissegundos)", -500, 500, saved("midi.externo.atraso"), save("midi.externo.atraso"), {}, true);
    s.text({38, 55, 400, 18}, [this, follow] {
        return title("Estado:") + " " + title(follow() == 0 ? "desligado¦sincronismo" : lastTimecode_ != 0 || (followClock_ && playing_) ? "acompanhando¦sincronismo" : "esperando¦sincronismo");
    });

    s.loose(35);
    s.button({29, 1, 138, 34}, "Procurar aparelhos de novo", [this] {
        midiNames_.clear();
        connectMidiKeyboards();
    });
    s.lamp(434, 18, "Teclado MPE", [this] { return mpe_; }, [this] { setMpe(!mpe_); }, "Cada nota no seu canal MIDI, com o seu próprio deslize (MPE)", true);
    if (LinkSync::available()) s.lamp(631, 18, "Ligar o Ableton Link", [this] { return link_.enabled(); }, [this] { toggleLink(); }, "Acompanhar o tempo de outros programas na mesma rede", true);
}

// ---------------- áudio ----------------

void MainComponent::fillAudioSettings(SettingsSheet& s) {
    s.section("Entrada e saída", 326);
    s.list(42, 39, 364, "Aparelho de saída", [this] {
        auto* device = deviceManager.getCurrentAudioDevice();
        return device == nullptr ? title("(nenhum)") : device->getTypeName() + ": " + deviceManager.getAudioDeviceSetup().outputDeviceName;
    }, [this](MenuBuilder& m) {
        auto* device = deviceManager.getCurrentAudioDevice();
        const auto now = deviceManager.getAudioDeviceSetup().outputDeviceName;
        for (auto* type : deviceManager.getAvailableDeviceTypes()) {
            type->scanForDevices();
            const auto names = type->getDeviceNames(false);
            if (names.isEmpty()) continue;
            m.header(type->getTypeName());
            for (const auto& name : names)
                m.radio(name, device != nullptr && device->getTypeName() == type->getTypeName() && name == now, [this, kind = type->getTypeName(), name] { chooseOutput(kind, name); });
        }
        m.line().radio("(nenhum)", device == nullptr, [this] { chooseOutput({}, {}); });
    });
    s.list(42, 68, 70, "Amostras por segundo (Hz)", [this] {
        auto* device = deviceManager.getCurrentAudioDevice();
        return device == nullptr ? juce::String("---") : juce::String(juce::roundToInt(device->getCurrentSampleRate()));
    }, [this](MenuBuilder& m) {
        if (auto* device = deviceManager.getCurrentAudioDevice())
            for (const double rate : device->getAvailableSampleRates())
                m.radio(juce::String(juce::roundToInt(rate)), juce::approximatelyEqual(rate, device->getCurrentSampleRate()), [this, rate] {
                    auto setup = deviceManager.getAudioDeviceSetup();
                    setup.sampleRate = rate;
                    changeAudio(setup);
                });
    });
    s.option(52, 96, "Soltar a placa quando o Zest não estiver na frente", "audio.soltar", false);
    s.label("Estado¦audio", 42, 120);
    s.text({86, 111, 520, 18}, [this] {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr) return title("Desligada¦placa");
        const double rate = device->getCurrentSampleRate();
        return title("Ligada: ") + juce::String((device->getCurrentBufferSizeSamples() + device->getOutputLatencyInSamples()) * 1000.0 / rate, 1) + " ms";
    }, [this] { return juce::Colour(deviceManager.getCurrentAudioDevice() == nullptr ? 0xffd0333f : 0xff9fdd5a); });
    s.list(42, 149, 130, "Tamanho do buffer", [this] {
        auto* device = deviceManager.getCurrentAudioDevice();
        return device == nullptr ? juce::String("---") : bufferText(device->getCurrentBufferSizeSamples(), device->getCurrentSampleRate());
    }, [this](MenuBuilder& m) {
        if (auto* device = deviceManager.getCurrentAudioDevice())
            for (const int size : device->getAvailableBufferSizes())
                m.radio(bufferText(size, device->getCurrentSampleRate()), size == device->getCurrentBufferSizeSamples(), [this, size] {
                    auto setup = deviceManager.getAudioDeviceSetup();
                    setup.bufferSize = size;
                    changeAudio(setup);
                });
    });
    const auto input = inputControl();
    s.list(42, 178, 364, "Aparelho de entrada (microfone)", [input] { return input.current().isEmpty() ? title("(nenhum)") : inputLabel(input.current()); }, [input](MenuBuilder& m) {
        m.radio("(nenhum)", input.current().isEmpty(), [input] { input.pick({}); }).line();
        for (const auto& name : input.devices()) m.radio(inputLabel(name), name == input.current(), [input, name] { input.pick(name); });
    });
    static constexpr const char* kModes[] = {"Estéreo (canais 1 e 2)", "Mono: canal 1", "Mono: canal 2"};
    s.list(42, 207, 170, "Canais da entrada", [input] { return title(kModes[input.mode()]); }, [input](MenuBuilder& m) {
        for (int i = 0; i < 3; ++i) m.radio(kModes[i], input.mode() == i, [input, i] { input.setMode(i); });
    });
    s.lamp(356, 207, "Ouvir a entrada (use fones)", input.monitoring, input.toggleMonitor);
    s.button({42, 226, 170, 22}, "Medir o atraso da placa", [this] { measureLatency(); });
    s.text({220, 228, 200, 18}, [this] { return measuredLatency_ < 0 ? title("Ainda não medido") : juce::String(measuredLatency_ * 1000.0 / juce::jmax(1.0, sampleRate_), 1) + " ms"; });
    s.text({430, 228, 196, 18}, [this] {
        auto* device = deviceManager.getCurrentAudioDevice();
        return juce::String(device == nullptr ? 0 : juce::jmax(0, device->getXRunCount())) + " " + title("falhas no som");
    }).where = juce::Justification::centredRight;
    s.lamp(52, 266, "Rodar cada plugin num processo separado", [this] { return plugins_.isolated(); }, [this] { plugins_.setIsolated(!plugins_.isolated()); }, "Se um plugin travar, o Zest continua aberto. Vale para os que forem abertos de agora em diante");
    rule(s, 283);
    s.slider(349, 301, 97, "Ajuste do cursor", -100, 100, 0, [] { return static_cast<double>(prefs::number("audio.cursor", 0)); }, [](double v) { prefs::set("audio.cursor", juce::roundToInt(v)); },
             [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; }, -8);
    s.label("Cursor de reprodução", 42, 301);

    s.section("Mixer", 172);
    s.choice(42, 39, 125, "Qualidade ao mudar o tom dos áudios", "audio.qualidade", 3, {"Reta, 2 pontos", "Hermite, 6 pontos", "Sinc, 16 pontos", "Sinc, 24 pontos", "Sinc, 32 pontos", "Sinc, 64 pontos", "Sinc, 128 pontos", "Sinc, 256 pontos", "Sinc, 512 pontos"}, [this] { applyAudioChoices(); });
    const auto side = [this, &s](int x, const char* name, const char* key) {
        s.number(x, 69, 39, name, 0, zest::kInserts - 1, saved(key), [this, key](int v) {
            prefs::set(key, v);
            applyAudioChoices();
        }, channelText);
    };
    side(42, "Canal da prévia do browser", "audio.previa");
    side(344, "Canal do metrônomo", "audio.metronomo");
    s.option(52, 98, "Tocar notas cortadas pelo começo", "audio.cortadas", true, [this] { applyAudioChoices(); });
    s.option(52, 119, "Zerar os plugins ao tocar", "audio.zerar", false, [this] { applyAudioChoices(); });
    s.list(42, 147, 68, "Espaços de efeito em cada canal novo do mixer", [] { return juce::String(prefs::number("mixer.espacos", 10)); }, [](MenuBuilder& m) {
        for (int i = 1; i <= zest::kSlots; ++i) m.radio(juce::String(i), prefs::number("mixer.espacos", 10) == i, [i] { prefs::set("mixer.espacos", i); });
    });
}

// ---------------- geral ----------------

void MainComponent::fillGeneralSettings(SettingsSheet& s) {
    s.section("Tela", 116, true);
    s.list(42, 39, 67, "Escala da interface", [] { return juce::String(interfaceScale::get()) + "%"; }, [](MenuBuilder& m) {
        for (const int percent : {100, 110, 125, 150, 175, 200})
            m.radio(juce::String(percent) + "%", interfaceScale::get() == percent, [percent] { juce::MessageManager::callAsync([percent] { interfaceScale::set(percent); }); }, interfaceScale::fits(percent) || percent == interfaceScale::get());
    });
    s.choice(42, 68, 129, "Suavidade do movimento", "tela.ritmo", 1, {"Menos suave", "Suave¦tela", "Ultrassuave"}, [this] { startTimerHz(screenRate()); });
    s.option(52, 97, "Cursor mais visível", "tela.visivel", false, [this] { timeline::bright() = prefs::flag("tela.visivel", false); repaint(); });

    s.section("Idioma", 122, true);
    static constexpr const char* kLanguages[][2] = {{"auto", "O do sistema"}, {"pt", "Português (Brasil)"}, {"en", "English (US)"}};
    const auto language = [] { return i18n::choice() == "pt" ? 1 : i18n::choice() == "en" ? 2 : 0; };
    s.list(42, 39, 178, "Idioma¦campo", [language] { return title(kLanguages[language()][1]); }, [this, language](MenuBuilder& m) {
        for (int i = 0; i < 3; ++i)
            m.radio(kLanguages[i][1], language() == i, [this, i] {
                i18n::saveChoice(kLanguages[i][0]);
                report(juce::Result::ok(), utf8("O idioma novo vale a partir da próxima vez que o Zest abrir."));
            });
    });
    const auto names = [this] {
        noteNamesChanged();
        refreshControls();
        pianoRoll_.repaint();
    };
    s.choice(42, 68, 178, "Nomes das notas", "notas.nomes", 0, {"Inglês", "Alemão", "Solfejo (dó, ré, mi…)"}, names);
    s.choice(42, 97, 100, "Notas pretas", "notas.bemois", 0, {"Sustenidos - #", "Bemóis - b"}, names);

    s.section("Entrada¦geral", 146, true);
    s.option(52, 39, "Funções de clicar e segurar", "piano.segurar", true, [this] { pianoRoll_.readOptions(); });
    s.option(52, 60, "Usar os dois botões do mouse no channel rack", "rack.doisbotoes", false);
    s.button({412, 28, 212, 22}, "Gerenciar atalhos", [this] { showHelp(); });
    const auto speed = [&s](int y, const char* name, const char* key) {
        s.slider(42, y, 151, name, -100, 100, 0, [key] { return static_cast<double>(prefs::number(key, 0)); }, [key](double v) { prefs::set(key, juce::roundToInt(v)); },
                 [](double v) { return juce::String(juce::roundToInt(std::pow(4.0, v / 100) * 100)) + "%"; });
    };
    speed(87, "Velocidade para rolar para cima e para baixo", "roda.vertical");
    speed(115, "Velocidade para rolar para os lados", "roda.horizontal");

    s.section("Histórico¦configurações", 130, true);
    s.number(42, 38, 39, "Máximo de desfazer", 10, 999, [] { return prefs::number("desfazer.maximo", 100); }, [](int v) { prefs::set("desfazer.maximo", v); });
    s.option(52, 65, "Desfazer vários passos seguidos", "desfazer.seguidos", true);
    s.option(52, 86, "Mostrar o histórico no browser ao desfazer", "desfazer.mostrar", false);
    s.option(52, 107, "Mostrar as mudanças mais novas em cima", "desfazer.novas", false, [this] { refreshBrowser(); });

    s.section("Avisos", 62, true);
    const auto manage = std::make_shared<juce::Component::SafePointer<juce::TextButton>>();
    *manage = &s.button({42, 28, 138, 23}, "Gerenciar mensagens", [manage] {
        MenuBuilder m;
        m.header("Perguntar antes de");
        for (const auto& [key, name] : {std::pair{"perguntas.canais", "Apagar canais¦pergunta"}, {"perguntas.patterns", "Apagar patterns"}, {"perguntas.pistas", "Apagar pistas da playlist"}})
            m.stay(name, [k = key] { return !prefs::flag(k); }, [k = key] { prefs::toggle(k); });
        if (*manage != nullptr) m.show(*manage);
    });

    s.section("Outros¦configurações", 270, true);
    s.option(52, 39, "Dar nome aos canais sozinho", "canais.nomes", true);
    s.option(52, 60, "Escolher junto o canal do mixer", "canais.mixer", true);
    s.option(52, 81, "Aproximar sozinho no piano roll", "piano.aproximar", false);
    s.option(52, 102, "Voltar ao estado de antes depois do solo", "solo.voltar", false);
    s.option(52, 123, "Pintar uma nota por vez no piano roll", "piano.mono", false, [this] { pianoRoll_.readOptions(); });
    s.option(52, 144, "Criar clipes de automação onde a música está", "automacao.cursor", true);
    s.option(52, 165, "Escolher o primeiro canal com notas ao trocar de pattern", "patterns.canal", false);
    s.list(42, 193, 164, "Modelo padrão", [] {
        const auto now = defaultTemplate();
        return juce::File::isAbsolutePath(now) ? juce::File(now).getFileNameWithoutExtension() : i18n::tr(now);
    }, [this](MenuBuilder& m) { fillTemplates(m, [](const juce::String& name) { prefs::set("modelo", name); }); });
    s.choice(42, 222, 164, "Projeto ao abrir", "projeto.inicio", 2, {"Projeto vazio", "Modelo padrão", "Último projeto usado"});
    s.option(52, 249, "Ler o andamento dos áudios", "samples.andamento", true);
    s.option(340, 249, "Ler a nota dos áudios", "samples.nota", true);
}

// ---------------- arquivos ----------------

void MainComponent::fillFileSettings(SettingsSheet& s) {
    s.section("Cópia de segurança", 93);
    s.choice(42, 39, 334, "Salvar sozinho", "backup.ritmo", 2, {"Nunca (só lembrar a cada 10 minutos)", "Raramente (a cada 15 minutos)", "De vez em quando (a cada 10 minutos)", "Sempre (a cada 5 minutos)", "Muito (a cada 5 minutos e antes de abrir plugins)", "O tempo todo (a cada minuto e antes de abrir plugins)"});
    s.number(593, 39, 38, "Máximo", 1, 100, [] { return prefs::number("backup.maximo", 20); }, [](int v) { prefs::set("backup.maximo", v); }, {}, true);
    s.choice(42, 68, 334, "Lugar", "backup.lugar", 0, {"Sempre na pasta de cópias do Zest", "Na pasta de dados do projeto, se houver uma"});

    s.section("Plugins", 64, false, 29, 171);
    s.button({42, 28, 115, 23}, "Gerenciar plugins", [this] { openPluginManager(); });
    s.section("Pasta do usuário", 64, false, 177, 638, true);
    auto& reset = s.button({190, 28, 73, 23}, "Voltar", [this] { setDocumentsFolder({}); });
    s.follow([&reset] { reset.setEnabled(prefs::text("pasta.usuario").isNotEmpty()); });
    s.button({263, 28, 34, 23}, "Escolher outra pasta", [this] {
        chooseFile(utf8("Pasta do usuário"), documentsFolder(), "", true, [this](const juce::File& folder) { setDocumentsFolder(folder); });
    }, "folder");
    s.text({308, 30, 320, 18}, [] { return documentsFolder().getFullPathName() + juce::File::getSeparatorString(); });

    s.section("Outras pastas do browser", 419);
    auto& folders = s.own<SettingsTable>("Pastas suas que aparecem no browser. Clique no desenho para escolher; o botão direito tira", std::vector<SettingsTable::Column>{{"Pasta", 409}, {"Nome no browser", 140}}, "folder");
    folders.spare = 40;
    folders.rows = [this] {
        std::vector<juce::StringArray> rows;
        for (const auto& f : browser_.library().folders()) rows.push_back({f.getFullPathName(), f.getFileName()});
        return rows;
    };
    const auto renew = [this, &s] {
        refreshBrowser();
        s.sync();
    };
    folders.onIcon = folders.onOpen = [this, renew](int row) {
        const auto now = browser_.library().folders();
        chooseFile("Uma pasta sua", juce::isPositiveAndBelow(row, now.size()) ? now[row] : documentsFolder(), "", true, [this, renew, old = juce::isPositiveAndBelow(row, now.size()) ? now[row] : juce::File()](const juce::File& folder) {
            if (old != juce::File()) browser_.library().removeFolder(old);
            browser_.library().addFolder(folder);
            renew();
        });
    };
    folders.onMenu = [this, renew, &folders](int row) {
        const auto now = browser_.library().folders();
        if (!juce::isPositiveAndBelow(row, now.size())) return;
        MenuBuilder m;
        m.item("Abrir a pasta", [folder = now[row]] { folder.startAsProcess(); }).item("Tirar do browser", [this, renew, folder = now[row]] {
            browser_.library().removeFolder(folder);
            renew();
        });
        m.show(&folders);
    };
    s.put(folders, {35, 26, 599, 388});
    s.follow([&folders] {
        folders.refresh();
        if (folders.chosen() < 0) folders.choose(0);
    });

    s.section("Programas de fora", 143);
    auto& tools = s.own<SettingsTable>("Programas que o menu Ferramentas abre. Clique no desenho para escolher; o botão direito muda o nome ou tira", std::vector<SettingsTable::Column>{{"Arquivo", 292}, {"Nome¦campo", 140}}, "folder");
    tools.spare = 12;
    tools.rows = [] {
        std::vector<juce::StringArray> rows;
        for (const auto& t : outside::all()) rows.push_back({t.file, t.name});
        return rows;
    };
    tools.onPick = [&s](int) { s.sync(); };
    tools.onIcon = tools.onOpen = [this, &s](int row) {
        chooseFile("Programa", {}, "", false, [&s, row, safe = juce::Component::SafePointer<SettingsSheet>(&s)](const juce::File& file) {
            auto list = outside::all();
            if (!juce::isPositiveAndBelow(row, static_cast<int>(list.size()))) list.emplace_back();
            auto& t = list[juce::jmin(static_cast<size_t>(juce::jmax(0, row)), list.size() - 1)];
            t.file = file.getFullPathName();
            t.name = file.getFileNameWithoutExtension();
            outside::save(list);
            if (safe != nullptr) s.sync();
        });
    };
    tools.onMenu = [this, &s, &tools](int row) {
        if (!juce::isPositiveAndBelow(row, static_cast<int>(outside::all().size()))) return;
        MenuBuilder m;
        m.item("Mudar o nome…", [&s, row] {
            ask::text("Programas de fora", "Nome no menu:", outside::all()[static_cast<size_t>(row)].name, [&s, row, safe = juce::Component::SafePointer<SettingsSheet>(&s)](const juce::String& name) {
                outside::change(row, [&](outside::Tool& t) { if (name.trim().isNotEmpty()) t.name = name.trim(); });
                if (safe != nullptr) s.sync();
            });
        }).item("Abrir agora", [this, row] { openOutside(row); }).item("Tirar da lista", [&s, row] {
            auto list = outside::all();
            if (row < static_cast<int>(list.size())) list.erase(list.begin() + row);
            outside::save(list);
            s.sync();
        });
        m.show(&tools);
    };
    s.put(tools, {35, 27, 480, 100});
    s.follow([&tools] {
        tools.refresh();
        if (tools.chosen() < 0) tools.choose(0);
    });
    const auto part = [&s, &tools](int y, const char* name, bool outside::Tool::*field) {
        auto& l = s.lamp(530, y, name, [&tools, field] { return outside::at(tools.chosen()).*field; }, [&tools, field] {
            outside::change(tools.chosen(), [field](outside::Tool& t) { t.*field = !(t.*field); });
        });
        s.follow([&l, &tools] { l.setFaded(!juce::isPositiveAndBelow(tools.chosen(), static_cast<int>(outside::all().size()))); });
    };
    part(39, "Mandar a pasta", &outside::Tool::path);
    part(60, "Mandar o projeto", &outside::Tool::project);
    part(81, "Abrir junto", &outside::Tool::startup);
}

// ---------------- tema ----------------

namespace {
/** Os temas prontos e os da pessoa, cada um num quadrinho com a cara da interface. */
class ThemeCards final : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kStep = 141, kAcross = 202, kWide = 186, kTall = 105;
    ThemeCards() {
        scroll_.onMove = [this] { repaint(); };
        addAndMakeVisible(scroll_);
        refresh();
    }
    std::function<void()> onWear;
    void refresh() {
        cards_.clear();
        for (const auto& r : skin::kReady) cards_.push_back({i18n::tr(utf8(r.name)), r.mood, false});
        if (const auto* own = prefs::get("tema.meus").getDynamicObject())
            for (const auto& item : own->getProperties()) cards_.push_back({item.name.toString(), skin::read(item.value), true});
        repaint();
    }
    void resized() override {
        scroll_.setBounds(getWidth() - 14, 2, 11, getHeight() - 6);
        scroll_.setRange(((static_cast<int>(cards_.size()) + 2) / 3) * kStep, getHeight(), kStep / 3.0);
    }
    juce::Rectangle<int> cardArea(int i) const { return {3 + i % 3 * kAcross, 3 + i / 3 * kStep - juce::roundToInt(scroll_.start()), kWide, kTall}; }
    void paint(juce::Graphics& g) override {
        for (int i = 0; i < static_cast<int>(cards_.size()); ++i) {
            const auto r = cardArea(i);
            if (r.getBottom() + 30 < 0 || r.getY() > getHeight()) continue;
            const auto& card = cards_[static_cast<size_t>(i)];
            g.drawImageAt(pictureOf(card.mood), r.getX(), r.getY());
            if (card.mood == skin::mood()) {
                g.setColour(juce::Colour(0xff1f8fff));
                g.drawRect(r.expanded(1), 3);
            }
            g.setColour(i == hot_ ? juce::Colours::white : juce::Colour(0xffd3d9dd));
            theme::drawWords(g, theme::names(true), card.name, static_cast<float>(r.getCentreX()), r.getBottom() + 16, juce::Justification::centred);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int i = at(e.getPosition());
        if (i < 0) return;
        const auto card = cards_[static_cast<size_t>(i)];
        if (e.mods.isPopupMenu()) {
            if (!card.own) return;
            MenuBuilder m;
            m.item("Apagar tema", [safe = SafePointer<ThemeCards>(this), name = card.name] {
                if (auto* own = prefs::get("tema.meus").getDynamicObject()) {
                    auto next = own->clone();
                    next->removeProperty(name);
                    prefs::set("tema.meus", juce::var(next.release()));
                }
                if (safe != nullptr) safe->refresh();
            });
            m.show(this);
            return;
        }
        skin::wear(card.mood);
        if (onWear) onWear();
    }
    void mouseMove(const juce::MouseEvent& e) override { if (const int i = at(e.getPosition()); i != hot_) hot_ = i, repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hot_ = -1, repaint(); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override { scroll_.setStart(scroll_.start() - wheel.deltaY * 240); }
    juce::String getTooltip() override { return hot_ < 0 ? juce::String() : cards_[static_cast<size_t>(hot_)].name; }

private:
    struct Card {
        juce::String name;
        skin::Mood mood;
        bool own;
    };
    int at(juce::Point<int> p) const {
        for (int i = 0; i < static_cast<int>(cards_.size()); ++i)
            if (cardArea(i).withTrimmedBottom(-24).contains(p)) return i;
        return -1;
    }
    /** Um resumo da janela principal: barra, browser, rack, mixer e playlist, com as cores do tema. */
    static juce::Image pictureOf(const skin::Mood& mood) {
        juce::Image image(juce::Image::RGB, kWide, kTall, true);
        juce::Graphics g(image);
        const auto fill = [&](juce::uint32 colour, float x, float y, float w, float h) {
            g.setColour(skin::shown(juce::Colour(colour), mood));
            g.fillRect(x, y, w, h);
        };
        fill(0xff5e676d, 0, 0, kWide, kTall);
        fill(0xff3c454b, 0, 0, kWide, 11);
        for (int i = 0; i < 9; ++i) fill(i == 3 ? 0xffff9e51 : 0xff2c3135, 40.0f + static_cast<float>(i) * 11, 2, 8, 3);
        fill(0xff3a4349, 0, 12, 30, kTall);
        for (int i = 0; i < 11; ++i) fill(i % 4 == 1 ? 0xff6f9fb8 : 0xff8b959a, 4, 17.0f + static_cast<float>(i) * 8, 12.0f + static_cast<float>(i * 7 % 11), 2);
        fill(0xff3f484d, 34, 16, 60, 34);
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 12; ++i) fill((i * 5 + row * 3) % 4 == 0 ? 0xffd9dee0 : i / 4 % 2 == 0 ? 0xff596369 : 0xff6b5558, 50.0f + static_cast<float>(i) * 3.4f, 21.0f + static_cast<float>(row) * 7, 2.6f, 4);
        fill(0xff3f484d, 34, 54, 60, 48);
        for (int i = 0; i < 9; ++i) {
            fill(0xff32393e, 37.0f + static_cast<float>(i) * 6.2f, 58, 5, 40);
            fill(0xff9fdd5a, 38.5f + static_cast<float>(i) * 6.2f, 92.0f - static_cast<float>((i * 13 + 5) % 22), 2, 4.0f + static_cast<float>((i * 13 + 5) % 22));
        }
        fill(0xff3f484d, 98, 16, 86, 86);
        fill(0xff34444e, 112, 22, 70, 78);
        static constexpr juce::uint32 kClips[] = {0xff6f9f72, 0xffb0705f, 0xff5f86b0, 0xffb09a5f, 0xff8a6fb0};
        for (int row = 0; row < 7; ++row) {
            fill(0xff515b61, 100, 23.0f + static_cast<float>(row) * 11, 11, 10);
            fill(kClips[row % 5], 113.0f + static_cast<float>(row * 17 % 23), 23.0f + static_cast<float>(row) * 11, 18.0f + static_cast<float>(row * 11 % 21), 10);
        }
        return image;
    }
    std::vector<Card> cards_;
    ThinScroll scroll_{true};
    int hot_ = -1;
};
} // namespace

void MainComponent::fillThemeSettings(SettingsSheet& s) {
    s.section("Temas", 496);
    auto& cards = s.own<ThemeCards>();
    s.put(cards, {35, 33, 602, 461});
    cards.onWear = [&s] { s.sync(); };
    s.section("Ajustes", 100);
    const auto knob = [&s, &cards](int x, const char* name, float skin::Mood::*part) {
        auto& k = s.own<FineSlider>();
        parts::prepareDial(k, {0, 0}, 36, 0xffffb23e);
        parts::setColour(k, "middle", juce::Colour(0xffffb23e));
        k.setRange(-1, 1);
        k.setDoubleClickReturnValue(true, 0);
        k.onValueChange = [&k, &cards, part, name] {
            auto m = skin::mood();
            m.*part = static_cast<float>(k.getValue());
            skin::wear(m);
            cards.repaint();
            k.setTooltip(i18n::tr(utf8(name)) + "\t" + juce::String(juce::roundToInt(k.getValue() * 100)) + "%");
        };
        k.setTooltip(i18n::tr(utf8(name)));
        s.put(k, {x - 18, 32, 36, 36});
        struct Notch final : juce::Component { // onde o knob volta ao normal
            void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xffcf8a2e)); }
        };
        auto& notch = s.own<Notch>();
        notch.setInterceptsMouseClicks(false, false);
        s.put(notch, {x - 1, 26, 2, 3});
        s.label(name, x, 78, juce::Justification::centred);
        s.follow([&k, part] { k.setValue(skin::mood().*part, juce::dontSendNotification); });
    };
    knob(71, "Matiz¦tema", &skin::Mood::hue);
    knob(132, "Saturação¦tema", &skin::Mood::saturation);
    knob(193, "Brilho¦tema", &skin::Mood::brightness);
    knob(254, "Contraste¦tema", &skin::Mood::contrast);
    knob(315, "Texto¦tema", &skin::Mood::text);
    s.section("Opções¦tema", 62);
    s.lamp(52, 39, "Modo claro", [] { return skin::mood().light; }, [] {
        auto m = skin::mood();
        m.light = !m.light;
        skin::wear(m);
    });
    s.loose(29);
    s.button({120, 0, 43, 29}, "Voltar", [] { skin::wear({}); });
    s.button({163, 0, 96, 29}, "Guardar tema…", [&cards] {
        ask::text("Guardar tema", "Nome do tema:", "", [safe = juce::Component::SafePointer<ThemeCards>(&cards)](const juce::String& typed) {
            const auto name = typed.trim();
            if (name.isEmpty()) return;
            const auto* old = prefs::get("tema.meus").getDynamicObject();
            auto next = old == nullptr ? std::make_unique<juce::DynamicObject>() : old->clone();
            next->setProperty(name, skin::written(skin::mood()));
            prefs::set("tema.meus", juce::var(next.release()));
            if (safe != nullptr) safe->refresh();
        });
    });
}

// ---------------- projeto ----------------

void MainComponent::fillProjectSettings(SettingsSheet& s) {
    const auto change = [this](auto action) {
        return [this, action] {
            checkpoint();
            action();
            sequenceDirty_ = channelsDirty_ = mixerDirty_ = true;
            touched();
        };
    };
    s.section("Pasta de dados", 92);
    static constexpr const char* kFolders[] = {"Não usar uma pasta de dados", "Guardar ao lado do arquivo do projeto", "Guardar na pasta escolhida"};
    const auto kind = [this] { return project_.dataFolder.isEmpty() ? 0 : project_.dataFolder == "." ? 1 : 2; };
    const auto choose = [this, change, &s] {
        chooseFile("Pasta de dados", dataFolder(), "", true, [this, change, &s, safe = juce::Component::SafePointer<SettingsSheet>(&s)](const juce::File& folder) {
            change([this, folder] { project_.dataFolder = folder.getFullPathName(); })();
            if (safe != nullptr) s.sync();
        });
    };
    s.list(42, 39, 309, "", [kind] { return title(kFolders[kind()]); }, [this, kind, change, choose](MenuBuilder& m) {
        m.radio(kFolders[0], kind() == 0, change([this] { project_.dataFolder = {}; }));
        m.radio(kFolders[1], kind() == 1, change([this] { project_.dataFolder = "."; }));
        m.radio(kFolders[2], kind() == 2, choose);
    });
    auto& open = s.button({42, 57, 75, 23}, "Abrir¦pasta", [this] {
        dataFolder().createDirectory();
        dataFolder().startAsProcess();
    });
    s.follow([this, &open] { open.setEnabled(dataFolder() != juce::File()); });
    s.button({117, 57, 33, 23}, "Escolher outra pasta", choose, "folder");
    s.text({155, 59, 470, 18}, [this, kind] { return kind() == 1 && dataFolder() == juce::File() ? title("(salve o projeto primeiro)") : dataFolder() == juce::File() ? title("(nenhuma)") : dataFolder().getFullPathName(); });

    s.section("Tempo¦projeto", 93);
    const auto count = [&s, this](int y, const char* name, std::vector<int> values, int zest::Meter::*part) {
        s.list(42, y, 48, name, [this, part] { return juce::String(project_.meter.*part); }, [this, values, part](MenuBuilder& m) {
            for (const int v : values)
                m.radio(juce::String(v), project_.meter.*part == v, [this, v, part] {
                    auto meter = project_.meter;
                    meter.*part = v;
                    setMeter(meter.numerator, meter.denominator);
                });
        });
    };
    count(39, "Numerador", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}, &zest::Meter::numerator);
    count(68, "Denominador", {2, 4, 8, 16}, &zest::Meter::denominator);

    s.section("Avançado", 112, true);
    static constexpr const char* kLaws[] = {"Circular", "Triangular"};
    s.list(42, 39, 85, "Lei do panorama", [this] { return title(kLaws[project_.flatPan ? 1 : 0]); }, [this, change](MenuBuilder& m) {
        for (int i = 0; i < 2; ++i) m.radio(kLaws[i], project_.flatPan == (i == 1), change([this, i] { project_.flatPan = i == 1; }));
    });
    s.lamp(52, 67, "Tocar notas cortadas nos clipes", [this] { return project_.playCut; }, change([this] { project_.playCut = !project_.playCut; }));
    s.lamp(52, 88, "Corte rápido nos grupos de corte", [this] { return project_.fastCut; }, change([this] { project_.fastCut = !project_.fastCut; }));

    s.section("Playlist", 62, true);
    s.lamp(52, 38, "Emendas automáticas", [this] { return project_.autoCrossfade; }, change([this] { project_.autoCrossfade = !project_.autoCrossfade; }));
    s.option(340, 38, "Emendas automáticas em projetos novos", "projeto.emendas", true);
}

// ---------------- informações ----------------

void MainComponent::fillInfoSettings(SettingsSheet& s) {
    s.start(0, 829);
    const auto write = [this](juce::String ProjectInfo::*part) {
        return [this, part](const juce::String& text) {
            project_.info.*part = text;
            touched();
        };
    };
    const auto read = [this](juce::String ProjectInfo::*part) { return [this, part] { return project_.info.*part; }; };
    const auto words = [&s](int x, int y, const char* name) { s.text({x, y - 66 - 9, 200, 18}, [name] { return title(name); }); };
    words(25, 88, "Título");
    s.field({29, 97 - 66, 403, 26}, false, read(&ProjectInfo::title), write(&ProjectInfo::title));
    s.lamp(631, 109 - 66, "Mostrar ao abrir", [this] { return project_.info.showOnOpen; }, [this] {
        project_.info.showOnOpen = !project_.info.showOnOpen;
        touched();
    }, "", true);
    words(25, 139, "Autor");
    s.field({29, 148 - 66, 403, 22}, false, read(&ProjectInfo::author), write(&ProjectInfo::author));
    words(454, 139, "Gênero");
    s.field({458, 148 - 66, 160, 22}, false, read(&ProjectInfo::genre), write(&ProjectInfo::genre));
    const auto genres = std::make_shared<juce::Component::SafePointer<juce::TextButton>>();
    *genres = &s.button({620, 147 - 66, 19, 24}, "Gêneros", [this, genres] {
        MenuBuilder m;
        for (const char* name : {"Ambiente", "Blues", "Clássica", "Country", "Drum and bass", "Dubstep", "Eletrônica", "Forró", "Funk", "Gospel", "Hip-hop", "House", "Jazz", "Lo-fi", "Metal", "MPB", "Pop", "Reggae", "Rock", "Samba", "Sertanejo", "Techno", "Trance", "Trap", "Trilha sonora"})
            m.radio(utf8(name), project_.info.genre == i18n::tr(utf8(name)), [this, name] {
                project_.info.genre = i18n::tr(utf8(name));
                touched();
            });
        if (*genres != nullptr) m.show(*genres);
    }, "goright");
    words(25, 187, "Comentários");
    s.field({29, 196 - 66, 610, 573}, true, read(&ProjectInfo::comments), write(&ProjectInfo::comments));
    words(25, 786, "Link");
    s.field({29, 795 - 66, 610, 22}, false, read(&ProjectInfo::link), write(&ProjectInfo::link));
    const auto line = [&s](int y, std::function<juce::String()> text) { s.text({25, y - 66 - 9, 420, 18}, std::move(text)); };
    const auto swap = [](const char* text, std::initializer_list<int> values) {
        auto out = title(text);
        for (const int v : values) out = out.replaceSection(out.indexOfChar('#'), 1, juce::String(v));
        return out;
    };
    line(833, [this] {
        const auto at = juce::Time(project_.info.started);
        return project_.info.started == 0 ? title("Projeto de uma versão antiga, sem data de começo") : title("Este projeto começou em #").replace("#", at.formatted(i18n::current() == i18n::Lang::English ? "%m/%d/%Y %I:%M %p" : "%d/%m/%Y %H:%M"));
    });
    line(848, [this, swap] { return swap("Tempo de trabalho nele: # minutos.", {static_cast<int>(project_.info.minutes)}); });
    line(863, [this, swap] {
        int plugins = 0;
        for (const auto& insert : project_.inserts)
            for (const auto& slot : insert.slots) plugins += slot.id != 0 ? 1 : 0;
        return swap("Plugins: #, canais: #, canais do mixer: #", {plugins, static_cast<int>(project_.channels.size()), project_.strips});
    });
    line(878, [this, swap] {
        int notes = 0;
        std::set<int> tracks;
        for (const auto& p : project_.patterns) notes += static_cast<int>(p.notes.size());
        for (const auto& c : project_.clips) tracks.insert(c.track);
        return swap("Arranjos: #, pistas da playlist: #, clipes: #, notas: #", {static_cast<int>(project_.arrangements.size()), static_cast<int>(tracks.size()), static_cast<int>(project_.clips.size()), notes});
    });
    auto& reset = s.button({456, 838 - 66, 183, 37}, "Zerar o tempo de trabalho", [this] {
        project_.info.minutes = 0;
        touched();
    });
    reset.getProperties().set("arrow", "left");
}

// ---------------- diagnóstico e sobre ----------------

void MainComponent::fillDebugSettings(SettingsSheet& s) {
    s.start(0, 829);
    auto& e = s.field({30, 16, 609, 798}, true, [] { return logbook::lines().joinIntoString("\n"); }, [](const juce::String&) {});
    e.setReadOnly(true);
    e.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xffc7ced3));
    e.applyColourToAllText(juce::Colour(0xff20282d));
}

void MainComponent::fillAboutSettings(SettingsSheet& s) {
    struct Mark final : juce::Component {
        void paint(juce::Graphics& g) override {
            auto p = theme::zestMark();
            const auto place = [&](juce::Rectangle<float> r) { return juce::AffineTransform::scale(r.getWidth() / 364).translated(r.getCentre()); };
            g.setColour(juce::Colour(0x18101820));
            g.fillPath(p, place({310, 260, 520, 520}));
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xfffff08a), 120, 40, juce::Colour(0xffff9a2e), 160, 300, false));
            g.fillPath(p, place({22, 20, 236, 236}));
            g.setColour(juce::Colour(0xffd6dde1));
            g.setFont(theme::thin(35).withHeight(49));
            theme::drawText(g, "ZEST STUDIO", 276, 14, 370, 46, juce::Justification::centredLeft, false);
            g.setFont(theme::font(12.6f));
            theme::drawText(g, i18n::tr(utf8("Versão")) + " " JUCE_APPLICATION_VERSION_STRING, 278, 56, 340, 18, juce::Justification::centredLeft, false);
            g.setFont(theme::font(11.2f));
            theme::drawText(g, juce::SystemStats::getOperatingSystemName() + " - " + (juce::SystemStats::isOperatingSystem64Bit() ? "64 bits" : "32 bits"), 278, 73, 340, 18, juce::Justification::centredLeft, false);
        }
    };
    s.start(0, 829);
    auto& mark = s.own<Mark>();
    mark.setInterceptsMouseClicks(false, false);
    s.put(mark, {SettingsSheet::kShift, 0, SettingsSheet::kWidth, 828});
    const auto line = [&s](int y, const char* text) { s.text({26, y, 560, 18}, [text] { return title(text); }); };
    line(330, "Zest Studio é um programa livre, com a licença AGPL-3.0. Você pode usar, estudar, mudar e passar adiante.");
    line(350, "Feito com JUCE, Ableton Link, CLAP e as fontes Open Sans, Share, Barlow e Roboto Condensed.");
    line(370, "Nada do que você faz aqui é mandado para fora do seu computador.");
    s.button({30, 410, 160, 33}, "Abrir a página do projeto", [] { juce::URL("https://github.com/Battestin/zest-studio").launchInDefaultBrowser(); });
}
