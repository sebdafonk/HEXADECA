#include "PluginEditor.h"
#include "PanelAssets.h"
#include "PluginProcessor.h"
#include "MidiExportKey.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/model/TrigCondition.h>
#include <decatrack/core/session/TrigEditing.h>

// Les deux interfaces (grille, façade matérielle) : bascule à chaud, et les menus qu'elles partagent
// (pattern, part, type des effets). Le moteur est dans le processeur : le son n'est pas touché.
namespace decatrack
{
    // Les deux vues partagent la façade : seule la cuvette change (pads, ou séquenceur de la grille).
    void DecaTrackEditor::setHardwarePanel (bool hardware)
    {
        hardwarePanel = hardware;
        cancelStepHolds();
        ui::setAccent (juce::Colour::fromString (processor.getSettings().accentColour()));
        ui::setLightMetal (processor.getSettings().lightMetal());
        midiExport->hardware = true;
        midiExport->moveTo (ui::HardwareView::midiKeyBounds(), scale);
        hardwareView->syncDeck();
        repaint();
    }

    void DecaTrackEditor::setTrackLevel (int track, float knob, std::uint64_t mergeId)
    {
        const float db = session::knobToLevelDb (juce::jlimit (0.0f, 1.0f, knob));
        processor.editProject ("Level T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            auto mix = p.trackMix (track);
            mix.setLevelDb (db);
            p.setTrackMix (track, mix);
        }, mergeId);
        refreshProject();
        showMessage ("T" + juce::String (track + 1) + " " + juce::String (session::formatLevelDb (db)));
    }

    void DecaTrackEditor::showConditionMenu (juce::Rectangle<float> screenBounds)
    {
        const int step = lockStep;
        const int track = selectedTrack;

        if (step < 0 || ! pattern().step (track, step).hasTrig())
        {
            showMessage (step < 0 ? "RIGHT-CLICK A STEP" : "P" + juce::String (step + 1) + " HAS NO TRIG");
            return;
        }

        const auto current = pattern().step (track, step).condition;
        juce::PopupMenu menu;
        menu.addSectionHeader ("Condition of step " + juce::String (step + 1));

        for (int i = 0; model::conditionChoiceIndex (model::conditionChoice (i)) == i; ++i) // index borné à la liste
        {
            const auto choice = model::conditionChoice (i);
            menu.addItem (i + 1, choice.isNone() ? juce::String ("None") : juce::String (session::formatCondition (choice)).replace ("COND ", ""),
                          true, choice == current);
        }

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());
        const auto ref = editRef();

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, ref, track, step] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            safe->processor.editProject ("Condition T" + std::to_string (track + 1), [&] (model::Project& p)
            {
                session::setStepCondition (p, ref, track, step, model::conditionChoice (item - 1));
            });
            safe->refreshProject();
            safe->repaint();
        });
    }

    void DecaTrackEditor::toggleCue (int track)
    {
        processor.editProject ("Cue T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            auto mix = p.trackMix (track);
            mix.cue = ! mix.cue;
            p.setTrackMix (track, mix);
        });
        refreshProject();
        showMessage ("T" + juce::String (track + 1) + (project.trackMix (track).cue ? " CUE" : " CUE OFF"));
    }

    void DecaTrackEditor::showPatternMenu (juce::Rectangle<float> screenBounds)
    {
        juce::PopupMenu menu;
        const int shown = shownPattern;

        for (int bank = 0; bank < model::kNumBanks; ++bank)
        {
            juce::PopupMenu patterns;

            for (int i = 0; i < model::kPatternsPerBank; ++i)
            {
                const int id = model::patternId (bank, i);
                const auto name = juce::String (session::patternName (id))
                                  + (session::patternHasTrigs (project, id) ? "  *" : "");
                patterns.addItem (id + 1, name, true, id == shown);
            }

            menu.addSubMenu ("Bank " + juce::String (session::bankName (bank))
                                 + (session::bankHasTrigs (project, bank) ? "  *" : ""),
                             patterns, true, nullptr, bank == model::bankOfId (shown));
        }

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            safe->choosePattern (item - 1);
        });
    }

    void DecaTrackEditor::choosePattern (int id)
    {
        processor.selectPattern ({ id, {} });
        lockStep = -1;
        refreshProject();
        const auto name = juce::String (session::patternName (id));
        showMessage (playing && id != shownPattern ? name + " at pattern end" : "PTN " + name);
    }

    void DecaTrackEditor::choosePart (int part)
    {
        const auto ref = editRef();
        processor.editProject ("Part", [&] (model::Project& p) { session::setPatternPart (p, ref, part); });
        refreshProject();
        refreshSample();
        showMessage ("PART " + juce::String (part + 1));
    }

    // La part jouée par le pattern montré : la choisir (* : changée depuis son dernier SAVE), la
    // mémoriser, la recharger, la copier, coller ou effacer.
    void DecaTrackEditor::showPartMenu (juce::Rectangle<float> screenBounds)
    {
        enum Item { kCopy = 1, kClear, kPaste, kSave, kReload, kFirstPart }; // copier, effacer, coller : editClipboard

        const auto ref = editRef();
        const int part = pattern().partIndex;
        const auto name = "part " + juce::String (part + 1);

        juce::PopupMenu menu;
        menu.addSectionHeader ("Part played by this pattern");

        for (int p = 0; p < model::kPartsPerBank; ++p)
            menu.addItem (kFirstPart + p, "Part " + juce::String (p + 1) + (session::partModified (project, ref.bank, p) ? "  *" : ""),
                          true, p == part);

        menu.addSeparator();
        menu.addItem (kSave, "Save " + name);
        menu.addItem (kReload, "Reload " + name, session::partSaved (project, ref.bank, part));
        menu.addSeparator();
        menu.addItem (kCopy, "Copy " + name);
        menu.addItem (kPaste, "Paste part", clipboard.part.has_value());
        menu.addItem (kClear, "Clear " + name);

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            if (item >= kFirstPart)
                safe->choosePart (item - kFirstPart);
            else if (item == kSave)
                safe->pressSavePart();
            else if (item == kReload)
                safe->pressReloadPart();
            else
                safe->editClipboard (item - 1, true);

            safe->repaint();
        });
    }

    // Liste EFFECT d'un slot : FX1 propose aussi le filtre et l'EQ.
    void DecaTrackEditor::showFxTypeMenu (int slot, juce::Rectangle<float> screenBounds)
    {
        if (model::isMidiMachine (sound (selectedTrack).machine))
            return; // FX1 / FX2 sont CTRL1 / CTRL2 : pas d'effets audio sur une piste MIDI
        const int track = selectedTrack;
        const auto ref = editRef();
        const auto id = model::fxTypeParam (slot);
        const int current = slot == 0 ? session::fx1Choice (sound (track)) : (int) paramValue (id);

        juce::PopupMenu menu;
        menu.addSectionHeader ("FX" + juce::String (slot + 1));
        int greyed = 1000; // identifiants des effets pas encore là : jamais choisis

        for (const auto& choice : session::fxList (slot))
        {
            if (choice.value < 0)
                menu.addItem (greyed++, choice.missing, false, false);
            else
                menu.addItem (choice.value + 1, juce::String (session::formatParam (id, (float) choice.value)), true,
                              choice.value == current);
        }

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, ref, track, slot, id] (int item)
        {
            if (safe == nullptr || item == 0 || item > 1000)
                return;

            const int value = item - 1;
            safe->processor.editProject ("FX" + std::to_string (slot + 1) + " T" + std::to_string (track + 1), [&] (model::Project& p)
            {
                auto& sound = p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track);

                if (slot == 0)
                    session::chooseFx1 (sound, value);
                else
                    session::setFxType (sound, slot, (float) value);
            });
            safe->refreshProject();
            safe->page = slot == 0 ? safe->fx1Page() : session::kFx1Page + slot;
            safe->repaint();
        });
    }
}
