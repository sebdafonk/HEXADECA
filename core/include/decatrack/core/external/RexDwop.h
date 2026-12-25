#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace decatrack::external
{
    // Décompression de l'audio d'un fichier REX2 (bloc SDAT, codage « DWOP » : prédiction adaptative et
    // codes de longueur variable, sans perte). Voir RexDwop.cpp pour l'origine du code.
    //
    // channels : 1 ou 2 ; bitDepth : 16 ou 24. out reçoit frames * channels valeurs entrelacées.
    // false : données trop courtes ou incohérentes.
    bool decodeDwop (std::span<const std::uint8_t> data, int channels, int bitDepth, std::size_t frames,
                     std::vector<std::int32_t>& out);
}
