// Browser lateral: patterns, favoritos, instrumentos, efeitos, samples e os arquivos da pessoa. É desenhado inteiro (sem um
// componente por item), então a lista pode ser refeita durante o próprio clique.
#pragma once
#include "Descriptions.hpp"
#include "I18n.hpp"
#include "Library.hpp"
#include "Project.hpp"
#include "Theme.hpp"

class Browser final : public juce::Component, public juce::TooltipClient {
public:
    explicit Browser(const Project& project) : project_(project) { refresh(); }

    juce::String getTooltip() override {
        const int y = getMouseXYRelative().y, index = (y - 3) / kRow;
        if (y < 3 || index >= static_cast<int>(rows_.size())) return {};
        const auto& row = rows_[static_cast<size_t>(index)];
        if (row.kind == Kind::Effect) return describeEffect(static_cast<zest::EffectType>(row.value));
        if (row.kind == Kind::Instrument) return describeInstrument(static_cast<zest::Instrument>(row.value));
        if (row.kind == Kind::Sample) return juce::String::fromUTF8("Clique para ouvir");
        if (row.kind == Kind::File)
            return juce::String::fromUTF8("Clique para ouvir no ritmo da música · duplo clique vira um canal · botão direito favorita");
        return {};
    }

    std::function<void(int)> onPattern;
    std::function<void(zest::Instrument)> onAddInstrument;
    std::function<void(zest::EffectType)> onAddEffect;
    std::function<void(int)> onPreviewChannel;
    std::function<void()> onImport;
    std::function<void()> onResize; // a altura mudou
    std::function<void(const juce::File&)> onAuditionFile, onImportFile;
    std::function<void()> onChooseFolder;

    enum class Kind { Folder, Pattern, Instrument, Effect, Sample, Import, File, ChooseFolder, Filter };
    struct Row {
        Kind kind;
        int value = 0;
        juce::String text;
        bool selected = false;
        juce::String id; // para favoritos e etiquetas; vazio se o item não aceita
    };
    static constexpr int kRow = 22;
    enum class Tab { All, Project, Plugins, Presets, Sounds, Starred };

    const std::vector<Row>& rows() const { return rows_; }
    Library& library() { return library_; }
    /** Mostra só os arquivos com essa etiqueta; vazio mostra todos. */
    void setFilter(const juce::String& tag) {
        filter_ = tag;
        refresh();
    }
    int preferredHeight() const { return static_cast<int>(rows_.size()) * kRow + 6; }

    /** Chame quando o projeto mudar. */
    void refresh() {
        rows_.clear();
        if (folder(0, "Patterns"))
            for (int i = 0; i < static_cast<int>(project_.patterns.size()); ++i)
                rows_.push_back({Kind::Pattern, i, project_.patterns[static_cast<size_t>(i)].name, i == project_.currentPattern});
        if (!library_.favorites().isEmpty() && folder(4, "Favoritos"))
            for (const auto& id : library_.favorites()) addItem(id);
        if (folder(5, "Meus arquivos")) {
            rows_.push_back({Kind::ChooseFolder, 0,
                             library_.folder() == juce::File() ? juce::String::fromUTF8("+ Escolher uma pasta…")
                                                               : "Pasta: " + library_.folder().getFileName()});
            if (!library_.files().isEmpty())
                rows_.push_back({Kind::Filter, 0, juce::String("Mostrando: ") + (filter_.isEmpty() ? juce::String("tudo") : filter_)});
            for (const auto& file : library_.files()) {
                const auto id = "file:" + file.getFullPathName();
                if (filter_.isEmpty() || library_.tagsOf(id).contains(filter_)) addItem(id);
            }
        }
        if (folder(1, "Instrumentos"))
            for (const auto type : {zest::Instrument::Kick, zest::Instrument::Snare, zest::Instrument::Hat, zest::Instrument::Clap,
                                    zest::Instrument::Tom, zest::Instrument::Rim, zest::Instrument::Cowbell, zest::Instrument::Cymbal,
                                    zest::Instrument::Synth, zest::Instrument::FM, zest::Instrument::Pluck, zest::Instrument::Bass808,
                                    zest::Instrument::Organ, zest::Instrument::Grand})
                addItem("inst:" + juce::String(static_cast<int>(type)));
        if (folder(2, "Efeitos"))
            for (int i = 0; i < zest::kEffectTypes; ++i) addItem("fx:" + juce::String(i));
        if (folder(3, "Samples")) {
            for (int i = 0; i < static_cast<int>(project_.channels.size()); ++i) {
                const auto& c = project_.channels[static_cast<size_t>(i)];
                if (c.sample != nullptr) rows_.push_back({Kind::Sample, i, c.sampleName.isNotEmpty() ? c.sampleName : c.name});
            }
            rows_.push_back({Kind::Import, 0, juce::String::fromUTF8("+ Importar áudio…")});
        }
        if (onResize) onResize();
        repaint();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
            const auto& row = rows_[static_cast<size_t>(i)];
            const juce::Rectangle<int> area(0, 3 + i * kRow, getWidth(), kRow);
            if (!g.getClipBounds().intersects(area)) continue;
            const bool folderRow = row.kind == Kind::Folder;
            const float middle = static_cast<float>(area.getCentreY());
            if (folderRow) { // a seta: para baixo se aberta, para o lado se fechada
                juce::Path arrow;
                arrow.addTriangle(6.0f, middle - 2.5f, 12.0f, middle - 2.5f, 9.0f, middle + 3.0f);
                if (closed_[static_cast<size_t>(row.value)])
                    arrow.applyTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, 9.0f, middle));
                g.setColour(theme::text);
                g.fillPath(arrow);
            }
            g.setColour(row.selected ? theme::accent : theme::text);
            g.setFont(theme::font(12, folderRow));
            theme::drawText(g, i18n::tr(row.text), area.withTrimmedLeft(folderRow ? 17 : 20).withTrimmedRight(4), juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const int index = (e.y - 3) / kRow;
        if (e.y < 3 || index >= static_cast<int>(rows_.size())) return;
        const Row row = rows_[static_cast<size_t>(index)]; // cópia: a ação pode refazer a lista
        if (e.mods.isPopupMenu()) {
            if (row.id.isNotEmpty()) itemMenu(row.id).showMenuAsync(juce::PopupMenu::Options());
            return;
        }
        switch (row.kind) {
            case Kind::Folder:
                closed_[static_cast<size_t>(row.value)] = !closed_[static_cast<size_t>(row.value)];
                refresh();
                break;
            case Kind::Pattern: if (onPattern) onPattern(row.value); break;
            case Kind::Instrument: if (onAddInstrument) onAddInstrument(static_cast<zest::Instrument>(row.value)); break;
            case Kind::Effect: if (onAddEffect) onAddEffect(static_cast<zest::EffectType>(row.value)); break;
            case Kind::Sample: if (onPreviewChannel) onPreviewChannel(row.value); break;
            case Kind::Import: if (onImport) onImport(); break;
            case Kind::File: if (onAuditionFile) onAuditionFile(juce::File(row.id.fromFirstOccurrenceOf(":", false, false))); break;
            case Kind::ChooseFolder: if (onChooseFolder) onChooseFolder(); break;
            case Kind::Filter: filterMenu().showMenuAsync(juce::PopupMenu::Options()); break;
        }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        const int index = (e.y - 3) / kRow;
        if (e.y < 3 || index >= static_cast<int>(rows_.size())) return;
        const Row row = rows_[static_cast<size_t>(index)];
        if (row.kind == Kind::File && onImportFile) onImportFile(juce::File(row.id.fromFirstOccurrenceOf(":", false, false)));
    }

    juce::PopupMenu itemMenu(const juce::String& id) {
        juce::PopupMenu menu;
        menu.addItem(i18n::tr(library_.isFavorite(id) ? "Tirar dos favoritos" : "Favoritar"), [this, id] {
            library_.toggleFavorite(id);
            refresh();
        });
        juce::PopupMenu tags;
        for (const auto& tag : Library::allTags())
            tags.addItem(i18n::tr(tag), true, library_.tagsOf(id).contains(tag), [this, id, tag] {
                library_.toggleTag(id, tag);
                refresh();
            });
        menu.addSubMenu(i18n::tr("Etiquetas"), tags);
        if (id.startsWith("file:")) {
            const juce::File file(id.fromFirstOccurrenceOf(":", false, false));
            menu.addItem(i18n::tr("Adicionar como canal"), [this, file] { if (onImportFile) onImportFile(file); });
        }
        return menu;
    }
    juce::PopupMenu filterMenu() {
        juce::PopupMenu menu;
        menu.addItem(i18n::tr("Tudo"), true, filter_.isEmpty(), [this] { setFilter({}); });
        for (const auto& tag : Library::allTags()) menu.addItem(i18n::tr(tag), true, filter_ == tag, [this, tag] { setFilter(tag); });
        menu.addSeparator();
        menu.addItem(i18n::tr("Procurar arquivos de novo"), [this] {
            library_.scan();
            refresh();
        });
        menu.addItem(i18n::tr("Trocar de pasta"), [this] { if (onChooseFolder) onChooseFolder(); });
        return menu;
    }

private:
    /** A linha de um item a partir do texto que o identifica; ignora o que não existe mais. */
    void addItem(const juce::String& id) {
        const auto rest = id.fromFirstOccurrenceOf(":", false, false);
        const int number = rest.getIntValue();
        if (id.startsWith("inst:") && number >= 0 && number <= static_cast<int>(zest::Instrument::External)) {
            rows_.push_back({Kind::Instrument, number, "+ " + instrumentName(static_cast<zest::Instrument>(number)), false, id});
        } else if (id.startsWith("fx:") && number >= 0 && number < zest::kEffectTypes) {
            rows_.push_back({Kind::Effect, number, "+ " + juce::String(zest::effectInfo(static_cast<zest::EffectType>(number)).name),
                             false, id});
        } else if (id.startsWith("file:") && juce::File::isAbsolutePath(rest)) {
            const auto tags = library_.tagsOf(id);
            auto text = juce::File(rest).getFileNameWithoutExtension();
            if (!tags.isEmpty()) text += juce::String::fromUTF8(" · ") + tags.joinIntoString(", ");
            rows_.push_back({Kind::File, 0, text, false, id});
        }
    }
    /** Adiciona o título da pasta e diz se ela está aberta. */
    bool folder(int index, const char* name) {
        rows_.push_back({Kind::Folder, index, name});
        return !closed_[static_cast<size_t>(index)];
    }
    const Project& project_;
    std::vector<Row> rows_;
    std::array<bool, 6> closed_{};
    Library library_;
    juce::String filter_;
};

/** O browser com rolagem. */
class BrowserScroll final : public juce::Viewport {
public:
    explicit BrowserScroll(Browser& browser) : browser_(browser) {
        setViewedComponent(&browser, false);
        setScrollBarsShown(true, false);
        setScrollBarThickness(8);
        setWantsKeyboardFocus(false);
        browser.onResize = [this] { fit(); };
    }
    void resized() override {
        juce::Viewport::resized();
        fit();
    }
    void fit() { browser_.setSize(juce::jmax(0, getWidth() - 8), juce::jmax(browser_.preferredHeight(), getHeight())); }

private:
    Browser& browser_;
};
