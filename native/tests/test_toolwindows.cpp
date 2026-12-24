// As janelas de ferramentas do piano roll: prévia, aceitar, desistir, dobrar, digitar e lembrar os valores.
#include "piano_bench.hpp"
#include "../app/ToolParts.hpp"
#include "../app/ToolWindows.hpp"

namespace {

/** As mesmas notas, uma a uma. */
bool same(const std::vector<zest::Note>& a, const std::vector<zest::Note>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const zest::Note& x, const zest::Note& y) {
        return near(x.start, y.start) && near(x.length, y.length) && x.key == y.key && near(x.velocity, y.velocity) && near(x.pan, y.pan) && x.colour == y.colour && x.slide == y.slide;
    });
}
template <typename T>
T* part(Bench& b, const char* hint) {
    return b.dialogs.current() == nullptr ? nullptr : hinted<T>(*b.dialogs.current(), hint);
}
bool choose(parts::ListField* field, const char* item) { return field != nullptr && pick(field->fill, item); }
void press(Bench& b, const char* button) {
    for (auto* found : inside<juce::Button>(*b.dialogs.current()))
        if (found->getName() == juce::String::fromUTF8(button) || found->getButtonText() == juce::String::fromUTF8(button)) return found->onClick();
}
void accept(Bench& b) {
    press(b, "Aceitar");
    b.dialogs.close();
}

/** Três notas fora do lugar, com o pattern limpo. */
void loose(Bench& b) {
    b.dialogs.close();
    b.clear();
    b.put(0.3f, 48, 1.4f);
    b.put(4.2f, 52, 1.7f);
    b.put(8, 55, 2);
}

void testOpening(Bench& b) {
    static constexpr std::pair<char, const char*> kAll[] = {{'L', "Articular"}, {'Q', "Quantizar"}, {'U', "Picar"}, {'A', "Arpejar"}, {'S', "Dedilhar"}, {'F', "Flam"},
                                                            {'W', "Garra"}, {'K', "Limitar"}, {'Y', "Virar"}, {'R', "Sortear"}, {'X', "Níveis"}, {'O', "LFO"}};
    loose(b);
    juce::uint32 edits = 7, now = 7;
    b.roll().host.edits = [&now] { return now; };
    b.roll().host.backTo = [&now](juce::uint32 to) { now = to; };
    b.roll().select({1});
    const auto before = b.notes();
    juce::StringArray wrong;
    for (const auto& [key, name] : kAll) {
        const bool opened = b.press(key, kAlt) && b.dialogs.current() != nullptr;
        ++now; // a prévia conta como mudança
        const bool heard = opened && b.dialogs.current()->keyPressed(K(K::escapeKey));
        b.dialogs.close();
        if (!opened || !heard || !same(b.notes(), before) || b.roll().selection() != edit::Selection{1} || now != edits) wrong.add(juce::String::fromUTF8(name));
    }
    check(wrong.isEmpty() && !b.history.canUndo(), ("as 12 ferramentas abrem com Alt e a letra; Esc devolve as notas, sem passo no desfazer " + wrong.joinIntoString(", ")).toRawUTF8());
    b.roll().host.edits = nullptr;
    b.roll().host.backTo = nullptr;
}

void testQuantizer(Bench& b) {
    loose(b);
    const auto before = b.notes();
    b.press('Q', kAlt);
    auto* start = part<FineSlider>(b, "Quanto puxa o começo");
    check(start != nullptr && !same(b.notes(), before), "quantizador: a prévia já mexe nas notas");
    if (start == nullptr) return;
    turn(*start, 1);
    check(near(b.notes()[0].start, 0) && near(b.notes()[1].start, 4), "no máximo, o começo vai para a linha");
    turn(*start, 0);
    check(near(b.notes()[0].start, 0.3f), "o knob conta sempre a partir das notas de antes");
    turn(*start, 1);
    check(choose(part<parts::ListField>(b, "O que fazer com o fim"), "Manter a duração") && near(b.notes()[0].length, 1.4f), "a lista muda o que acontece com a duração");
    accept(b);
    check(near(b.notes()[1].start, 4) && b.history.canUndo(), "Aceitar guarda");
    b.history.undo(b.project);
    b.roll().refresh();
    check(same(b.notes(), before) && !b.history.canUndo(), "e um passo só do desfazer volta tudo");
    b.press('Q', kAlt);
    start = part<FineSlider>(b, "Quanto puxa o começo");
    check(start != nullptr && near(static_cast<float>(start->getValue()), 1), "da próxima vez, os valores aceitos continuam lá");
    press(b, "Restaurar¦ferramenta");
    check(near(static_cast<float>(start->getValue()), 0.5f), "e o botão Restaurar volta aos de fábrica");
    b.dialogs.close();
}

void testFolding(Bench& b) {
    loose(b);
    b.press('R', kAlt);
    auto& window = *b.dialogs.current();
    const auto sections = inside<parts::Section>(window);
    const int full = window.getHeight();
    auto* accept = [&]() -> juce::Button* {
        for (auto* button : inside<juce::Button>(window))
            if (button->getName() == "Aceitar") return button;
        return nullptr;
    }();
    const int below = sections[1]->getY(), at = accept->getY();
    click(*sections[0], {sections[0]->getWidth() - 9, 10});
    check(sections[0]->folded() && window.getHeight() == full - (sections[0]->place().getHeight() - parts::Section::kHeader), "a setinha dobra o quadro e a janela encolhe");
    check(sections[1]->getY() == below - (full - window.getHeight()) && accept->getY() == at - (full - window.getHeight()), "o que está embaixo sobe junto");
    click(*sections[0], {sections[0]->getWidth() - 9, 10});
    check(window.getHeight() == full && sections[1]->getY() == below, "e outro clique abre de novo");
    const auto made = b.notes();
    click(*sections[0], {12, 10});
    check(!sections[0]->folded() && !same(b.notes(), made), "a luz do nome desliga o quadro");
    click(*sections[0], {12, 10});
    check(same(b.notes(), made), "e liga de novo, com o mesmo sorteio");
    auto* dice = inside<parts::SeedButtons>(window).front();
    click(*dice, {30, 10});
    check(!same(b.notes(), made), "o › sorteia outro");
    click(*dice, {5, 10});
    check(same(b.notes(), made), "e o ‹ volta ao de antes");
    b.dialogs.close();
}

void testLimiter(Bench& b) {
    loose(b);
    b.press('K', kAlt);
    auto* keys = inside<parts::RangeKeys>(*b.dialogs.current()).front();
    check(keys->low == 48 && keys->high == 55, "limitador: a faixa começa do tamanho das notas");
    click(*keys, keys->areaOf(62).getCentre().withY(60));
    check(b.notes()[0].key == 50 && b.notes()[2].key == 57, "clicar numa tecla transpõe: a verde é o C5");
    b.dialogs.close();
    check(b.notes()[0].key == 48, "fechar devolve as notas");
}

void testScripts(Bench& b) {
    loose(b);
    b.choose("Repetidor de notas");
    auto* window = b.dialogs.current();
    check(window != nullptr && &window->firstFocus() != window, "script: abre com o teclado no primeiro campo");
    const size_t made = b.notes().size();
    check(made == 12, "repetidor: três repetições de cada nota");
    auto fields = inside<juce::TextEditor>(*window);
    fields[0]->setText("5", false);
    fields[0]->onFocusLost();
    check(b.notes().size() == 18, "digitar um número refaz a prévia");
    auto* knob = hinted<FineSlider>(*window, "Repetições");
    check(knob != nullptr && near(static_cast<float>(knob->getValue()), 5), "e o knob acompanha");
    turn(*knob, 2);
    check(b.notes().size() == 9 && fields[0]->getText() == "2", "girar o knob muda o número");
    fields[0]->setText("999", false);
    fields[0]->onFocusLost();
    check(near(static_cast<float>(knob->getValue()), 100), "um número grande demais fica no limite");
    turn(*knob, 2);
    auto* live = hinted<parts::Lamp>(*window, "Mostra o resultado");
    click(*live, {8, 8});
    check(b.notes().size() == 3, "sem a prévia, as notas ficam como estavam");
    accept(b);
    check(b.notes().size() == 9 && b.history.canUndo(), "mas Aceitar faz assim mesmo");
    b.history.undo(b.project);
    b.roll().refresh();

    b.choose("Selecionar pela força e mais");
    fields = inside<juce::TextEditor>(*b.dialogs.current());
    fields[0]->setText("50", false);
    fields[0]->onFocusLost();
    check(b.roll().selection() == (edit::Selection{1, 2}) && same(b.notes(), std::vector<zest::Note>(b.notes())), "o de escolher marca só as notas que servem");
    accept(b);
    check(b.roll().selection() == (edit::Selection{1, 2}) && !b.history.canUndo(), "e, como não muda nada, não entra no desfazer");
}

void testNoteBox(Bench& b) {
    loose(b);
    b.roll().select({});
    const auto open = [&b] { b.roll().mouseDoubleClick(event(b.roll(), b.at(5, 52), b.at(5, 52), kLeft)); };
    open();
    auto* window = b.dialogs.current();
    check(window != nullptr && window->getHeight() == 295, "propriedades da nota: a janela inteira");
    turn(*part<FineSlider>(b, "Força da nota"), 0.25);
    check(near(b.notes()[1].velocity, 0.25f) && near(b.notes()[0].velocity, 0.8f), "o knob muda só aquela nota");
    auto* start = part<parts::TimeBox>(b, "Início da nota");
    juce::MouseWheelDetails up{};
    up.deltaY = 1;
    start->mouseWheelMove(event(*start, {90, 12}, {90, 12}, {}), up);
    check(near(b.notes()[1].start, juce::roundToInt(4.2f * 24) / 24.0f + 1 / 24.0f), "a roda nos tiques do início anda um tique");
    start->mouseWheelMove(event(*start, {70, 12}, {70, 12}, {}), up);
    start->mouseWheelMove(event(*start, {40, 12}, {40, 12}, {}), up);
    check(near(b.notes()[1].start, juce::roundToInt(4.2f * 24) / 24.0f + 1 / 24.0f + 17), "nos passos, um passo; nos compassos, um compasso");
    click(*part<parts::Lamp>(b, "Slide"), {8, 8});
    check(b.notes()[1].slide, "a luz do triângulo faz a nota virar slide");
    b.dialogs.close();
    check(!b.notes()[1].slide && near(b.notes()[1].velocity, 0.8f) && !b.history.canUndo(), "fechar desfaz tudo");

    b.roll().select({0, 1});
    b.notes()[1].velocity = 0.4f;
    open();
    check(b.dialogs.current()->getHeight() == 152, "com várias escolhidas, a janela só tem os níveis");
    turn(*part<FineSlider>(b, "Força da nota"), 0.5);
    check(near(b.notes()[0].velocity, 0.4f) && near(b.notes()[1].velocity, 0.2f) && near(b.notes()[2].velocity, 0.8f), "e multiplica a força das escolhidas");
    accept(b);
    check(b.history.canUndo(), "Aceitar guarda um passo");
    b.history.undo(b.project);
    b.roll().refresh();
}

void testSignature(Bench& b) {
    loose(b);
    b.press('T', with(kShift, kAlt));
    auto* window = b.dialogs.current();
    check(window != nullptr && window->getWidth() == 156, "Shift+Alt+T abre a mudança de compasso");
    if (window == nullptr) return;
    check(choose(hinted<parts::ListField>(*window, "Numerador"), "3"), "o numerador sai de uma lista");
    accept(b);
    check(b.markers().size() == 1 && b.markers()[0].kind == Marker::Signature && b.markers()[0].a == 3 && b.markers()[0].b == 4, "e Aceitar põe o marcador de 3 por 4");
    b.markers().clear();
    b.roll().refresh();
}
} // namespace

void testToolWindows() {
    auto bench = std::make_unique<Bench>();
    testOpening(*bench);
    testQuantizer(*bench);
    testFolding(*bench);
    testLimiter(*bench);
    testScripts(*bench);
    testNoteBox(*bench);
    testSignature(*bench);
}
