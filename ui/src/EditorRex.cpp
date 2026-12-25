#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace decatrack
{
    // ---- Boucles REX2 : proposer de poser les slices en trigs --------------------------------------

    void DecaTrackEditor::offerRexTrigs (session::PatternRef ref, std::vector<RexOffer> offers)
    {
        juce::String text, tracks;
        bool replaces = false;
        const auto current = processor.getEngine().project();

        for (const auto& offer : offers)
        {
            const auto name = "T" + juce::String (offer.track + 1);
            tracks << (tracks.isEmpty() ? "" : ", ") << name;
            replaces = replaces || session::trackHasTrigs (current, ref, offer.track);
            text << name << " : " << offer.slices << " slices, " << juce::String (offer.bpm, 1) << " BPM, "
                 << offer.placement.steps << " steps";

            if (offer.droppedSlices > 0)
                text << " (" << offer.droppedSlices << " slices over the limit joined to the last one)";

            text << "\n";
        }

        text << "\nPlace the slices as trigs on " << tracks << " ?";

        if (replaces)
            text << "\nThe existing trigs of these tracks will be replaced.";

        const auto options = juce::MessageBoxOptions()
                                 .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                 .withTitle ("REX loop")
                                 .withMessage (text)
                                 .withButton ("Place trigs", 1)
                                 .withButton ("Sample only", 0)
                                 .withAssociatedComponent (this);
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        juce::AlertWindow::showAsync (options, [safe, ref, offers = std::move (offers), tracks] (int result)
        {
            if (safe == nullptr || result != 1)
                return;

            safe->processor.editProject ("REX trigs " + tracks.toStdString(), [&] (model::Project& p)
            {
                for (const auto& offer : offers)
                    session::applyRexTrigs (p, ref, offer.track, offer.placement);
            });

            safe->refreshProject();
            safe->showMessage ("Trigs placed on " + tracks);
        });
    }
}
