# Contributing to Zest Studio

[English](CONTRIBUTING.md) · [Português (Brasil)](CONTRIBUTING.pt-BR.md)

Thanks for helping! Zest Studio is licensed under [AGPL-3.0](LICENSE), and by contributing you agree your work is released under the same license.

## Reporting a bug

Open an issue with:

- your system (Windows or Linux and its version) and the Zest Studio version (the name of the file you installed);
- what you did, what you expected and what happened;
- the project file (`.zestproj`) or a plugin name if it only happens with one.

## Building and testing

See [Build from source](README.md#build-from-source). Before sending a change, make sure everything builds and passes:

```bash
cmake --build native/build --config Release
ctest --test-dir native/build -C Release --output-on-failure
"native/build/ZestStudio_artefacts/Release/Zest Studio" --selftest
```

Close other copies of the app first: the self-test drives the real window and depends on keyboard focus and audio.

## Guidelines

- **The audio thread never allocates, locks or touches the disk.** A test counts allocations in `process()`; keep it at zero.
- Engine code (`native/include`, `native/src`) must not depend on JUCE; app code lives in `native/app`.
- Add a test for new behavior: engine tests in `native/tests/test_engine.cpp`, editing and UI tests next to them, and a step in `--selftest` for anything that depends on keyboard or menus.
- Keep the layout and shortcuts close to what DAW users expect, and keep the project's own name and visuals: do not add trademarks, logos or assets from other products.
- User-facing text is written in Brazilian Portuguese in the code and translated to English at display time: add every new string to the table in `native/app/I18n.cpp` (Portuguese → English). Strings with accents must go through `utf8("...")` or `juce::String::fromUTF8`. `ctest` fails (`idioma`) if a menu item is left untranslated.
- Third-party code needs a license compatible with AGPL-3.0; mention it in the pull request.

## Pull requests

Keep each pull request focused, describe what changed and how you tested it, and note anything you could not test (for example real audio hardware).
