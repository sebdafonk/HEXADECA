#include "ExportValues.h"
#include "ExportWriter.h"
#include "ImportFxKnobs.h"
#include "ImportTone.h"

#include <decatrack/core/fx/FxKnobs.h>

#include <algorithm>
#include <cmath>

// Les deux effets des 32 octets (ExportLocks.cpp) : filtre, EQ, delay, reverb, autres effets.
namespace decatrack::external
{
    namespace
    {
        void writeFilter (Writer& w, std::size_t at, SetExportReport& report)
        {
            const int type = static_cast<int> (w.sound.param (ParamId::FilterType) + 0.5f);
            const auto range = [type] (float frequency, float highCut) -> std::array<std::uint8_t, 2>
            {
                using fx::FilterType;
                const bool cut = highCut < 19999.0f;

                switch (static_cast<FilterType> (type))
                {
                    case FilterType::LowPass: return { 0, cutoffByte (std::min (frequency, highCut)) };
                    case FilterType::HighPass:
                    {
                        const auto base = cutoffByte (frequency);
                        return { base, cut ? byteOf (cutoffByte (highCut) - base) : std::uint8_t { 127 } };
                    }
                    case FilterType::BandPass: return { byteOf (cutoffByte (frequency) - 6), 12 };
                    case FilterType::Notch:    return { 0, 127 };
                    case FilterType::Off:      break;
                }

                return { 0, cutoffByte (highCut) };
            };

            const bool frequency = w.take (ParamId::FilterFreq), highCut = w.take (ParamId::FilterHighCut);

            if (frequency || highCut)
            {
                const auto bytes = range (w.value (ParamId::FilterFreq), w.value (ParamId::FilterHighCut));
                const auto base = range (w.sound.param (ParamId::FilterFreq), w.sound.param (ParamId::FilterHighCut));

                // Le verrou s'écrit même s'il vaut le réglage de la part : un trigless lock y revient.
                const std::size_t own = type == static_cast<int> (fx::FilterType::LowPass) ? 1 : 0;

                for (std::size_t i = 0; i < 2; ++i)
                    if (w.step == nullptr || bytes[i] != base[i] || (frequency && i == own) || (highCut && i == 1))
                        w.put (at + i, bytes[i]);
            }

            if (w.take (ParamId::FilterReso))
                w.put (at + 2, unitByte (w.value (ParamId::FilterReso)));
            if (w.take (ParamId::FilterEnvDepth))
                w.put (at + 3, byteOf (64.0 + w.value (ParamId::FilterEnvDepth) * 8.0));
            if (w.take (ParamId::FilterAttack))
                w.put (at + 4, timeByte (w.value (ParamId::FilterAttack)));
            if (w.take (ParamId::FilterDecay))
                w.put (at + 5, timeByte (w.value (ParamId::FilterDecay)));

            if (w.step == nullptr)
            {
                report.approximate ("filter: cutoff, resonance and envelope, check by ear");
                report.approximate ("band-pass filter: written as a narrow band", type == 2 ? 1 : 0);
                report.leave ("notch filter (the machine does not have it)", type == 4 ? 1 : 0);
            }
        }

        void writeDelay (Writer& w, int fx, std::size_t at)
        {
            const auto knob = [fx] (int k) { return model::fxKnobParam (fx, k); };

            if (w.plan.repeater)
            {
                // Le son sec passe, les échos ne s'entendent que gelés : SEND ramené à 0.
                if (w.step == nullptr)
                {
                    w.put (at + 2, 127);
                    w.put (at + 5, 127);
                }
                else if (w.take (ParamId::Freeze) && w.value (ParamId::Freeze) >= 0.5f)
                    w.put (at + 5, 0);

                for (const int k : { 1, 2, 4, 5 })
                    w.ignore (knob (k));
                w.ignore (ParamId::DelaySend);
            }

            if (w.take (knob (0)))
            {
                const double position = w.value (knob (0));
                const double quarters = fx::knobs::delaySync (w.value (knob (3)))
                                            ? fx::knobs::delayDivisionQuarters (fx::knobs::delayDivision (position))
                                            : fx::knobs::delayFreeMs (position) / 1000.0 * w.plan.bpm / 60.0;
                w.put (at, byteOf (quarters * 64.0 - 1.0));
            }

            if (w.plan.repeater)
            {
                if (w.step == nullptr)
                    w.put (at + 4, 127); // WDTH : grand ouvert
                w.ignore (knob (3));
                return;
            }

            if (w.take (knob (1)))
                w.put (at + 1, unitByte (w.value (knob (1))));

            if (w.take (knob (5)))
            {
                const double mix = w.value (knob (5)), dry = w.plan.delayDir / 127.0;
                const double echoes = mix <= 0.5 ? 2.0 * mix * dry : 0.5 * dry / std::max (1.0e-3, 1.0 - mix);
                w.put (at + 2, byteOf (echoes * 127.0));
            }

            // TONE au réglage d'origine : BASE et WDTH restent grands ouverts (comme à l'import). TONE à fond
            // demande BASE à 1 : avec BASE 0 et WDTH 127, l'import rendrait le réglage d'origine.
            if (w.take (knob (2)) && std::abs (w.value (knob (2)) - 0.75f) > 1.0e-3f)
            {
                const float tone = w.value (knob (2));

                if (tone >= 0.999f)
                    w.put (at + 3, 1);

                w.put (at + 4, unitByte (tone));
            }

            if (w.take (ParamId::DelaySend))
                w.put (at + 5, unitByte (w.value (ParamId::DelaySend)));

            w.ignore (knob (3));
            w.ignore (knob (4));
        }

        void writeReverb (Writer& w, int fx, std::size_t at)
        {
            const auto knob = [fx] (int k) { return model::fxKnobParam (fx, k); };

            if (w.take (knob (0)))
                w.put (at, unitByte (w.value (knob (0))));
            if (w.take (knob (3)))
                w.put (at + 3, unitByte (w.value (knob (3))));
            if (w.take (knob (2)))
                w.put (at + 4, unitByte (1.0f - w.value (knob (2))));

            if (w.plan.reverbSend)
            {
                // MIXF : MIX dose ce qui entre ; le son sec reste entier.
                if (w.take (ParamId::ReverbSend))
                    w.put (at + 5, unitByte (w.value (ParamId::ReverbSend) * std::min (1.0f, w.sound.param (knob (5)) * 2.0f)));
                w.ignore (knob (5));
            }
            else
            {
                if (w.take (knob (5)))
                    w.put (at + 5, unitByte (w.value (knob (5))));
                w.ignore (ParamId::ReverbSend);
            }
        }
    }

    void writeEffects (Writer& w, SetExportReport& report)
    {
        for (std::size_t s = 0; s < 2; ++s)
        {
            const auto place = w.plan.fx[s];
            const std::size_t at = kLockFx + 6 * s;

            if (place.source == FxSource::Filler)
                continue;

            if (place.source == FxSource::Filter)
            {
                writeFilter (w, at, report);
                continue;
            }

            if (place.source == FxSource::Eq)
            {
                constexpr ParamId kBands[3][2] = { { ParamId::EqLowFreq, ParamId::EqLowGain },
                                                   { ParamId::EqMidFreq, ParamId::EqMidGain },
                                                   { ParamId::EqHighFreq, ParamId::EqHighGain } };

                for (std::size_t i = 0; i < 2; ++i)
                {
                    const int band = w.plan.eqBands[i];

                    if (band < 0)
                        continue;

                    const auto [frequency, gain] = kBands[band];

                    if (w.take (frequency))
                        w.put (at + 3 * i, cutoffByte (w.value (frequency)));
                    if (w.take (gain))
                        w.put (at + 3 * i + 1, eqGainByte (w.value (gain)));
                }

                report.approximate ("EQ: two bands, frequencies and gains, check by ear", w.step == nullptr ? 1 : 0);
                continue;
            }

            const int fx = place.source == FxSource::Fx1 ? 0 : 1;

            if (place.code == kDelayType)
                writeDelay (w, fx, at);
            else if (isReverbType (place.code))
                writeReverb (w, fx, at);
            else if (place.code == kLofiType)
            {
                for (const auto& entry : kLofiKnobs)
                    if (const auto id = model::fxKnobParam (fx, entry.knob); w.take (id))
                        w.put (at + entry.source, unitByte (w.value (id)));
            }
            else if (const auto* table = knobTableFor (place.code))
            {
                for (std::size_t i = 0; i < table->count; ++i)
                {
                    const auto& entry = table->entries[i];
                    const auto id = model::fxKnobParam (fx, entry.knob);

                    if (! w.take (id))
                        continue;

                    const double v = w.value (id);
                    const double byte = entry.centred ? (v <= 0.5 ? v * 128.0 : 64.0 + (v - 0.5) * 126.0)
                                                      : (entry.half ? (v - 0.5) * 254.0 : v * 127.0);
                    w.put (at + entry.source, byteOf (byte));
                }
            }

            report.approximate ("effect settings: check by ear", w.step == nullptr ? 1 : 0);
        }
    }
}
