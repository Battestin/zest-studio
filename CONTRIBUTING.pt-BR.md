# Contribuindo com o Zest Studio

[English](CONTRIBUTING.md) · [Português (Brasil)](CONTRIBUTING.pt-BR.md)

Obrigado por ajudar! O Zest Studio usa a licença [AGPL-3.0](LICENSE); ao contribuir, você concorda que seu trabalho seja publicado com a mesma licença.

## Relatar um erro

Abra uma issue com:

- o seu sistema (Windows ou Linux e a versão) e a versão do Zest Studio (o nome do arquivo que você instalou);
- o que você fez, o que esperava e o que aconteceu;
- o arquivo do projeto (`.zestproj`) ou o nome do plugin, se só acontece com um.

## Compilar e testar

Veja [Compilar a partir do código](README.pt-BR.md#compilar-a-partir-do-código). Antes de enviar uma mudança, confira que tudo compila e passa:

```bash
cmake --build native/build --config Release
ctest --test-dir native/build -C Release --output-on-failure
"native/build/ZestStudio_artefacts/Release/Zest Studio" --selftest
```

Feche outras cópias do app antes: o autoteste aciona a janela de verdade e depende do foco do teclado e do som.

## Regras do projeto

- **A thread de áudio nunca aloca, trava nem acessa o disco.** Um teste conta as alocações em `process()`; mantenha em zero.
- O código do motor (`native/include`, `native/src`) não depende do JUCE; o do app fica em `native/app`.
- Todo comportamento novo ganha teste: do motor em `native/tests/test_engine.cpp`, de edição e interface ao lado, e um passo no `--selftest` para o que depende de teclado ou menus.
- Mantenha o layout e os atalhos próximos do que quem usa estúdios de música espera, e mantenha o nome e o visual próprios do projeto: não adicione marcas, logotipos ou arquivos de outros produtos.
- Os textos da interface são escritos em português do Brasil no código e traduzidos para o inglês na hora de aparecer: coloque cada texto novo na tabela de `native/app/I18n.cpp` (português → inglês). Textos com acento precisam passar por `utf8("...")` ou `juce::String::fromUTF8`. O `ctest` falha (`idioma`) se um item de menu ficar sem tradução.
- Código de terceiros precisa de licença compatível com a AGPL-3.0; mencione no pull request.

## Pull requests

Mantenha cada pull request focado, descreva o que mudou e como testou, e diga o que não pôde testar (por exemplo, placa de som de verdade).
