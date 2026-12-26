// As caixas de pergunta do app: aviso, sim ou não, um valor ou um nome. Todas têm o mesmo desenho: o símbolo à
// esquerda, a mensagem (com os nomes em laranja), a luz de "lembrar" e os botões. Enter escolhe o botão aceso, que Tab e
// as setas trocam; a letra sublinhada escolhe direto; Esc desiste.
#pragma once
#include "Dialog.hpp"
#include "I18n.hpp"
#include "Parts.hpp"
#include "Prefs.hpp"

namespace ask {

struct Field {
    juce::String label, value;
    juce::StringArray choices = {}; // com opções, vira uma lista; `value` é a escolhida
};
using Done = std::function<void(const juce::StringArray&)>;

/** Onde as caixas aparecem quando quem pergunta não diz: a janela principal. */
inline juce::Component::SafePointer<juce::Component>& home() {
    static juce::Component::SafePointer<juce::Component> window;
    return window;
}

class Box final : public Dialog {
public:
    struct Shape {
        juce::String title, message;  // já traduzidos; cada "#" da mensagem é trocado por um dos `names`, em laranja
        juce::StringArray names = {}, buttons = {};
        char sign = '?';              // '?', '!' ou 0
        const char* lamp = "";        // a luz embaixo da mensagem
        std::vector<Field> fields = {};
        std::vector<std::pair<juce::String, bool>> marks = {}; // luzes dentro do quadro, uma por linha
        bool stacked = false;         // os botões um embaixo do outro
        bool single = false;          // só uma das luzes de `marks` fica acesa
    };

    explicit Box(const Shape& s) : Dialog(s.title), sign_(s.sign), stacked_(s.stacked), lamp_(s.lamp) {
        write(s.message, s.names);
        for (const auto& f : s.fields) add(f);
        for (const auto& name : s.buttons) {
            auto* b = buttons_.add(new juce::TextButton(name));
            b->getProperties().set("answer", "other");
            b->getProperties().set("letter", !stacked_);
            b->setWantsKeyboardFocus(false);
            b->onClick = [this, which = buttons_.size() - 1] { answer(which); };
            b->onStateChange = [this, which = buttons_.size() - 1] { if (buttons_[which]->isDown()) light(which); };
            addAndMakeVisible(b);
        }
        for (const auto& [name, on] : s.marks) {
            auto* mark = marks_.add(new parts::Lamp(name.toRawUTF8()));
            mark->set(on);
            mark->onClick = [this, mark, single = s.single] {
                if (!single) return mark->set(!mark->on());
                for (auto* other : marks_) other->set(other == mark);
            };
            addAndMakeVisible(mark);
        }
        lamp_.onClick = [this] { lamp_.set(!lamp_.on()); };
        lamp_.colour = juce::Colour(0xffec6f48);
        lamp_.gap = 21;
        if (*s.lamp != 0) addAndMakeVisible(lamp_);
        light(0);
        onEnter = [this] { answer(lit_); };
        onDismiss = [this] { answer(-1); };
        arrange();
    }

    std::function<void(int button)> onAnswer; // -1: fechada sem escolher
    /** Responde como se o botão tivesse sido clicado. */
    void answer(int button) {
        if (answered_) return;
        answered_ = true;
        if (onAnswer) onAnswer(button);
    }
    bool remembered() const { return lamp_.on(); }
    bool marked(int row) const { return marks_[row]->on(); }
    juce::StringArray values() const {
        juce::StringArray all;
        for (const auto* r : rows_) all.add(r->editor != nullptr ? r->editor->getText().trim() : juce::String(r->index));
        return all;
    }
    juce::TextEditor* editor(int row) { return row < rows_.size() ? rows_[row]->editor.get() : nullptr; }
    int buttonCount() const { return buttons_.size(); }

    juce::Component& firstFocus() override {
        for (auto* r : rows_)
            if (r->editor != nullptr) return *r->editor;
        return *this;
    }
    /** Nada passa para a janela de trás enquanto a pergunta está aberta. */
    bool keyPressed(const juce::KeyPress& key) override {
        using juce::KeyPress;
        const bool tab = key.isKeyCode(KeyPress::tabKey), back = key == KeyPress::leftKey || key == KeyPress::upKey || (tab && key.getModifiers().isShiftDown());
        auto* const field = juce::Component::getCurrentlyFocusedComponent();
        if (tab && field != nullptr && isParentOf(field)) field->moveKeyboardFocusToSibling(!back);
        else if (tab || back || key == KeyPress::rightKey || key == KeyPress::downKey) light(lit_ + (back ? -1 : 1));
        else if (key == KeyPress::spaceKey) answer(lit_);
        else if (const int which = lettered(key); which >= 0) answer(which);
        else Dialog::keyPressed(key);
        return true;
    }
    bool keyStateChanged(bool) override { return true; }

    void layout() override { closeButton().setBounds(getWidth() - 24, 4, 21, 21); }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff31373b));
        g.setColour(juce::Colour(0xff21272b));
        g.drawRect(getLocalBounds());
        g.setColour(juce::Colour(0xff3a4044));
        g.fillRect(1, 1, getWidth() - 2, 1);
        g.setColour(juce::Colour(0xffd3d9dd));
        theme::drawWords(g, theme::titles(), title(), 6, 19);
        const juce::Rectangle<int> panel(4, 27, getWidth() - 8, bottom_ - 27);
        g.setColour(juce::Colour(0xff475056));
        g.fillRect(panel);
        g.setColour(juce::Colour(0xff292f33));
        g.drawRect(panel);
        drawSign(g);
        const auto font = letter();
        for (size_t i = 0; i < lines_.size(); ++i) {
            float x = static_cast<float>(left());
            for (const auto& w : lines_[i]) {
                g.setColour(w.lit ? juce::Colour(0xffff9a00) : juce::Colour(0xffdfe8ed));
                theme::drawWords(g, font, w.text, x, 57 + 24 * static_cast<int>(i));
                x += juce::GlyphArrangement::getStringWidth(font, w.text);
            }
        }
        g.setFont(theme::font(11.2f));
        g.setColour(juce::Colour(0xffc7cfd4));
        for (const auto* r : rows_)
            if (r->label.isNotEmpty()) theme::drawText(g, r->label, left(), r->where.getY() - 1, r->where.getX() - left() - 6, r->where.getHeight(), juce::Justification::centredLeft, true);
    }

private:
    struct Word { juce::String text; bool lit; };
    struct Row {
        juce::String label;
        std::unique_ptr<juce::TextEditor> editor;
        std::unique_ptr<parts::ListField> list;
        juce::StringArray choices;
        int index = 0;
        juce::Rectangle<int> where;
    };
    static constexpr int kWidest = 420;
    /** O botão que o Enter aperta, mais claro que os outros. */
    void light(int which) {
        const int count = buttons_.size();
        if (count == 0) return;
        lit_ = (which + count) % count;
        for (int i = 0; i < count; ++i) {
            buttons_[i]->getProperties().set("answer", i == lit_ ? "first" : "other");
            buttons_[i]->repaint();
        }
    }
    /** O botão cujo nome começa pela letra da tecla, ou -1. */
    int lettered(const juce::KeyPress& key) const {
        if (stacked_ || key.getModifiers().isCommandDown()) return -1;
        const auto letter = juce::CharacterFunctions::toUpperCase(key.getTextCharacter());
        for (int i = 0; i < buttons_.size(); ++i)
            if (letter > ' ' && juce::CharacterFunctions::toUpperCase(buttons_[i]->getButtonText()[0]) == letter) return i;
        return -1;
    }
    static juce::Font letter() { return theme::font(12.6f).withHorizontalScale(0.905f); }
    static int widthOf(const juce::String& s) { return juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(letter(), s))); }
    int left() const { return sign_ != 0 ? 95 : 16; }

    /** Parte a mensagem em palavras e as palavras em linhas; os nomes entram no lugar de cada "#". */
    void write(const juce::String& message, const juce::StringArray& names) {
        int name = 0;
        for (const auto& paragraph : juce::StringArray::fromLines(message)) {
            std::vector<Word> line;
            int x = 0;
            const auto put = [&](const juce::String& text, bool lit) {
                // a palavra leva o espaço que vem depois dela
                for (int from = 0; from < text.length();) {
                    int to = text.indexOfChar(from, ' ');
                    to = to < 0 ? text.length() : to + 1;
                    const auto word = text.substring(from, to);
                    const int w = widthOf(word);
                    if (x + widthOf(word.trimEnd()) > kWidest && !line.empty()) lines_.push_back(std::exchange(line, {})), x = 0;
                    if (!line.empty() && line.back().lit == lit) line.back().text += word;
                    else line.push_back({word, lit});
                    x += w;
                    from = to;
                }
            };
            juce::String rest = paragraph;
            while (rest.isNotEmpty()) {
                const int at = name < names.size() ? rest.indexOfChar('#') : -1;
                put(at < 0 ? rest : rest.substring(0, at), false);
                if (at < 0) break;
                put(names[name++], true);
                rest = rest.substring(at + 1);
            }
            lines_.push_back(std::move(line));
        }
        if (message.isEmpty()) lines_.clear();
    }
    void add(const Field& f) {
        auto* r = rows_.add(new Row());
        r->label = i18n::tr(f.label);
        r->choices = f.choices;
        if (f.choices.isEmpty()) {
            r->editor = std::make_unique<juce::TextEditor>("f" + juce::String(rows_.size() - 1));
            r->editor->setText(f.value, false);
            r->editor->setSelectAllWhenFocused(true);
            r->editor->onReturnKey = [this] { answer(0); };
            r->editor->onEscapeKey = [this] { answer(-1); };
            addAndMakeVisible(*r->editor);
            return;
        }
        r->index = juce::jmax(0, f.choices.indexOf(f.value));
        r->list = std::make_unique<parts::ListField>("");
        r->list->setText(f.choices[r->index]);
        r->list->fill = [r](MenuBuilder& m) {
            for (int i = 0; i < r->choices.size(); ++i)
                m.pick(i18n::Text(r->choices[i]), i == r->index, {}, [r, i] { r->list->setText(r->choices[r->index = i]); });
        };
        addAndMakeVisible(*r->list);
    }
    void arrange() {
        int text = 0, labels = 0;
        for (const auto& l : lines_) {
            float wide = 0;
            for (const auto& word : l) wide += juce::GlyphArrangement::getStringWidth(letter(), word.text);
            text = juce::jmax(text, juce::roundToInt(wide));
        }
        for (const auto* r : rows_)
            if (r->label.isNotEmpty()) labels = juce::jmax(labels, juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::font(11.2f), r->label)) + 12);
        int field = 0;
        for (const auto* r : rows_) {
            field = juce::jmax(field, 180);
            for (const auto& c : r->choices) field = juce::jmax(field, juce::roundToInt(juce::GlyphArrangement::getStringWidth(parts::labelFont(), i18n::tr(c))) + 28);
        }
        int name = 0;
        for (const auto* b : buttons_) name = juce::jmax(name, juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::font(11.2f), b->getButtonText())));
        const int count = buttons_.size(), wide = stacked_ ? name + 20 : juce::jmax(64, name + 21);
        const int width = juce::jmax(left() + juce::jmax(text, rows_.isEmpty() ? 0 : labels + field) + 25, stacked_ ? wide + 40 : count * (wide + 6) + 17, 271);
        int y = 40 + 24 * static_cast<int>(lines_.size()) + (lines_.empty() ? 0 : 6);
        for (auto* r : rows_) {
            r->where = {left() + labels, y, field, 23};
            if (r->editor != nullptr) r->editor->setBounds(r->where);
            else r->list->setBounds(r->where);
            y += 31;
        }
        bottom_ = juce::jmax(120, rows_.isEmpty() ? 92 + 24 * static_cast<int>(lines_.size()) : y + 12);
        for (int i = 0; i < marks_.size(); ++i) {
            const int middle = 73 + 24 * (static_cast<int>(lines_.size()) + i);
            marks_[i]->place(left() + 40, middle);
            bottom_ = middle + 47;
        }
        const bool lamp = lamp_.isVisible();
        if (lamp) lamp_.place(16, bottom_ + 11);
        y = bottom_ + (lamp ? 44 : 19);
        for (int i = 0; i < count; ++i)
            buttons_[i]->setBounds(stacked_ ? (width - wide) / 2 : width - 12 - wide - (count - 1 - i) * (wide + 6), stacked_ ? y + 37 * i : y, wide, 31);
        setSize(width, y + (stacked_ ? 37 * (count - 1) : 0) + 43);
    }
    void drawSign(juce::Graphics& g) const {
        if (sign_ == 0) return;
        static const auto shape = [](const char* svg) { return juce::Drawable::parseSVGPath(svg); };
        static const auto question = shape("M0 18C.6 7.5 9.5 0 21 0c9.4 0 15.2 5.2 14.7 14C35 25 26 27.2 20.5 33c-2.4 2.6-3.6 4.8-4 7.5h-5.7c.2-6.4 2.7-9.8 6.7-14C22.4 21.6 25 18.9 25.3 12.4 25.5 7.8 23 5 18.6 5c-5.2 0-8.1 3.6-9 11.5C6.3 19.6 2 20.4 0 18z M5.8 49.6a5.5 5.5 0 1 0 11 0 5.5 5.5 0 1 0-11 0z");
        static const auto warning = shape("M7 1.2C10.5-.3 15-.3 19.4.6 19 13.5 15 27.6 10.8 38.6H6.6C5 26 5 12 7 1.2z M.8 49.6a5.5 5.5 0 1 0 11 0 5.5 5.5 0 1 0-11 0z");
        g.setColour(juce::Colour(0xff2f3438));
        g.fillPath(sign_ == '?' ? question : warning, juce::AffineTransform::scale(sign_ == '?' ? 0.944f : 1, 0.98f).translated(sign_ == '?' ? 29.5f : 35.2f, 43));
    }

    std::vector<std::vector<Word>> lines_;
    juce::OwnedArray<Row> rows_;
    juce::OwnedArray<parts::Lamp> marks_;
    juce::OwnedArray<juce::TextButton> buttons_;
    char sign_;
    bool stacked_, answered_ = false;
    parts::Lamp lamp_;
    int bottom_ = 120, lit_ = 0;
};

/** Mostra a caixa no meio da janela de `near` e trava o resto. `done` recebe o número do botão (-1: fechada). */
inline Box* open(const Box::Shape& shape, juce::Component* near, std::function<void(int, Box&)> done) {
    auto* box = new Box(shape);
    auto* root = near != nullptr && near->isShowing() ? near->getTopLevelComponent() : home().getComponent();
    if (auto* window = dynamic_cast<juce::ResizableWindow*>(root); window != nullptr && window->getContentComponent() != nullptr) root = window->getContentComponent();
    if (root != nullptr) {
        root->addAndMakeVisible(box);
        box->setTopLeftPosition((root->getWidth() - box->getWidth()) / 2, (root->getHeight() - box->getHeight()) / 2);
    } else {
        box->setVisible(true);
        box->addToDesktop(0);
        theme::samePainter(*box);
        box->centreWithSize(box->getWidth(), box->getHeight());
    }
    box->toFront(false);
    const juce::Component::SafePointer<juce::Component> before(juce::Component::getCurrentlyFocusedComponent());
    box->onAnswer = [box](int button) {
        box->exitModalState(button + 2); // 0 é de quem fecha a caixa por fora
        box->setVisible(false);
    };
    box->enterModalState(false, juce::ModalCallbackFunction::create([box, before, done = std::move(done)](int result) {
        if (before != nullptr && before->isShowing()) before->grabKeyboardFocus();
        if (done) done(result == 0 ? -1 : result - 2, *box);
    }), true);
    box->firstFocus().grabKeyboardFocus();
    return box;
}

/** Um aviso, só com o "Ok". */
inline Box* notice(const i18n::Text& title, const juce::String& message, juce::Component* near = nullptr, char sign = '!') {
    Box::Shape s;
    s.title = i18n::tr(title), s.message = message, s.sign = sign, s.buttons = {i18n::tr("Ok")};
    return open(s, near, {});
}

/** `done` recebe os valores na ordem dos campos (nas listas, o número da opção). */
inline Box* form(const i18n::Text& title, const i18n::Text& message, const std::vector<Field>& fields, Done done) {
    Box::Shape s;
    s.title = i18n::tr(title), s.message = i18n::tr(message), s.sign = 0, s.fields = fields;
    s.buttons = {i18n::tr("Ok"), i18n::tr("Cancelar")};
    return open(s, nullptr, [done = std::move(done)](int button, Box& box) { if (button == 0 && done) done(box.values()); });
}
inline void text(const i18n::Text& title, const i18n::Text& message, const juce::String& now, std::function<void(const juce::String&)> done) {
    form(title, message, {{{}, now, {}}}, [done = std::move(done)](const juce::StringArray& v) { done(v[0]); });
}
inline void number(const i18n::Text& title, const i18n::Text& message, double now, double low, double high, int decimals, std::function<void(double)> done) {
    text(title, message, decimals == 0 ? juce::String(juce::roundToInt(now)) : juce::String(now, decimals), [low, high, done = std::move(done)](const juce::String& typed) {
        if (typed.isEmpty()) return;
        done(juce::jlimit(low, high, typed.replaceCharacter(',', '.').getDoubleValue()));
    });
}

/** Pergunta antes de apagar ou trocar algo. Os "#" da mensagem (já traduzida) viram os `names`, em laranja. Com `key`,
    há a luz "Lembrar a minha escolha": marcada, da próxima vez faz direto. Com `title`, os botões são Sim e Não. */
inline void confirm(const juce::String& message, const juce::StringArray& names, juce::Component* near, std::function<void()> done, const char* key = "", char sign = '!',
                    const char* title = "") {
    const auto pref = "perguntas." + juce::String(key);
    if (*key != 0 && prefs::flag(pref.toRawUTF8())) {
        done();
        return;
    }
    Box::Shape s;
    s.title = i18n::tr(*title != 0 ? title : "Confirmar"), s.message = message, s.names = names, s.sign = sign;
    s.lamp = *key != 0 ? "Lembrar a minha escolha" : "";
    s.buttons = *title != 0 ? juce::StringArray{i18n::tr("Sim"), i18n::tr(theme::utf8("Não¦resposta"))} : juce::StringArray{i18n::tr("Ok"), i18n::tr("Cancelar")};
    open(s, near, [done = std::move(done), pref](int button, Box& box) {
        if (button != 0) return;
        if (box.remembered()) prefs::set(pref.toRawUTF8(), true);
        done();
    });
}

} // namespace ask
