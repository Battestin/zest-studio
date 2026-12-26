# Compila em Linux e Windows:
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#   ctest --test-dir build -C Release
cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)
project(ZestStudio VERSION 0.10.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# o executável não depende de runtimes que o usuário precisaria instalar antes
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(UNIX AND NOT APPLE)
  add_link_options(-static-libstdc++ -static-libgcc)
endif()

add_library(zest_core STATIC src/engine.cpp src/mixer.cpp src/effects.cpp src/resample.cpp src/routing.cpp src/demo.cpp)
target_include_directories(zest_core PUBLIC include)
if(MSVC)
  target_compile_options(zest_core PUBLIC /utf-8 PRIVATE /W4)
else()
  target_compile_options(zest_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(zest_render tools/render.cpp)
target_link_libraries(zest_render PRIVATE zest_core)

add_executable(zest_tests tests/test_engine.cpp)
target_link_libraries(zest_tests PRIVATE zest_core)
# Os testes criam vários motores (centenas de KB cada) na pilha, que no Windows só tem 1 MB.
function(zest_big_stack target)
  if(MSVC)
    target_link_options(${target} PRIVATE /STACK:16777216)
  elseif(WIN32)
    target_link_options(${target} PRIVATE -Wl,--stack,16777216)
  endif()
endfunction()
zest_big_stack(zest_tests)
zest_big_stack(zest_render)

enable_testing()
add_test(NAME engine COMMAND zest_tests)

# ---- App com interface (JUCE) ----
option(ZEST_BUILD_APP "Compilar o app com interface (precisa do JUCE em external/JUCE)" ON)
if(ZEST_BUILD_APP AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE/CMakeLists.txt")
  add_subdirectory(external/JUCE EXCLUDE_FROM_ALL)

  juce_add_gui_app(ZestStudio
    PRODUCT_NAME "Zest Studio"
    COMPANY_NAME "Zest Studio"
    BUNDLE_ID "com.zeststudio.app"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/../packaging/icon.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

  target_sources(ZestStudio PRIVATE app/Main.cpp app/MainComponent.cpp app/Song.cpp app/Sound.cpp app/Devices.cpp app/SettingsPages.cpp app/Takes.cpp app/MixerWindow.cpp app/Channels.cpp app/ChannelMenu.cpp app/EffectTools.cpp app/Toolbar.cpp app/Menus.cpp app/Links.cpp app/Browsing.cpp
    app/PatternTools.cpp app/FileTools.cpp app/Recording.cpp app/Performing.cpp app/Windows.cpp app/ChannelRack.cpp app/PianoRoll.cpp app/PianoPaint.cpp app/PianoMouse.cpp
    app/PianoMenu.cpp app/ToolWindow.cpp app/ToolWindows.cpp app/RiffWindow.cpp app/ChordWindow.cpp app/NoteWindow.cpp app/ScriptWindows.cpp app/NoteTools.cpp app/Scores.cpp app/MidiSong.cpp app/Harmony.cpp app/Progression.cpp app/Shelf.cpp app/Browser.cpp app/BrowserPaint.cpp app/BrowserMenu.cpp app/Playlist.cpp app/PlaylistPaint.cpp app/PlaylistMouse.cpp app/PlaylistMenu.cpp app/ClipMenu.cpp app/ClipWindows.cpp app/ClipPicker.cpp
    app/ChannelWindow.cpp app/SamplePage.cpp app/EnvelopePage.cpp app/MiscPage.cpp app/InstrumentPage.cpp app/Mixer.cpp app/MixerPaint.cpp app/MixerMouse.cpp app/MixerMenu.cpp app/MixerInspector.cpp app/Editing.cpp app/Arrange.cpp app/Live.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp
    app/MixerSync.cpp app/Export.cpp app/Vst.cpp app/LinkSync.cpp app/I18n.cpp app/MenuKeys.cpp app/Keys.cpp app/ShortcutWindow.cpp app/MidiWindow.cpp app/Piano.cpp)
  # as gravações do piano vão dentro do executável
  file(GLOB ZEST_PIANO CONFIGURE_DEPENDS assets/piano/*.ogg)
  juce_add_binary_data(zest_piano HEADER_NAME PianoData.h NAMESPACE PianoData SOURCES ${ZEST_PIANO})
  set_target_properties(zest_piano PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
  target_link_libraries(ZestStudio PRIVATE zest_piano)
  # as letras também, para a tela ser a mesma em qualquer sistema
  file(GLOB ZEST_FONTS CONFIGURE_DEPENDS assets/fonts/*.ttf)
  juce_add_binary_data(zest_fonts HEADER_NAME FontData.h NAMESPACE FontData SOURCES ${ZEST_FONTS})
  set_target_properties(zest_fonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
  target_link_libraries(ZestStudio PRIVATE zest_fonts)

  # Ableton Link (GPL-2.0 ou posterior), baixado em external/link; sem ele o app compila sem a função
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/link/AbletonLinkConfig.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/external/link/AbletonLinkConfig.cmake")
    target_link_libraries(ZestStudio PRIVATE Ableton::Link)
    target_compile_definitions(ZestStudio PRIVATE ZEST_LINK=1)
  endif()

  # ASIO no Windows: os cabeçalhos vêm com o JUCE, sob GPL-3.0 (compatível com a nossa licença)
  if(WIN32)
    target_compile_definitions(ZestStudio PRIVATE JUCE_ASIO=1)
  endif()

  target_compile_definitions(ZestStudio PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ZestStudio,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ZestStudio,JUCE_VERSION>")

  target_link_libraries(ZestStudio
    PRIVATE zest_core juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  # teste de exportação e de salvar/abrir (sem interface)
  juce_add_console_app(zest_export_test)
  zest_big_stack(zest_export_test)
  target_sources(zest_export_test PRIVATE tests/test_export.cpp app/MidiSong.cpp app/Editing.cpp app/Arrange.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp app/MixerSync.cpp app/Export.cpp)
  target_compile_definitions(zest_export_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(zest_export_test
    PRIVATE zest_core juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags)
  add_test(NAME export COMMAND zest_export_test export-files)

  juce_add_console_app(zest_editing_test)
  zest_big_stack(zest_editing_test)
  target_sources(zest_editing_test PRIVATE tests/test_editing.cpp tests/test_notetools.cpp tests/test_arrange.cpp tests/test_live.cpp tests/test_mixermodel.cpp tests/test_capture.cpp tests/test_progression.cpp app/NoteTools.cpp app/Scores.cpp app/MidiSong.cpp app/Harmony.cpp app/Progression.cpp app/Harmony.cpp app/Editing.cpp app/Arrange.cpp app/Live.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp app/MixerSync.cpp)
  target_compile_definitions(zest_editing_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(zest_editing_test
    PRIVATE zest_core juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
  add_test(NAME editing COMMAND zest_editing_test)

  # cliques simulados na interface (precisa de um ambiente gráfico)
  juce_add_console_app(zest_ui_test)
  zest_big_stack(zest_ui_test)
  target_sources(zest_ui_test PRIVATE tests/test_ui.cpp tests/test_look.cpp tests/test_mixer.cpp tests/test_browser.cpp tests/test_playlist.cpp tests/test_pianoroll.cpp tests/test_toolwindows.cpp app/ChannelWindow.cpp app/SamplePage.cpp app/EnvelopePage.cpp app/MiscPage.cpp app/InstrumentPage.cpp app/ChannelRack.cpp app/NoteTools.cpp app/PianoRoll.cpp app/PianoPaint.cpp app/PianoMouse.cpp app/PianoMenu.cpp app/ToolWindow.cpp app/ToolWindows.cpp app/RiffWindow.cpp app/ChordWindow.cpp app/NoteWindow.cpp app/ScriptWindows.cpp
    app/Scores.cpp app/MidiSong.cpp app/Harmony.cpp app/Progression.cpp app/Shelf.cpp app/Browser.cpp app/BrowserPaint.cpp app/BrowserMenu.cpp app/Playlist.cpp app/PlaylistPaint.cpp app/PlaylistMouse.cpp app/PlaylistMenu.cpp app/ClipMenu.cpp app/ClipWindows.cpp app/ClipPicker.cpp app/Mixer.cpp app/MixerPaint.cpp app/MixerMouse.cpp app/MixerMenu.cpp app/MixerInspector.cpp app/Editing.cpp app/Arrange.cpp app/Live.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp app/MixerSync.cpp app/Export.cpp app/I18n.cpp app/MenuKeys.cpp app/Keys.cpp app/ShortcutWindow.cpp app/MidiWindow.cpp)
  target_compile_definitions(zest_ui_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(zest_ui_test
    PRIVATE zest_core zest_fonts juce::juce_audio_formats juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags)
  add_test(NAME ui COMMAND zest_ui_test)

  # plugins CLAP (MIT), com os cabeçalhos em external/clap
  set(ZEST_CLAP_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/external/clap/include")
  if(EXISTS "${ZEST_CLAP_INCLUDE}/clap/clap.h")
    target_include_directories(ZestStudio PRIVATE "${ZEST_CLAP_INCLUDE}")
    target_compile_definitions(ZestStudio PRIVATE ZEST_CLAP=1)
  endif()

  # um VST3 mínimo e um programa que o carrega
  juce_add_plugin(ZestTestGain
    PRODUCT_NAME "Zest Test Gain"
    COMPANY_NAME "Zest Studio"
    PLUGIN_MANUFACTURER_CODE Zest
    PLUGIN_CODE Zgn1
    BUNDLE_ID "com.zeststudio.testgain"
    FORMATS VST3)
  target_sources(ZestTestGain PRIVATE tests/test_plugin.cpp)
  target_compile_definitions(ZestTestGain PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(ZestTestGain PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

  juce_add_plugin(ZestTestTone
    PRODUCT_NAME "Zest Test Tone"
    COMPANY_NAME "Zest Studio"
    PLUGIN_MANUFACTURER_CODE Zest
    PLUGIN_CODE Ztn1
    BUNDLE_ID "com.zeststudio.testtone"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth
    FORMATS VST3)
  target_sources(ZestTestTone PRIVATE tests/test_synth.cpp)
  target_compile_definitions(ZestTestTone PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(ZestTestTone PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

  juce_add_console_app(zest_vst_test)
  zest_big_stack(zest_vst_test)
  target_sources(zest_vst_test PRIVATE tests/test_vst.cpp app/Vst.cpp app/Editing.cpp app/Arrange.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp app/MixerSync.cpp app/Export.cpp)
  target_compile_definitions(zest_vst_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(zest_vst_test
    PRIVATE zest_core juce::juce_audio_formats juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
  add_dependencies(zest_vst_test ZestTestGain_VST3 ZestTestTone_VST3)
  add_test(NAME vst3 COMMAND zest_vst_test "${CMAKE_CURRENT_BINARY_DIR}/ZestTestGain_artefacts/$<CONFIG>/VST3"
                                          "${CMAKE_CURRENT_BINARY_DIR}/ZestTestTone_artefacts/$<CONFIG>/VST3")

  # confere efeitos VST3 de outras empresas; roda à mão, com a pasta deles
  juce_add_console_app(zest_vst_externo)
  target_sources(zest_vst_externo PRIVATE tests/test_vst_externo.cpp app/Vst.cpp app/Editing.cpp app/Arrange.cpp app/Project.cpp app/MixerModel.cpp app/MixerTools.cpp app/MixerSync.cpp)
  target_compile_definitions(zest_vst_externo PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(zest_vst_externo
    PRIVATE zest_core juce::juce_audio_formats juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
  # um CLAP mínimo para o teste dos plugins
  if(EXISTS "${ZEST_CLAP_INCLUDE}/clap/clap.h")
    add_library(ZestTestClap MODULE tests/clap_plugin.cpp)
    target_include_directories(ZestTestClap PRIVATE "${ZEST_CLAP_INCLUDE}")
    set_target_properties(ZestTestClap PROPERTIES PREFIX "" SUFFIX ".clap" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/clap-teste")
    foreach(alvo zest_vst_test zest_vst_externo)
      target_include_directories(${alvo} PRIVATE "${ZEST_CLAP_INCLUDE}")
      target_compile_definitions(${alvo} PRIVATE ZEST_CLAP=1)
    endforeach()
    target_compile_definitions(zest_vst_test PRIVATE "ZEST_CLAP_DIR=\"${CMAKE_CURRENT_BINARY_DIR}/clap-teste\"")
    add_dependencies(zest_vst_test ZestTestClap)
    # o app de verdade como hospedeiro de um plugin isolado
    add_dependencies(ZestStudio ZestTestClap)
    add_test(NAME isolado COMMAND ZestStudio --test-isolado "${CMAKE_CURRENT_BINARY_DIR}/clap-teste")
    add_test(NAME piano COMMAND ZestStudio --test-piano)
    add_test(NAME idioma COMMAND ZestStudio --test-idioma)
    set_tests_properties(idioma PROPERTIES ENVIRONMENT "ZEST_LANG=en" TIMEOUT 60)
    set_tests_properties(isolado PROPERTIES TIMEOUT 60)
    # o app inteiro, com cliques e teclas, numa placa de som de mentira
    add_test(NAME selftest COMMAND ZestStudio --selftest)
    set_tests_properties(selftest PROPERTIES ENVIRONMENT "ZEST_SILENT_AUDIO=1;ZEST_LANG=pt" TIMEOUT 600)
  endif()
endif()
