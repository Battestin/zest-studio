#!/bin/bash
# Confere os tipos do código da interface contra o JUCE, sem precisar das bibliotecas gráficas.
# Não substitui compilar de verdade: não liga o programa nem o executa.
set -e
cd "$(dirname "$0")/.."
FLAGS=(-std=c++17 -fsyntax-only -Wall -Wextra -Iinclude -isystem external/JUCE/modules -DNDEBUG=1
       -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_WEB_BROWSER=0 -DJUCE_USE_CURL=0
       -DJUCE_STANDALONE_APPLICATION=1 '-DJUCE_APPLICATION_NAME_STRING="Zest Studio"'
       '-DJUCE_APPLICATION_VERSION_STRING="0.1.0"')
for m in core events data_structures graphics gui_basics gui_extra audio_basics audio_devices audio_formats audio_processors audio_processors_headless audio_utils; do
  FLAGS+=("-DJUCE_MODULE_AVAILABLE_juce_$m=1")
done
for f in app/*.cpp; do echo "$f"; g++ "${FLAGS[@]}" "$f"; done
echo "sem erros de tipo"
