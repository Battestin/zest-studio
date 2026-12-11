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

**TUDO ACABOU.** Não há mais trabalho automático a fazer.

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
