// Janelinhas que perguntam um ou mais valores. Enter confirma, Esc desiste.
#pragma once
#include "I18n.hpp"
#include <juce_gui_basics/juce_gui_basics.h>

namespace ask {

struct Field {
    juce::String label, value;
    juce::StringArray choices = {}; // com opções, vira uma lista; `value` é a escolhida
};
using Done = std::function<void(const juce::StringArray&)>;

/** `done` recebe os valores na ordem dos campos (nas listas, o número da opção). */
inline juce::AlertWindow* form(const juce::String& title, const juce::String& message, const std::vector<Field>& fields, Done done) {
    auto* window = new juce::AlertWindow(i18n::tr(title), i18n::tr(message), juce::MessageBoxIconType::NoIcon);
    for (size_t i = 0; i < fields.size(); ++i) {
        const auto name = "f" + juce::String(static_cast<int>(i));
        const auto& f = fields[i];
        if (f.choices.isEmpty()) {
            window->addTextEditor(name, f.value, i18n::tr(f.label));
            continue;
        }
        juce::StringArray shown;
        for (const auto& c : f.choices) shown.add(i18n::tr(c));
        window->addComboBox(name, shown, i18n::tr(f.label));
        window->getComboBoxComponent(name)->setSelectedItemIndex(juce::jmax(0, f.choices.indexOf(f.value)), juce::dontSendNotification);
    }
    window->addButton(i18n::tr("OK"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton(i18n::tr("Cancelar"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
    window->enterModalState(true, juce::ModalCallbackFunction::create([window, count = fields.size(), done](int result) {
        if (result != 1 || !done) return;
        juce::StringArray values;
        for (size_t i = 0; i < count; ++i) {
            const auto name = "f" + juce::String(static_cast<int>(i));
            if (auto* box = window->getComboBoxComponent(name)) values.add(juce::String(box->getSelectedItemIndex()));
            else values.add(window->getTextEditorContents(name).trim());
        }
        done(values);
    }), true);
    if (auto* first = window->getTextEditor("f0")) first->grabKeyboardFocus();
    return window;
}
inline void text(const juce::String& title, const juce::String& message, const juce::String& now, std::function<void(const juce::String&)> done) {
    form(title, message, {{{}, now, {}}}, [done](const juce::StringArray& v) { done(v[0]); });
}
inline void number(const juce::String& title, const juce::String& message, double now, double low, double high, int decimals, std::function<void(double)> done) {
    text(title, message, decimals == 0 ? juce::String(juce::roundToInt(now)) : juce::String(now, decimals), [low, high, done](const juce::String& typed) {
        if (typed.isEmpty()) return;
        done(juce::jlimit(low, high, typed.replaceCharacter(',', '.').getDoubleValue()));
    });
}
/** Pergunta de sim ou não antes de algo que não dá para desfazer. */
inline void confirm(const juce::String& title, const juce::String& message, const juce::String& yes, juce::Component* near, std::function<void()> done) {
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                     .withIconType(juce::MessageBoxIconType::QuestionIcon)
                                     .withTitle(i18n::tr(title))
                                     .withMessage(i18n::tr(message))
                                     .withButton(i18n::tr(yes), 1)
                                     .withButton(i18n::tr("Cancelar"), 0)
                                     .withAssociatedComponent(near),
                                 [done](int button) { if (button == 1) done(); });
}

} // namespace ask
