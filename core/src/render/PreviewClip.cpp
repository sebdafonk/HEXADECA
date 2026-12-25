#include <decatrack/core/render/SamplePreview.h>
#include <decatrack/core/external/RexFile.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/SampleOverview.h>
#include <decatrack/core/session/RexImport.h>
#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <cmath>

// Lecture du fichier à pré-écouter (thread de chargement).
namespace decatrack::render
{
    namespace
    {
        // La boucle REX est décodée en mémoire : rien n'est écrit à côté du fichier.
        bool decodeRexClip (sample::ByteSource& source, double maxSeconds, PreviewClip& clip, std::string& error)
        {
            if (source.size() > 256u * 1024u * 1024u)
            {
                error = "REX file too large";
                return false;
            }

            std::vector<std::uint8_t> bytes (static_cast<std::size_t> (source.size()));
            external::RexLoop loop;

            if (! source.read (0, bytes.data(), bytes.size()))
            {
                error = "file missing or unreadable";
                return false;
            }

            if (! external::decodeRex (bytes, loop, error))
                return false;

            const auto frames = std::min (loop.frames(), static_cast<std::int64_t> (maxSeconds * loop.sampleRate));
            const float scale = loop.bitDepth == 24 ? 8388607.0f : 32768.0f;
            clip.audio.setSize (loop.channels, frames);
            clip.sampleRate = loop.sampleRate;
            clip.totalSeconds = loop.sampleRate > 0 ? static_cast<double> (loop.frames()) / loop.sampleRate : 0.0;

            for (int c = 0; c < loop.channels; ++c)
                for (std::int64_t f = 0; f < frames; ++f)
                    clip.audio.channel (c)[f] = static_cast<float> (loop.pcm[static_cast<std::size_t> (f * loop.channels + c)]) / scale;

            return true;
        }
    }

    std::shared_ptr<const PreviewClip> loadPreviewClip (const std::filesystem::path& file, double maxSeconds,
                                                        std::string& error)
    {
        sample::FileByteSource source;

        if (! source.open (file))
        {
            error = "file missing or unreadable";
            return nullptr;
        }

        auto clip = std::make_shared<PreviewClip>();

        if (session::isRexFile (session::utf8FromPath (file)))
        {
            if (! decodeRexClip (source, maxSeconds, *clip, error))
                return nullptr;
        }
        else
        {
            const auto info = sample::parseAudioFile (source);

            if (! info.valid)
            {
                error = info.error;
                return nullptr;
            }

            const int channels = info.numChannelsKept();
            const auto frames = std::min (info.numFrames, static_cast<std::int64_t> (maxSeconds * info.sampleRate));
            std::vector<float*> dest;
            std::vector<std::uint8_t> scratch;
            clip->audio.setSize (channels, frames);
            clip->sampleRate = info.sampleRate;
            clip->totalSeconds = static_cast<double> (info.numFrames) / info.sampleRate;

            for (int c = 0; c < channels; ++c)
                dest.push_back (clip->audio.channel (c));

            if (! sample::readFrames (source, info, 0, frames, dest.data(), channels, scratch))
            {
                error = "file missing or unreadable";
                return nullptr;
            }
        }

        if (clip->numFrames() <= 0 || clip->audio.numChannels() <= 0)
        {
            error = "empty file";
            return nullptr;
        }

        clip->overview = sample::computeOverview (clip->audio);
        return clip;
    }
}
