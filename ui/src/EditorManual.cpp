#include "PluginEditor.h"

#include <BinaryData.h>

// Manuel de l'utilisateur : le PDF (docs/manuel/manuel.pdf, signets et sommaire cliquable, produit par
// tools/manuel/pdf.py) est compilé dans le plugin. Il est copié dans le dossier des réglages (DecaTrack) à la première
// demande, ou quand sa taille ne correspond plus à celle de la version installée, puis ouvert par le lecteur PDF du système.
namespace decatrack
{
    void DecaTrackEditor::openManual()
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("DecaTrack");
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
}
