#pragma once

#include "../Constants.h"

#include <cstdint>

namespace decatrack::model
{
    // Tailles du modèle. kNumTracks vient de Constants.h ; ces valeurs-ci ne doivent pas non plus
    // être écrites en dur ailleurs.
    inline constexpr int kNumBanks = 16;
    inline constexpr int kPatternsPerBank = 16;
    inline constexpr int kPartsPerBank = 4;
    inline constexpr int kMaxSteps = 64;
    inline constexpr int kDefaultPatternLength = 16;

    // Paramètres d'une piste (réglage de la part, ou p-lock sur un pas).
    //
    // Les valeurs numériques sont écrites dans les fichiers : ne JAMAIS renuméroter ni réutiliser
    // un identifiant. Les nouveaux paramètres (modules 2.x) s'ajoutent avant Count ; un fichier
    // plus ancien les laisse à leur valeur par défaut, un identifiant inconnu est ignoré au chargement.
    enum class ParamId : std::uint16_t
    {
        Pitch = 0,  // demi-tons
        Start = 1,  // 0..1, début de lecture dans le sample
        Length = 2, // 0..1, longueur lue
        Volume = 3, // 0..1 (gain linéaire)
        Pan = 4,    // -1 (gauche) .. +1 (droite), loi à puissance constante
        Attack = 5,  // ms, enveloppe de volume (rampe linéaire)
        Decay = 6,   // ms (courbe exponentielle vers Sustain)
        Sustain = 7, // 0..1
        Release = 8, // ms (courbe exponentielle vers 0)
        Gate = 9,    // durée de la note en pas ; la release part à la fin du gate
        Loop = 10,   // 0 = sans boucle, 1 = boucle avant sur la zone start/length, 2 = AUTO (mode de boucle du sample)
        Slice = 11,  // 0 = off, 1..kMaxSlices : slice jouée (module 2.3, voir SampleSetup)
        Stretch = 12, // 0 = off, 1 = time-stretch : Pitch ne change plus la durée (module 2.3), 2 = BEAT, 3 = AUTO (mode du sample)
        Rate = 13,   // vitesse de lecture -1..+1 au dixième (1 = normale) : 0 = pas de lecture, négatif = à l'envers ; son effet (hauteur ou durée) : RateMode
        // Filtre et EQ de la piste (module 2.4, voir fx::TrackFx).
        FilterType = 14,     // 0 = off, 1 = passe-bas, 2 = passe-bande, 3 = passe-haut, 4 = coupe-bande
        FilterFreq = 15,     // fréquence de coupure, Hz
        FilterReso = 16,     // résonance 0..1
        FilterEnvDepth = 17, // octaves ajoutées à la coupure au sommet de l'enveloppe du filtre (-8..+8)
        FilterAttack = 18,   // ms, enveloppe du filtre (rampe linéaire)
        FilterDecay = 19,    // ms (courbe exponentielle vers 0)
        EqLowFreq = 20,      // Hz, plateau grave
        EqLowGain = 21,      // dB
        EqMidFreq = 22,      // Hz, cloche médium
        EqMidGain = 23,      // dB
        EqHighFreq = 24,     // Hz, plateau aigu
        EqHighGain = 25,     // dB
        // LFO de la piste (module 2.5, voir mod::Lfo) : kNumLfos LFO de kLfoParamsPerLfo paramètres
        // (même ordre que LfoField), puis la forme dessinée (designer, forme DSGN) commune aux trois.
        Lfo1Speed = 26, // vitesse -64..+64 (négatif : forme parcourue à l'envers)
        Lfo1Mult = 27,  // multiplicateur : 0..11 = x1..x2048 calé sur le tempo, 12..23 = fixe (120 BPM)
        Lfo1Depth = 28, // profondeur -1..+1 (1 = demi-plage de la destination)
        Lfo1Dest = 29,  // destination (mod::LfoDest), 0 = aucune
        Lfo1Wave = 30,  // forme (mod::LfoWave)
        Lfo1Trig = 31,  // déclenchement (mod::LfoTrigMode)
        Lfo1Phase = 32, // phase de départ 0..1 (fraction de cycle)
        Lfo2Speed = 33, Lfo2Mult = 34, Lfo2Depth = 35, Lfo2Dest = 36, Lfo2Wave = 37, Lfo2Trig = 38, Lfo2Phase = 39,
        Lfo3Speed = 40, Lfo3Mult = 41, Lfo3Depth = 42, Lfo3Dest = 43, Lfo3Wave = 44, Lfo3Trig = 45, Lfo3Phase = 46,
        LfoDesign1 = 47, // pas 1..16 de la forme dessinée, -1..+1
        LfoDesign2, LfoDesign3, LfoDesign4, LfoDesign5, LfoDesign6, LfoDesign7, LfoDesign8,
        LfoDesign9, LfoDesign10, LfoDesign11, LfoDesign12, LfoDesign13, LfoDesign14, LfoDesign15,
        LfoDesign16 = 62,
        // Effets de la piste (module 2.6, voir fx::FxSlot) : kNumFxSlots slots en série, chacun un
        // type (fx::FxType) et kFxKnobs réglages A..F, 0..1, dont le sens dépend du type.
        Fx1Type = 63, // 0 = off, 1 = delay, 2 = reverb, 3 = chorus, 4 = phaser, 5 = flanger, 6 = comp, 7 = lo-fi, 8 = spatializer, 11 = DJ EQ, 12 = comb
        Fx1A = 64, Fx1B = 65, Fx1C = 66, Fx1D = 67, Fx1E = 68, Fx1F = 69,
        Fx2Type = 70,
        Fx2A = 71, Fx2B = 72, Fx2C = 73, Fx2D = 74, Fx2E = 75, Fx2F = 76,
        // Machines Thru et Pickup (module 2.10, voir live/).
        InSource = 77,     // entrée lue : InputSource
        LoopQuant = 78,    // Pickup : calage des actions du looper (LoopQuantize)
        LoopMonitor = 79,  // Pickup : écoute de l'entrée (MonitorMode)
        LoopFeedback = 80, // Pickup : part de la boucle gardée à chaque passage d'overdub, 0..1

        // Verrou de sample d'un pas (seulement en p-lock) : 0 = le slot de la part, 1..128 = ce slot
        // de la liste de la machine (Flex ou Static).
        SampleLock = 81,

        // Freeze du delay de la piste (répéteur) : 0 ou 1. En p-lock ou dans une scène ; la touche
        // FREEZE agit à part, sans toucher au projet.
        Freeze = 82,

        // Recorder de la piste (module 2.9, voir live/Recorder), lus au départ d'un enregistrement.
        RecSource = 83, // entrée enregistrée : InputSource
        RecLength = 84, // durée en pas, 1..64 ; 0 = jusqu'à l'arrêt (tampon plein)
        RecQuant = 85,  // calage des touches REC : LoopQuantize

        // Rôle de Rate (page SETUP) : 0 = PTCH (hauteur et vitesse ; avec le time-stretch, la hauteur seule),
        // 1 = TIME (durée seule : time-stretch, hauteur inchangée).
        RateMode = 86,

        // Réglages d'enregistrement (pages REC1 / REC2), pour les recorders et les loopers Pickup.
        RecTrig = 87,      // RecTrigMode
        RecLoop = 88,      // 0 ou 1 : un slot Ri joué boucle
        RecFadeIn = 89,    // fondu d'entrée, en pas
        RecFadeOut = 90,   // fondu de sortie ajouté après l'arrêt, en pas
        RecSource2 = 91,   // source interne : 0 = aucune, 1 = mix principal, 2.. = piste 1..kNumTracks
        LoopMonitorLevel = 92, // Pickup : niveau d'écoute de l'entrée, 0..1
        LoopPlayQuant = 93,    // Pickup : calage de lecture / arrêt (LoopQuantize)
        LoopDirection = 94,    // Pickup : LoopDirectionMode
        LoopLength = 95,       // Pickup esclave : durée = 2^n fois la boucle maître
        LoopOp = 96,           // Pickup : 0 = DUB (overdub), 1 = GAIN (volume seul)

        // Delay (2026-12-16) : part du son envoyée à la ligne, 0..1 ; le son sec et les échos déjà là
        // ne changent pas. Vaut pour les delays des deux slots.
        DelaySend = 97,

        // Second filtre de la piste, passe-bas après le filtre multimode (2026-12-17) : coupure en Hz,
        // 20000 = absent. Avec un filtre passe-haut, les deux forment une bande.
        FilterHighCut = 98,

        // Reverb : part du son envoyée dans la reverb, 0..1 ; le son sec et la queue déjà là ne
        // changent pas. Vaut pour les reverbs des deux slots.
        ReverbSend = 99,

        // Retrig (2026-12-17) : après un trig Sample, la note repart RetrigCount fois, tous les
        // RetrigTime pas. Le trig Sample suivant de la piste coupe les reprises restantes.
        RetrigCount = 100, // 0..64 ; 0 : pas de retrig
        RetrigTime = 101,  // en pas

        // Thru (2026-12-19) : volume de l'entrée choisie par InSource, puis une seconde entrée avec son
        // volume (INAB / INCD de la machine d'origine). Volume : 0..1, 0,5 = 0 dB, 1 = +12 dB, 0 = silence
        // (inputGainFromUnit). Seconde entrée : mêmes valeurs que InSource, 4 (« - ») = absente.
        InGain = 102,
        InSource2 = 103,
        InGain2 = 104,

        // TRIG COUNT (module 2a) : nombre de départs d'un trig Sample, 1..8, répartis à intervalles
        // égaux entre lui et le pas suivant. Distinct du retrig, qui s'ajoute après chaque départ.
        TrigCount = 105,

        // Nombre de slices jouées à la suite à partir de Slice (module 2b), 1..64 ; au-delà de la
        // dernière slice du sample, la note s'arrête à sa fin. Sans effet sans slice.
        SliceCount = 106,

        // Machine MIDI (module machine-midi, d'apres le sequenceur MIDI du manuel d'origine, ch. 15).
        // NOTE (page SRC) : note racine, vitesse, longueur (en pas ; 64 = infinie) et trois notes
        // ajoutees (decalages en demi-tons, 0 = absente).
        MidiNote = 107,  // 0..127
        MidiVel = 108,   // 0..127 (0 = note off)
        MidiLen = 109,   // pas
        MidiNote2 = 110, MidiNote3 = 111, MidiNote4 = 112,
        // ARP (page AMP) : transposition, legato, mode (ArpModeType), vitesse en 1/24 de noire (6 = double-croche),
        // octaves, longueur des notes arpegees (en 1/24 de noire).
        ArpTranspose = 113,
        ArpLegato = 114,
        ArpMode = 115,
        ArpSpeed = 116,
        ArpRange = 117,
        ArpNoteLen = 118,
        // CTRL1 / CTRL2 (pages FX1 / FX2) : pitch bend, aftertouch puis 10 CC ; -1 = OFF (rien n'est envoye).
        MidiPitchBend = 119,
        MidiAftertouch = 120,
        MidiCc1 = 121, // .. MidiCc10 = 130
        // NOTE SETUP : canal (0 = celui de la piste, 1..16, 17 = OFF), bank (MSB), programme, sub-bank (LSB) ; -1 = OFF.
        MidiChannel = 131,
        MidiBank = 132,
        MidiProgram = 133,
        MidiSubBank = 134,
        // ARP SETUP : longueur de la sequence, gamme (model::kNumArpScales), tonique, masque des pas actifs
        // (16 bits) et decalage en demi-tons de chaque pas.
        ArpLength = 135,
        ArpScale = 136,
        ArpRoot = 137,
        ArpMask = 138,
        ArpStep1 = 139, // .. ArpStep16 = 154
        // CTRL SETUP : numero de CC de chacun des 10 reglages.
        MidiCcNum1 = 155, // .. MidiCcNum10 = 164

        Count = 165
    };

    inline constexpr int kNumTrackParams = static_cast<int> (ParamId::Count);

    // Valeurs des paramètres du module 2.10, écrites dans les fichiers : ne pas renuméroter.
    enum class InputSource
    {
        Stereo = 0, // A à gauche, B à droite
        A = 1,      // entrée A des deux côtés
        B = 2,      // entrée B des deux côtés
        Sum = 3,    // A+B additionnées (RecSource seulement)
        None = 4,   // pas d'entrée (RecSource seulement)
        // Second bus d'entrée « Input CD » (2026-12-18) : mêmes choix que A / B, sur C et D.
        StereoCD = 5, // C à gauche, D à droite
        C = 6,        // entrée C des deux côtés
        D = 7,        // entrée D des deux côtés
        SumCD = 8,    // C+D additionnées
    };

    // Paire d'entrées lue par une source : 0 = A B, 1 = C D.
    constexpr int inputPair (InputSource source) noexcept { return static_cast<int> (source) >= static_cast<int> (InputSource::StereoCD) ? 1 : 0; }

    // La même source ramenée à la paire A B (C D -> Stereo, C -> A, D -> B, C+D -> Sum) : les consommateurs
    // reçoivent les deux échantillons de la paire de la source et choisissent comme avant.
    constexpr InputSource pairForm (InputSource source) noexcept
    {
        switch (source)
        {
            case InputSource::StereoCD: return InputSource::Stereo;
            case InputSource::C:        return InputSource::A;
            case InputSource::D:        return InputSource::B;
            case InputSource::SumCD:    return InputSource::Sum;
            default:                    return source;
        }
    }

    // Volume d'une entrée (Thru) : 0,5 = gain 1, 1 = +12 dB (x 3,98), en dessous courbe carrée jusqu'au
    // silence. Sans fonction de la bibliothèque C : même résultat partout.
    inline constexpr float kInputGainMax = 3.98107171f;

    constexpr float inputGainFromUnit (float unit) noexcept
    {
        if (! (unit > 0.0f))
            return 0.0f;

        if (unit <= 0.5f)
            return 4.0f * unit * unit;

        return unit >= 1.0f ? kInputGainMax : 1.0f + (unit - 0.5f) * 2.0f * (kInputGainMax - 1.0f);
    }

    enum class RecTrigMode
    {
        One = 0,  // chaque appui relance, pour la durée prévue
        One2 = 1, // un second appui termine
        Hold = 2, // enregistre tant que la touche est tenue
    };

    enum class LoopDirectionMode
    {
        Forward = 0,
        Reverse = 1,
        PingPong = 2,
    };

    enum class LoopQuantize
    {
        Off = 0,       // boucle libre : actions immédiates, sans lien avec le transport
        Sixteenth = 1, // double-croche
        Beat = 2,      // noire
        Bar = 3,       // quatre noires
        Pattern = 4,   // longueur du pattern
    };

    enum class MonitorMode
    {
        Auto = 0, // entrée entendue tant que le looper est vide, enregistre ou overdubbe
        On = 1,
        Off = 2,
    };

    inline constexpr int kNumInputSources = 9;    // InSource (Thru) : mêmes valeurs que RecSource
    inline constexpr int kNumRecInputSources = 9; // RecSource
    inline constexpr int kNumRecTrigModes = 3;
    inline constexpr int kNumLoopDirections = 3;
    inline constexpr int kMaxLoopLengthShift = 6; // x64
    inline constexpr int kNumLoopQuantizes = 5;
    inline constexpr int kNumMonitorModes = 3;

    // LFO (module 2.5).
    inline constexpr int kNumLfos = 3;
    inline constexpr int kLfoParamsPerLfo = 7;
    inline constexpr int kLfoDesignSteps = 16;

    enum class LfoField
    {
        Speed = 0,
        Mult = 1,
        Depth = 2,
        Dest = 3,
        Wave = 4,
        Trig = 5,
        Phase = 6,
    };

    constexpr ParamId lfoParam (int lfo, LfoField field) noexcept
    {
        return static_cast<ParamId> (static_cast<int> (ParamId::Lfo1Speed) + lfo * kLfoParamsPerLfo + static_cast<int> (field));
    }

    constexpr ParamId lfoDesignParam (int step) noexcept
    {
        return static_cast<ParamId> (static_cast<int> (ParamId::LfoDesign1) + step);
    }

    constexpr bool isLfoParam (ParamId id) noexcept
    {
        return static_cast<int> (id) >= static_cast<int> (ParamId::Lfo1Speed) && static_cast<int> (id) <= static_cast<int> (ParamId::LfoDesign16);
    }

    constexpr bool isLfoDesignParam (ParamId id) noexcept
    {
        return static_cast<int> (id) >= static_cast<int> (ParamId::LfoDesign1) && static_cast<int> (id) <= static_cast<int> (ParamId::LfoDesign16);
    }

    static_assert (lfoParam (kNumLfos - 1, LfoField::Phase) == ParamId::Lfo3Phase);
    static_assert (static_cast<int> (ParamId::LfoDesign1) == static_cast<int> (ParamId::Lfo3Phase) + 1);
    static_assert (lfoDesignParam (kLfoDesignSteps - 1) == ParamId::LfoDesign16);
    static_assert (static_cast<int> (ParamId::Fx1Type) == static_cast<int> (ParamId::LfoDesign16) + 1);

    // Effets (module 2.6).
    inline constexpr int kNumFxSlots = 2;
    inline constexpr int kFxKnobs = 6;
    inline constexpr int kFxParamsPerSlot = 1 + kFxKnobs;

    constexpr ParamId fxTypeParam (int slot) noexcept
    {
        return static_cast<ParamId> (static_cast<int> (ParamId::Fx1Type) + slot * kFxParamsPerSlot);
    }

    constexpr ParamId fxKnobParam (int slot, int knob) noexcept
    {
        return static_cast<ParamId> (static_cast<int> (fxTypeParam (slot)) + 1 + knob);
    }

    constexpr bool isFxParam (ParamId id) noexcept
    {
        return static_cast<int> (id) >= static_cast<int> (ParamId::Fx1Type) && static_cast<int> (id) <= static_cast<int> (ParamId::Fx2F);
    }

    // Slot d'un paramètre d'effet, et réglage (-1 : le type).
    constexpr int fxSlotOf (ParamId id) noexcept
    {
        return isFxParam (id) ? (static_cast<int> (id) - static_cast<int> (ParamId::Fx1Type)) / kFxParamsPerSlot : -1;
    }

    constexpr int fxKnobOf (ParamId id) noexcept
    {
        return isFxParam (id) ? (static_cast<int> (id) - static_cast<int> (ParamId::Fx1Type)) % kFxParamsPerSlot - 1 : -1;
    }

    static_assert (fxKnobParam (kNumFxSlots - 1, kFxKnobs - 1) == ParamId::Fx2F);
    static_assert (fxTypeParam (1) == ParamId::Fx2Type);
    static_assert (static_cast<int> (ParamId::InSource) == static_cast<int> (ParamId::Fx2F) + 1);
    static_assert (static_cast<int> (ParamId::MidiCcNum1) + 9 + 1 == kNumTrackParams);

    // Machine MIDI : 12 reglages de controle (pitch bend, aftertouch, CC1..CC10), 16 pas d'arpegiateur.
    inline constexpr int kNumMidiCcs = 10;
    inline constexpr int kNumMidiCtrls = 2 + kNumMidiCcs;
    inline constexpr int kNumArpSteps = 16;

    constexpr ParamId midiCtrlParam (int index) noexcept { return static_cast<ParamId> (static_cast<int> (ParamId::MidiPitchBend) + index); }
    constexpr ParamId midiCcNumParam (int cc) noexcept { return static_cast<ParamId> (static_cast<int> (ParamId::MidiCcNum1) + cc); }
    constexpr ParamId arpStepParam (int step) noexcept { return static_cast<ParamId> (static_cast<int> (ParamId::ArpStep1) + step); }

    static_assert (midiCtrlParam (kNumMidiCtrls - 1) == static_cast<ParamId> (static_cast<int> (ParamId::MidiCc1) + 9));
    static_assert (static_cast<int> (ParamId::MidiChannel) == static_cast<int> (ParamId::MidiCc1) + 10);
    static_assert (arpStepParam (kNumArpSteps - 1) == static_cast<ParamId> (154));
    static_assert (static_cast<int> (ParamId::MidiCcNum1) == 155);

    enum class ArpModeType
    {
        Off = 0, True = 1, Up = 2, Down = 3, Cycle = 4, Shuffle = 5, Random = 6,
    };

    inline constexpr int kNumArpModes = 7;
    inline constexpr int kNumArpScales = 12;
    inline constexpr int kMidiLenInfinite = 64; // MidiLen : au maximum, la note dure jusqu'au trig suivant

    // Champ d'un paramètre de LFO (hors designer) et numéro de son LFO.
    constexpr LfoField lfoField (ParamId id) noexcept
    {
        return static_cast<LfoField> ((static_cast<int> (id) - static_cast<int> (ParamId::Lfo1Speed)) % kLfoParamsPerLfo);
    }

    struct ParamInfo
    {
        const char* name;
        float minValue;
        float maxValue;
        float defaultValue;
    };

    // Indexé par ParamId.
    inline constexpr ParamInfo kParamInfos[kNumTrackParams] = {
        { "Pitch", -24.0f, 24.0f, 0.0f },
        { "Start", 0.0f, 1.0f, 0.0f },
        { "Length", 0.0f, 1.0f, 1.0f },
        { "Volume", 0.0f, 1.0f, 0.8f },
        { "Pan", -1.0f, 1.0f, 0.0f },
        { "Attack", 0.0f, 10000.0f, 0.0f },
        { "Decay", 0.0f, 10000.0f, 0.0f },
        { "Sustain", 0.0f, 1.0f, 1.0f },
        { "Release", 0.0f, 10000.0f, 10.0f },
        { "Gate", 0.125f, 64.0f, 1.0f },
        { "Loop", 0.0f, 2.0f, 0.0f },
        { "Slice", 0.0f, 64.0f, 0.0f },
        { "Stretch", 0.0f, 3.0f, 0.0f },
        { "Rate", -1.0f, 1.0f, 1.0f },
        { "FilterType", 0.0f, 4.0f, 0.0f },
        { "FilterFreq", 20.0f, 20000.0f, 20000.0f },
        { "FilterReso", 0.0f, 1.0f, 0.0f },
        { "FilterEnvDepth", -8.0f, 8.0f, 0.0f },
        { "FilterAttack", 0.0f, 10000.0f, 0.0f },
        { "FilterDecay", 0.0f, 10000.0f, 300.0f },
        { "EqLowFreq", 20.0f, 1000.0f, 100.0f },
        { "EqLowGain", -18.0f, 18.0f, 0.0f },
        { "EqMidFreq", 100.0f, 10000.0f, 1000.0f },
        { "EqMidGain", -18.0f, 18.0f, 0.0f },
        { "EqHighFreq", 1000.0f, 20000.0f, 8000.0f },
        { "EqHighGain", -18.0f, 18.0f, 0.0f },
#define DECATRACK_LFO_INFOS(n) \
        { "Lfo" #n "Speed", -64.0f, 64.0f, 16.0f }, \
        { "Lfo" #n "Mult", 0.0f, 23.0f, 3.0f }, \
        { "Lfo" #n "Depth", -1.0f, 1.0f, 0.0f }, \
        { "Lfo" #n "Dest", 0.0f, 24.0f, 0.0f }, \
        { "Lfo" #n "Wave", 0.0f, 7.0f, 0.0f }, \
        { "Lfo" #n "Trig", 0.0f, 4.0f, 0.0f }, \
        { "Lfo" #n "Phase", 0.0f, 1.0f, 0.0f },
        DECATRACK_LFO_INFOS (1)
        DECATRACK_LFO_INFOS (2)
        DECATRACK_LFO_INFOS (3)
#undef DECATRACK_LFO_INFOS
        // Forme dessinée par défaut : triangle en escalier (0, montée à +1, descente à -1, retour).
        { "LfoDesign1", -1.0f, 1.0f, 0.0f },   { "LfoDesign2", -1.0f, 1.0f, 0.25f },
        { "LfoDesign3", -1.0f, 1.0f, 0.5f },   { "LfoDesign4", -1.0f, 1.0f, 0.75f },
        { "LfoDesign5", -1.0f, 1.0f, 1.0f },   { "LfoDesign6", -1.0f, 1.0f, 0.75f },
        { "LfoDesign7", -1.0f, 1.0f, 0.5f },   { "LfoDesign8", -1.0f, 1.0f, 0.25f },
        { "LfoDesign9", -1.0f, 1.0f, 0.0f },   { "LfoDesign10", -1.0f, 1.0f, -0.25f },
        { "LfoDesign11", -1.0f, 1.0f, -0.5f }, { "LfoDesign12", -1.0f, 1.0f, -0.75f },
        { "LfoDesign13", -1.0f, 1.0f, -1.0f }, { "LfoDesign14", -1.0f, 1.0f, -0.75f },
        { "LfoDesign15", -1.0f, 1.0f, -0.5f }, { "LfoDesign16", -1.0f, 1.0f, -0.25f },
#define DECATRACK_FX_INFOS(n, lastType) \
        { "Fx" #n "Type", 0.0f, lastType, 0.0f }, \
        { "Fx" #n "A", 0.0f, 1.0f, 0.5f }, { "Fx" #n "B", 0.0f, 1.0f, 0.5f }, { "Fx" #n "C", 0.0f, 1.0f, 0.5f }, \
        { "Fx" #n "D", 0.0f, 1.0f, 0.5f }, { "Fx" #n "E", 0.0f, 1.0f, 0.5f }, { "Fx" #n "F", 0.0f, 1.0f, 0.5f },
        DECATRACK_FX_INFOS (1, 12.0f) // FX1 : 9 = filtre, 10 = EQ (session/FxMapping.h)
        DECATRACK_FX_INFOS (2, 12.0f) // 9 et 10 : sans effet
#undef DECATRACK_FX_INFOS
        { "InSource", 0.0f, 8.0f, 0.0f },
        { "LoopQuant", 0.0f, 4.0f, 4.0f },
        { "LoopMonitor", 0.0f, 2.0f, 0.0f },
        { "LoopFeedback", 0.0f, 1.0f, 1.0f },
        { "SampleLock", 0.0f, static_cast<float> (kNumFlexSlots + kNumRecorderSlots), 0.0f },
        { "Freeze", 0.0f, 1.0f, 0.0f },
        { "RecSource", 0.0f, 8.0f, 0.0f },
        { "RecLength", 0.0f, static_cast<float> (kMaxSteps), 16.0f },
        { "RecQuant", 0.0f, 4.0f, 4.0f },
        { "RateMode", 0.0f, 1.0f, 0.0f },
        { "RecTrig", 0.0f, 2.0f, 1.0f },
        { "RecLoop", 0.0f, 1.0f, 0.0f },
        { "RecFadeIn", 0.0f, static_cast<float> (kMaxSteps), 0.0f },
        { "RecFadeOut", 0.0f, static_cast<float> (kMaxSteps), 0.0f },
        { "RecSource2", 0.0f, static_cast<float> (kNumTracks + 1), 0.0f },
        { "LoopMonitorLevel", 0.0f, 1.0f, 1.0f },
        { "LoopPlayQuant", 0.0f, 4.0f, 4.0f },
        { "LoopDirection", 0.0f, 2.0f, 0.0f },
        { "LoopLength", 0.0f, static_cast<float> (kMaxLoopLengthShift), 0.0f },
        { "LoopOp", 0.0f, 1.0f, 0.0f },
        { "DelaySend", 0.0f, 1.0f, 1.0f },
        { "FilterHighCut", 20.0f, 20000.0f, 20000.0f },
        { "ReverbSend", 0.0f, 1.0f, 1.0f },
        { "RetrigCount", 0.0f, 64.0f, 0.0f },
        { "RetrigTime", 0.125f, 16.0f, 1.0f },
        { "InGain", 0.0f, 1.0f, 0.5f },
        { "InSource2", 0.0f, 8.0f, 4.0f },
        { "InGain2", 0.0f, 1.0f, 0.5f },
        { "TrigCount", 1.0f, 8.0f, 1.0f },
        { "SliceCount", 1.0f, 64.0f, 1.0f },
        { "MidiNote", 0.0f, 127.0f, 60.0f },
        { "MidiVel", 0.0f, 127.0f, 100.0f },
        { "MidiLen", 0.125f, 64.0f, 1.0f },
        { "MidiNote2", -24.0f, 24.0f, 0.0f },
        { "MidiNote3", -24.0f, 24.0f, 0.0f },
        { "MidiNote4", -24.0f, 24.0f, 0.0f },
        { "ArpTranspose", -24.0f, 24.0f, 0.0f },
        { "ArpLegato", 0.0f, 1.0f, 0.0f },
        { "ArpMode", 0.0f, 6.0f, 0.0f },
        { "ArpSpeed", 1.0f, 48.0f, 6.0f },
        { "ArpRange", 1.0f, 4.0f, 1.0f },
        { "ArpNoteLen", 1.0f, 48.0f, 6.0f },
        { "MidiPitchBend", -1.0f, 127.0f, -1.0f },
        { "MidiAftertouch", -1.0f, 127.0f, -1.0f },
        { "MidiCc1", -1.0f, 127.0f, -1.0f }, { "MidiCc2", -1.0f, 127.0f, -1.0f },
        { "MidiCc3", -1.0f, 127.0f, -1.0f }, { "MidiCc4", -1.0f, 127.0f, -1.0f },
        { "MidiCc5", -1.0f, 127.0f, -1.0f }, { "MidiCc6", -1.0f, 127.0f, -1.0f },
        { "MidiCc7", -1.0f, 127.0f, -1.0f }, { "MidiCc8", -1.0f, 127.0f, -1.0f },
        { "MidiCc9", -1.0f, 127.0f, -1.0f }, { "MidiCc10", -1.0f, 127.0f, -1.0f },
        { "MidiChannel", 0.0f, 17.0f, 0.0f },
        { "MidiBank", -1.0f, 127.0f, -1.0f },
        { "MidiProgram", -1.0f, 127.0f, -1.0f },
        { "MidiSubBank", -1.0f, 127.0f, -1.0f },
        { "ArpLength", 1.0f, 16.0f, 16.0f },
        { "ArpScale", 0.0f, 11.0f, 0.0f },
        { "ArpRoot", 0.0f, 11.0f, 0.0f },
        { "ArpMask", 0.0f, 65535.0f, 65535.0f },
#define DECATRACK_ARP_STEP(n) { "ArpStep" #n, -24.0f, 24.0f, 0.0f },
        DECATRACK_ARP_STEP (1) DECATRACK_ARP_STEP (2) DECATRACK_ARP_STEP (3) DECATRACK_ARP_STEP (4)
        DECATRACK_ARP_STEP (5) DECATRACK_ARP_STEP (6) DECATRACK_ARP_STEP (7) DECATRACK_ARP_STEP (8)
        DECATRACK_ARP_STEP (9) DECATRACK_ARP_STEP (10) DECATRACK_ARP_STEP (11) DECATRACK_ARP_STEP (12)
        DECATRACK_ARP_STEP (13) DECATRACK_ARP_STEP (14) DECATRACK_ARP_STEP (15) DECATRACK_ARP_STEP (16)
#undef DECATRACK_ARP_STEP
        { "MidiCcNum1", 0.0f, 127.0f, 16.0f }, { "MidiCcNum2", 0.0f, 127.0f, 17.0f },
        { "MidiCcNum3", 0.0f, 127.0f, 18.0f }, { "MidiCcNum4", 0.0f, 127.0f, 19.0f },
        { "MidiCcNum5", 0.0f, 127.0f, 20.0f }, { "MidiCcNum6", 0.0f, 127.0f, 21.0f },
        { "MidiCcNum7", 0.0f, 127.0f, 22.0f }, { "MidiCcNum8", 0.0f, 127.0f, 23.0f },
        { "MidiCcNum9", 0.0f, 127.0f, 24.0f }, { "MidiCcNum10", 0.0f, 127.0f, 25.0f },
    };

    constexpr bool isValidParam (int id) noexcept { return id >= 0 && id < kNumTrackParams; }
    constexpr int paramIndex (ParamId id) noexcept { return static_cast<int> (id); }
    constexpr const ParamInfo& paramInfo (ParamId id) noexcept { return kParamInfos[paramIndex (id)]; }

    constexpr float clampParam (ParamId id, float value) noexcept
    {
        const auto& info = paramInfo (id);

        if (! (value >= info.minValue)) // attrape aussi NaN
            return info.minValue;

        return value > info.maxValue ? info.maxValue : value;
    }
}
