// Playlist: organiza os patterns na linha do tempo para montar a música.
#pragma once
#include "Editing.hpp"
#include "Theme.hpp"

class Playlist final : public juce::Component, public juce::TooltipClient {
public:
    explicit Playlist(Project& project) : project_(project) { setWantsKeyboardFocus(true); }

    std::function<void()> onCheckpoint;            // antes de alterar o projeto
    std::function<void()> onChanged;
    std::function<void(int)> onPatternSelected;
    std::function<void(float)> onSeek;             // passo
    std::function<void()> onLoopMarked;            // começou a marcar um trecho para repetir
    std::function<void(int track)> onTrackMenu; // botão direito no nome da pista
    std::function<void(size_t)> onClipMenu;        // duplo clique num bloco de áudio
    std::function<void(float)> onRulerMenu;        // botão direito na régua, no passo clicado

    juce::String getTooltip() override;
    void refresh();
    void selectPattern(int) {}
    void chooseChannel(int) {}
    std::vector<size_t> selected() const { return {}; }
    /** Compasso e pista sob o ponto; false se o ponto está na régua ou nos nomes das pistas. */
    bool locate(juce::Point<int> p, float& step, int& track) const;
    void setPlayhead(float step); // < 0 esconde
    /** De quanto em quanto os blocos andam, em passos. 0: o padrão (um tempo); negativo: livre. */
    void setGrid(float steps) { grid_ = steps; }
    float grid() const { return grid_; }
    /** Altura de cada pista, em pixels (Alt+roda). */
    void setTrackHeight(int pixels) {
        rowHeight_ = juce::jlimit(20, 120, pixels);
        clampScroll();
        repaint();
    }
    int trackHeight() const { return rowHeight_; }

    void paint(juce::Graphics&) override;
    void resized() override { clampScroll(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Pixel do começo daquele passo, no meio da pista (usado nos testes). */
    juce::Point<int> pointFor(float step, int track) const;
    /** Onde fica a bolinha que se arrasta para criar um fade (usado nos testes). */
    juce::Point<int> fadeHandle(const Clip& clip, bool out) const;
    /** Pixel daquele passo na régua (usado nos testes). */
    juce::Point<int> rulerPoint(float step) const { return {pointFor(step, 0).x, 10}; }
    /** Onde fica a alça de um marcador de batida, no pé do bloco. */
    juce::Point<int> warpHandle(const Clip& clip, size_t point) const;

private:
    enum class Drag { None, Move, Resize, TrimStart, FadeIn, FadeOut, Erase, Ruler, Marker, Warp };

    static constexpr size_t kPeakFrames = 512;
    struct Wave {
        std::weak_ptr<const zest::SampleData> sample;
        std::vector<float> peaks;
    };
    const std::vector<float>& peaksOf(const std::shared_ptr<const zest::SampleData>& sample);
    void paintAutomation(juce::Graphics& g, const Clip& clip, juce::Rectangle<float> r);
    void paintAudio(juce::Graphics&, const Clip&, juce::Rectangle<float>);
    Drag edgeAt(const Clip& clip, juce::Point<int> p) const;

    float xFor(float step) const;
    int yFor(int track) const;
    float stepAt(int x) const;
    int trackAt(int y) const;
    void eraseAt(juce::Point<int> p);
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void changed() { if (onChanged) onChanged(); repaint(); }
    void clampScroll();
    float unit(const juce::ModifierKeys& mods) const;
    int markerAt(juce::Point<int> p) const;
    int warpAt(const Clip& clip, juce::Point<int> p) const;
    size_t dragWarp_ = 0;

    float grid_ = 0;
    int rowHeight_ = 34;
    size_t dragMarker_ = 0;

    Project& project_;
    std::vector<Wave> waves_;
    Drag drag_ = Drag::None;
    float stepWidth_ = 7, scrollX_ = 0, scrollY_ = 0, playhead_ = -1;
    size_t dragClip_ = 0;
    bool pendingCheckpoint_ = false;
    Clip origin_;
    juce::Point<int> anchor_;
};
