// Renderiza o beat de demonstração para um WAV. Uso: zest_render [saida.wav] [compassos]
#include "zest/demo.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {
void put(std::ofstream& f, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) f.put(static_cast<char>((value >> (8 * i)) & 0xFF));
}
} // namespace

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "zest-demo.wav";
    const int bars = argc > 2 ? std::clamp(std::atoi(argv[2]), 1, 256) : 4;
    constexpr int rate = 48000;

    zest::Engine engine(rate);
    zest::loadDemo(engine);
    engine.play();

    const int total = static_cast<int>(bars * 16 * (60.0 / 128 / 4) * rate);
    std::ofstream file(path, std::ios::binary);
    if (!file) { std::fprintf(stderr, "Não consegui criar %s\n", path.c_str()); return 1; }
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(total) * 4;
    file.write("RIFF", 4); put(file, 36 + dataBytes, 4); file.write("WAVEfmt ", 8);
    put(file, 16, 4); put(file, 1, 2); put(file, 2, 2); put(file, rate, 4);
    put(file, rate * 4, 4); put(file, 4, 2); put(file, 16, 2);
    file.write("data", 4); put(file, dataBytes, 4);

    float left[256], right[256];
    for (int done = 0; done < total;) {
        const int n = std::min(256, total - done);
        engine.process(left, right, n);
        for (int i = 0; i < n; ++i) {
            for (float v : {left[i], right[i]})
                put(file, static_cast<std::uint16_t>(static_cast<std::int16_t>(std::clamp(v, -1.0f, 1.0f) * 32767)), 2);
        }
        done += n;
    }
    std::printf("%s: %d compassos renderizados\n", path.c_str(), bars);
    return file.good() ? 0 : 1;
}
