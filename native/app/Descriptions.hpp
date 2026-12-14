// Uma frase em português para cada instrumento e efeito, mostrada ao passar o mouse.
#pragma once
#include "Project.hpp"

inline juce::String describeEffect(zest::EffectType type) {
    using T = zest::EffectType;
    const char* text = "";
    switch (type) {
        case T::Reverb: text = "Dá a sensação de sala: do quarto pequeno à catedral"; break;
        case T::Delay: text = "Eco no ritmo da música"; break;
        case T::Compressor: text = "Segura os picos e deixa o som mais firme; aceita sidechain"; break;
        case T::Limiter: text = "Aumenta o volume sem deixar estourar"; break;
        case T::Filter: text = "Corta graves ou agudos, bom para transições"; break;
        case T::Distortion: text = "Suja o som, do calor leve ao rasgado"; break;
        case T::Bitcrusher: text = "Som de videogame antigo, com menos bits"; break;
        case T::Chorus: text = "Engrossa, como várias vozes juntas"; break;
        case T::Flanger: text = "Efeito de avião passando"; break;
        case T::Phaser: text = "Ondulação suave, muito usada em teclados e guitarras"; break;
        case T::Tremolo: text = "O volume pulsa no ritmo"; break;
        case T::AutoPan: text = "O som passeia entre o lado esquerdo e o direito"; break;
        case T::Gate: text = "Silencia o ruído entre uma nota e outra; aceita sidechain"; break;
        case T::PingPong: text = "Eco que pula de um lado para o outro"; break;
        case T::RingMod: text = "Timbre metálico, de robô"; break;
        case T::AutoWah: text = "Wah-wah que acompanha a força do som"; break;
        case T::Saturator: text = "Calor de fita e válvula"; break;
        case T::Parametric: text = "Equalizador: escolha a frequência exata e aumente ou corte"; break;
        case T::Utility: text = "Volume, largura do estéreo e mono"; break;
        case T::VintageComp: text = "Compressor com caráter: FET agressivo ou óptico macio"; break;
        case T::Maximizer: text = "Deixa a música bem alta sem estalar (para o Master)"; break;
        case T::DeEsser: text = "Amacia o chiado dos S da voz"; break;
        case T::Multiband: text = "Comprime graves, médios e agudos separadamente"; break;
        case T::Transient: text = "Mais ou menos impacto no começo de cada batida"; break;
        case T::GraphicEq: text = "Equalizador de 8 faixas"; break;
        case T::DynamicEq: text = "Corta uma frequência só quando ela exagera"; break;
        case T::TapeDelay: text = "Eco de fita, quente e um pouco instável"; break;
        case T::Vibrato: text = "A afinação balança de leve"; break;
        case T::Amp: text = "Amplificador de guitarra com caixa"; break;
        case T::Phase: text = "Inverte a fase e alinha os dois lados"; break;
        case T::TestTone: text = "Gera um sinal de teste: tom, ruído ou varredura"; break;
        case T::Tuner: text = "Afina a voz na escala da música"; break;
        case T::Convolution: text = "Reverb de um ambiente real, carregado de um arquivo"; break;
        case T::Vocoder: text = "A voz (do sidechain) \"fala\" através de outro som, como um synth"; break;
        case T::BeatRepeat: text = "Repete pedaços do som no ritmo da música (stutter)"; break;
        case T::External: text = "Plugin VST3 instalado no seu computador"; break;
    }
    return juce::String::fromUTF8(text);
}

inline juce::String describeInstrument(zest::Instrument type) {
    using I = zest::Instrument;
    const char* text = "Clique para criar um canal com este instrumento";
    switch (type) {
        case I::Kick: text = "Bumbo: a batida grave que marca o ritmo"; break;
        case I::Snare: text = "Caixa: o estalo dos tempos 2 e 4"; break;
        case I::Hat: text = "Chimbal: o tique-tique que dá movimento"; break;
        case I::Clap: text = "Palma"; break;
        case I::Synth: text = "Sintetizador para melodias, acordes e baixos"; break;
        case I::FM: text = "Timbres de sino, piano elétrico e metal"; break;
        case I::Pluck: text = "Corda beliscada, como violão ou harpa"; break;
        case I::Bass808: text = "O grave longo do trap"; break;
        case I::Tom: text = "Tom de bateria, bom para viradas"; break;
        case I::Rim: text = "Batida no aro: um clique seco"; break;
        case I::Cowbell: text = "O sino de metal"; break;
        case I::Cymbal: text = "Prato longo, para abrir um refrão"; break;
        case I::Grand: text = "Piano de cauda americano, gravado de um Steinway modelo B"; break;
        case I::Organ: text = "Órgão: timbre cheio e sustentado"; break;
        default: break;
    }
    return juce::String::fromUTF8(text);
}
