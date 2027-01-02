#include "UserSettings.h"

#include <decatrack/core/Constants.h>

namespace decatrack
{
    namespace
    {
        constexpr const char* kWidthKey = "editorWidth";
        constexpr const char* kFoldersKey = "sampleFolders"; // un chemin par ligne

        const char* folderKey (UserSettings::Chooser chooser) noexcept
        {
            switch (chooser)
            {
                case UserSettings::Chooser::ImportProject: return "lastImportFolder";
                case UserSettings::Chooser::ImportAudio:   return "lastAudioFolder";
                case UserSettings::Chooser::Browser:       return "browserFolder";
                case UserSettings::Chooser::Export:        return "lastExportFolder";
                case UserSettings::Chooser::SampleFolder:  break;
            }

            return "lastSearchFolder";
        }

        juce::PropertiesFile::Options settingsOptions()
        {
            juce::PropertiesFile::Options options;
            options.applicationName = "DecaTrack-user"; // dossier gardé après le renommage en HEXADECA (réglages déjà là)
            options.filenameSuffix = ".settings";
            options.folderName = "DecaTrack";
            options.osxLibrarySubFolder = "Application Support";
            options.millisecondsBeforeSaving = -1; // enregistré à la demande
            return options;
        }
    }

    UserSettings::UserSettings() : file (settingsOptions()) {}

    int UserSettings::editorWidth()
    {
        file.reload();
        return file.getIntValue (kWidthKey);
    }

    void UserSettings::setEditorWidth (int width)
    {
        if (width > 0)
            write (kWidthKey, width);
    }

    juce::StringArray UserSettings::sampleFolders()
    {
        file.reload();
        auto folders = juce::StringArray::fromLines (file.getValue (kFoldersKey));
        folders.removeEmptyStrings();
        return folders;
    }

    void UserSettings::addSampleFolder (const juce::String& folder)
    {
        auto folders = sampleFolders();
        folders.addIfNotAlreadyThere (folder, true);
        write (kFoldersKey, folders.joinIntoString ("\n"));
    }

    void UserSettings::removeSampleFolder (const juce::String& folder)
    {
        auto folders = sampleFolders();
        folders.removeString (folder, true);
        write (kFoldersKey, folders.joinIntoString ("\n"));
    }

    juce::File UserSettings::lastFolder (Chooser chooser, const juce::File& fallback)
    {
        file.reload();
        const auto path = file.getValue (folderKey (chooser));

        if (juce::File::isAbsolutePath (path) && juce::File (path).isDirectory())
            return juce::File (path);

        return fallback; // jamais choisi, ou dossier disparu
    }

    void UserSettings::setLastFolder (Chooser chooser, const juce::File& folder)
    {
        write (folderKey (chooser), folder.getFullPathName());
    }

    juce::File UserSettings::presetLibrary()
    {
        file.reload();
        const auto path = file.getValue ("presetLibrary");

        if (juce::File::isAbsolutePath (path))
            return juce::File (path);

        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("HEXADECA/Library");
    }

    void UserSettings::setPresetLibrary (const juce::File& folder) { write ("presetLibrary", folder.getFullPathName()); }

    float UserSettings::previewLevel()
    {
        file.reload();
        return static_cast<float> (file.getDoubleValue ("previewLevel", -6.0));
    }

    void UserSettings::setPreviewLevel (float db) { write ("previewLevel", db); }

    bool UserSettings::previewCue()
    {
        file.reload();
        return file.getBoolValue ("previewCue");
    }

    void UserSettings::setPreviewCue (bool cue) { write ("previewCue", cue); }

    bool UserSettings::previewAuto()
    {
        file.reload();
        return file.getBoolValue ("previewAuto", true);
    }

    void UserSettings::setPreviewAuto (bool play) { write ("previewAuto", play); }

    bool UserSettings::fire()
    {
        file.reload();
        return file.getBoolValue ("akaiFire");
    }

    void UserSettings::setFire (bool on) { write ("akaiFire", on); }

    bool UserSettings::slMk3()
    {
        file.reload();
        return file.getBoolValue ("slMk3");
    }

    void UserSettings::setSlMk3 (bool on) { write ("slMk3", on); }

    bool UserSettings::metronome()
    {
        file.reload();
        return file.getBoolValue ("metronome");
    }

    void UserSettings::setMetronome (bool enabled) { write ("metronome", enabled); }

    int UserSettings::countInBars()
    {
        file.reload();
        return file.getIntValue ("countInBars");
    }

    void UserSettings::setCountInBars (int bars) { write ("countInBars", bars); }

    int UserSettings::keyboardChannel()
    {
        file.reload();
        const int channel = file.getIntValue ("keyboardChannel");
        return channel <= kNumMidiChannels ? 0 : channel; // un canal commun d'avant est devenu l'AUTO CHANNEL
    }

    int UserSettings::autoChannel()
    {
        file.reload();
        const int former = file.getIntValue ("keyboardChannel");

        if (! file.containsKey ("autoChannel") && former >= 1 && former <= kNumMidiChannels)
            return former;

        return file.getIntValue ("autoChannel", juce::jmin (kNumTracks + 1, kNumMidiChannels));
    }

    void UserSettings::setAutoChannel (int channel) { write ("autoChannel", channel); }

    void UserSettings::setKeyboardChannel (int channel) { write ("keyboardChannel", channel); }

    bool UserSettings::recordQuantize()
    {
        file.reload();
        return file.getBoolValue ("recordQuantize", true);
    }

    void UserSettings::setRecordQuantize (bool quantize) { write ("recordQuantize", quantize); }

    bool UserSettings::startOnGrid()
    {
        file.reload();
        return file.getBoolValue ("startOnGrid", false);
    }

    void UserSettings::setStartOnGrid (bool grid) { write ("startOnGrid", grid); }

    juce::String UserSettings::accentColour()
    {
        file.reload();
        return file.getValue ("accentColour", "ffffab45");
    }

    void UserSettings::setAccentColour (const juce::String& argb) { write ("accentColour", argb); }

    bool UserSettings::lightMetal()
    {
        file.reload();
        return file.getBoolValue ("lightMetal", false);
    }

    void UserSettings::setLightMetal (bool light) { write ("lightMetal", light); }

    void UserSettings::write (const char* key, const juce::var& value)
    {
        file.reload();
        file.setValue (key, value);

        if (! file.saveIfNeeded())
            juce::Logger::writeToLog ("HEXADECA : reglages non enregistres.");
    }
}
