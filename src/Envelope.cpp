#include "Envelope.hpp"

namespace
{
    constexpr double kSustainRampSeconds = 0.01;
}

void Envelope::prepare (double sampleRate)
{
    adsr.setSampleRate (sampleRate);
    sustain_.reset (sampleRate, kSustainRampSeconds);
    releasing_ = false;
    applyNow();
}

void Envelope::setParameters (const Parameters& newParameters)
{
    if (parameters == newParameters)
        return;

    parameters = newParameters;

    if (! adsr.isActive())
    {
        applyNow();
    }
    else if (! releasing_)
    {
        // juce::ADSR snaps the level to the sustain parameter every sample, so
        // ramp sustain instead of applying it as a step.
        sustain_.setTargetValue (parameters.sustain);
        apply (sustain_.getCurrentValue());
    }
}

void Envelope::noteOn()
{
    const bool wasReleasing = releasing_;
    releasing_ = false;

    if (! adsr.isActive())
    {
        applyNow();
    }
    else if (wasReleasing)
    {
        // Start the attack before applying deferred parameters: updating
        // juce::ADSR while it is still in release resets the level when
        // sustain is 0, which would cut the tail instead of re-attacking it.
        adsr.noteOn();
        sustain_.setTargetValue (parameters.sustain);
        apply (sustain_.getCurrentValue());
        return;
    }

    adsr.noteOn();
}

void Envelope::noteOff()
{
    releasing_ = true;
    adsr.noteOff();
}

void Envelope::reset()
{
    releasing_ = false;
    adsr.reset();
    applyNow();
}

float Envelope::getNextSample()
{
    if (! releasing_ && sustain_.isSmoothing())
        apply (sustain_.getNextValue());

    return adsr.getNextSample();
}

void Envelope::apply (float sustainLevel)
{
    adsr.setParameters ({ parameters.attack, parameters.decay, sustainLevel, parameters.release });
}

void Envelope::applyNow()
{
    sustain_.setCurrentAndTargetValue (parameters.sustain);
    apply (parameters.sustain);
}
