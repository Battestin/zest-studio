#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <FontData.h>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

namespace theme {
// A paleta: cinza-azulado médio nas janelas, barras mais escuras, letras claras e o verde das luzes.
const juce::Colour background(0xff596267), panel(0xff5f686d), panel2(0xff434c51), line(0xff2a3237),
    accent(0xffffac5e), green(0xffb6e56c), text(0xffe4eaed), muted(0xffa3adb3), selected(0xfff0787a);
// superfícies das janelas
const juce::Colour bar(0xff3f484d), grid(0xff2e3e48), gridDark(0xff2a3a44), gridLine(0xff24343e), gridBar(0xff14222b),
    ruler(0xff1e2931), lcd(0xff536566), lcdText(0xffdceeef), field(0xff2e3337), note(0xffa4d4ad), hint(0xff3e464b);
// menus: claros, de letra escura; as listas suspensas são escuras
const juce::Colour menu(0xffbac2c7), menuText(0xff161c20), menuHot(0xff5c6a73), menuHeader(0xff919ca3), menuEdge(0xff121c22),
    menuDark(0xff30393e);

/** As letras vão dentro do executável, para o app ficar igual no Windows e no Linux. */
struct Faces final : private juce::DeletedAtShutdown {
    enum Face { Sans, SansBold, Mono, MonoBold, Narrow, NarrowBold, Medium, Thin, Tech, TechBold, Label, Tab, SansInk, SansBoldInk, ThinInk, Digits, All };
    /** A letra para um tamanho: a cópia ajustada aos pixels dele (`tools/fit_fonts.py`) ou, se não houver, a original. */
    static juce::Typeface::Ptr get(Face face, float px = 0) {
        if (instance() == nullptr) instance() = new Faces();
        auto& self = *instance();
        const int size = juce::roundToInt(px * 10);
        const auto found = self.fitted_.find({face, size});
        if (found != self.fitted_.end()) return found->second;
        int bytes = 0;
        const auto* data = size > 0 && kFitted[face] != nullptr ? FontData::getNamedResource((kFitted[face] + juce::String(size) + "_ttf").toRawUTF8(), bytes) : nullptr;
        return self.fitted_[{face, size}] = data != nullptr ? load(data, bytes) : self.all_[face];
    }
    ~Faces() override { instance() = nullptr; }

private:
    static Faces*& instance() {
        static Faces* faces = nullptr;
        return faces;
    }
    Faces()
        : all_{load(FontData::OpenSansRegular_ttf, FontData::OpenSansRegular_ttfSize),
               load(FontData::OpenSansBold_ttf, FontData::OpenSansBold_ttfSize),
               load(FontData::DejaVuSansMono_ttf, FontData::DejaVuSansMono_ttfSize),
               load(FontData::DejaVuSansMonoBold_ttf, FontData::DejaVuSansMonoBold_ttfSize),
               load(FontData::OpenSansCondensedRegular_ttf, FontData::OpenSansCondensedRegular_ttfSize),
               load(FontData::OpenSansCondensedSemiBold_ttf, FontData::OpenSansCondensedSemiBold_ttfSize),
               load(FontData::OpenSansMedium_ttf, FontData::OpenSansMedium_ttfSize),
               load(FontData::OpenSansCondensedLight_ttf, FontData::OpenSansCondensedLight_ttfSize),
               load(FontData::ShareRegular_ttf, FontData::ShareRegular_ttfSize),
               load(FontData::ShareBold_ttf, FontData::ShareBold_ttfSize),
               load(FontData::RobotoCondensedRegular_ttf, FontData::RobotoCondensedRegular_ttfSize),
               load(FontData::BarlowMedium_ttf, FontData::BarlowMedium_ttfSize)} {
        all_[SansInk] = all_[Sans], all_[SansBoldInk] = all_[SansBold], all_[ThinInk] = all_[Thin];
    }
    static juce::Typeface::Ptr load(const char* data, int size) {
        return juce::Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
    }
    static constexpr const char* kFitted[All] = {"ZestSans", "ZestSansBold", nullptr, nullptr, "ZestSansNarrow", "ZestSansNarrowBold", "ZestSansMedium", "ZestSansThin", "ZestTech", "ZestTechBold", "ZestLabel", "ZestTab", "ZestSansInk", "ZestSansBoldInk", "ZestSansThinInk", "ZestSansDigits"};
    juce::Typeface::Ptr all_[All];
    std::map<std::pair<int, int>, juce::Typeface::Ptr> fitted_;
};
/** Letra clara em fundo escuro ou letra escura em fundo claro: as hastes têm larguras um pouco diferentes. */
enum class Ink { Light, Dark };
/** A letra dos menus, escura num fundo claro. */
inline juce::Font menuFont(bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::SansBoldInk : Faces::SansInk, 11.2f)).withPointHeight(11.2f).withHorizontalScale(0.9f));
}
/** `px` como no CSS: o tamanho da letra, não a altura da linha. Um pouco mais estreita que o normal, para
    os menus e as listas ficarem compactos. */
inline juce::Font font(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::SansBold : Faces::Sans, px)).withPointHeight(px).withHorizontalScale(0.9f));
}
/** Letra de largura fixa, para números (tempo, posição, CPU). */
inline juce::Font mono(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::MonoBold : Faces::Mono)).withPointHeight(px));
}
/** Letra estreita: menus do topo, relógio, números dos canais e nomes em pé do mixer. */
inline juce::Font narrow(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::NarrowBold : Faces::Narrow, px)).withPointHeight(px));
}
/** Um pouco mais forte: nomes de caixas, listas e controles nas janelas. */
inline juce::Font medium(float px, float wide = 0.98f) {
    return juce::Font(juce::FontOptions(Faces::get(Faces::Medium, px)).withPointHeight(px).withHorizontalScale(wide));
}
/** Os títulos das janelas. */
inline juce::Font titles() { return medium(12.6f, 1.035f); }
/** Estreita e fina: os números das caixas claras e vermelhas. */
inline juce::Font thin(float px, Ink ink = Ink::Light) {
    return juce::Font(juce::FontOptions(Faces::get(ink == Ink::Dark ? Faces::ThinInk : Faces::Thin, px)).withPointHeight(px));
}
/** A mesma, um pouco mais cheia: os algarismos dos mostradores de tempo. */
inline juce::Font digits(float px) {
    return juce::Font(juce::FontOptions(Faces::get(Faces::Digits, px)).withPointHeight(px).withHorizontalScale(0.98f));
}
/** Condensada: os nomes das teclas e das notas no piano roll. */
inline juce::Font labels(float px) {
    return juce::Font(juce::FontOptions(Faces::get(Faces::Label, px)).withPointHeight(px).withHorizontalScale(0.96f));
}
/** Técnica, de cantos quase retos: os nomes na playlist, com maiúsculas de 10 px ou, nos títulos dos clipes, de 8 px. */
inline juce::Font names(bool large) {
    const float px = large ? 14.0f : 11.2f;
    return juce::Font(juce::FontOptions(Faces::get(Faces::Tech, px)).withPointHeight(px).withHorizontalScale(large ? 1.0f : 1.125f));
}
/** Arredondada, para os botões de texto do browser. */
inline juce::Font tabs(float px = 11.2f) { return juce::Font(juce::FontOptions(Faces::get(Faces::Tab, px)).withPointHeight(px)); }
/** A mesma, forte e mais apertada: os nomes dos áudios no seletor. */
inline juce::Font boldNames() {
    return juce::Font(juce::FontOptions(Faces::get(Faces::TechBold, 14)).withPointHeight(14).withHorizontalScale(0.806f));
}
inline juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }
/** Soma o mesmo tanto ao vermelho, ao verde e ao azul: é assim que a grade, as notas e os clipes clareiam e escurecem. */
inline juce::Colour plus(juce::Colour c, int r, int g, int b) {
    const auto add = [](juce::uint8 v, int by) { return static_cast<juce::uint8>(juce::jlimit(0, 255, v + by)); };
    return {add(c.getRed(), r), add(c.getGreen(), g), add(c.getBlue(), b)};
}
inline juce::Colour plus(juce::Colour c, int by) { return plus(c, by, by, by); }

/** Uma linha com a base num pixel inteiro, para os traços deitados das letras ficarem nítidos. `x` é o começo, o meio
    ou o fim dela, conforme `where`. */
inline void drawWords(juce::Graphics& g, const juce::Font& face, const juce::String& words, float x, int baseline, juce::Justification where = juce::Justification::left) {
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(face, words, 0, 0);
    const float wide = where.testFlags(juce::Justification::left) ? 0 : juce::GlyphArrangement::getStringWidth(face, words);
    glyphs.draw(g, juce::AffineTransform::translation(x - (where.testFlags(juce::Justification::right) ? wide : wide / 2), static_cast<float>(baseline)));
}

/** O texto inteiro ou, sem espaço para ele, sem as letras do meio ("Voc..igh"). */
inline juce::String shortened(const juce::Font& face, const juce::String& words, float room) {
    if (juce::GlyphArrangement::getStringWidth(face, words) <= room) return words;
    for (int left = words.length() - 1; left > 1; --left) {
        const auto part = words.substring(0, left - left / 2) + ".." + words.substring(words.length() - left / 2);
        if (juce::GlyphArrangement::getStringWidth(face, part) <= room) return part;
    }
    return {};
}

/** Uma linha em que cada letra começa num pixel inteiro: as hastes ficam nítidas, e a mesma palavra sai igual em
    qualquer lugar da tela. `gap`: um pouco mais de espaço entre as letras; com `kLoose`, elas ficam onde a fonte manda.
    Copiar uma linha pronta não custa nada. */
class Line {
public:
    static constexpr float kLoose = -1;
    Line() = default;
    Line(const juce::Font& face, const juce::String& words, float gap = 0) {
        auto body = std::make_shared<Body>();
        body->loose = gap < 0;
        body->glyphs.addLineOfText(face, words, 0, 0);
        for (int i = 0; i < body->glyphs.getNumGlyphs(); ++i) {
            auto& glyph = body->glyphs.getGlyph(i);
            const float wide = glyph.getRight() - glyph.getLeft();
            if (!body->loose) glyph.moveBy(body->ends.back() - glyph.getLeft(), 0);
            body->ends.push_back(body->loose ? glyph.getRight() : body->ends.back() + std::round(wide + gap));
        }
        body_ = std::move(body);
    }
    float width() const { return body_ == nullptr ? 0 : body_->ends.back(); }
    int size() const { return body_ == nullptr ? 0 : static_cast<int>(body_->ends.size()) - 1; }
    /** Onde acaba a letra `i`, contada a partir de 1; 0 é o começo da linha. */
    float end(int i) const { return body_->ends[static_cast<size_t>(i)]; }
    void draw(juce::Graphics& g, float x, float baseline) const {
        if (body_ != nullptr) body_->glyphs.draw(g, juce::AffineTransform::translation(body_->loose ? x : std::round(x), std::round(baseline)));
    }

private:
    struct Body {
        juce::GlyphArrangement glyphs;
        std::vector<float> ends{0.0f};
        bool loose = false;
    };
    std::shared_ptr<const Body> body_;
};
/** As linhas já prontas, para as centenas de nomes da playlist não serem montadas de novo a cada pintura. */
class Lines final : private juce::DeletedAtShutdown {
public:
    /** O nome inteiro ou, sem espaço para ele, o começo e o fim ("Voc..igh"); vazia quando nem isso cabe. */
    static Line get(const juce::Font& face, const juce::String& words, float gap = 0, float room = 1.0e6f) {
        return kept(face, words, gap, std::floor(room), [&] { return fitted(face, words, gap, std::floor(room)); });
    }
    /** Com as letras soltas: o nome inteiro, um pouco apertado se for preciso; quando nem assim ele cabe, o começo e o
        fim, na largura exata do espaço. */
    static Line fit(const juce::Font& face, const juce::String& words, float room) {
        return kept(face, words, Line::kLoose, room, [&] { return squeezed(face, words, room); });
    }
    /** Com as letras soltas: o nome inteiro ou só o começo dele ("MA Helio.."). */
    static Line start(const juce::Font& face, const juce::String& words, float room) {
        return kept(face, words, Line::kLoose - 1, room, [&] {
            Line shown(face, words, Line::kLoose);
            for (int left = words.length() - 1; shown.width() > room && left > 0; --left) shown = Line(face, words.substring(0, left).trimEnd() + "..", Line::kLoose);
            return shown;
        });
    }
    ~Lines() override { instance() = nullptr; }

private:
    using Key = std::tuple<juce::String, juce::String, float, float, float, float, float>;
    static Lines*& instance() {
        static Lines* lines = nullptr;
        return lines;
    }
    template <typename Make>
    static Line kept(const juce::Font& face, const juce::String& words, float gap, float room, Make make) {
        if (instance() == nullptr) instance() = new Lines();
        auto& all = instance()->kept_;
        if (all.size() > 4000) all.clear();
        const auto [place, fresh] = all.try_emplace({words, face.getTypefaceName() + face.getTypefaceStyle(), face.getHeight(), face.getHorizontalScale(), face.getExtraKerningFactor(), gap, room});
        if (fresh) place->second = make();
        return place->second;
    }
    static Line squeezed(const juce::Font& face, const juce::String& words, float room) {
        const Line whole(face, words, Line::kLoose);
        const int length = words.length();
        const float most = room * 1.2f - 9.7f; // as letras que ficam ainda apertam um pouco
        const auto scaled = [&](const juce::String& part, float natural) { return Line(face.withHorizontalScale(face.getHorizontalScale() * room / natural), part, Line::kLoose); };
        if (whole.width() <= room) return whole;
        if (whole.width() <= room * 1.13f) return scaled(words, whole.width());
        const bool plain = whole.size() == length; // uma figura por letra: dá para medir sem montar de novo
        for (int out = 1; out < length; ++out) { // as letras saem do meio, uma de cada lado
            const int head = length / 2 - out / 2, tail = length - head - out;
            const auto start = words.substring(0, head), end = words.substring(length - tail);
            const float wide = plain ? whole.end(head) + whole.width() - whole.end(length - tail) : Line(face, start, Line::kLoose).width() + Line(face, end, Line::kLoose).width();
            if (wide <= most) return scaled(start + ".." + end, wide + Line(face, "..", Line::kLoose).width());
        }
        return {};
    }
    static Line fitted(const juce::Font& face, const juce::String& words, float gap, float room) {
        const Line whole(face, words, gap);
        if (whole.width() <= room) return whole;
        const int length = words.length();
        const bool plain = whole.size() == length; // uma figura por letra: dá para medir sem montar de novo
        const float dots = plain ? Line(face, "..", gap).width() : 0;
        for (int left = length - 1; left > 1; --left) { // as letras saem do meio, uma de cada lado
            const int head = length / 2 - (length - left) / 2, tail = left - head;
            if (plain && whole.end(head) + dots + whole.width() - whole.end(length - tail) > room) continue;
            const Line part(face, words.substring(0, head) + ".." + words.substring(length - tail), gap);
            if (part.width() <= room) return part;
        }
        return {};
    }
    std::map<Key, Line> kept_;
};

/** Como o `Graphics::drawText`, com a letra atual e a base num pixel inteiro, para as letras ficarem nítidas. O que não
    cabe perde o fim ("Grand pi.."). */
inline void drawText(juce::Graphics& g, const Line& shown, juce::Rectangle<float> r, juce::Justification where) {
    const auto face = g.getCurrentFont();
    const float up = face.getAscent(), down = face.getDescent(), x = where.testFlags(juce::Justification::left) ? r.getX() : where.testFlags(juce::Justification::right) ? r.getRight() - shown.width() : r.getCentreX() - shown.width() / 2;
    shown.draw(g, x, where.testFlags(juce::Justification::top) ? r.getY() + up : where.testFlags(juce::Justification::bottom) ? r.getBottom() - down : r.getCentreY() + (up - down) / 2 - 0.01f);
}
inline void drawText(juce::Graphics& g, const juce::String& words, juce::Rectangle<float> r, juce::Justification where, bool = true) {
    if (words.isNotEmpty() && !r.isEmpty()) drawText(g, Lines::start(g.getCurrentFont(), words, r.getWidth() + 0.5f), r, where);
}
inline void drawText(juce::Graphics& g, const juce::String& words, juce::Rectangle<int> r, juce::Justification where, bool = true) { drawText(g, words, r.toFloat(), where); }
inline void drawText(juce::Graphics& g, const juce::String& words, int x, int y, int wide, int tall, juce::Justification where, bool = true) { drawText(g, words, juce::Rectangle<int>(x, y, wide, tall).toFloat(), where); }
/** Igual, para nomes: o que não cabe aperta um pouco ou perde o meio ("Grv..ick 18"). */
inline void fitText(juce::Graphics& g, const juce::String& words, juce::Rectangle<int> r, juce::Justification where) {
    if (words.isNotEmpty() && !r.isEmpty()) drawText(g, Lines::fit(g.getCurrentFont(), words, static_cast<float>(r.getWidth())), r.toFloat(), where);
}
/** No Windows, o JUCE desenharia pela placa de vídeo; com o mesmo desenhista nos dois sistemas, a imagem sai igual e os temas valem. */
inline void samePainter(juce::Component& window) {
    if (auto* peer = window.getPeer(); peer != nullptr && peer->getCurrentRenderingEngine() != 0) peer->setCurrentRenderingEngine(0);
}
} // namespace theme
