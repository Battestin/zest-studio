# Plano de trabalho

Situação: ✅ feito · 🔨 fazendo · ⬜ falta. Cada sprint termina com um envio ao GitHub.

## Sprint 1: fechar o áudio e criar o repositório ✅
- ✅ Clipes de áudio na Playlist e gravação do microfone, com as 3 correções da revisão
- ✅ Repositório público https://github.com/Battestin/zest-studio

## Sprint 2: Windows, Linux e instaladores ✅
- ✅ GitHub Actions compila e testa no Windows e no Linux a cada envio
- ✅ Instalador Windows (o CI instala e abre o app) e versão portátil
- ✅ `.deb` e AppImage, compilados no Ubuntu 22.04
- ✅ Versão v0.1.0 enviada (a release é criada pela tag; conferir com `gh release view v0.1.0`)

## Sprint 3: design e usabilidade ✅
- ✅ Busca de comandos (Ctrl+K) para achar qualquer função
- ✅ Ctrl+S salva direto; Salvar como com Ctrl+Shift+S
- ✅ Botões com relevo e realce, menus maiores e mais legíveis, knobs com arco de valor
- ✅ Botões, menus e knobs redesenhados; descrição de cada instrumento e efeito ao passar o mouse
- ✅ Tamanho da interface ajustável (menu OPÇÕES)
- ✅ Críticas comuns: desfazer em 100 níveis, Ctrl+S direto, busca de comandos, interface ampliável, mensagens claras

## Sprint 4: funções da lista (ver ROADMAP.md) ✅
- ✅ Importar arquivos `.mid` (menu ADICIONAR ou arrastar)
- ✅ Tocar e gravar com teclado MIDI (conecta sozinho)
- ✅ Automação de volume, pan e controles dos efeitos (menu VER → Automação)
- ✅ Solo no mixer (Ctrl+clique na luz do insert), mantendo o bus dele
- ✅ Cortar clipes na Playlist (Shift+clique)
- ✅ Fades nos blocos de áudio (arraste as bolinhas) e marcadores na régua (botão direito)
- ✅ Piano roll: humanizar, acordes maior e menor, dedilhado e legato (menu EDITAR)
- ✅ Arpejador (menu EDITAR)
- ✅ Escalas: destacar no piano roll e ajustar as notas (menu EDITAR)

## Sprint 5: plugins ✅
- ✅ 7 efeitos novos (Gate, Ping Pong, Ring Mod, Auto Wah, Saturator, EQ Paramétrico, Utility): 19 no total
- ✅ Mais instrumentos embutidos: tom, aro, cowbell, prato, órgão
- ✅ Carregar efeitos VST3 de outras empresas (mixer → Adicionar plugin → Procurar plugins VST3)

## Sprint 6: revisão final ✅
- ✅ Testes, checagem de memória (ASan/UBSan) e release v0.3.1 com os 4 arquivos

(A primeira rodada terminou; o trabalho atual está na "Terceira rodada", no fim.)

## Regras combinadas (2026-12-11)
- Repositório público; pode enviar durante o trabalho; pode baixar o que for de código aberto e fonte oficial.
- Não fazer perguntas até o fim. Guardar as dúvidas na seção abaixo.
- Dar tempo ao limite de uso (renova 03:30): parar antes de estourar e continuar depois.
- Marca própria: nada de nomes, logotipos ou arquivos de terceiros.

## Dúvidas para o final
- Alguém precisa ouvir o app num Windows de verdade

## Segunda rodada (11/12, de dia)
- ✅ VST3 de outra empresa testado no Linux (Dragonfly Reverb, 4 efeitos, com a janela deles): `native/tests/test_vst_externo.cpp`
- ✅ Instrumentos VST3 (testados só com o nosso, `native/tests/test_synth.cpp`)
- ✅ Editor de áudio, com time-stretch e pitch-shift próprios
- ✅ Modo performance (disparo quantizado e follow actions)
- ✅ Ondas (LFO) na automação; acorde e arpejador por canal; botões do controlador MIDI
- ✅ ASan/UBSan: só avisos dentro dos codecs do JUCE
- ✅ Versão 0.4.0 marcada (conferir o release com `gh release view v0.4.0`)
- ✅ Depois da 0.4.0 (ainda sem release): silenciar blocos, marcadores, tercinas, inverter e espelhar, analisador de som

## Falta
- Alguém ouvir o app num Windows de verdade
- Da lista: warping, comping de takes e sincronismo externo não foram começados; ver ROADMAP.md

## Terceira rodada (11/12, tarde): completar TODOS os itens do ROADMAP

Pedido: completar os 42 itens que não estão ✅. Respostas dadas pela pessoa para esta rodada:
- Liberado: baixar bibliotecas de código aberto de fontes oficiais; publicar no GitHub (push e releases);
  baixar e rodar plugins grátis de código aberto (dentro de native/build/third-party); retomar sozinho.
- No PC: tocar som, usar o microfone (apagar a gravação depois; o microfone às vezes não está ligado,
  porque é usado em outro PC: teste não pode falhar por isso), instalar programas (juntar num comando
  só para a pessoa rodar). jack-dev e ffmpeg já estão instalados.
- Licença: continua código aberto (AGPL). Ordem: eu decido.

Regras de trabalho: testar cada bloco (ctest + --selftest), commit + push por bloco, atualizar a linha
do ROADMAP.md com o que de fato funciona (✅ só se a coluna "Falta" ficou vazia), release ao fim de cada bloco grande.
Compilar TUDO antes de cada commit.

### Bloco A: áudio
- [x] Clipes: ganho por clipe, consolidar; fades com curvas e crossfade automático
- [x] Editor de sample: zoom, pontos de loop, fatiar
- [x] Time-stretch: preservar formantes (seguir o BPM pronto)
- [x] Warping: arrastar marcadores à mão (alinhamento automático pronto)
- [x] Comping de takes
- [x] Sampler: multisample (ADSR, filtro, loop e interpolação cúbica prontos)

### Bloco B: composição
- [x] Ferramentas: cola, laço | Ritmo: sensibilidade, flam | Detector de acordes e escala
- [ ] Expressão: pitch bend, aftertouch, MPE, CC (pan por nota pronto)
- [x] Step sequencer: probabilidade, ratchet, micro-timing
- [ ] Automação: blocos na Playlist, curvas, instrumentos e tempo
- [ ] Moduladores: LFO em tempo real, seguidor de envelope, macros
- [x] MIDI learn em qualquer knob, com faixa (efeitos MIDI prontos)

### Bloco C: mixer, medidores, efeitos
- [x] Canais: inverter fase, armar, monitorar; buses; stems seguindo buses
- [x] PDC no sidechain; stems com sidechain (gate com sidechain pronto)
- [x] LUFS, analisar um insert escolhido
- [x] Dinâmica: FET/óptico, maximizer, de-esser, multibanda, transient shaper
- [x] Espectro no EQ (EQ gráfico e dinâmico prontos)
- [x] Convolução com IR (tape, vibrato, amp, afinador, fase e gerador prontos)

### Bloco D: instrumentos e biblioteca
- [x] Synth: wavetable, ruído, filtros, matriz, uníssono; aditivo e granular
- [x] Browser: tags, favoritos, pré-escuta no BPM
- [x] Projeto: exportar pacote zip

### Bloco E: arranjo, transporte, performance
- [x] Punch-in/out, ouvir a entrada
- [x] Compasso mudando no meio da música; aceleração gradual de tempo
- [ ] Pistas: MIDI/instrumento/grupo/retorno (grade e zoom da playlist prontos)
- [x] Marcadores: arrastar; som do clique configurável
- [x] Performance: cenas salvas, clipes de áudio, controlador MIDI, grade e follow por pattern, probabilidades

### Bloco F: ecossistema
- [ ] MIDI Clock e MTC; Ableton Link
- [ ] CLAP; sandbox de plugins
- [ ] ASIO (Windows); compensação de latência medida

### Onde parei (para retomar)
- ROADMAP: 36 de 43 feitos. Abertos (sem [x]): expressão (pitch bend, aftertouch, MPE, CC ao vivo; hoje o teclado MIDI
  só manda note-on em `MainComponent::handleIncomingMidiMessage`, e `preview` usa nota de duração fixa), blocos/curvas de
  automação, moduladores em tempo real, pistas (tipos MIDI/instrumento/grupo/retorno), MIDI Clock/MTC/Link, CLAP e
  sandbox, ASIO e latência medida.
- v0.5.0 marcada em 11/12 (~15:40 UTC, run 48819815153): Linux passou; CONFERIR Windows e `gh release view v0.5.0`.
  Depois dela já há commits novos (punch, performance, mixer, EQ, tempo/compasso): lançar v0.6.0 ao fim.
- CONFERIR no CI do Windows os commits posteriores à v0.5.0.
- Antes de baixar ASIO, Ableton Link ou CLAP: conferir a licença na fonte oficial (só código aberto compatível com AGPL).
- Cada commit: compilar tudo, `ctest`, `--selftest` (não encadear com `&&` depois de um grep FALHA: ele sai com 1),
  atualizar ROADMAP.md e este arquivo. Ao final: README e relatório em português, sem pergunta de permissão no fim.
- Quando não houver item aberto: apagar o agendamento com CronDelete (job 5ffb1176).
