// A janela de configurações: as abas em cima e uma folha para cada uma, com quadros que dobram. Aqui ficam a moldura e as
// peças; o que cada aba mostra está em SettingsPages.cpp.
#pragma once
#include "NumberBox.hpp"
#include "ToolParts.hpp"

/** Uma folha: quadros um embaixo do outro, com os controles em linhas. Cada controle sabe ler e trocar o seu valor. */
class SettingsSheet final : public juce::Component {
public:
    static constexpr int kShift = 6; // a folha começa aqui na janela; os x são os da janela
    static constexpr int kWidth = 656, kLeft = 29, kRight = 638, kGap = 7;
    using Head = parts::Section::Head;
    using Read = std::function<bool()>;

    /** Começa um quadro embaixo do último. `height` é a dele aberto; `beside` fica ao lado do anterior. */
    parts::Section& section(const char* name, int height, bool folds = false, int left = kLeft, int right = kRight, bool beside = false) {
        if (beside) bottom_ = top_;
        else if (!sections_.empty()) top_ = bottom_ + kGap;
        auto& s = own<parts::Section>(name, *name == 0 ? Head::None : Head::Name, juce::Rectangle<int>(left - kShift, top_, right - left + 1, height), folds);
        addAndMakeVisible(s);
        bottom_ = juce::jmax(top_ + height, bottom_);
        sections_.push_back(&s);
        loose_ = false;
        s.onFold = [this] { arrange(); };
        return s;
    }
    /** Onde começa o primeiro quadro. */
    void start(int y, int height = 0) {
        top_ = y;
        bottom_ = y + height;
        foot_ = height > 0 ? 0 : 13;
    }
    /** O que vier agora fica solto, embaixo de tudo, com `height` de altura. */
    void loose(int height) {
        top_ = bottom_ + kGap;
        bottom_ = top_ + height;
        loose_ = true;
    }
    int bottom() const { return bottom_; }
    /** Abre o quadro com esse nome e diz onde ele ficou. */
    int unfold(const juce::String& name) {
        for (auto* s : sections_)
            if (s->name() == name) {
                s->fold(false);
                return s->getY();
            }
        return 0;
    }

    // As linhas: `x` na janela e `y` a partir do alto do quadro, sempre no meio da linha.
    parts::Lamp& lamp(int x, int y, const char* name, Read on, std::function<void()> flip, const char* hint = "", bool before = false, bool small = false) {
        auto& l = own<parts::Lamp>(name, hint, before);
        l.small = small;
        l.onClick = [this, flip = std::move(flip)] {
            flip();
            sync();
        };
        l.place(x, y);
        put(l, l.getBounds());
        follow([&l, on = std::move(on)] { l.set(on()); });
        return l;
    }
    /** Uma luz que só guarda uma preferência. */
    parts::Lamp& option(int x, int y, const char* name, const char* key, bool fallback, std::function<void()> then = {}) {
        return lamp(x, y, name, [key, fallback] { return prefs::flag(key, fallback); }, [key, fallback, then = std::move(then)] {
            prefs::toggle(key, fallback);
            if (then) then();
        });
    }
    parts::ListField& list(int x, int y, int width, const char* name, std::function<juce::String()> text, std::function<void(MenuBuilder&)> fill) {
        auto& f = own<parts::ListField>(name);
        f.fill = [this, fill = std::move(fill)](MenuBuilder& m) {
            fill(m);
            later();
        };
        put(f, {x, y - 11, width, 22});
        if (*name != 0) label(name, x + width + 7, y);
        follow([&f, text = std::move(text)] { f.setText(text()); });
        return f;
    }
    /** Uma lista fixa em que cada posição é um número guardado numa preferência. */
    parts::ListField& choice(int x, int y, int width, const char* name, const char* key, int fallback, std::vector<const char*> names, std::function<void()> then = {}) {
        const auto now = [key, fallback, count = static_cast<int>(names.size())] { return juce::jlimit(0, count - 1, prefs::number(key, fallback)); };
        return list(x, y, width, name, [now, names] { return i18n::tr(theme::utf8(names[static_cast<size_t>(now())])); }, [now, names, key, then](MenuBuilder& m) {
            for (int i = 0; i < static_cast<int>(names.size()); ++i)
                m.radio(theme::utf8(names[static_cast<size_t>(i)]), i == now(), [key, i, then] {
                    prefs::set(key, i);
                    if (then) then();
                });
        });
    }
    NumberBox& number(int x, int y, int width, const char* name, int low, int high, std::function<int()> get, std::function<void(int)> set, std::function<juce::String(int)> text = {}, bool before = false) {
        auto& box = own<NumberBox>(NumberBox::Style::Red);
        box.setPale();
        box.setRange(low, high);
        box.label = std::move(text);
        box.setTooltip(i18n::tr(theme::utf8(name)));
        box.onChange = std::move(set);
        put(box, {x, y - 12, width, 24});
        if (before) label(name, x - 6, y, juce::Justification::centredRight);
        else label(name, x + width + 6, y);
        follow([&box, get = std::move(get)] { box.set(get()); });
        return box;
    }
    juce::TextButton& button(juce::Rectangle<int> area, const char* text, std::function<void()> act, const char* icon = "") {
        auto& b = own<juce::TextButton>();
        parts::prepareButton(b, text, icon, text);
        b.getProperties().set("dark", "light");
        if (*icon != 0) b.setButtonText({});
        b.setName(theme::utf8(text));
        b.setButtonText(*icon != 0 ? juce::String() : i18n::tr(theme::utf8(text)));
        b.onClick = [this, act = std::move(act)] {
            act();
            later();
        };
        put(b, area);
        return b;
    }
    FineSlider& slider(int x, int y, int width, const char* name, double low, double high, double home, std::function<double()> get, std::function<void(double)> set, std::function<juce::String(double)> text, int marks = 4) {
        auto& s = own<FineSlider>();
        prepareSlider(s);
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setRange(low, high);
        s.setDoubleClickReturnValue(true, home);
        s.onValueChange = [&s, set = std::move(set), text, name] {
            set(s.getValue());
            s.setTooltip(i18n::tr(theme::utf8(name)) + "\t" + text(s.getValue()));
        };
        s.getProperties().set("glass", marks);
        put(s, {x - 6, y - 12, width + 11, 33});
        if (*name != 0) label(name, x + width + 11, y);
        follow([&s, get = std::move(get), text, name] {
            s.setValue(get(), juce::dontSendNotification);
            s.setTooltip(i18n::tr(theme::utf8(name)) + "\t" + text(s.getValue()));
        });
        return s;
    }
    void label(const char* text, int x, int y, juce::Justification where = juce::Justification::centredLeft, bool plain = false) {
        if (loose_) return;
        auto& s = *sections_.back();
        s.label(text, x - kShift, y + s.place().getY(), where, plain);
    }
    /** Um texto que muda. */
    Dialog::Text& text(juce::Rectangle<int> area, std::function<juce::String()> words, std::function<juce::Colour()> ink = {}) {
        auto& t = own<Dialog::Text>();
        put(t, area);
        follow([&t, words = std::move(words), ink = std::move(ink)] {
            if (ink) t.setInk(ink());
            t.set(words());
        });
        return t;
    }
    juce::TextEditor& field(juce::Rectangle<int> area, bool many, std::function<juce::String()> get, std::function<void(const juce::String&)> set) {
        auto& e = own<juce::TextEditor>();
        e.setMultiLine(many);
        e.setReturnKeyStartsNewLine(many);
        e.setFont(theme::font(11.2f));
        e.setIndents(5, many ? 5 : 3);
        e.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff363e45));
        e.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff2d363c));
        e.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff0f66bb));
        e.setColour(juce::TextEditor::textColourId, theme::text);
        e.setEscapeAndReturnKeysConsumed(false);
        e.onTextChange = [&e, set = std::move(set)] { set(e.getText()); };
        put(e, area);
        follow([&e, get = std::move(get)] {
            if (!e.hasKeyboardFocus(true) && e.getText() != get()) e.setText(get(), false);
        });
        return e;
    }
    template <typename T, typename... A>
    T& own(A&&... args) {
        auto* made = new T(std::forward<A>(args)...);
        parts_.add(made);
        return *made;
    }
    /** `area`: x na folha e y a partir do alto do quadro. Sem quadro, direto na folha. */
    void put(juce::Component& c, juce::Rectangle<int> area) {
        area.translate(-kShift, top_);
        if (loose_) {
            addAndMakeVisible(c);
            c.setBounds(area);
            below_.push_back({&c, area.getY()});
        } else {
            sections_.back()->add(c, area);
        }
    }
    /** Roda agora e a cada mudança. */
    void follow(std::function<void()> f) {
        f();
        follows_.push_back(std::move(f));
    }
    void sync() {
        for (const auto& f : follows_) f();
    }
    /** Chame depois do último quadro. */
    void finish(int least) {
        least_ = least;
        arrange();
    }
    std::function<void()> onHeight;

private:
    /** Um quadro dobrado puxa os de baixo para cima. */
    void arrange() {
        for (auto* s : sections_) {
            int up = 0;
            for (const auto* other : sections_)
                if (other->place().getBottom() <= s->place().getY()) up += other->place().getHeight() - other->getHeight();
            s->setTopLeftPosition(s->place().getX(), s->place().getY() - up);
        }
        int away = 0;
        for (const auto* s : sections_) away += s->place().getHeight() - s->getHeight();
        for (const auto& [c, y] : below_) c->setTopLeftPosition(c->getX(), y - away);
        const int end = bottom_ - away;
        setSize(kWidth, juce::jmax(least_, end + foot_));
        if (onHeight) onHeight();
    }
    void later() {
        juce::MessageManager::callAsync([safe = SafePointer<SettingsSheet>(this)] { if (safe != nullptr) safe->sync(); });
    }
    juce::OwnedArray<juce::Component> parts_;
    std::vector<parts::Section*> sections_;
    std::vector<std::function<void()>> follows_;
    std::vector<std::pair<juce::Component*, int>> below_;
    bool loose_ = true;
    int top_ = 15, bottom_ = 15, least_ = 0, foot_ = 13;
};

/** Uma tabela escura com cabeçalho: aparelhos MIDI, pastas e programas. Clique escolhe; o desenho da esquerda é um botão. */
class SettingsTable final : public juce::Component, public juce::TooltipClient {
public:
    struct Column {
        const char* name;
        int width; // a última vai até o fim
    };
    static constexpr int kHeader = 19, kRow = 19, kIcon = 28;
    SettingsTable(const char* hint, std::vector<Column> columns, const char* icon = "") : hint_(theme::utf8(hint)), columns_(std::move(columns)), icon_(icon) {
        setWantsKeyboardFocus(false);
        scroll_.onMove = [this] { repaint(); };
        addChildComponent(scroll_);
    }
    std::function<std::vector<juce::StringArray>()> rows;
    std::function<void(int)> onPick, onIcon, onMenu, onOpen;
    std::function<bool(int)> lit; // linha em uso: aparece mais clara
    bool header = true;
    int spare = 0; // linhas vazias a mais, para escolher um lugar novo

    int chosen() const { return chosen_; }
    void choose(int row) {
        chosen_ = row;
        repaint();
    }
    void refresh() {
        shown_ = rows ? rows() : std::vector<juce::StringArray>{};
        measure();
        repaint();
    }
    void resized() override {
        scroll_.setBounds(getWidth() - 13, 2, 11, getHeight() - 4);
        measure();
    }
    juce::Rectangle<int> rowArea(int row) const { return {1, 1 + (header ? kHeader : 0) + (row - first()) * kRow, getWidth() - (scroll_.isVisible() ? 15 : 2), kRow}; }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff2d363c));
        g.setColour(juce::Colour(0xff363e45));
        g.fillRect(getLocalBounds().reduced(1));
        const int left = *icon_ != 0 ? kIcon : 4;
        if (header) {
            g.setColour(juce::Colour(0xff252b2f));
            g.fillRect(1, 1, getWidth() - 2, kHeader);
            int x = left;
            g.setColour(theme::darkInk);
            g.setFont(parts::labelFont());
            for (const auto& c : columns_) {
                theme::drawText(g, i18n::tr(theme::utf8(c.name)), x + 3, 1, 300, kHeader, juce::Justification::centredLeft, false);
                x += c.width;
            }
        }
        const juce::Graphics::ScopedSaveState keep(g);
        g.reduceClipRegion(1, 1 + (header ? kHeader : 0), getWidth() - 2, getHeight() - 2 - (header ? kHeader : 0));
        for (int row = first(); row < count() && rowArea(row).getY() < getHeight(); ++row) {
            const auto r = rowArea(row);
            if (row % 2 == 0) {
                g.setColour(juce::Colour(0xff333b41));
                g.fillRect(r);
            }
            const bool real = row < static_cast<int>(shown_.size());
            if (row == chosen_) {
                g.setColour(juce::Colour(0xff0f62b4));
                g.fillRect(*icon_ != 0 ? r.withTrimmedLeft(kIcon) : r);
            }
            if (*icon_ != 0) theme::drawIcon(g, icon_, {static_cast<float>(r.getX()) + 6, static_cast<float>(r.getY()) + 2, 15, 15}, juce::Colour(row == hot_ ? 0xffffffff : 0xffb8c0c4), 13);
            if (!real) continue;
            const bool on = lit && lit(row);
            int x = left;
            g.setFont(theme::font(11.2f));
            const auto& cells = shown_[static_cast<size_t>(row)];
            for (int c = 0; c < juce::jmin(cells.size(), static_cast<int>(columns_.size())); ++c) {
                const int width = c + 1 < static_cast<int>(columns_.size()) ? columns_[static_cast<size_t>(c)].width : r.getRight() - x;
                g.setColour(row == chosen_ ? juce::Colours::white : on || !lit ? theme::darkInk.brighter(0.1f) : theme::darkInk.withAlpha(0.55f));
                theme::drawText(g, cells[c], x + 4, r.getY(), width - 8, r.getHeight() - 1, juce::Justification::centredLeft, true);
                x += width;
            }
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const int row = rowAt(e.getPosition());
        if (row < 0) return;
        choose(row);
        if (e.mods.isPopupMenu()) {
            if (onMenu) onMenu(row);
        } else if (*icon_ != 0 && e.x < kIcon) {
            if (onIcon) onIcon(row);
        } else if (onPick) {
            onPick(row);
        }
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override { if (const int row = rowAt(e.getPosition()); row >= 0 && onOpen && !e.mods.isPopupMenu()) onOpen(row); }
    void mouseMove(const juce::MouseEvent& e) override {
        const int row = rowAt(e.getPosition());
        if (row != hot_) hot_ = row, repaint();
    }
    void mouseExit(const juce::MouseEvent&) override { hot_ = -1, repaint(); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (scroll_.isVisible()) scroll_.setStart(scroll_.start() - (wheel.deltaY > 0 ? 3 : -3));
        else juce::Component::mouseWheelMove(e, wheel); // a folha é que rola
    }
    juce::String getTooltip() override { return i18n::tr(hint_); }

private:
    int count() const { return static_cast<int>(shown_.size()) + spare; }
    int fits() const { return juce::jmax(1, (getHeight() - 2 - (header ? kHeader : 0)) / kRow); }
    int first() const { return scroll_.isVisible() ? juce::roundToInt(scroll_.start()) : 0; }
    int rowAt(juce::Point<int> p) const {
        for (int row = first(); row < count(); ++row)
            if (rowArea(row).contains(p)) return row;
        return -1;
    }
    void measure() {
        scroll_.setVisible(count() > fits());
        scroll_.setRange(count(), fits(), 1);
    }
    juce::String hint_;
    std::vector<Column> columns_;
    const char* icon_;
    std::vector<juce::StringArray> shown_;
    ThinScroll scroll_{true};
    int chosen_ = -1, hot_ = -1;
};

class SettingsWindow final : public Dialog {
public:
    static constexpr int kWidth = 668, kHeight = 901, kTop = 66, kEdge = 6;
    struct Tab {
        const char* name; // na aba
        const char* title;
        const char* icon;
        juce::uint32 lit;
        int before = 0; // espaço antes dela
        std::function<void(SettingsSheet&)> build;
    };
    SettingsWindow(std::vector<Tab> tabs, int first, int height) : Dialog(""), tabs_(std::move(tabs)) {
        setSize(kWidth, juce::jlimit(320, kHeight, height));
        view_.setScrollBarsShown(false, false, true, false);
        view_.onScroll = [this] { showScroll(); };
        addAndMakeVisible(view_);
        scroll_.onMove = [this] { view_.setViewPosition(0, juce::roundToInt(scroll_.start())); };
        addChildComponent(scroll_);
        choose(first);
    }
    int chosen() const { return chosen_; }
    SettingsSheet& sheet() { return *sheet_; }
    /** Mostra um quadro da aba de agora, aberto. */
    void unfold(const char* section) {
        const int y = sheet_->unfold(theme::utf8(section));
        view_.setViewPosition(0, y);
        showScroll();
    }
    void choose(int index) {
        if (index == chosen_ && sheet_ != nullptr) return;
        chosen_ = juce::jlimit(0, static_cast<int>(tabs_.size()) - 1, index);
        const auto& tab = tabs_[static_cast<size_t>(chosen_)];
        setTitle(i18n::tr(theme::utf8("Configurações -")) + " " + i18n::tr(theme::utf8(tab.title)));
        view_.setViewedComponent(nullptr, false);
        sheet_ = std::make_unique<SettingsSheet>();
        sheet_->onHeight = [this] { showScroll(); };
        tab.build(*sheet_);
        sheet_->finish(view_.getHeight());
        view_.setViewedComponent(sheet_.get(), false);
        view_.setViewPosition(0, 0);
        showScroll();
        repaint();
    }
    juce::Rectangle<int> tabArea(int index) const {
        int x = 5;
        for (int i = 0;; ++i) {
            const auto& tab = tabs_[static_cast<size_t>(i)];
            const int width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::titles(), i18n::tr(theme::utf8(tab.name)))) + 22;
            x += tab.before;
            if (i == index) return {x, 34, width, 32};
            x += width;
        }
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff3c454b));
        g.setColour(juce::Colour(0xff283137));
        g.drawRect(getLocalBounds());
        const auto& now = tabs_[static_cast<size_t>(chosen_)];
        theme::drawIcon(g, now.icon, {6, 9, 17, 17}, juce::Colour(0xff6c757a), 16);
        g.setColour(juce::Colour(0xffd3d9dd));
        theme::Lines::start(theme::titles(), title(), static_cast<float>(getWidth()) - 60).draw(g, 28, 22);
        const juce::Rectangle<int> page(5, 65, getWidth() - 10, getHeight() - 70);
        g.setColour(juce::Colour(0xff4d565c));
        g.fillRect(page);
        g.setColour(juce::Colour(0xff2f383e));
        g.drawRect(page);
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
            const auto r = tabArea(i).toFloat();
            const bool on = i == chosen_;
            juce::Path p;
            const float top = r.getY() + 0.5f, bottom = r.getBottom() - 0.5f, end = r.getRight();
            p.startNewSubPath(r.getX() + 0.5f, bottom);
            p.lineTo(r.getX() + 0.5f, top + 4);
            p.quadraticTo(r.getX() + 0.5f, top, r.getX() + 5, top);
            p.lineTo(end - 20, top);
            p.quadraticTo(end - 15.5f, top, end - 13, top + 4.5f);
            p.lineTo(end + 1, bottom);
            g.setColour(juce::Colour(on ? 0xff252b2f : 0xff353a3e));
            g.fillPath(p);
            g.setColour(juce::Colour(on ? 0xff1d262c : 0xff2f383e));
            g.strokePath(p, juce::PathStrokeType(1));
            if (on) g.fillRect(r.getX(), bottom - 0.5f, r.getWidth() + 1, 1.0f);
            g.setColour(on ? juce::Colour(tabs_[static_cast<size_t>(i)].lit) : i == hot_ ? juce::Colours::white : juce::Colour(0xffadb3b6));
            theme::drawWords(g, theme::titles(), i18n::tr(theme::utf8(tabs_[static_cast<size_t>(i)].name)), r.getX() + 7, 54);
        }
    }
    void layout() override {
        closeButton().setBounds(getWidth() - 26, 7, 21, 21);
        view_.setBounds(kEdge, kTop, getWidth() - 2 * kEdge, getHeight() - kTop - kEdge);
        scroll_.setBounds(getWidth() - 20, kTop + 3, 12, getHeight() - kTop - kEdge - 6);
        if (sheet_ != nullptr) sheet_->finish(view_.getHeight());
        showScroll();
    }
    void mouseMove(const juce::MouseEvent& e) override { hover(tabAt(e.getPosition())); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    void mouseDown(const juce::MouseEvent& e) override {
        if (const int i = tabAt(e.getPosition()); i >= 0) choose(i);
        else Dialog::mouseDown(e);
    }

private:
    int tabAt(juce::Point<int> p) const {
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i)
            if (tabArea(i).withTrimmedRight(7).contains(p)) return i;
        return -1;
    }
    void hover(int index) {
        if (index == hot_) return;
        hot_ = index;
        repaint();
    }
    void showScroll() {
        if (sheet_ == nullptr) return;
        scroll_.setVisible(sheet_->getHeight() > view_.getHeight());
        scroll_.setRange(sheet_->getHeight(), view_.getHeight(), 58);
        scroll_.setStart(view_.getViewPositionY());
    }
    struct View final : juce::Viewport {
        std::function<void()> onScroll;
        void visibleAreaChanged(const juce::Rectangle<int>&) override { if (onScroll) onScroll(); }
    };
    std::vector<Tab> tabs_;
    std::unique_ptr<SettingsSheet> sheet_;
    View view_;
    ThinScroll scroll_{true};
    int chosen_ = -1, hot_ = -1;
};
