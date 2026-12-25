#pragma once

#include "../model/SampleSetup.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace decatrack::session
{
    // Fichier de réglages posé à côté d'un sample (« mon sample.wav » -> « mon sample.ot ») : tempo,
    // longueurs en mesures, mode de stretch et de boucle, gain, calage des déclenchements, trim, point de
    // boucle et jusqu'à 64 slices (positions en trames). Format de 832 octets, entiers gros-boutistes, relu
    // sur des fichiers existants (somme de contrôle comprise). Seuls ces champs sont lus et écrits.
    //
    // Valeurs relevées sur des fichiers réels : stretch 2 = normal, boucle 0 / 1, gain 48 = 0 dB (demi-dB),
    // calage 255 = immédiat. Non relevées (choisies d'après la logique du format) : stretch 3 = BEAT, boucle 2
    // = aller-retour, calage 254 = fin du pattern, 0..15 = nombre de pas de kTrigQuantSteps.

    inline constexpr std::size_t kSettingsFileBytes = 832;

    std::filesystem::path settingsPathFor (const std::filesystem::path& sampleFile);

    // Réglages d'un sample qui arrive dans un slot : ceux de son fichier .ot s'il existe et se lit, sinon
    // le tempo deviné (guessTempo). Réglages par défaut si le fichier audio est illisible. Lit le disque.
    model::SampleSetup initialSampleSetup (const std::string& utf8File);

    // numFrames : longueur du sample (trames) ; seconds : sa durée, pour les longueurs en mesures.
    std::vector<std::uint8_t> encodeSampleSettings (const model::SampleSetup& setup, std::int64_t numFrames, double seconds);

    // false : taille, en-tête ou somme de contrôle incorrects. Les positions en trames sont ramenées à des
    // fractions de numFrames ; les attributs et les slices sont remplacés, le reste de out ne change pas.
    bool decodeSampleSettings (std::span<const std::uint8_t> bytes, std::int64_t numFrames, model::SampleSetup& out);
}
