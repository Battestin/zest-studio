#include "ShortcutWindow.hpp"
#include "MidiWindow.hpp"
#include "Ask.hpp"
#include "Controls.hpp"
#include "Keys.hpp"
#include "Parts.hpp"
#include "Prefs.hpp"
#include "ToolParts.hpp"
#include <algorithm>
#include <array>

namespace {

using theme::utf8;
constexpr int kRow = 19;
constexpr const char *kPresets = "atalhos.modelos", *kPreset = "atalhos.modelo";

const juce::Colour kField(0xff353e44), kStripe(0xff313a40), kRim(0xff273036), kPicked(0xff1b5c9b), kFocus(0xff1367b8);

void well(juce::Graphics& g, juce::Rectangle<int> r) {
    g.setColour(kField);
    g.fillRect(r);
    g.setColour(kRim);
    g.drawRect(r);
}

/** O campo de busca: o que ele procura continua escrito com o cursor nele. */
struct SearchField final : juce::TextEditor {
    void paintOverChildren(juce::Graphics& g) override {
        juce::TextEditor::paintOverChildren(g);
        if (!isEmpty()) return;
        g.setColour(juce::Colour(0xff848a8e));
        g.setFont(getFont());
        theme::drawText(g, i18n::tr("Procurar um atalho"), getLocalBounds().withTrimmedLeft(6).withTrimmedBottom(1), juce::Justification::centredLeft);
    }
};

/** As janelas, à esquerda: a escolhida filtra a lista. */
class Places final : public juce::Component {
public:
    Places() { setWantsKeyboardFocus(false); }
    std::vector<std::pair<int, juce::String>> names; // -1: todas
    int chosen = -1;
    std::function<void()> onPick;
    void paint(juce::Graphics& g) override {
        well(g, getLocalBounds());
        g.setFont(theme::font(11.2f));
        for (size_t i = 0; i < names.size(); ++i) {
            const auto r = area(static_cast<int>(i));
            if (names[i].first == chosen) {
                g.setColour(kPicked);
                g.fillRect(r);
            }
            g.setColour(juce::Colour(0xffebf1f5));
            theme::drawText(g, names[i].second, r.withTrimmedLeft(3).withTrimmedBottom(1), juce::Justification::centredLeft);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        for (size_t i = 0; i < names.size(); ++i)
            if (area(static_cast<int>(i)).contains(e.getPosition())) chosen = names[i].first;
        repaint();
        if (onPick) onPick();
    }

private:
    juce::Rectangle<int> area(int row) const { return {1, 1 + row * kRow, getWidth() - 2, kRow}; }
};

/** A lista: a tecla e a ação. Dois cliques na tecla (ou Enter) esperam a tecla nova. */
class Table final : public juce::Component, public juce::TooltipClient {
public:
    struct Row {
        juce::String keys, name;
        bool clash = false, fixed = false;
    };
    static constexpr int kKeys = 144;
    Table() {
        setWantsKeyboardFocus(true);
        scroll_.onMove = [this] { repaint(); };
        addChildComponent(scroll_);
    }
    std::vector<Row> rows;
    std::function<void(int, keys::Combo)> onKey; // a tecla nova; inválida: sem tecla
    std::function<void(int)> onUsual;            // volta à de fábrica

    int chosen() const { return chosen_; }
    bool waiting() const { return waiting_; }
    void refresh(bool top) {
        const int fits = (getHeight() - 2) / kRow;
        scroll_.setVisible(static_cast<int>(rows.size()) > fits);
        scroll_.setRange(static_cast<double>(rows.size()), fits, 1);
        if (top) {
            chosen_ = -1, waiting_ = false;
            scroll_.setStart(0);
        }
        repaint();
    }
    void wait(int row) {
        if (row < 0 || row >= static_cast<int>(rows.size()) || rows[static_cast<size_t>(row)].fixed) return;
        chosen_ = row, waiting_ = true, typed_ = {}, changed_ = false;
        repaint();
    }
    /** Fica com a tecla apertada, se houve uma. */
    void take() {
        if (!std::exchange(waiting_, false)) return;
        repaint();
        if (changed_ && onKey) onKey(chosen_, typed_);
    }
    void resized() override {
        scroll_.setBounds(getWidth() - 17, 2, 13, getHeight() - 4);
        refresh(false);
    }
    void paint(juce::Graphics& g) override {
        well(g, getLocalBounds());
        const juce::Graphics::ScopedSaveState keep(g);
        g.reduceClipRegion(getLocalBounds().reduced(1));
        g.setFont(theme::font(11.2f));
        for (int row = first(); row < static_cast<int>(rows.size()) && area(row).getY() < getHeight(); ++row) {
            const auto r = area(row);
            const auto& it = rows[static_cast<size_t>(row)];
            const bool now = row == chosen_, asking = now && waiting_;
            if (row % 2 != 0 || now) {
                g.setColour(now ? kPicked : kStripe);
                g.fillRect(asking ? r.withTrimmedLeft(kKeys) : r);
            }
            const bool has = it.keys.isNotEmpty();
            g.setColour(juce::Colour(has || now ? 0xffebf1f5 : 0xffb9bfc3));
            theme::drawText(g, it.name, r.withTrimmedLeft(kKeys + 4).withTrimmedBottom(1), juce::Justification::centredLeft);
            const auto keys = asking && changed_ ? keys::textOf(typed_) : it.keys;
            const auto cell = r.withWidth(kKeys).withTrimmedLeft(4).withTrimmedBottom(1);
            if (asking) { // o campo com o texto marcado e o traço de escrever
                const int wide = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), i18n::tr(keys)));
                g.setColour(juce::Colour(0xff2f86dc));
                if (wide > 0) g.fillRect(cell.getX(), r.getY() + 1, wide, kRow - 2);
                g.setColour(juce::Colours::white);
                g.fillRect(cell.getX() + wide, r.getY() + 1, 1, kRow - 2);
            }
            g.setColour(it.clash ? juce::Colour(0xffe8504c) : juce::Colour(0xffebf1f5).withMultipliedAlpha(it.fixed ? 0.7f : 1.0f));
            theme::drawText(g, i18n::tr(keys), cell, juce::Justification::centredLeft);
        }
    }
    void paintOverChildren(juce::Graphics& g) override {
        if (!hasKeyboardFocus(true)) return;
        g.setColour(kFocus);
        g.drawRect(getLocalBounds().expanded(1), 3);
    }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override {
        take();
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int row = rowAt(e.getPosition());
        if (row != chosen_) take();
        if (row < 0) return;
        chosen_ = row;
        repaint();
        if (!e.mods.isPopupMenu()) return;
        MenuBuilder m;
        const bool fixed = rows[static_cast<size_t>(row)].fixed;
        m.item("Desistir da tecla nova", "Esc", [this] { waiting_ = false, repaint(); }, waiting_)
            .item(utf8("Voltar à tecla de fábrica"), "Shift+Ctrl+D", [this] { usual(); }, !fixed)
            .item("Ficar sem tecla", "Del", [this] { clear(); }, !fixed && rows[static_cast<size_t>(row)].keys.isNotEmpty());
        m.show();
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (const int row = rowAt(e.getPosition()); row >= 0 && e.x < kKeys && !e.mods.isPopupMenu()) wait(row);
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override { scroll_.setStart(scroll_.start() - (wheel.deltaY > 0 ? 3 : -3)); }
    bool keyPressed(const juce::KeyPress& key) override {
        const auto combo = keys::comboOf(key);
        if (combo == keys::parse("Shift+Ctrl+D") && chosen_ >= 0) return usual(), true;
        if (waiting_) { // qualquer outra tecla é a nova
            if (key == juce::KeyPress::escapeKey) waiting_ = false;
            else if (key == juce::KeyPress::returnKey) take();
            else if (key == juce::KeyPress::deleteKey && !changed_) clear();
            else if (keys::textOf(combo).isNotEmpty()) typed_ = combo, changed_ = true;
            repaint();
            return true;
        }
        if (key == juce::KeyPress::returnKey && chosen_ >= 0) return wait(chosen_), true;
        if (key == juce::KeyPress::deleteKey && chosen_ >= 0) return clear(), true;
        const bool up = key == juce::KeyPress::upKey, page = key == juce::KeyPress::pageUpKey || key == juce::KeyPress::pageDownKey;
        if (!up && !page && key != juce::KeyPress::downKey) return false;
        const int fits = (getHeight() - 2) / kRow, by = page ? (key == juce::KeyPress::pageUpKey ? -fits : fits) : up ? -1 : 1;
        chosen_ = juce::jlimit(0, juce::jmax(0, static_cast<int>(rows.size()) - 1), chosen_ + by);
        if (chosen_ < first()) scroll_.setStart(chosen_);
        if (chosen_ >= first() + fits) scroll_.setStart(chosen_ - fits + 1);
        repaint();
        return true;
    }
    juce::String getTooltip() override { return i18n::tr("Dois cliques na tecla para trocar"); }
    juce::Rectangle<int> area(int row) const { return {1, 1 + (row - first()) * kRow, getWidth() - 21, kRow}; }

private:
    int first() const { return scroll_.isVisible() ? juce::roundToInt(scroll_.start()) : 0; }
    int rowAt(juce::Point<int> p) const {
        for (int row = first(); row < static_cast<int>(rows.size()); ++row)
            if (area(row).contains(p)) return row;
        return -1;
    }
    void usual() {
        waiting_ = false;
        if (chosen_ >= 0 && !rows[static_cast<size_t>(chosen_)].fixed && onUsual) onUsual(chosen_);
    }
    void clear() {
        waiting_ = false;
        if (chosen_ >= 0 && !rows[static_cast<size_t>(chosen_)].fixed && onKey) onKey(chosen_, {});
    }
    ThinScroll scroll_{true};
    int chosen_ = -1;
    bool waiting_ = false, changed_ = false; // esperando a tecla; e já veio uma
    keys::Combo typed_;
};

/** Um quadro em que cada opção tem a tecla que a chama com o mouse. Duas nunca ficam com a mesma. */
class HeldKeys final : public parts::Section {
public:
    struct Option {
        const char* pref;
        int usual; // 0 nenhuma, 2 Shift, 4 Alt
        const char* name;
    };
    HeldKeys(const char* title, juce::Rectangle<int> place, const char* hint, std::vector<Option> options) : Section(title, Head::Name, place), options_(std::move(options)) {
        for (int i = 0; i < static_cast<int>(options_.size()); ++i) {
            auto& f = *fields_.emplace_back(std::make_unique<parts::ListField>(hint));
            f.fill = [this, i](MenuBuilder& m) {
                for (const int mods : {0, 4, 2}) m.pick(nameOf(mods), now(i) == mods, "", [this, i, mods] { set(i, mods); });
            };
            add(f, {20, place.getY() + 26 + 29 * i, 66, 23});
            label(options_[static_cast<size_t>(i)].name, 93, place.getY() + 38 + 29 * i, juce::Justification::centredLeft);
        }
        showNow();
    }

private:
    static const char* nameOf(int mods) { return mods == 0 ? "(nenhuma)" : mods == 4 ? "Alt" : "Shift"; }
    int now(int i) const { return prefs::number(options_[static_cast<size_t>(i)].pref, options_[static_cast<size_t>(i)].usual); }
    /** A opção que tinha esta tecla fica com a que esta aqui perde. */
    void set(int i, int mods) {
        const int before = now(i);
        for (int other = 0; other < static_cast<int>(options_.size()); ++other)
            if (other != i && now(other) == mods) prefs::set(options_[static_cast<size_t>(other)].pref, before);
        prefs::set(options_[static_cast<size_t>(i)].pref, mods);
        showNow();
    }
    void showNow() {
        for (size_t i = 0; i < fields_.size(); ++i) fields_[i]->setText(i18n::tr(nameOf(now(static_cast<int>(i)))));
    }
    std::vector<Option> options_;
    std::vector<std::unique_ptr<parts::ListField>> fields_;
};

class ShortcutWindow final : public Dialog {
public:
    explicit ShortcutWindow(ShortcutHome home)
        : Dialog("Gerenciar atalhos"), home_(std::move(home)), midi_("Janela de importar MIDI", {7, 28, 279, 121}, "Tecla que muda quando a janela aparece ao soltar um arquivo MIDI", {{midi::kAskKeys[0], midi::kAskMods[0], "Mostrar quando preciso"}, {midi::kAskKeys[1], midi::kAskMods[1], "Mostrar sempre"}, {midi::kAskKeys[2], midi::kAskMods[2], "Não mostrar"}}),
          clicks_("Duplo clique nos clipes de áudio", {7, 155, 279, 93}, "Tecla que muda o que o duplo clique abre", {{"playlist.duplo.propriedades", 4, "Mostrar as propriedades do clipe"}, {"playlist.duplo.canal", 0, "Mostrar os ajustes do canal"}}),
          list_("Ações", parts::Section::Head::Name, {293, 28, 622, 377}) {
        addAndMakeVisible(midi_);
        addAndMakeVisible(clicks_);
        addAndMakeVisible(list_);
        places_.names = {{-1, i18n::tr("<Tudo>")}};
        for (int p = 0; p < keys::kPlaces; ++p) places_.names.emplace_back(p, i18n::tr(utf8(keys::nameOf(static_cast<keys::Place>(p)))));
        std::sort(places_.names.begin() + 1, places_.names.end(), [](const auto& a, const auto& b) { return a.second.compareIgnoreCase(b.second) < 0; });
        places_.onPick = [this] { filter(true); };
        list_.add(places_, {304, 68, 119, 331});

        search_.setFont(theme::font(12.6f));
        search_.setIndents(4, 5);
        search_.setColour(juce::TextEditor::backgroundColourId, kField);
        search_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffebf1f5));
        search_.setColour(juce::TextEditor::outlineColourId, kRim);
        search_.setColour(juce::TextEditor::focusedOutlineColourId, kFocus);
        search_.onTextChange = [this] { filter(true); };
        search_.onEscapeKey = [this] { if (search_.isEmpty()) dismiss(); else search_.clear(); };
        list_.add(search_, {428, 66, 326, 27});
        clashes_.onClick = [this] {
            clashes_.set(!clashes_.on());
            filter(true);
        };
        clashes_.place(768, 79);
        list_.add(clashes_, clashes_.getBounds());

        table_.onKey = [this](int row, keys::Combo combo) { setKey(shown_[static_cast<size_t>(row)], combo); };
        table_.onUsual = [this](int row) { setKey(shown_[static_cast<size_t>(row)], actions_[shown_[static_cast<size_t>(row)]].usual); };
        list_.add(table_, {428, 98, 480, 301});

        const auto button = [this](juce::TextButton& b, const char* text, juce::Rectangle<int> area, std::function<void()> act) {
            parts::prepareButton(b, text, "", "");
            b.getProperties().set("dark", "light");
            b.onClick = std::move(act);
            addAndMakeVisible(b);
            b.setBounds(area);
        };
        button(reset_, "Desfazer as trocas", {6, 412, 101, 34}, [this] { discard(); });
        button(apply_, "Aplicar", {846, 412, 69, 34}, [this] {
            table_.take();
            keys::use(now_);
            prefs::set(kPreset, preset_);
            dismiss();
        });
        presetLabel_.where = juce::Justification::centredRight;
        addAndMakeVisible(presetLabel_);
        presetLabel_.setBounds(200, 418, 114, 20);
        presets_.fill = [this](MenuBuilder& m) { fillPresets(m); };
        addAndMakeVisible(presets_);
        presets_.setBounds(321, 413, 279, 32);

        preset_ = prefs::text(kPreset);
        now_ = base_ = keys::changes();
        actions_ = keys::actions();
        filter(true);
        setSize(922, 453);
    }
    juce::Component& firstFocus() override { return search_; }

private:
    // ---- a lista ----
    bool clashing(size_t i) const {
        const auto& a = actions_[i];
        const auto combo = a.now(now_);
        if (!combo.valid()) return false;
        return std::any_of(actions_.begin(), actions_.end(), [&](const keys::Action& o) { return &o != &a && o.place == a.place && o.now(now_) == combo; });
    }
    juce::String nameOf(const keys::Action& a) const { return i18n::tr(utf8(keys::nameOf(a.place))) + " > " + a.shown; }
    void filter(bool top) {
        shown_.clear();
        table_.rows.clear();
        const auto wanted = juce::StringArray::fromTokens(search_.getText(), " ", {});
        for (size_t i = 0; i < actions_.size(); ++i) {
            const auto& a = actions_[i];
            if (places_.chosen >= 0 && places_.chosen != static_cast<int>(a.place)) continue;
            Table::Row row{a.gesture.isNotEmpty() ? a.gesture : keys::textOf(a.now(now_)), nameOf(a), clashing(i), a.gesture.isNotEmpty()};
            if (clashes_.on() && !row.clash) continue;
            const auto all = i18n::tr(row.keys) + " " + row.name;
            if (!std::all_of(wanted.begin(), wanted.end(), [&](const juce::String& w) { return all.containsIgnoreCase(w); })) continue;
            shown_.push_back(i);
            table_.rows.push_back(std::move(row));
        }
        table_.refresh(top);
        reset_.setEnabled(now_ != base_);
        presets_.setText(preset_.isEmpty() ? i18n::tr(utf8("De fábrica¦atalhos")) : preset_);
    }
    void setKey(size_t which, keys::Combo combo) {
        const auto& a = actions_[which];
        if (combo == a.now(now_)) return;
        if (combo == a.usual) now_.erase(a.id());
        else now_[a.id()] = keys::textOf(combo);
        if (preset_.isEmpty()) preset_ = i18n::tr("Salvo sozinho"); // o de fábrica nunca muda
        store(preset_, now_);
        filter(false);
        juce::StringArray others;
        if (combo.valid())
            for (const auto& o : actions_)
                if (&o != &a && o.place == a.place && o.now(now_) == combo) others.add(o.shown.fromLastOccurrenceOf("> ", false, false));
        if (others.isEmpty()) return;
        auto message = i18n::tr(utf8("O atalho de # já é de outras ações:"));
        for (int i = 0; i < others.size(); ++i) message << "\n" << utf8("• ") << "#";
        others.insert(0, a.shown.fromLastOccurrenceOf("> ", false, false));
        ask::Box::Shape s;
        s.title = i18n::tr("Conflito de atalhos"), s.message = message, s.names = others, s.sign = '!', s.buttons = {i18n::tr("Ok")};
        ask::open(s, this, {});
    }
    void discard() {
        ask::confirm(i18n::tr("Quer mesmo desfazer todas as trocas deste modelo?"), {}, this, [this] {
            now_ = base_;
            if (preset_.isNotEmpty()) store(preset_, now_);
            filter(false);
        }, "", '?', "Desfazer as trocas?");
    }

    // ---- modelos ----
    static juce::DynamicObject::Ptr saved() {
        juce::DynamicObject::Ptr all = new juce::DynamicObject();
        if (auto* now = prefs::get(kPresets).getDynamicObject())
            for (const auto& p : now->getProperties()) all->setProperty(p.name, p.value);
        return all;
    }
    static juce::var pack(const keys::Changes& set) {
        auto* made = new juce::DynamicObject();
        for (const auto& [id, combo] : set) made->setProperty(id, combo);
        return made;
    }
    static keys::Changes unpack(const juce::var& packed) {
        keys::Changes set;
        if (auto* object = packed.getDynamicObject())
            for (const auto& p : object->getProperties())
                if (p.value.isString() && (p.value.toString().isEmpty() || keys::parse(p.value.toString()).valid())) set[p.name.toString()] = p.value.toString();
        return set;
    }
    static void store(const juce::String& name, const keys::Changes& set) {
        auto all = saved();
        all->setProperty(name, pack(set));
        prefs::set(kPresets, all.get());
    }
    static void forget(const juce::String& name) {
        auto all = saved();
        all->removeProperty(name);
        prefs::set(kPresets, all->getProperties().isEmpty() ? juce::var() : juce::var(all.get()));
    }
    void choosePreset(const juce::String& name) {
        preset_ = name;
        now_ = base_ = name.isEmpty() ? keys::Changes{} : unpack(saved()->getProperty(name));
        filter(false);
    }
    void saveAs(const juce::String& name) {
        if (name.trim().isEmpty()) return;
        preset_ = name.trim();
        store(preset_, now_);
        base_ = now_;
        filter(false);
    }
    void fillPresets(MenuBuilder& m) {
        m.header(utf8("Modelos de fábrica")).radio(utf8("De fábrica¦atalhos"), preset_.isEmpty(), [this] { choosePreset({}); });
        const auto mine = saved()->getProperties();
        if (!mine.isEmpty()) m.header("Modelos da pessoa");
        for (const auto& p : mine) m.radio(p.name.toString(), preset_ == p.name.toString(), [this, name = p.name.toString()] { choosePreset(name); });
        const bool own = preset_.isNotEmpty();
        const juce::Component::SafePointer<ShortcutWindow> safe(this);
        m.column().header("Gerenciar")
            .item("Salvar como", [safe] { ask::text("Salvar os atalhos", "Nome do modelo", "", [safe](const juce::String& name) { if (safe != nullptr) safe->saveAs(name); }); })
            .item("Excluir", [this] { forget(preset_), choosePreset({}); }, own)
            .item("Renomear", [safe] {
                ask::text("Renomear", "Nome do modelo", safe->preset_, [safe](const juce::String& name) {
                    if (safe == nullptr || name.trim().isEmpty() || name.trim() == safe->preset_) return;
                    forget(safe->preset_);
                    safe->saveAs(name);
                });
            }, own)
            .line()
            .item("Desfazer as trocas", [this] { discard(); }, now_ != base_)
            .line()
            .item("Importar", [safe] {
                safe->home_.open("Importar atalhos", {}, "*.zestkeys", [safe](const juce::File& file) {
                    if (safe == nullptr) return;
                    safe->now_ = unpack(juce::JSON::parse(file));
                    safe->saveAs(file.getFileNameWithoutExtension());
                });
            }, home_.open != nullptr)
            .item("Exportar", [safe] {
                safe->home_.save("Exportar atalhos", juce::File::createLegalFileName(safe->preset_), "zestkeys", [set = safe->now_](const juce::File& file) {
                    file.replaceWithText(juce::JSON::toString(pack(set)));
                });
            }, own && home_.save != nullptr);
    }

    ShortcutHome home_;
    std::vector<keys::Action> actions_;
    std::vector<size_t> shown_; // as que passaram na busca
    keys::Changes now_, base_;
    juce::String preset_; // vazio: o de fábrica
    HeldKeys midi_, clicks_;
    parts::Section list_;
    Places places_;
    SearchField search_;
    parts::Lamp clashes_{"Só os conflitos"};
    Table table_;
    juce::TextButton reset_, apply_;
    Dialog::Text presetLabel_{utf8("Modelo¦atalhos")};
    parts::ListField presets_{"Modelos de atalhos"};
};

} // namespace

std::unique_ptr<Dialog> makeShortcutWindow(ShortcutHome home) { return std::make_unique<ShortcutWindow>(std::move(home)); }
