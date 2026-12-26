> Diário interno de trabalho, em português. O roteiro público está em [ROADMAP.md](ROADMAP.md) (inglês) e [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md): ao atualizar um, atualize o outro.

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
- [x] Expressão: pitch bend, aftertouch, MPE, CC (pan por nota pronto)
- [x] Step sequencer: chance de tocar, repetição e ajuste fino do tempo por nota
- [x] Automação: blocos na Playlist, curvas, instrumentos e tempo
- [x] Moduladores: LFO em tempo real, seguidor de envelope, macros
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
- [x] Pistas: MIDI/instrumento/grupo/retorno (grade e zoom da playlist prontos)
- [x] Marcadores: arrastar; som do clique configurável
- [x] Performance: cenas salvas, clipes de áudio, controlador MIDI, grade e follow por pattern, probabilidades

### Bloco F: ecossistema
- [x] MIDI Clock e MTC; Ableton Link
- [x] CLAP (efeitos e instrumentos; sem a tela própria do plugin)
- [x] Sandbox de plugins (processo separado; opção em OPÇÕES, desligada de fábrica)
- [x] ASIO (Windows); compensação de latência medida

### Onde parei (para retomar)
- ROADMAP: 42 de 43 feitos (11/12, ~17:10 UTC). Só falta o sandbox de plugins (e a tela própria dos CLAP).
- Versão 0.6.0 em preparo: esperar o CI (`gh run list`) passar no commit "Versão 0.6.0" nos dois sistemas,
  principalmente Windows (primeira vez com ASIO, Link e CLAP); aí `git tag v0.6.0 && git push origin v0.6.0` e
  conferir `gh release view v0.6.0 --json assets`.
- Baixado nesta rodada, dentro de native/external: Ableton Link 4.1.1 (GPL-2.0+) e cabeçalhos CLAP 1.2.7 (MIT).
- Depois: relatório final em português, sem pergunta de permissão no fim, dizendo o que não foi testado
  (aparelhos MIDI, ASIO, medição de atraso numa placa real, CLAP de terceiros, som no Windows).
- Sandbox é um trabalho grande de arquitetura: não começar pela metade; reportar como o item que falta.
- Quando a release estiver conferida: apagar o agendamento com CronDelete (job 5ffb1176).

### Sandbox (começado em 11/12 ~16:55 UTC, a pedido do agendamento)
Desenho: app/Sandbox.hpp com `sandbox::Instance : juce::AudioPluginInstance` (mesmo truque do app/Clap.hpp, assim
mixer, estado salvo e janela funcionam sem mudar). O filho é o próprio executável com `--plugin-host <arquivo>`;
conversa por juce::MemoryMappedFile (atômicos de pedido/resposta; áudio, MIDI, estado, "mostrar janela").
Pai espera a resposta com prazo; filho morto = som passa direto, app continua. Opção no menu OPÇÕES
("Isolar plugins", desligada por padrão, usa mais processador), usada em PluginLibrary::open (app/Vst.cpp).
Teste em tests/test_vst.cpp: efeito de teste isolado processa, salva estado, e matar o filho não derruba nada.
Release v0.6.0 NÃO inclui isto: marcar a tag no commit "Versão 0.6.0" (8f71530) quando o CI dele passar.

ROADMAP 43/43 (11/12 ~18:00 UTC): ícone novo e tela dos CLAP feitos; versão 0.7.0 em preparo (tag só depois do CI verde).
Sandbox PRONTO (11/12 ~17:05 UTC). Limites conhecidos: salvar o projeto tocando dá uma falha curta no áudio do
plugin isolado; usa mais processador; controles do plugin isolado não aparecem no app (só a janela dele).
Falta: CI verde -> tag v0.6.0 no commit 8f71530 -> conferir 4 arquivos -> CronDelete 5ffb1176 -> relatório final.
