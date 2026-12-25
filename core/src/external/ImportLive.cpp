#include "ImportContext.h"

#include <cmath>

// Machines sans sample (Thru, Pickup), réglages des enregistreurs et page MIXER du projet.
// Les valeurs de la machine : volumes 0..127 (64 = 0 dB, 127 = +12 dB), choix d'entrée 0 « - », 1 « A B »,
// 2 « A », 3 « B », 4 « A+B » (pour les entrées C D : C D, C, D, C+D). Vérifié sur des projets réels pour les
// positions et les valeurs courantes ; les courbes de volume sont approchées.
namespace decatrack::external
{
    namespace
    {
        constexpr std::size_t kRecorderSetups = 0x60b; // 8 pistes x 12 octets, avant les scènes
        constexpr std::size_t kRecorderStride = 12;
        constexpr std::size_t kRecIn = 0, kRecInCd = 1, kRecLength = 2, kRecTrig = 3, kRecFadeIn = 6, kRecFadeOut = 7;
        // INAB, INCD, RLEN, TRIG, SRC3, LOOP, FIN, FOUT, AB, QREC, QPL, CD (12 octets, vérifié sur 576 banks).
        constexpr std::size_t kRecSource3 = 4, kRecLoop = 5, kRecMonitorAb = 8, kRecQuantRec = 9, kRecQuantPlay = 10, kRecMonitorCd = 11;
        constexpr std::uint8_t kQuantOff = 0xff;
        constexpr std::uint8_t kRecLengthMax = 64;

        // QREC et QPL : 0xFF OFF (valeur d'origine), 0 PLEN, sinon un nombre de pas (1 = double-croche, 4 = noire, 16 = mesure ;
        // les autres valeurs sont ramenées à la plus proche). Supposé : seuls 0xFF et 0 sont vus.
        float quantFromByte (std::uint8_t value) noexcept
        {
            using model::LoopQuantize;

            if (value == kQuantOff)
                return static_cast<float> (LoopQuantize::Off);

            if (value == 0)
                return static_cast<float> (LoopQuantize::Pattern);

            return static_cast<float> (value <= 1 ? LoopQuantize::Sixteenth : (value <= 4 ? LoopQuantize::Beat : LoopQuantize::Bar));
        }

        bool quantIsExact (std::uint8_t value) noexcept
        {
            return value == kQuantOff || value == 0 || value == 1 || value == 4 || value == 16;
        }

        // LEN du Pickup : 0 OFF, 1 X1, 2 X2... -> puissance de 2 la plus proche au-dessus.
        float pickupLengthShift (std::uint8_t value) noexcept
        {
            int shift = 0;

            while ((1 << shift) < value && shift < model::kMaxLoopLengthShift)
                ++shift;

            return static_cast<float> (shift);
        }

        float thruGainReport (ImportReport& report, std::uint8_t value, bool used)
        {
            report.ignore ("input volumes: approximate curve, check by ear", used && value != 64 ? 1 : 0);
            return unitFromByte (value);
        }
    }

    float unitFromByte (std::uint8_t value) noexcept
    {
        return value <= 64 ? static_cast<float> (value) / 128.0f : 0.5f + static_cast<float> (value - 64) / 126.0f;
    }

    float unitToDb (float unit) noexcept
    {
        const float gain = model::inputGainFromUnit (unit);
        return gain <= 0.0f ? model::kMixLevelMinDb : 20.0f * std::log10 (gain);
    }

    model::InputSource inputFromByte (std::uint8_t value, int pair) noexcept
    {
        using model::InputSource;

        if (value == 0 || value > 4)
            return InputSource::None;

        constexpr InputSource kAb[] = { InputSource::None, InputSource::Stereo, InputSource::A, InputSource::B, InputSource::Sum };
        constexpr InputSource kCd[] = { InputSource::None, InputSource::StereoCD, InputSource::C, InputSource::D, InputSource::SumCD };
        return pair == 0 ? kAb[value] : kCd[value];
    }

    void importThru (ImportReport& report, model::TrackSound& sound, const std::uint8_t* main, bool used)
    {
        using model::ParamId;
        sound.setParam (ParamId::InSource, static_cast<float> (inputFromByte (main[0], 0)));
        sound.setParam (ParamId::InGain, thruGainReport (report, main[1], used && main[0] != 0));
        sound.setParam (ParamId::InSource2, static_cast<float> (inputFromByte (main[3], 1)));
        sound.setParam (ParamId::InGain2, thruGainReport (report, main[4], used && main[3] != 0));
    }

    void importPickup (ImportReport& report, model::TrackSound& sound, const std::uint8_t* main, bool used)
    {
        using model::ParamId;
        // Page principale : PTCH, DIR, LEN, (127, jamais changé), GAIN (64 = 0 dB), OP (1 = DUB, 0 = GAIN seul : supposé).
        constexpr std::uint8_t kDefaultDir = 2, kDefaultGain = 64, kUnitGain = 64;

        sound.setParam (ParamId::Pitch, pitchFromByte (main[0]));

        // Ordre supposé : arrière, aller-retour, avant (l'avant est la valeur d'un Pickup neuf).
        constexpr float kDirections[] = { 1.0f, 2.0f, 0.0f };

        if (main[1] <= kDefaultDir)
            sound.setParam (ParamId::LoopDirection, kDirections[main[1]]);

        report.ignore ("Pickup direction: assumed order, check by ear", used && main[1] != kDefaultDir ? 1 : 0);

        sound.setParam (ParamId::LoopLength, pickupLengthShift (main[2]));
        sound.setParam (ParamId::LoopOp, main[5] == 0 ? 1.0f : 0.0f);
        sound.setParam (ParamId::LoopFeedback,
                        main[4] >= kUnitGain ? 1.0f : std::min (1.0f, model::inputGainFromUnit (unitFromByte (main[4]))));
        report.ignore ("Pickup length above x2 and gain curve: approximate", used && (main[2] > 2 || main[4] != kDefaultGain) ? 1 : 0);
    }

    void importRecorderSetup (ImportReport& report, model::TrackSound& sound, std::span<const std::uint8_t> part, int t,
                              unsigned inputs, bool used, bool masterTrack)
    {
        using model::ParamId;

        if (part.size() < kRecorderSetups + 8 * kRecorderStride)
            return;

        const auto* r = part.data() + kRecorderSetups + static_cast<std::size_t> (t) * kRecorderStride;
        const bool wantAb = (inputs & 1u) != 0 || inputs == 0;
        const bool wantCd = (inputs & 2u) != 0;

        // Un recorder ne lit qu'une paire : A B d'abord, sinon C D.
        const auto ab = inputFromByte (r[kRecIn], 0);
        const auto cd = inputFromByte (r[kRecInCd], 1);
        auto source = model::InputSource::None;

        if (wantAb && ab != model::InputSource::None)
            source = ab;
        else if (wantCd && cd != model::InputSource::None)
            source = cd;
        else if (inputs == 0 && cd != model::InputSource::None)
            source = cd;

        report.ignore ("recorders reading both input pairs: one pair kept",
                       used && ab != model::InputSource::None && cd != model::InputSource::None && wantAb && wantCd ? 1 : 0);

        sound.setParam (ParamId::RecSource, static_cast<float> (source));

        if (r[kRecLength] == kRecLengthMax)
            sound.setParam (ParamId::RecLength, 0.0f); // MAX
        else if (r[kRecLength] != 0)
            sound.setParam (ParamId::RecLength, static_cast<float> (r[kRecLength] + 1));

        if (r[kRecTrig] < model::kNumRecTrigModes)
            sound.setParam (ParamId::RecTrig, static_cast<float> (r[kRecTrig]));

        sound.setParam (ParamId::RecFadeIn, static_cast<float> (std::min<int> (r[kRecFadeIn], model::kMaxSteps)));
        sound.setParam (ParamId::RecFadeOut, static_cast<float> (std::min<int> (r[kRecFadeOut], model::kMaxSteps)));

        // SRC3 : 0 « - », 1..8 = T1..T8, 9 MAIN, 10 CUE (supposé d'après les fréquences) ; CUE n'existe pas comme source.
        const auto source3 = r[kRecSource3];
        const bool mainSource = source3 == 9 || (masterTrack && source3 == 8);
        sound.setParam (ParamId::RecSource2, mainSource ? 1.0f : (source3 >= 1 && source3 <= 8 ? static_cast<float> (source3 + 1) : 0.0f));
        report.ignore ("recorder source CUE (SRC3): not available", used && source3 == 10 ? 1 : 0);

        sound.setParam (ParamId::RecLoop, r[kRecLoop] != 0 ? 1.0f : 0.0f);
        sound.setParam (ParamId::RecQuant, quantFromByte (r[kRecQuantRec]));
        sound.setParam (ParamId::LoopPlayQuant, quantFromByte (r[kRecQuantPlay]));
        report.ignore ("recorder quantize (QREC, QPL): approximate", used && (! quantIsExact (r[kRecQuantRec]) || ! quantIsExact (r[kRecQuantPlay])) ? 1 : 0);

        // Écoute de l'entrée (AB, CD) : un seul niveau pour le Pickup, le plus fort des deux.
        if (sound.machine == model::MachineType::Pickup)
            sound.setParam (ParamId::LoopMonitorLevel, static_cast<float> (std::max (r[kRecMonitorAb], r[kRecMonitorCd])) / 127.0f);
    }

    void importRecorderGains (model::Project& project, const SetText& text)
    {
        for (int r = 0; r < kSetTracks; ++r)
        {
            const int slot = recorderSlot (r);
            auto setup = project.sampleSetup (model::MachineType::Flex, slot);
            // Sur la machine, +12 dB (72) compense l'atténuation de l'enregistrement (manuel 13.2.4) :
            // ici un enregistreur capte à 0 dB, seul l'écart à 72 est repris.
            setup.gainDb = static_cast<float> (text.recorderGain[static_cast<std::size_t> (r)] - 72) * 0.5f;
            project.setSampleSetup (model::MachineType::Flex, slot, setup);
        }
    }

    void importMixer (model::Project& project, ImportReport& report, const SetMixer& mixer)
    {
        project.setInputGain (0, unitFromByte (static_cast<std::uint8_t> (mixer.gainAB)));
        project.setInputGain (1, unitFromByte (static_cast<std::uint8_t> (mixer.gainCD)));
        project.setInputDirect (0, static_cast<float> (mixer.dirAB) / 127.0f);
        project.setInputDirect (1, static_cast<float> (mixer.dirCD) / 127.0f);

        const auto level = [&] (int value) { return unitToDb (unitFromByte (static_cast<std::uint8_t> (value))); };

        // Réserve de niveau : la machine garde une marge dans son moteur, DecaTrack joue les samples à 0 dB.
        // Le mix importé est baissé d'autant pour ne pas saturer (6 dB, choix de l'utilisateur, 2026-12-19).
        constexpr float kImportHeadroomDb = 6.0f;
        const float mainDb = level (mixer.main) - kImportHeadroomDb;
        project.setMasterLevel (mainDb);
        project.setCueLevel (level (mixer.cue));
        report.notes.push_back ("MASTER lowered by 6 dB to keep headroom: raise it if the project is too quiet.");

        const SetMixer defaults;
        const bool changed = mixer.gainAB != defaults.gainAB || mixer.gainCD != defaults.gainCD || mixer.dirAB != defaults.dirAB
                             || mixer.dirCD != defaults.dirCD || mixer.main != defaults.main || mixer.cue != defaults.cue;
        report.ignore ("mixer page (input volumes, direct monitoring, main and cue levels): approximate curves",
                       changed ? 1 : 0);
        report.ignore ("main or cue level above +6 dB: limited to +6 dB",
                       mainDb > model::kMixLevelMaxDb || level (mixer.cue) > model::kMixLevelMaxDb ? 1 : 0);
    }
}
