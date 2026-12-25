#include <decatrack/core/render/RenderFiles.h>

#include <decatrack/core/Constants.h>

#include <system_error>

namespace decatrack::render
{
    std::string outputBusName (int bus)
    {
        if (bus == kMainOutputBus)
            return "Main";

        return bus == kCueOutputBus ? std::string ("Cue") : "T" + std::to_string (bus);
    }

    std::vector<std::filesystem::path> writeBusWavs (const MultiChannelBuffer& buffer,
                                                     const std::filesystem::path& directory,
                                                     const std::string& prefix,
                                                     int sampleRate, WavSampleFormat format)
    {
        std::error_code error;
        std::filesystem::create_directories (directory, error);

        if (error)
            return {};

        std::vector<std::filesystem::path> written;
        const int numBuses = buffer.numChannels() / kChannelsPerBus;

        for (int bus = 0; bus < numBuses; ++bus)
        {
            const auto bytes = encodeWav (buffer, bus * kChannelsPerBus, kChannelsPerBus, sampleRate, format);
            const auto file = directory / (prefix + outputBusName (bus) + ".wav");

            if (bytes.empty() || ! writeBinaryFile (file, bytes))
                return {};

            written.push_back (file);
        }

        return written;
    }

    bool writeMultichannelWav (const MultiChannelBuffer& buffer, const std::filesystem::path& file,
                               int sampleRate, WavSampleFormat format)
    {
        const auto bytes = encodeWav (buffer, 0, buffer.numChannels(), sampleRate, format);
        return ! bytes.empty() && writeBinaryFile (file, bytes);
    }
}
