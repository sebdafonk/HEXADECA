#include "PluginEditor.h"
#include "PluginProcessor.h"

// Banks, patterns, parts et chaînes (module 2.8) : pattern montré, saisie d'une chaîne,
// copier / effacer / coller. Apparence des touches d'une chaîne : EditorBankLooks.cpp.
namespace decatrack
{
    namespace
    {
        juce::String text (const std::string& s) { return juce::String (s); }
        juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

        constexpr int kChainShown = 6; // entrées d'une chaîne visibles à l'écran
    }

    session::PatternRef DecaTrackEditor::editRef() const { return session::refOfId (shownPattern); }

    // Pattern montré et édité : en lecture celui que le séquenceur joue, sinon celui qui est choisi.
    void DecaTrackEditor::updateShownPattern()
    {
        const int id = playing ? playingPattern : project.selection.pattern;

        if (id == shownPattern || ! model::isValidPatternId (id))
            return;

        shownPattern = id;
        lockStep = -1;

        stepPage = juce::jlimit (0, session::stepPageCount (trackLength()) - 1, stepPage);
        refreshSample();
        repaint();
    }

    bool DecaTrackEditor::chaining() const { return stepMode == StepMode::Chain; }

    // Choisir le mode actif revient à TRIG ; quitter la saisie d'une chaîne la valide.
    void DecaTrackEditor::setStepMode (StepMode mode)
    {
        const auto next = mode == stepMode ? StepMode::Trig : mode;
        const bool leavingChain = chaining() && next != StepMode::Chain;

        if (leavingChain)
            applyChainDraft();

        // Le pas sélectionné reste entre TRIG, CHROM, SLICE, SLOT (qui lui donnent une hauteur, une slice, un sample) et REC.
        const auto keepsStep = [] (StepMode m)
        {
            return m == StepMode::Trig || m == StepMode::Chrom || m == StepMode::Slice || m == StepMode::Slots || m == StepMode::SlotPads || m == StepMode::Record
                   || m == StepMode::Velocities || m == StepMode::Retrigs;
        };

        if (! (keepsStep (stepMode) && keepsStep (next)))
            lockStep = -1;

        releasePlayedKey();
        closeBrowser();

        // PTN et BANK : la bank du pattern choisi ; de l'une à l'autre, la bank prise est gardée.
        if ((next == StepMode::PickPattern || next == StepMode::PickBank) && ! picking())
            viewedBank = model::bankOfId (project.selection.pattern);

        if (next != StepMode::Slice)
            sliceEditor = false;

        stepMode = next;
        showRecordPage (next == StepMode::Record);

        if (next == StepMode::Slots || next == StepMode::SlotPads)
            slotPage = juce::jmax (0, currentSlot()) / slotPageSize();

        if (next == StepMode::Chain)
            viewedBank = model::bankOfId (shownPattern);

        // En mode scène, la ligne d'état garde l'invite de la scène : pas de message.
        if (next == StepMode::Trig && ! leavingChain)
            showMessage ("TRACKS");
        else if (next != StepMode::Trig)
            showMessage ({}); // l'invite du mode s'affiche
    }

    void DecaTrackEditor::pressPickKey (int key)
    {
        if (stepMode == StepMode::PickBank)
        {
            viewedBank = juce::jlimit (0, model::kNumBanks - 1, key);
            showMessage ({}); // l'invite dit la bank prise
            return;
        }

        const int id = model::patternId (viewedBank, key);
        setStepMode (StepMode::Trig);
        choosePattern (id); // après : son message remplace « TRIG »
    }

    void DecaTrackEditor::cancelBankMode()
    {
        chainDraft.clear();
        stepMode = StepMode::Trig;
        showMessage ("TRIG");
    }

    void DecaTrackEditor::applyChainDraft()
    {
        if (chainDraft.empty())
            return;

        processor.selectPattern ({ chainDraft.front(), chainDraft });
        const auto what = chainDraft.size() > 1 ? "CHAIN " + text (session::formatChain (chainDraft, kChainShown))
                                                : "PTN " + text (session::patternName (chainDraft.front()));
        chainDraft.clear();
        refreshProject();
        showMessage (what);
    }

    bool DecaTrackEditor::removeLastChainEntry()
    {
        if (! chaining())
            return false;

        if (! chainDraft.empty())
            chainDraft.pop_back();

        showMessage ({});
        return true;
    }

    void DecaTrackEditor::stopChain()
    {
        chainDraft.clear();

        if (chaining())
            stepMode = StepMode::Trig;

        processor.selectPattern ({ shownPattern, {} });
        refreshProject();
        showMessage ("CHAIN OFF");
    }

    void DecaTrackEditor::pressChainStep (int key)
    {
        if ((int) chainDraft.size() < model::kMaxChainLength)
            chainDraft.push_back (model::patternId (viewedBank, key));

        showMessage ({});
    }

    // ---- Maj + transport : copier, effacer, coller -------------------------------------------------

    void DecaTrackEditor::transportClipboard (int action)
    {
        if (inSceneMode())
            editSceneClipboard (action);
        else if (lockStep >= 0)
            editStepClipboard (action);
        else
            editClipboard (action);
    }

    void DecaTrackEditor::editStepClipboard (int action)
    {
        const int track = selectedTrack;
        const int step = lockStep;

        if (step < 0)
            return;

        const auto ref = editRef();
        const auto name = "T" + std::to_string (track + 1) + " P" + std::to_string (step + 1);

        if (action == 0) // copier
        {
            session::copyStep (project, ref, track, step, clipboard);
            showMessage ("COPIED " + text (name));
            return;
        }

        const bool paste = action == 2;

        if (paste && ! clipboard.step)
        {
            showMessage (utf8 ("No step to paste"));
            return;
        }

        processor.editProject ((paste ? "Paste " : "Clear ") + name, [&] (model::Project& p)
        {
            if (paste)
                session::pasteStep (p, ref, track, step, clipboard);
            else
                session::clearStep (p, ref, track, step);
        });

        refreshProject();
        refreshSample(); // le pas collé peut avoir un verrou de sample
        showMessage ((paste ? "PASTED " : "CLEARED ") + text (name));
    }

    void DecaTrackEditor::editClipboard (int action, bool onPart)
    {
        const auto ref = editRef();
        const int part = pattern().partIndex;
        const auto name = onPart ? "PART " + std::to_string (part + 1) : session::patternName (shownPattern);

        if (action == 0) // copier
        {
            if (onPart)
                session::copyPart (project, ref.bank, part, clipboard);
            else
                session::copyPattern (project, ref, clipboard);

            showMessage ("COPIED " + text (name));
            return;
        }

        const bool paste = action == 2;

        if (paste && (onPart ? ! clipboard.part.has_value() : ! clipboard.pattern.has_value()))
        {
            showMessage (utf8 ("Nothing to paste"));
            return;
        }

        // Mode Octatrack : un collage qui mettrait une machine non permise est refusé en entier.
        if (paste && refuseContent (onPart ? session::pastePartBlocker (project, ref.bank, part, clipboard)
                                           : session::pastePatternBlocker (project, ref, clipboard),
                                    "NOT PASTED"))
            return;

        lockStep = -1;
        processor.editProject ((paste ? "Paste " : "Clear ") + name, [&] (model::Project& p)
        {
            if (paste)
                onPart ? session::pastePart (p, ref.bank, part, clipboard) : session::pastePattern (p, ref, clipboard);
            else
                onPart ? session::clearPart (p, ref.bank, part) : session::clearPattern (p, ref);
        });

        refreshProject();
        refreshSample();
        showMessage ((paste ? "PASTED " : "CLEARED ") + text (name));
    }
}
