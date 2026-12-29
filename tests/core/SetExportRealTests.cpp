#include "AudioFileBuilder.h"

#include <decatrack/core/external/SetExport.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/OctaCompliance.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>

using namespace decatrack;

// Aller-retour sur un vrai projet, s'il est donné (lu seulement) : DECATRACK_SET_PROJECT = dossier d'un
// projet d'un Set. Import, export dans un dossier temporaire, réimport : la liste de ce qui change.
TEST_CASE ("Set export: a real project survives the round trip when available")
{
    const char* folder = std::getenv ("DECATRACK_SET_PROJECT");

    if (folder == nullptr)
        SKIP ("no project given");

    external::ImportOptions options;
    options.octatrack = true;
    const auto first = external::importProject (folder, options);
    REQUIRE (first.ok());

    auto project = first.project;
    test::TempDir out { "set-real" };
    const auto exported = external::exportSet (project, out.path());

    if (exported.error == external::SetExportError::NotCompliant)
        SKIP ("imported project is not compliant");

    REQUIRE (exported.ok());
    const auto second = external::importProject (exported.projectFolder, options);
    REQUIRE (second.ok());

    std::map<std::string, int> differences;
    const auto& a = first.project;
    const auto& b = second.project;
    int trigs = 0;

    for (int bank = 0; bank < model::kNumBanks; ++bank)
    {
        unsigned usedParts = 0;

        for (int p = 0; p < model::kPatternsPerBank; ++p)
        {
            const auto& x = a.pattern (bank, p);
            const auto& y = b.pattern (bank, p);
            bool used = false;

            for (int t = 0; t < model::kOctaAudioTracks; ++t)
                for (int s = 0; s < model::kMaxSteps; ++s)
                {
                    const auto& u = x.step (t, s);
                    const auto& v = y.step (t, s);
                    used = used || u.isActive();
                    trigs += u.isActive() ? 1 : 0;

                    differences["trig type"] += u.trig != v.trig ? 1 : 0;

                    differences["record trig"] += u.record != v.record ? 1 : 0;
                    differences["condition"] += ! (u.condition == v.condition) ? 1 : 0;
                    differences["micro-timing"] += u.microTiming != v.microTiming ? 1 : 0;
                    differences["slide / one-shot"] += u.slide != v.slide || u.oneShot != v.oneShot ? 1 : 0;

                    for (int id = 0; id < model::kNumTrackParams; ++id)
                    {
                        const auto param = static_cast<model::ParamId> (id);
                        const auto* l = u.findLock (param);
                        const auto* r = v.findLock (param);

                        if ((l == nullptr) != (r == nullptr))
                            differences["lock " + std::string (model::paramInfo (param).name) + (l != nullptr ? " lost" : " added")] += 1;
                        else if (l != nullptr && std::abs (l->value - r->value) > 0.02f * std::max (1.0f, std::abs (l->value)))
                            differences["lock " + std::string (model::paramInfo (param).name) + " changed"] += 1;
                    }
                }

            if (used)
            {
                usedParts |= 1u << x.partIndex;
                differences["pattern length"] += x.length != y.length ? 1 : 0;
                differences["pattern scale"] += x.scale != y.scale ? 1 : 0;

                for (int t = 0; t < model::kOctaAudioTracks; ++t)
                {
                    differences["track length"] += x.trackLength (t) != y.trackLength (t) ? 1 : 0;
                    differences["track swing"] += x.trackSwing (t) != y.trackSwing (t) ? 1 : 0;
                }
            }
        }

        for (int p = 0; p < model::kPartsPerBank; ++p)
        {
            if ((usedParts >> p & 1u) == 0)
                continue;

            for (int t = 0; t < model::kOctaAudioTracks; ++t)
            {
                const auto& x = a.part (bank, p).track (t);
                const auto& y = b.part (bank, p).track (t);
                differences["machine"] += x.machine != y.machine ? 1 : 0;
                differences["sample slot"] += model::usesSampleFile (x.machine) && x.sampleSlot >= 0 && x.sampleSlot != y.sampleSlot ? 1 : 0;

                for (int id = 0; id < model::kNumTrackParams; ++id)
                {
                    const auto param = static_cast<model::ParamId> (id);
                    const float l = x.param (param), r = y.param (param);

                    if (std::abs (l - r) > 0.02f * std::max (1.0f, std::abs (l)))
                        differences["part " + std::string (model::paramInfo (param).name)] += 1;
                }
            }
        }
    }

    std::cout << folder << "\n  trigs " << trigs << ", samples " << exported.report.samples << " (converted "
              << exported.report.converted << ")\n";

    for (const auto& [what, count] : differences)
        if (count > 0)
            std::cout << "  " << what << " : " << count << "\n";

    std::cout << exported.report.text() << std::endl;
}
