cmake_minimum_required(VERSION 3.22)

# macOS, à fixer avant project() (ignoré ailleurs) : binaire universel Apple Silicon et Intel.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version de macOS minimale")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures macOS")

project(DecaTrack VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Calculs déterministes : clang fusionne a*b+c en FMA par défaut (Apple Silicon), MSVC x64 non.
# Sans ce réglage, les empreintes [reference] différeraient d'une machine à l'autre.
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()

option(DECATRACK_BUILD_TESTS "Construire les tests unitaires (Catch2)" ON)
option(DECATRACK_BUILD_TOOLS "Construire les outils en ligne de commande (decatrack_render)" ON)

# Le noyau (DSP + séquenceur) ne dépend pas de JUCE : il est construit en premier.
add_subdirectory(core)

# Outils hors ligne (noyau seul, sans JUCE) : banc de rendu WAV.
if(DECATRACK_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

# JUCE en sous-module (libs/JUCE, version figée par le commit du sous-module).
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE est absent : lancer `git submodule update --init --recursive`.")
endif()
add_subdirectory(libs/JUCE)

add_subdirectory(plugin)

option(DECATRACK_BUILD_MANUAL_SHOTS "Outil de captures d'écran du manuel" OFF)
if(DECATRACK_BUILD_MANUAL_SHOTS)
    add_subdirectory(tools/manuel)
endif()

option(DECATRACK_BUILD_FIRE_CHECK "Vérification de l'Akai Fire sans appareil" OFF)
if(DECATRACK_BUILD_FIRE_CHECK)
    add_subdirectory(tools/fire)
endif()

if(DECATRACK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
