#include <decatrack/core/session/RexImport.h>

#include <decatrack/core/external/RexFile.h>
#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/session/SampleSettingsFile.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace decatrack::session
{
    namespace
    {
        constexpr std::uintmax_t kMaxRexBytes = 256u * 1024u * 1024u;

        bool readBytes (const std::filesystem::path& file, std::vector<std::uint8_t>& out)
        {
            std::error_code error;
            const auto size = std::filesystem::file_size (file, error);

            if (error || size > kMaxRexBytes)
                return false;

            std::ifstream stream (file, std::ios::binary);
            out.assign (std::istreambuf_iterator<char> (stream), std::istreambuf_iterator<char>());
            return stream.good() || stream.eof();
        }

        std::vector<std::uint8_t> toWav (const external::RexLoop& loop)
        {
            render::MultiChannelBuffer audio (loop.channels, loop.frames());
            // 24 bits : l'échelle de l'écriture WAV, pour relire les valeurs du fichier à l'identique.
            const float scale = loop.bitDepth == 24 ? 8388607.0f : 32768.0f;

            for (int c = 0; c < loop.channels; ++c)
                for (std::int64_t f = 0; f < loop.frames(); ++f)
                    audio.channel (c)[f] = static_cast<float> (loop.pcm[static_cast<std::size_t> (f * loop.channels + c)]) / scale;

            return render::encodeWav (audio, 0, loop.channels, loop.sampleRate, render::WavSampleFormat::Pcm24);
        }

        // « nom.wav », sinon « nom rex 01.wav »... : le premier nom libre ou de même contenu (written : faux).
        bool writeWav (const std::filesystem::path& source, const std::vector<std::uint8_t>& bytes,
                       std::filesystem::path& target, bool& written)
        {
            const auto folder = source.parent_path();
            const auto stem = source.stem().u8string();

            for (int n = 0; n < 100; ++n)
            {
                auto name = stem;

                if (n > 0)
                {
                    const auto number = std::string (n < 10 ? " rex 0" : " rex ") + std::to_string (n);
                    name.append (number.begin(), number.end());
                }

                target = folder / std::filesystem::path (name + u8".wav");
                std::error_code error;

                if (! std::filesystem::exists (target, error))
                {
                    written = true;
                    return render::writeBinaryFile (target, bytes);
                }

                std::vector<std::uint8_t> existing;

                if (std::filesystem::file_size (target, error) == bytes.size() && readBytes (target, existing) && existing == bytes)
                {
                    written = false;
                    return true;
                }
            }

            return false;
        }
    }

    bool isRexFile (const std::string& utf8File)
    {
        auto extension = pathFromUtf8 (utf8File).extension().u8string();

        for (auto& c : extension)
            if (c >= u8'A' && c <= u8'Z')
                c = static_cast<char8_t> (c - u8'A' + u8'a');

        return extension == u8".rx2";
    }

    bool convertRexFile (const std::string& utf8File, RexLoopInfo& out, std::string& error)
    {
        out = {};
        const auto source = pathFromUtf8 (utf8File);
        std::vector<std::uint8_t> bytes;
        external::RexLoop loop;

        if (! readBytes (source, bytes))
        {
            error = "Cannot read the REX file";
            return false;
        }

        if (! external::decodeRex (bytes, loop, error))
            return false;

        const int kept = std::min (static_cast<int> (loop.slices.size()), model::kMaxSlices);
        const auto frames = loop.frames();
        model::SampleSetup setup;
        setup.bpm = static_cast<float> (loop.bpm());

        for (int i = 0; i < kept; ++i)
        {
            const auto start = loop.slices[static_cast<std::size_t> (i)].start;
            const auto end = i + 1 < kept ? loop.slices[static_cast<std::size_t> (i + 1)].start : frames;
            setup.points.push_back ({ static_cast<float> (static_cast<double> (start) / static_cast<double> (frames)),
                                      static_cast<float> (static_cast<double> (end) / static_cast<double> (frames)) });
            out.starts.push_back (start);
            out.muted.push_back (loop.slices[static_cast<std::size_t> (i)].muted);
        }

        std::filesystem::path wav;
        bool written = false;

        if (! writeWav (source, toWav (loop), wav, written))
        {
            error = "Cannot write the WAV next to the REX file";
            return false;
        }

        const auto settings = settingsPathFor (wav);
        std::error_code ignored;

        if (written || ! std::filesystem::exists (settings, ignored))
        {
            const auto seconds = static_cast<double> (frames) / loop.sampleRate;

            if (! render::writeBinaryFile (settings, encodeSampleSettings (model::normaliseSetup (setup), frames, seconds)))
            {
                error = "Cannot write the slice settings next to the REX file";
                return false;
            }
        }

        out.wavFile = utf8FromPath (wav);
        out.bpm = loop.bpm();
        out.quarters = static_cast<int> (std::lround (loop.quarters));
        out.frames = frames;
        out.droppedSlices = static_cast<int> (loop.slices.size()) - kept;
        return true;
    }

    bool planRexTrigs (const RexLoopInfo& loop, RexPlacement& out)
    {
        out = {};

        if (loop.quarters <= 0 || loop.frames <= 0 || loop.starts.empty())
            return false;

        // Noires x 4 doubles-croches, puis en croches, noires, blanches (et leur vitesse de piste).
        constexpr struct { int perTwoQuarters; model::PatternScale scale; } kGrids[] = {
            { 8, model::PatternScale::One }, { 4, model::PatternScale::Half },
            { 2, model::PatternScale::OneQuarter }, { 1, model::PatternScale::OneEighth } };

        for (const auto& grid : kGrids)
        {
            const int twice = loop.quarters * grid.perTwoQuarters;

            if (twice % 2 == 0 && twice / 2 >= 1 && twice / 2 <= model::kMaxSteps)
            {
                out.steps = twice / 2;
                out.scale = grid.scale;
                break;
            }
        }

        if (out.steps == 0)
            return false;

        for (std::size_t i = 0; i < loop.starts.size(); ++i)
        {
            if (loop.muted[i])
                continue;

            const double position = static_cast<double> (loop.starts[i]) / static_cast<double> (loop.frames) * out.steps;
            const int step = std::min (static_cast<int> (std::floor (position + 0.5)), out.steps - 1);
            const int slice = static_cast<int> (i) + 1;

            if (! out.trigs.empty() && out.trigs.back().step == step)
            {
                auto& previous = out.trigs.back();

                if (previous.slice + previous.count == slice) // le pas est pris : la note joue aussi cette slice
                    ++previous.count;

                continue;
            }

            const int micro = static_cast<int> (std::lround ((position - step) * 24.0));
            out.trigs.push_back ({ step, std::clamp (micro, model::kMinMicroTiming, model::kMaxMicroTiming), slice, 1 });
        }

        return ! out.trigs.empty();
    }

    void prepareRexTrack (model::Project& project, PatternRef ref, int track)
    {
        if (! model::isValidTrack (track))
            return;

        auto& sound = project.editPart (ref.bank, project.pattern (ref.bank, ref.pattern).partIndex).track (track);
        sound.setParam (model::ParamId::Slice, 1.0f);
        sound.setParam (model::ParamId::SliceCount, 1.0f);
        sound.setParam (model::ParamId::Start, 0.0f);
        sound.setParam (model::ParamId::Length, 1.0f);
        sound.setParam (model::ParamId::Gate, static_cast<float> (model::kMaxSteps));
    }

    bool trackHasTrigs (const model::Project& project, PatternRef ref, int track)
    {
        if (! model::isValidTrack (track))
            return false;

        const auto& steps = project.pattern (ref.bank, ref.pattern).tracks[static_cast<std::size_t> (track)].steps;
        return std::any_of (steps.begin(), steps.end(), [] (const model::Step& s) { return ! s.isDefault(); });
    }

    void applyRexTrigs (model::Project& project, PatternRef ref, int track, const RexPlacement& placement)
    {
        if (! model::isValidTrack (track) || placement.steps < 1)
            return;

        bool empty = true;

        for (int t = 0; t < kNumTracks; ++t)
            empty = empty && ! trackHasTrigs (project, ref, t);

        auto& pattern = project.editPattern (ref.bank, ref.pattern);
        pattern.tracks[static_cast<std::size_t> (track)].steps.fill (model::Step {});

        if (empty)
        {
            pattern.setScale (placement.scale);
            pattern.setLength (placement.steps);
        }

        pattern.setTrackLength (track, placement.steps == pattern.length ? model::kFollowPatternLength : placement.steps);
        pattern.setTrackScale (track, placement.scale == pattern.scale ? model::kFollowPatternScale : static_cast<int> (placement.scale));

        if (pattern.swing != model::kMinSwing)
            pattern.setTrackSwing (track, model::kMinSwing);

        for (const auto& trig : placement.trigs)
        {
            auto& step = pattern.step (track, trig.step);
            step.trig = model::TrigType::Sample;
            step.setLock (model::ParamId::Slice, static_cast<float> (trig.slice));

            if (trig.count > 1)
                step.setLock (model::ParamId::SliceCount, static_cast<float> (trig.count));

            step.setMicroTiming (trig.microTiming);
        }
    }
}
