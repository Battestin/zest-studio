#include "Mixer.hpp"
#include "Ask.hpp"
#include "Editing.hpp"
#include "MixerInspector.hpp"
#include "MixerTitle.hpp"
#include "Prefs.hpp"

using mixer::Part;
using theme::utf8;

Mixer::Mixer(Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    setOpaque(true);
    inspector_ = std::make_unique<MixerInspector>(*this);
    addAndMakeVisible(*inspector_);
    scroll_.fixed = 22;
    scroll_.inset = 9;
    scroll_.arrows = juce::Colour(0xff8d969b);
    scroll_.onMove = [this] {
        first_[0] = juce::roundToInt(scroll_.start());
        measure();
        repaint();
    };
    addChildComponent(scroll_);
    buildTools();
    readOptions();
}
Mixer::~Mixer() = default;

// ---------------- opções ----------------

void Mixer::readOptions() {
    auto& o = o_;
    o.layout = static_cast<mixer::Layout>(juce::jlimit(0, mixer::kLayouts - 1, prefs::number("mixer.disposicao", static_cast<int>(mixer::Layout::Wide))));
    o.extra = prefs::flag("mixer.extra", true);
    o.waves = prefs::flag("mixer.ondas", false);
    o.namesOnTop = prefs::flag("mixer.nomes.alto", false);
    o.cables = prefs::flag("mixer.cabos", true);
    o.compactList = prefs::flag("mixer.lista.compacta", true);
    o.smallText = prefs::flag("mixer.lista.miuda", false);
    o.inspector = prefs::flag("mixer.inspetor", true);
    o.left = prefs::flag("mixer.inspetor.esquerda", false);
    o.alternative = prefs::flag("mixer.destaque", false);
    o.lines = prefs::flag("mixer.linhas", true);
    o.inputLevels = prefs::flag("mixer.niveis.entrada", true);
    o.leftOpen = prefs::flag("mixer.painel.esquerda", true);
    o.rightOpen = prefs::flag("mixer.painel.direita", true);
    o.equaliser = prefs::flag("mixer.eq", false);
    o.eqFaders = prefs::flag("mixer.eq.faders", true);
    o.touch = prefs::flag("mixer.toques", false);
    o.colour = juce::jlimit(0, 3, prefs::number("mixer.cores", 1));
    o.aspect = static_cast<float>(juce::jlimit(0, 1000, prefs::number("mixer.proporcao", 460))) / 1000;
    inspector_->setVisible(o.inspector);
    syncTools();
    resized();
    repaint();
}

void Mixer::setOption(const char* pref, const juce::var& value) {
    prefs::set(pref, value);
    readOptions();
    if (onTitle) onTitle();
}

// ---------------- medidas ----------------

Mixer::Chosen Mixer::listOf(Dock dock) const {
    Chosen list;
    const bool master = insertAt(0).dock == Dock::Right ? dock == Dock::Right : dock == Dock::Left;
    if (dock == Dock::Left) list.push_back(zest::kCurrent);
    if (master) list.push_back(0);
    const auto others = mixer::docked(project_, dock);
    list.insert(list.end(), others.begin(), others.end());
    return list;
}

int Mixer::widthOfList(const Chosen& list, size_t from) const {
    int wide = 0;
    for (size_t i = from; i < list.size(); ++i) wide += widthOf(list[i]) + (insertAt(list[i]).divider && i > from ? kDivider : 0);
    return wide;
}

void Mixer::place(Dock dock, juce::Rectangle<int> area) {
    auto& columns = columns_[static_cast<size_t>(dock)];
    auto& first = first_[static_cast<size_t>(dock)];
    columns.clear();
    const auto list = listOf(dock);
    int most = 0; // rolando até o fim, o último encosta na direita
    while (most < static_cast<int>(list.size()) - 1 && widthOfList(list, static_cast<size_t>(most)) > area.getWidth()) ++most;
    first = juce::jlimit(0, most, first);
    int x = area.getX();
    for (auto i = static_cast<size_t>(first); i < list.size() && x < area.getRight(); ++i) {
        const bool divider = insertAt(list[i]).divider && i > static_cast<size_t>(first);
        if (divider) x += kDivider;
        columns.push_back({list[i], x, divider});
        x += widthOf(list[i]);
    }
    if (dock != Dock::Middle) return;
    scroll_.setVisible(most > 0);
    scroll_.setRange(most + 1, 1, 1);
    scroll_.setStart(first);
    areas_.plus = x + 26 < area.getRight() ? juce::Rectangle<int>(x + 4, juce::roundToInt(plan_.capY(1)) - 11, 21, 21) : juce::Rectangle<int>();
}

void Mixer::measure() {
    const int w = getWidth(), h = getHeight();
    if (w < 60 || h < 60) return;
    mixer::PlanOptions p;
    p.extra = o_.extra, p.waves = o_.waves, p.namesOnTop = o_.namesOnTop, p.aspect = o_.aspect;
    for (int i = 0; i <= project_.strips && !p.icons; ++i) p.icons = insertAt(i).icon.isNotEmpty();
    plan_ = mixer::planOf(o_.layout, h, p);
    current_ = mixer::currentPlan(o_.layout, h, p);

    // de fora para dentro: o inspetor, os painéis com os divisores e, no meio, o que sobra. Entre eles, um pixel de borda
    int from = 0, to = w + 1;
    auto& a = areas_;
    a.inspector = {};
    if (o_.inspector) {
        a.inspector = {o_.left ? 0 : w - kInspector, 0, kInspector, h};
        if (o_.left) from = kInspector + 7;
        else to = w - kInspector - 6;
    }
    const int most = juce::jmax(plan_.width, (to - from - 2 * kSplitter - 2 * plan_.width) / 2);
    const auto wide = [&](Dock dock) {
        const auto list = listOf(dock);
        size_t start = 0;
        while (start < list.size() && widthOfList(list, start) > most) ++start; // só canais inteiros
        return start == 0 ? widthOfList(list, 0) : most / plan_.width * plan_.width;
    };
    const int left = o_.leftOpen ? wide(Dock::Left) : 0, right = o_.rightOpen ? wide(Dock::Right) : 0;
    a.left = {from, 0, left, h};
    a.leftSplit = {left > 0 ? from + left + 1 : from - 1, 0, kSplitter, h};
    a.right = {to - 1 - right, 0, right, h};
    a.rightSplit = {right > 0 ? to - 2 - right - kSplitter : to - kSplitter, 0, kSplitter, h};
    a.middle = juce::Rectangle<int>::leftTopRightBottom(a.leftSplit.getRight() + 1, 0, a.rightSplit.getX() - 1, h);
    if (left > 0) place(Dock::Left, a.left);
    else columns_[static_cast<size_t>(Dock::Left)].clear();
    if (right > 0) place(Dock::Right, a.right);
    else columns_[static_cast<size_t>(Dock::Right)].clear();
    place(Dock::Middle, a.middle);
}

void Mixer::resized() {
    measure();
    inspector_->setBounds(areas_.inspector);
    scroll_.setBounds(areas_.middle.withTop(getHeight() - 16).withHeight(12));
    if (onTitle) onTitle(); // o título fica em cima do inspetor
}

void Mixer::rollBy(int by, Dock dock) {
    first_[static_cast<size_t>(dock)] += by;
    measure();
    repaint();
}

void Mixer::reveal(int insert) {
    for (const auto dock : {Dock::Middle, Dock::Left, Dock::Right}) {
        const auto list = listOf(dock);
        const auto at = std::find(list.begin(), list.end(), insert);
        if (at == list.end()) continue;
        const int place = static_cast<int>(at - list.begin());
        auto& first = first_[static_cast<size_t>(dock)];
        const auto area = areaOfDock(dock);
        if (area.isEmpty()) return;
        if (place < first) first = place;
        const auto whole = [&] {
            const auto* c = columnOf(insert);
            return c != nullptr && c->x + widthOf(insert) <= area.getRight();
        };
        measure();
        while (!whole() && first < place) {
            ++first;
            measure();
        }
        repaint();
        return;
    }
}

const Mixer::Column* Mixer::columnOf(int insert) const {
    for (const auto& columns : columns_)
        for (const auto& c : columns)
            if (c.insert == insert) return &c;
    return nullptr;
}

juce::Rectangle<int> Mixer::areaOf(int insert, Part part) const {
    const auto* c = columnOf(insert);
    return c == nullptr ? juce::Rectangle<int>() : planFor(insert).area(part).translated(c->x, 0);
}
juce::Point<int> Mixer::pointFor(int insert, Part part) const {
    if (part == Part::Fader)
        if (const auto* c = columnOf(insert)) {
            const float knob = project_.valueOf(linkOf(insert, zest::kStripVolume)).value_or(1.0f);
            return {c->x + plan_.track.getCentreX(), juce::roundToInt(plan_.capY(knob))};
        }
    return areaOf(insert, part).getCentre();
}

int Mixer::titleX() const { return areas_.inspector.isEmpty() ? getWidth() - kInspector : areas_.inspector.getX() + (o_.left ? 21 : 0); }
juce::String Mixer::title() const { return "Mixer - " + project_.insertName(selected()); }

Mixer::Spot Mixer::spotAt(juce::Point<int> p) const {
    if (areas_.leftSplit.contains(p)) return {-1, Part::None, Spot::LeftSplit};
    if (areas_.rightSplit.contains(p)) return {-1, Part::None, Spot::RightSplit};
    for (const auto dock : {Dock::Left, Dock::Middle, Dock::Right}) {
        if (!areaOfDock(dock).contains(p)) continue;
        for (const auto& c : columns_[static_cast<size_t>(dock)])
            if (stripArea(c).contains(p)) return {c.insert, planFor(c.insert).partAt(p.translated(-c.x, 0)), Spot::Strip};
        if (areas_.plus.contains(p)) return {-1, Part::None, Spot::Plus};
        return {-1, Part::None, Spot::Space};
    }
    return {};
}

// ---------------- o que as outras partes do app usam ----------------

void Mixer::refresh() {
    const auto alive = [this](int i) { return i >= 0 && (i <= project_.strips || i == zest::kCurrent); };
    if (!alive(project_.currentInsert)) project_.currentInsert = juce::jlimit(0, project_.strips, project_.currentInsert);
    chosen_.erase(std::remove_if(chosen_.begin(), chosen_.end(), [&](int i) { return !alive(i); }), chosen_.end());
    if (std::find(chosen_.begin(), chosen_.end(), selected()) == chosen_.end()) chosen_ = {selected()};
    measure();
    inspector_->refresh();
    syncTools();
    if (onTitle) onTitle();
    repaint();
}

void Mixer::startOver() {
    chosen_ = {project_.currentInsert};
    first_ = {};
    shown_ = {};
    history_.clear();
    refresh();
}

void Mixer::select(int insert, bool show) {
    const bool same = chosen_ == Chosen{insert} && selected() == insert;
    project_.currentInsert = insert;
    chosen_ = {insert};
    anchor_ = insert;
    if (show) reveal(insert);
    if (same) return;
    refresh();
    if (onSelect) onSelect();
}

void Mixer::choose(const Chosen& which) {
    if (which.empty()) return;
    chosen_ = which;
    std::sort(chosen_.begin(), chosen_.end());
    chosen_.erase(std::unique(chosen_.begin(), chosen_.end()), chosen_.end());
    if (std::find(chosen_.begin(), chosen_.end(), selected()) == chosen_.end()) project_.currentInsert = chosen_.front();
    refresh();
    if (onSelect) onSelect();
}

void Mixer::setLevels(const std::array<zest::Engine::Peaks, zest::kStrips>& levels) {
    constexpr float kFall = 0.86f;
    constexpr int kHold = 30;
    for (const auto& columns : columns_)
        for (const auto& c : columns) {
            auto& s = shown_[static_cast<size_t>(c.insert)];
            const auto now = levels[static_cast<size_t>(c.insert)];
            s.left = juce::jmax(now.left, s.left * kFall);
            s.right = juce::jmax(now.right, s.right * kFall);
            if (s.level() < 0.0004f) s.left = s.right = 0;
            const float loudest = juce::jmax(now.left, now.right);
            if (loudest >= s.peak) s.peak = loudest, s.held = kHold;
            else if (--s.held < 0) s.peak = juce::jmax(s.level(), s.peak * 0.93f);
            const auto well = planFor(c.insert).meter.translated(c.x, 0);
            const auto row = [&](float gain) { return juce::roundToInt(mixer::meterPlace(gain) * static_cast<float>(well.getHeight())); };
            const std::array<int, 3> rows{row(s.left), row(s.right), row(s.peak)};
            bool moved = rows != s.rows;
            s.rows = rows;
            if (o_.waves && c.insert != zest::kCurrent) {
                auto& past = history_[c.insert];
                const bool quiet = loudest < 0.0004f && std::all_of(past.begin(), past.end(), [](float v) { return v <= 0; });
                if (!quiet) {
                    past.push_front(loudest);
                    while (static_cast<int>(past.size()) > well.getHeight()) past.pop_back();
                    moved = true;
                }
            }
            if (moved) repaint(well.expanded(1));
        }
}

void Mixer::valuesMoved() {
    repaint();
    inspector_->refreshValues();
}

void Mixer::repaintStrip(int insert) {
    if (const auto* c = columnOf(insert)) repaint(stripArea(*c));
}

// ---------------- mexer no projeto ----------------

MidiLink Mixer::linkOf(int insert, int control) {
    MidiLink link;
    link.target = MidiLink::Strip;
    link.channel = insert;
    link.extra = control;
    return link;
}
MidiLink Mixer::linkOf(const PluginSlot& slot, int control) {
    MidiLink link;
    link.target = MidiLink::EffectParam;
    link.channel = slot.id;
    link.extra = control;
    return link;
}

float Mixer::defaultOf(const MidiLink& link) {
    if (link.target == MidiLink::EffectParam) return link.extra >= zest::kSlotMix ? 1.0f : 0.0f;
    if (link.extra >= zest::kStripRoute) return 1;
    return stripValue(MixerInsert{}, link.extra).value_or(0.0f);
}

void Mixer::edit(const std::function<void()>& how, bool order) {
    if (order && host.beforeOrder) host.beforeOrder();
    checkpoint();
    how();
    changed(order);
}

void Mixer::changed(bool order) {
    if (order) {
        refresh();
        if (onChannelsChanged) onChannelsChanged();
        return;
    }
    refresh();
    if (onChanged) onChanged();
}

void Mixer::onChosen(const std::function<void(MixerInsert&)>& how) {
    edit([&] { for (const int i : chosen_) how(insertAt(i)); });
}

void Mixer::setControl(const MidiLink& link, float position) {
    const auto put = [&](const MidiLink& one, float value) {
        float low = 0, high = 1;
        if (!project_.rangeOf(one, low, high)) return;
        value = juce::jlimit(low, high, value);
        const float step = one.target == MidiLink::Strip && one.extra <= zest::kStripSeparation ? 0.004f : 0.0f;
        if (step > 0 && std::abs(value - defaultOf(one)) < step) value = defaultOf(one); // o meio e o 0 dB são fáceis de achar
        if (!project_.putValue(one, value)) return;
        if (host.moved) host.moved(one, value);
        if (one.target == MidiLink::Strip) repaintStrip(one.channel);
    };
    const bool together = link.target == MidiLink::Strip && chosen_.size() > 1 && std::find(chosen_.begin(), chosen_.end(), link.channel) != chosen_.end();
    if (together) {
        const float before = drag_.what != Drag::None && drag_.started ? drag_.value : project_.valueOf(link).value_or(position);
        for (const int i : chosen_) {
            if (i == link.channel) continue;
            const auto one = linkOf(i, link.extra);
            const auto kept = drag_.others.find(i);
            const auto now = kept != drag_.others.end() ? std::optional<float>(kept->second) : project_.valueOf(one);
            if (now) put(one, *now + position - before);
        }
    }
    put(link, position);
    if (onChanged) onChanged();
}

void Mixer::solo(const Chosen& which, bool feeding) {
    edit([&] { mixer::solo(project_, which, feeding); });
}

void Mixer::toggleMute(int insert) {
    edit([&] { insertAt(insert).muted = !insertAt(insert).muted; });
}
void Mixer::toggleLock(int insert) {
    edit([&] { insertAt(insert).locked = !insertAt(insert).locked; });
}

void Mixer::toggleSend(int insert, bool only, bool key) {
    const int from = selected();
    if (from == zest::kCurrent || from == 0) return;
    if (insertAt(from).routeTo(insert) != nullptr && !only) {
        edit([&] { mixer::disconnect(project_, from, insert); });
        return;
    }
    if (!mixer::canReach(project_, from, insert)) {
        say(i18n::tr(utf8("Esse envio faria o som voltar para o mesmo canal")));
        return;
    }
    edit([&] { mixer::connect(project_, from, insert, key ? mixer::Link::Key : mixer::Link::Send, only); });
}

void Mixer::toggleEffects() {
    const bool on = !insertAt(selected()).effectsOn;
    onChosen([on](MixerInsert& m) { m.effectsOn = on; });
}

void Mixer::openEffects() {
    if (!host.showEffect || !host.effectOpen) return;
    bool any = false;
    for (const int i : chosen_)
        for (const auto& s : insertAt(i).slots) any = any || (!s.empty() && host.effectOpen(s.id));
    for (const int i : chosen_)
        for (const auto& s : insertAt(i).slots)
            if (!s.empty()) host.showEffect(s.id, !any);
}

bool Mixer::addEffect(PluginSlot effect, bool open) {
    auto& m = insertAt(selected());
    const int place = m.freePlace(), id = effect.id;
    if (place < 0) {
        say(i18n::tr(utf8("Este canal já tem o máximo de efeitos")));
        return false;
    }
    edit([&] { insertAt(selected()).put(place, std::move(effect)); });
    if (open && host.showEffect) host.showEffect(id, true);
    return true;
}

void Mixer::insertTracks(int at, int count, Dock dock) {
    int made = 0;
    edit([&] { made = mixer::insert(project_, at, count, dock); }, true);
    if (made < count) {
        ask::notice("Erro", i18n::tr(utf8("O mixer pode ter no máximo # canais.")).replace("#", juce::String(zest::kInserts - 1)), this);
        if (made == 0) return;
    }
    Chosen fresh;
    for (int i = 0; i < made; ++i) fresh.push_back(at + i);
    project_.currentInsert = at;
    choose(fresh);
    reveal(at);
}

void Mixer::addAfter(int count) {
    const int now = selected() == zest::kCurrent ? 0 : selected();
    insertTracks(now + 1, count, now == 0 ? Dock::Middle : insertAt(now).dock);
}

void Mixer::askCount(const juce::String& title, std::function<void(int)> done) {
    if (host.names == nullptr) return;
    auto* parent = host.names->getParentComponent();
    const auto at = parent != nullptr ? parent->getMouseXYRelative() : getMouseXYRelative();
    host.names->openValue(at, title, {{{}, "1"}}, [safe = self_, done = std::move(done)](const juce::String& typed, int) {
        if (safe != nullptr && typed.getIntValue() > 0) done(juce::jmin(typed.getIntValue(), zest::kInserts));
    });
}

void Mixer::removeTracks() {
    auto which = chosen_;
    which.erase(std::remove_if(which.begin(), which.end(), [](int i) { return i == 0 || i == zest::kCurrent; }), which.end());
    if (which.empty()) return;
    const auto question = i18n::tr(utf8("@ canais escolhidos do mixer vão ser #. Tem certeza?")).replace("@", juce::String(static_cast<int>(which.size())));
    ask::confirm(question, {i18n::tr("apagados")}, this, [safe = self_, which] {
        if (safe == nullptr) return;
        auto& m = *safe;
        m.edit([&] {
            mixer::remove(m.project_, which);
            m.project_.currentInsert = juce::jlimit(0, m.project_.strips, which.front());
            m.chosen_ = {m.project_.currentInsert};
        }, true);
        if (m.onSelect) m.onSelect();
    }, "mixer", '?', "Apagar canais");
}

void Mixer::trimTracks() {
    ask::Box::Shape s;
    s.title = i18n::tr("Remover os canais sem uso");
    s.message = i18n::tr(utf8("Escolha quais canais do mixer saem."));
    s.marks = {{i18n::tr(utf8("Só os que não estão ligados a nada")), true}, {i18n::tr(utf8("Também os que têm nome, cor ou efeitos")), false}};
    s.single = true;
    s.sign = '!';
    s.buttons = {i18n::tr("Ok"), i18n::tr("Cancelar")};
    ask::open(s, this, [safe = self_](int button, ask::Box& box) {
        if (button != 0 || safe == nullptr) return;
        const auto which = mixer::unused(safe->project_, box.marked(1));
        if (which.empty()) {
            safe->say(i18n::tr(utf8("Nenhum canal sem uso")));
            return;
        }
        const auto question = i18n::tr(utf8("@ canais sem uso do mixer vão ser #. Tem certeza?")).replace("@", juce::String(static_cast<int>(which.size())));
        juce::MessageManager::callAsync([safe, which, question] {
            if (safe == nullptr) return;
            ask::confirm(question, {i18n::tr("apagados")}, safe.getComponent(), [safe, which] {
                if (safe != nullptr) safe->edit([&] { mixer::remove(safe->project_, which); }, true);
            }, "mixer.sobras", '?', "Apagar canais");
        });
    });
}

void Mixer::resetTracks() {
    ask::Box::Shape s;
    s.title = i18n::tr("Aviso");
    s.message = i18n::tr(utf8("Os canais escolhidos do mixer vão voltar ao padrão, sem nenhum efeito."));
    s.sign = '!';
    s.buttons = {i18n::tr("Ok"), i18n::tr("Cancelar")};
    ask::open(s, this, [safe = self_](int button, ask::Box&) {
        if (button == 0 && safe != nullptr) safe->edit([&] { mixer::reset(safe->project_, safe->chosen_); });
    });
}

void Mixer::moveTracks(int by) {
    auto which = chosen_;
    auto trial = project_; // só vai para o desfazer se der para andar
    const auto main = std::find(which.begin(), which.end(), selected()) - which.begin();
    auto now = which;
    if (!mixer::move(trial, now, by)) return;
    edit([&] {
        mixer::move(project_, which, by);
        project_.currentInsert = which[static_cast<size_t>(main)];
        chosen_ = which;
    }, true);
    reveal(selected());
}

void Mixer::nameTracks(juce::Point<int> near) {
    if (host.names == nullptr || host.names->getParentComponent() == nullptr) return;
    const auto spot = host.names->getParentComponent()->getLocalPoint(this, near);
    const auto& m = insertAt(selected());
    host.names->ask(spot, {m.name, i18n::tr("Nome de #").replace("#", project_.insertName(selected())), juce::Colour(m.colour), m.icon, ready::Set::Mixer},
                     [safe = self_, which = chosen_, was = m.name](const juce::String& name, juce::Colour colour, const juce::String& icon) {
                         if (safe == nullptr) return;
                         safe->edit([&] {
                             for (const int i : which) {
                                 if (name != was) safe->insertAt(i).name = name;
                                 safe->insertAt(i).colour = colour.isTransparent() ? 0 : colour.getARGB();
                                 safe->insertAt(i).icon = icon;
                             }
                         });
                     });
}

void Mixer::colourTracks(bool any) {
    if (any) {
        onChosen([](MixerInsert& m) { m.colour = palette::any().getARGB(); });
        return;
    }
    if (!palette::choose()) return;
    const auto now = insertAt(selected()).colour;
    palette::choose()(now == 0 ? mixer::kHead : juce::Colour(now), this, [safe = self_, which = chosen_](juce::Colour c) {
        if (safe != nullptr) safe->edit([&] { for (const int i : which) safe->insertAt(i).colour = c.isTransparent() ? 0 : c.getARGB(); });
    });
}

void Mixer::drawTracks() {
    SymbolPicker::show(juce::Desktop::getMousePosition(), this, insertAt(selected()).icon, [safe = self_, which = chosen_](const juce::String& icon) {
        if (safe != nullptr) safe->edit([&] { for (const int i : which) safe->insertAt(i).icon = icon; });
    });
}

void Mixer::createGroup(bool sub, int bus) {
    if (host.names == nullptr || host.names->getParentComponent() == nullptr) return;
    const auto spot = host.names->getParentComponent()->getLocalPoint(this, pointFor(bus, Part::Meter));
    host.names->open(spot, {}, i18n::tr("Nome de #").replace("#", project_.insertName(bus)), juce::Colour(insertAt(bus).colour),
                     [safe = self_, which = chosen_, sub, bus](const juce::String& name, juce::Colour colour) {
                         if (safe == nullptr) return;
                         const auto ink = colour.isTransparent() ? 0u : colour.getARGB();
                         safe->edit([&] {
                             if (sub) mixer::submix(safe->project_, bus, which, name, ink);
                             else mixer::group(safe->project_, which, name, ink);
                         });
                     });
}

bool Mixer::createReturn(int insert) {
    if (insert <= 0 || insert == zest::kCurrent) return false;
    const auto name = i18n::tr("Retorno");
    int into = -1;
    for (int i = 1; i <= project_.strips; ++i)
        if (insertAt(i).name == name && i != insert) into = i;
    const bool fresh = into < 0;
    if (!fresh && insertAt(insert).routeTo(into) != nullptr) return false; // já vai para lá
    if (fresh && project_.strips >= zest::kInserts - 1) return false;
    if (fresh && host.beforeOrder) host.beforeOrder();
    checkpoint();
    if (fresh) {
        into = project_.strips + 1;
        mixer::insert(project_, into);
        auto reverb = makeSlot(zest::EffectType::Reverb);
        const auto& info = zest::effectInfo(reverb.type);
        for (int p = 0; p < info.count; ++p)
            if (juce::String(info.params[p].key) == "mix") reverb.params[static_cast<size_t>(p)] = info.params[p].max; // só o efeito volta
        insertAt(into).name = name;
        insertAt(into).put(0, std::move(reverb));
    }
    const bool can = mixer::connect(project_, insert, into, mixer::Link::Send, false);
    if (can) insertAt(insert).routeTo(into)->level = 0.8f;
    changed(fresh);
    return can;
}

bool Mixer::createSubmix(const juce::String& name, juce::uint32 colour) {
    if (chosen_.size() < 2 || project_.strips >= zest::kInserts - 1) return false;
    Chosen which = chosen_;
    const int bus = which.back() + 1;
    edit([&] {
        mixer::insert(project_, bus, 1, insertAt(which.back()).dock);
        which.push_back(bus);
        mixer::submix(project_, bus, which, name, colour);
    }, true);
    select(bus);
    return true;
}

void Mixer::saveState() {
    if (!host.save) return;
    if (host.capture) host.capture();
    const auto name = juce::File::createLegalFileName(project_.insertName(selected()));
    host.save(i18n::tr("Salvar o canal do mixer"), name, "zestmix", [safe = self_](const juce::File& file) {
        if (safe == nullptr) return;
        auto* o = new juce::DynamicObject();
        o->setProperty("zest", "mixer");
        o->setProperty("version", kFileVersion);
        o->setProperty("insert", insertState(safe->insertAt(safe->selected())));
        if (!file.replaceWithText(juce::JSON::toString(juce::var(o), true))) safe->say(i18n::tr(utf8("Não deu para salvar o arquivo")));
    });
}

void Mixer::openState(int at) {
    if (host.open) host.open(i18n::tr("Abrir um canal do mixer"), "*.zestmix", [safe = self_, at](const juce::File& file) { if (safe != nullptr) safe->loadState(file, at); });
}

/** `at`: o lugar de um canal novo com o que está no arquivo; negativo: vai para o canal escolhido. */
void Mixer::loadState(const juce::File& file, int at) {
    const auto state = juce::JSON::parse(file);
    if (state["zest"].toString() != "mixer" || !state["insert"].isObject()) {
        say(i18n::tr(utf8("Este arquivo não é de um canal do mixer")));
        return;
    }
    MixerInsert read;
    const int lost = readInsert(state["insert"], read, static_cast<int>(state["version"]));
    if (at >= 0) insertTracks(at, 1, Dock::Middle);
    const int into = selected();
    edit([&] {
        auto fresh = copyOf(read);
        auto& now = insertAt(into);
        fresh.routes = now.routes; // as ligações são do lugar, não do som
        fresh.dock = now.dock;
        fresh.divider = now.divider;
        now = std::move(fresh);
    });
    if (lost > 0) say(i18n::tr(utf8("# efeitos deste arquivo não existem aqui")).replace("#", juce::String(lost)));
}

void Mixer::routeChannels(bool spread) {
    if (selected() == zest::kCurrent) return;
    bool all = true;
    edit([&] { all = mixer::route(project_, rack::selected(project_), selected(), spread); }, true);
    if (!all) say(i18n::tr(utf8("Não há canais do mixer para todos")));
}

void Mixer::pickChannels(int insert) {
    rack::select(project_, mixer::channelsOf(project_, insert));
    if (onChannelsChanged) onChannelsChanged();
}

void Mixer::dockTracks(Dock dock) {
    edit([&] { for (const int i : chosen_) if (i != zest::kCurrent) insertAt(i).dock = dock; }, true);
    if (dock == Dock::Left && !o_.leftOpen) setOption("mixer.painel.esquerda", true);
    if (dock == Dock::Right && !o_.rightOpen) setOption("mixer.painel.direita", true);
    reveal(selected());
}

/** `unit`: 0 milissegundos, 1 amostras, 2 tempos. */
void Mixer::askDelay(int insert, bool input, int unit) {
    if (host.names == nullptr || host.names->getParentComponent() == nullptr) return;
    const double each = unit == 0 ? 0.001 : unit == 1 ? 1.0 / (host.sampleRate ? host.sampleRate() : 48000.0) : 60.0 / juce::jmax(1.0, static_cast<double>(project_.tempo));
    const auto& m = insertAt(insert);
    const double now = (input ? m.inputDelay : m.delay) / each;
    const auto caption = i18n::tr(utf8(unit == 0 ? "Atraso (ms)" : unit == 1 ? "Atraso (amostras)" : "Atraso (tempos)"));
    host.names->openValue(host.names->getParentComponent()->getMouseXYRelative(), caption, {{{}, unit == 2 ? juce::String(now, 3) : juce::String(juce::roundToInt(now))}},
                          [safe = self_, insert, input, each](const juce::String& typed, int) {
                              if (safe == nullptr) return;
                              const double seconds = juce::jlimit(-static_cast<double>(zest::kMaxTrackDelay), static_cast<double>(zest::kMaxTrackDelay), typed.replaceCharacter(',', '.').getDoubleValue() * each);
                              safe->edit([&] { (input ? safe->insertAt(insert).inputDelay : safe->insertAt(insert).delay) = seconds; });
                          });
}
