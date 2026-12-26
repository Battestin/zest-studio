// A barra de andamento das exportações e a janela pequena que a mostra enquanto uma delas corre.
#pragma once
#include "Dialog.hpp"
#include "RenderJob.hpp"

/** A barra termina em ponta; o número é quantas vezes a música ainda vai tocar. */
inline void drawProgress(juce::Graphics& g, juce::Rectangle<int> area, double done, int left) {
    const auto r = area.toFloat().reduced(0.5f);
    const float x = r.getX(), end = r.getRight(), t = r.getY(), b = r.getBottom();
    juce::Path bar;
    bar.startNewSubPath(x + 4, t);
    bar.lineTo(end - 9, t);
    bar.lineTo(end, (t + b) / 2);
    bar.lineTo(end - 9, b);
    bar.lineTo(x + 4, b);
    bar.quadraticTo(x, b, x, b - 4);
    bar.lineTo(x, t + 4);
    bar.quadraticTo(x, t, x + 4, t);
    bar.closeSubPath();
    g.setGradientFill({juce::Colour(0xff363c40), 0, t, juce::Colour(0xff2d3235), 0, b, false});
    g.fillPath(bar);
    if (done > 0) {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(bar);
        g.setGradientFill({theme::accent.brighter(0.15f), 0, t, theme::accent.darker(0.15f), 0, b, false});
        g.fillRect(x, t, (end - x) * static_cast<float>(done), b - t);
    }
    g.setColour(juce::Colour(0xff20282d));
    g.strokePath(bar, juce::PathStrokeType(1.3f));
    g.setColour(juce::Colour(0xffa3a9ad));
    g.setFont(theme::narrow(18.5f));
    theme::drawText(g, juce::String(left), area.withTrimmedRight(12), juce::Justification::centredRight, false);
}

/** O que está sendo exportado, a barra e Cancelar. Fecha sozinha no fim; fechar antes desiste. */
class JobBox final : public Dialog, private juce::Timer {
public:
    JobBox(const juce::String& name, RenderJob::Task task, std::function<void(const juce::Result&)> done) : Dialog("Exportando para", name) {
        const juce::Component::SafePointer<JobBox> safe(this);
        cancel_.setButtonText(i18n::tr("Cancelar¦tarefa"));
        darken(cancel_);
        cancel_.onClick = [this] {
            job_->abort();
            cancel_.setEnabled(false);
        };
        addAndMakeVisible(cancel_);
        setSize(433, 105);
        job_ = std::make_unique<RenderJob>(std::move(task), [safe, done = std::move(done)](const juce::Result& result) {
            if (safe == nullptr) return;
            done(result);
            if (safe != nullptr) safe->dismiss();
        });
        startTimerHz(30);
    }
    void layout() override { cancel_.setBounds(getWidth() - 75, 65, 68, 33); }
    void paint(juce::Graphics& g) override {
        Dialog::paint(g);
        drawProgress(g, {kEdge, 32, getWidth() - 2 * kEdge, 25}, job_->progress(), juce::jmax(1, job_->passes.load() - job_->done.load()));
    }

private:
    void timerCallback() override { repaint(); }
    juce::TextButton cancel_;
    std::unique_ptr<RenderJob> job_; // por último: ao fechar, ele para antes do resto sumir
};
