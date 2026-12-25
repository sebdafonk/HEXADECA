#pragma once

#include <decatrack/core/fx/FxSettings.h>
#include <decatrack/core/mod/TrackLfos.h>
#include <decatrack/core/voice/SampleVoice.h>

// Détail du moteur : range la valeur d'un paramètre de part dans des réglages en cours. Utilisé par
// les trigs Lock (p-locks) et par les scènes du crossfader. false : le paramètre ne change pas ces
// réglages (ou seulement au départ d'une note : Attack et Decay du filtre).
namespace decatrack::render::detail
{
    bool applyLiveParam (voice::LiveParams& live, model::ParamId id, float value) noexcept;    // Pitch, Volume, Pan
    bool applyFxParam (fx::TrackFxParams& params, model::ParamId id, float value) noexcept;    // filtre, EQ, effets
    bool applyLfoParam (mod::TrackLfoParams& params, model::ParamId id, float value) noexcept; // LFO et designer
}
