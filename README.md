<p align="center"><img src="packaging/icon.png" width="96" alt=""></p>

<h1 align="center">Zest Studio</h1>
<p align="center">Estúdio de música para Windows e Linux: patterns, piano roll, playlist, mixer, gravação e plugins embutidos.</p>

## Novidades da 0.8.1

- Menu OPÇÕES no padrão do FL: configurações de áudio e de MIDI (F10), com os extras em submenus
- Acentos corrigidos nos menus

## Novidades da 0.8

- Vocoder de 16 bandas (a voz vem pelo sidechain) e repetidor de fatias no ritmo da música

## Novidades da 0.7

- Ícone novo: uma fatia de cítrico com gomos de equalizador
- Plugins CLAP mostram a própria tela dentro da janela do app
- Opção de isolar cada plugin num processo separado (OPÇÕES): se um plugin travar, o app continua

## Novidades da 0.6

- Modo performance com cenas e pads, gravação em um trecho marcado e monitor da entrada
- Teclado MIDI com pitch bend, aftertouch, pedal e MPE
- Automação de instrumentos com curvas e blocos na Playlist, LFOs, seguidor de volume e macros
- Compasso e andamento mudando no meio da música
- Ableton Link, MIDI Clock e timecode (MTC)
- Plugins CLAP além de VST3, ASIO no Windows e medição do atraso da placa
- Pistas com nome, cor, solo e grupos

## Baixar

Pegue o instalador na [página de versões](https://github.com/Battestin/zest-studio/releases/latest):

| Sistema | Arquivo | Como instalar |
| --- | --- | --- |
| Windows 10 e 11 (64 bits) | `...-instalador.exe` | Abra e siga os passos. O Windows pode avisar que o editor é desconhecido: "Mais informações" → "Executar assim mesmo" |
| Windows, sem instalar | `...-portatil.zip` | Descompacte e abra `Zest Studio.exe` |
| Ubuntu 22.04+, Debian 12+, Mint 21+ | `.deb` | `sudo apt install ./zest-studio_*.deb` |
| Outras distribuições | `.AppImage` | `chmod +x ZestStudio-*.AppImage` e execute |

Licença [AGPL-3.0](LICENSE). Feito com [JUCE](https://juce.com) e [Ableton Link](https://github.com/Ableton/link) (GPL-2.0 ou posterior), [CLAP](https://github.com/free-audio/clap) (MIT) e ASIO (GPL-3.0). Veja o [roteiro](ROADMAP.md) e o [plano de trabalho](PLANO.md).

---

# Zest Studio

Situação de cada recurso planejado: [ROADMAP.md](ROADMAP.md).

DAW com duas partes:

- **`native/`**: a versão nativa em C++, para Linux e Windows. É o rumo atual do projeto.
- **Raiz (`index.html`, `js/`)**: a versão web, completa o bastante para usar, mantida como referência.

## Versão nativa (C++)

Motor C++17 sem dependências: sequenciador com precisão de amostra, 64 vozes, mixer (Master + 12 inserts, EQ, limiter), instrumentos (bumbo, caixa, chimbal, palma, tom, aro, cowbell, prato, synth, 808, FM, pluck, órgão, sampler) e 35 efeitos ajustáveis em tempo real (vocoder, repetidor de fatias, reverb, delay, ping-pong, delay de fita, compressor, compressor FET/óptico, multibanda, limiter, maximizer, gate, de-esser, transient shaper, filtro, auto-wah, EQ paramétrico, gráfico e dinâmico, distorção, saturador, amplificador, crusher, chorus, flanger, phaser, vibrato, tremolo, auto-pan, ring mod, afinador de voz, reverb por convolução, fase, gerador de sinal, utilitário). O reverb é algorítmico, então soa diferente do da versão web.

Linux, sem CMake:

```bash
cd native && make test
```

Linux ou Windows, com CMake (no Windows, com o Visual Studio instalado):

```bash
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release
ctest --test-dir native/build -C Release
```

### App com interface (JUCE)

Precisa do JUCE 9.0.7 em `native/external/JUCE`:

```bash
git clone --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git native/external/JUCE
git clone --depth 1 --branch Link-4.1.1 --recurse-submodules https://github.com/Ableton/link.git native/external/link
git clone --depth 1 --branch 1.2.7 https://github.com/free-audio/clap.git native/external/clap
```

No Linux, das bibliotecas:

```bash
sudo apt-get install cmake libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev
```

Com isso, os comandos CMake acima também geram o app. Para abrir no Linux:

```bash
"native/build/ZestStudio_artefacts/Release/Zest Studio"
```

### O que o app faz

Playlist (F5), Channel Rack (F6), piano roll (F7) e mixer (F9) em janelas internas. Vários patterns (F4 cria, F2 renomeia, + e - trocam) e modo Pattern ou Song (L). Busca de comandos com Ctrl+K, 33 efeitos embutidos, e efeitos e instrumentos VST3 de outras empresas (efeitos no mixer, instrumentos em "+ Adicionar canal"; nos dois há "Procurar plugins VST3"). Toca com teclado MIDI, importa arquivos .mid, e na Playlist Shift+clique corta um bloco, as bolinhas nos cantos de um áudio criam fades e o botão direito na régua marca as partes da música. O editor de áudio (VER → Editor de áudio, ou "Editar áudio" nos ajustes do canal) recorta, inverte, normaliza, cria fades, estica sem mudar o tom e muda o tom sem mudar a duração. Nos ajustes do canal há acorde automático e arpejador; no menu OPÇÕES dá para ligar os botões de um controlador MIDI ao volume, pan ou BPM. VER → Analisador de som mostra espectro, forma de onda, pico, RMS, correlação estéreo e LUFS, do Master ou de qualquer insert. Em VER → Modo performance, cada pattern vira um botão: a troca entra no compasso certo, vários tocam juntos e um pode chamar o próximo sozinho. Em VER → Automação, desenhe como volume, pan ou um efeito mudam ao longo da música, ou gere uma onda que se repete. O sintetizador tem wavetable, uníssono, ruído, três filtros e LFO; o sampler tem envelope, loop, fatias e modo granular. Blocos de áudio acompanham o BPM, alinham as batidas na grade e têm volume e curvas de fade próprios (duplo clique no bloco). Gravando com um trecho em repetição, cada volta vira uma tentativa para escolher depois. No menu EDITAR, notas ganham probabilidade, repetição, pan, flam e detector de acorde e escala. ARQUIVO → Exportar também gera um pacote .zip com tudo. No browser dá para apontar a sua pasta de áudios, favoritar, etiquetar e ouvir um loop no andamento da música. Botão direito em qualquer knob liga um controlador MIDI. No mixer, Ctrl+clique na luz de um insert ouve só ele. Mixer com volume, pan, mute, nome, EQ de 3 bandas e até 10 plugins por insert; cada insert pode sair para outro (bus), ter até 4 sends pré ou pós fader, e o compressor aceita sidechain. Fórmulas de compasso (menu OPÇÕES), mudanças de BPM e repetição de um trecho (régua da Playlist), tap tempo e contagem antes de gravar. O visual é o mesmo da versão web. Até 32 canais, cada um com volume, pan, solo (Ctrl+clique) e ajustes do instrumento; arraste um arquivo de áudio para a janela para usá-lo no Sampler, ou para a Playlist para tocá-lo na música (até 10 minutos; as bordas do bloco aparam o começo e o fim). No modo Song, Gravar + Tocar grava o microfone num bloco novo. Menus no topo, browser lateral (Alt+F8), janela de atalhos (F1), janelas que maximizam, e abre os projetos `.zest` da versão web. Volume, pitch e swing gerais, metrônomo (Ctrl+M), teclado do computador como piano (Ctrl+T) com gravação, e salvamento automático: ao abrir de novo, o projeto volta de onde parou (no Linux, a cópia fica em `~/.config/Zest Studio/`). Desfazer e refazer.

### Salvar e exportar

Projeto em `.zestproj`. Exportação em WAV (16, 24 ou 32 bits), MP3, FLAC, OGG, AIFF, MIDI e stems. No modo Song sai a música inteira; no modo Pattern, 4 repetições do pattern atual. O MP3 precisa do FFmpeg instalado, também no Windows.

Teste da exportação sem as bibliotecas gráficas (Linux):

```bash
native/tests/build_export_test.sh
```

### O que já foi testado

No Linux: o app compila com CMake, abre e toca; passam os testes do motor, da exportação, da edição e da interface (cliques simulados), e `"Zest Studio" --selftest` confere os atalhos de teclado. Os diálogos de abrir, salvar, exportar e áudio ainda não foram testados à mão. O Windows não foi testado.

# Versão web

JavaScript puro (Web Audio + Canvas), sem dependências nem build.

## Rodar

```bash
node server.js
```

Abra http://localhost:5173.

## O que já funciona

- **Channel Rack**: sequenciador de passos, volume, panorama, mute/solo, roteamento para o mixer.
- **Piano roll**: desenhar, pintar, apagar, silenciar, cortar, selecionar, copiar/colar, quantizar, velocity.
- **Playlist**: 24 tracks, mover e redimensionar clipes de pattern, mute por track.
- **Mixer**: Master + 12 inserts, EQ de 3 bandas, 10 slots de plugin por insert, medidores.
- **Instrumentos**: Bumbo, Caixa, Chimbal, Palma, Zest Synth, Zest FM, Zest Pluck, Zest 808, Sampler.
- **Efeitos**: Reverb, Delay, Compressor, Limiter, Filter, Distortion, Crusher, Chorus, Flanger, Phaser, Tremolo, AutoPan.
- Desfazer/refazer, salvamento automático, salvar/abrir `.zest`, exportar WAV, teclado do computador como piano.

## O que falta

- Clipes de áudio na Playlist e gravação de microfone
- Clipes de automação
- Entrada MIDI e importação/exportação de `.mid`
- Time-stretch, fatiador de samples, editor de áudio
- Sidechain e roteamento livre entre inserts
- Plugins VST (exigem uma versão nativa; o navegador não carrega VST)

## Estrutura

| Arquivo | Função |
| --- | --- |
| `js/state.js` | Modelo do projeto e desfazer/refazer |
| `js/engine.js` | Áudio, instrumentos, sequenciador, WAV |
| `js/plugins.js` | Efeitos nativos (para criar um novo, adicione uma entrada em `EFFECTS`) |
| `js/autosave.js` | Salvamento automático no navegador |
| `js/ui/` | Janelas e editores |
