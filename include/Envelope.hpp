#pragma once

#include <JuceHeader.h>

/** ADSR envelope.

    Times are in seconds, sustain is a level in [0, 1].
*/
class Envelope
{
public:
    struct Parameters
    {
        float attack  = 0.01f;
        float decay   = 0.10f;
        float sustain = 0.80f;
        float release = 0.20f;

        bool operator== (const Parameters& other) const noexcept
        {
            return attack == other.attack
                && decay == other.decay
                && sustain == other.sustain
                && release == other.release;
        }

        bool operator!= (const Parameters& other) const noexcept
        {
            return !(*this == other);
        }
    };

    Envelope() { apply (parameters.sustain); }

    /** Called once before rendering; sets the rate used by juce::ADSR. */
    void prepare (double sampleRate);

    /** Apply on the audio thread, or while rendering is stopped.

        Sustain changes are ramped on a sounding envelope. Changes made during
        the release stage take effect from the next note, so they cannot cut or
        reshape a running tail.
    */
    void setParameters (const Parameters& newParameters);

    void noteOn();
    void noteOff();
    void reset();

    bool  isActive() const  { return adsr.isActive(); }
    float getNextSample();

private:
    void apply (float sustainLevel);
    void applyNow();

    juce::ADSR adsr;
    Parameters parameters;
    juce::SmoothedValue<float> sustain_ { 0.80f };
    bool releasing_ = false;
};
