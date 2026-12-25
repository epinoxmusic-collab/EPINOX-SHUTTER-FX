cmake_minimum_required(VERSION 3.22)

# macOS: binario universal. Parte Intel a partir do macOS 10.13 (Ableton Live 10.1+ em Macs antigos e via Rosetta);
# a parte Apple Silicon comeca no macOS 11 por definicao. Precisa vir antes de project().
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Arquiteturas do macOS" FORCE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "macOS minimo" FORCE)
endif()

project(EpinoxShutterFX VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8)
endif()

option(SHUTTER_BUILD_PLUGIN "Compila o plugin (baixa o JUCE)" ON)

# ---------------------------------------------------------------- nucleo DSP (sem JUCE) + testes
add_library(shutter_core INTERFACE)
target_include_directories(shutter_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

enable_testing()
add_executable(ShutterCoreTests tests/CoreTests.cpp)
target_include_directories(ShutterCoreTests PRIVATE tests)
target_link_libraries(ShutterCoreTests PRIVATE shutter_core)
if(MSVC)
  target_compile_options(ShutterCoreTests PRIVATE /W4)
else()
  target_compile_options(ShutterCoreTests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ShutterCoreTests COMMAND ShutterCoreTests)

if(NOT SHUTTER_BUILD_PLUGIN)
  return()
endif()

# ---------------------------------------------------------------- JUCE (versao fixa)
include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        8.0.12
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# Janela por software no Windows (Direct2D derruba o Ableton com driver de video antigo; ver CHANGELOG)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/EpinoxSoftwareRenderer.cmake)
epinox_force_software_renderer(${juce_SOURCE_DIR})

# ---------------------------------------------------------------- plugin
if(APPLE)
  set(SHUTTER_FORMATS VST3 AU)
else()
  set(SHUTTER_FORMATS VST3)
endif()

juce_add_plugin(EpinoxShutterFX
  COMPANY_NAME "EPINOX MUSIC"
  COMPANY_WEBSITE "https://epinoxmusic.com"
  BUNDLE_ID com.epinoxmusic.shutterfx
  PLUGIN_MANUFACTURER_CODE Epnx
  PLUGIN_CODE EsFx
  PRODUCT_NAME "EPINOX SHUTTER FX"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Dynamics
  AU_MAIN_TYPE kAudioUnitType_Effect
  FORMATS ${SHUTTER_FORMATS})

set(SHUTTER_PLUGIN_SOURCES
  plugin/PluginProcessor.cpp
  plugin/PluginEditor.cpp)
target_sources(EpinoxShutterFX PRIVATE ${SHUTTER_PLUGIN_SOURCES})
# Logo EPINOX (arco + letras, PNG com transparencia) embutida no plugin; o nome do plugin e desenhado embaixo
juce_add_binary_data(ShutterAssets SOURCES assets/epinox-logo.png)
target_include_directories(EpinoxShutterFX PRIVATE plugin)
target_compile_definitions(EpinoxShutterFX PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(EpinoxShutterFX
  PRIVATE shutter_core ShutterAssets juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------- validacao do plugin (processador + interface, host falso)
juce_add_console_app(ShutterPluginCheck PRODUCT_NAME "ShutterPluginCheck")
target_sources(ShutterPluginCheck PRIVATE plugin/PluginCheck.cpp)
target_include_directories(ShutterPluginCheck PRIVATE plugin)
target_compile_definitions(ShutterPluginCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ShutterPluginCheck PRIVATE EpinoxShutterFX shutter_core juce::juce_audio_utils juce::juce_recommended_config_flags)
