# Vérification de l'Akai Fire sans appareil, et images de docs/akai-fire. Désactivé par défaut. À la racine :
#   cmake -S . -B build -DDECATRACK_BUILD_FIRE_CHECK=ON
#   cmake --build build --config Release --target decatrack_fire_check --parallel
#   <build>/tools/fire/.../decatrack_fire_check docs/akai-fire
add_executable(decatrack_fire_check FireCheck.cpp)

# L'outil fait tourner la boucle de messages lui-même.
target_compile_definitions(DecaTrack PUBLIC JUCE_MODAL_LOOPS_PERMITTED=1)

# L'exécutable reprend le code déjà compilé du plugin (éditeur et processor).
target_compile_definitions(decatrack_fire_check PRIVATE $<TARGET_PROPERTY:DecaTrack,COMPILE_DEFINITIONS>)
target_include_directories(decatrack_fire_check PRIVATE $<TARGET_PROPERTY:DecaTrack,INCLUDE_DIRECTORIES>)
target_link_libraries(decatrack_fire_check PRIVATE DecaTrack)

if(MSVC)
    target_compile_options(decatrack_fire_check PRIVATE /utf-8)
endif()
