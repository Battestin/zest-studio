// As janelas que os menus abrem: seletores, marcador de tempo, monitor de plugins, tutoriais; e a
// disposição das janelas internas e o fundo da área de trabalho.
#include "Ask.hpp"
#include "Catalog.hpp"
#include "MainComponent.hpp"
#include "Monitor.hpp"
#include "Tapper.hpp"
#include "Tutorial.hpp"

using theme::utf8;

// ---------------- seletores ----------------

namespace {
/** Miniatura de um instrumento ou efeito: um desenho simples, que varia com o número dele. */
void drawFace(juce::Graphics& g, juce::Rectangle<float> r, int seed, bool instrument, juce::Colour tint) {
    juce::Random dice(seed * 7919 + (instrument ? 17 : 0));
    g.setColour(tint.withAlpha(0.16f));
    g.fillRoundedRectangle(r, 1.5f);
    auto top = r.removeFromTop(r.getHeight() * (instrument ? 0.55f : 1.0f)).reduced(2);
    g.setColour(tint);
    if (seed % 3 == 0) { // uma onda
        juce::Path wave;
        for (int i = 0; i <= 24; ++i) {
            const float x = top.getX() + top.getWidth() * static_cast<float>(i) / 24.0f;
            const float y = top.getCentreY() - std::sin(static_cast<float>(i) * (0.5f + dice.nextFloat() * 0.05f)) * top.getHeight() * 0.4f * (1 - static_cast<float>(i) / 30.0f);
            if (i == 0) wave.startNewSubPath(x, y);
            else wave.lineTo(x, y);
        }
        g.strokePath(wave, juce::PathStrokeType(1.4f));
    } else if (seed % 3 == 1) { // botões
        const int n = 3 + seed % 3;
        const float size = juce::jmin(top.getHeight() * 0.8f, top.getWidth() / static_cast<float>(n + 1));
        for (int i = 0; i < n; ++i) {
            const juce::Rectangle<float> k(top.getX() + (static_cast<float>(i) + 0.5f) * top.getWidth() / static_cast<float>(n) - size * 0.5f, top.getCentreY() - size * 0.5f, size, size);
            g.drawEllipse(k.reduced(1), 1.3f);
            const float a = -2.2f + dice.nextFloat() * 4.4f;
            g.drawLine(k.getCentreX(), k.getCentreY(), k.getCentreX() + std::sin(a) * size * 0.4f, k.getCentreY() - std::cos(a) * size * 0.4f, 1.3f);
        }
    } else { // barras
        for (int i = 0; i < 9; ++i) {
            const float h = top.getHeight() * (0.25f + dice.nextFloat() * 0.75f), w = top.getWidth() / 9;
            g.fillRect(top.getX() + static_cast<float>(i) * w + 1, top.getBottom() - h, w - 2, h);
        }
    }
    if (!instrument) return;
    r = r.reduced(2, 1); // as teclas
    g.setColour(juce::Colour(0xffd9dfe3));
    g.fillRect(r);
    g.setColour(juce::Colour(0xff2a3237));
    for (int i = 0; i < 14; ++i) {
        const float x = r.getX() + r.getWidth() * static_cast<float>(i) / 14.0f;
        g.fillRect(x, r.getY(), 0.8f, r.getHeight());
        if (i % 7 != 2 && i % 7 != 6) g.fillRect(x + r.getWidth() / 14.0f - 1.6f, r.getY(), 3.2f, r.getHeight() * 0.6f);
    }
}
} // namespace

void MainComponent::openPluginPicker() {
    Picker::Side left{"Geradores", {}, {}}, right{"Efeitos", {}, {}};
    int seed = 0;
    for (const auto& group : catalog::instruments()) {
        left.groups.add(utf8(group.name));
        for (const auto type : group.types) {
            const auto tint = juce::Colour(kChannelColours[++seed % 8]).withMultipliedSaturation(0.7f);
            left.items.push_back({instrumentName(type), utf8(group.name), [this, type] { addSource({catalog::Source::Builtin, type, -1}); },
                                  [seed, tint](juce::Graphics& g, juce::Rectangle<float> r) { drawFace(g, r, seed, true, tint); }, {96, 54}, false});
        }
    }
    const auto plugins = plugins_.instrumentNames();
    if (!plugins.isEmpty()) left.groups.add("Plugins instalados");
    for (int i = 0; i < plugins.size(); ++i)
        left.items.push_back({plugins[i], "Plugins instalados", [this, i] { addSource({catalog::Source::Plugin, zest::Instrument::External, i}); },
                              [i](juce::Graphics& g, juce::Rectangle<float> r) { drawFace(g, r, i + 40, true, theme::muted); }, {96, 54}, false});
    seed = 0;
    for (const auto& group : catalog::effects()) {
        right.groups.add(utf8(group.name));
        for (const auto type : group.types) {
            const auto tint = juce::Colour(kChannelColours[++seed % 8]).withMultipliedSaturation(0.7f);
            right.items.push_back({utf8(zest::effectInfo(type).name), utf8(group.name), [this, type] { addEffect(type); },
                                   [seed, tint](juce::Graphics& g, juce::Rectangle<float> r) { drawFace(g, r, seed, false, tint); }, {92, 46}, false});
        }
    }
    const auto effects = plugins_.names();
    if (!effects.isEmpty()) right.groups.add("Plugins instalados");
    for (int i = 0; i < effects.size(); ++i)
        right.items.push_back({effects[i], "Plugins instalados", [this, i] {
                                   mixerPanel_.open();
                                   mixer_.addSlot(plugins_.slotFor(i));
                               },
                               [i](juce::Graphics& g, juce::Rectangle<float> r) { drawFace(g, r, i + 40, false, theme::muted); }, {92, 46}, false});
    picker_.open(std::move(left), std::move(right));
}

void MainComponent::openProjectPicker() {
    Picker::Side left{"Patterns", {}, {"Patterns"}}, right{"Canais", {}, {"Canais"}};
    for (int i = 0; i < patternCount(); ++i) {
        const auto notes = project_.patterns[static_cast<size_t>(i)].notes;
        const float length = project_.lengthOf(project_.patterns[static_cast<size_t>(i)]);
        left.items.push_back({project_.patterns[static_cast<size_t>(i)].name, "Patterns", [this, i] { selectPattern(i); },
                              [notes, length](juce::Graphics& g, juce::Rectangle<float> r) {
                                  int low = 127, high = 0;
                                  for (const auto& n : notes) {
                                      low = juce::jmin(low, n.key);
                                      high = juce::jmax(high, n.key);
                                  }
                                  const float row = r.getHeight() / static_cast<float>(juce::jmax(8, high - low + 1));
                                  g.setColour(juce::Colour(0xffb4bcc0));
                                  for (const auto& n : notes)
                                      g.fillRect(r.getX() + n.start / length * r.getWidth(), r.getBottom() - static_cast<float>(n.key - low + 1) * row,
                                                 juce::jmax(1.5f, n.length / length * r.getWidth() - 0.5f), juce::jmax(1.2f, row - 0.5f));
                              },
                              {206, 118}, i == project_.currentPattern});
    }
    for (int i = 0; i < static_cast<int>(project_.channels.size()); ++i) {
        const auto colour = juce::Colour(colourOf(project_.channels[static_cast<size_t>(i)]));
        right.items.push_back({project_.channels[static_cast<size_t>(i)].name, "Canais",
                               [this, i] {
                                   selectChannel(i);
                                   rackPanel_.open();
                               },
                               [colour](juce::Graphics& g, juce::Rectangle<float> r) {
                                   g.setColour(colour.withAlpha(0.7f));
                                   g.fillRect(r.withTrimmedTop(r.getHeight() - 4));
                               },
                               {92, 38}, i == project_.currentChannel});
    }
    picker_.open(std::move(left), std::move(right));
}

// ---------------- marcador de tempo ----------------

void MainComponent::openTempoTapper() {
    auto& box = dialogs_.show(std::make_unique<Tapper>(tapButton_), false);
    tapper_ = &box;
    box.onNudge = [this](int direction) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->setTempo(project_.tempo * (1 + 0.04f * static_cast<float>(direction)));
    };
    box.onMute = [this](bool on) { hushed_ = on; };
    box.onNow = [this] {
        if (tappedTempo_ > 0) tempoSlider_.setValue(tappedTempo_, juce::sendNotificationSync);
    };
}

void MainComponent::tapTempo(double seconds) {
    auto* box = tapper_.getComponent();
    if (box != nullptr && box->syncs()) {
        seek(0);
        if (!playing_) setPlaying(true);
    }
    const double bpm = tap_.tap(seconds);
    if (bpm <= 0) return;
    tappedTempo_ = juce::roundToInt(bpm);
    if (box != nullptr) box->show(bpm);
    if (box != nullptr && !box->applies()) return;
    // uma série de toques vale um passo só do desfazer
    if (tap_.justStarted()) checkpoint();
    else touched();
    project_.tempo = static_cast<float>(tappedTempo_);
    tempoSlider_.setValue(project_.tempo, juce::dontSendNotification);
    tempoChanged();
}

// ---------------- monitor de plugins ----------------

void MainComponent::openPluginMonitor() {
    auto& box = dialogs_.show(std::make_unique<PluginMonitor>(), false);
    const auto measure = [this](bool on) {
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->measure(on);
    };
    measure(true);
    measuring_ = true;
    costSince_ = juce::Time::getMillisecondCounterHiRes();
    box.read = [this] {
        std::vector<PluginMonitor::Row> rows;
        const double now = juce::Time::getMillisecondCounterHiRes(), passed = juce::jmax(1.0, now - costSince_);
        costSince_ = now;
        const juce::ScopedLock lock(engineLock_);
        if (!engine_) return rows;
        engine_->measure(true); // o motor pode ter sido trocado no meio
        for (int i = 0; i < zest::kInserts; ++i) {
            const auto& m = project_.inserts[static_cast<size_t>(i)];
            for (int k = 0; k < juce::jmin(zest::kSlots, static_cast<int>(m.slots.size())); ++k) {
                const auto& slot = m.slots[static_cast<size_t>(k)];
                const auto name = slot.type == zest::EffectType::External ? slot.pluginName : utf8(zest::effectInfo(slot.type).name);
                rows.push_back({name, i == 0 ? juce::String("Master") : juce::String(i) + " - " + m.name, engine_->takeCost(i, k) / 10000.0 / passed, i, k, slot.on});
            }
        }
        return rows;
    };
    box.summary = [this] {
        int voices = 0;
        {
            const juce::ScopedLock lock(engineLock_);
            if (engine_) voices = engine_->activeVoices();
        }
        return i18n::tr("Total do app: ") + juce::String(deviceManager.getCpuUsage() * 100, 1) + "%  -  " + juce::String(voices) + i18n::tr(" vozes");
    };
    box.onOpen = [this](const PluginMonitor::Row& row) {
        mixerPanel_.open();
        mixer_.select(row.insert);
    };
}

/** Um diálogo fechou: o teclado volta para os atalhos e o que ele ligou é desligado. */
void MainComponent::dialogClosed() {
    if (measuring_) {
        measuring_ = false;
        const juce::ScopedLock lock(engineLock_);
        if (engine_) engine_->measure(false);
    }
    if (isShowing()) grabKeyboardFocus();
}

// ---------------- tutoriais ----------------

void MainComponent::openTutorial(int which) {
    std::vector<Tutorial::Step> steps;
    const auto step = [&](const char* text, std::function<void()> prepare = {}) { steps.push_back({utf8(text), std::move(prepare)}); };
    const auto rack = [this] { rackPanel_.open(); };
    const auto roll = [this] { pianoPanel_.open(); };
    if (which == 0) {
        step("No Channel Rack, cada linha é um som. Os quadradinhos são os passos: clique neles com o botão esquerdo para ligar e com o direito para desligar.", rack);
        step("Ligue os passos 1, 5, 9 e 13 do bumbo. É a batida mais usada na música eletrônica.", rack);
        step("Na linha da caixa, ligue os passos 5 e 13. No chimbal, ligue um passo sim e outro não.", rack);
        step("Aperte Espaço para ouvir e para parar. Arraste o número do tempo, na barra de cima, para deixar mais rápido ou mais lento.");
        step("Os dois botões redondos de cada linha são o pan e o volume daquele som. A luz verde liga e desliga o som.", rack);
        step("Pronto! Para montar a música, abra a Playlist (F5) e pinte o pattern na linha do tempo. Depois troque PAT por SONG.", [this] { playlistPanel_.open(); });
    } else {
        step("Escolha um instrumento em ADICIONAR, por exemplo o piano de cauda. Ele aparece no Channel Rack.", rack);
        step("Aperte F7 para abrir o piano roll. O teclado fica à esquerda: notas mais para cima são mais agudas.", roll);
        step("Clique na grade para pôr uma nota. Arraste a borda direita dela para mudar a duração. O botão direito apaga.", roll);
        step("Você também pode tocar: ligue o teclado do computador (Ctrl+T), aperte gravar e depois Espaço.", roll);
        step("As barras embaixo são a força de cada nota. Mude algumas para soar menos mecânico.", roll);
        step("Pronto! Em FERRAMENTAS há a Riff machine e a progressão de acordes, que criam ideias para você.");
    }
    auto& box = dialogs_.show(std::make_unique<Tutorial>(which == 0 ? "Sua primeira batida" : "Sua primeira melodia", std::move(steps)), false);
    box.setTopLeftPosition((getWidth() - box.getWidth()) / 2, getHeight() - box.getHeight() - 40);
    box.go(0);
}

// ---------------- disposição das janelas ----------------

std::vector<FloatingPanel*> MainComponent::panels() {
    return {&rackPanel_, &playlistPanel_, &mixerPanel_, &pianoPanel_, &channelPanel_, &automationPanel_, &samplePanel_, &performancePanel_, &analyzerPanel_, &macrosPanel_, &touchPanel_};
}

void MainComponent::closeWindows(bool all) {
    auto* front = frontPanel();
    for (auto* panel : panels())
        if (all || panel != front) panel->setVisible(false);
    updateToolbar();
}
void MainComponent::closePluginWindows() {
    capturePlugins();
    pluginWindows_.clear();
    channelPanel_.setVisible(false);
}
/** Traz os editores para o canto de cima, um ao lado do outro. */
void MainComponent::alignChannelEditors() {
    int x = 0;
    for (auto* panel : {&channelPanel_, &samplePanel_}) {
        if (!panel->isVisible()) continue;
        panel->setTopLeftPosition(juce::jmin(x, juce::jmax(0, workspace_.getWidth() - panel->getWidth())), 0);
        x += panel->getWidth();
    }
    const auto screen = getScreenBounds();
    x = 0;
    for (auto* window : pluginWindows_) {
        window->setTopLeftPosition(screen.getX() + workspace_.getX() + x, screen.getY() + workspace_.getY() + 24);
        x += window->getWidth() + 8;
    }
}

/** As posições de fábrica, medidas numa área de 1538 por 986 e ajustadas à de agora. */
void MainComponent::arrangeWindows(int layout) {
    struct Spot {
        FloatingPanel* panel;
        juce::Rectangle<int> area; // em milésimos da área de trabalho
        bool open;
    };
    const std::vector<Spot> spots = layout == 0 ? std::vector<Spot>{{&playlistPanel_, {325, 0, 675, 1000}, true}, {&rackPanel_, {0, 0, 324, 255}, true}, {&pianoPanel_, {326, 100, 642, 800}, false}, {&mixerPanel_, {10, 470, 980, 510}, false}}
                                    : layout == 1 ? std::vector<Spot>{{&playlistPanel_, {0, 0, 1000, 480}, true}, {&mixerPanel_, {0, 480, 1000, 520}, true}, {&rackPanel_, {20, 40, 324, 255}, true}, {&pianoPanel_, {200, 60, 700, 780}, false}}
                                    : layout == 2 ? std::vector<Spot>{{&playlistPanel_, {0, 0, 1000, 1000}, true}, {&rackPanel_, {0, 0, 520, 420}, false}, {&pianoPanel_, {0, 0, 1000, 1000}, false}, {&mixerPanel_, {0, 380, 1000, 620}, false}}
                                                  : std::vector<Spot>{{&playlistPanel_, {500, 0, 500, 1000}, true}, {&rackPanel_, {0, 0, 500, 380}, true}, {&mixerPanel_, {0, 380, 500, 620}, true}, {&pianoPanel_, {0, 0, 1000, 640}, false}};
    const double w = workspace_.getWidth(), h = workspace_.getHeight();
    for (const auto& s : spots) {
        s.panel->setDetached(false);
        s.panel->setMaximised(false);
        s.panel->setMinimised(false);
        const auto least = s.panel->minimum();
        const juce::Rectangle<int> wanted(juce::roundToInt(s.area.getX() * w / 1000), juce::roundToInt(s.area.getY() * h / 1000),
                                          juce::jmax(least.x, juce::roundToInt(s.area.getWidth() * w / 1000)), juce::jmax(least.y, juce::roundToInt(s.area.getHeight() * h / 1000)));
        s.panel->setBounds(wanted.constrainedWithin(workspace_.getLocalBounds()));
        s.panel->setVisible(s.open);
        if (s.open) s.panel->toFront(false);
    }
    // o rack não estica: mostra um compasso e todos os canais, e a Playlist começa ao lado dele
    const juce::Point<int> rack(rack_.preferredWidth() + 2 * FloatingPanel::kFrame, rackPanel_.bar() + FloatingPanel::kFrame + rack_.preferredHeight());
    if (rack.x < workspace_.getWidth() - 200) {
        rackPanel_.setBounds(rackPanel_.getBounds().withSize(rack.x, juce::jmin(rack.y, workspace_.getHeight())));
        if (layout == 0) playlistPanel_.setBounds(workspace_.getLocalBounds().withTrimmedLeft(rack.x + 2));
    }
    if (layout == 0) rackPanel_.toFront(false);
    updateToolbar();
}

/** Traz para dentro as janelas que ficaram para fora da área de trabalho. */
void MainComponent::windowsIntoWorkspace() {
    const auto area = workspace_.getLocalBounds();
    if (area.isEmpty()) return;
    for (auto* panel : panels())
        if (!panel->isMaximised() && !panel->isMinimised() && !panel->detached()) panel->setBounds(panel->getBounds().constrainedWithin(area));
}

void MainComponent::saveLayout(const char* key) {
    juce::Array<juce::var> list;
    const double w = juce::jmax(1, workspace_.getWidth()), h = juce::jmax(1, workspace_.getHeight());
    for (int i = 0; i < workspace_.getNumChildComponents(); ++i) // de trás para a frente
        if (auto* panel = dynamic_cast<FloatingPanel*>(workspace_.getChildComponent(i)); panel != nullptr && !panel->isMinimised() && !panel->isMaximised()) {
            const auto all = panels();
            const auto index = static_cast<int>(std::find(all.begin(), all.end(), panel) - all.begin());
            const auto r = panel->getBounds();
            list.add(juce::Array<juce::var>{index, r.getX() / w, r.getY() / h, r.getWidth() / w, r.getHeight() / h, panel->isVisible()});
        }
    prefs::set(key, list);
}
bool MainComponent::loadLayout(const char* key) {
    const auto saved = prefs::get(key);
    const auto* list = saved.getArray();
    if (list == nullptr || list->isEmpty() || workspace_.getWidth() < 100) return false;
    const auto all = panels();
    const double w = workspace_.getWidth(), h = workspace_.getHeight();
    for (const auto& v : *list) {
        if (!v.isArray() || v.size() != 6) continue;
        const int index = v[0];
        if (index < 0 || index >= static_cast<int>(all.size())) continue;
        auto* panel = all[static_cast<size_t>(index)];
        const auto least = panel->minimum();
        const juce::Rectangle<int> wanted(juce::roundToInt(static_cast<double>(v[1]) * w), juce::roundToInt(static_cast<double>(v[2]) * h),
                                          juce::jmax(least.x, juce::roundToInt(static_cast<double>(v[3]) * w)), juce::jmax(least.y, juce::roundToInt(static_cast<double>(v[4]) * h)));
        panel->setMaximised(false);
        panel->setMinimised(false);
        panel->setBounds(wanted.constrainedWithin(workspace_.getLocalBounds()));
        panel->setVisible(static_cast<bool>(v[5]) && panel != &channelPanel_);
        panel->toFront(false);
    }
    updateToolbar();
    return true;
}

void MainComponent::fillLayoutMenu(MenuBuilder& m) {
    m.item("Realinhar", "Shift+Ctrl+H", [this] { arrangeWindows(0); })
        .item(utf8("Para dentro da área de trabalho"), [this] { windowsIntoWorkspace(); })
        .header(utf8("Disposições"))
        .item(utf8("Computador (padrão)"), [this] { arrangeWindows(0); })
        .item("Computador (alternativa)", [this] { arrangeWindows(1); })
        .item(utf8("Tela de toque (padrão)"), [this] { arrangeWindows(2); })
        .item("Tela de toque (alternativa)", [this] { arrangeWindows(3); })
        .item("Minha", [this] { loadLayout("janelas.minha"); }, prefs::get("janelas.minha").isArray())
        .line()
        .item("Guardar como a minha", [this] {
            saveLayout("janelas.minha");
            report(juce::Result::ok(), utf8("Disposição guardada."));
        });
}

// ---------------- fundo ----------------

void MainComponent::refreshBackground() {
    const auto file = prefs::get("fundo.imagem").toString();
    workspace_.wallpaper = juce::File::isAbsolutePath(file) ? juce::ImageFileFormat::loadFrom(juce::File(file)) : juce::Image();
    workspace_.tint = juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(prefs::get("fundo.cor", 0))));
    workspace_.repaint();
}
void MainComponent::fillBackgroundMenu(MenuBuilder& m) {
    m.item(utf8("Usar uma imagem…"), [this] {
         chooseFile("Imagem de fundo", {}, "*.png;*.jpg;*.jpeg;*.gif", false, [this](const juce::File& file) {
             if (!juce::ImageFileFormat::loadFrom(file).isValid()) {
                 report(juce::Result::fail(utf8("Não consegui abrir essa imagem.")), {});
                 return;
             }
             prefs::set("fundo.imagem", file.getFullPathName());
             refreshBackground();
         });
     }).item(utf8("Escolher a cor do fundo…"), [this] {
           palette::choose()(juce::Colour(0xff5c626a), nullptr, [this](juce::Colour c) {
               prefs::set("fundo.cor", static_cast<juce::int64>(c.getARGB()));
               prefs::set("fundo.imagem", "");
               refreshBackground();
           });
       })
        .line()
        .item(utf8("Voltar ao padrão"), [this] {
            prefs::set("fundo.cor", 0);
            prefs::set("fundo.imagem", "");
            refreshBackground();
        }, prefs::get("fundo.imagem").toString().isNotEmpty() || static_cast<juce::int64>(prefs::get("fundo.cor", 0)) != 0);
}

/** O seletor de cor completo, com as cores do app prontas embaixo. */
void MainComponent::chooseColour(juce::Colour now, juce::Component* near, std::function<void(juce::Colour)> done) {
    struct Box final : juce::ColourSelector, juce::ChangeListener {
        std::function<void(juce::Colour)> set;
        Box() : ColourSelector(showColourAtTop | editableColour | showSliders | showColourspace, 4, 4) {
            setColour(ColourSelector::backgroundColourId, juce::Colour(0xff4d565c));
            setColour(ColourSelector::labelTextColourId, theme::text);
            setSize(280, 330);
            addChangeListener(this);
        }
        ~Box() override { removeChangeListener(this); }
        int getNumSwatches() const override { return static_cast<int>(palette::kColours.size()); }
        juce::Colour getSwatchColour(int i) const override { return juce::Colour(palette::kColours[static_cast<size_t>(i)]); }
        void setSwatchColour(int, const juce::Colour&) override {}
        void changeListenerCallback(juce::ChangeBroadcaster*) override { if (set) set(getCurrentColour()); }
    };
    auto box = std::make_unique<Box>();
    box->setCurrentColour(now.isTransparent() ? juce::Colour(palette::kColours[0]) : now.withAlpha(1.0f), juce::dontSendNotification);
    box->set = std::move(done);
    const auto spot = near != nullptr && near->isShowing() ? getLocalArea(near, near->getLocalBounds()) : juce::Rectangle<int>(getMouseXYRelative(), getMouseXYRelative()).expanded(1);
    juce::CallOutBox::launchAsynchronously(std::move(box), spot, this);
}

// ---------------- projeto inteiro ----------------

/** Modo música, sem nada tocando e com os patterns prontos nos botões. */
void MainComponent::prepareForPerformance() {
    if (playing_) setPlaying(false);
    setMode(Mode::Pattern);
    performancePanel_.open();
    report(juce::Result::ok(), utf8("Cada botão toca um pattern. Clique num deles, ou use os pads de um controlador."));
}

/** Os clipes de áudio andam no tempo gravado ou se esticam com o BPM da música. */
void MainComponent::fillStretchMenu(MenuBuilder& m, bool selected) {
    const auto apply = [this, selected](bool follow) {
        const auto chosen = playlist_.selected();
        checkpoint();
        int changedClips = 0;
        for (size_t i = 0; i < project_.clips.size(); ++i) {
            auto& c = project_.clips[i];
            if (!c.isAudio() || (selected && std::find(chosen.begin(), chosen.end(), i) == chosen.end())) continue;
            const auto& sample = project_.channels[static_cast<size_t>(c.channel)].sample;
            if (sample == nullptr) continue;
            c.sourceBpm = follow ? arrange::guessTempo(secondsOf(*sample), project_.barSteps() / 4, project_.tempo) : 0.0f;
            ++changedClips;
        }
        sequenceDirty_ = true;
        playlist_.refresh();
        touched();
        report(juce::Result::ok(), utf8("Clipes de áudio mudados: ") + juce::String(changedClips));
    };
    m.item("Tempo real (como foi gravado)", [apply] { apply(false); }).item("Esticar com o tempo da música", [apply] { apply(true); });
}

void MainComponent::lockTracks(bool on) {
    checkpoint();
    for (const auto& c : project_.clips) project_.tracks[static_cast<size_t>(c.track)].locked = on;
    if (!on)
        for (auto& t : project_.tracks) t.locked = false;
    playlist_.refresh();
    touched();
}
void MainComponent::resetEmptyTracks() {
    checkpoint();
    std::set<int> used;
    for (const auto& c : project_.clips) used.insert(c.track);
    for (int i = 0; i < kTracks; ++i)
        if (used.count(i) == 0) {
            project_.tracks[static_cast<size_t>(i)] = {};
            project_.mutedTracks[static_cast<size_t>(i)] = false;
        }
    playlist_.refresh();
    touched();
}
void MainComponent::setPluginsAbove(bool on) {
    prefs::set("plugins.acima", on);
    for (auto* window : pluginWindows_) window->setAlwaysOnTop(on);
}
