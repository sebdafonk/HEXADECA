#include "RecentImports.h"

namespace decatrack
{
    namespace
    {
        juce::PropertiesFile::Options settingsOptions()
        {
            juce::PropertiesFile::Options options;
            options.applicationName = "DecaTrack-recent";
            options.filenameSuffix = ".settings";
            options.folderName = "DecaTrack";
            options.osxLibrarySubFolder = "Application Support";
            options.millisecondsBeforeSaving = -1; // enregistré à la demande
            return options;
        }

        juce::String key (const char* name, int index) { return juce::String (name) + juce::String (index); }
    }

    RecentImports::RecentImports() : file (settingsOptions()) {}

    std::vector<RecentImports::Entry> RecentImports::entries()
    {
        file.reload();
        std::vector<Entry> list;

        for (int i = 0; i < kMaxEntries; ++i)
        {
            const auto folder = file.getValue (key ("folder", i));

            if (folder.isEmpty())
                break;

            Entry entry;
            entry.folder = juce::File (folder);

            if (const auto audio = file.getValue (key ("audio", i)); audio.isNotEmpty())
                entry.audioFolder = juce::File (audio);

            auto lines = juce::StringArray::fromLines (file.getValue (key ("samples", i)));

            for (int line = 0; line + 1 < lines.size(); line += 2)
                entry.samples.emplace_back (lines[line], lines[line + 1]);

            list.push_back (std::move (entry));
        }

        return list;
    }

    void RecentImports::add (const Entry& entry)
    {
        auto list = entries();
        std::erase_if (list, [&] (const Entry& e) { return e.folder == entry.folder; });
        list.insert (list.begin(), entry);

        if (static_cast<int> (list.size()) > kMaxEntries)
            list.resize (static_cast<std::size_t> (kMaxEntries));

        store (list);
    }

    void RecentImports::clear() { store ({}); }

    void RecentImports::store (const std::vector<Entry>& list)
    {
        file.reload();

        for (int i = 0; i < kMaxEntries; ++i)
        {
            file.removeValue (key ("folder", i));
            file.removeValue (key ("audio", i));
            file.removeValue (key ("samples", i));
        }

        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const int n = static_cast<int> (i);
            juce::StringArray lines;

            for (const auto& [stored, found] : list[i].samples)
            {
                lines.add (stored);
                lines.add (found);
            }

            file.setValue (key ("folder", n), list[i].folder.getFullPathName());

            if (list[i].audioFolder != juce::File())
                file.setValue (key ("audio", n), list[i].audioFolder.getFullPathName());

            file.setValue (key ("samples", n), lines.joinIntoString ("\n"));
        }

        if (! file.saveIfNeeded())
            juce::Logger::writeToLog ("HEXADECA : liste des imports recents non enregistree.");
    }
}
