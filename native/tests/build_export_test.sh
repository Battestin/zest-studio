#!/bin/sh
# Compila e roda o teste de exportação sem CMake e sem bibliotecas gráficas (Linux).
set -e
cd "$(dirname "$0")/.."
J=external/JUCE/modules
OUT=build/export
mkdir -p $OUT
FLAGS="-std=c++17 -O2 -pthread -Iinclude -isystem $J -DNDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0
 -DJUCE_MODULE_AVAILABLE_juce_core=1 -DJUCE_MODULE_AVAILABLE_juce_audio_basics=1
 -DJUCE_MODULE_AVAILABLE_juce_audio_formats=1"
for f in $J/juce_core/juce_core.cpp $J/juce_core/juce_core_CompilationTime.cpp \
         $J/juce_audio_basics/juce_audio_basics.cpp $J/juce_audio_formats/juce_audio_formats.cpp; do
  o=$OUT/$(basename $f .cpp).o
  [ -f $o ] || g++ $FLAGS -w -c $f -o $o
done
# codecs (FLAC, Ogg Vorbis, Opus) vêm como arquivos C
for f in $J/juce_core/*.c $J/juce_audio_formats/*.c; do
  o=$OUT/$(basename $f .c).o
  [ -f $o ] || gcc -O2 -w -isystem $J -DNDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -c $f -o $o
done
g++ $FLAGS -Wall -Wextra tests/test_export.cpp app/Editing.cpp app/Project.cpp app/MixerSync.cpp app/Export.cpp \
  src/engine.cpp src/effects.cpp src/routing.cpp src/demo.cpp $OUT/*.o -ldl -lrt -o $OUT/zest_export_test
$OUT/zest_export_test $OUT/files
