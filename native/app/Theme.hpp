#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <FontData.h>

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
} // namespace theme
