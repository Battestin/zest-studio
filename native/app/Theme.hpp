#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <FontData.h>

namespace theme {
const juce::Colour background(0xff1b1f23), panel(0xff2f363d), panel2(0xff3a434b), line(0xff14171a),
    accent(0xffff9f43), green(0xff7bea7b), text(0xffdce2e7), muted(0xff8f9aa4), selected(0xffff6b6b);
/** As letras vão dentro do executável, para o app ficar igual no Windows e no Linux. */
struct Faces final : private juce::DeletedAtShutdown {
    static juce::Typeface::Ptr get(bool mono, bool bold) {
        if (instance() == nullptr) instance() = new Faces();
        return instance()->all_[(mono ? 2 : 0) + (bold ? 1 : 0)];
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
               load(FontData::DejaVuSansMonoBold_ttf, FontData::DejaVuSansMonoBold_ttfSize)} {}
    static juce::Typeface::Ptr load(const char* data, int size) {
        return juce::Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
    }
    juce::Typeface::Ptr all_[4];
};
/** `px` como no CSS: o tamanho da letra, não a altura da linha. */
inline juce::Font font(float px, bool bold = false) {
    return juce::Font(juce::FontOptions().withPointHeight(px).withStyle(bold ? "Bold" : "Regular"));
}
/** Letra de largura fixa, para números (tempo, posição, CPU). */
inline juce::Font mono(float px, bool bold = false) {
    return juce::Font(juce::FontOptions(Faces::get(true, bold)).withPointHeight(px));
}
inline juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }
} // namespace theme
