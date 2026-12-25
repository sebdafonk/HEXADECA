#pragma once

#include "AudioBuffer.h"
#include "../model/Project.h"

#include <filesystem>
#include <string>
#include <vector>

namespace decatrack::render
{
    // Kit de démonstration synthétique (module 1.4), en attendant le chargeur de samples (1.5) :
    // un son mono par piste (kNumTracks), généré par calcul, sans fichier fourni. Sons, dans l'ordre
    // (repris en boucle s'il y a plus de pistes) : grosse caisse, caisse claire, charleston fermé,
    // basse, clap, charleston ouvert, tom, rim, cloche, blip.
    //
    // Déterministe (seulement +, -, *, / et les fonctions de voice/VoiceMath) : mêmes octets en Debug,
    // en Release et sur toute machine, ce qui permet d'épingler l'empreinte d'un rendu.
    inline constexpr double kDemoKitSampleRate = 48000.0;

    struct DemoSound
    {
        std::string name;
        MultiChannelBuffer audio; // 1 canal, kDemoKitSampleRate
    };

    // Son de la piste track (0..kNumTracks-1).
    DemoSound makeDemoSound (int track);

    // Écrit les kNumTracks sons en WAV float 32 dans folder (créé au besoin) : un fichier par piste,
    // dans l'ordre des pistes. Vide en cas d'échec d'écriture.
    std::vector<std::filesystem::path> writeDemoKit (const std::filesystem::path& folder);

    // Donne le slot Flex t à la piste t de la part du pattern (bank, pattern) : à utiliser après avoir
    // chargé le fichier t du kit dans le slot Flex t.
    void useDemoKit (model::Project& project, int bank, int pattern);

    // Réglages de mixeur de démonstration (rendu de référence du module 1.4) : master -3 dB ;
    // T1 -2 dB ; T2 -6 dB, balance 0.5, sortie séparée avant fader ; T3 balance -0.6, sortie
    // séparée seule ; T4 +3 dB, mix seul ; T7 mute.
    void applyDemoMix (model::Project& project);
}
