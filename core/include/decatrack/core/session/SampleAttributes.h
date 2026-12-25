#pragma once

#include "../model/SampleSetup.h"

#include <cstdint>
#include <string>

namespace decatrack::session
{
    // Attributs d'un sample liés entre eux (éditeur de sample, page ATTR) : tempo d'origine, longueur du
    // trim en mesures et longueur de la boucle en mesures. Une mesure = 4 noires. Modifier l'un recalcule
    // les autres ; le réglage prioritaire (TempoPriority) est celui qui reste fixe quand les repères du
    // trim ou de la boucle bougent. Sans tempo connu (bpm = 0), les longueurs valent 0.

    enum class TempoPriority
    {
        Tempo,      // le tempo d'origine reste, les longueurs changent
        TrimLength, // la longueur du trim reste, le tempo change
        LoopLength, // la longueur de la boucle reste, le tempo change
    };

    double sampleSeconds (std::int64_t numFrames, double sampleRate) noexcept;

    // Longueurs en mesures sur un sample de seconds secondes.
    float trimBars (const model::SampleSetup& setup, double seconds) noexcept;
    float loopBars (const model::SampleSetup& setup, double seconds) noexcept;

    // Règlent le tempo pour que le trim (ou la boucle) fasse bars mesures. bars <= 0 : sans effet.
    void setTrimBars (model::SampleSetup& setup, float bars, double seconds) noexcept;
    void setLoopBars (model::SampleSetup& setup, float bars, double seconds) noexcept;

    // Après un déplacement des repères (after), garde la longueur de before si c'est elle qui est prioritaire.
    void keepPriority (model::SampleSetup& after, const model::SampleSetup& before, TempoPriority priority, double seconds) noexcept;

    // Tempo deviné à l'ouverture d'un sample : un nombre du nom du fichier (40 à 300), sinon déduit de
    // la durée en supposant un nombre entier de mesures, entre 85 et 170 BPM. 0 : inconnu (moins d'une seconde).
    float guessTempo (std::int64_t numFrames, double sampleRate, const std::string& fileName) noexcept;
}
