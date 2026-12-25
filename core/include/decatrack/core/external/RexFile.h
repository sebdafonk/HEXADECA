#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace decatrack::external
{
    // Lecture d'une boucle REX2 (.rx2) : audio et découpage. Lecture seule, sans exception.

    struct RexSlice
    {
        std::int64_t start = 0; // trame, depuis le début de la boucle
        bool muted = false;     // coupée dans le fichier : pas de trig
    };

    struct RexLoop
    {
        int channels = 0;    // 1 ou 2
        int sampleRate = 0;
        int bitDepth = 0;    // 16 ou 24
        double quarters = 0; // durée de la boucle en noires (mesures et temps du fichier)
        double fileTempo = 0; // tempo annoncé par le fichier (GLOB) ; 0 : aucun
        std::vector<std::int32_t> pcm; // entrelacé, la boucle seule (bornes du fichier)
        std::vector<RexSlice> slices;  // visibles, triées ; la première commence à 0, elles se suivent

        std::int64_t frames() const noexcept
        {
            return channels > 0 ? static_cast<std::int64_t> (pcm.size()) / channels : 0;
        }

        // Tempo d'après la durée. S'il contredit le tempo annoncé de plus du double (ou de moitié), celui du
        // fichier : des boucles réelles durent trois fois trop longtemps pour leurs mesures, mais leurs
        // slices se jouent au tempo annoncé. Un écart plus petit : la durée fait foi.
        double bpm() const noexcept
        {
            const double measured = frames() > 0 ? quarters * 60.0 * sampleRate / static_cast<double> (frames()) : 0.0;
            return fileTempo > 0.0 && (fileTempo > 2.0 * measured || measured > 2.0 * fileTempo) ? fileTempo : measured;
        }
    };

    // false : fichier non reconnu ou abîmé ; error dit pourquoi (texte affiché, en anglais).
    bool decodeRex (std::span<const std::uint8_t> bytes, RexLoop& out, std::string& error);
}
