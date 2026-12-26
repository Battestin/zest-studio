# Roteiro do Zest Studio

[English](ROADMAP.md) · [Português (Brasil)](ROADMAP.pt-BR.md)

Lista de recursos pedida para o projeto, item por item, com a situação real de cada um.

- ✅ **Feito**: o item inteiro funciona.
- 🟡 **Parcial**: parte funciona; a coluna diz o que falta.
- ⬜ **Planejado**: ainda não existe.

O checklist [Paridade com a versão web](#paridade-com-a-versão-web), no fim, está completo. A prioridade agora são os itens abaixo, pelas [fases](#fases).

"Web" é a versão em JavaScript na raiz. "Nativo" é a versão em C++ em `native/`, que é o rumo do projeto. A versão nativa compila e passa nos testes no Linux e no Windows (GitHub Actions); no Windows ninguém ouviu o som numa máquina real ainda.

**Resumo dos 43 itens: 43 feitos, 0 parciais, 0 não começados.**

## 1. Motor de áudio, sincronismo e transporte

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Controle de transporte | ✅ | Web e nativo: play, pause, stop, gravar notas pelo teclado, loop do pattern. Nativo: repetir um trecho da música (arraste na régua da Playlist), gravar o microfone no modo Song, punch-in/out no trecho marcado, ouvir a entrada | — | — |
| Relógio e tempo | ✅ | Web e nativo: BPM, metrônomo. Nativo: tap tempo, contagem de um compasso antes de gravar, três sons de clique com volume | — | — |
| Fórmulas de compasso | ✅ | Nativo: 2/4, 3/4, 4/4, 5/4, 6/8 e 7/8, mudando no meio da música; mudanças de BPM de uma vez ou aos poucos (botão direito na régua) | — | — |
| Sincronismo externo | ✅ | Nativo: Ableton Link (tempo, play e stop); enviar e seguir MIDI Clock e timecode MTC (menu OPÇÕES). Testado com um segundo programa simulado na mesma máquina, sem aparelhos de verdade | — | — |
| Gestão de hardware | ✅ | Nativo: tela de driver, taxa, buffer e entrada; ASIO no Windows; medição do atraso real da placa (menu OPÇÕES), descontado nas gravações. ASIO e a medição não foram testados numa placa de verdade. CoreAudio: fora do alvo | — | — |

## 2. Arranjo e timeline

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Pistas | ✅ | Web e nativo: pistas de patterns e Master; áudio e patterns em qualquer pista. Nativo: 500 pistas com nome, cor, tamanho, solo e grupos que recolhem (botão direito no nome); pistas de áudio ligadas a um canal do mixer e pistas de instrumento ligadas a um canal do rack; vários arranjos por projeto, que podem ser clonados e juntados; canal de saída MIDI para aparelho de fora (menu ADICIONAR, sem teste com aparelho de verdade); retorno com reverb no mixer | — | — |
| Clipes e regiões | ✅ | Web e nativo: inserir, mover, redimensionar, apagar, mutar pista. Nativo: nove ferramentas (desenhar, pintar, apagar, silenciar, deslizar, fatiar, selecionar, zoom, ouvir), foco em áudio, automação ou patterns, seletor de clipes, grupos de clipes e um menu em cada clipe para picotar, esticar, inverter, juntar, tornar único e quantizar; ganho, pan e tom por clipe | — | — |
| Fades e crossfades | ✅ | Nativo: fade de entrada e saída com tensão ajustável, arrastado no próprio clipe; áudios sobrepostos na mesma pista se emendam sozinhos ou à mão | — | — |
| Grade e snap | ✅ | Web e nativo: snap no piano roll, zoom horizontal. Nativo: 14 modos de encaixe, de tercinas a compassos, eventos e marcadores; com Alt, movimento livre; a roda muda o zoom e a altura das pistas | — | — |
| Marcadores de estrutura | ✅ | Nativo: nomear partes da música na régua (botão direito), arrastar e saltar entre elas; marcadores de compasso e de tom; marcadores que iniciam, repetem, pulam ou pausam a música, ou ligam e desligam a gravação | — | — |

## 3. Modo performance

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Matriz de cenas e clipes | ✅ | Nativo: um botão por pattern (VER → Modo performance); vários tocam juntos; cenas salvas no projeto; um loop de áudio pode tocar junto de um botão; disparo pelo controlador MIDI. A playlist tem o próprio modo performance (FERRAMENTAS → Preparar para o modo performance, Ctrl+P): os clipes antes do marcador de início são disparados com o mouse, o teclado ou um pad MIDI, cada pista tem as opções de disparo, sequência e sincronismo dela, e os disparos podem ser gravados na música | — | — |
| Quantização de disparo | ✅ | Nativo: na hora, no tempo, no compasso, a cada 2 ou 4 compassos, na amostra exata; grade própria por botão; troca recomeçando ou em legato | — | — |
| Follow actions | ✅ | Nativo: depois de algumas voltas, repetir, próximo, anterior, sortear ou parar; regra, voltas e chance próprias por botão | — | — |

## 4. MIDI e piano roll

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Ferramentas de edição | ✅ | Web e nativo: lápis, pincel, borracha, seleção retangular, faca, silenciar. Nativo: cola (menu EDITAR) e laço (Alt+arrastar na ferramenta de seleção) | — | — |
| Manipulação rítmica | ✅ | Web e nativo: quantizar início, swing. Nativo: quantizar o fim ou só pela metade, humanizar, arpejador, dedilhado, flam (menu EDITAR) | — | — |
| Manipulação melódica e harmônica | ✅ | Web e nativo: transpor oitava. Nativo: formar acordes, inverter, espelhar, legato, destacar escalas e ajustar notas a elas, descobrir a escala e o nome do acorde selecionado | — | — |
| Expressão e controladores | ✅ | Web e nativo: velocity. Nativo: teclado MIDI com nota segurada (e gravada com o tamanho certo), pitch bend, aftertouch (volume), pedal de sustain, roda de modulação (vibrato), MPE (opção no menu), CC ligável a qualquer botão; plugins VST recebem as mesmas mensagens. Testado com mensagens simuladas, sem um controlador físico; o Zest Pluck não acompanha o bend | — | — |
| Step sequencer | ✅ | Web e nativo: grade de 16 passos. Nativo: chance de tocar, repetição e ajuste fino do tempo em cada nota | — | — |

## 5. Edição de áudio

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Time-stretch e pitch-shift | ✅ | Nativo: mudar a duração sem mudar o tom e o tom sem mudar a duração, com opção que preserva o timbre da voz (formantes), no editor de áudio; um bloco de áudio acompanha o BPM da música em tempo real | — | — |
| Warping e transientes | ✅ | Nativo: acha as batidas e estica o áudio para cada uma cair na grade (1/4, 1/8 ou 1/16); os marcadores podem ser arrastados à mão no bloco | — | — |
| Editor de sample | ✅ | Nativo: forma de onda com zoom, selecionar trecho, recortar, apagar, silenciar, inverter, normalizar, volume, fades, aparar silêncio, marcar loop, fatiar (um som por tecla) | — | — |
| Comping de takes | ✅ | Nativo: gravando com um trecho repetindo, cada volta vira uma tentativa numa pista; corte (Shift+clique) e escolha o melhor pedaço de cada com duplo clique | — | — |

## 6. Mixer e roteamento

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Canais do mixer | ✅ | Web e nativo: volume, mute, pan, EQ. Nativo: 500 inserts (16 num projeto novo) em 8 disposições, presos à esquerda, no meio ou à direita; vários de uma vez, grupos, separadores e estados salvos; solo, trava, fase, lados trocados, separação estéreo e atraso manual em cada canal; inspetor com a entrada, os efeitos e o equalizador; gravação de áudio em qualquer ponto do canal | — | — |
| Roteamento flexível | ✅ | Nativo: um canal manda para quantos outros quiser, cada envio com o seu nível, ciclos bloqueados; cabos na tela; submix e retorno pelo menu; exportar um stem por bus ou por canal | — | — |
| Sidechain | ✅ | Nativo: o compressor e o gate podem reagir a outro insert, também nos stems exportados | — | — |
| Compensação de atraso (PDC) | ✅ | Nativo: o mixer alinha os caminhos pelo atraso que cada efeito informa (Zest Maximizer, Convolver e plugins VST), inclusive o sinal do sidechain | — | — |
| Medição visual | ✅ | Medidor de pico. Nativo: analisador do Master ou de qualquer insert com espectro, osciloscópio, RMS, correlação estéreo e LUFS (agora, 3 s e música toda) | — | — |

## 7. Automação e modulação

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Clipes de automação | ✅ | Nativo: automação de volume, pan, controles dos efeitos e dos instrumentos; 13 formas entre os pontos, com tensão; clipes na Playlist que se movem, copiam, fatiam e juntam; inverter, escalar, normalizar e suavizar os pontos; o tempo é automatizado pela régua (de uma vez ou aos poucos). No sampler, o filtro automatizado vale a partir da próxima nota | — | — |
| Moduladores internos | ✅ | Nativo: LFO ao vivo (também no modo Pattern), seguidor do volume de um canal, ondas geradas na automação e 4 macros que mexem em vários controles de uma vez (menu VER › Macros) | — | — |
| MIDI learn | ✅ | Nativo: botão direito em qualquer knob ou fader liga um botão do controlador, com mínimo e máximo ajustáveis; salvo no projeto | — | — |

## 8. Instrumentos

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Sampler | ✅ | Web e nativo: toca um arquivo em várias alturas. Nativo: tocar inteiro, seguir a nota (ADSR), loop, fatias, granular, filtro e multisample (vários arquivos, cada um na sua faixa de notas, no editor de áudio) | — | — |
| Sintetizador subtrativo / wavetable | ✅ | 2 osciladores, ADSR. Nativo: wavetable, uníssono de até 7 vozes, ruído, filtro passa-baixa, alta ou banda, envelope no filtro e LFO ligável ao filtro, afinação, volume ou wavetable | — | — |
| FM / aditivo / granular | ✅ | FM, órgão aditivo com harmônicos ajustáveis e sampler granular (nativo) | — | — |

## 9. Efeitos

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Dinâmica | ✅ | Web e nativo: compressor, limiter. Nativo: gate, compressor FET/óptico, maximizer com antecipação, de-esser, multibanda, transient shaper | — | — |
| EQ e filtro | ✅ | EQ de 3 bandas e filtro. Nativo: EQ paramétrico, EQ gráfico de 8 faixas, EQ dinâmico, auto-wah; o EQ de cada canal desenhado sobre o espectro, com pontos arrastáveis | — | — |
| Espaço e tempo | ✅ | Reverb e delay. Nativo: ping-pong, delay de fita; reverb por convolução com ambiente carregado de um arquivo | — | — |
| Modulação e saturação | ✅ | Web e nativo: chorus, flanger, phaser, tremolo, auto-pan, distorção, crusher. Nativo: vibrato, ring mod, saturador, amplificador | — | — |
| Correção e utilitários | ✅ | Nativo: ganho, largura estéreo e mono (Zest Utility), afinador de voz, inversão e alinhamento de fase, gerador de sinais de teste | — | — |
| Efeitos MIDI | ✅ | Nativo, por canal e sem alterar as notas escritas: acorde automático, arpejador, travar numa escala, eco de notas e variação aleatória de força | — | — |
| Progressões de acordes | ✅ | Nativo (Alt+P no piano roll): cria progressões em qualquer tom, refaz ou analisa o que já existe, modelos, ritmos, acordes digitados ou tocados, inversões, aberturas, acordes de passagem e desenhos de execução (arpejo, corte, humanizar, linha de baixo) | — | — |

## 10. Biblioteca, exportação e ecossistema

| Item | Situação | Hoje | Falta | Fase |
| --- | --- | --- | --- | --- |
| Browser de arquivos | ✅ | Web e nativo: lista de instrumentos, efeitos e samples. Nativo: abas com a árvore de pastas (o projeto atual com o histórico dele, plugins, modelos, as suas pastas), busca, favoritos, etiquetas suas, três disposições, prévia com a onda no andamento da música, arrastar para a playlist, os canais, o piano roll ou o mixer; Alt+F1 busca qualquer comando | — | — |
| Hospedagem de plugins | ✅ | Nativo: efeitos e instrumentos VST3 e CLAP, cada um com a tela do próprio plugin na janela do app, ajustes salvos no projeto. Opção de isolar cada plugin num processo separado (OPÇÕES; desligada de fábrica): se ele cair, o app segue. VST3 testado no Linux com os 4 Dragonfly Reverb; instrumentos VST3, CLAP (inclusive a tela) e isolamento, só com plugins de teste nossos. AU: fora do alvo |  | 6 |
| Exportação | ✅ | Nativo: WAV, FLAC, AIFF, MP3 e M4A (FFmpeg incluído), OGG, MIDI, vários de uma vez e sem travar a janela; 16/24/32 bits; mono; dithering; qualidade da leitura; marcadores, repetições e tempo dentro do WAV; stems por canal, por canal do mixer ou por pista; música inteira | — | — |
| Gestão de projeto | ✅ | Web e nativo: salvar, abrir, desfazer, autosave, samples dentro do projeto; exportar um pacote .zip com projeto, música, MIDI e áudios | — | — |

¹ **Decisão de licença pendente.** Depende de código de terceiros (ASIO SDK, CLAP, Ableton Link, biblioteca de time-stretch, codificador MP3 embutido). Conferir a licença de cada um antes de usar. O projeto é AGPLv3, como o JUCE gratuito; o suporte a VST3 vem junto com o JUCE.

## Fases

1. **Base nativa** (testável sem interface): parâmetros ajustáveis em tempo real; grafo do mixer com sends, buses, sidechain e PDC; timeline com mapa de tempo e compasso; modelo de projeto com desfazer.
2. **Interface nativa completa** ✅: piano roll, playlist e mixer no nível da versão web.
3. **Áudio**: sampler, clipes de áudio, gravação, editor, fades, time-stretch.
4. **Composição**: automação, moduladores, entrada MIDI, ferramentas do piano roll, modo performance.
5. **Som e biblioteca**: instrumentos, efeitos, medidores, browser.
6. **Ecossistema**: plugins externos, ASIO, sincronismo externo.

Os parâmetros dos efeitos nativos já podem mudar enquanto a música toca, sem recriar o efeito. Automação e moduladores podem ser construídos sobre isso.

## Requisitos de engenharia

| Requisito | Situação no nativo |
| --- | --- |
| C++ moderno, sem coleta de lixo | ✅ C++17 |
| Nada de alocação, lock ou disco na thread de áudio | ✅ Há teste que conta as alocações em `process()`: zero |
| Comunicação sem travas entre interface e áudio | ✅ Fila circular de um produtor e um consumidor |
| Osciladores sem aliasing | 🟡 PolyBLEP nos osciladores; falta oversampling na distorção |
| Filtros digitais | 🟡 Biquads (RBJ); sem FIR |
| Suavização de parâmetros e denormais | 🟡 Volume e pan suavizados, denormais zerados; falta suavizar o resto |
| Interpolação de samples (cúbica, sinc) | ✅ (cúbica, na versão nativa) |
| FFT / STFT | 🟡 FFT radix-2 própria para análise; sem motor de STFT |
| Processamento em vários núcleos | ⬜ |
| Drivers | 🟡 Pelo JUCE. ALSA testado; JACK e WASAPI não |
| MIDI 2.0 e MPE | 🟡 Pitch bend por nota em MPE (testado com mensagens simuladas); sem MIDI 2.0 |
| Desfazer/refazer e serialização | 🟡 Projeto em JSON; desfazer com cópias do projeto (100 níveis) |

## Paridade com a versão web

**46 de 46 feitos.** Tudo o que a versão do navegador faz, linha por linha. Só é marcado quando funciona no app em C++. A prioridade atual é fechar esta lista, e depois os itens acima.

### Janelas e piano roll

- [x] Janelas internas: arrastar, redimensionar, fechar, trazer para frente
- [x] F5 Playlist, F6 Channel Rack, F7 piano roll, F9 mixer
- [x] Maximizar janela; Esc fecha a janela ativa
- [x] Piano roll: desenhar, pintar, apagar, silenciar, cortar, selecionar (P B D T C E)
- [x] Botão direito apaga; borda direita redimensiona; Shift+arrastar duplica
- [x] Snap (1/4, 1/2, passo, batida, compasso) e último tamanho de nota lembrado
- [x] Faixa de velocity
- [x] Ctrl+A, C, X, V, B, Q; Ctrl+setas transpõem uma oitava; Delete
- [x] Ctrl+roda dá zoom; teclado lateral toca a nota; clique na régua muda a posição
- [x] Cursor de reprodução

### Channel Rack

- [x] Passos: ligar, desligar, pintar arrastando
- [x] Silenciar canal; selecionar canal; abrir no piano roll (♪ ou botão direito)
- [x] Solo (Ctrl+clique)
- [x] Knobs de volume e pan por canal; número do insert
- [x] Adicionar e excluir canais (no C++, o último canal não pode ser excluído)
- [x] Janela de ajustes do canal (nome, cor, parâmetros do instrumento)

### Instrumentos

- [x] Bumbo, caixa, chimbal, palma
- [x] Synth (osciladores, filtro, ADSR)
- [x] 808 disponível na tela
- [x] FM e Pluck
- [x] Sampler: importar áudio, arrastar arquivos para a janela

### Patterns e Playlist

- [x] Vários patterns: criar, clonar, renomear, trocar (F4, F2, + e -)
- [x] Playlist: inserir, mover, redimensionar e apagar clipes; silenciar pistas
- [x] Modo Pattern / Song (L)

### Mixer e efeitos

- [x] Master + inserts com volume e medidor
- [x] Pan, mute, nome do insert
- [x] EQ de 3 bandas na tela
- [x] 25 slots de plugin por insert: adicionar, ligar, reordenar, remover, ajustar
- [x] Efeitos: reverb, delay, filtro e distorção na tela
- [x] Efeitos: compressor, limiter, crusher, chorus, flanger, phaser, tremolo, auto-pan

### Transporte, projeto e interface

- [x] Tocar, parar, BPM, posição
- [x] Desfazer e refazer (Ctrl+Z, Ctrl+Y)
- [x] Salvar, abrir, exportar
- [x] Pausar
- [x] Volume, pitch e swing mestres
- [x] Tocar o teclado do computador como piano (Ctrl+T)
- [x] Gravar o que é tocado no teclado
- [x] Novo projeto (com confirmação)
- [x] Exportar a música inteira (no modo Song)
- [x] Arrastar um arquivo de projeto para a janela para abrir
- [x] Metrônomo (Ctrl+M)
- [x] Salvamento automático e aviso ao fechar sem salvar
- [x] Browser lateral (Alt+F8)
- [x] Menus no topo e janela de atalhos (F1)
- [x] Letras de atalho nos menus e janela "Gerenciar atalhos" (F1): procurar, trocar teclas, ver conflitos e guardar modelos
- [x] Barra de dicas
- [x] Abrir projetos `.zest` da versão web
