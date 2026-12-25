cmake_minimum_required(VERSION 3.22)

project(DecaTrack VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

if(DECATRACK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
