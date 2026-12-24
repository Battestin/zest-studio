// Piano roll: edita as notas do canal selecionado no pattern atual.
#pragma once
#include "Editing.hpp"
#include "Theme.hpp"

class PianoRoll final : public juce::Component {
public:
    enum class Tool { Draw, Paint, Delete, Mute, Slice, Select };

    explicit PianoRoll(Project& project);

    std::function<void()> onCheckpoint;           // antes de alterar o projeto
    std::function<void()> onNotesChanged;
    std::function<void(int, int)> onPreview;      // canal, tecla
    std::function<void(float)> onSeek;            // passo
    std::function<bool()> typingActive;           // o teclado está tocando notas?
    float snap() const { return snap_; }
    enum class Box { Riff, Chords };
    void openTool(Box) {}
    /** Rola até o passo ficar perto do meio. */
    void showStep(float step);
    const edit::Notes& clipboard() const { return clipboard_; }

    static constexpr int kToolbarWidth = 6 * 27 + 112;
    /** As ferramentas e o snap, que ficam na barra da janela. */
    juce::Component& toolbar() { return toolbar_; }

    /** Chame quando o projeto mudar por fora (desfazer, abrir) ou o canal trocar. */
    void refresh();
    void setTool(Tool tool);
    void setPlayhead(float step); // < 0 esconde

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;

    /** Pixel do começo daquele passo, no meio da linha da tecla (usado nos testes). */
    juce::Point<int> pointFor(float step, int key) const;
    const edit::Selection& selection() const { return selection_; }
    enum class Magic { Humanize, Major, Minor, Strum, Arpeggio, Legato, FitScale, Invert, Mirror, QuantizeEnds, QuantizeHalf, Flam, Glue };
    /** Realça as notas de uma escala; `root` -1 desliga. */
    void setScale(int root, bool minor) {
        scaleRoot_ = root;
        scaleMinor_ = minor;
        repaint();
    }
    int scaleRoot() const { return scaleRoot_; }
    bool scaleMinor() const { return scaleMinor_; }
    /** Aplica às notas selecionadas (ou a todas do canal). */
    void apply(Magic what);
    /** Muda uma propriedade das notas selecionadas (ou de todas do canal). */
    void change(const std::function<void(zest::Note&)>& how) {
        if (project_.channels.empty()) return;
        const auto t = targets();
        if (t.empty()) return;
        checkpoint();
        for (const auto i : t) how(notes()[i]);
        changed();
    }
    /** Nome do acorde selecionado, ou vazio. */
    juce::String selectedChord() { return edit::chordName(notes(), selection_); }
    /** Descobre a escala das notas e passa a destacá-la. */
    bool findScale() {
        int root = 0;
        bool minor = false;
        if (project_.channels.empty() || !edit::detectScale(notes(), targets(), root, minor)) return false;
        setScale(root, minor);
        return true;
    }

private:
    enum class Drag { None, Move, Resize, Paint, Erase, Box, Lasso, Velocity };

    juce::Rectangle<int> gridArea() const;
    juce::Rectangle<int> velocityArea() const;
    float xFor(float step) const;
    int yFor(int key) const;
    float stepAt(int x) const;
    int keyAt(int y) const;
    float snapped(float step) const;
    int noteUnder(juce::Point<int> p) const;
    int channel() const { return project_.currentChannel; }
    edit::Notes& notes() { return project_.pattern().notes; }
    edit::Selection targets();
    void startMove(const juce::MouseEvent&, size_t hit, bool fresh);
    void eraseAt(juce::Point<int> p);
    void setVelocityAt(juce::Point<int> p);
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void changed() { if (onNotesChanged) onNotesChanged(); repaint(); }
    void preview(int key) { if (onPreview) onPreview(channel(), key); }
    void clampScroll();
    void centre();
    void updateSnap();

    Project& project_;
    juce::Component toolbar_;
    juce::OwnedArray<juce::TextButton> toolButtons_;
    juce::ComboBox snapBox_;

    Tool tool_ = Tool::Draw;
    Drag drag_ = Drag::None;
    float snap_ = 1, lastLength_ = 2;
    float stepWidth_ = 28, scrollX_ = 0, scrollY_ = 0;
    float playhead_ = -1;
    bool needsCentre_ = true;
    int shownChannel_ = -1, shownPattern_ = -1;

    edit::Selection selection_;
    int scaleRoot_ = -1;
    bool scaleMinor_ = false;
    edit::Notes origin_, clipboard_;
    size_t dragNote_ = 0;
    int lastKey_ = 0, paintKey_ = 0;
    juce::Point<int> anchor_;
    juce::Rectangle<int> box_;
    juce::Path lasso_;
};
