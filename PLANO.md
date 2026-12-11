# Plano de trabalho

Situação: ✅ feito · 🔨 fazendo · ⬜ falta. Cada sprint termina com um envio ao GitHub.

## Sprint 1: fechar o áudio e criar o repositório 🔨
- 🔨 Clipes de áudio na Playlist e gravação do microfone (pronto e testado; faltam 3 correções da revisão)
  - ⬜ Projeto com bloco de áudio sem sample deve abrir (descartar o bloco com aviso), em `Project.cpp` (load)
  - ⬜ `finishTake`: dentro do lock de áudio só desligar o `Recorder`; juntar o áudio fora do lock
  - ⬜ `openInput`: respeitar os canais de entrada que o usuário já escolheu
- ⬜ git, .gitignore, licença AGPL-3.0, README, repositório público `Battestin/zest-studio`

## Sprint 2: Windows, Linux e instaladores ⬜
- ⬜ GitHub Actions: compilar e testar no Windows e no Linux (JUCE 9.0.7 baixado no build, fora do repositório)
- ⬜ Instalador Windows (Inno Setup, runtime estático, Windows 10 e 11)
- ⬜ Linux: `.deb` e AppImage, compilados no Ubuntu 22.04 para rodar em mais distribuições
- ⬜ Release no GitHub com os instaladores

## Sprint 3: design e usabilidade ⬜
- ⬜ Botões, menus, dicas e textos mais bonitos e claros, sem mudar a posição dos controles
- ⬜ Resolver críticas comuns a DAWs do mesmo estilo: desfazer com histórico, nomes e cores automáticos,
      achar comandos por busca, mensagens de erro claras, escala da interface em telas grandes

## Sprint 4: funções da lista (ver ROADMAP.md) ⬜
- ⬜ Clipes de automação, entrada MIDI, importar `.mid`
- ⬜ Fades, cortar/dividir clipes, marcadores, solo no mixer
- ⬜ Editor de piano roll: humanizar, escalas, acordes, arpejador

## Sprint 5: plugins ⬜
- ⬜ Mais efeitos e instrumentos embutidos
- ⬜ Carregar plugins VST3 de terceiros

## Sprint 6: revisão final ⬜
- ⬜ Todos os testes, revisão de código, release final, relatório e perguntas para o dono

## Regras combinadas (2026-12-11)
- Repositório público; pode enviar durante o trabalho; pode baixar o que for de código aberto e fonte oficial.
- Não fazer perguntas até o fim. Guardar as dúvidas na seção abaixo.
- Dar tempo ao limite de uso (renova 03:30): parar antes de estourar e continuar depois.
- Marca própria: nada de nomes, logotipos ou arquivos de terceiros.

## Dúvidas para o final
(nenhuma ainda)
