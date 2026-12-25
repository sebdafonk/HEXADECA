# Captures d'écran du manuel (Windows). Désactivé par défaut. À la racine du projet :
#   cmake --preset vs2022 -DDECATRACK_BUILD_MANUAL_SHOTS=ON
#   cmake --build --preset release --target decatrack_captures --parallel
#   build/tools/manuel/Release/decatrack_captures.exe docs/manuel/images
#   python tools/manuel/html.py
add_executable(decatrack_captures captures.cpp)

# L'exécutable reprend le code déjà compilé du plugin (éditeur et processor).
target_compile_definitions(decatrack_captures PRIVATE $<TARGET_PROPERTY:DecaTrack,COMPILE_DEFINITIONS>)
target_include_directories(decatrack_captures PRIVATE $<TARGET_PROPERTY:DecaTrack,INCLUDE_DIRECTORIES>)
target_link_libraries(decatrack_captures PRIVATE DecaTrack)

if(MSVC)
    target_compile_options(decatrack_captures PRIVATE /utf-8)
endif()
