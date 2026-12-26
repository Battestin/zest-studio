#include "Browser.hpp"
#include "Ask.hpp"
#include "Prefs.hpp"

namespace {
constexpr int kTitle = 24, kTabs = 33, kTop = 60, kFoot = 26, kPanel = 102, kPicker = 46;
constexpr float kScales[] = {0.72f, 0.86f, 1.0f, 1.24f, 1.6f, 2.0f};
constexpr const char* kPagesKey = "browser.abas";

juce::StringArray wordsOf(const juce::var& list) {
    juce::StringArray out;
    if (const auto* all = list.getArray())
        for (const auto& v : *all) out.add(v.toString());
    return out;
}
juce::var listOf(const juce::StringArray& words) {
    juce::Array<juce::var> out;
    for (const auto& word : words) out.add(word);
    return out;
}
bool opens(const shelf::Node& node) { return node.folder() || node.kind == shelf::Kind::Pattern; }
bool audible(const shelf::Node& node) { return node.type() == shelf::Type::Sample; }
bool written(const shelf::Node& node) { return node.type() == shelf::Type::Midi || node.type() == shelf::Type::Score; }

/** O desenho de um som, feito fora da tela. */
struct Drawing final : juce::ThreadPoolJob {
    using Sound = std::shared_ptr<const zest::SampleData>;
    Drawing(juce::File from, Sound ready, std::function<void(std::shared_ptr<const Browser::Wave>)> give)
        : juce::ThreadPoolJob("onda"), file(std::move(from)), sound(std::move(ready)), done(std::move(give)) {}
    JobStatus runJob() override {
        auto wave = std::make_shared<Browser::Wave>();
        if (sound == nullptr) {
            wave->failed = loadSample(file, sound).failed();
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            if (const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file)); reader != nullptr) {
                wave->bits = static_cast<int>(reader->bitsPerSample);
                wave->rate = static_cast<float>(reader->sampleRate);
            }
        }
        if (sound != nullptr && !sound->left.empty()) {
            const auto size = sound->left.size();
            if (wave->rate <= 0) wave->rate = sound->rate;
            wave->seconds = static_cast<double>(size) / sound->rate;
            wave->columns.resize(Browser::Wave::kColumns);
            for (size_t c = 0; c < wave->columns.size() && !shouldExit(); ++c) {
                const size_t from = c * size / wave->columns.size(), to = juce::jmax(from + 1, (c + 1) * size / wave->columns.size());
                float low = 0, high = 0;
                for (size_t i = from; i < juce::jmin(to, size); ++i) {
                    const float v = (sound->left[i] + sound->right[i]) * 0.5f;
                    low = juce::jmin(low, v);
                    high = juce::jmax(high, v);
                }
                wave->columns[c] = {low, high};
            }
        }
        if (!shouldExit()) done(std::move(wave));
        return jobHasFinished;
    }
    juce::File file;
    Sound sound;
    std::function<void(std::shared_ptr<const Browser::Wave>)> done;
};
} // namespace

Browser::Browser(const Project& project) : project_(project) {
    setWantsKeyboardFocus(true);
    setOpaque(true);
    words_.setFont(theme::font(11.2f));
    words_.setBorder({});
    words_.setIndents(8, 5);
    words_.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    words_.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    words_.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    words_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffc8ced2));
    words_.setInputRestrictions(120);
    words_.onTextChange = [this] {
        tree_.scroll = 0;
        build();
    };
    words_.onReturnKey = [this] { findNext(1); };
    words_.onEscapeKey = [this] {
        words_.setText({}, true);
        grabKeyboardFocus();
    };
    addAndMakeVisible(words_);
    index_.onReady = [this] { build(); };
    for (const auto tab : {Tab::All, Tab::Project, Tab::Plugins, Tab::Presets, Tab::Sounds, Tab::Starred}) {
        Page page;
        page.root = tab;
        if (tab == Tab::Presets) page.layout = Layout::Columns;
        pages_.push_back(page);
    }
    build();
}
Browser::~Browser() { drawer_.removeAllJobs(true, 4000); }

// ---------------- abas ----------------

float Browser::scaleOf(const Page& page) { return kScales[juce::jlimit(0, static_cast<int>(std::size(kScales)) - 1, page.zoom)]; }

void Browser::start() {
    if (const auto saved = prefs::get(kPagesKey); saved.size() > 0) {
        std::vector<Page> pages;
        for (const auto& v : *saved.getArray()) {
            Page p;
            const auto on = [&](const char* key, bool standard) { return static_cast<bool>(v.getProperty(key, standard)); };
            p.root = static_cast<Tab>(juce::jlimit(0, static_cast<int>(Tab::Search), static_cast<int>(v.getProperty("root", 0))));
            p.title = v.getProperty("title", {}).toString();
            p.target = v.getProperty("target", {}).toString();
            p.colour = static_cast<juce::uint32>(static_cast<juce::int64>(v.getProperty("colour", 0)));
            p.icon = v.getProperty("icon", {}).toString();
            p.zoom = juce::jlimit(0, 5, static_cast<int>(v.getProperty("zoom", 2)));
            p.hidden = on("hidden", false), p.onlyOne = on("onlyOne", false), p.icons = on("icons", true), p.images = on("images", true);
            p.preview = on("preview", true), p.waves = on("waves", false), p.parents = on("parents", false);
            p.ownWidth = on("ownWidth", false), p.frozen = on("frozen", false);
            p.width = v.getProperty("width", 0);
            p.layout = static_cast<Layout>(juce::jlimit(0, 2, static_cast<int>(v.getProperty("layout", 0))));
            p.rules.sort = juce::jlimit(0, 2, static_cast<int>(v.getProperty("sort", 0)));
            p.rules.group = on("group", true), p.rules.extensions = on("extensions", false), p.rules.unknown = on("unknown", false);
            p.kept = wordsOf(v.getProperty("kept", {}));
            p.open = p.frozen ? p.kept : wordsOf(v.getProperty("open", {}));
            pages.push_back(std::move(p));
        }
        if (std::any_of(pages.begin(), pages.end(), [](const Page& p) { return !p.hidden; })) pages_ = std::move(pages);
    }
    page_ = juce::jlimit(0, static_cast<int>(pages_.size()) - 1, prefs::number("browser.aba", 0));
    if (now().hidden) showPage(0);
    if (prefs::flag("browser.indice", true) && prefs::flag("browser.indice.inicio", true)) index_.start(shelf_.places());
    build();
}

void Browser::savePages() const {
    juce::Array<juce::var> list;
    for (const auto& p : pages_) {
        auto* v = new juce::DynamicObject();
        v->setProperty("root", static_cast<int>(p.root));
        v->setProperty("title", p.title);
        v->setProperty("target", p.target);
        v->setProperty("colour", static_cast<juce::int64>(p.colour));
        v->setProperty("icon", p.icon);
        v->setProperty("zoom", p.zoom);
        for (const auto& [key, on] : std::initializer_list<std::pair<const char*, bool>>{{"hidden", p.hidden}, {"onlyOne", p.onlyOne}, {"icons", p.icons}, {"images", p.images}, {"preview", p.preview},
                                                                                         {"waves", p.waves}, {"parents", p.parents}, {"ownWidth", p.ownWidth}, {"frozen", p.frozen},
                                                                                         {"group", p.rules.group}, {"extensions", p.rules.extensions}, {"unknown", p.rules.unknown}})
            v->setProperty(key, on);
        v->setProperty("width", p.width);
        v->setProperty("layout", static_cast<int>(p.layout));
        v->setProperty("sort", p.rules.sort);
        v->setProperty("open", listOf(p.open));
        v->setProperty("kept", listOf(p.kept));
        list.add(juce::var(v));
    }
    prefs::set(kPagesKey, list);
    prefs::set("browser.aba", page_);
}

juce::String Browser::titleOf(const Page& page) const {
    static constexpr const char* names[] = {"TUDO¦aba", "PROJETO¦aba", "PLUGINS¦aba", "MODELOS¦aba", "SONS¦aba", "FAVORITOS¦aba", "", ""};
    if (page.title.isNotEmpty()) return page.title;
    if (page.root == Tab::Search) return page.target;
    if (page.root == Tab::Folder) return i18n::tr(shelf_.find(page.target).text);
    return i18n::tr(names[static_cast<int>(page.root)]);
}

int Browser::visiblePages() const {
    return static_cast<int>(std::count_if(pages_.begin(), pages_.end(), [](const Page& p) { return !p.hidden; }));
}
juce::Rectangle<int> Browser::tabArea(int page) const {
    int before = 0;
    for (int i = 0; i < page; ++i) before += pages_[static_cast<size_t>(i)].hidden ? 0 : 1;
    const int cell = juce::jmin(60, (getWidth() - 2) / juce::jmax(1, visiblePages()));
    return {2 + before * cell, kTitle + 4, cell - 3, 25};
}

void Browser::showPage(int index) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) return;
    if (pages_[static_cast<size_t>(index)].hidden) {
        const auto next = std::find_if(pages_.begin(), pages_.end(), [](const Page& p) { return !p.hidden; });
        if (next == pages_.end()) pages_[static_cast<size_t>(index)].hidden = false;
        else index = static_cast<int>(next - pages_.begin());
    }
    const int width = now().ownWidth ? now().width : 0;
    page_ = index;
    folder_ = {};
    savePages();
    build();
    if (host.width && (now().ownWidth ? now().width : 0) != width) host.width();
}

void Browser::addPage(Page page) {
    page.hidden = false;
    pages_.insert(pages_.begin() + page_ + 1, std::move(page));
    showPage(page_ + 1);
}

void Browser::show(Tab tab, const juce::String& target) {
    words_.setText({}, false);
    filter_.clear();
    type_ = shelf::Type::Other;
    const auto found = std::find_if(pages_.begin(), pages_.end(), [tab](const Page& p) { return p.root == tab && !p.hidden; });
    if (found != pages_.end()) showPage(static_cast<int>(found - pages_.begin()));
    else showPage(0);
    juce::String key;
    for (const auto& root : shelf_.roots(now().root))
        if (key.isEmpty()) key = "|" + root.id;
    if (tab == Tab::Project || tab == Tab::Plugins) now().open.addIfNotAlreadyThere(key);
    if (target.isNotEmpty()) {
        const auto wanted = tab == Tab::Project ? "project/" + target : target;
        key = key.startsWith("|" + wanted.upToFirstOccurrenceOf("/", false, false)) && (tab == Tab::Project || (tab == Tab::Plugins && wanted.containsChar('/'))) ? key + "|" + wanted : "|" + wanted;
        now().open.addIfNotAlreadyThere(key);
        folder_ = key;
    }
    build();
    current_ = key;
    reveal(key);
}

// ---------------- a lista ----------------

void Browser::refresh() { build(); }

void Browser::reread() {
    shelf_.forget();
    waves_.clear();
    if (prefs::flag("browser.indice", true)) index_.start(shelf_.places());
    build();
}

/** Fecha todas as pastas; numa aba congelada, volta a como ela foi guardada. */
void Browser::collapse() {
    now().open = now().frozen ? now().kept : juce::StringArray();
    tree_.scroll = 0;
    savePages();
    build();
}

void Browser::build() {
    tree_.rows.clear();
    side_.rows.clear();
    const auto& page = now();
    if (searching() || filtered() || page.root == Tab::Search) buildSearch(tree_);
    else if (page.root == Tab::Folder) {
        if (const auto node = shelf_.find(page.target, page.rules); node.text.isNotEmpty()) place(tree_, node, {}, 0);
    } else {
        for (const auto& node : shelf_.roots(page.root)) place(tree_, node, {}, 0);
    }
    if (page.layout != Layout::Standard) {
        const auto open = std::find_if(tree_.rows.begin(), tree_.rows.end(), [this](const Row& r) { return r.key == folder_; });
        if (open != tree_.rows.end())
            for (auto& node : shelf_.children(open->node, page.rules)) {
                if (node.folder()) continue;
                Row row;
                row.key = open->key + "|" + node.id;
                row.node = std::move(node);
                side_.rows.push_back(std::move(row));
            }
    }
    // os traços: em cada nível, o de cima só continua se ainda vier outra pasta dele
    unsigned coming = 0;
    for (auto it = tree_.rows.rbegin(); it != tree_.rows.rend(); ++it) {
        it->lines = coming;
        coming &= (1u << juce::jmin(31, it->depth)) - 1u;
        if (it->depth > 0 && opens(it->node)) coming |= 1u << juce::jmin(31, it->depth - 1);
    }
    const auto a = areas();
    measure(tree_, a.list);
    measure(side_, a.side);
    over_ = {};
    repaint();
}

void Browser::place(Pane& pane, Node node, const juce::String& parent, int depth) {
    if (depth > 24 || (now().layout != Layout::Standard && !node.folder())) return;
    Row row;
    row.key = parent + "|" + node.id;
    row.depth = depth;
    row.open = opens(node) && now().open.contains(row.key);
    row.node = std::move(node);
    pane.rows.push_back(row);
    if (row.open)
        for (auto& child : shelf_.children(row.node, now().rules)) place(pane, std::move(child), row.key, depth + 1);
}

/** Uma lista simples com tudo o que tem as palavras, as etiquetas e o tipo pedidos: primeiro o do projeto e as pastas. */
void Browser::buildSearch(Pane& pane) {
    const auto& page = now();
    const auto text = searching() ? words_.getText().trim() : page.root == Tab::Search ? page.target : juce::String();
    const auto words = juce::StringArray::fromTokens(text, " ", "\"");
    std::set<juce::String> done;
    const bool parents = prefs::flag("browser.mostrar.pasta") || page.parents;
    const auto wanted = [&](const Node& n) {
        if (n.text.isEmpty() || !shelf::matches(n.text, words)) return false;
        if (type_ != shelf::Type::Other && n.type() != type_) return false;
        if (filter_.isEmpty()) return true;
        int found = 0;
        for (const auto& tag : filter_) found += (tag == "*" ? library_.isFavorite(n.id) : library_.tagsOf(n.id).contains(tag)) ? 1 : 0;
        return all_ ? found == filter_.size() : found > 0;
    };
    const auto add = [&](Node n) {
        if (!wanted(n) || !done.insert(n.id).second) return;
        if (parents && n.file != juce::File()) n.aside = " (" + n.file.getParentDirectory().getFileName() + ")";
        Row row;
        row.key = "|" + n.id;
        row.open = opens(n) && page.open.contains(row.key);
        row.node = std::move(n);
        pane.rows.push_back(row);
        if (row.open)
            for (auto& child : shelf_.children(row.node, page.rules)) place(pane, std::move(child), row.key, 1);
    };
    // dentro da pasta escolhida, só o que há nela e nas de dentro
    Node inside;
    if (inFolder_ && current_.isNotEmpty()) {
        inside = shelf_.find(current_.fromLastOccurrenceOf("|", false, false));
        if (!inside.folder()) inside = shelf_.find(current_.upToLastOccurrenceOf("|", false, false).fromLastOccurrenceOf("|", false, false));
    }
    if (!filter_.isEmpty())
        for (const auto& id : library_.favorites()) add(shelf_.find(id, page.rules));
    if (!filter_.isEmpty())
        for (const auto& id : library_.tagged(filter_, false)) add(shelf_.find(id, page.rules));
    const auto walk = [&](auto&& self, const Node& node, int depth) -> void {
        if (depth > 6 || pane.rows.size() > 3000) return;
        for (auto& child : shelf_.children(node, page.rules)) {
            if (child.kind == Kind::File && child.file != juce::File()) continue; // esses vêm do índice
            if (prefs::flag("browser.buscar.pastas", true) || !child.folder()) add(child);
            if (child.folder() && child.kind != Kind::Directory) self(self, child, depth + 1);
        }
    };
    if (inside.text.isEmpty() || inside.kind == Kind::Folder) {
        const bool any = inside.text.isEmpty();
        if (any)
            for (const auto* id : {"project", "plugins", "models"}) walk(walk, shelf_.find(id), 0);
        else walk(walk, inside, 0);
        if (!any) return;
    }
    const bool folders = prefs::flag("browser.buscar.pastas", true);
    for (const bool folder : {true, false}) // as pastas antes dos arquivos
        for (const auto& entry : index_.entries()) {
            if (entry.folder != folder || (folder && !folders) || pane.rows.size() > 3000) continue;
            if (inside.kind == Kind::Directory && inside.text.isNotEmpty() && !entry.file.isAChildOf(inside.file)) continue;
            if (!shelf::matches(entry.file.getFileName(), words)) continue;
            add(folder ? shelf_.ofFolder(entry.file) : shelf_.ofFile(entry.file, page.rules));
        }
}

void Browser::measure(Pane& pane, const juce::Rectangle<int>& area) {
    const float scale = scaleOf(now());
    const bool cards = &pane == &side_ && now().layout == Layout::Samples;
    int y = 0;
    for (auto& row : pane.rows) {
        row.y = y;
        const float tall = cards ? 64 : opens(row.node) ? (row.node.tall ? 27.0f : 23.0f) : row.node.type() == shelf::Type::Sample && now().waves ? 37.0f : 21.0f;
        row.height = juce::roundToInt(tall * scale);
        y += row.height;
    }
    pane.total = y;
    pane.scroll = juce::jlimit(0, juce::jmax(0, pane.total - area.getHeight()), pane.scroll);
}

void Browser::scrollTo(Pane& pane, int y) {
    const auto a = areas();
    pane.scroll = juce::jlimit(0, juce::jmax(0, pane.total - (&pane == &tree_ ? a.list : a.side).getHeight()), y);
    repaint();
}

/** Rola o suficiente para a linha aparecer; uma pasta aberta, com o que couber do que há nela. */
void Browser::reveal(const juce::String& key) {
    const bool side = std::any_of(side_.rows.begin(), side_.rows.end(), [&](const Row& r) { return r.key == key; });
    auto& pane = paneOf(side);
    const auto found = std::find_if(pane.rows.begin(), pane.rows.end(), [&](const Row& r) { return r.key == key; });
    if (found == pane.rows.end()) return;
    int end = found->y + found->height;
    for (auto it = std::next(found); it != pane.rows.end() && it->depth > found->depth; ++it) end = it->y + it->height;
    const int room = (side ? areas().side : areas().list).getHeight();
    int to = pane.scroll;
    if (end > to + room) to = juce::jmin(end - room, found->y);
    if (found->y < to) to = found->y;
    scrollTo(pane, to);
}

juce::Rectangle<int> Browser::areaOf(const Row& row) const {
    const auto a = areas();
    const bool side = std::any_of(side_.rows.begin(), side_.rows.end(), [&](const Row& r) { return r.key == row.key; });
    const auto& list = side ? a.side : a.list;
    return {list.getX(), list.getY() + row.y - (side ? side_ : tree_).scroll, list.getWidth(), row.height};
}

void Browser::toggle(const juce::String& key, const Node& node) {
    auto& page = now();
    if (page.open.contains(key)) {
        page.open.removeString(key);
        for (int i = page.open.size(); --i >= 0;)
            if (page.open[i].startsWith(key + "|")) page.open.remove(i);
        savePages();
        return build();
    }
    if (page.onlyOne)
        for (int i = page.open.size(); --i >= 0;)
            if (!key.startsWith(page.open[i] + "|")) page.open.remove(i);
    page.open.add(key);
    if (node.kind == Kind::Directory) shelf_.forget(); // abrir de novo mostra o que mudou no disco
    savePages();
    build();
    reveal(key);
}

/** Abre a pasta e tudo o que há dentro dela. */
void Browser::expand(const juce::String& key, const Node& node, int deepest) {
    now().open.addIfNotAlreadyThere(key);
    if (deepest <= 0 || now().open.size() > 400) return;
    for (const auto& child : shelf_.children(node, now().rules))
        if (opens(child)) expand(key + "|" + child.id, child, deepest - 1);
}

void Browser::remember(const juce::String& key) {
    if (visit_ >= 0 && visited_[static_cast<size_t>(visit_)] == key) return;
    visited_.resize(static_cast<size_t>(visit_ + 1));
    visited_.push_back(key);
    if (visited_.size() > 100) visited_.erase(visited_.begin());
    visit_ = static_cast<int>(visited_.size()) - 1;
}
void Browser::travel(int by) {
    const int next = visit_ + by;
    if (next < 0 || next >= static_cast<int>(visited_.size())) return;
    visit_ = next;
    const auto key = visited_[static_cast<size_t>(next)];
    for (int at = key.lastIndexOf("|"); at > 0; at = key.substring(0, at).lastIndexOf("|")) now().open.addIfNotAlreadyThere(key.substring(0, at));
    build();
    for (const auto* pane : {&tree_, &side_})
        for (const auto& row : pane->rows)
            if (row.key == key) chosen_ = row.node;
    current_ = key;
    reveal(key);
}

void Browser::select(const Row& row, bool hear) {
    chosen_ = row.node;
    current_ = row.key;
    remember(row.key);
    if (now().layout != Layout::Standard && row.node.folder()) {
        folder_ = row.key;
        side_.scroll = 0;
        build();
    }
    if (hear) hearNode(row.node, 0, false);
    repaint();
}

bool Browser::choose(const juce::String& id) {
    for (const auto* pane : {&tree_, &side_})
        for (const auto& row : pane->rows)
            if (row.node.id == id) {
                const Row found = row;
                select(found, false);
                reveal(found.key);
                return true;
            }
    return false;
}

bool Browser::step(int by, bool sending) {
    const bool side = now().layout != Layout::Standard && !side_.rows.empty();
    const auto& rows = paneOf(side).rows;
    int at = by > 0 ? -1 : static_cast<int>(rows.size());
    for (int i = 0; i < static_cast<int>(rows.size()); ++i)
        if (rows[static_cast<size_t>(i)].key == current_) at = i;
    for (at += by; at >= 0 && at < static_cast<int>(rows.size()); at += by) {
        const Row row = rows[static_cast<size_t>(at)];
        if (sending && row.node.folder()) continue;
        select(row, !sending);
        reveal(row.key);
        if (sending && host.send) host.send(row.node, Send::ToSelected);
        return true;
    }
    return false;
}

void Browser::hearNode(const Node& node, float from, bool whole) {
    if (audible(node) || (written(node) && prefs::flag("browser.tocar.notas", true))) {
        if (host.hear) host.hear(node, from, whole || prefs::flag("browser.previa.inteira"));
        startTimerHz(30);
    }
}

/** Enquanto algo toca, o traço da prévia anda. */
void Browser::timerCallback() {
    const float place = host.heard ? host.heard() : -1.0f;
    if (place != heard_) {
        heard_ = place;
        repaint(areas().panel);
    }
    if (place < 0) stopTimer();
}

std::shared_ptr<const Browser::Wave> Browser::waveOf(const Node& node) {
    const auto found = waves_.find(node.id);
    if (found != waves_.end()) return found->second;
    if (waves_.size() > 300) waves_.clear();
    waves_[node.id] = nullptr;
    auto ready = node.kind == Kind::Sound && host.sound ? host.sound(node) : nullptr;
    if (ready == nullptr && !node.file.existsAsFile()) return nullptr;
    drawer_.addJob(new Drawing(node.file, std::move(ready),
                               [safe = juce::WeakReference<Browser>(this), id = node.id](std::shared_ptr<const Wave> wave) {
                                   juce::MessageManager::callAsync([safe, id, wave = std::move(wave)] {
                                       if (safe == nullptr) return;
                                       safe->waves_[id] = wave;
                                       safe->repaint();
                                   });
                               }),
                   true);
    return nullptr;
}

// ---------------- busca e etiquetas ----------------

void Browser::find() {
    words_.grabKeyboardFocus();
    words_.selectAll();
}
void Browser::search(const juce::String& words) {
    words_.setText(words, false);
    words_.onTextChange();
}
void Browser::findNext(int by) {
    if (!step(by, false) && !tree_.rows.empty()) { // chegou ao fim: volta ao começo
        current_ = {};
        step(by, false);
    }
}
void Browser::setTagsOpen(bool on) {
    tagsOpen_ = on;
    if (!on) {
        filter_.clear();
        type_ = shelf::Type::Other;
        tagging_ = {};
    }
    resized();
    build();
}
void Browser::filterTag(const juce::String& tag) {
    if (filter_.contains(tag)) filter_.removeString(tag);
    else filter_.add(tag);
    tree_.scroll = 0;
    build();
}
void Browser::filterType(shelf::Type type) {
    type_ = type_ == type ? shelf::Type::Other : type;
    tree_.scroll = 0;
    build();
}

// ---------------- medidas ----------------

Browser::Areas Browser::areas() const {
    Areas a;
    const int w = getWidth(), h = getHeight();
    const bool above = prefs::flag("browser.busca.em.cima");
    a.title = {0, 0, w, kTitle};
    a.tabs = {0, kTitle, w, kTabs};
    int top = kTop, bottom = h - 4;
    const int foot = above ? top - 1 : h - kFoot;
    if (above) top += kFoot + 1;
    else bottom = h - kFoot - 4;
    a.tagsButton = {13, foot, 41, 22};
    a.words = {57, foot, w - 24 - 57, 22};
    a.inFolder = {w - 44, foot + 2, 18, 18};
    a.lens = {w - 22, foot, 20, 22};
    if (tagsOpen_) {
        int height = 0;
        chips(w - 26, height);
        a.tags = {13, bottom - height, w - 14, height};
        bottom -= height + 1;
    }
    if (now().preview && now().layout != Layout::Samples && h > 320) {
        a.panel = {13, bottom - kPanel, w - 14, kPanel};
        bottom -= kPanel + 7;
    }
    a.rail = {0, top, 13, bottom - top};
    a.list = {13, top, w - 13, bottom - top};
    if (now().layout != Layout::Standard) {
        const int split = juce::jlimit(60, juce::jmax(60, w - 120), divide_);
        a.side = a.list.withTrimmedLeft(split + 4).withTrimmedRight(13);
        a.sideRail = {w - 13, top, 13, bottom - top};
        a.divider = {13 + split, top, 4, bottom - top};
        a.list.setWidth(split);
    }
    return a;
}

/** Os botões das etiquetas, em quantas linhas forem precisas, embaixo da linha do tipo. */
std::vector<Browser::Chip> Browser::chips(int width, int& height) const {
    std::vector<Chip> out{{"*", {4, 22, 20, 18}}};
    int x = 27, y = 22;
    for (const auto& tag : library_.tagNames()) {
        const int wide = juce::roundToInt(juce::GlyphArrangement::getStringWidth(theme::font(11.2f), i18n::tr(tag))) + 14;
        if (x + wide > width && x > 27) x = 4, y += 21;
        out.push_back({tag, {x, y, wide, 18}});
        x += wide + 3;
    }
    height = juce::jmax(kPicker, y + 23);
    return out;
}
juce::Rectangle<int> Browser::playArea() const {
    const auto p = areas().panel;
    return p.isEmpty() ? p : juce::Rectangle<int>(p.getX() + 5, p.getBottom() - 16, 22, 12);
}
juce::Rectangle<int> Browser::volumeArea() const {
    const auto p = areas().panel;
    return p.isEmpty() ? p : juce::Rectangle<int>(p.getX() + 34, p.getBottom() - 16, 57, 12);
}
juce::Rectangle<int> Browser::copyArea() const {
    const auto p = areas().panel;
    return p.isEmpty() ? p : juce::Rectangle<int>(p.getRight() - 16, p.getBottom() - 17, 14, 14);
}

void Browser::resized() {
    const auto a = areas();
    words_.setBounds(a.words.withTrimmedRight(22));
    measure(tree_, a.list);
    measure(side_, a.side);
    repaint();
}

juce::Point<int> Browser::inWindow(juce::Point<int> p) const {
    const auto* parent = host.names != nullptr ? host.names->getParentComponent() : nullptr;
    return parent != nullptr ? parent->getLocalPoint(this, p) : p;
}

// ---------------- mouse ----------------

const Browser::Row* Browser::rowAt(const Spot& spot) const {
    const auto& rows = (spot.side ? side_ : tree_).rows;
    return (spot.part == Part::Row || spot.part == Part::Star) && spot.index >= 0 && spot.index < static_cast<int>(rows.size()) ? &rows[static_cast<size_t>(spot.index)] : nullptr;
}

Browser::Spot Browser::spotAt(juce::Point<int> p) const {
    const auto a = areas();
    if (a.title.contains(p)) return {p.x >= 6 && p.x < 18 ? Part::Options : p.x >= 19 && p.x < 32 ? Part::Up : p.x >= 33 && p.x < 47 ? Part::Reread : Part::None};
    if (a.tabs.contains(p)) {
        for (int i = 0; i < static_cast<int>(pages_.size()); ++i)
            if (!pages_[static_cast<size_t>(i)].hidden && tabArea(i).expanded(2, 4).contains(p)) return {Part::Tab, i};
        return {};
    }
    if (a.rail.contains(p)) return {p.y < a.rail.getY() + 16 ? Part::RailUp : p.y >= a.rail.getBottom() - 16 ? Part::RailDown : Part::Rail};
    if (a.divider.expanded(1, 0).contains(p)) return {Part::Divider};
    if (a.sideRail.contains(p)) return {Part::SideRail};
    for (const bool side : {false, true}) {
        const auto& list = side ? a.side : a.list;
        if (!list.contains(p)) continue;
        const auto& pane = side ? side_ : tree_;
        const int y = p.y - list.getY() + pane.scroll;
        const auto found = std::upper_bound(pane.rows.begin(), pane.rows.end(), y, [](int at, const Row& r) { return at < r.y + r.height; });
        if (found == pane.rows.end()) return {};
        const bool star = found->node.lasting() && !found->node.folder() && p.x >= list.getRight() - 20;
        return {star ? Part::Star : Part::Row, static_cast<int>(found - pane.rows.begin()), side};
    }
    if (a.panel.contains(p)) {
        if (audible(chosen_) || written(chosen_)) {
            if (playArea().expanded(2).contains(p)) return {Part::Play};
            if (volumeArea().expanded(3, 2).contains(p)) return {Part::Volume};
        }
        if (audible(chosen_)) return {copyArea().expanded(2).contains(p) ? Part::Copy : Part::Wave};
        return {};
    }
    if (a.tags.contains(p)) {
        const auto q = p - a.tags.getPosition();
        if (q.y < 20) {
            if (q.x < 60) return {Part::Type};
            const int right = a.tags.getWidth() - q.x;
            return {right < 32 ? Part::All : right < 66 ? Part::Any : Part::None};
        }
        int height = 0;
        const auto all = chips(getWidth() - 26, height);
        for (int i = 0; i < static_cast<int>(all.size()); ++i)
            if (all[static_cast<size_t>(i)].area.contains(q)) return {Part::Chip, i};
        return {};
    }
    if (a.tagsButton.contains(p)) return {Part::Tags};
    if (a.inFolder.contains(p)) return {Part::InFolder};
    if (a.lens.contains(p)) return {Part::Lens};
    return {};
}

void Browser::mouseMove(const juce::MouseEvent& e) {
    const auto spot = spotAt(e.getPosition());
    if (spot == over_) return;
    over_ = spot;
    setMouseCursor(spot.part == Part::Divider ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    getProperties().set("menu", spot.part == Part::Tab || spot.part == Part::Row || spot.part == Part::Chip); // o sinal do botão direito, na dica
    repaint();
}
void Browser::mouseExit(const juce::MouseEvent&) {
    over_ = {};
    repaint();
}

void Browser::mouseDown(const juce::MouseEvent& e) {
    const auto a = areas();
    const auto p = e.getPosition();
    const auto spot = spotAt(p);
    over_ = held_ = spot;
    pressedAt_ = p;
    dragging_ = toggled_ = false;
    const bool right = e.mods.isPopupMenu();
    if (const auto* found = rowAt(spot)) {
        const Row row = *found; // cópia: a ação pode refazer a lista
        if (right) {
            if (!row.node.folder()) select(row, false);
            return showMenu([this, row](MenuBuilder& m) { fillNode(m, row.node, row.key); });
        }
        return pressRow(row, spot, e);
    }
    const auto rail = [&](Pane& pane, const juce::Rectangle<int>& area, const juce::Rectangle<int>& shown) {
        const int track = area.getHeight() - 32;
        const int thumb = juce::jmax(16, track * shown.getHeight() / juce::jmax(1, pane.total));
        const int most = juce::jmax(1, pane.total - shown.getHeight());
        const int at = area.getY() + 16 + (track - thumb) * pane.scroll / most;
        if (p.y < at || p.y >= at + thumb) scrollTo(pane, (p.y - area.getY() - 16 - thumb / 2) * most / juce::jmax(1, track - thumb));
        grip_ = pane.scroll;
    };
    switch (spot.part) {
        case Part::Options: {
            MenuBuilder m;
            fillOptions(m);
            optionsOpen_ = true;
            repaint(areas().title);
            return m.showAt(*this, {3, 21}, [safe = SafePointer<Browser>(this)](int) {
                if (safe != nullptr) safe->optionsOpen_ = false, safe->repaint();
            });
        }
        case Part::Up: return collapse();
        case Part::Reread: return reread();
        case Part::Tab:
            if (right) return showMenu([this, i = spot.index](MenuBuilder& m) { fillPage(m, i); });
            if (e.mods.isMiddleButtonDown()) return;
            words_.setText({}, false);
            return showPage(spot.index);
        case Part::RailUp: return scrollTo(tree_, tree_.scroll - 63);
        case Part::RailDown: return scrollTo(tree_, tree_.scroll + 63);
        case Part::Rail: return rail(tree_, a.rail, a.list);
        case Part::SideRail: return rail(side_, a.sideRail, a.side);
        case Part::Divider:
            if (right) divide_ = divide_ == 100 ? prefs::number("browser.coluna", 170) : 100; // entre as duas larguras
            grip_ = divide_;
            return resized();
        case Part::Wave: return hearNode(chosen_, static_cast<float>(p.x - a.panel.getX()) / static_cast<float>(juce::jmax(1, a.panel.getWidth())), true);
        case Part::Play:
            if (heard_ >= 0 && host.hush) return host.hush();
            return hearNode(chosen_, 0, true);
        case Part::Volume: return mouseDrag(e);
        case Part::Copy:
            if (chosen_.file != juce::File()) juce::SystemClipboard::copyTextToClipboard(chosen_.file.getFullPathName());
            if (host.message) host.message(i18n::tr(juce::String::fromUTF8("O caminho do arquivo foi copiado.")));
            return;
        case Part::Tags: return setTagsOpen(!tagsOpen_);
        case Part::Type: return showMenu([this](MenuBuilder& m) { fillTypes(m); });
        case Part::Any:
        case Part::All:
            all_ = spot.part == Part::All;
            return build();
        case Part::Chip: {
            int height = 0;
            const auto tag = chips(getWidth() - 26, height)[static_cast<size_t>(spot.index)].tag;
            if (right && tag != "*") return showMenu([this, tag](MenuBuilder& m) { fillTag(m, tag); });
            if (tagging_.isEmpty()) return filterTag(tag);
            if (tag == "*") library_.toggleFavorite(tagging_);
            else library_.toggleTag(tagging_, tag);
            return repaint();
        }
        case Part::InFolder:
            inFolder_ = !inFolder_;
            return build();
        case Part::Lens:
            if (searching()) return words_.onEscapeKey();
            return find();
        case Part::Row:
        case Part::Star:
        case Part::None: break;
    }
}

void Browser::pressRow(const Row& row, const Spot& spot, const juce::MouseEvent& e) {
    const auto& node = row.node;
    if (spot.part == Part::Star) {
        library_.toggleFavorite(node.id);
        return now().root == Tab::Starred ? build() : repaint();
    }
    if (e.mods.isMiddleButtonDown()) {
        select(row, false);
        if (!node.folder() && host.send) host.send(node, Send::ToSelected);
        return;
    }
    select(row, false);
    if (node.kind == Kind::Pattern && host.pick && !toggled_) host.pick(node); // o clique escolhe o pattern e mostra o que ele usa
    if (opens(node)) {
        if (e.getNumberOfClicks() < 2 || !toggled_) toggle(row.key, node);
        toggled_ = true;
        return;
    }
    if (e.getNumberOfClicks() > 1) return;
    const auto area = areaOf(row);
    const float from = e.mods.isShiftDown() ? static_cast<float>(e.x - area.getX()) / static_cast<float>(area.getWidth()) : 0.0f;
    hearNode(node, from, e.mods.isAltDown());
    if (host.pick) host.pick(node);
}

void Browser::mouseDrag(const juce::MouseEvent& e) {
    const auto a = areas();
    const auto rail = [&](Pane& pane, const juce::Rectangle<int>& area, int shown) {
        const int track = area.getHeight() - 32, thumb = juce::jmax(16, track * shown / juce::jmax(1, pane.total));
        scrollTo(pane, grip_ + e.getDistanceFromDragStartY() * juce::jmax(0, pane.total - shown) / juce::jmax(1, track - thumb));
    };
    switch (held_.part) {
        case Part::Rail: return rail(tree_, a.rail, a.list.getHeight());
        case Part::SideRail: return rail(side_, a.sideRail, a.side.getHeight());
        case Part::Divider:
            divide_ = grip_ + e.getDistanceFromDragStartX();
            prefs::set("browser.coluna", divide_);
            return resized();
        case Part::Volume: {
            const auto v = volumeArea();
            const float level = juce::jlimit(0.0f, 1.0f, static_cast<float>(e.x - v.getX()) / static_cast<float>(v.getWidth()));
            prefs::set("browser.volume", level);
            if (host.volume) host.volume(level);
            return repaint(a.panel);
        }
        case Part::Row: {
            const auto& node = chosen_;
            if (!dragging_ && (e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6 || node.kind == Kind::Folder || node.kind == Kind::Step || node.kind == Kind::Remote || node.text.isEmpty())) return;
            dragging_ = true;
            setMouseCursor(juce::MouseCursor::DraggingHandCursor);
            if (host.drag) host.drag(node, e.getScreenPosition());
            return;
        }
        default: return;
    }
}

void Browser::mouseUp(const juce::MouseEvent& e) {
    if (dragging_) {
        setMouseCursor(juce::MouseCursor::NormalCursor);
        if (host.drop) host.drop(chosen_, e.getScreenPosition());
    }
    dragging_ = false;
    held_ = {};
}

void Browser::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto* found = rowAt(spotAt(e.getPosition()));
    if (found == nullptr || found->node.folder() || e.mods.isPopupMenu()) return;
    const Node node = found->node;
    if (host.open) host.open(node);
}

void Browser::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (wheel.deltaY == 0) return;
    const int notch = wheel.deltaY > 0 ? 1 : -1;
    const auto a = areas();
    if (a.tabs.contains(e.getPosition())) { // a roda em cima das abas passa de uma para outra
        for (int i = page_ - notch; i >= 0 && i < static_cast<int>(pages_.size()); i -= notch)
            if (!pages_[static_cast<size_t>(i)].hidden) return showPage(i);
        return;
    }
    if (e.mods.isShiftDown()) {
        now().zoom = juce::jlimit(0, static_cast<int>(std::size(kScales)) - 1, now().zoom + notch);
        savePages();
        return build();
    }
    const bool side = a.side.contains(e.getPosition()) || a.sideRail.contains(e.getPosition());
    auto& pane = paneOf(side);
    scrollTo(pane, pane.scroll - juce::roundToInt(wheel.isSmooth ? wheel.deltaY * 300 : static_cast<float>(notch) * 63 * scaleOf(now())));
}

// ---------------- teclado ----------------

bool Browser::keyPressed(const juce::KeyPress& pressed) {
    if (keys::run(keys::Place::Browser, pressed)) return true;
    const auto key = keys::real(keys::Place::Browser, pressed); // com as trocas da pessoa
    if (!key.isValid()) return false;
    using K = juce::KeyPress;
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    const auto row = [this]() -> std::optional<Row> {
        for (const auto* pane : {&tree_, &side_})
            for (const auto& r : pane->rows)
                if (r.key == current_) return r;
        return {};
    };
    if (mods.isCtrlDown() && !mods.isShiftDown() && !mods.isAltDown()) {
        if (code == K::upKey) return collapse(), true;
        if (code == 'R') return reread(), true;
        return false;
    }
    if (mods.isCtrlDown() || mods.isAltDown()) return false;
    if (code == K::upKey || code == K::downKey) return step(code == K::downKey ? 1 : -1, mods.isShiftDown()), true;
    if (code == K::backspaceKey) return travel(mods.isShiftDown() ? 1 : -1), true;
    if (code == K::F3Key || code == K::F2Key) {
        if (!searching()) return false; // F2 também renomeia o pattern
        return findNext(code == K::F3Key ? 1 : -1), true;
    }
    if (code == K::leftKey || code == K::rightKey || code == K::returnKey) {
        const auto r = row();
        if (!r) return false;
        if (code == K::returnKey && !r->node.folder()) {
            if (host.open) host.open(r->node);
        } else if (opens(r->node) && (code == K::returnKey || r->open == (code == K::leftKey))) {
            toggle(r->key, r->node);
        } else if (code == K::leftKey && r->depth > 0) {
            choose(r->key.upToLastOccurrenceOf("|", false, false).fromLastOccurrenceOf("|", false, false));
        }
        return true;
    }
    if (prefs::flag("browser.digitar") && juce::CharacterFunctions::isLetterOrDigit(key.getTextCharacter())) {
        search(words_.getText() + juce::String::charToString(key.getTextCharacter()));
        return true;
    }
    return false;
}
void Browser::focusLost(FocusChangeType) { repaint(); }

// ---------------- dicas ----------------

juce::String Browser::getTooltip() {
    const auto spot = spotAt(getMouseXYRelative());
    const auto t = [](const char* text) { return i18n::tr(text); };
    switch (spot.part) {
        case Part::Options: return t("Opções do browser");
        case Part::Up: return t("Recolher tudo / voltar ao estado congelado") + "\tCtrl+Up";
        case Part::Reread: return t("Ler as pastas de novo") + "\tCtrl+R";
        case Part::Tab: return visiblePages() > 0 && getWidth() / visiblePages() < 52 ? titleOf(pages_[static_cast<size_t>(spot.index)]) : juce::String("Browser");
        case Part::Star: return t("Favorito");
        case Part::Wave: return t("Clique para ouvir a partir daqui");
        case Part::Play: return t(heard_ >= 0 ? "Parar" : "Ouvir");
        case Part::Volume: return t("Volume da prévia") + "\t" + juce::String(juce::roundToInt(static_cast<double>(prefs::get("browser.volume", 0.8)) * 100)) + "%";
        case Part::Copy: return t("Copiar o caminho do arquivo");
        case Part::Tags: return t("Etiquetas");
        case Part::Type: return t("Tipo de arquivo");
        case Part::Any: return t("Mostrar o que tem qualquer uma das etiquetas");
        case Part::All: return t("Mostrar só o que tem todas as etiquetas");
        case Part::Chip: return tagging_.isEmpty() ? t("Filtrar por esta etiqueta") : t("Pôr ou tirar esta etiqueta de #").replace("#", shelf_.find(tagging_).text);
        case Part::InFolder: return t("Procurar na pasta escolhida");
        case Part::Lens: return searching() ? t("Limpar a busca") : t("Procurar") + "\tCtrl+F";
        case Part::Row:
            if (const auto* row = rowAt(spot)) return i18n::tr(row->node.text);
            return {};
        case Part::None:
        case Part::Rail:
        case Part::RailUp:
        case Part::RailDown:
        case Part::SideRail:
        case Part::Divider: break;
    }
    return "Browser";
}
