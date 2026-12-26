// Channel Rack: um canal por linha — luz, pan, volume, canal do mixer, botão com o nome, seletor e os
// passos do pattern atual (ou o piano roll em miniatura, quando as notas não cabem em passos).
#pragma once
#include "Catalog.hpp"
#include "Controls.hpp"
#include "Editing.hpp"
#include "Inputs.hpp"
#include "Look.hpp"
#include "MenuBuilder.hpp"
#include "NameBox.hpp"
#include "NumberBox.hpp"

class ChannelRack final : public juce::Component, public juce::TooltipClient {
public:
    /** O canal desta altura da janela, ou -1. */
    int channelUnder(int y) const { return channelAt(y); }
    explicit ChannelRack(Project& project);
    ~ChannelRack() override;

    std::function<void()> onCheckpoint;          // antes de alterar o projeto
    std::function<void()> onNotesChanged;
    std::function<void()> onChannelsChanged;     // mute, volume, pan, canal do mixer, cor
    std::function<void()> onReorder;             // antes de canais entrarem, saírem ou mudarem de lugar
    std::function<void()> onStructure;           // depois
    std::function<void(int)> onSelect;
    std::function<void(int)> onOpenSettings;     // abre a janela do canal, ou fecha se já é ela
    std::function<void(int)> onOpenPianoRoll;    // idem
    std::function<void(int, float)> onShowNotes; // piano roll naquele passo
    std::function<void(int)> onPreview;
    std::function<void(int)> onResizeWanted;     // linhas a mais ou a menos; e quanto a largura tem de crescer
    std::function<bool(int)> isOpen;             // a janela deste canal está aberta?
    // o que depende de outras janelas
    std::function<void(const catalog::Source&, int at, bool replace)> onAdd; // `at` -1: no fim
    std::function<void()> onMorePlugins, onAddMicrophone, onStopMicrophone, onMidiKeyboard, onPurgeClips;
    std::function<juce::StringArray()> pluginNames, keyboards;
    std::function<void(int)> onLoadSample, onRename, onNewTrack, onSelectInsert, onBurnToNew;
    std::function<void()> onFit;                 // ajustar a altura da janela agora
    std::function<void(MenuBuilder&, bool selected)> fillStretch;
    std::function<void(const juce::String&)> onMessage;

    /** Chame quando o projeto mudar por fora (desfazer, abrir, canal novo). */
    void refresh();
    void setPlayhead(int step);
    /** Acende o miolo do seletor dos canais que estão tocando. */
    void setActivity(const std::function<bool(int)>& sounding);
    /** O botão Microfone acende com a entrada ligada e a barrinha mostra o que ela capta. */
    void setMicrophone(bool on, float peak);
    juce::Button& microphoneButton() { return mic_; }
    juce::Button& midiButton() { return midi_; }

    // ---- barra de título ----
    juce::Component& leftTools() { return left_; }
    juce::Component& tools() { return right_; }
    /** ▸ da barra de título: as opções dos canais. */
    void fillOptions(MenuBuilder& m);
    void fillChannelMenu(MenuBuilder& m, int channel);
    void showOptions(juce::Component* near);
    void setGraph(bool open);
    bool graphOpen() const;

    // ---- escolha ----
    void selectOnly(int channel);
    void selectUnused();
    /** Repete `action` com cada canal escolhido, dentro de um passo só do desfazer. */
    void forSelected(const std::function<void(int)>& action);

    /** O grupo que o filtro mostra; os canais novos entram nele. */
    void showGroup(const juce::String& name);
    juce::String groupShown() const { return shownFilter_.startsWith("g:") ? shownFilter_.substring(2) : juce::String(); }
    void addMenu(juce::Component* near, int at = -1, bool replace = false);
    /** Altura que mostra todas as linhas, e a largura com `steps` passos à vista. */
    int preferredHeight() const;
    int preferredWidth(int steps = 16) const { return columns().steps + steps * kStep + 20 + tail(); }
    /** Largura mais próxima que mostra passos inteiros. */
    int snapWidth(int width) const { return preferredWidth(juce::jmax(4, (width - preferredWidth(0) + kStep / 2) / kStep)); }
    /** Passos por grupo de cor: um tempo do compasso. */
    int group() const;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    void visibilityChanged() override;

    juce::Rectangle<int> cell(int channel, int step) const;
    juce::Rectangle<int> nameArea(int channel) const;
    juce::Rectangle<int> ledArea(int channel) const;
    juce::Rectangle<int> selector(int channel) const;
    juce::Slider& panKnob(int channel) { return rowOf(channel).pan; }
    juce::Slider& volumeKnob(int channel) { return rowOf(channel).volume; }
    NumberBox& insertBox(int channel) { return rowOf(channel).insert; }
    juce::Button& addButton() { return add_; }
    juce::ComboBox& filterBox() { return filter_; }
    NumberBox& lengthBox() { return length_; }

private:
    class Graph;
    struct Row {
        FineSlider pan, volume;
        NumberBox insert, loop;
        int channel = -1;
    };
    /** Um grupo de controles da barra de título. */
    struct Tools final : juce::Component {
        std::function<void(juce::Rectangle<int>)> layout;
        void resized() override { if (layout) layout(getLocalBounds()); }
    };
    struct Columns { int box, name, width, select, steps; };
    Columns columns() const;
    int count() const { return static_cast<int>(project_.channels.size()); }
    /** Onde o pattern termina; os passos seguintes aparecem apagados. */
    int length() const { return static_cast<int>(project_.lengthOf(project_.pattern())); }
    int firstStep() const { return juce::roundToInt(across_.start()); }
    int visibleSteps() const { return juce::jmax(1, (getWidth() - columns().steps - 18 - tail()) / kStep); }
    /** O que vem depois dos passos: a caixa da repetição avançada ou o sinal de quem repete. */
    int tail() const;
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedBottom(kFoot); }
    juce::Rectangle<int> preview(int channel) const { return {columns().steps - 2, top(channel), visibleSteps() * kStep + 1, kRow}; }
    ChannelData& channel(int index) { return project_.channels[static_cast<size_t>(index)]; }
    const ChannelData& channel(int index) const { return project_.channels[static_cast<size_t>(index)]; }
    bool shows(const ChannelData& c) const;
    void listRows();
    int top(int channel) const;    // o alto da linha na tela, ou -1000 se o filtro a esconde
    int channelAt(int y) const;    // ou -1
    int stepAt(int x) const;       // ou -1
    bool inSteps(int channel) const; // passos ou miniatura?
    Row& rowOf(int channel);
    void layoutRows();
    void reveal(int channel);
    bool hasNote(int channel, int step) const;
    void setStep(int channel, int step, bool on);
    void paintRow(juce::Graphics&, int channel, const Columns&, int y);
    void paintPreview(juce::Graphics&, int channel, juce::Rectangle<int> area);
    void paintFoot(juce::Graphics&);
    const juce::Image& stepImage(bool on, bool red, float scale);
    void scrolled();
    void checkpoint() { if (onCheckpoint) onCheckpoint(); }
    void channelsChanged();
    void notesChanged();
    void structureChanged();
    /** Faz a mudança como um passo só do desfazer e mostra o resultado. */
    void change(const std::function<void()>& how, bool structure = false);
    void ledMenu(int channel);
    void loopMenu(int channel, juce::Component* near);
    void filterMenu();
    void groupSelected();
    void gradient();
    void setMuted(int channel, bool muted);
    void pick(int channel, bool on);
    juce::Rectangle<int> muteSpot(int channel) const;
    void askNumber(const char* title, const char* label, int now, int low, int high, std::function<void(int)> done);
    void loadFilters();

    static constexpr int kTop = 18, kRow = 30, kFoot = 25, kStep = 16, kZipped = 8, kRackSteps = 512;

    Project& project_;
    juce::OwnedArray<Row> rows_;
    std::vector<int> shown_, tops_;
    int listHeight_ = 0;
    ThinScroll across_{false}, down_{true};
    /** A lista abre com o esquerdo; o direito mexe nos grupos. */
    struct Filter final : juce::ComboBox {
        std::function<void()> onMenu;
        void mouseDown(const juce::MouseEvent& e) override {
            if (e.mods.isPopupMenu()) onMenu();
            else juce::ComboBox::mouseDown(e);
        }
    };
    Filter filter_;
    juce::String shownFilter_ = "*"; // tudo
    /** ⋮ da barra de título: arrastar muda a largura dos botões dos canais. */
    struct Grip final : juce::Component, juce::SettableTooltipClient {
        std::function<void(int)> onMove;
        Grip() { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); }
        void paint(juce::Graphics& g) override {
            g.setColour(juce::Colour(0xff837e75));
            for (int i = 0; i < 4; ++i) g.fillRect(getWidth() / 2 - 2, 3 + i * 4, 2, 2);
        }
        std::function<void()> onStart;
        void mouseDown(const juce::MouseEvent&) override { if (onStart) onStart(); }
        // a alça anda junto com o que ela muda: a conta é feita na tela
        void mouseDrag(const juce::MouseEvent& e) override { if (onMove) onMove(e.getScreenX() - e.getMouseDownScreenX()); }
    };
    juce::TextButton starter_, graphButton_, stepsButton_, add_, mic_, midi_;
    ToolButton loopTool_;
    Grip grip_;
    FineSlider swing_;
    NumberBox length_{NumberBox::Style::Small};
    Tools left_, right_;
    LevelBar micLevel_;
    std::unique_ptr<Graph> graph_;
    std::vector<zest::Note> copied_;
    int copiedInsert_ = -1;
    juce::Image images_[4];
    float imageScale_ = 0;
    std::vector<char> active_;
    int playhead_ = -1;
    int hot_ = -1; // a linha sob o mouse
    int paintChannel_ = -1, nameDown_ = -1, pickFrom_ = -1;
    bool paintOn_ = false, pickOn_ = false, pickMany_ = false, overview_ = true;
    int widthBefore_ = 82, fixed_ = 0; // a largura do que não é passo
};
