#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/SamplePreview.h>
#include <decatrack/core/session/FileBrowser.h>

#include "AllocationTracker.h"
#include "AudioFileBuilder.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace decatrack;

namespace
{
    constexpr double kRate = 44100.0;

    std::filesystem::path writeWav (const test::TempDir& dir, const std::string& name,
                                    const render::MultiChannelBuffer& audio, double rate = kRate)
    {
        test::FileFormat format;
        format.bitsPerSample = 32;
        format.isFloat = true;
        format.sampleRate = rate;
        return dir.write (name, test::buildAudioFile (audio, format));
    }

    render::MultiChannelBuffer constant (std::int64_t frames, float value, int channels = 1)
    {
        render::MultiChannelBuffer audio (channels, frames);

        for (int c = 0; c < channels; ++c)
            std::fill_n (audio.channel (c), frames, value);

        return audio;
    }

    // Rend numSamples sur la sortie complète, par blocs de blockSize.
    render::MultiChannelBuffer renderPreview (render::SamplePreview& preview, int numSamples, int blockSize)
    {
        render::MultiChannelBuffer out (kNumOutputChannels, numSamples);

        for (int start = 0; start < numSamples; start += blockSize)
        {
            std::vector<float*> pointers;

            for (int c = 0; c < kNumOutputChannels; ++c)
                pointers.push_back (out.channel (c) + start);

            preview.render ({ pointers.data(), kNumOutputChannels, std::min (blockSize, numSamples - start) });
        }

        return out;
    }

    void loadAndWait (render::SamplePreview& preview, const std::filesystem::path& file, bool play = true)
    {
        preview.load (file, play);

        while (preview.service()) {}
    }
}

TEST_CASE ("Preview plays a file on the main mix at its own speed", "[preview]")
{
    const test::TempDir dir ("preview");
    const auto signal = test::makeTestSignal (2, 1000);
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    preview.setLevelDb (0.0f);
    loadAndWait (preview, writeWav (dir, "a.wav", signal));

    REQUIRE (preview.status().clip != nullptr);
    const auto out = renderPreview (preview, 1200, 128);

    for (int i = 0; i < 900; ++i)
    {
        REQUIRE (out.sample (0, i) == signal.sample (0, i));
        REQUIRE (out.sample (1, i) == signal.sample (1, i));
    }

    for (int i = 1000; i < 1200; ++i)
        REQUIRE (out.sample (0, i) == 0.0f);

    CHECK_FALSE (preview.playing());
}

TEST_CASE ("Preview goes to the cue bus when asked, mono on both sides", "[preview]")
{
    const test::TempDir dir ("preview-cue");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    preview.setLevelDb (0.0f);
    preview.setCue (true);
    loadAndWait (preview, writeWav (dir, "a.wav", constant (2000, 0.5f)));

    const auto out = renderPreview (preview, 500, 500);
    CHECK (out.sample (0, 100) == 0.0f);
    CHECK (out.sample (kCueOutputBus * 2, 100) == 0.5f);
    CHECK (out.sample (kCueOutputBus * 2 + 1, 100) == 0.5f);
    CHECK (preview.playing());
    CHECK (preview.position() == Catch::Approx (0.25f));
}

TEST_CASE ("Preview follows the file sample rate", "[preview]")
{
    const test::TempDir dir ("preview-rate");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    preview.setLevelDb (0.0f);
    loadAndWait (preview, writeWav (dir, "half.wav", constant (1000, 0.5f), kRate / 2.0));

    const auto out = renderPreview (preview, 2500, 256);
    CHECK (out.sample (0, 1800) == 0.5f);
    CHECK (out.sample (0, 2100) == 0.0f);
}

TEST_CASE ("Preview does not depend on the block size", "[preview]")
{
    const test::TempDir dir ("preview-blocks");
    const auto file = writeWav (dir, "a.wav", test::makeTestSignal (2, 3000), 48000.0);
    std::vector<std::uint64_t> prints;

    for (const int block : { 1, 64, 333, 4000 })
    {
        render::SamplePreview preview (false);
        preview.prepare (kRate);
        loadAndWait (preview, file);
        prints.push_back (render::fingerprint (renderPreview (preview, 4000, block)));
    }

    CHECK (std::count (prints.begin(), prints.end(), prints.front()) == 4);
}

TEST_CASE ("Preview stop and replace fade out without a click", "[preview]")
{
    const test::TempDir dir ("preview-stop");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    preview.setLevelDb (0.0f);
    loadAndWait (preview, writeWav (dir, "a.wav", constant (20000, 0.5f)));
    renderPreview (preview, 512, 512);

    preview.stop();
    const auto tail = renderPreview (preview, 512, 32);
    CHECK (tail.sample (0, 0) == 0.5f);
    CHECK (tail.sample (0, 44) <= 0.25f); // à mi-fondu
    CHECK (tail.sample (0, 200) == 0.0f);
    CHECK_FALSE (preview.playing());

    preview.replay(); // le fichier chargé, depuis le début
    CHECK (renderPreview (preview, 100, 100).sample (0, 50) == 0.5f);

    loadAndWait (preview, writeWav (dir, "b.wav", constant (20000, 0.25f)));
    const auto both = renderPreview (preview, 512, 512);
    CHECK (both.sample (0, 0) == 0.75f); // ancien au début de son fondu, plus le nouveau
    CHECK (both.sample (0, 300) == 0.25f);
}

TEST_CASE ("Preview of an unreadable file stays silent", "[preview]")
{
    const test::TempDir dir ("preview-bad");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    loadAndWait (preview, dir.write ("bad.wav", { 1, 2, 3, 4 }));

    CHECK (preview.status().clip == nullptr);
    CHECK_FALSE (preview.status().error.empty());
    const auto out = renderPreview (preview, 64, 64);
    CHECK (out.sample (0, 10) == 0.0f);
}

TEST_CASE ("Preview decodes only the start of a long file", "[preview]")
{
    const test::TempDir dir ("preview-long");
    std::string error;
    const auto clip = render::loadPreviewClip (writeWav (dir, "a.wav", constant (10000, 0.5f), 1000.0), 2.0, error);

    REQUIRE (clip != nullptr);
    CHECK (clip->numFrames() == 2000);
    CHECK (clip->totalSeconds == Catch::Approx (10.0));
    CHECK_FALSE (clip->overview.empty());
}

TEST_CASE ("Preview does not allocate on the audio thread", "[preview]")
{
    const test::TempDir dir ("preview-alloc");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    loadAndWait (preview, writeWav (dir, "a.wav", constant (4000, 0.5f)));

    std::vector<float> left (256), right (256);
    float* channels[] { left.data(), right.data() };
    const test::ScopedAllocationCounter counter;

    for (int i = 0; i < 40; ++i)
        preview.render ({ channels, 2, 256 });

    CHECK (counter.allocations() == 0);
}

TEST_CASE ("Preview reference fingerprint", "[reference][preview]")
{
    const test::TempDir dir ("preview-reference");
    render::SamplePreview preview (false);
    preview.prepare (kRate);
    loadAndWait (preview, writeWav (dir, "a.wav", test::makeTestSignal (2, 3000), 48000.0));
    CHECK (render::fingerprint (renderPreview (preview, 4000, 512)) == 0x6262a643d7b52fe6u);
}

TEST_CASE ("Browser lists folders first then audio files in natural order", "[browser]")
{
    const test::TempDir dir ("browser");

    for (const auto* name : { "kick10.wav", "Kick2.wav", "notes.txt", ".hidden.wav", "loop.rx2", "pad.AIFF" })
        dir.write (name, { 0 });

    std::filesystem::create_directory (dir.path() / "zz");
    std::filesystem::create_directory (dir.path() / "Aa");

    std::vector<std::string> names;

    for (const auto& entry : session::listFolder (dir.path()))
        names.push_back (entry.name);

    CHECK (names == std::vector<std::string> { "Aa", "zz", "Kick2.wav", "kick10.wav", "loop.rx2", "pad.AIFF" });
    CHECK (session::listFolder (dir.path() / "nowhere").empty());
}

TEST_CASE ("Browser reads the details of an audio file", "[browser]")
{
    const test::TempDir dir ("browser-details");
    const auto details = session::readFileDetails (writeWav (dir, "a.wav", constant (22050, 0.1f, 2)));

    REQUIRE (details.has_value());
    CHECK (details->seconds == Catch::Approx (0.5));
    CHECK (details->sampleRate == kRate);
    CHECK (details->channels == 2);
    CHECK_FALSE (session::readFileDetails (dir.write ("bad.wav", { 1 })).has_value());
}
