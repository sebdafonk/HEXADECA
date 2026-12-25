#pragma once

// Rendu avec de vraies voix de sample (option --sample de decatrack_render).

#include "RenderOptions.h"

#include <cstddef>

#include <decatrack/core/mix/MixerMeters.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/render/OfflineRenderer.h>

namespace decatrack::tools
{
    // Charge les samples (sans --sample : le kit de démo synthétique), les donne aux pistes de la
    // part jouée et rend le pattern avec SamplerProcessor (séquenceur, voix, mixeur). midiEvents : messages MIDI émis. false (message sur stderr) si un sample est refusé ou le rendu impossible.
    bool renderSamples (const Options& options, model::Project& project,
                        const render::RenderSettings& settings, render::OfflineRenderer& renderer, int& notes,
                        std::size_t& midiEvents);

    // Affiche les crêtes des vu-mètres du mixeur (pistes qui ont sonné, puis le mix).
    void printPeaks (mix::MixerMeters& meters);
}
