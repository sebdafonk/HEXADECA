#include "HardwareView.h"
#include "HardwareOctaGeometry.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "SetExportJob.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/PatternEditing.h>

// Export du Set sur la façade : l'avancement, puis ce qui a été écrit, approché ou laissé, sur tout
// l'écran (molette pour la suite), avec OPEN FOLDER et DONE.
namespace decatrack::ui
{
    using grid::font;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kLineHeight = 15.0f;
        constexpr float kFirstLine = 140.0f;
        constexpr int kRows = 15;

        enum class Style { Plain, Title, Faint, Alert };

        struct Line
        {
            juce::String words;
            Style style = Style::Plain;
            float indent = 0.0f;
        };

        juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

        juce::String plural (int count, const char* one, const char* many)
        {
            return juce::String (count) + " " + (count == 1 ? one : many);
        }

        std::vector<Line> reportLines (const external::SetExportResult& result)
        {
            std::vector<Line> lines;

            if (! result.ok())
            {
                using external::SetExportError;
                const char* why = result.error == SetExportError::CannotCreate  ? "the folder could not be created"
                                  : result.error == SetExportError::WriteFailed ? "a file could not be written"
                                  : result.error == SetExportError::NotCompliant ? "some tracks are not compliant"
                                                                                 : "the project is not in Octatrack behaviour";
                lines.push_back ({ juce::String ("EXPORT FAILED : ") + why, Style::Alert });
                return lines;
            }

            const auto& report = result.report;
            const auto set = utf8 (session::utf8FromPath (result.setFolder.filename()));
            const auto name = utf8 (session::utf8FromPath (result.projectFolder.filename()));
            auto audio = plural (report.samples, "sample", "samples") + " (.wav / .aif + .ot)";

            if (report.converted > 0)
                audio << ", " << report.converted << " converted to 44.1 kHz";

            lines.push_back ({ set + "/" });
            lines.push_back ({ "AUDIO/   " + audio, Style::Plain, 32.0f });
            lines.push_back ({ name + "/   project  markers  bank01-16  arr01-08   (.work + .strd, OS "
                                   + juce::String (report.os140 ? "1.40" : "1.30D") + ")",
                               Style::Plain, 32.0f });
            lines.push_back ({ "WRITTEN", Style::Title });
            lines.push_back ({ "8 audio tracks (T8 = master)   8 MIDI tracks   " + plural (report.parts, "part", "parts") + "   "
                                   + plural (report.scenes, "scene", "scenes"),
                               Style::Plain, 32.0f });
            lines.push_back ({ plural (report.patterns, "pattern", "patterns") + "   "
                                   + plural (report.trigs, "audio trig", "audio trigs") + "   "
                                   + plural (report.midiTrigs, "MIDI trig", "MIDI trigs"),
                               Style::Plain, 32.0f });

            const auto files = [&lines] (const char* title, const std::vector<std::string>& list)
            {
                if (list.empty())
                    return;

                lines.push_back ({ juce::String (title) + " (" + juce::String ((int) list.size()) + ")", Style::Alert });

                for (const auto& file : list)
                    lines.push_back ({ utf8 (file), Style::Faint, 32.0f });
            };

            files ("MISSING SAMPLES", report.missingSamples);
            files ("SAMPLES NOT WRITTEN", report.failedSamples);

            const auto group = [&lines] (const char* title, const std::map<std::string, int>& entries)
            {
                if (entries.empty())
                    return;

                lines.push_back ({ title, Style::Title });

                for (const auto& [what, count] : entries)
                    lines.push_back ({ utf8 (what) + (count > 1 ? "  x" + juce::String (count) : juce::String()), Style::Faint, 32.0f });
            };

            group ("LEFT BEHIND", report.left);
            group ("APPROXIMATED", report.approximated);

            for (const auto& note : report.notes)
                lines.push_back ({ utf8 (note), Style::Faint });

            return lines;
        }
    }

    void HardwareView::showSetExport()
    {
        closeDeck();

        if (editor.presets->open)
            editor.closePresets();

        closeEntry (false);
        closeOcta();
        exportScroll = 0;
        repaint();
    }

    bool HardwareView::setExportShown() const
    {
        return editor.setExport != nullptr && ! deckOpen() && ! editor.presets->open;
    }

    void HardwareView::drawSetExport (juce::Graphics& g) const
    {
        const auto& job = *editor.setExport;
        const auto ink = colours::lcdInk;
        const float left = hw::kGraph.getX(), width = hw::kGraph.getWidth();

        g.setColour (grid::lcdBack);
        g.fillRoundedRectangle (hw::kScreen.reduced (4.0f), 8.0f);
        text (g, "EXPORT OCTATRACK SET", { left, 116.0f, 500.0f, 20.0f }, mono (15.0f, true), colours::accent,
              juce::Justification::centredLeft);

        const auto button = [&] (juce::Rectangle<float> r, const char* label)
        {
            g.setColour (colours::accent);
            g.drawRoundedRectangle (r, 3.0f, 1.2f);
            text (g, label, r, mono (12.0f, true), colours::accent);
        };

        if (! job.finished())
        {
            const int total = juce::jmax (1, job.stepsTotal());
            const float done = juce::jlimit (0.0f, 1.0f, (float) job.stepsDone() / (float) total);
            const juce::Rectangle<float> bar { left, 230.0f, width, 12.0f };
            text (g, "WRITING " + juce::String (job.stepsDone()) + " / " + juce::String (total), { left, 200.0f, 300.0f, 18.0f },
                  mono (13.0f, true), ink, juce::Justification::centredLeft);
            text (g, juce::String ((int) (done * 100.0f)) + " %", { left + width - 80.0f, 200.0f, 80.0f, 18.0f }, mono (13.0f, true),
                  colours::accent, juce::Justification::centredRight);
            g.setColour (juce::Colour (0xff040405));
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * done), 3.0f);
            button (hw::kOctaDone, "CANCEL");
            return;
        }

        const auto lines = reportLines (job.result());
        const int count = (int) lines.size();
        const int first = juce::jlimit (0, juce::jmax (0, count - kRows), exportScroll);

        for (int row = 0; row < kRows && first + row < count; ++row)
        {
            const auto& line = lines[(size_t) (first + row)];
            const auto colour = line.style == Style::Title ? colours::accent : line.style == Style::Faint ? ink.withAlpha (0.65f)
                                : line.style == Style::Alert ? octa::red : ink;
            text (g, line.words, { left + line.indent, kFirstLine + kLineHeight * (float) row, width - line.indent, kLineHeight },
                  mono (12.0f, line.style != Style::Faint), colour, juce::Justification::centredLeft);
        }

        if (count > kRows)
            text (g, juce::String (first + 1) + " - " + juce::String (first + kRows) + " of " + juce::String (count) + "  (mouse wheel)",
                  { left, hw::kOctaDone.getY(), 300.0f, hw::kOctaDone.getHeight() }, mono (11.0f), ink.withAlpha (0.65f),
                  juce::Justification::centredLeft);

        if (job.result().ok())
            button (hw::kOctaGoTo, "OPEN FOLDER");

        button (hw::kOctaDone, "DONE");
    }

    std::optional<HardwareView::Hit> HardwareView::setExportHit (juce::Point<float> p) const
    {
        if (! setExportShown() || ! hw::kScreen.contains (p))
            return std::nullopt;

        if (hw::kOctaDone.contains (p))
            return Hit { Zone::ExportDone };

        if (editor.setExport->finished() && editor.setExport->result().ok() && hw::kOctaGoTo.contains (p))
            return Hit { Zone::ExportOpen };

        return Hit { Zone::ExportBack };
    }

    void HardwareView::pressSetExport (const Hit& hit)
    {
        if (hit.zone == Zone::ExportDone)
            editor.closeSetExport();
        else if (hit.zone == Zone::ExportOpen)
        {
            const auto folder = session::utf8FromPath (editor.setExport->result().setFolder);
            juce::File (juce::String::fromUTF8 (folder.data(), (int) folder.size())).revealToUser();
        }
    }

    bool HardwareView::scrollSetExport (juce::Point<float> p, int rows)
    {
        if (! setExportShown() || ! hw::kScreen.contains (p) || ! editor.setExport->finished())
            return false;

        const int count = (int) reportLines (editor.setExport->result()).size();
        exportScroll = juce::jlimit (0, juce::jmax (0, count - kRows), exportScroll + rows);
        repaint();
        return true;
    }
}
