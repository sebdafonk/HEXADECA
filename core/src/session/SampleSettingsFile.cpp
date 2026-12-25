#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleAttributes.h>
#include <decatrack/core/session/SliceEditing.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace decatrack::session
{
    namespace
    {
        constexpr std::size_t kTempo = 0x17, kTrimBars = 0x1B, kLoopBars = 0x1F, kStretch = 0x23, kLoop = 0x27, kGain = 0x2B,
                              kQuant = 0x2D, kTrimStart = 0x2E, kTrimEnd = 0x32, kLoopPoint = 0x36, kSlices = 0x3A,
                              kSliceCount = 0x33A, kChecksum = 0x33E, kSumFrom = 0x10;
        constexpr int kMaxFileSlices = 64;
        constexpr std::uint32_t kNoLoop = 0xFFFFFFFFu;
        constexpr std::uint8_t kQuantDirect = 255, kQuantPattern = 254;

        void put32 (std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v)
        {
            for (int i = 0; i < 4; ++i)
                b[at + static_cast<std::size_t> (i)] = static_cast<std::uint8_t> (v >> (24 - 8 * i));
        }

        std::uint32_t get32 (std::span<const std::uint8_t> b, std::size_t at) noexcept
        {
            return (static_cast<std::uint32_t> (b[at]) << 24) | (static_cast<std::uint32_t> (b[at + 1]) << 16)
                   | (static_cast<std::uint32_t> (b[at + 2]) << 8) | b[at + 3];
        }

        std::uint32_t frameOf (std::int64_t frames, float fraction) noexcept
        {
            return static_cast<std::uint32_t> (model::frameOfFraction (frames, fraction));
        }

        float fractionOf (std::int64_t frames, std::uint32_t frame) noexcept
        {
            return frames > 0 ? static_cast<float> (static_cast<double> (std::min<std::int64_t> (frame, frames)) / static_cast<double> (frames)) : 0.0f;
        }

        std::uint8_t quantByte (int quant) noexcept
        {
            if (quant == model::kTrigQuantDirect) return kQuantDirect;
            if (quant == model::kTrigQuantPattern) return kQuantPattern;
            return static_cast<std::uint8_t> (quant - 2);
        }

        int quantFromByte (std::uint8_t b) noexcept
        {
            if (b == kQuantPattern) return model::kTrigQuantPattern;
            return b < model::kNumTrigQuants - 2 ? static_cast<int> (b) + 2 : model::kTrigQuantDirect;
        }
    }

    std::filesystem::path settingsPathFor (const std::filesystem::path& sampleFile)
    {
        auto path = sampleFile;
        return path.replace_extension (".ot");
    }

    std::vector<std::uint8_t> encodeSampleSettings (const model::SampleSetup& setup, std::int64_t numFrames, double seconds)
    {
        std::vector<std::uint8_t> b (kSettingsFileBytes, 0);
        std::memcpy (b.data(), "FORM", 4);
        std::memcpy (b.data() + 8, "DPS1SMPA", 8);
        b[0x15] = 2;
        b[0x16] = 1;

        // Sans tempo connu, les longueurs sont celles d'un tempo de 120.
        auto timed = setup;

        if (timed.bpm <= 0.0f)
            timed.bpm = 120.0f;

        put32 (b, kTempo, static_cast<std::uint32_t> (std::lround (static_cast<double> (timed.bpm) * 24.0)));
        put32 (b, kTrimBars, static_cast<std::uint32_t> (std::lround (static_cast<double> (trimBars (timed, seconds)) * 100.0)));
        put32 (b, kLoopBars, static_cast<std::uint32_t> (std::lround (static_cast<double> (loopBars (timed, seconds)) * 100.0)));
        put32 (b, kStretch, setup.stretchMode == model::StretchMode::Off ? 0u : (setup.stretchMode == model::StretchMode::Normal ? 2u : 3u));
        put32 (b, kLoop, static_cast<std::uint32_t> (setup.loopMode));

        const int gain = 48 + static_cast<int> (std::lround (static_cast<double> (setup.gainDb) * 2.0));
        b[kGain] = static_cast<std::uint8_t> (gain >> 8);
        b[kGain + 1] = static_cast<std::uint8_t> (gain);
        b[kQuant] = quantByte (setup.trigQuant);

        put32 (b, kTrimStart, frameOf (numFrames, setup.trimStart));
        put32 (b, kTrimEnd, frameOf (numFrames, setup.trimEnd));
        put32 (b, kLoopPoint, frameOf (numFrames, setup.loopPoint >= 0.0f ? setup.loopPoint : setup.trimStart));

        const auto slices = withFreeSlices (setup);
        const int count = std::min (static_cast<int> (slices.points.size()), kMaxFileSlices);

        for (int i = 0; i < count; ++i)
        {
            const auto& s = slices.points[static_cast<std::size_t> (i)];
            const auto at = kSlices + static_cast<std::size_t> (i) * 12;
            put32 (b, at, frameOf (numFrames, s.start));
            put32 (b, at + 4, frameOf (numFrames, s.end));
            put32 (b, at + 8, s.loop >= 0.0f ? frameOf (numFrames, s.loop) : kNoLoop);
        }

        for (int i = count; i < kMaxFileSlices; ++i)
            put32 (b, kSlices + static_cast<std::size_t> (i) * 12 + 8, kNoLoop);

        put32 (b, kSliceCount, static_cast<std::uint32_t> (count));

        std::uint32_t sum = 0;

        for (std::size_t i = kSumFrom; i < kChecksum; ++i)
            sum += b[i];

        b[kChecksum] = static_cast<std::uint8_t> (sum >> 8);
        b[kChecksum + 1] = static_cast<std::uint8_t> (sum);
        return b;
    }

    bool decodeSampleSettings (std::span<const std::uint8_t> b, std::int64_t numFrames, model::SampleSetup& out)
    {
        if (b.size() != kSettingsFileBytes || std::memcmp (b.data(), "FORM", 4) != 0 || std::memcmp (b.data() + 8, "DPS1SMPA", 8) != 0)
            return false;

        std::uint32_t sum = 0;

        for (std::size_t i = kSumFrom; i < kChecksum; ++i)
            sum += b[i];

        if (static_cast<std::uint8_t> (sum >> 8) != b[kChecksum] || static_cast<std::uint8_t> (sum) != b[kChecksum + 1])
            return false;

        auto setup = out;
        const auto tempo = get32 (b, kTempo);
        setup.bpm = tempo > 0 && tempo < 1000u * 24u ? static_cast<float> (tempo) / 24.0f : 0.0f;

        const auto stretch = get32 (b, kStretch);
        setup.stretchMode = stretch == 0 ? model::StretchMode::Off : (stretch == 3 ? model::StretchMode::Beat : model::StretchMode::Normal);
        const auto loop = get32 (b, kLoop);
        setup.loopMode = loop == 1 ? model::LoopMode::On : (loop == 2 ? model::LoopMode::PingPong : model::LoopMode::Off);
        setup.gainDb = (static_cast<float> ((b[kGain] << 8) | b[kGain + 1]) - 48.0f) * 0.5f;
        setup.trigQuant = quantFromByte (b[kQuant]);

        setup.trimStart = fractionOf (numFrames, get32 (b, kTrimStart));
        setup.trimEnd = fractionOf (numFrames, get32 (b, kTrimEnd));
        const auto loopFrame = get32 (b, kLoopPoint);
        setup.loopPoint = loopFrame == get32 (b, kTrimStart) ? -1.0f : fractionOf (numFrames, loopFrame);

        setup.points.clear();
        const auto count = std::min<std::uint32_t> (get32 (b, kSliceCount), kMaxFileSlices);

        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto at = kSlices + static_cast<std::size_t> (i) * 12;
            model::Slice s;
            s.start = fractionOf (numFrames, get32 (b, at));
            s.end = fractionOf (numFrames, get32 (b, at + 4));
            s.loop = get32 (b, at + 8) == kNoLoop ? -1.0f : fractionOf (numFrames, get32 (b, at + 8));
            setup.points.push_back (s);
        }

        setup.slices = static_cast<int> (setup.points.size());
        setup.transientDb = 0.0f;
        out = model::normaliseSetup (setup);
        return true;
    }

    model::SampleSetup initialSampleSetup (const std::string& utf8File)
    {
        model::SampleSetup setup;
        const auto path = pathFromUtf8 (utf8File);
        sample::FileByteSource source (path);

        if (! source.isOpen())
            return setup;

        const auto info = sample::parseAudioFile (source);

        if (! info.valid || info.numFrames <= 0)
            return setup;

        const auto bytes = render::readBinaryFile (settingsPathFor (path));

        if (! bytes.empty() && decodeSampleSettings (bytes, info.numFrames, setup))
            return setup;

        setup = {};
        setup.bpm = guessTempo (info.numFrames, info.sampleRate, path.stem().string());
        return model::normaliseSetup (setup);
    }
}
