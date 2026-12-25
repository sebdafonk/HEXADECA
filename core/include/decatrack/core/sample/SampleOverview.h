#pragma once

#include "../render/AudioBuffer.h"

#include <filesystem>
#include <vector>

namespace decatrack::sample
{
    // Nombre de colonnes de l'aperçu d'un sample (forme d'onde de l'écran).
    inline constexpr int kOverviewColumns = 256;

    // Aperçu de forme d'onde : pour chaque colonne, la crête absolue (0..1, bornée à 1) de tous les
    // canaux sur sa tranche de trames. Les tranches couvrent le sample entier, sans trou ni
    // recouvrement. Vide si le son est vide ou columns <= 0. Hors thread audio (alloue).
    std::vector<float> computeOverview (const render::MultiChannelBuffer& audio, int columns = kOverviewColumns);

    // Même aperçu d'un fichier lu par morceaux (sample Static, qui n'est pas en RAM). Vide si le
    // fichier est illisible. Hors thread audio (lit tout le fichier).
    std::vector<float> computeFileOverview (const std::filesystem::path& file, int columns = kOverviewColumns);

    // Même chose sur les trames [first, end) seulement (zoom de l'éditeur de slices) ; bornes
    // ramenées dans le sample, zone vide : rien.
    // channel >= 0 : un seul canal (vue gauche ou droite) ; -1 : tous.
    std::vector<float> computeOverviewRange (const render::MultiChannelBuffer& audio, std::int64_t first,
                                             std::int64_t end, int columns, int channel = -1);
}
