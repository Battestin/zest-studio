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

## Sprint 3: design e usabilidade 🔨
- ✅ Busca de comandos (Ctrl+K) para achar qualquer função
- ✅ Ctrl+S salva direto; Salvar como com Ctrl+Shift+S
- ✅ Botões com relevo e realce, menus maiores e mais legíveis, knobs com arco de valor
- ⬜ Botões, menus, dicas e textos mais bonitos e claros, sem mudar a posição dos controles
- ⬜ Resolver críticas comuns a DAWs do mesmo estilo: desfazer com histórico, nomes e cores automáticos,
      achar comandos por busca, mensagens de erro claras, escala da interface em telas grandes

## Sprint 4: funções da lista (ver ROADMAP.md) ⬜
- ✅ Importar arquivos `.mid` (menu ADICIONAR ou arrastar)
- ✅ Tocar e gravar com teclado MIDI (conecta sozinho)
- ⬜ Clipes de automação
- ✅ Solo no mixer (Ctrl+clique na luz do insert), mantendo o bus dele
- ✅ Cortar clipes na Playlist (Shift+clique)
- ⬜ Fades, marcadores
- ✅ Piano roll: humanizar, acordes maior e menor, dedilhado e legato (menu EDITAR)
- ⬜ Escalas e arpejador

## Sprint 5: plugins ⬜
- ✅ 7 efeitos novos (Gate, Ping Pong, Ring Mod, Auto Wah, Saturator, EQ Paramétrico, Utility): 19 no total
- ⬜ Mais instrumentos embutidos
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

## Para quem retomar este trabalho
- Compilar: em `native/`, `cmake --build build/cmake -j12`; testes: `ctest --test-dir build/cmake`
- Autoteste do app: `"build/cmake/ZestStudio_artefacts/Release/Zest Studio" --selftest`
- Rodar testes antes de cada `git push`; o CI (`gh run list`) confirma o Windows
- Lançar versão: mudar VERSION em `native/CMakeLists.txt`, `git tag vX.Y.Z && git push origin vX.Y.Z`
