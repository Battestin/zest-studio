// Os tutoriais de AJUDA: poucos passos, com a janela aberta ao lado para a pessoa ir fazendo.
#pragma once
#include "Dialog.hpp"

class Tutorial final : public Dialog {
public:
    struct Step {
        juce::String text;
        std::function<void()> prepare; // abre a janela de que o passo fala
    };
    Tutorial(const juce::String& title, std::vector<Step> steps) : Dialog(title), steps_(std::move(steps)) {
        text_.size = 14;
        text_.where = juce::Justification::topLeft;
        addAndMakeVisible(text_);
        addAndMakeVisible(count_);
        for (auto* b : {&back_, &next_}) {
            darken(*b);
            addAndMakeVisible(b);
        }
        back_.onClick = [this] { go(at_ - 1); };
        next_.onClick = [this] {
            if (at_ + 1 < static_cast<int>(steps_.size())) go(at_ + 1);
            else dismiss();
        };
        onEnter = [this] { next_.onClick(); };
        setSize(420, 176);
    }
    void go(int step) {
        at_ = juce::jlimit(0, static_cast<int>(steps_.size()) - 1, step);
        const auto& s = steps_[static_cast<size_t>(at_)];
        if (s.prepare) s.prepare();
        text_.set(s.text);
        count_.set(juce::String(at_ + 1) + " / " + juce::String(static_cast<int>(steps_.size())));
        back_.setEnabled(at_ > 0);
        next_.setButtonText(i18n::tr(at_ + 1 < static_cast<int>(steps_.size()) ? juce::String::fromUTF8("Próximo") : juce::String("Terminar")));
        toFront(false);
    }
    void layout() override {
        text_.setBounds(14, 38, getWidth() - 28, 90);
        count_.setBounds(14, getHeight() - 34, 80, 22);
        next_.setBounds(getWidth() - 100, getHeight() - 36, 88, 24);
        back_.setBounds(getWidth() - 194, getHeight() - 36, 88, 24);
    }

private:
    std::vector<Step> steps_;
    int at_ = 0;
    Text text_, count_;
    juce::TextButton back_{i18n::tr("Voltar")}, next_;
};
