#include <decatrack/core/session/SampleSaving.h>
#include <decatrack/core/render/WavFile.h>

#include <cmath>

namespace decatrack::session
{
    std::filesystem::path freeSiblingPath (const std::filesystem::path& sampleFile, const std::string& suffix)
    {
        const auto folder = sampleFile.parent_path();
        const auto stem = sampleFile.stem().string();

        for (int n = 1; n < 1000; ++n)
        {
            const auto number = std::string (n < 10 ? "0" : "") + std::to_string (n);
            auto candidate = folder / (stem + " " + suffix + " " + number + ".wav");
            std::error_code error;

            if (! std::filesystem::exists (candidate, error))
                return candidate;
        }

        return folder / (stem + " " + suffix + " 999.wav");
    }

    bool saveSampleFile (const std::filesystem::path& file, const render::MultiChannelBuffer& audio, double sampleRate)
    {
        if (audio.numFrames() <= 0 || audio.numChannels() < 1)
            return false;

        const auto bytes = render::encodeWav (audio, 0, audio.numChannels() < 2 ? 1 : 2, static_cast<int> (std::lround (sampleRate)),
                                              render::WavSampleFormat::Pcm24);
        return ! bytes.empty() && render::writeBinaryFile (file, bytes);
    }
}
