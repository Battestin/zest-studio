// A barra de cima da janela principal: duas linhas de 41 pixels com menus, transporte, relógio,
// medidores, painel de dicas, botões das janelas, encaixe e pattern. Também os menus do botão direito.
#include "MainComponent.hpp"
#if JUCE_WINDOWS
#include <windows.h>
#include <psapi.h>
#endif

namespace {
juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }
constexpr int kRow = 41, kEdge = MainComponent::kFrame;
} // namespace

int topbar::memoryInUse() {
#if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS info{};
    info.cb = sizeof(info);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info))) return static_cast<int>(info.WorkingSetSize / (1024 * 1024));
#elif JUCE_LINUX
    // /proc informa em páginas: o segundo número é o que está de fato na memória
    const auto pages = juce::StringArray::fromTokens(juce::File("/proc/self/statm").loadFileAsString(), " ", {});
    if (pages.size() > 1) return static_cast<int>(pages[1].getLargeIntValue() * juce::SystemStats::getPageSize() / (1024 * 1024));
#endif
    return 0;
}

/** Aparência, ação e dica de cada peça. Chamado uma vez, na criação da janela. */
void MainComponent::buildToolbar() {
    const auto button = [this](ToolButton& b, const char* icon, const juce::String& tip, std::function<void()> click, std::function<void()> menu = {}) {
        b.getProperties().set("icon", icon);
        b.getProperties().set("key", "");
        b.setTooltip(i18n::tr(tip));
        if (click) b.onClick = std::move(click);
        b.onMenu = std::move(menu);
        b.setWantsKeyboardFocus(false); // o Espaço continua controlando o transporte
        b.setMouseClickGrabsKeyboardFocus(false);
        b.addMouseListener(this, false);
        addAndMakeVisible(b);
    };
    const auto pill = [](ToolButton& b, const char* part) { b.getProperties().set("pill", part); };
    const auto hot = [](ToolButton& b, const char* how) { b.getProperties().set("key", how); }; // acende já com o mouse em cima
    const auto flip = [this] { setMode(mode_ == Mode::Song ? Mode::Pattern : Mode::Song); };
    const auto reveal = [this] { (mode_ == Mode::Song ? playlistPanel_ : rackPanel_).open(); updateToolbar(); };
    button(patButton_, "pattern", utf8("Modo pattern ou música / Mostrar o channel rack ou a playlist (L)"), flip, reveal);
    button(songButton_, "playlist", utf8("Modo pattern ou música / Mostrar o channel rack ou a playlist (L)"), flip, reveal);
    button(playButton_, "play", utf8("Tocar (Espaço)"), [this] { if (playing_) pause(); else setPlaying(true); });
    button(stopButton_, "stop", utf8("Parar (Espaço)"), [this] { setPlaying(false); }, [this] { showStopMenu(); });
    button(recordButton_, "record", utf8("Gravar (automação, notas, áudio, clipes) (R)"), [this] { pressRecord(); }, [this] { showRecordMenu(); });
    pill(patButton_, "pat");
    pill(songButton_, "song");
    pill(playButton_, "play");
    playButton_.setTriggeredOnMouseDown(true); // a música sai no instante do aperto
    pill(stopButton_, "stop");
    pill(recordButton_, "record");
    patButton_.setToggleState(true, juce::dontSendNotification);

    button(typingButton_, "keyboard", "Teclado do computador como piano (Ctrl+T)", [this] { toggleTyping(); }, [this] { showTypingMenu(); });
    button(precountButton_, "precount", "Contagem antes de gravar (Ctrl+P)", [this] { countIn_ = !countIn_; updateTransportButtons(); }, [this] { showPrecountMenu(); });
    button(loopRecordButton_, "looprecord", "Gravar em volta", [this] { setLoopRecord(!loopRecord_); });
    button(metronomeButton_, "metronome", utf8("Metrônomo (Ctrl+M)"), [this] { toggleMetronome(); }, [this] { showMetronomeMenu(); });

    const auto enlarge = [this](FloatingPanel& panel) {
        return [this, &panel] {
            const bool was = panel.isVisible() && panel.isMaximised();
            panel.open();
            panel.setMaximised(!was);
            updateToolbar();
        };
    };
    button(browserButton_, "browser", "Browser / Seletor de plugins (Alt+F8)", [this] { setBrowserVisible(!browserVisible()); }, [this] { openPluginPicker(); });
    button(rackButton_, "rack", "Channel rack (F6)", [this] { rackPanel_.toggle(); });
    button(pianoButton_, "piano", "Piano roll / Maximizar o piano roll (F7)", [this] { pianoPanel_.toggle(); }, enlarge(pianoPanel_));
    button(playlistButton_, "playlist", "Playlist / Maximizar a playlist (F5)", [this] { playlistPanel_.toggle(); }, enlarge(playlistPanel_));
    button(mixerButton_, "mixer", "Mixer (F9)", [this] { mixerPanel_.toggle(); });
    button(followButton_, "follow", utf8("Rolagem automática"), [this] { setFollow(!follow_); }, [this] { showFollowMenu(); });
    button(oneClickButton_, "microphone", utf8("Gravar áudio com um clique"), [this] { showOneClickMenu(); });
    button(commandButton_, "command", "Buscar comando (Alt+F1)", [this] { openSearch(); });

    for (auto* b : {&browserButton_, &rackButton_, &pianoButton_, &playlistButton_, &mixerButton_, &commandButton_}) hot(*b, "hot");

    button(undoButton_, "undo", "Desfazer (Ctrl+Z)", [this] { undoOrRedo(false); });
    button(redoButton_, "redo", "Refazer (Ctrl+Y)", [this] { undoOrRedo(true); });
    button(saveButton_, "save", "Salvar (Ctrl+S)", [this] { saveProject(); });
    button(exportButton_, "export", utf8("Exportar áudio (Ctrl+R)"), [this] { showExportMenu(); });

    // pattern: ▸ abre as opções, + cria um novo; com o botão direito no +, já pede o nome
    button(patternMenuButton_, "options", utf8("Opções do pattern"), [this] { showPatternMenu(patternMenuButton_); });
    hot(patternMenuButton_, "hot");
    button(nextButton_, "plus", utf8("Novo pattern (acha o primeiro ou o próximo vazio)"), [this] { findEmptyPattern(false, false); }, [this] { findEmptyPattern(false, true); });
    hot(nextButton_, "hot");
    patternBox_.getProperties().set("light", true);
    patternBox_.setWantsKeyboardFocus(false);
    patternBox_.setTooltip(i18n::tr("Seletor de pattern") + "\t+/-");
    patternBox_.onChange = [this] {
        selectPattern(patternBox_.getSelectedId() - 1);
        if (isShowing()) grabKeyboardFocus(); // senão as teclas ficariam presas no seletor
    };
    patternBox_.onMenu = [this] { showPatternMenu(patternBox_); };
    patternBox_.onStep = [this](int delta) { selectPattern(juce::jlimit(0, static_cast<int>(project_.patterns.size()) - 1, project_.currentPattern + delta)); };
    addAndMakeVisible(patternBox_);

    // teclas de toque: valem para o próximo clique
    const std::pair<ToolButton*, int> keys[] = {{&shiftButton_, juce::ModifierKeys::shiftModifier}, {&ctrlButton_, juce::ModifierKeys::ctrlModifier},
                                                {&altButton_, juce::ModifierKeys::altModifier}};
    for (const auto& [b, flag] : keys) {
        b->getProperties().set("key", "");
        b->setTooltip(i18n::tr("Tecla " + b->getButtonText()));
        b->setWantsKeyboardFocus(false);
        b->setMouseClickGrabsKeyboardFocus(false);
        b->onClick = [b = b, flag = flag] {
            touchkeys::held() ^= flag;
            b->setToggleState((touchkeys::held() & flag) != 0, juce::dontSendNotification);
        };
        addAndMakeVisible(*b);
    }

    // encaixe geral
    for (const auto& choice : snap::kChoices) {
        if (choice.kind == snap::None) snapBox_.addSeparator();
        snapBox_.addItem(i18n::tr(utf8(choice.name)), static_cast<int>(choice.kind));
    }
    snapBox_.setWantsKeyboardFocus(false);
    snapBox_.setTooltip(i18n::tr(utf8("Encaixe principal / quantização / passo da edição")));
    snapBox_.setSelectedId(static_cast<int>(snap::main()), juce::dontSendNotification);
    snapBox_.onChange = [this] {
        snap::main() = static_cast<snap::Kind>(snapBox_.getSelectedId());
        prefs::set("encaixe", snapBox_.getSelectedId());
        pianoRoll_.repaint();
        playlist_.repaint();
        if (isShowing()) grabKeyboardFocus();
    };
    addAndMakeVisible(snapBox_);

    // tempo
    tempoSlider_.getProperties().set("tempo", true);
    tempoSlider_.setSliderStyle(juce::Slider::LinearBarVertical);
    tempoSlider_.setSliderSnapsToMousePosition(false);
    tempoSlider_.setScrollWheelEnabled(false);
    tempoSlider_.setRange(10, 522, 0.001);
    tempoSlider_.setNumDecimalPlacesToDisplay(3);
    tempoSlider_.setWantsKeyboardFocus(false);
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    tempoSlider_.setTooltip(i18n::tr(utf8("Tempo da música")));
    tempoSlider_.onMenu = [this] { showTempoMenu(); };
    // um arraste inteiro vale um passo só do desfazer
    tempoSlider_.onDragStart = [this] { tempoDragging_ = true; tempoSaved_ = false; };
    tempoSlider_.onDragEnd = [this] { tempoDragging_ = false; };
    tempoSlider_.onValueChange = [this] {
        if (!tempoDragging_ || !tempoSaved_) {
            checkpoint();
            tempoSaved_ = true;
        } else {
            touched();
        }
        project_.tempo = static_cast<float>(tempoSlider_.getValue());
        tempoChanged();
    };
    addAndMakeVisible(tempoSlider_);

    // painéis
    const auto panel = [this](topbar::Panel& p, const juce::String& tip, std::function<void()> click, std::function<void()> menu) {
        p.setTooltip(i18n::tr(tip));
        if (click) p.onClick = std::move(click);
        p.onMenu = std::move(menu);
        p.addMouseListener(this, false);
        addAndMakeVisible(p);
    };
    addAndMakeVisible(hintPanel_);
    panel(clock_, utf8("Posição da música"), [this] { prefs::toggle("relogio.minutos"); }, [this] { showClockMenu(); });
    panel(chord_, "Acorde detectado", {}, [this] { showChordMenu(); });
    panel(monitorView_, "Monitor (Master)", {}, [this] { showMonitorMenu(); });
    panel(peaks_, "Medidor de picos (Master)", [this] { openMixer(); }, {});
    panel(cpuPanel_, utf8("Uso do processador ao longo do tempo"), {}, [this] { showCpuMenu(); });
    panel(statusPanel_, utf8("Placa de som e aparelhos ligados"), [this] { showAudioSettings(); }, {});
    monitorView_.setMode(prefs::flag("monitor.barras") ? topbar::Monitor::Bars : topbar::Monitor::Wave);
    monitorView_.longView = prefs::flag("monitor.longo");

    // controles gerais: ficam guardados em VER › Barras
    for (auto* s : {&masterVolume_, &masterPitch_, &masterSwing_}) {
        s->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s->setWantsKeyboardFocus(false);
        s->setScrollWheelEnabled(false);
        s->onDragStart = [this] { checkpoint(); };
        s->addMouseListener(this, true);
        addAndMakeVisible(s);
    }

    // a janela não tem a barra do sistema: os três botões ficam aqui
    const auto window = [this] { return dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent()); };
    button(minButton_, "windowmin", "Minimizar", [window] { if (auto* w = window()) w->setMinimised(true); });
    button(maxButton_, "maximise", "Maximizar ou restaurar (Alt+Enter)", [window] { if (auto* w = window()) w->setFullScreen(!w->isFullScreen()); });
    button(closeButton_, "close", "Fechar", [this] {
        if (auto* w = dynamic_cast<juce::DocumentWindow*>(getTopLevelComponent())) w->closeButtonPressed();
    }, [this, window] {
        const auto* w = window();
        const bool full = w != nullptr && w->isFullScreen();
        MenuBuilder m;
        m.item("Parar", [this] { setPlaying(false); }, playing_)
            .line()
            .item("Restaurar", [this] { maxButton_.onClick(); }, full)
            .item("Minimizar", [this] { minButton_.onClick(); })
            .item("Maximizar", [this] { maxButton_.onClick(); }, !full)
            .line()
            .item("Sair", [this] { closeButton_.onClick(); });
        m.show(&closeButton_);
    });
    hot(minButton_, "blue");
    hot(maxButton_, "blue");
    hot(closeButton_, "red");

    menuBar_.setModel(this);
    menuBar_.setWantsKeyboardFocus(false);
    addAndMakeVisible(menuBar_);
}

/** Coloca as peças em duas linhas, da esquerda para a direita. O que não cabe na janela some, do fim para o começo. */
void MainComponent::layoutToolbar() {
    seams_.clear();
    const bool hidden = prefs::flag("barra.escondida");
    const int limit = getWidth() - kEdge;
    int menuWidth = 5;
    const auto names = getMenuBarNames();
    for (int i = 0; i < names.size(); ++i) menuWidth += getLookAndFeel().getMenuBarItemWidth(menuBar_, i, names[i]);
    menuWidth = juce::jmax(293, menuWidth);

    int x = 0, y = 0, end = 0;
    const auto row = [&](int index) {
        x = kEdge + 18;
        y = kEdge + index * kRow;
        end = limit - (index == 0 ? 72 : 4);
    };
    // `top` conta do começo da linha; o que passar do fim fica escondido
    const auto put = [&](juce::Component& c, int width, int height, int gap = 3) {
        const bool fits = x + width <= end && !hidden;
        c.setVisible(fits);
        if (fits) c.setBounds(x, y + 4 + (33 - height) / 2, width, height);
        if (fits) x += width + gap;
        else x = end + 1; // nada depois dela pode pular na frente
    };
    const auto seam = [&](int before = 3) {
        if (x > end || hidden) return;
        x += before;
        seams_.push_back({x, y, 1, kRow});
        x += 4;
    };
    const auto skip = [&](juce::Component& c) { c.setVisible(false); };

    const bool swapped = prefs::flag("barra.dicaEmCima");
    for (int line = 0; line < 2; ++line) {
        row(line);
        const bool menuRow = (line == 0) != swapped;
        if (menuRow) { // os menus nunca somem
            menuPanel_ = {x, y + 4, menuWidth, 33};
            menuBar_.setBounds(menuPanel_.reduced(1));
        } else {
            hintPanel_.setVisible(prefs::flag("barra.dica", true) && !hidden);
            hintPanel_.setBounds(x, y + 4, menuWidth, 33);
        }
        x += menuWidth;
        seam();
        if (line == 0) {
            const int pill = x;
            put(patButton_, 33, 17, 0);
            const bool fits = patButton_.isVisible();
            if (fits) patButton_.setTopLeftPosition(pill, y + 4);
            songButton_.setVisible(fits);
            songButton_.setBounds(pill, y + 21, 33, 17);
            if (fits) x = pill + 33;
            put(playButton_, 32, 34, 0);
            put(stopButton_, 34, 34, 3);
            put(recordButton_, 27, 27, 3);
            put(tempoSlider_, 55, 25, 0);
            seam(5);
            put(clock_, 129, 33, 0);
            seam();
            for (auto* b : {&typingButton_, &precountButton_, &loopRecordButton_, &metronomeButton_}) put(*b, 30, 33);
            if (prefs::flag("barra.acorde", true)) put(chord_, 89, 33, 0);
            else skip(chord_);
            seam();
            if (prefs::flag("barra.medidores", true)) {
                put(monitorView_, 86, 33, 2);
                put(peaks_, 77, 33, 0);
                seam();
                put(cpuPanel_, 149, 33, 0);
                seam();
            } else {
                for (juce::Component* c : {static_cast<juce::Component*>(&monitorView_), static_cast<juce::Component*>(&peaks_), static_cast<juce::Component*>(&cpuPanel_)}) skip(*c);
            }
            for (auto* s : {&masterVolume_, &masterPitch_, &masterSwing_})
                if (prefs::flag("barra.gerais")) put(*s, 30, 30, 4);
                else skip(*s);
        } else {
            for (auto* b : {&browserButton_, &rackButton_, &pianoButton_, &playlistButton_, &mixerButton_, &followButton_, &oneClickButton_}) put(*b, 30, 33);
            x += 20; // o ímã é desenhado aqui
            put(snapBox_, 63, 23, 9);
            magnet_ = snapBox_.isVisible() ? juce::Rectangle<int>(snapBox_.getX() - 16, snapBox_.getY() + 7, 12, 13) : juce::Rectangle<int>();
            put(patternMenuButton_, 17, 27, 0);
            put(patternBox_, 103, 27, 0);
            put(nextButton_, 17, 27, 0);
            seam();
            if (prefs::flag("barra.teclas", true)) {
                for (auto* b : {&shiftButton_, &ctrlButton_, &altButton_}) put(*b, 30, 33);
            } else {
                for (auto* b : {&shiftButton_, &ctrlButton_, &altButton_}) skip(*b);
            }
            put(commandButton_, 30, 33, 0);
            seam();
            put(statusPanel_, 165, 33, 0);
            seam();
            for (auto* b : {&undoButton_, &redoButton_, &saveButton_, &exportButton_})
                if (prefs::flag("barra.arquivo")) put(*b, 30, 33);
                else skip(*b);
        }
    }
    int right = getWidth() - 12;
    for (auto* b : {&closeButton_, &maxButton_, &minButton_}) {
        b->setBounds(right - 19, kEdge + 11, 19, 19);
        right -= 20;
    }
    toolbarHeight_ = hidden ? kEdge + kRow + 1 : kEdge + 2 * kRow;
}

void MainComponent::paintToolbar(juce::Graphics& g) {
    const juce::Colour face(0xff596267), seam(0xff424b50), edge(0xff3c454a);
    const int w = getWidth();
    g.setColour(face);
    g.fillRect(getLocalBounds());
    g.setColour(edge);
    g.drawRect(getLocalBounds());
    g.setColour(juce::Colour(0xff60696e));
    g.fillRect(1, 1, w - 2, 1);
    g.setColour(seam);
    g.drawRect(kEdge - 1, kEdge, w - 2 * kEdge + 1, toolbarHeight_ - kEdge);
    if (toolbarHeight_ > kEdge + kRow + 2) g.fillRect(kEdge, kEdge + kRow, w - 2 * kEdge, 1);
    if (prefs::flag("barra.divisorias", true))
        for (const auto& s : seams_) g.fillRect(s);
    for (int y = kEdge + 6; y < toolbarHeight_ - 8; y += kRow) topbar::drawGrip(g, kEdge + 4, y);
    g.setColour(juce::Colour(0xff5f7374));
    g.fillRect(menuPanel_);
    g.setColour(juce::Colour(0xff415556));
    g.drawRect(menuPanel_);
    if (!magnet_.isEmpty()) theme::drawBarIcon(g, "magnet", magnet_.getTopLeft().toFloat(), juce::Colour(0xff373f44));
    // a moldura em volta da área de trabalho
    g.setColour(juce::Colour(0xff4c555a));
    g.drawRect(kEdge - 1, toolbarHeight_, w - 2 * kEdge + 2, getHeight() - toolbarHeight_ - kEdge + 1);
}

/** O arraste numa parte vazia da barra leva a janela junto; dois cliques maximizam. */
void MainComponent::mouseDown(const juce::MouseEvent& e) {
    releaseTyping();
    draggingWindow_ = e.eventComponent == this && e.y < toolbarHeight_ && !e.mods.isPopupMenu();
    if (e.eventComponent == this && e.y < toolbarHeight_ && e.mods.isPopupMenu()) {
        MenuBuilder m;
        fillToolbarMenu(m);
        m.show();
        return;
    }
    if (auto* window = dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent()); draggingWindow_ && window != nullptr && !window->isFullScreen())
        windowDragger_.startDraggingComponent(window, e.getEventRelativeTo(window));
}
void MainComponent::mouseDrag(const juce::MouseEvent& e) {
    auto* window = dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent());
    if (draggingWindow_ && e.eventComponent == this && window != nullptr && !window->isFullScreen())
        windowDragger_.dragComponent(window, e.getEventRelativeTo(window), nullptr);
}
void MainComponent::mouseUp(const juce::MouseEvent&) {
    draggingWindow_ = false;
    if (touchkeys::held() != 0) { // Shift, Ctrl e Alt da barra valem para um clique só
        juce::MessageManager::callAsync([safe = self_] {
            if (safe == nullptr) return;
            if (safe->shiftButton_.isMouseOver() || safe->ctrlButton_.isMouseOver() || safe->altButton_.isMouseOver()) return;
            touchkeys::held() = 0;
            for (auto* b : {&safe->shiftButton_, &safe->ctrlButton_, &safe->altButton_}) b->setToggleState(false, juce::dontSendNotification);
        });
    }
}
void MainComponent::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.eventComponent == this && e.y < toolbarHeight_) maxButton_.onClick();
}

/** Os botões que ligam e desligam ficam acesos; os das janelas, não, estejam elas abertas ou fechadas. */
void MainComponent::updateToolbar() {
    followButton_.setToggleState(follow_, juce::dontSendNotification);
    // Shift, Ctrl e Alt acendem com a tecla de verdade também
    const auto held = juce::ModifierKeys::getCurrentModifiers().getRawFlags() | touchkeys::held();
    for (const auto& [button, flag] : {std::pair<juce::Button*, int>{&shiftButton_, juce::ModifierKeys::shiftModifier}, {&ctrlButton_, juce::ModifierKeys::ctrlModifier},
                                       {&altButton_, juce::ModifierKeys::altModifier}})
        button->setToggleState((held & flag) != 0, juce::dontSendNotification);
}

/** Relógio, acorde, medidores e estado dos aparelhos. Roda no relógio da tela. */
void MainComponent::refreshPanels(float step) {
    step = juce::jmax(0.0f, step);
    if (prefs::flag("relogio.minutos")) {
        const double seconds = project_.secondsAt(step, mode_);
        clock_.show(juce::String(static_cast<int>(seconds / 60)) + ":" + juce::String(static_cast<int>(seconds) % 60).paddedLeft('0', 2),
                    ":" + juce::String(static_cast<int>(seconds * 100) % 100).paddedLeft('0', 2), "M:S:C");
    } else {
        const auto place = project_.placeAt(step, mode_);
        const bool beats = prefs::flag("relogio.tempos");
        const int beat = juce::jmax(1, project_.meter.beatSteps());
        const auto tick = static_cast<int>((place.step - std::floor(place.step)) * 24.0f);
        const int whole = static_cast<int>(place.step);
        const int middle = beats ? whole / beat + 1 : whole + 1, fine = beats ? (whole % beat) * 24 + tick : tick;
        clock_.show(juce::String(place.bar + 1 - (mode_ == Mode::Song ? project_.barsBefore() : 0)) + ":" + juce::String(middle).paddedLeft('0', 2),
                    ":" + juce::String(fine).paddedLeft('0', 2), beats ? "B:B:T" : "B:S:T");
    }

    // o acorde das teclas apertadas; sem teclas, o das notas que o canal escolhido está tocando
    std::vector<zest::Note> sounding;
    for (const auto& [id, held] : held_)
        for (const auto& s : held.sounding) sounding.push_back({0, 1, 0, s.key, 1});
    if (sounding.empty() && playing_ && mode_ == Mode::Pattern)
        for (const auto& n : project_.pattern().notes)
            if (n.channel == project_.currentChannel && n.start <= step && n.start + n.length > step) sounding.push_back(n);
    edit::Selection all;
    for (size_t i = 0; i < sounding.size(); ++i) all.push_back(i);
    // depois de soltar as teclas, o nome fica o tempo escolhido com o botão direito (-1: para sempre)
    const auto now = juce::Time::getMillisecondCounter();
    if (sounding.size() > 1) {
        chord_.show(i18n::tr(edit::chordName(sounding, all)));
        chordAt_ = now;
    } else if (const int keep = prefs::number("acorde.espera", 0); keep >= 0 && now - chordAt_ > static_cast<juce::uint32>(keep) * 1000) {
        chord_.show({});
    }

    monitorView_.tick();
    peaks_.tick(feed_);
    const int every = juce::jlimit(1, 30, prefs::number("cpu.ritmo", 6));
    if (++panelTick_ % every == 0) {
        int voices = 0;
        {
            const juce::ScopedLock lock(engineLock_);
            if (engine_) voices = engine_->activeVoices();
        }
        cpuPanel_.tick(static_cast<float>(deviceManager.getCpuUsage()), voices);
    }
    if (panelTick_ % 15 == 1) {
        auto* device = deviceManager.getCurrentAudioDevice();
        juce::String first, second;
        if (device == nullptr) {
            first = i18n::tr(utf8("Sem áudio"));
            second = i18n::tr(utf8("Clique para escolher a placa"));
        } else {
            const double rate = device->getCurrentSampleRate();
            first = device->getTypeName() + utf8(" · ") + juce::String(rate / 1000.0, 1) + " kHz " + utf8("· ")
                    + juce::String(device->getCurrentBufferSizeSamples() * 1000.0 / rate, 1) + " ms";
            second = midiNames_.isEmpty() ? i18n::tr(utf8("Nenhum teclado MIDI")) : "MIDI: " + midiNames_[midiNames_.size() - 1];
            if (link_.enabled()) second = "Link: " + juce::String(link_.peers());
        }
        statusPanel_.show(first, second);
    }
}

/** Mensagem recente; senão, o nome e o atalho do que está sob o mouse. */
void MainComponent::updateHint() {
    using Hint = topbar::HintPanel;
    if (juce::Time::getMillisecondCounter() - midiSeen_ > 120) hintPanel_.blink({});
    const auto project = (currentFile_ == juce::File() ? i18n::tr(utf8("(projeto novo)")) : currentFile_.getFileNameWithoutExtension())
                         + (hasUnsavedChanges() ? " *" : "");
    if (juce::Time::getMillisecondCounter() < messageUntil_) {
        hintPanel_.show(project, i18n::tr(message_), {}, Hint::None);
        return;
    }
    if (juce::Time::getMillisecondCounter() < noteHintUntil_) {
        hintPanel_.show(project, noteHint_, {}, Hint::None);
        return;
    }
    juce::String text, shortcut;
    bool menu = false, record = false; // o que o botão direito abre e o que dá para gravar como automação
    if (theme::menuHint().live()) { // um item de menu aceso também se explica aqui
        text = theme::menuHint().text;
        shortcut = theme::menuHint().shortcut;
    } else {
        for (auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(); c != nullptr; c = c->getParentComponent()) {
            if (auto* tool = dynamic_cast<ToolButton*>(c)) menu = menu || tool->onMenu != nullptr;
            if (auto* panel = dynamic_cast<topbar::Panel*>(c)) menu = menu || panel->onMenu != nullptr;
            auto* client = dynamic_cast<juce::TooltipClient*>(c);
            const auto tip = client != nullptr ? client->getTooltip() : juce::String(); // antes do "menu", que pode depender do lugar
            menu = menu || static_cast<bool>(c->getProperties()["menu"]);
            record = record || c->getProperties().contains("midi");
            if (tip.isEmpty()) continue;
            std::tie(text, shortcut) = topbar::splitShortcut(tip);
            if (auto* fine = dynamic_cast<FineSlider*>(c); fine != nullptr && fine->hint) break; // já veio com o valor
            if (auto* slider = dynamic_cast<juce::Slider*>(c)) {
                // os controles gerais já escrevem o próprio nome junto do valor
                const bool named = slider == &masterVolume_ || slider == &masterPitch_ || slider == &masterSwing_;
                if (slider == &tempoSlider_) text << ": " << juce::String(tempoSlider_.getValue(), 3);
                else if (!named) text << ": " << slider->getTextFromValue(slider->getValue());
                else text << ": " << slider->getTextFromValue(slider->getValue()).fromFirstOccurrenceOf(" ", false, false);
            }
            break;
        }
    }
    hintPanel_.show(project, i18n::tr(text), i18n::tr(shortcut), record ? Hint::Record : menu ? Hint::Menu : Hint::None);
}

void MainComponent::setFollow(bool on) {
    follow_ = on;
    prefs::set("seguir", on);
    applyFollow();
    updateToolbar();
}
/** A grade que toca segue a música: de tela em tela ou, com a rolagem contínua, o tempo todo. */
void MainComponent::applyFollow() { pianoRoll_.follow = playlist_.follow = !follow_ ? 0 : prefs::flag("seguir.continuo") ? 2 : 1; }

/** Backspace: solta o encaixe geral; de novo, volta para o de antes. */
void MainComponent::flipSnap() {
    const auto now = snap::main();
    if (now != snap::None) prefs::set("encaixe.antes", static_cast<int>(now));
    snapBox_.setSelectedId(now != snap::None ? static_cast<int>(snap::None) : prefs::number("encaixe.antes", snap::Line), juce::sendNotificationSync);
}

// ---------------- menus do botão direito ----------------

void MainComponent::showChordMenu() {
    MenuBuilder m;
    const int keep = prefs::number("acorde.espera", 0);
    m.header("Por quanto tempo o acorde fica");
    for (const auto& [name, seconds] : {std::pair<const char*, int>{"Nada", 0}, {"1 segundo", 1}, {"3 segundos", 3}, {"5 segundos", 5}, {"Para sempre", -1}})
        m.radio(name, keep == seconds, [seconds = seconds] { prefs::set("acorde.espera", seconds); });
    m.show(&chord_);
}

void MainComponent::showFollowMenu() {
    MenuBuilder m;
    m.tick(utf8("Rolagem contínua"), prefs::flag("seguir.continuo"), [this] {
        prefs::toggle("seguir.continuo");
        applyFollow();
    });
    m.show(&followButton_);
}

void MainComponent::showStopMenu() {
    MenuBuilder m;
    m.tick("Lembrar onde a música estava", keepSeek_, [this] {
        keepSeek_ = !keepSeek_;
        prefs::set("lembrarPosicao", keepSeek_);
    });
    m.show(&stopButton_);
}

void MainComponent::showRecordMenu() {
    MenuBuilder m;
    m.header(utf8("O que gravar"))
        .tick(utf8("Automação"), recordKinds_ & kRecordAutomation, [this] { setRecordKind(kRecordAutomation); })
        .tick("Notas", recordKinds_ & kRecordNotes, [this] { setRecordKind(kRecordNotes); })
        .tick(utf8("Áudio"), recordKinds_ & kRecordAudio, [this] { setRecordKind(kRecordAudio); })
        .tick("Clipes", recordKinds_ & kRecordClips, [this] { setRecordKind(kRecordClips); })
        .header(utf8("Opções"))
        .tick(utf8("Gravar já começa a tocar"), prefs::flag("gravar.toca"), [] { prefs::toggle("gravar.toca"); })
        .tick(utf8("Desarmar ao parar"), prefs::flag("gravar.desarma"), [] { prefs::toggle("gravar.desarma"); })
        .tick(utf8("Gravar só no trecho marcado"), punch_, [this] {
            punch_ = !punch_;
            if (punch_ && project_.loopEnd - project_.loopStart < 1)
                report(juce::Result::ok(), utf8("Marque o trecho arrastando na régua da Playlist."));
        })
        .tick(utf8("Ouvir a entrada (use fones)"), monitoring(), [this] { setMonitoring(!monitoring()); })
        .column()
        .header(utf8("Quantizar ao gravar"))
        .tick(utf8("Começo das notas"), prefs::flag("gravar.comeco"), [] { prefs::toggle("gravar.comeco"); })
        .tick(utf8("Fim das notas"), prefs::flag("gravar.fim"), [] { prefs::toggle("gravar.fim"); })
        .tick(utf8("Manter a duração"), prefs::flag("gravar.duracao", true), [] { prefs::toggle("gravar.duracao", true); })
        .line()
        .tick(utf8("Gravar no step sequencer"), prefs::flag("gravar.passos"), [] { prefs::toggle("gravar.passos"); });
    m.show(&recordButton_);
}

void MainComponent::showTypingMenu() {
    MenuBuilder m;
    const char* const notes[12] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
    m.header("Nota da tecla Z");
    for (int i = 0; i < 12; ++i)
        m.radio(utf8(notes[i]), typingRoot_ == i, [this, i] { typingRoot_ = i; prefs::set("teclado.nota", i); });
    m.header("Oitava");
    for (int octave = 2; octave <= 6; ++octave)
        m.radio(juce::String(octave), typingOctave_ == octave, [this, octave] { typingOctave_ = octave; prefs::set("teclado.oitava", octave); });
    m.header(utf8("Opções")).item(utf8("Voltar ao padrão"), [this] {
        typingRoot_ = 0;
        typingOctave_ = 4;
        prefs::set("teclado.nota", 0);
        prefs::set("teclado.oitava", 4);
    });
    m.column().header(utf8("Disposição"));
    for (int i = 0; i < static_cast<int>(std::size(typing::kLayouts)); ++i)
        m.radio(utf8(typing::kLayouts[static_cast<size_t>(i)].name), typingLayout_ == i, [this, i] { typingLayout_ = i; prefs::set("teclado.disposicao", i); });
    m.show(&typingButton_);
}

void MainComponent::showPrecountMenu() {
    MenuBuilder m;
    m.radio("1 compasso", !prefs::flag("contagem.dois"), [] { prefs::set("contagem.dois", false); })
        .radio("2 compassos", prefs::flag("contagem.dois"), [] { prefs::set("contagem.dois", true); });
    m.show(&precountButton_);
}

void MainComponent::showMetronomeMenu() {
    MenuBuilder m;
    for (const auto& [name, sound] : {std::pair<const char*, int>{"Chimbal", 3}, {"Tique", 1}, {"Bip", 0}, {"Cowbell", 4}, {"Pulso", 2}})
        m.radio(name, project_.clickSound == sound, [this, sound = sound] { setClickSound(sound, project_.clickVolume); });
    m.header("Volume");
    for (const int percent : {25, 50, 75, 100})
        m.radio(juce::String(percent) + "%", juce::roundToInt(project_.clickVolume * 100) == percent,
                [this, percent] { setClickSound(project_.clickSound, static_cast<float>(percent) / 100.0f); });
    m.show(&metronomeButton_);
}

/** O começo é o mesmo dos outros controles; a segunda coluna é só do tempo. */
void MainComponent::showTempoMenu() {
    MenuBuilder m;
    fillKnobMenu(m, tempoSlider_);
    m.column().item("Marcar o tempo batendo", "Ctrl+F5", [this] { openTempoTapper(); }).line();
    for (int bpm = 80; bpm <= 160; bpm += 10)
        m.radio(juce::String(bpm) + " BPM", juce::roundToInt(project_.tempo * 1000) == bpm * 1000,
                [this, bpm] { tempoSlider_.setValue(bpm, juce::sendNotificationSync); });
    m.line()
        .item("Metade da velocidade", [this] { tempoSlider_.setValue(tempoSlider_.getValue() / 2, juce::sendNotificationSync); })
        .item("Dobro da velocidade", [this] { tempoSlider_.setValue(tempoSlider_.getValue() * 2, juce::sendNotificationSync); });
    m.show(&tempoSlider_);
}

void MainComponent::showClockMenu() {
    MenuBuilder m;
    const bool minutes = prefs::flag("relogio.minutos"), beats = prefs::flag("relogio.tempos");
    m.header("Modo")
        .radio(beats ? "Compasso:Tempo:Tique" : "Compasso:Passo:Tique", !minutes, [] { prefs::set("relogio.minutos", false); })
        .radio(utf8("Minuto:Segundo:Centésimo"), minutes, [] { prefs::set("relogio.minutos", true); })
        .header("Unidade do meio")
        .radio("Passo", !beats, [] { prefs::set("relogio.tempos", false); })
        .radio("Batida", beats, [] { prefs::set("relogio.tempos", true); });
    m.show(&clock_);
}

void MainComponent::showMonitorMenu() {
    MenuBuilder m;
    const bool bars = monitorView_.mode() == topbar::Monitor::Bars;
    const auto choose = [this](topbar::Monitor::Mode mode) {
        monitorView_.setMode(mode);
        prefs::set("monitor.barras", mode == topbar::Monitor::Bars);
    };
    m.header("Modo")
        .radio(utf8("Osciloscópio"), !bars, [choose] { choose(topbar::Monitor::Wave); })
        .radio("Espectro", bars, [choose] { choose(topbar::Monitor::Bars); })
        .header(utf8("Opções"))
        .tick("Trecho longo", monitorView_.longView, [this] {
            monitorView_.longView = !monitorView_.longView;
            prefs::set("monitor.longo", monitorView_.longView);
        })
        .line()
        .item(utf8("Abrir o analisador de som"), [this] { openAnalyzer(); });
    m.show(&monitorView_);
}

void MainComponent::showCpuMenu() {
    MenuBuilder m;
    const int rate = prefs::number("cpu.ritmo", 6);
    m.header(utf8("Atualização"));
    for (const auto& [label, ticks] : {std::pair<const char*, int>{"Lenta", 15}, {"Média", 6}, {"Rápida", 2}})
        m.radio(utf8(label), rate == ticks, [ticks = ticks] { prefs::set("cpu.ritmo", ticks); });
    m.line().item(utf8("Desempenho dos plugins"), [this] { openPluginMonitor(); });
    m.show(&cpuPanel_);
}

/** Gravar com um clique: prepara o modo, a entrada e já começa. */
void MainComponent::showOneClickMenu() {
    MenuBuilder m;
    fillOneClickMenu(m);
    m.show(&oneClickButton_);
}
void MainComponent::fillOneClickMenu(MenuBuilder& m) {
    m.header(utf8("Quero gravar áudio…"))
        .lead(utf8("No editor de áudio"), "", [this] { recordNow(OneClick::Editor); })
        .item(utf8("Na playlist, como clipe de áudio"), [this] { recordNow(OneClick::Playlist); })
        .header(utf8("Quero gravar notas…"))
        .item("No pattern, com o teclado", [this] { recordNow(OneClick::Notes); })
        .line()
        .item(utf8("Escolher o microfone…"), [this] { addMicrophone(); });
}

/** VER › Barras. */
void MainComponent::fillToolbarMenu(MenuBuilder& m) {
    const auto option = [this, &m](const char* text, const char* key, bool fallback) {
        m.tick(utf8(text), prefs::flag(key, fallback), [this, key, fallback] {
            prefs::toggle(key, fallback);
            resized();
        });
    };
    m.header("Barras");
    option("Linhas de separação", "barra.divisorias", true);
    option("Volume, pitch e swing gerais", "barra.gerais", false);
    option("Desfazer, salvar e exportar", "barra.arquivo", false);
    option("Monitor, medidor e CPU", "barra.medidores", true);
    option("Teclas Shift, Ctrl e Alt", "barra.teclas", true);
    option("Mostrar os acordes detectados", "barra.acorde", true);
    m.line();
    option("Barra de dicas", "barra.dica", true);
    m.tick("Esconder", "Ctrl+F11", prefs::flag("barra.escondida"), [this] { toggleToolbar(); });
    m.column().header("Prontas");
    struct Preset {
        const char* name;
        bool above, knobs, file, meters, keys, chord;
    };
    for (const auto& p : {Preset{"Compacta", false, false, false, false, false, false}, Preset{"Padrão (dica em cima do menu)", true, false, false, true, true, true},
                          Preset{"Padrão", false, false, false, true, true, true}, Preset{"Completa", false, true, true, true, true, true}}) {
        const bool now = prefs::flag("barra.dicaEmCima") == p.above && prefs::flag("barra.gerais") == p.knobs && prefs::flag("barra.arquivo") == p.file
                         && prefs::flag("barra.medidores", true) == p.meters && prefs::flag("barra.teclas", true) == p.keys && prefs::flag("barra.acorde", true) == p.chord;
        m.tick(utf8(p.name), now, [this, p] {
            prefs::set("barra.dicaEmCima", p.above);
            prefs::set("barra.gerais", p.knobs);
            prefs::set("barra.arquivo", p.file);
            prefs::set("barra.medidores", p.meters);
            prefs::set("barra.teclas", p.keys);
            prefs::set("barra.acorde", p.chord);
            prefs::set("barra.dica", true);
            prefs::set("barra.escondida", false);
            resized();
        });
    }
}
void MainComponent::toggleToolbar() {
    prefs::toggle("barra.escondida");
    resized();
}
