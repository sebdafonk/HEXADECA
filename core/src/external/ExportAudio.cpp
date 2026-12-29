#include "ExportAudio.h"

#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>
#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <cctype>
#include <cmath>

// Un fichier du réservoir AUDIO : la machine lit des .wav et .aif à 44,1 kHz en 16 ou 24 bits, mono ou
// stéréo ; les autres fichiers sont convertis.
namespace decatrack::external
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr double kMachineRate = 44100.0;

        void put16 (Bytes& out, unsigned v) { out.push_back (static_cast<std::uint8_t> (v)); out.push_back (static_cast<std::uint8_t> (v >> 8)); }
        void put32le (Bytes& out, unsigned v) { put16 (out, v & 0xffffu); put16 (out, v >> 16); }

        // WAV PCM avec l'en-tête « fmt » classique (la machine n'est pas sûre de lire l'extensible).
        Bytes pcmWav (const render::MultiChannelBuffer& audio, int bits)
        {
            const int channels = std::min (audio.numChannels(), kMaxSampleChannels);
            const auto frames = audio.numFrames();
            const unsigned block = static_cast<unsigned> (channels * bits / 8);
            const auto data = static_cast<unsigned> (frames) * block;
            Bytes out;
            out.reserve (44 + data);

            const auto tag = [&out] (const char* t) { out.insert (out.end(), t, t + 4); };
            tag ("RIFF");
            put32le (out, 36 + data);
            tag ("WAVE");
            tag ("fmt ");
            put32le (out, 16);
            put16 (out, 1);
            put16 (out, static_cast<unsigned> (channels));
            put32le (out, static_cast<unsigned> (kMachineRate));
            put32le (out, static_cast<unsigned> (kMachineRate) * block);
            put16 (out, block);
            put16 (out, static_cast<unsigned> (bits));
            tag ("data");
            put32le (out, data);

            const double scale = bits == 16 ? 32767.0 : 8388607.0;

            for (std::int64_t i = 0; i < frames; ++i)
                for (int c = 0; c < channels; ++c)
                {
                    double v = audio.sample (c, i);
                    v = v == v ? std::clamp (v, -1.0, 1.0) : 0.0;
                    const auto s = static_cast<unsigned> (static_cast<int> (std::lround (v * scale)));

                    for (int b = 0; b < bits / 8; ++b)
                        out.push_back (static_cast<std::uint8_t> (s >> (8 * b)));
                }

            return out;
        }

        // Rééchantillonnage vers 44,1 kHz : sinus cardinal fenêtré (Hann), 16 lobes.
        std::vector<float> resample (const float* in, std::int64_t frames, double rate)
        {
            constexpr double kPi = 3.14159265358979323846;
            const double cutoff = std::min (1.0, kMachineRate / rate) * 0.97;
            const int half = static_cast<int> (std::ceil (16.0 / cutoff));
            const auto count = static_cast<std::int64_t> (std::llround (static_cast<double> (frames) * kMachineRate / rate));
            std::vector<float> out (static_cast<std::size_t> (std::max<std::int64_t> (count, 1)), 0.0f);

            for (std::size_t i = 0; i < out.size(); ++i)
            {
                const double at = static_cast<double> (i) * rate / kMachineRate;
                const auto centre = static_cast<std::int64_t> (at);
                double sum = 0.0, weights = 0.0;

                for (auto k = centre - half + 1; k <= centre + half; ++k)
                {
                    const double d = at - static_cast<double> (k);

                    if (std::abs (d) >= half)
                        continue;

                    const double x = cutoff * d;
                    const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : fx::sinCycle (x * 0.5) / (kPi * x);
                    const double weight = sinc * (0.5 + 0.5 * fx::sinCycle (d / (2.0 * half) + 0.25));
                    weights += weight;
                    sum += weight * in[std::clamp<std::int64_t> (k, 0, frames - 1)];
                }

                out[i] = static_cast<float> (weights != 0.0 ? sum / weights : 0.0);
            }

            return out;
        }
    }

    // UTF-8 -> Latin-1 (le texte du projet) ; ce qui n'y tient pas devient « _ ».
    std::string toLatin1 (const std::string& utf8)
    {
        std::string out;

        for (std::size_t i = 0; i < utf8.size(); ++i)
        {
            const auto c = static_cast<unsigned char> (utf8[i]);

            if (c < 0x80)
                out += c < 32 ? '_' : utf8[i];
            else if ((c == 0xc2 || c == 0xc3) && i + 1 < utf8.size())
                out += static_cast<char> (((c & 0x03) << 6) | (static_cast<unsigned char> (utf8[++i]) & 0x3f));
            else
            {
                out += '_';

                while (i + 1 < utf8.size() && (static_cast<unsigned char> (utf8[i + 1]) & 0xc0) == 0x80)
                    ++i;
            }
        }

        return out;
    }

    std::string latin1ToUtf8 (const std::string& text)
    {
        std::string out;

        for (const char c : text)
        {
            const auto byte = static_cast<unsigned char> (c);

            if (byte < 0x80)
                out += c;
            else
            {
                out += static_cast<char> (0xc0 | (byte >> 6));
                out += static_cast<char> (0x80 | (byte & 0x3f));
            }
        }

        return out;
    }

    std::string lowerCase (std::string text)
    {
        for (auto& c : text)
            c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));

        return text;
    }

    // Écrit le sample dans AUDIO (copié tel quel s'il convient, sinon converti).
    bool writeAudioFile (const fs::path& source, const fs::path& folder, const std::string& stem, Exported& result,
                   SetExportReport& report)
    {
        sample::FileByteSource reader (source);

        if (! reader.isOpen())
            return false;

        const auto info = sample::parseAudioFile (reader);

        if (! info.valid || info.numFrames <= 0)
            return false;

        const bool wav = info.type == sample::AudioFileType::Wav;
        bool plain = true;

        if (wav) // en-tête « fmt » PCM classique seulement
            plain = render::parseWav (render::readBinaryFile (source)).formatTag == render::kWavFormatPcm;

        const bool copy = (wav || info.type == sample::AudioFileType::Aiff) && plain
                          && info.encoding == sample::SampleEncoding::SignedInt && info.sampleRate == kMachineRate
                          && (info.bitsPerSample == 16 || info.bitsPerSample == 24)
                          && info.bytesPerSample * 8 == info.bitsPerSample && info.numChannels <= 2;
        const int bits = info.bitsPerSample <= 16 ? 16 : 24;
        const int channels = info.numChannelsKept();

        if (copy)
        {
            auto extension = lowerCase (source.extension().string());
            extension = extension == ".aif" || extension == ".aiff" ? ".aif" : ".wav";
            result.name = stem + extension;
            std::error_code error;
            fs::copy_file (source, folder / session::pathFromUtf8 (latin1ToUtf8 (result.name)),
                           fs::copy_options::overwrite_existing, error);

            if (error)
                return false;

            result.frames = info.numFrames;
        }
        else
        {
            render::MultiChannelBuffer audio;

            if (! sample::decodeAudioFile (reader, audio).valid)
                return false;

            if (info.sampleRate != kMachineRate)
            {
                std::vector<std::vector<float>> converted;

                for (int c = 0; c < audio.numChannels(); ++c)
                    converted.push_back (resample (audio.channel (c), audio.numFrames(), info.sampleRate));

                audio.setSize (audio.numChannels(), static_cast<std::int64_t> (converted.front().size()));

                for (int c = 0; c < audio.numChannels(); ++c)
                    std::copy (converted[static_cast<std::size_t> (c)].begin(), converted[static_cast<std::size_t> (c)].end(),
                               audio.channel (c));
            }

            result.name = stem + ".wav";

            if (! render::writeBinaryFile (folder / session::pathFromUtf8 (latin1ToUtf8 (result.name)), pcmWav (audio, bits)))
                return false;

            result.frames = audio.numFrames();
            ++report.converted;
        }

        result.seconds = static_cast<double> (result.frames) / kMachineRate;
        result.bytes = static_cast<double> (result.frames) * channels * bits / 8.0;
        result.present = true;
        return true;
    }
}
