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
    enum Face { Sans, SansBold, Mono, MonoBold, Narrow, NarrowBold, Medium, Thin };
    static juce::Typeface::Ptr get(Face face) {
        if (instance() == nullptr) instance() = new Faces();
        return instance()->all_[face];
    }
    ~Faces() override { instance() = nullptr; }

private:
    static Faces*& instance() {
        static Faces* faces = nullptr;
        return faces;
    }
    Faces()
        : all_{load(FontData::NotoSansRegular_ttf, FontData::NotoSansRegular_ttfSize),
               load(FontData::NotoSansBold_ttf, FontData::NotoSansBold_ttfSize),
               load(FontData::DejaVuSansMono_ttf, FontData::DejaVuSansMono_ttfSize),
               load(FontData::DejaVuSansMonoBold_ttf, FontData::DejaVuSansMonoBold_ttfSize),
               load(FontData::NotoSansExtraCondensedRegular_ttf, FontData::NotoSansExtraCondensedRegular_ttfSize),
               load(FontData::NotoSansExtraCondensedSemiBold_ttf, FontData::NotoSansExtraCondensedSemiBold_ttfSize),
               load(FontData::NotoSansMedium_ttf, FontData::NotoSansMedium_ttfSize),
               load(FontData::NotoSansExtraCondensedLight_ttf, FontData::NotoSansExtraCondensedLight_ttfSize)} {}
    static juce::Typeface::Ptr load(const char* data, int size) {
        return juce::Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
    }
    juce::Typeface::Ptr all_[8];
};
/** `px` como no CSS: o tamanho da letra, não a altura da linha. Um pouco mais estreita que o normal, para
    os menus e as listas ficarem compactos. */
inline juce::Font font(float px, bool bold = false) {
    return juce::Font(juce::FontOptions().withPointHeight(px).withStyle(bold ? "Bold" : "Regular").withHorizontalScale(0.9f));
}
/** Letra de largura fixa, para números (tempo, posição, CPU). */
inline juce::Font mono(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::MonoBold : Faces::Mono)).withPointHeight(px));
}
/** Letra estreita: menus do topo, relógio, números dos canais e nomes em pé do mixer. */
inline juce::Font narrow(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(bold ? Faces::NarrowBold : Faces::Narrow)).withPointHeight(px));
}
/** Um pouco mais forte: nomes de caixas, listas e controles nas janelas. */
inline juce::Font medium(float px) {
    return juce::Font(juce::FontOptions(Faces::get(Faces::Medium)).withPointHeight(px).withHorizontalScale(0.96f));
}
/** Estreita e fina: os números das caixas claras e vermelhas. */
inline juce::Font thin(float px) {
    return juce::Font(juce::FontOptions(Faces::get(Faces::Thin)).withPointHeight(px));
}
inline juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }

/** Uma linha com a base num pixel inteiro, para os traços deitados das letras ficarem nítidos. `x` é o começo, o meio
    ou o fim dela, conforme `where`. */
inline void drawWords(juce::Graphics& g, const juce::Font& face, const juce::String& words, float x, int baseline, juce::Justification where = juce::Justification::left) {
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(face, words, 0, 0);
    const float wide = where.testFlags(juce::Justification::left) ? 0 : juce::GlyphArrangement::getStringWidth(face, words);
    glyphs.draw(g, juce::AffineTransform::translation(x - (where.testFlags(juce::Justification::right) ? wide : wide / 2), static_cast<float>(baseline)));
}

/** Uma linha em que cada letra começa num pixel inteiro: as hastes ficam nítidas, e a mesma palavra sai igual em
    qualquer lugar da tela. `gap`: um pouco mais de espaço entre as letras. Copiar uma linha pronta não custa nada. */
class Line {
public:
    Line() = default;
    Line(const juce::Font& face, const juce::String& words, float gap = 0) {
        auto body = std::make_shared<Body>();
        body->glyphs.addLineOfText(face, words, 0, 0);
        for (int i = 0; i < body->glyphs.getNumGlyphs(); ++i) {
            auto& glyph = body->glyphs.getGlyph(i);
            const float wide = glyph.getRight() - glyph.getLeft();
            glyph.moveBy(body->ends.back() - glyph.getLeft(), 0);
            body->ends.push_back(body->ends.back() + std::round(wide + gap));
        }
        body_ = std::move(body);
    }
    float width() const { return body_ == nullptr ? 0 : body_->ends.back(); }
    int size() const { return body_ == nullptr ? 0 : static_cast<int>(body_->ends.size()) - 1; }
    /** Onde acaba a letra `i`, contada a partir de 1; 0 é o começo da linha. */
    float end(int i) const { return body_->ends[static_cast<size_t>(i)]; }
    void draw(juce::Graphics& g, float x, float baseline) const {
        if (body_ != nullptr) body_->glyphs.draw(g, juce::AffineTransform::translation(std::round(x), std::round(baseline)));
    }

private:
    struct Body {
        juce::GlyphArrangement glyphs;
        std::vector<float> ends{0.0f};
    };
    std::shared_ptr<const Body> body_;
};
/** As linhas já prontas, para as centenas de nomes da playlist não serem montadas de novo a cada pintura. */
class Lines final : private juce::DeletedAtShutdown {
public:
    /** O nome inteiro ou, sem espaço para ele, o começo e o fim ("Voc..igh"); vazia quando nem isso cabe. */
    static Line get(const juce::Font& face, const juce::String& words, float gap = 0, float room = 1.0e6f) {
        if (instance() == nullptr) instance() = new Lines();
        auto& kept = instance()->kept_;
        if (kept.size() > 4000) kept.clear();
        const auto [place, fresh] = kept.try_emplace({words, face.getTypefaceName() + face.getTypefaceStyle(), face.getHeight(), face.getHorizontalScale(), gap, std::floor(room)});
        if (fresh) place->second = fitted(face, words, gap, std::floor(room));
        return place->second;
    }
    ~Lines() override { instance() = nullptr; }

private:
    using Key = std::tuple<juce::String, juce::String, float, float, float, float>;
    static Lines*& instance() {
        static Lines* lines = nullptr;
        return lines;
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
} // namespace theme
