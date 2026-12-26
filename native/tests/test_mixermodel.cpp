// O mixer do projeto: controles, arquivo, projetos antigos e o que cada comando faz com os canais.
#include "../app/Arrange.hpp"
#include "../app/MixerTools.hpp"
#include <cstdio>

void check(bool ok, const char* what);

namespace {
using Routes = std::vector<zest::Route>;
bool near(double a, double b, double by = 0.0005) { return std::abs(a - b) < by; }
juce::File temporary(const char* name) { return juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name); }
juce::String text(const MixerInsert& insert) { return juce::JSON::toString(insertState(insert), true); }
int add(Project& p, int insert, zest::EffectType type) {
    p.insert(insert).add(makeSlot(type));
    return p.insert(insert).slots.back().id;
}

/** Os controles andam pela posição do botão; o canal guarda o ganho e a frequência. */
void testControls() {
    MixerInsert strip;
    check(near(*stripValue(strip, zest::kStripVolume), 1) && setStripValue(strip, zest::kStripVolume, 1.25f) && near(strip.volume, kMaxVolume, 0.001),
          "mixer: 125% no botão de volume");
    check(setStripValue(strip, zest::kStripEqFrequency + 1, 1) && near(strip.eq[1].frequency, 16000, 1) && near(*stripValue(strip, zest::kStripEqFrequency + 1), 1),
          "mixer: a frequência do equalizador anda pela posição");
    check(setStripValue(strip, zest::kStripOn, 0) && strip.muted && near(*stripValue(strip, zest::kStripOn), 0), "mixer: a chave de mudo é um controle");
    check(!stripValue(strip, zest::kStripRoute + 3) && setStripValue(strip, zest::kStripRoute, 0.5f) && near(strip.routes[0].level, zest::volumeGain(0.5f)),
          "mixer: só um envio que existe tem botão");
    float low = 0, high = 0;
    check(stripRange(zest::kStripEqGain, low, high) && near(low, -18) && near(high, 18) && !stripRange(50, low, high), "mixer: a faixa de cada controle");
}

void testPlaces() {
    MixerInsert strip;
    strip.put(4, makeSlot(zest::EffectType::Delay));
    check(strip.slots.size() == 5 && strip.freePlace() == 0 && strip.hasEffects() && strip.places == kFirstPlaces, "efeitos: um lugar no meio, com os de cima vazios");
    strip.add(makeSlot(zest::EffectType::Reverb));
    check(strip.slots[0].type == zest::EffectType::Reverb && strip.freePlace() == 1, "efeitos: o próximo entra no primeiro vazio");
    const auto copy = copyOf(strip);
    check(copy.slots[0].id != strip.slots[0].id && copy.slots[1].id == 0 && copy.slots[4].type == zest::EffectType::Delay, "efeitos: a cópia do canal tem ids próprios");
    strip.clear(4);
    check(strip.slots.size() == 1, "efeitos: os vazios do fim não ficam na lista");
    for (int i = 0; i < 30; ++i) strip.add(makeSlot(zest::EffectType::Filter));
    check(strip.slots.size() == zest::kSlots && strip.freePlace() == -1 && strip.places == zest::kSlots, "efeitos: 25 lugares e nenhum a mais");
}

/** Um canal com tudo diferente do padrão volta igual do arquivo. */
void testFile() {
    Project p = Project::blank();
    p.strips = 40;
    auto& strip = p.insert(33);
    strip.name = "Voz";
    strip.volume = 1.5f;
    strip.pan = -0.25f;
    strip.muted = strip.locked = strip.invert = strip.swap = strip.divider = strip.armed = true;
    strip.separation = 0.4f;
    strip.eq = {{{3, 120, 0.4f}, {-7, 2200, 0.8f}, {5, 9000, 0.1f}}};
    strip.put(2, makeSlot(zest::EffectType::Compressor));
    strip.slots[2].sidechain = 4;
    strip.slots[2].mix = 0.6f;
    strip.slots[2].on = false;
    strip.slots[2].locked = true;
    strip.slots[2].name = "Aperta";
    strip.slots[2].colour = 0xff112233;
    strip.places = 14;
    strip.effectsOn = false;
    strip.routes = {{0, 0}, {20, 0.7f, true}};
    strip.delay = 0.012;
    strip.bypass = zest::LatencyBypass::Live;
    strip.input = {2, 3};
    strip.pickup = zest::Pickup::Effects;
    strip.listen = MixerInsert::Listen::On;
    strip.inputDelay = -0.004;
    strip.placeTakes = strip.deviceWaits = false;
    strip.device = 1;
    strip.colour = 0xff445566;
    strip.icon = "voz";
    strip.dock = MixerInsert::Dock::Right;
    p.insert(zest::kCurrent).add(makeSlot(zest::EffectType::Limiter));
    p.currentInsert = 33;
    p.automaticDelay = p.lateAutomation = false;
    const auto file = temporary("zest-mixer.zestproj");
    Project back;
    juce::String warning;
    check(p.save(file).wasOk() && back.load(file, &warning).wasOk() && warning.isEmpty() && text(back.insert(33)) == text(strip), "arquivo: um canal inteiro vai e volta");
    check(!back.insert(33).armed && back.strips == 40 && back.currentInsert == 33 && !back.automaticDelay && !back.lateAutomation
              && back.insert(zest::kCurrent).slots.size() == 1 && back.insert(0).routes.empty() && back.insert(0).device == 0,
          "arquivo: o resto do mixer também, e nada fica armado");
    check(back.insertName(33) == "Voz" && back.insertName(5) == "Insert 5" && back.insertName(0) == "Master", "arquivo: o nome padrão não é guardado");
    file.deleteFile();
}

/** Um projeto da versão 12, com saída, envios, EQ de três ganhos, automações e controladores em ganho. */
void testOlderFile() {
    Project p = Project::blank();
    const auto file = temporary("zest-mixer-12.zestproj");
    p.save(file);
    auto data = juce::JSON::parse(file.loadFileAsString());
    auto* root = data.getDynamicObject();
    root->setProperty("version", 12);
    root->setProperty("strips", 9);
    const auto old = juce::JSON::parse(R"([
        {"name": "Master", "volume": 0.5, "output": 0},
        {"name": "Insert 1", "volume": 0.5, "output": 3, "sends": [[4, 0.5, true], [3, 0.25, false]], "eq": [6, 0, -3]},
        {"name": "Baixo", "slots": [{"type": "compressor", "sidechain": 1, "params": {}}]},
        {"name": "Grupo"}, {"name": "Insert 4"}])");
    root->setProperty("inserts", old);
    root->setProperty("automation", juce::JSON::parse(R"([[1, -1, 0, [[0, 0.5], [16, 1]]], [1, -1, 1, [[0, -0.5]]]])"));
    // [controlador, destino, canal, extra, de, até]: o Master, um envio e o grave do EQ
    root->setProperty("midiLinks", juce::JSON::parse(R"([[1, 0, 0, 0, 0, 0, false], [2, 8, 1, 0, 0, 0, false], [3, 7, 1, 0, 0, 0, false]])"));
    file.replaceWithText(juce::JSON::toString(data));
    Project back;
    juce::String warning;
    check(back.load(file, &warning).wasOk() && warning.isEmpty() && back.strips == 9, "projeto antigo: abre sem avisos");
    check(back.insert(1).routes == Routes{{3, 1.25f}, {4, 0.5f, true}} && back.insert(0).routes.empty() && back.insert(2).routes == Routes{{0}},
          "projeto antigo: a saída e os envios viram ligações, e as repetidas se somam");
    check(back.insert(1).name.isEmpty() && back.insert(2).name == "Baixo" && back.insert(0).name.isEmpty() && near(back.insert(1).volume, 0.5) && back.insert(0).device == 0,
          "projeto antigo: o nome padrão continua sendo o padrão");
    check(near(zest::eqLevel(back.insert(1).eq, 30), 6, 0.3) && near(zest::eqLevel(back.insert(1).eq, 15000), -3, 0.3) && near(zest::eqLevel(back.insert(1).eq, 1000), 0, 0.5),
          "projeto antigo: o equalizador soa igual");
    check(back.automation.size() == 2 && near(back.automation[0].points[0].value, zest::volumeKnob(0.5f)) && near(back.automation[0].points[1].value, 1)
              && near(back.automation[1].points[0].value, -0.5),
          "projeto antigo: a automação de volume passa para a posição do botão");
    const auto links = back.midiLinks;
    check(links.size() == 3 && links[0].target == MidiLink::Strip && links[0].channel == 0 && links[0].extra == zest::kStripVolume
              && links[1].extra == zest::kStripRoute + 4 && links[2].extra == zest::kStripEqGain,
          "projeto antigo: os controladores acham os controles novos");
    check(back.applyController(2, 1) && near(back.insert(1).routeTo(4)->level, 1) && back.applyController(1, 1) && near(back.insert(0).volume, 1.25),
          "projeto antigo: e andam na faixa de antes");
    file.deleteFile();
}

/** Mudar um canal de lugar leva tudo o que aponta para ele. */
void testRenumbering() {
    Project p = Project::blank();
    p.channels[0].config.insert = 3;
    p.insert(3).name = "Voz";
    p.insert(2).routes = {{3}};
    p.insert(4).routes = {{0}, {3, 0.5f}};
    const int comp = add(p, 4, zest::EffectType::Compressor), delay = add(p, 3, zest::EffectType::Delay);
    p.insert(4).slots[0].sidechain = 3;
    p.tracks[5].mode = TrackInfo::Audio;
    p.tracks[5].target = 3;
    p.automation = {{3, 0, zest::kStripVolume, {{0, 1}}}, {4, 0, zest::kStripRoute + 3, {{0, 1}}}, {3, delay, 0, {{0, 1}}}, {4, comp, 0, {{0, -20}}}};
    p.automation[3].others = {{3, 0, zest::kStripPan}};
    p.midiLinks = {{1, MidiLink::Strip, 3, zest::kStripPan}, {2, MidiLink::Strip, 4, zest::kStripRoute + 3}, {3, MidiLink::EffectParam, delay, 0}, {4, MidiLink::EffectParam, comp, 0}};
    p.currentInsert = 3;
    Project q = p;
    check(mixer::insert(q, 2, 2) == 2 && q.strips == 18 && q.insert(5).name == "Voz" && q.insert(3).name.isEmpty() && q.channels[0].config.insert == 5
              && q.tracks[5].target == 5 && q.currentInsert == 5,
          "mixer: dois canais novos no meio empurram os outros");
    check(q.insert(4).routes == Routes{{5}} && q.insert(6).routes == Routes{{0}, {5, 0.5f}} && q.insert(6).slots[0].sidechain == 5, "mixer: as ligações acompanham");
    check(q.automation[0].insert == 5 && q.automation[1].param == zest::kStripRoute + 5 && q.automation[2].insert == 5 && q.automation[2].slot == delay
              && q.automation[3].others[0].insert == 5 && q.midiLinks[0].channel == 5 && q.midiLinks[1].extra == zest::kStripRoute + 5 && q.midiLinks[1].channel == 6,
          "mixer: as automações e os controladores também");

    mixer::remove(p, {3});
    check(p.strips == 15 && p.channels[0].config.insert == 0 && p.tracks[5].mode == TrackInfo::Free && p.currentInsert == 3, "mixer: apagado o canal, quem tocava nele fica sem nenhum");
    check(p.insert(2).routes == Routes{{0}} && p.insert(3).routes == Routes{{0}} && p.insert(3).slots[0].sidechain == -1, "mixer: quem só saía por ele volta para o Master");
    check(p.automation.size() == 1 && p.automation[0].insert == 3 && p.automation[0].slot == comp && p.automation[0].others.empty() && p.midiLinks.size() == 1
              && p.midiLinks[0].channel == comp,
          "mixer: as automações e os controladores dele saem juntos");
    mixer::remove(p, {0, zest::kCurrent});
    check(p.strips == 15 && p.insert(0).device == 0, "mixer: o Master e o Atual não são apagados");
    check(mixer::insert(p, 1, 9999) == zest::kInserts - 16 && p.strips == zest::kInserts - 1 && mixer::insert(p, 1) == 0, "mixer: no máximo 500 canais");
}

void testMoving() {
    Project p = Project::blank();
    p.strips = 5;
    for (int i = 1; i <= 5; ++i) p.insert(i).name = juce::String(i);
    const auto order = [&p] {
        juce::String out;
        for (int i = 1; i <= p.strips; ++i) out << p.insert(i).name;
        return out;
    };
    mixer::Chosen which{4};
    check(mixer::move(p, which, -1) && order() == "12435" && which == mixer::Chosen{3}, "mixer: um canal troca com o vizinho");
    which = {1, 2, 5};
    check(mixer::move(p, which, -1) && order() == "12453" && which == mixer::Chosen{1, 2, 4}, "mixer: quem já está na ponta segura os que vêm atrás");
    which = {1, 2};
    check(mixer::move(p, which, 1) && order() == "41253" && which == mixer::Chosen{2, 3}, "mixer: vários andam juntos");
    p.insert(2).dock = MixerInsert::Dock::Left; // o "1"
    which = {3};
    check(mixer::move(p, which, -1) && order() == "21453" && which == mixer::Chosen{1}, "mixer: o vizinho é o do mesmo painel");
    which = {2};
    check(!mixer::move(p, which, -1) && !mixer::move(p, which, 1) && order() == "21453", "mixer: sozinho no painel, não anda");
    check(mixer::docked(p, MixerInsert::Dock::Left) == mixer::Chosen{2} && mixer::docked(p, MixerInsert::Dock::Middle) == mixer::Chosen{1, 3, 4, 5}, "mixer: quem está em cada painel");
}

void testGroups() {
    Project p = Project::blank();
    mixer::group(p, {2, 3, 4}, "Drums", 0xff2288cc);
    check(p.insert(2).divider && !p.insert(3).divider && !p.insert(4).divider && p.insert(5).divider && p.insert(3).name == "Drums" && p.insert(4).colour == 0xff2288cc,
          "grupo: divisores em volta e o mesmo nome");
    check(mixer::groupOf(p, 3) == mixer::Chosen{2, 3, 4} && mixer::groupOf(p, 1) == mixer::Chosen{1} && mixer::groupOf(p, 6).size() == 12, "grupo: vai de um divisor ao outro");
    p.insert(3).colour = 0xffaa0000;
    mixer::paintGroup(p, 3);
    check(p.insert(2).colour == 0xffaa0000 && p.insert(4).colour == 0xffaa0000 && p.insert(5).colour == 0, "grupo: a cor de um em todos");
    mixer::submix(p, 7, {7, 8, 9}, "Bus", 0);
    check(p.insert(7).name == "Bus master" && p.insert(8).name == "Bus" && p.insert(8).routes == Routes{{7}} && p.insert(9).routes == Routes{{7}} && p.insert(7).routes == Routes{{0}},
          "submix: os outros saem pelo escolhido, e ele pelo Master");
    mixer::gradient(p, {10, 11, 12}, 0xff000000, 0xff80ff40);
    check(p.insert(10).colour == 0xff000000 && p.insert(11).colour == 0xff408020 && p.insert(12).colour == 0xff80ff40, "grupo: uma cor que vai mudando");
}

void testLinks() {
    using mixer::Link;
    Project p = Project::blank();
    check(mixer::connect(p, 1, 5, Link::Send, false) && p.insert(1).routes == Routes{{0}, {5}}, "ligação: um envio novo em 100%, ao lado do Master");
    check(mixer::connect(p, 1, 6, Link::Send, true) && p.insert(1).routes == Routes{{6}}, "ligação: só para aquele canal");
    check(!mixer::connect(p, 6, 1, Link::Send, false) && !mixer::canReach(p, 6, 1) && !mixer::canReach(p, 0, 1) && !mixer::canReach(p, 1, 1), "ligação: o som não pode voltar");
    check(mixer::connect(p, 2, 6, Link::Key, false) && near(p.insert(2).routeTo(6)->level, 0) && mixer::connect(p, 2, 6, Link::Send, false) && near(p.insert(2).routeTo(6)->level, 1),
          "ligação: só o controle, e depois o som");
    p.insert(2).routeTo(6)->level = 0.5f;
    check(mixer::connect(p, 2, 6, Link::Send, true) && p.insert(2).routes == Routes{{6, 0.5f}}, "ligação: o nível que já estava continua");
    check(mixer::sources(p, 6) == mixer::Chosen{1, 2} && mixer::targets(p, 2) == mixer::Chosen{6}, "ligação: quem manda e para quem");
    mixer::unrouteInto(p, {6});
    check(p.insert(1).routes.empty() && p.insert(2).routes.empty(), "ligação: soltar quem manda para ele");
    mixer::resetRoutes(p, {1, 2, 0});
    check(p.insert(1).routes == Routes{{0}} && p.insert(0).routes.empty(), "ligação: de volta só para o Master");
}

void testSolo() {
    Project p = Project::blank();
    p.strips = 6;
    p.insert(2).routes = {{4}};
    p.insert(1).routes = {{2}};
    p.insert(6).locked = true;
    const auto sounding = [&p] {
        juce::String out;
        for (int i = 0; i <= p.strips; ++i)
            if (!p.insert(i).muted) out << i;
        return out;
    };
    mixer::solo(p, {2}, false);
    check(sounding() == "0246" && mixer::isSolo(p, {2}, false) && !mixer::isSolo(p, {3}, false), "solo: o canal, o caminho dele até a saída e os travados");
    mixer::solo(p, {2}, true);
    check(sounding() == "01246", "solo com quem manda som para ele");
    mixer::solo(p, {2}, true);
    check(sounding() == "0123456", "o mesmo solo de novo liga todos");
    mixer::solo(p, {3, 5}, false);
    check(sounding() == "0356", "solo de vários");
}

void testUnused() {
    Project p = Project::blank();
    for (auto& c : p.channels) c.config.insert = 1;
    p.insert(3).name = "Vazio";
    add(p, 4, zest::EffectType::Reverb);
    p.insert(5).routes = {{6}};
    p.insert(7).input = {0, 0};
    p.tracks[2].mode = TrackInfo::Audio;
    p.tracks[2].target = 8;
    p.insert(9).volume = 0.5f;
    check(mixer::unused(p, false) == mixer::Chosen{2, 9, 10, 11, 12, 13, 14, 15, 16}, "limpar: só os que ninguém tocou");
    check(mixer::unused(p, true) == mixer::Chosen{2, 3, 4, 9, 10, 11, 12, 13, 14, 15, 16}, "limpar: e também os que têm nome ou efeito, mas nenhum som");
    const int id = p.insert(4).slots[0].id;
    p.insert(4).divider = true;
    p.insert(4).routes = {{6, 0.5f}};
    p.insert(4).pan = 0.5f;
    p.automation = {{4, id, 0, {{0, 1}}}};
    p.midiLinks = {{1, MidiLink::EffectParam, id, 0}};
    mixer::reset(p, {4});
    check(!p.insert(4).hasEffects() && near(p.insert(4).pan, 0) && !p.insert(4).divider && p.insert(4).routes == Routes{{6, 0.5f}} && p.automation.empty() && p.midiLinks.empty(),
          "voltar ao padrão: tudo menos as ligações");
}

void testEffects() {
    Project p = Project::blank();
    const int a = add(p, 1, zest::EffectType::Reverb), b = add(p, 1, zest::EffectType::Delay);
    const auto ids = [&p] {
        std::vector<int> out;
        for (const auto& s : p.insert(1).slots) out.push_back(s.id);
        return out;
    };
    mixer::swapPlaces(p, 1, 0, 4);
    check(ids() == std::vector<int>{0, b, 0, 0, a}, "efeitos: troca com um lugar vazio");
    mixer::swapPlaces(p, 1, 4, 0);
    check(ids() == std::vector<int>{a, b}, "efeitos: e volta");
    check(mixer::openPlace(p, 1, 1) && ids() == std::vector<int>{a, 0, b} && p.insert(1).places == 11, "efeitos: um lugar novo empurra os de baixo");
    p.automation = {{1, a, 0, {{0, 1}}}, {1, b, 0, {{0, 1}}}};
    p.midiLinks = {{1, MidiLink::EffectParam, a, 0}};
    mixer::closePlace(p, 1, 0);
    check(ids() == std::vector<int>{0, b} && p.insert(1).places == 10 && p.automation.size() == 1 && p.midiLinks.empty(), "efeitos: tirar o lugar leva a automação do efeito");
    mixer::removeEffect(p, 1, 1);
    check(ids().empty() && p.automation.empty() && p.insert(1).places == 10, "efeitos: tirar o efeito deixa o lugar");
}

void testRackLinks() {
    Project p = Project::blank();
    p.channels.resize(1);
    for (const char* name : {"Kick", "Clap", "Hat"}) {
        rack::add(p, zest::Instrument::Kick);
        p.channels.back().name = name;
        p.channels.back().config.insert = 0;
    }
    p.channels[2].colour = 0xff336699;
    check(mixer::route(p, {1, 2}, 14, false) && p.insert(14).name == "Kick" && p.insert(14).colour == 0 && mixer::channelsOf(p, 14) == std::vector<int>{1, 2},
          "rack: vários canais num insert, que ganha o nome do primeiro");
    check(mixer::route(p, {3}, 14, false) && p.insert(14).name == "Kick" && mixer::channelsOf(p, 14).size() == 3, "rack: um insert com nome continua com o dele");
    check(mixer::route(p, {1, 2, 3}, 15, true) && p.strips == 17 && p.insert(16).name == "Clap" && p.insert(16).colour == 0xff336699 && p.channels[3].config.insert == 17,
          "rack: um insert para cada canal, com o nome e a cor");
    check(!mixer::route(p, {1, 2, 3}, zest::kInserts - 1, true) && p.channels[3].config.insert == 17, "rack: sem lugar para todos, nada muda");
}
} // namespace

void testMixerModel() {
    testControls();
    testPlaces();
    testFile();
    testOlderFile();
    testRenumbering();
    testMoving();
    testGroups();
    testLinks();
    testSolo();
    testUnused();
    testEffects();
    testRackLinks();
}
