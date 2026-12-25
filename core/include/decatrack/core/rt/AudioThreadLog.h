#pragma once

#include "SpscFifo.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace decatrack::rt
{
    // Message de log émis par le thread audio : un texte STATIQUE (littéral) et jusqu'à
    // kMaxValues nombres. Aucun formatage ni allocation côté audio.
    struct LogEntry
    {
        static constexpr int kMaxValues = 4;

        const char* text = nullptr;          // littéral (durée de vie statique) ; « {} » = valeur suivante
        double values[kMaxValues] = {};
        int numValues = 0;
        std::uint64_t sequence = 0;          // numéro d'ordre, pour repérer les messages perdus
    };

    // Formate une entrée : chaque « {} » du texte est remplacé par la valeur suivante.
    // Valeurs entières écrites sans décimales. Hors thread audio (alloue).
    std::string formatLogEntry (const LogEntry& entry);

    // Journal du thread audio : le thread audio écrit (log), un autre thread vide (drain)
    // et envoie les textes où il veut (fichier, débogueur, console).
    //
    // log() : noexcept, sans verrou, sans allocation. Si la file est pleine, le message est
    // compté comme perdu (droppedCount) au lieu de bloquer.
    class AudioThreadLog
    {
    public:
        explicit AudioThreadLog (std::size_t capacity = 1024) : fifo (capacity) {}

        // Thread audio. text doit être un littéral de chaîne.
        void log (const char* text) noexcept { push (text, nullptr, 0); }

        template <typename... Values>
        void log (const char* text, Values... values) noexcept
        {
            static_assert (sizeof... (Values) <= LogEntry::kMaxValues, "trop de valeurs pour un message");
            const double array[] = { static_cast<double> (values)... };
            push (text, array, static_cast<int> (sizeof... (Values)));
        }

        // Thread de vidage. sink (const LogEntry&) est appelé pour chaque message ; renvoie leur nombre.
        template <typename Sink>
        std::size_t drain (Sink&& sink)
        {
            std::size_t count = 0;
            LogEntry entry;

            while (fifo.tryPop (entry))
            {
                sink (entry);
                ++count;
            }

            return count;
        }

        std::uint64_t droppedCount() const noexcept { return dropped.load (std::memory_order_relaxed); }

    private:
        void push (const char* text, const double* values, int numValues) noexcept
        {
            LogEntry entry;
            entry.text = text;
            entry.numValues = numValues;
            entry.sequence = nextSequence++;

            for (int i = 0; i < numValues; ++i)
                entry.values[i] = values[i];

            if (! fifo.tryPush (entry))
                dropped.fetch_add (1, std::memory_order_relaxed);
        }

        SpscFifo<LogEntry> fifo;
        std::uint64_t nextSequence = 0;          // thread audio uniquement
        std::atomic<std::uint64_t> dropped { 0 };
    };
}
