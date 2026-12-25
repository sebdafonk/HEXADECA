#include <decatrack/core/session/FileBrowser.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <cwctype>
#include <system_error>

namespace decatrack::session
{
    namespace
    {
        std::wstring lower (std::wstring text)
        {
            for (auto& c : text)
                c = static_cast<wchar_t> (std::towlower (c));

            return text;
        }

        bool isDigit (wchar_t c) noexcept { return c >= L'0' && c <= L'9'; }

        // Ordre « naturel » : les suites de chiffres se comparent par leur valeur.
        bool naturalLess (const std::wstring& a, const std::wstring& b) noexcept
        {
            std::size_t i = 0, j = 0;

            while (i < a.size() && j < b.size())
            {
                if (isDigit (a[i]) && isDigit (b[j]))
                {
                    while (i < a.size() && a[i] == L'0')
                        ++i;

                    while (j < b.size() && b[j] == L'0')
                        ++j;

                    std::size_t endA = i, endB = j;

                    while (endA < a.size() && isDigit (a[endA]))
                        ++endA;

                    while (endB < b.size() && isDigit (b[endB]))
                        ++endB;

                    if (endA - i != endB - j)
                        return endA - i < endB - j;

                    for (; i < endA; ++i, ++j)
                        if (a[i] != b[j])
                            return a[i] < b[j];
                }
                else if (a[i] != b[j])
                    return a[i] < b[j];
                else
                {
                    ++i;
                    ++j;
                }
            }

            return a.size() - i < b.size() - j;
        }
    }

    bool isBrowsableAudioFile (const std::filesystem::path& file)
    {
        const auto extension = lower (file.extension().wstring());

        for (const auto* known : { L".wav", L".wave", L".aif", L".aiff", L".aifc", L".rx2" })
            if (extension == known)
                return true;

        return false;
    }

    std::vector<BrowserEntry> listFolder (const std::filesystem::path& folder)
    {
        struct Sorted
        {
            std::wstring key;
            BrowserEntry entry;
        };

        std::vector<Sorted> found;
        std::error_code error;

        for (std::filesystem::directory_iterator it (folder, std::filesystem::directory_options::skip_permission_denied, error), end;
             ! error && it != end; it.increment (error))
        {
            const auto name = it->path().filename().wstring();

            if (name.empty() || name.front() == L'.' || name.front() == L'$')
                continue;

            std::error_code kind;
            const bool isFolder = it->is_directory (kind);

            if (! isFolder && ! (isBrowsableAudioFile (it->path()) && it->is_regular_file (kind)))
                continue;

            found.push_back ({ lower (name), { it->path(), utf8FromPath (it->path().filename()), isFolder } });
        }

        std::sort (found.begin(), found.end(), [] (const Sorted& a, const Sorted& b)
        {
            return a.entry.folder != b.entry.folder ? a.entry.folder : naturalLess (a.key, b.key);
        });

        std::vector<BrowserEntry> entries;
        entries.reserve (found.size());

        for (auto& item : found)
            entries.push_back (std::move (item.entry));

        return entries;
    }

    std::optional<FileDetails> readFileDetails (const std::filesystem::path& file)
    {
        sample::FileByteSource source;

        if (! source.open (file))
            return std::nullopt;

        const auto info = sample::parseAudioFile (source);

        if (! info.valid)
            return std::nullopt;

        return FileDetails { static_cast<double> (info.numFrames) / info.sampleRate, info.sampleRate, info.numChannels };
    }
}
