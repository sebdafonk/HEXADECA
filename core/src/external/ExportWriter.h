#pragma once

// Interne à l'export : ce que partagent ExportLocks.cpp, ExportLockAmp.cpp et ExportLockEffects.cpp.

#include "ExportContext.h"

#include <decatrack/core/seq/TrigParams.h>

#include <bitset>

namespace decatrack::external
{
    class Writer
    {
    public:
        Writer (const TrackPlan& p, const model::Project& pr, const model::TrackSound& s, const model::Step* st, LockBlock& b)
            : plan (p), project (pr), sound (s), step (st), block (b)
        {
        }

        float value (ParamId id) const { return step != nullptr ? seq::lockedOrBase (*step, sound, id) : sound.param (id); }

        // Le réglage est-il à écrire ? (toujours pour une part ; pour un pas, s'il est verrouillé)
        bool take (ParamId id)
        {
            if (step != nullptr && step->findLock (id) == nullptr)
                return false;

            done.set (static_cast<std::size_t> (model::paramIndex (id)));
            return true;
        }

        void ignore (ParamId id) { done.set (static_cast<std::size_t> (model::paramIndex (id))); }
        void put (std::size_t at, std::uint8_t byte) { block[at] = byte; }

        // Verrous du pas qui n'ont pas été écrits.
        int left() const
        {
            if (step == nullptr)
                return 0;

            int count = 0;

            for (const auto& lock : step->locks)
                count += done.test (static_cast<std::size_t> (model::paramIndex (lock.param))) ? 0 : 1;

            return count;
        }

        const TrackPlan& plan;
        const model::Project& project;
        const model::TrackSound& sound;
        const model::Step* step;
        LockBlock& block;

    private:
        std::bitset<model::kNumTrackParams> done;
    };

    void writeAmp (Writer& w, SetExportReport& report);
    void writeLfos (Writer& w, SetExportReport& report);
    void writeEffects (Writer& w, SetExportReport& report); // filtre, EQ, delay, reverb et autres effets
}
