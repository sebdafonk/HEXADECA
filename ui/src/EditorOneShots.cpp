#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/TrigEditing.h>

// Trigless trigs et one-shots (module 2d) : pose sur les pas choisis, réarmement.
namespace decatrack
{
    void DecaTrackEditor::toggleTrigless (bool shift)
    {
        if (lockStep < 0 || ! pattern().step (selectedTrack, lockStep).hasTrig())
        {
            showMessage (lockStep < 0 ? "RIGHT-CLICK A STEP" : "NO TRIG ON THIS STEP");
            return;
        }

        const int track = selectedTrack;
        const auto& step = pattern().step (track, lockStep);
        // Sur un trigless trig : retour au trig Sample, ou (Maj) trigless lock s'il a des p-locks.
        const auto type = step.trig != model::TrigType::Trigless ? model::TrigType::Trigless
                          : shift && ! step.locks.empty()        ? model::TrigType::Lock
                                                                 : model::TrigType::Sample;
        const auto ref = editRef();
        const auto steps = selectedSteps();

        processor.editProject ("Trigless T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            forEachStep (steps, [&] (int s) { session::setStepTrigType (p, ref, track, s, type); });
        });
        refreshProject();
        showMessage (type == model::TrigType::Trigless ? "TRIGLESS TRIG"
                     : type == model::TrigType::Lock   ? "TRIGLESS LOCK" : "SAMPLE TRIG");
    }

    void DecaTrackEditor::toggleOneShot()
    {
        if (lockStep < 0)
        {
            showMessage ("RIGHT-CLICK A STEP");
            return;
        }

        const int track = selectedTrack;
        const auto& step = pattern().step (track, lockStep);
        // Trig d'enregistrement : en mode REC TRIGS, ou quand le pas n'a pas de trig Sample.
        const bool record = step.record && (stepMode == StepMode::Record || step.trig != model::TrigType::Sample);

        if (! record && step.trig != model::TrigType::Sample)
        {
            showMessage ("ONE-SHOT: SAMPLE OR REC TRIG");
            return;
        }

        const bool once = ! (record ? step.recordOneShot : step.oneShot);
        const auto ref = editRef();
        const auto steps = selectedSteps();

        processor.editProject ("One-shot T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            forEachStep (steps, [&] (int s) { session::setStepOneShot (p, ref, track, s, record, once); });
        });
        refreshProject();
        showMessage (juce::String (record ? "REC ONE-SHOT " : "ONE-SHOT ") + (once ? "ON" : "OFF"));
    }

    void DecaTrackEditor::armOneShots (bool arm, bool allTracks)
    {
        auto& engine = processor.getEngine();
        const auto tracks = allTracks ? ~0u : 1u << selectedTrack;

        if (arm)
            engine.armOneShots (tracks);
        else
            engine.disarmOneShots (tracks);

        showMessage (juce::String (arm ? "ARM " : "DISARM ")
                     + (allTracks ? juce::String ("ALL ONE-SHOTS") : "ONE-SHOTS T" + juce::String (selectedTrack + 1)));
        refreshOneShots();
    }

    void DecaTrackEditor::showOneShotMenu (juce::Rectangle<float> screenBounds)
    {
        enum Item { kArmTrack = 1, kDisarmTrack, kArmAll, kDisarmAll };
        const auto track = "T" + juce::String (selectedTrack + 1);

        juce::PopupMenu menu;
        menu.addSectionHeader ("One-shot trigs");
        menu.addItem (kArmTrack, "Arm one-shots of " + track);
        menu.addItem (kDisarmTrack, "Disarm one-shots of " + track);
        menu.addSeparator();
        menu.addItem (kArmAll, "Arm all one-shots (Stop while stopped)");
        menu.addItem (kDisarmAll, "Disarm all one-shots");

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            safe->armOneShots (item == kArmTrack || item == kArmAll, item >= kArmAll);
        });
    }

    void DecaTrackEditor::refreshOneShots()
    {
        const auto& engine = processor.getEngine();
        const auto play = engine.spentOneShots(), record = engine.spentRecordOneShots();

        if (play == spentOneShots && record == spentRecordOneShots)
            return;

        spentOneShots = play;
        spentRecordOneShots = record;
        repaint();
    }
}
