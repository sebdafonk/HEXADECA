#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <vector>

// Lecture des fichiers d'un projet de sampler matériel externe (import d'un Set). Format établi
// sur les fichiers de l'utilisateur : voir docs/etudes/import-set-externe.md. Lecture seule, hors
// thread audio.
namespace decatrack::external
{
    // Tailles du format lu (et non celles de DecaTrack).
    inline constexpr int kSetTracks = 8;
    inline constexpr int kSetBanks = 16;
    inline constexpr int kSetPatterns = 16;
    inline constexpr int kSetParts = 4;       // parts en cours ; les 4 suivantes sont les sauvegardes
    inline constexpr int kSetScenes = 16;
    inline constexpr int kSetSteps = 64;
    inline constexpr int kSetSlots = 128;     // par liste (au-delà : enregistreurs)

    // ---- project.work (texte) -----------------------------------------------------------------

    struct SetSample
    {
        bool isStatic = false;
        int slot = 0;            // 1..kSetSlots
        std::string path;        // UTF-8, relatif au dossier du projet ; vide : slot libre
        int tempoTimes24 = 0;    // 0 : non renseigné
        int trimBarsTimes100 = 0; // 0 : non renseigné
        int timeStretch = 0;     // 0 : sans
        int loopMode = 0;        // 0 : sans
        int gain = 48;           // 48 = 0 dB
    };

    // Page MIXER de la machine : valeurs 0..127 du fichier (64 : 0 dB pour les volumes, 0 : rien pour DIR).
    struct SetMixer
    {
        int gainAB = 64, gainCD = 64; // volume des entrées, +12 dB à 127, coupé à 0
        int dirAB = 0, dirCD = 0;     // écoute directe vers la sortie principale
        int main = 64, cue = 64;      // niveau des sorties principale et Cue
    };

    struct SetText
    {
        double tempo = 120.0;
        bool patternTempo = false; // chaque pattern a son tempo (à la place de celui du projet)
        bool masterTrack = false; // la dernière piste traite le mix
        SetMixer mixer;
        int bank = 0;             // sélection à l'ouverture
        int pattern = 0;
        std::vector<SetSample> samples; // slots renseignés, 1..kSetSlots
        // GAIN des enregistreurs (slots Flex 129..136 du projet) : +12 dB (72) sur tous les projets vus.
        std::array<int, kSetTracks> recorderGain { 72, 72, 72, 72, 72, 72, 72, 72 };
    };

    // Vide : ce n'est pas un fichier de projet.
    std::optional<SetText> parseSetText (std::string_view text);

    // ---- bankNN.work (binaire) ----------------------------------------------------------------

    inline constexpr std::size_t kSetTrackBytes = 2338;
    inline constexpr std::size_t kSetMidiTrackBytes = 2233;
    inline constexpr std::size_t kSetPartBytes = 6331;

    // Réglages d'un pattern.
    struct SetPatternSettings
    {
        int masterLength = 16; // mode « par piste » : longueur maîtresse (16 si elle est infinie)
        bool masterInfinite = false; // mode « par piste » : longueur maîtresse INF
        int chainByte = 0;     // réglage de chaînage du pattern (codage inconnu, 0 : celui du projet)
        int masterScale = 2;
        int length = 16;       // mode normal
        int scale = 2;         // 0 = x2, 1 = x3/2, 2 = x1, 3 = x3/4, 4 = x1/2, 5 = x1/4, 6 = x1/8
        bool perTrack = false;
        int part = 0;
        double tempo = 0.0;    // tempo du pattern ; 0 : format sans ce réglage (1.30)
    };

    class SetBank
    {
    public:
        // Octets d'un bankNN.work (OS 1.30 ou 1.40). Vide : autre format ou fichier abîmé.
        static std::optional<SetBank> parse (std::vector<std::uint8_t> bytes);

        // Blocs d'une piste (index valides supposés).
        std::span<const std::uint8_t> track (int pattern, int trackIndex) const;
        std::span<const std::uint8_t> midiTrack (int pattern, int trackIndex) const;
        SetPatternSettings settings (int pattern) const;
        std::span<const std::uint8_t> part (int index) const; // 0..kSetParts-1
        // Conditions et micro-timing dans le codage connu (fichiers de version 22 et plus).
        bool hasTrigSettings() const noexcept { return data.size() > 21 && data[21] >= 22; }

    private:
        std::vector<std::uint8_t> data;
        std::size_t patternBytes = 0;
        std::size_t partsOffset = 0;
    };

    // Réglages d'un slot dans markers.work : trim, point de boucle et slices, en trames du fichier.
    struct SetMarker
    {
        struct Slice
        {
            std::uint32_t start = 0, end = 0, loop = 0xFFFFFFFFu; // loop 0xFFFFFFFF : pas de point
        };

        std::uint32_t trimStart = 0, trimEnd = 0, loop = 0; // trimEnd 0 : jamais réglé
        std::vector<Slice> slices;
    };

    // Entrée du slot (0..kSetSlots - 1) de la liste Flex ou Static ; false si le fichier n'est pas un markers.work.
    bool parseMarker (std::span<const std::uint8_t> markers, bool isStatic, int slot, SetMarker& out);

    // Nombre de samples avec des slices dans un markers.work (0 si le fichier est d'un autre format).
    int countSlicedSamples (std::span<const std::uint8_t> markers) noexcept;

    // Masque 64 bits des pas (bit 0 = pas 1) lu à offset dans un bloc de piste.
    std::uint64_t readStepMask (std::span<const std::uint8_t> block, std::size_t offset) noexcept;
}
