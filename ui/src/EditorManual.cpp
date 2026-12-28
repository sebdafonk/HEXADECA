#include "PluginEditor.h"

#include <BinaryData.h>

// Manuel de l'utilisateur : le PDF (docs/manuel/manuel.pdf, signets et sommaire cliquable, produit par
// tools/manuel/pdf.py) est compilé dans le plugin. Il est copié dans le dossier des réglages (DecaTrack) à la première
// demande, ou quand sa taille ne correspond plus à celle de la version installée, puis ouvert par le lecteur PDF du système.
namespace decatrack
{
    void DecaTrackEditor::openManual()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

       #if JUCE_MAC
        folder = folder.getChildFile ("Application Support"); // JUCE rend ~/Library
       #endif

        folder = folder.getChildFile ("DecaTrack");
        const auto file = folder.getChildFile ("HEXADECA-manual.pdf");
        const auto size = (juce::int64) BinaryData::manuel_pdfSize;

        if (! file.existsAsFile() || file.getSize() != size)
            if (! folder.createDirectory() || ! file.replaceWithData (BinaryData::manuel_pdf, (size_t) size))
            {
                showMessage ("MANUAL: CANNOT WRITE THE FILE");
                return;
            }

        showMessage (file.startAsProcess() ? "OPENING THE MANUAL" : "NO PDF VIEWER FOUND");
    }

    // Touche Donate de la façade : la page de dons, dans le navigateur du système. Rien n'est envoyé par le plugin.
    void DecaTrackEditor::openDonatePage()
    {
        showMessage (juce::URL ("https://ko-fi.com/dafonk").launchInDefaultBrowser() ? "OPENING KO-FI.COM/DAFONK"
                                                                                     : "NO WEB BROWSER FOUND: KO-FI.COM/DAFONK");
    }
}
