<p align="center"><img src="packaging/icon.png" width="96" alt="Ícone do Zest Studio"></p>

<h1 align="center">Zest Studio</h1>
<p align="center">Estúdio de música para Windows e Linux: patterns, piano roll, playlist, mixer, gravação e plugins embutidos.</p>

<p align="center">
  <a href="README.md">English</a> · <b>Português (Brasil)</b>
</p>

<p align="center">
  <a href="https://github.com/Battestin/zest-studio/releases/latest"><img alt="Última versão" src="https://img.shields.io/github/v/release/Battestin/zest-studio"></a>
  <a href="LICENSE"><img alt="Licença: AGPL-3.0" src="https://img.shields.io/badge/licen%C3%A7a-AGPL--3.0-blue"></a>
  <img alt="Plataformas: Windows e Linux" src="https://img.shields.io/badge/plataformas-Windows%20%7C%20Linux-lightgrey">
</p>

## Baixar

Pegue o instalador na [página de versões](https://github.com/Battestin/zest-studio/releases/latest):

| Sistema | Arquivo | Como instalar |
| --- | --- | --- |
| Windows 10 e 11 (64 bits) | `...-instalador.exe` | Abra e siga os passos. O Windows pode avisar que o editor é desconhecido: "Mais informações" → "Executar assim mesmo" |
| Windows, sem instalar | `...-portatil.zip` | Descompacte e abra `Zest Studio.exe` |
| Ubuntu 22.04+, Debian 12+, Mint 21+ | `.deb` | `sudo apt install ./zest-studio_*.deb` |
| Outras distribuições | `.AppImage` | `chmod +x ZestStudio-*.AppImage` e execute |

## O que ele faz

O Zest Studio é um estúdio de música independente, com nome, visual e plugins próprios. A interface existe em **português do Brasil** e em **inglês**, e segue o idioma do seu sistema (dá para trocar em OPÇÕES › Idioma).

**Compor**
- Channel Rack (F6), piano roll (F7), playlist (F5) e mixer (F9) em janelas flutuantes; vários patterns; modos Pattern e Song.
- Piano roll com lápis, pincel, borracha, silenciar, cortar e selecionar; quantizar, humanizar, flam, dedilhado, arpejador, detector de acorde e escala, probabilidade, repetição e micro-timing por nota.
- Teclado MIDI com pitch bend, aftertouch, pedal de sustain, roda de modulação e MPE; importa e exporta arquivos `.mid`.
- Automação de volume, pan e controles de efeitos e instrumentos, com curvas, LFOs, seguidor de volume e quatro macros.
- Mudanças de compasso e de andamento (inclusive aos poucos) em qualquer ponto da música.
- Modo performance: cada pattern vira um botão, com quantização de disparo, cenas salvas e ações de sequência. Na playlist, os clipes antes do marcador de início são disparados ao vivo e podem ser gravados na música.

**Áudio**
- Blocos de áudio na playlist com fades, crossfades, volume por bloco, acompanhamento do BPM, alinhamento das batidas e marcadores de warp à mão.
- Editor de áudio: zoom, recortar, inverter, normalizar, fades, pontos de loop, fatiar, esticar sem mudar o tom (preservando a voz) e mudar o tom.
- Gravação com contagem, punch-in/out, ouvir a entrada e comping de takes.
- Sampler com ADSR, loop, fatias, modo granular, filtro e multisample.

**Mixer e efeitos**
- Master + 500 inserts, EQ de 3 bandas, até 25 plugins por insert, sends, buses, sidechain e compensação de atraso dos plugins.
- Analisador com espectro, osciloscópio, RMS, correlação estéreo e LUFS; EQ desenhado sobre o espectro.
- 14 instrumentos (bumbo, caixa, chimbal, palma, tom, aro, cowbell, prato, synth, 808, FM, pluck, órgão, sampler) e 35 efeitos: reverb, delay, compressores, multibanda, limiter, maximizer, gate, de-esser, transient shaper, filtro, EQ paramétrico, gráfico e dinâmico, distorção, saturador, amplificador, crusher, chorus, flanger, phaser, vibrato, tremolo, auto-pan, ring mod, afinador de voz, reverb por convolução, vocoder, repetidor de fatias e outros.

**Plugins e conexões**
- Abre efeitos e instrumentos **VST3** e **CLAP**, cada um com a janela do próprio plugin, e tem uma opção para rodar cada plugin em um processo separado, para que uma falha dele não derrube o app.
- Ableton Link, MIDI Clock e timecode MIDI (MTC) de entrada e saída, ASIO no Windows e medição do atraso da placa de som.
- Abre os projetos `.zest` da versão web deste projeto.

**Salvar e exportar**
- Projeto em `.zestproj`, com os samples dentro, e salvamento automático.
- Exporta em WAV (16, 24 ou 32 bits), FLAC, AIFF, OGG, MP3, M4A, MIDI e stems, ou um pacote `.zip` com tudo.

Veja o [roteiro](ROADMAP.pt-BR.md) para a situação de cada recurso planejado e o [plano de trabalho](PLANO.md) (diário interno, em português).

## Novidades da 0.10

- Escolha o microfone em qualquer canal do mixer (Entrada), ouvindo pelos efeitos dele
- **Zest Grand**, um piano de cauda americano gravado de verdade
- O FFmpeg vem nos instaladores: exportar MP3 e M4A funciona direto

## Novidades da 0.9

- Interface em inglês e português, seguindo o idioma do sistema (OPÇÕES › Idioma)

## Compilar a partir do código

O projeto tem duas partes:

- **`native/`**: a versão nativa em C++, para Linux e Windows. É o produto principal.
- **Raiz (`index.html`, `js/`)**: a versão web original, mantida como referência.

### Só o motor e os testes (sem bibliotecas gráficas)

```bash
cd native && make test
```

### App completo (CMake + JUCE)

O app precisa do [JUCE](https://juce.com) 9.0.7, do [Ableton Link](https://github.com/Ableton/link) 4.1.1 e dos cabeçalhos do [CLAP](https://github.com/free-audio/clap) em `native/external`:

```bash
git clone --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git native/external/JUCE
git clone --depth 1 --branch Link-4.1.1 --recurse-submodules https://github.com/Ableton/link.git native/external/link
git clone --depth 1 --branch 1.2.7 https://github.com/free-audio/clap.git native/external/clap
```

No Linux, instale antes as bibliotecas:

```bash
sudo apt-get install cmake libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev
```

Depois, no Linux ou no Windows (com o Visual Studio):

```bash
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release
ctest --test-dir native/build -C Release
```

Para abrir no Linux:

```bash
"native/build/ZestStudio_artefacts/Release/Zest Studio"
```

A exportação em MP3 e M4A usa o FFmpeg: o instalador do Windows, o zip portátil, o AppImage e o `.deb` já trazem a mesma cópia. Não há nada para instalar à mão.

### Testes

O `ctest` roda os testes do motor, da exportação, da edição, da interface (cliques simulados), de VST3/CLAP e do isolamento de plugins. `"Zest Studio" --selftest` aciona a janela do app de verdade para conferir os atalhos de teclado.

## Versão web

JavaScript puro (Web Audio + Canvas), sem dependências nem build:

```bash
node server.js
```

Abra http://localhost:5173.

## Situação atual e limites

Tudo o que está no roteiro foi feito, compila e passa nos testes no Linux e no Windows (GitHub Actions). Algumas partes só foram conferidas com entrada simulada ou plugins de teste, sem equipamento de verdade:

- Aparelhos e controladores MIDI, áudio ASIO e a medição de atraso.
- Instrumentos VST3 e plugins CLAP de outras empresas (só quatro efeitos VST3 de terceiros e plugins de teste nossos foram usados).
- Som saindo no Windows, e o Ableton Link entre duas máquinas.

Relatos de erro, com o sistema e os passos para repetir, são muito bem-vindos.

## Contribuir e licença

Veja [CONTRIBUTING.pt-BR.md](CONTRIBUTING.pt-BR.md). Licença [AGPL-3.0](LICENSE). Feito com [JUCE](https://juce.com), [Ableton Link](https://github.com/Ableton/link) (GPL-2.0 ou posterior), [CLAP](https://github.com/free-audio/clap) (MIT) e ASIO (GPL-3.0). Os instaladores levam o [FFmpeg](https://ffmpeg.org) e a [LAME](https://lame.sourceforge.io) (LGPL), e o piano Zest Grand usa as [amostras da University of Iowa](https://theremin.music.uiowa.edu/MISpiano.html) (Steinway modelo B, uso livre). A interface usa as letras Open Sans, Share e Roboto Condensed (SIL OFL 1.1) e DejaVu Sans Mono (licença Bitstream Vera). O Zest Studio é um projeto independente e não tem ligação com a Image-Line nem com outros fabricantes de estúdios de música.
