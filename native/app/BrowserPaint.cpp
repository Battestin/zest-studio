#include "Browser.hpp"
#include "Descriptions.hpp"
#include "Prefs.hpp"

namespace {
const juce::Colour kGround(0xff2c353a), kLeft(0xff131c21), kRight(0xff192227), kDark(0xff0b1419), kOrange(0xffda833a), kDim(0xff767f84), kWire(0xff2f3a40);
const juce::Colour kItem(0xffa9a9ad), kItemLit(0xfff2f2f4);

/** Escurece da esquerda para a direita, como o fundo de toda a lista. */
void shade(juce::Graphics& g, juce::Rectangle<int> area, juce::Colour from, juce::Colour to, juce::Rectangle<int> whole) {
    g.setGradientFill({from, static_cast<float>(whole.getX()), 0, to, static_cast<float>(whole.getRight()), 0, false});
    g.fillRect(area);
}
juce::Font namesAt(float scale, bool folder) {
    const float px = (folder ? 15.4f : 14.0f) * scale;
    const auto face = juce::Font(juce::FontOptions(theme::Faces::get(theme::Faces::Tech, px)).withPointHeight(px));
    return folder ? face.withHorizontalScale(0.94f).withExtraKerningFactor(0.032f) : face;
}
juce::Colour inkOf(const shelf::Node& node, bool lit) {
    if (node.kind == shelf::Kind::File || node.kind == shelf::Kind::Sound || node.kind == shelf::Kind::Preset) {
        const auto type = node.type();
        if (type == shelf::Type::Sample || type == shelf::Type::Preset) return juce::Colour(lit ? 0xffffc08a : 0xffcf966a);
        if (type == shelf::Type::Midi || type == shelf::Type::Score) return juce::Colour(lit ? 0xffd9a8c8 : 0xffa77597);
    }
    return lit ? kItemLit : kItem;
}
juce::String sizeText(juce::int64 bytes) {
    if (bytes < 1024) return juce::String(bytes) + " B";
    if (bytes < 1024 * 1024) return juce::String(static_cast<double>(bytes) / 1024, 2) + " KB";
    return juce::String(static_cast<double>(bytes) / (1024.0 * 1024.0), 2) + " MB";
}
void triangle(juce::Graphics& g, float x, float y, float w, float h, int way) { // 0 direita, 1 baixo, 2 cima
    juce::Path p;
    if (way == 0) p.addTriangle(x, y, x + w, y + h / 2, x, y + h);
    else if (way == 1) p.addTriangle(x, y, x + w, y, x + w / 2, y + h);
    else p.addTriangle(x, y + h, x + w, y + h, x + w / 2, y);
    g.fillPath(p);
}
void chevron(juce::Graphics& g, float x, float y, bool up) {
    juce::Path p;
    p.startNewSubPath(x - 2.5f, y + (up ? 1.2f : -1.2f));
    p.lineTo(x, y + (up ? -1.2f : 1.2f));
    p.lineTo(x + 2.5f, y + (up ? 1.2f : -1.2f));
    g.strokePath(p, juce::PathStrokeType(1.0f));
}
} // namespace

void Browser::paint(juce::Graphics& g) {
    const auto a = areas();
    g.fillAll(kGround);
    paintTitle(g);
    paintTabs(g);
    paintPane(g, false);
    if (!a.side.isEmpty()) {
        paintPane(g, true);
        g.setColour(juce::Colour(0xff3a4449));
        g.fillRect(a.divider);
        g.setColour(over_.part == Part::Divider ? juce::Colour(0xff6d787e) : juce::Colour(0xff495359));
        g.fillRect(a.divider.withWidth(1).translated(1, 0));
        paintRail(g, a.sideRail, side_, a.side);
    }
    paintRail(g, a.rail, tree_, a.list);
    if (!a.panel.isEmpty()) paintPanel(g);
    if (!a.tags.isEmpty()) paintTags(g);
    paintFoot(g);
}

void Browser::paintTitle(juce::Graphics& g) const {
    const auto a = areas().title;
    g.setColour(juce::Colour(0xff3f484d));
    g.fillRect(a);
    g.setColour(juce::Colour(0xff2a3338));
    g.fillRect(a.withHeight(1));
    g.setColour(juce::Colour(0xff485156));
    g.fillRect(a.withHeight(1).translated(0, 1));
    const auto ink = [&](Part part) { return over_.part == part ? juce::Colours::white : theme::kIconInk; };
    g.setColour(ink(Part::Options));
    triangle(g, 9.5f, 8.5f, 4.0f, 7.0f, 0);
    theme::drawIcon(g, "arrowup", juce::Rectangle<float>(17, 4, 16, 16), ink(Part::Up), 14);
    theme::drawIcon(g, "undo", juce::Rectangle<float>(32, 4, 16, 16), ink(Part::Reread), 14);
    if (over_.part == Part::Up || over_.part == Part::Reread) theme::drawHalo(g, juce::Rectangle<float>(over_.part == Part::Up ? 17.0f : 32.0f, 4, 16, 16), juce::Colour(0xffb4ea59), 3);
    g.setColour(juce::Colour(0xffdfe5e8));
    theme::drawWords(g, theme::medium(11.2f), "Browser", 52, 16);
}

void Browser::paintTabs(juce::Graphics& g) const {
    const auto a = areas().tabs;
    g.setColour(juce::Colour(0xff1f282d));
    g.fillRect(a);
    const auto face = theme::tabs();
    const int look = prefs::number("browser.abas.desenho", 0); // 0: o que couber, 1: ícones, 2: texto
    static constexpr const char* icons[] = {"folder", "project", "plug", "presetfile", "recorded", "star", "folder", "zoom"};
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        const auto& page = pages_[static_cast<size_t>(i)];
        if (page.hidden) continue;
        const auto box = tabArea(i);
        const auto own = page.colour != 0 ? juce::Colour(page.colour) : page.root == Tab::Plugins ? juce::Colour(0xff7fc3f7) : kOrange;
        const bool lit = i == page_, over = over_.part == Part::Tab && over_.index == i;
        const auto ink = lit || over ? own : juce::Colour(0xff8a9195);
        if (lit) {
            g.setColour(kDark.withAlpha(0.35f));
            g.fillRoundedRectangle(box.toFloat(), 4.0f);
            g.setColour(own);
            g.drawRoundedRectangle(box.toFloat().reduced(0.75f), 4.0f, 1.5f);
        }
        const auto title = titleOf(page);
        const float wide = juce::GlyphArrangement::getStringWidth(face, title);
        if (look != 1 && (look == 2 || (page.icon.isEmpty() && wide <= static_cast<float>(box.getWidth())))) {
            g.setColour(ink);
            theme::drawWords(g, wide > static_cast<float>(box.getWidth()) ? face.withHorizontalScale(static_cast<float>(box.getWidth()) / wide) : face, title, static_cast<float>(box.getCentreX()), 45, juce::Justification::centred);
        } else {
            theme::drawIcon(g, page.icon.isNotEmpty() ? page.icon : juce::String(icons[static_cast<int>(page.root)]), box.toFloat(), ink, 15);
        }
    }
}

/** A barra fina de rolagem, à esquerda da lista (ou à direita, na segunda coluna). Sem o que rolar, não aparece. */
void Browser::paintRail(juce::Graphics& g, juce::Rectangle<int> area, const Pane& pane, juce::Rectangle<int> shown) const {
    if (pane.total <= shown.getHeight() || area.isEmpty()) return;
    const bool side = &pane == &side_;
    const int track = area.getHeight() - 32, thumb = juce::jmax(16, track * shown.getHeight() / pane.total);
    const int at = area.getY() + 16 + (track - thumb) * pane.scroll / juce::jmax(1, pane.total - shown.getHeight());
    const bool over = over_.part == (side ? Part::SideRail : Part::Rail) || held_.part == (side ? Part::SideRail : Part::Rail);
    const int x = area.getX() + 5;
    g.setColour(over ? juce::Colour(0xff8d989e) : kLeft);
    g.fillRect(x, at, 3, thumb);
    g.setColour(kLeft.withAlpha(over ? 0.0f : 0.5f));
    g.fillRect(x - 1, at + 1, 5, thumb - 2);
    for (const bool up : {true, false}) {
        g.setColour(over_.part == (up ? Part::RailUp : Part::RailDown) && !side ? juce::Colours::white : kLeft);
        chevron(g, static_cast<float>(area.getX()) + 6.5f, static_cast<float>(up ? area.getY() + 9 : area.getBottom() - 8), up);
    }
}

void Browser::paintPane(juce::Graphics& g, bool side) {
    const auto a = areas();
    const auto list = side ? a.side : a.list;
    auto& pane = side ? side_ : tree_;
    shade(g, list, kLeft, kRight, list);
    const juce::Graphics::ScopedSaveState keep(g);
    if (!g.reduceClipRegion(list)) return;
    const bool cards = side && now().layout == Layout::Samples;
    for (int i = 0; i < static_cast<int>(pane.rows.size()); ++i) {
        const auto& row = pane.rows[static_cast<size_t>(i)];
        const juce::Rectangle<int> area(list.getX(), list.getY() + row.y - pane.scroll, list.getWidth(), row.height);
        if (area.getBottom() <= list.getY()) continue;
        if (area.getY() >= list.getBottom()) break;
        const bool lit = (over_.part == Part::Row || over_.part == Part::Star) && over_.side == side && over_.index == i;
        if (cards) paintCard(g, row, area, lit);
        else paintRow(g, row, area, lit, side);
    }
}

void Browser::paintRow(juce::Graphics& g, const Row& row, juce::Rectangle<int> area, bool lit, bool side) {
    const auto& node = row.node;
    const auto& page = now();
    const float scale = scaleOf(page);
    const bool chosen = row.key == current_;
    const int middle = area.getY() + (node.type() == shelf::Type::Sample && page.waves ? juce::roundToInt(10 * scale) : area.getHeight() / 2);
    const float step = 14.0f * scale, left = static_cast<float>(area.getX());
    if (node.folder()) {
        const auto base = juce::Colour(node.colour != 0 ? node.colour : 0xff8198a4);
        if (row.open || lit || chosen) {
            shade(g, area, juce::Colour(0xff293237), juce::Colour(0xff2d363b), area);
            g.setColour(juce::Colour(0xff323c41));
            g.fillRect(area.withTop(area.getBottom() - 1));
        }
        g.setColour(kWire);
        for (int level = 0; level < row.depth; ++level) {
            const int x = juce::roundToInt(left + 12 + step * static_cast<float>(level));
            const bool last = level == row.depth - 1, goes = (row.lines >> juce::jmin(31, level) & 1u) != 0;
            if (last || goes) g.fillRect(x, area.getY(), 1, goes ? area.getHeight() : middle - area.getY());
            if (last) g.fillRect(x, middle, juce::roundToInt(7 * scale), 1);
        }
        const auto ink = row.open || lit || chosen ? base.withMultipliedBrightness(1.3f) : base;
        const float x = left + step * static_cast<float>(row.depth) + 5;
        float text = left + step * static_cast<float>(row.depth) + 26 * scale;
        if (page.icons) theme::drawIcon(g, node.icon, juce::Rectangle<float>(x - 1, static_cast<float>(middle) - 9.5f * scale, 19 * scale, 19 * scale), row.open || lit || chosen ? ink : base.withMultipliedBrightness(0.87f), 18 * scale);
        else text = x;
        if (chosen) {
            g.setColour(ink);
            triangle(g, left, static_cast<float>(middle) - 3.5f, 4, 7, 0);
        }
        const auto line = theme::Lines::fit(namesAt(scale, true), i18n::tr(node.text), static_cast<float>(area.getRight()) - text - 12);
        g.setColour(ink);
        line.draw(g, juce::roundToInt(text), middle + juce::roundToInt(5 * scale));
        if (node.aside.trim().isNotEmpty()) {
            g.setColour(ink.withMultipliedAlpha(0.55f));
            theme::Lines::fit(namesAt(scale, false), node.aside, juce::jmax(0.0f, static_cast<float>(area.getRight()) - text - line.width() - 14)).draw(g, juce::roundToInt(text + line.width()) + 3, middle + juce::roundToInt(5 * scale));
        }
        if (row.open) {
            g.setColour(juce::Colour(0xff141d22));
            triangle(g, static_cast<float>(area.getRight()) - 10, static_cast<float>(middle) - 1.5f, 7, 4, 1);
        }
        return;
    }
    // um item
    const bool using_ = host.now && host.now(node);
    shade(g, area, juce::Colour(chosen ? 0xff454449 : 0xff303138), juce::Colour(chosen ? 0xff4b4a50 : 0xff38393f), area);
    const float shift = chosen ? 9 * scale : 0;
    const float x = left + shift + (side ? 8 : step * static_cast<float>(row.depth) + 8 * scale);
    if (chosen) {
        g.setColour(juce::Colour(0xff5b5a60));
        g.fillRect(area.withWidth(juce::roundToInt(9 * scale)));
        g.setColour(juce::Colour(0xff25262b));
        triangle(g, left + 2.5f, static_cast<float>(middle) - 3.5f, 4, 7, 0);
    }
    const bool faint = node.kind == Kind::Step && node.aside.isNotEmpty(); // já foi desfeito
    auto ink = lit || chosen || using_ ? kItemLit : juce::Colour(0xffb0b0b5);
    if (using_) ink = juce::Colour(0xffffc13f);
    if (faint) ink = ink.withMultipliedAlpha(0.45f);
    float text = x + 19 * scale;
    if (page.images && node.type() == shelf::Type::Image && scale >= 1.2f) {
        if (pictureOf_ != node.id) picture_ = juce::ImageFileFormat::loadFrom(node.file).rescaled(32, 32), pictureOf_ = node.id;
        g.drawImageWithin(picture_, juce::roundToInt(x), area.getY() + 2, area.getHeight() - 4, area.getHeight() - 4, juce::RectanglePlacement::centred);
    } else {
        theme::drawIcon(g, node.icon, juce::Rectangle<float>(x - 1, static_cast<float>(middle) - 7 * scale, 14 * scale, 14 * scale), inkOf(node, lit || chosen).withMultipliedAlpha(faint ? 0.45f : 1.0f), 14 * scale);
    }
    const bool star = node.lasting() && (lit || library_.isFavorite(node.id));
    const auto face = namesAt(scale, false);
    const float room = static_cast<float>(area.getRight()) - text - (star || node.kind == Kind::Pattern ? 20.0f : 3.0f);
    const auto name = faint || node.aside.isEmpty() ? node.text : node.text;
    const auto line = theme::Lines::fit(face, name, room);
    g.setColour(ink);
    line.draw(g, juce::roundToInt(text), middle + juce::roundToInt(5 * scale));
    if (node.aside.trim().isNotEmpty()) {
        g.setColour(ink.withMultipliedAlpha(0.5f));
        theme::Lines::fit(face, node.aside, juce::jmax(0.0f, room - line.width() - 3)).draw(g, juce::roundToInt(text + line.width()) + 3, middle + juce::roundToInt(5 * scale));
    }
    if (node.type() == shelf::Type::Sample && page.waves) paintWave(g, node, {juce::roundToInt(text), middle + juce::roundToInt(9 * scale), area.getRight() - juce::roundToInt(text) - 22, area.getBottom() - middle - juce::roundToInt(10 * scale)}, juce::Colour(0xff7b7c83));
    if (node.kind == Kind::Pattern) { // os canais que o pattern usa
        g.setColour(lit ? kItemLit : kDim);
        triangle(g, static_cast<float>(area.getRight()) - 11, static_cast<float>(middle) - (row.open ? 1.5f : 3.0f), row.open ? 7.0f : 4.0f, row.open ? 4.0f : 7.0f, row.open ? 1 : 0);
    }
    if (star) {
        const bool own = library_.isFavorite(node.id);
        theme::drawIcon(g, own ? "star" : "starline", juce::Rectangle<float>(static_cast<float>(area.getRight()) - 17, static_cast<float>(middle) - 8, 16, 16), own ? juce::Colour(0xffffc13f) : over_.part == Part::Star ? juce::Colours::white : juce::Colour(0xffa0a1a6), 14);
    }
}

/** Na disposição "Áudios", cada som é um cartão com a onda inteira. */
void Browser::paintCard(juce::Graphics& g, const Row& row, juce::Rectangle<int> area, bool lit) {
    const bool chosen = row.key == current_;
    const auto card = area.reduced(4, 3);
    g.setColour(juce::Colour(chosen ? 0xff3b464c : lit ? 0xff2a343a : 0xff222b30));
    g.fillRoundedRectangle(card.toFloat(), 3);
    const auto wave = card.withTrimmedBottom(18).reduced(4, 3);
    if (row.node.type() == shelf::Type::Sample) paintWave(g, row.node, wave, chosen ? kOrange : juce::Colour(0xff87949a));
    else theme::drawIcon(g, row.node.icon, wave.toFloat(), juce::Colour(0xff87949a), 22);
    g.setColour(chosen || lit ? kItemLit : juce::Colour(0xffa7b0b5));
    triangle(g, static_cast<float>(card.getX()) + 6, static_cast<float>(card.getBottom()) - 14, 6, 8, 0);
    const auto face = theme::tabs();
    theme::drawWords(g, face, theme::shortened(face, row.node.text, static_cast<float>(card.getWidth() - 38)), static_cast<float>(card.getX() + 17), card.getBottom() - 6);
    if (row.node.lasting() && (lit || library_.isFavorite(row.node.id)))
        theme::drawIcon(g, library_.isFavorite(row.node.id) ? "star" : "starline", juce::Rectangle<float>(static_cast<float>(card.getRight()) - 18, static_cast<float>(card.getBottom()) - 18, 16, 16), library_.isFavorite(row.node.id) ? juce::Colour(0xffffc13f) : juce::Colour(0xffa0a1a6), 13);
}

void Browser::paintWave(juce::Graphics& g, const Node& node, juce::Rectangle<int> area, juce::Colour colour) {
    if (area.getWidth() < 4 || area.getHeight() < 4) return;
    g.setColour(colour.withMultipliedAlpha(0.5f));
    g.fillRect(area.withHeight(1).withY(area.getCentreY()));
    const auto wave = waveOf(node);
    if (wave == nullptr || wave->columns.empty()) return;
    const float middle = static_cast<float>(area.getCentreY()) + 0.5f, half = static_cast<float>(area.getHeight()) * 0.48f;
    const auto size = static_cast<int>(wave->columns.size());
    juce::Path shape; // o contorno de cima na ida e o de baixo na volta
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i <= area.getWidth(); ++i) {
            const int x = pass == 0 ? i : area.getWidth() - i;
            const auto& column = wave->columns[static_cast<size_t>(juce::jlimit(0, size - 1, x * size / area.getWidth()))];
            const juce::Point<float> p(static_cast<float>(area.getX() + x), middle - juce::jlimit(-1.0f, 1.0f, pass == 0 ? column.second : column.first) * half + (pass == 0 ? -0.4f : 0.4f));
            if (pass == 0 && i == 0) shape.startNewSubPath(p);
            else shape.lineTo(p);
        }
    shape.closeSubPath();
    g.setColour(colour);
    g.fillPath(shape);
}

/** Embaixo da lista: a onda do som escolhido ou os dados do arquivo. */
void Browser::paintPanel(juce::Graphics& g) {
    const auto p = areas().panel;
    g.setColour(kDark);
    g.fillRect(p.expanded(0, 1));
    shade(g, p, kLeft, kRight, p);
    if (chosen_.text.isEmpty()) return;
    const juce::Graphics::ScopedSaveState keep(g);
    g.reduceClipRegion(p);
    const auto faint = juce::Colour(0xff6f797e);
    const bool sound = chosen_.type() == shelf::Type::Sample, notes = chosen_.type() == shelf::Type::Midi || chosen_.type() == shelf::Type::Score;
    if (sound) {
        paintWave(g, chosen_, p.reduced(1, 4), juce::Colour(0xff8f979b));
        if (heard_ >= 0) {
            g.setColour(kOrange);
            g.fillRect(p.getX() + juce::roundToInt(heard_ * static_cast<float>(p.getWidth())), p.getY(), 1, p.getHeight());
        }
        const auto wave = waveOf(chosen_);
        juce::String about;
        if (wave != nullptr && wave->rate > 0) about = juce::String(wave->rate / 1000, 1) + " kHz" + (wave->bits > 0 ? " " + juce::String(wave->bits) : juce::String());
        if (wave != nullptr && wave->failed) about = i18n::tr(juce::String::fromUTF8("Não foi possível ler este áudio."));
        g.setColour(juce::Colour(0xffa3abb0));
        theme::drawWords(g, theme::font(9.8f), about, static_cast<float>(p.getRight() - (chosen_.file != juce::File() ? 20 : 5)), p.getBottom() - 6, juce::Justification::right);
        if (chosen_.file != juce::File()) theme::drawIcon(g, "save", copyArea().toFloat(), juce::Colour(over_.part == Part::Copy ? 0xffffffff : 0xff8f979b), 11);
    } else {
        theme::drawIcon(g, chosen_.icon, p.toFloat().removeFromRight(88), juce::Colour(0xff1f2a30), 78);
        std::vector<std::pair<juce::String, juce::String>> lines{{i18n::tr(juce::String::fromUTF8("Título")), i18n::tr(chosen_.text)}};
        if (chosen_.file != juce::File()) {
            lines.push_back({i18n::tr("Data"), chosen_.file.getLastModificationTime().formatted(i18n::tr(juce::String("%d/%m/%Y %H:%M:%S")))});
            if (!chosen_.folder()) lines.push_back({i18n::tr("Tamanho"), sizeText(chosen_.file.getSize())});
            lines.push_back({i18n::tr("Caminho"), chosen_.file.getFullPathName()});
        } else if (chosen_.kind == Kind::Effect) {
            lines.push_back({i18n::tr("Sobre"), i18n::tr(describeEffect(static_cast<zest::EffectType>(chosen_.value)))});
        } else if (chosen_.kind == Kind::Instrument) {
            lines.push_back({i18n::tr("Sobre"), i18n::tr(describeInstrument(static_cast<zest::Instrument>(chosen_.value)))});
        } else if (chosen_.aside.trim().isNotEmpty()) {
            lines.push_back({i18n::tr("Onde"), chosen_.aside.trim().trimCharactersAtStart("(").trimCharactersAtEnd(")")});
        }
        const auto face = theme::font(9.8f).withHorizontalScale(0.955f);
        int y = p.getY() + 12, name = 0;
        for (const auto& line : lines) name = juce::jmax(name, juce::roundToInt(juce::GlyphArrangement::getStringWidth(face, line.first)));
        const int from = p.getX() + juce::jmax(44, name + 14), wide = p.getRight() - from - 6;
        for (const auto& [label, value] : lines) {
            g.setColour(faint);
            theme::drawWords(g, face, label, static_cast<float>(p.getX() + 5), y);
            g.setColour(juce::Colour(0xff7f898e));
            juce::String left = value;
            while (left.isNotEmpty() && y < p.getBottom()) { // o que é comprido continua embaixo
                int size = left.length();
                while (size > 1 && juce::GlyphArrangement::getStringWidth(face, left.substring(0, size)) > static_cast<float>(wide)) --size;
                if (size < left.length())
                    if (const int space = left.substring(0, size).lastIndexOfChar(' '); space > size / 2) size = space + 1;
                theme::drawWords(g, face, left.substring(0, size), static_cast<float>(from), y);
                left = left.substring(size);
                y += 14;
            }
        }
    }
    if (!sound && !notes) return;
    const auto play = playArea();
    const bool on = heard_ >= 0;
    g.setColour(over_.part == Part::Play ? kOrange.brighter(0.25f) : kOrange);
    g.fillRoundedRectangle(play.toFloat(), 2.5f);
    g.setColour(juce::Colour(0xff1a1410));
    if (on) g.fillRect(play.withSizeKeepingCentre(6, 6));
    else triangle(g, static_cast<float>(play.getCentreX()) - 2.5f, static_cast<float>(play.getY()) + 2.5f, 6, 7, 0);
    if (over_.part == Part::Wave || over_.part == Part::Play || over_.part == Part::Volume || over_.part == Part::Copy || held_.part == Part::Volume || (notes && isMouseOver())) {
        const auto v = volumeArea();
        const auto level = static_cast<float>(static_cast<double>(prefs::get("browser.volume", 0.8)));
        g.setColour(kDark.withAlpha(0.7f));
        g.fillRoundedRectangle(v.expanded(3, 0).toFloat(), 2.5f);
        g.setColour(juce::Colour(0xff5b666c));
        g.fillRect(v.withSizeKeepingCentre(v.getWidth(), 2));
        g.setColour(kOrange);
        g.fillRect(v.withSizeKeepingCentre(v.getWidth(), 2).withWidth(juce::roundToInt(static_cast<float>(v.getWidth()) * level)));
        g.setColour(juce::Colour(0xffdfe5e8));
        g.fillRect(v.getX() + juce::roundToInt(static_cast<float>(v.getWidth() - 3) * level), v.getY() + 2, 3, 8);
    }
}

void Browser::paintTags(juce::Graphics& g) const {
    const auto a = areas().tags;
    g.setColour(kDark);
    g.fillRect(a.expanded(0, 1));
    shade(g, a, kLeft, kRight, a);
    const auto face = theme::tabs();
    const auto word = [&](const juce::String& text, float x, bool lit, juce::Justification where) {
        g.setColour(lit ? kOrange : juce::Colour(0xff8a9195));
        theme::drawWords(g, face, text, x, a.getY() + 15, where);
    };
    const auto type = type_ == shelf::Type::Other ? i18n::tr("TIPO¦etiquetas") : i18n::tr(juce::String(shelf::kTypeNames[static_cast<int>(type_)])).toUpperCase();
    word(type, static_cast<float>(a.getX() + 6), type_ != shelf::Type::Other || over_.part == Part::Type, juce::Justification::left);
    g.setColour(over_.part == Part::Type ? kOrange : juce::Colour(0xff8a9195));
    triangle(g, static_cast<float>(a.getX()) + 10 + juce::GlyphArrangement::getStringWidth(face, type), static_cast<float>(a.getY()) + 9, 6, 4, 1);
    if (tagging_.isNotEmpty()) word(theme::shortened(face, shelf_.find(tagging_).text, static_cast<float>(a.getWidth() - 160)), static_cast<float>(a.getCentreX()), true, juce::Justification::centred);
    word(i18n::tr("OU¦etiquetas"), static_cast<float>(a.getRight() - 37), !all_ || over_.part == Part::Any, juce::Justification::right);
    word("|", static_cast<float>(a.getRight() - 32), false, juce::Justification::centred);
    word(i18n::tr("E¦etiquetas"), static_cast<float>(a.getRight() - 6), all_ || over_.part == Part::All, juce::Justification::right);
    int height = 0, i = 0;
    for (const auto& chip : chips(getWidth() - 26, height)) {
        const auto box = (chip.area + a.getPosition()).toFloat();
        const bool own = tagging_.isEmpty() ? filter_.contains(chip.tag) : chip.tag == "*" ? library_.isFavorite(tagging_) : library_.tagsOf(tagging_).contains(chip.tag);
        const bool over = over_.part == Part::Chip && over_.index == i++;
        g.setColour(own ? kOrange : juce::Colour(over ? 0xff3d484e : 0xff2c353a));
        g.fillRoundedRectangle(box, 3);
        const auto ink = own ? juce::Colour(0xff1a1410) : juce::Colour(over ? 0xffffffff : 0xffa7b0b5);
        if (chip.tag == "*") theme::drawIcon(g, "star", box, ink, 12);
        else {
            g.setColour(ink);
            theme::drawWords(g, theme::font(11.2f), i18n::tr(chip.tag), box.getCentreX(), juce::roundToInt(box.getY()) + 13, juce::Justification::centred);
        }
    }
}

void Browser::paintFoot(juce::Graphics& g) const {
    const auto a = areas();
    const bool lit = tagsOpen_ || over_.part == Part::Tags;
    g.setColour(juce::Colour(0xff131c21));
    g.fillRoundedRectangle(a.tagsButton.toFloat(), 4);
    g.setColour(lit ? kOrange : juce::Colour(0xffa7b0b5));
    const auto face = theme::tabs();
    const auto tags = i18n::tr("TAGS¦aba");
    theme::drawWords(g, face, tags, static_cast<float>(a.tagsButton.getCentreX()), a.tagsButton.getY() + 15, juce::Justification::centred);
    g.setColour(juce::Colour(0xff131c21));
    g.fillRoundedRectangle(a.words.toFloat(), 4);
    if (index_.busy() && !searching()) {
        g.setColour(kDim.withAlpha(0.7f));
        theme::drawWords(g, theme::font(11.2f), i18n::tr(juce::String::fromUTF8("Lendo as pastas")), static_cast<float>(a.words.getX() + 9), a.words.getY() + 15);
    }
    theme::drawIcon(g, "folder", a.inFolder.toFloat(), inFolder_ ? kOrange : juce::Colour(over_.part == Part::InFolder ? 0xffc8ced2 : 0xff5d5b57), 15);
    theme::drawIcon(g, searching() ? "close" : "zoom", a.lens.toFloat(), over_.part == Part::Lens ? kOrange.brighter(0.3f) : kOrange, searching() ? 14.0f : 16.0f);
}
