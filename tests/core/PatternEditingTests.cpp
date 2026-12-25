#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/session/PatternEditing.h>

using namespace decatrack;
using namespace decatrack::session;

namespace
{
    constexpr PatternRef kRef {};

    const model::TrackSound& soundOf (const model::Project& project, int track)
    {
        return project.partForPattern (kRef.bank, kRef.pattern).track (track);
    }
}

TEST_CASE ("Step pages follow the pattern length", "[core][session][edit]")
{
    CHECK (stepPageCount (1) == 1);
    CHECK (stepPageCount (kStepsPerPage) == 1);
    CHECK (stepPageCount (kStepsPerPage + 1) == 2);
    CHECK (stepPageCount (model::kMaxSteps) == kMaxStepPages);
    CHECK (kMaxStepPages * kStepsPerPage >= model::kMaxSteps);

    CHECK (pageOfStep (0) == 0);
    CHECK (pageOfStep (kStepsPerPage - 1) == 0);
    CHECK (pageOfStep (kStepsPerPage) == 1);
    CHECK (pageOfStep (-1) == 0);

    // FUNC + PAGE : une page de plus, puis retour à une page.
    CHECK (nextPageLength (kStepsPerPage) == 2 * kStepsPerPage);
    CHECK (nextPageLength (5) == 2 * kStepsPerPage);           // 5 pas : 1 page -> 2 pages
    CHECK (nextPageLength (kStepsPerPage + 3) == 3 * kStepsPerPage);
    CHECK (nextPageLength (model::kMaxSteps) == kStepsPerPage);

    int length = kStepsPerPage;
    for (int i = 0; i < kMaxStepPages; ++i)
        length = nextPageLength (length);
    CHECK (length == kStepsPerPage); // le cycle repasse par toutes les pages
}

TEST_CASE ("Toggling a step sets and clears a sample trig", "[core][session][edit]")
{
    model::Project project;
    const int track = kNumTracks - 1;
    const int step = model::kMaxSteps - 1;

    CHECK (toggleTrig (project, kRef, track, step));
    CHECK (hasTrig (project, kRef, track, step));
    CHECK (project.pattern (0, 0).step (track, step).trig == model::TrigType::Sample);

    project.editPattern (0, 0).step (track, step).setLock (model::ParamId::Pitch, 5.0f);
    CHECK_FALSE (toggleTrig (project, kRef, track, step));
    CHECK (project.pattern (0, 0).step (track, step).isDefault()); // p-locks enlevés avec le trig

    // Index invalides : rien ne change.
    const auto before = project;
    CHECK_FALSE (toggleTrig (project, kRef, kNumTracks, 0));
    CHECK_FALSE (toggleTrig (project, kRef, 0, model::kMaxSteps));
    CHECK_FALSE (toggleTrig (project, { model::kNumBanks, 0 }, 0, 0));
    CHECK (project == before);
}

TEST_CASE ("Playing step uses the track length", "[core][session][edit]")
{
    model::Pattern pattern;
    pattern.setLength (2 * kStepsPerPage);
    pattern.setTrackLength (1, 3);

    CHECK (playingStep (pattern, 0, -1) == -1);
    CHECK (playingStep (pattern, 0, 0) == 0);
    CHECK (playingStep (pattern, 0, kStepsPerPage + 2) == kStepsPerPage + 2);
    CHECK (playingStep (pattern, 0, 2 * kStepsPerPage) == 0);
    CHECK (playingStep (pattern, 1, 7) == 1);
    CHECK (playingStep (pattern, kNumTracks, 3) == -1);

    model::Project project;
    setPatternLength (project, kRef, 0);
    CHECK (project.pattern (0, 0).length == 1);
    setPatternLength (project, kRef, model::kMaxSteps + 5);
    CHECK (project.pattern (0, 0).length == model::kMaxSteps);
}

TEST_CASE ("Loading a sample picks a flex slot", "[core][session][edit][samples]")
{
    model::Project project;

    // Piste sans slot : premier slot libre.
    CHECK (assignFlexSample (project, kRef, 2, "C:/kit/kick.wav") == 0);
    CHECK (soundOf (project, 2).sampleSlot == 0);
    CHECK (soundOf (project, 2).machine == model::MachineType::Flex);
    CHECK (project.flexSample (0) == "C:/kit/kick.wav");

    // Même fichier sur une autre piste : même slot (pas de second chargement).
    CHECK (assignFlexSample (project, kRef, 3, "C:/kit/kick.wav") == 0);

    // La piste 2 change de son : un nouveau slot, les précédents restent dans la réserve.
    CHECK (assignFlexSample (project, kRef, 2, "C:/kit/snare.wav") == 1);
    CHECK (assignFlexSample (project, kRef, 2, "C:/kit/clap.wav") == 2);
    CHECK (project.flexSample (0) == "C:/kit/kick.wav");
    CHECK (project.flexSample (1) == "C:/kit/snare.wav");
    CHECK (project.flexSample (2) == "C:/kit/clap.wav");

    // La piste 3 rejoint le slot 2 : rien n'est effacé.
    CHECK (assignFlexSample (project, kRef, 3, "C:/kit/clap.wav") == 2);
    CHECK (project.flexSample (0) == "C:/kit/kick.wav");

    // Fichier vide ou piste invalide : refusé.
    CHECK (assignFlexSample (project, kRef, 3, "") == -1);
    CHECK (assignFlexSample (project, kRef, kNumTracks, "C:/x.wav") == -1);
}

TEST_CASE ("Loading a sample fails when every flex slot is taken", "[core][session][edit][samples]")
{
    model::Project project;

    for (int slot = 0; slot < kNumFlexSlots; ++slot)
        project.setFlexSample (slot, "C:/pool/" + std::to_string (slot) + ".wav");

    CHECK (assignFlexSample (project, kRef, 0, "C:/new.wav") == -1);
    CHECK (soundOf (project, 0).sampleSlot == -1);

    // Un fichier déjà dans la liste reste utilisable.
    CHECK (assignFlexSample (project, kRef, 0, "C:/pool/7.wav") == 7);
}

TEST_CASE ("Slot references span every bank and part", "[core][session][edit][samples]")
{
    model::Project project;
    project.setFlexSample (4, "C:/a.wav");
    project.editPart (model::kNumBanks - 1, model::kPartsPerBank - 1).track (0).sampleSlot = 4;

    CHECK (flexSlotReferenced (project, 4));
    CHECK_FALSE (flexSlotReferenced (project, 4, model::kNumBanks - 1, model::kPartsPerBank - 1, 0));

    // Une machine Static ne désigne pas un slot Flex.
    project.editPart (model::kNumBanks - 1, model::kPartsPerBank - 1).track (0).machine = model::MachineType::Static;
    CHECK_FALSE (flexSlotReferenced (project, 4));
}

TEST_CASE ("Paths round trip through UTF-8", "[core][session][edit]")
{
    const std::filesystem::path original (u8"C:/Samples/Caisse claire \u00e9t\u00e9 \u266b.wav");
    const auto utf8 = utf8FromPath (original);
    CHECK (pathFromUtf8 (utf8) == original);
    CHECK (utf8.find ("\xc3\xa9") != std::string::npos);
}

TEST_CASE ("Track mute and solo toggle independently", "[core][session]")
{
    model::Project project;

    toggleTrackMute (project, 2);
    toggleTrackSolo (project, kNumTracks - 1);
    CHECK (project.trackMix (2).mute);
    CHECK_FALSE (project.trackMix (2).solo);
    CHECK (project.trackMix (kNumTracks - 1).solo);
    CHECK_FALSE (project.trackMix (kNumTracks - 1).mute);

    toggleTrackMute (project, 2);
    toggleTrackSolo (project, kNumTracks - 1);
    CHECK_FALSE (project.trackMix (2).mute);
    CHECK_FALSE (project.trackMix (kNumTracks - 1).solo);
}

TEST_CASE ("A live machine keeps its Flex slot", "[core][session][machines]")
{
    model::Project project;
    const PatternRef ref { 0, 0 };
    const int slot = assignFlexSample (project, ref, 0, "kick.wav");
    project.editPart (0, 0).track (0).machine = model::MachineType::Thru;

    // Une autre piste charge le même fichier, puis un autre : le slot de la piste Thru reste.
    CHECK (assignFlexSample (project, ref, 1, "kick.wav") == slot);
    CHECK (assignFlexSample (project, ref, 1, "snare.wav") != slot);
    CHECK (project.flexSample (slot) == "kick.wav");

    // Charger un sample sur la piste Thru la remet en Flex.
    CHECK (assignFlexSample (project, ref, 0, "hat.wav") >= 0);
    CHECK (project.part (0, 0).track (0).machine == model::MachineType::Flex);
}

