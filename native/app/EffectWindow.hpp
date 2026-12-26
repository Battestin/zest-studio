// A janela de um efeito do mixer: um botão por parâmetro, com o nome e o valor embaixo, e as listas do que não é número.
// Os plugins de fora (VST3 e CLAP) abrem a janela deles.
#pragma once
#include "ChannelWindow.hpp"
#include "MixerTools.hpp"
#include "Parts.hpp"
#include "Project.hpp"

class EffectView final : public juce::Component {
public:
    EffectView(Project& project, int slot) : slotId(slot), project_(project) {
        setWantsKeyboardFocus(true);
        build();
    }
    const int slotId;
    std::function<void()> onCheckpoint;
    std::function<void(const MidiLink&, float value)> onMoved; // um parâmetro andou
    std::function<void()> onEdited;                           // o resto: o sidechain
    std::function<void()> onLoadImpulse;

    /** O tamanho que esta janela pede. */
    juce::Point<int> size() const {
        const int count = static_cast<int>(cells_.size()), across = columns();
        const int rows = juce::jmax(1, (count + across - 1) / juce::jmax(1, across));
        return {juce::jmax(kLeast, 2 * kEdge + across * kWide), head() + 2 * kEdge + (count > 0 ? rows * kTall : 0) + (extra() ? 32 : 0)};
    }
    /** Para a barra da janela: a engrenagem mostra a faixa com o liga e o volume do efeito; ao lado dos botões, os modelos. */
    ToolButton& gear() { return gear_; }
    PresetBar& presetBar() { return bar_; }
    bool detailed() const { return detailed_; }
    void setDetailed(bool on) {
        detailed_ = on;
        if (on) parts::setColour(gear_, "tint", juce::Colour(0xff8cf27c));
        else gear_.getProperties().remove("tint");
        gear_.repaint();
        lamp_.setVisible(on);
        mix_.setVisible(on);
        if (onResize) onResize();
        resized();
        repaint();
    }
    std::function<void()> onResize;
    std::function<void(int control)> onControlMenu; // botão direito no liga da faixa
    /** O projeto mudou por fora: leva os valores para a tela. */
    void refresh() {
        const auto* slot = find();
        if (slot == nullptr) return;
        bar_.setText(slot->preset);
        lamp_.set(slot->on);
        if (!mix_.isMouseButtonDown()) mix_.setValue(slot->mix, juce::dontSendNotification);
        for (auto& cell : cells_) {
            const float value = slot->params[static_cast<size_t>(cell->index)];
            if (cell->list) cell->list->setText(describe(cell->about->unit, value));
            else if (!cell->knob.isMouseButtonDown()) cell->knob.setValue(value, juce::dontSendNotification);
        }
        if (key_) key_->setText(slot->sidechain < 0 ? i18n::tr("Sem sidechain") : project_.insertName(slot->sidechain));
        if (impulse_) impulse_->setButtonText(slot->impulse == nullptr ? i18n::tr(theme::utf8("Carregar um ambiente (arquivo)…")) : slot->impulseName);
        repaint();
    }
    /** O efeito e o canal em que ele está; nulo se ele foi apagado. */
    PluginSlot* find(int* insert = nullptr) const {
        for (int i = 0; i < zest::kStrips; ++i)
            if (auto* slot = project_.insert(i).slot(slotId)) {
                if (insert != nullptr) *insert = i;
                return slot;
            }
        return nullptr;
    }
    /** O botão de um parâmetro; nulo quando ele é uma lista. */
    FineSlider* knob(int index) {
        for (auto& cell : cells_)
            if (cell->index == index && cell->list == nullptr) return &cell->knob;
        return nullptr;
    }
    /** Para a lista de quem comanda o efeito (também usada nos testes). */
    void fillKeys(MenuBuilder& m) {
        int own = -1;
        const auto* slot = find(&own);
        if (slot == nullptr) return;
        const auto choose = [this](int insert) {
            auto* now = find();
            if (now == nullptr) return;
            if (onCheckpoint) onCheckpoint();
            now->sidechain = insert;
            if (onEdited) onEdited();
        };
        m.radio("Sem sidechain", slot->sidechain < 0, [choose] { choose(-1); });
        m.line();
        const auto routing = project_.routing();
        for (int i = 1; i <= project_.strips; ++i) {
            const bool now = slot->sidechain == i;
            if (i != own && (now || !zest::wouldLoop(routing, i, own))) m.radio(project_.insertName(i), now, [choose, i] { choose(i); });
        }
    }

    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setGradientFill({juce::Colour(0xff39434a), 0, 0, juce::Colour(0xff2f383e), 0, r.getBottom(), false});
        g.fillRect(r);
        if (detailed_) {
            g.setColour(juce::Colour(0xff22282b));
            g.fillRect(0, 0, getWidth(), kHead);
            g.setColour(juce::Colour(0xff31373b));
            g.fillRect(0, 0, 44, kHead);
            theme::drawIcon(g, "plugin", {11, 11, 22, 22}, juce::Colour(0xff8cf27c), 22);
            g.setColour(juce::Colour(0xff13191d));
            g.fillRect(0, kHead - 1, getWidth(), 1);
        }
        if (cells_.empty()) theme::drawText(g, i18n::tr(theme::utf8("Este efeito não tem ajustes")), getLocalBounds().withTrimmedTop(head()), juce::Justification::centred);
        for (const auto& cell : cells_) {
            const auto area = cell->area;
            g.setColour(theme::text);
            g.setFont(theme::medium(11.2f));
            theme::drawText(g, i18n::tr(theme::utf8(cell->about->label)), area.withTop(area.getY() + 57).withHeight(15), juce::Justification::centred);
            if (cell->list) continue;
            g.setColour(cell->knob.isMouseOverOrDragging() ? theme::kTitleLit : juce::Colour(0xff9aa6ad));
            g.setFont(theme::font(11.2f));
            theme::drawText(g, i18n::tr(describe(cell->about->unit, cell->knob.getValue())), area.withTop(area.getY() + 72).withHeight(15), juce::Justification::centred);
        }
    }
    void resized() override {
        const int left = (getWidth() - columns() * kWide) / 2;
        for (size_t i = 0; i < cells_.size(); ++i) {
            auto& cell = *cells_[i];
            const int at = static_cast<int>(i), across = columns();
            cell.area = {left + at % across * kWide, head() + kEdge + at / across * kTall, kWide, kTall};
            if (cell.list) cell.list->setBounds(cell.area.withTrimmedTop(18).withHeight(22).reduced(4, 0));
            else cell.knob.setBounds(cell.area.withHeight(56).withSizeKeepingCentre(48, 48));
        }
        lamp_.place(getWidth() - 62, 19);
        mix_.setBounds(getWidth() - 41, 5, 28, 28);
        const auto foot = getLocalBounds().reduced(kEdge).removeFromBottom(24);
        if (key_) key_->setBounds(foot);
        if (impulse_) impulse_->setBounds(foot);
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    static constexpr int kEdge = 12, kWide = 86, kTall = 96, kHead = 46;
    static constexpr int kLeast = 336; // para o nome e os modelos caberem na barra
    int head() const { return detailed_ ? kHead : 0; }
    struct Cell {
        int index = 0;
        const zest::ParamInfo* about = nullptr;
        juce::Rectangle<int> area;
        FineSlider knob;
        std::unique_ptr<parts::ListField> list;
    };
    int columns() const {
        const int count = static_cast<int>(cells_.size());
        return count > 4 ? juce::jmax(3, (count + 1) / 2) : juce::jmax(extra() || count == 0 ? 3 : 2, count);
    }
    bool extra() const { return key_ != nullptr || impulse_ != nullptr; }
    static MidiLink linkOf(int slot, int index) {
        MidiLink link;
        link.target = MidiLink::EffectParam;
        link.channel = slot;
        link.extra = index;
        return link;
    }
    void put(int index, float value) {
        auto* slot = find();
        if (slot == nullptr || !setSlotValue(*slot, index, value)) return;
        if (onMoved) onMoved(linkOf(slotId, index), value);
    }
    void build() {
        const auto* slot = find();
        if (slot == nullptr) return;
        parts::prepareIcon(gear_, "gear", "Ajustes detalhados", 13);
        gear_.setSize(21, 21);
        gear_.onClick = [this] { setDetailed(!detailed_); };
        bar_.setSize(122, 20);
        lamp_.colour = juce::Colour(0xff9be84a);
        lamp_.onClick = [this] {
            if (onCheckpoint) onCheckpoint();
            if (const auto* now = find()) put(zest::kSlotOn, now->on ? 0.0f : 1.0f);
            refresh();
        };
        lamp_.onMenu = [this] { if (onControlMenu) onControlMenu(zest::kSlotOn); };
        parts::prepareDial(mix_, {0, 0}, 28, 0xffffa026);
        mix_.setRange(0, 1);
        mix_.setDoubleClickReturnValue(true, 1);
        mix_.written = [](double v) { return i18n::tr(describe(zest::Unit::Percent, v)); };
        mix_.hint = [this] { return i18n::tr(theme::utf8("Volume do efeito")) + ": " + i18n::tr(describe(zest::Unit::Percent, mix_.getValue())); };
        tagMidi(mix_, MidiLink::EffectParam, slotId, zest::kSlotMix);
        mix_.onDragStart = [this] { if (onCheckpoint) onCheckpoint(); };
        mix_.onValueChange = [this] { put(zest::kSlotMix, static_cast<float>(mix_.getValue())); };
        addChildComponent(lamp_);
        addChildComponent(mix_);
        const auto& about = zest::effectInfo(slot->type);
        for (int p = 0; p < about.count; ++p) {
            cells_.push_back(std::make_unique<Cell>());
            auto& cell = *cells_.back();
            cell.index = p;
            cell.about = &about.params[p];
            const auto& param = *cell.about;
            if (zest::isChoice(param.unit) && param.unit != zest::Unit::Steps && param.unit != zest::Unit::Bits) buildList(cell);
            else buildKnob(cell);
        }
        using Type = zest::EffectType;
        if (slot->type == Type::Compressor || slot->type == Type::Gate || slot->type == Type::Vocoder) {
            key_ = std::make_unique<parts::ListField>("Sidechain: o efeito reage ao som de outro canal do mixer");
            key_->fill = [this](MenuBuilder& m) { fillKeys(m); };
            addAndMakeVisible(*key_);
        }
        if (slot->type == Type::Convolution) {
            impulse_ = std::make_unique<juce::TextButton>();
            parts::prepareButton(*impulse_, "", "", "Um áudio com a resposta de uma sala, igreja ou equipamento (até 6 segundos)");
            impulse_->onClick = [this] { if (onLoadImpulse) onLoadImpulse(); };
            addAndMakeVisible(*impulse_);
        }
        refresh();
    }
    void buildList(Cell& cell) {
        cell.list = std::make_unique<parts::ListField>(cell.about->label);
        cell.list->fill = [this, &cell](MenuBuilder& m) {
            const auto* slot = find();
            if (slot == nullptr) return;
            const int now = juce::roundToInt(slot->params[static_cast<size_t>(cell.index)]);
            for (int v = juce::roundToInt(cell.about->min); v <= juce::roundToInt(cell.about->max); ++v)
                m.radio(describe(cell.about->unit, v), v == now, [this, &cell, v] {
                    if (onCheckpoint) onCheckpoint();
                    put(cell.index, static_cast<float>(v));
                    refresh();
                });
        };
        addAndMakeVisible(*cell.list);
    }
    void buildKnob(Cell& cell) {
        const auto& param = *cell.about;
        auto& knob = cell.knob;
        parts::prepareDial(knob, {0, 0}, 48, 0xffffc13f);
        if (param.min < 0 && param.max > 0) knob.getProperties().set("middle", true);
        if (zest::isChoice(param.unit)) knob.setRange(param.min, param.max, 1);
        else knob.setNormalisableRange(rangeOf(param.min, param.max, param.unit == zest::Unit::Hertz && param.min > 0 ? Law::Geometric : Law::Straight));
        knob.setDoubleClickReturnValue(true, param.def);
        knob.written = [unit = param.unit](double v) { return i18n::tr(describe(unit, v)); };
        knob.hint = [&knob, &param] { return i18n::tr(theme::utf8(param.label)) + ": " + i18n::tr(describe(param.unit, knob.getValue())); };
        tagMidi(knob, MidiLink::EffectParam, slotId, cell.index);
        knob.onDragStart = [this] { if (onCheckpoint) onCheckpoint(); };
        knob.onValueChange = [this, &cell] {
            put(cell.index, static_cast<float>(cell.knob.getValue()));
            repaint();
        };
        knob.addMouseListener(this, false);
        addAndMakeVisible(knob);
    }

    Project& project_;
    ToolButton gear_;
    PresetBar bar_;
    parts::Lamp lamp_{"", "Liga e desliga o efeito"};
    FineSlider mix_;
    bool detailed_ = false;
    std::vector<std::unique_ptr<Cell>> cells_;
    std::unique_ptr<parts::ListField> key_;
    std::unique_ptr<juce::TextButton> impulse_;
};
