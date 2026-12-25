# decatrack_render : rend un projet en WAV hors ligne (noyau seul, sans JUCE).
add_executable(decatrack_render
    render/main.cpp
    render/RenderOptions.cpp
    render/SampleRendering.cpp)

target_link_libraries(decatrack_render PRIVATE decatrack::core)

# decatrack_import : convertit un projet externe (import d'un Set) en fichier .dtpj, avec rapport.
add_executable(decatrack_import import/main.cpp)
target_link_libraries(decatrack_import PRIVATE decatrack::core)

if(MSVC)
    target_compile_options(decatrack_render PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(decatrack_import PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(decatrack_render PRIVATE -Wall -Wextra -Wpedantic)
endif()
