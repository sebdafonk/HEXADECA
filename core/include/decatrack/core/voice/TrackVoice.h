#pragma once

#include "SampleVoice.h"
#include "../Constants.h"

#include <array>

namespace decatrack::voice
{
    // Voix d'une piste : une note à la fois (monophonie). Un nouveau trig fait s'éteindre la note
    // en cours en kDeclickSeconds pendant que la nouvelle démarre à l'échantillon exact : d'où
    // kVoicesPerTrack voix, chacune avec son flux Static. Si toutes jouent encore (trigs très
    // rapprochés), la plus avancée dans son fondu est coupée.
    //
    // Thread audio : tout sauf prepare est noexcept et sans allocation.
    class TrackVoice
    {
    public:
        // Hors du thread audio. streams : kVoicesPerTrack flux (ou nullptr).
        void prepare (double hostSampleRate, const std::array<sample::StaticStream*, kVoicesPerTrack>& streams);

        void setRecorders (const sample::LiveBuffer* buffers) noexcept
        {
            for (auto& v : voices)
                v.setRecorders (buffers);
        }

        // Recorders lus par les notes en cours (bit t = recorder de la piste t), module 2.9.
        std::uint32_t recordersRead() const noexcept
        {
            std::uint32_t mask = 0;

            for (const auto& v : voices)
                if (const int t = v.recorderTrack(); t >= 0)
                    mask |= std::uint32_t { 1 } << t;

            return mask;
        }

        // Démarre une note au premier échantillon du prochain render().
        bool trigger (const sample::SampleSlotTable& slots, SourceKind kind, int slot, const NoteParams& params) noexcept;

        // Ajoute numSamples échantillons de la piste à left / right.
        void render (const sample::SampleSlotTable& slots, float* left, float* right, int numSamples) noexcept;

        // p-locks d'un trig Lock sur la note en cours (pas sur une note qui s'éteint en fondu).
        void applyLive (const LiveParams& params) noexcept;

        // Durée de la note en cours (jeu en direct), voir SampleVoice::setGate.
        void setGate (std::int64_t samples) noexcept;

        // Modulation des LFO sur la note en cours (pas sur une note qui s'éteint en fondu).
        void setModulation (const VoiceModulation& modulation, std::int64_t rampSamples) noexcept;

        // Note en cours : jouée et pas en fondu de sortie ; nullptr sinon.
        const SampleVoice* playingVoice() const noexcept;

        void release() noexcept; // release de la note en cours (pas des fondus)
        void stop() noexcept;

        bool isActive() const noexcept;
        const SampleVoice& voice (int index) const noexcept { return voices[static_cast<std::size_t> (index)]; }
        int currentVoice() const noexcept { return current; }

    private:
        std::array<SampleVoice, kVoicesPerTrack> voices {};
        int current = -1;
    };
}
