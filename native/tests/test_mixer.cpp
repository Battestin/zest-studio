// O mixer com o mouse e o teclado de mentira: canais, escolha, ligações, efeitos, equalizador e as medidas das disposições.
#include "piano_bench.hpp"
#include "../app/EffectWindow.hpp"
#include "../app/Mixer.hpp"
#include "../app/MixerInspector.hpp"
#include "../app/MixerPlan.hpp"

using mixer::Part;
using Zone = MixerInspector::Zone;

namespace {
/** Um mixer do tamanho em que ele abre, com 16 canais, o inspetor à direita e nada escolhido além do Master. */
struct Desk {
    Project project;
    History history;
    juce::Component room;
    NameBox names;
    std::unique_ptr<Mixer> made;
    std::vector<std::pair<int, bool>> armings, effects; // o que foi pedido para armar e para abrir
    int saved = 0, orders = 0;

    Desk() {
        for (const char* key : {"mixer.extra", "mixer.cabos", "mixer.lista.compacta", "mixer.inspetor", "mixer.linhas", "mixer.painel.esquerda", "mixer.painel.direita", "mixer.eq.faders"}) prefs::set(key, true);
        for (const char* key : {"mixer.ondas", "mixer.nomes.alto", "mixer.inspetor.esquerda", "mixer.eq", "mixer.toques"}) prefs::set(key, false);
        prefs::set("mixer.disposicao", static_cast<int>(mixer::Layout::Wide));
        prefs::set("mixer.proporcao", 460);
        project = Project::blank();
        made = std::make_unique<Mixer>(project);
        view().onCheckpoint = [this] {
            ++saved;
            history.checkpoint(project);
        };
        view().onChannelsChanged = [this] { ++orders; };
        view().host.names = &names;
        view().host.arm = [this](int insert, bool on) {
            armings.emplace_back(insert, on);
            project.insert(insert).armed = on;
        };
        view().host.effectOpen = [](int) { return false; };
        view().host.showEffect = [this](int slot, bool open) { effects.emplace_back(slot, open); };
        room.setSize(1600, 600);
        room.addAndMakeVisible(view());
        room.addChildComponent(names);
        view().setBounds(0, 0, 1502, 465);
        view().refresh();
    }
    Mixer& view() { return *made; }
    MixerInspector& inspector() { return made->inspector(); }
    MixerInsert& insert(int i) { return project.insert(i); }
    juce::Point<int> at(int insert, Part part) { return view().pointFor(insert, part); }
    void press(int insert, Part part, juce::ModifierKeys mods = kLeft) { click(view(), at(insert, part), mods); }
    juce::Point<int> on(Zone zone, int index = 0) { return inspector().areaOf({zone, index}).getCentre(); }
    void undo() {
        history.undo(project);
        view().refresh();
    }
    bool key(int code, int mods = 0) { return view().keyPressed(juce::KeyPress(code, juce::ModifierKeys(mods), 0)); }
};
const juce::ModifierKeys kCtrl(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier), kShift(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier),
    kAlt(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier),
    kPick(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier);
constexpr int C = juce::ModifierKeys::ctrlModifier, S = juce::ModifierKeys::shiftModifier, A = juce::ModifierKeys::altModifier;

void testStrips() {
    Desk desk;
    desk.press(3, Part::Name);
    check(desk.view().selected() == 3 && desk.saved == 0, "mixer: clicar no nome escolhe o canal, sem passo no desfazer");

    const auto cap = desk.at(3, Part::Fader);
    dragTo(desk.view(), cap, cap.translated(0, 30));
    const float lowered = desk.insert(3).volume;
    check(lowered < 0.9f && lowered > 0.05f && desk.saved == 1, "mixer: arrastar o fader baixa o volume, um desfazer por arraste");
    desk.press(3, Part::Fader, kAlt);
    check(near(desk.insert(3).volume, 1), "mixer: Alt + clique volta o volume a 100%");
    const auto pan = desk.at(3, Part::Pan);
    dragTo(desk.view(), pan, pan.translated(0, -40));
    check(desk.insert(3).pan > 0.05f, "mixer: arrastar o pan para cima leva para a direita");
    const float coarse = desk.insert(3).pan;
    desk.press(3, Part::Pan, kAlt);
    dragTo(desk.view(), pan, pan.translated(0, -40), kCtrl);
    check(desk.insert(3).pan > 0 && desk.insert(3).pan < coarse * 0.5f, "mixer: com Ctrl, o ajuste é mais fino");

    desk.press(3, Part::Phase);
    desk.press(3, Part::Swap);
    check(desk.insert(3).invert && desk.insert(3).swap, "mixer: inverter a fase e trocar os lados");
    desk.press(3, Part::Lamp);
    check(desk.insert(3).muted, "mixer: a luz cala o canal");
    desk.press(3, Part::Lamp);
    desk.press(3, Part::Lamp, kRight);
    check(!desk.insert(3).muted && desk.insert(2).muted && desk.insert(5).muted && !desk.insert(0).muted, "mixer: o botão direito na luz deixa só ele, com o Master");
    desk.press(3, Part::Lamp, kRight);
    check(!desk.insert(2).muted && !desk.insert(5).muted, "mixer: de novo, todos voltam");
    desk.press(5, Part::Lamp, kShift);
    desk.press(3, Part::Lamp, kCtrl);
    check(desk.insert(5).locked && !desk.insert(5).muted && desk.insert(4).muted, "mixer: um canal travado fica fora do solo dos outros");
    desk.press(3, Part::Arm);
    check(desk.armings.size() == 1 && desk.armings[0] == std::pair<int, bool>{3, true}, "mixer: a bolinha arma o canal para gravar");
    desk.undo();
    check(!desk.insert(4).muted, "mixer: desfazer o solo");
}

void testChoosing() {
    Desk desk;
    desk.press(2, Part::Name);
    for (const int i : {4, 5}) desk.press(i, Part::Name, kPick);
    check(desk.view().chosen() == std::vector<int>({2, 4, 5}), "mixer: Ctrl + Shift + clique escolhe vários");
    const auto cap = desk.at(4, Part::Fader);
    dragTo(desk.view(), cap, cap.translated(0, 25));
    check(desk.insert(2).volume < 0.95f && near(desk.insert(2).volume, desk.insert(4).volume) && near(desk.insert(5).volume, desk.insert(4).volume) && near(desk.insert(3).volume, 1),
          "mixer: os faders dos escolhidos andam juntos");
    desk.press(7, Part::Name);
    check(desk.view().chosen() == std::vector<int>({7}), "mixer: um clique simples volta a escolher um só");
    check(desk.key(juce::KeyPress::rightKey) && desk.view().selected() == 8 && desk.key(juce::KeyPress::leftKey) && desk.view().selected() == 7, "mixer: as setas passam pelos canais");

    desk.insert(7).name = "Baixo";
    desk.key(juce::KeyPress::leftKey, A);
    check(desk.insert(6).name == "Baixo" && desk.view().selected() == 6 && desk.orders == 1, "mixer: Alt + seta leva o canal para o lado");
    desk.key('A', C);
    check(desk.view().chosen().size() == static_cast<size_t>(desk.project.strips) + 1, "mixer: Ctrl + A escolhe todos");
    desk.press(6, Part::Name);
    desk.key(juce::KeyPress::F2Key);
    check(desk.names.isVisible(), "mixer: F2 abre a caixa do nome");
}

void testLinks() {
    Desk desk;
    desk.press(2, Part::Name);
    desk.press(5, Part::Send);
    check(desk.insert(2).routeTo(5) != nullptr && desk.insert(2).routeTo(0) != nullptr, "mixer: a seta do canal 5 recebe também o 2");
    const auto knob = desk.at(5, Part::Send);
    dragTo(desk.view(), knob, knob.translated(0, 60));
    check(desk.insert(2).routeTo(5)->level < 0.95f, "mixer: ligado, a seta vira o botão do envio");
    const float level = desk.insert(2).routeTo(5)->level;
    desk.press(5, Part::Name);
    desk.press(2, Part::Send);
    check(desk.insert(5).routeTo(2) == nullptr, "mixer: uma ligação que daria a volta não entra");
    desk.press(2, Part::Name);
    desk.press(5, Part::Caret);
    check(desk.insert(2).routeTo(5) == nullptr, "mixer: a setinha em cima do botão desliga o envio");
    desk.undo();
    check(desk.insert(2).routeTo(5) != nullptr && near(desk.insert(2).routeTo(5)->level, level), "mixer: desfazer traz a ligação com o nível dela");
    const auto menu = [&](MenuBuilder& m) { desk.view().fillRouting(m, 9); };
    check(pick(menu, "Mandar só para este canal") && desk.insert(2).routes.size() == 1 && desk.insert(2).routes[0].to == 9, "mixer: mandar só para um canal tira os outros destinos");

    Project song = Project::blank();
    Mixer other(song);
    check(other.createReturn(1) && song.insert(1).routes.size() == 2, "mixer: criar um retorno liga o canal a ele");
    const int back = song.insert(1).routes.back().to;
    const auto& slots = song.insert(back).slots;
    check(song.insertName(back) == "Retorno" && !slots.empty(), "mixer: o retorno tem nome e um reverb");
    const auto& info = zest::effectInfo(slots[0].type);
    bool wet = false;
    for (int p = 0; p < info.count; ++p)
        if (juce::String(info.params[p].key) == "mix") wet = near(slots[0].params[static_cast<size_t>(p)], info.params[p].max);
    check(wet && other.createReturn(2) && song.insert(2).routeTo(back) != nullptr && !other.createReturn(1), "mixer: o segundo canal usa o mesmo retorno, e repetir não faz nada");
}

void testEffects() {
    Desk desk;
    using zest::EffectType;
    desk.press(3, Part::Name);
    desk.view().addEffect(makeSlot(EffectType::Delay));
    desk.view().addEffect(makeSlot(EffectType::Chorus));
    auto& slots = desk.insert(3).slots;
    check(slots.size() == 2 && slots[0].type == EffectType::Delay && desk.effects.size() == 2 && desk.effects[1] == std::pair<int, bool>{slots[1].id, true}, "mixer: pôr um efeito abre a janela dele");
    click(desk.inspector(), desk.on(Zone::Lamp, 0));
    check(!slots[0].on, "mixer: a luz do efeito desliga");
    click(desk.inspector(), desk.on(Zone::Name, 1));
    check(desk.effects.size() == 3 && desk.effects.back().first == slots[1].id, "mixer: clicar no nome do efeito abre a janela");
    const auto mix = desk.on(Zone::Mix, 1);
    dragTo(desk.inspector(), mix, mix.translated(0, 100));
    check(slots[1].mix < 0.95f, "mixer: o botão do efeito diminui a mistura");
    dragTo(desk.inspector(), desk.on(Zone::Name, 0), desk.on(Zone::Name, 1));
    check(slots[0].type == EffectType::Chorus && slots[1].type == EffectType::Delay, "mixer: arrastar o nome troca os efeitos de lugar");
    desk.key('1');
    check(!desk.insert(3).slots[0].on, "mixer: a tecla 1 desliga o primeiro efeito");
    desk.press(3, Part::Effects);
    check(!desk.insert(3).effectsOn, "mixer: o botão FX desliga todos de uma vez");
    for (int i = 0; i < 30; ++i) desk.view().addEffect(makeSlot(EffectType::Tremolo));
    check(desk.insert(3).slots.size() == zest::kSlots, "mixer: no máximo 25 efeitos");
}

void testEqualiser() {
    Desk desk;
    prefs::set("mixer.eq", true);
    desk.made = std::make_unique<Mixer>(desk.project);
    desk.room.addAndMakeVisible(desk.view());
    desk.view().setBounds(0, 0, 1502, 465);
    desk.view().refresh();
    desk.view().select(3);
    const auto gain = desk.on(Zone::Gain, 1);
    dragTo(desk.inspector(), gain, gain.translated(0, -20));
    check(desk.insert(3).eq[1].gain > 3 && near(desk.insert(3).eq[0].gain, 0), "mixer: o fader do equalizador levanta a faixa dele");
    const float before = desk.insert(3).eq[2].frequency;
    const auto turnTo = desk.on(Zone::Frequency, 2);
    dragTo(desk.inspector(), turnTo, turnTo.translated(0, 50));
    check(desk.insert(3).eq[2].frequency < before, "mixer: e o botão muda a frequência");
    prefs::set("mixer.eq", false);
}

void testWindow() {
    Project song = Project::blank();
    History past;
    auto& insert = song.insert(6);
    insert.put(0, makeSlot(zest::EffectType::Compressor));
    const int id = insert.slots[0].id;
    EffectView view(song, id);
    int moves = 0, edits = 0;
    view.onCheckpoint = [&] { past.checkpoint(song); };
    view.onMoved = [&](const MidiLink& link, float) { moves += link.target == MidiLink::EffectParam && link.channel == id ? 1 : 0; };
    view.onEdited = [&] { ++edits; };
    view.setSize(view.size().x, view.size().y);
    auto* knob = view.knob(0);
    check(knob != nullptr, "efeito: há um botão por parâmetro");
    if (knob == nullptr) return;
    const float was = insert.slots[0].params[0];
    turn(*knob, (knob->getMinimum() + knob->getMaximum()) / 2);
    check(moves > 0 && !near(song.insert(6).slots[0].params[0], was), "efeito: girar o botão muda o parâmetro");
    past.undo(song);
    view.refresh();
    check(near(song.insert(6).slots[0].params[0], was) && near(static_cast<float>(knob->getValue()), was), "efeito: desfazer volta o botão");
    const auto keys = [&](MenuBuilder& m) { view.fillKeys(m); };
    const auto first = song.insertName(1);
    check(pick(keys, first.toRawUTF8()) && song.insert(6).slots[0].sidechain == 1 && edits == 1, "efeito: escolher quem comanda o compressor");
    check(pick(keys, "Sem sidechain") && song.insert(6).slots[0].sidechain == -1, "efeito: e tirar");
    song.insert(6).routes = {zest::Route{8, 1}};
    check(!pick(keys, song.insertName(8).toRawUTF8()), "efeito: um canal que recebe deste não pode comandar");
}

/** Os pontos medidos: nada sai do canal nem fica em cima de outra peça, em nenhuma disposição. */
void testPlans() {
    bool inside = true, apart = true;
    for (int l = 0; l < mixer::kLayouts; ++l)
        for (const int height : {380, 465, 620, 940})
            for (const bool extra : {true, false}) {
                mixer::PlanOptions options;
                options.extra = extra;
                const auto p = mixer::planOf(static_cast<mixer::Layout>(l), height, options);
                const juce::Rectangle<int> whole(0, 0, p.width, height);
                std::vector<juce::Rectangle<int>> pieces;
                for (const auto part : {Part::Meter, Part::Lamp, Part::Phase, Part::Swap, Part::Fader, Part::Effects, Part::Clock, Part::Arm, Part::List})
                    if (p.has(part) && !p.area(part).isEmpty()) pieces.push_back(p.area(part));
                for (size_t i = 0; i < pieces.size(); ++i) {
                    inside = inside && whole.contains(pieces[i]);
                    for (size_t k = i + 1; k < pieces.size(); ++k) {
                        const auto both = pieces[i].getIntersection(pieces[k]);
                        if (both.getWidth() <= 3 || both.getHeight() <= 3) continue;
                        apart = false;
                        std::printf("       disposicao %d, altura %d: %s e %s\n", l, height, pieces[i].toString().toRawUTF8(), pieces[k].toString().toRawUTF8());
                    }
                }
            }
    check(inside, "mixer: nas oito disposições, tudo cabe no canal");
    check(apart, "mixer: e nenhuma peça fica em cima de outra");
}
} // namespace

void testMixer() {
    testStrips();
    testChoosing();
    testLinks();
    testEffects();
    testEqualiser();
    testWindow();
    testPlans();
}
