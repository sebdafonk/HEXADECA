#pragma once

#include "SequencerTestSupport.h"

#include <functional>

namespace decatrack::test
{
    // Séquenceur piloté bloc par bloc, avec changements de sélection et position d'hôte (module 2.8).
    struct Run
    {
        std::int64_t total = 0;
        std::vector<int> blocks { 512 };
        // Avant chaque bloc : changer le projet (sélection) à un instant donné.
        std::function<void (std::int64_t, model::Project&)> before;
        // Position de l'hôte (en noires) au premier échantillon du bloc ; vide : horloge interne.
        std::function<double (std::int64_t)> hostPpq;
    };

    struct Result
    {
        test::SeqRecorder recorder;
        seq::Sequencer sequencer;
        std::vector<bool> pending; // changePending après chaque bloc
    };

    inline Result play (model::Project project, const Run& run)
    {
        Result result;
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        transport.setInternalPlaying (true);
        std::size_t block = 0;

        while (result.recorder.blockStart < run.total)
        {
            const auto now = result.recorder.blockStart;
            const int n = static_cast<int> (std::min<std::int64_t> (run.blocks[block++ % run.blocks.size()], run.total - now));

            if (run.before)
                run.before (now, project);

            if (run.hostPpq)
            {
                HostPosition host;
                host.isPlaying = true;
                host.bpm = 120.0;
                host.hasPpq = true;
                host.ppqPosition = run.hostPpq (now);
                transport.beginBlock (&host, n);
            }
            else
            {
                transport.beginBlock (nullptr, n);
            }

            result.sequencer.process (transport, project, result.recorder);
            result.pending.push_back (result.sequencer.changePending());
            result.recorder.blockStart += n;
        }

        return result;
    }

    // (échantillon, pattern, pas) des notes d'une piste.
    struct Note
    {
        std::int64_t sample;
        int pattern;
        int step;
        bool operator== (const Note&) const = default;
    };

    inline std::vector<Note> notes (const test::SeqRecorder& recorder, int track)
    {
        std::vector<Note> result;

        for (const auto& e : recorder.trigs (track))
            result.push_back ({ e.sample, e.pattern, e.step });

        return result;
    }

    // A01 : trigs de T1 aux pas 0, 4, 8, 12 ; A02 : aux pas 0 et 2.
    inline model::Project twoPatterns()
    {
        model::Project project;
        addTrigs (project.editPattern (0, 0), 0, { 0, 4, 8, 12 });
        addTrigs (project.editPattern (0, 1), 0, { 0, 2 });
        return project;
    }

    inline auto selectAt (std::int64_t when, model::PatternSelection selection)
    {
        return [when, selection] (std::int64_t now, model::Project& p)
        {
            if (now >= when)
                p.setSelection (selection);
        };
    }
}
