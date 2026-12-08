#include "Envelope.hpp"

void Envelope::prepare (double sampleRate)
{
    adsr.setSampleRate (sampleRate);
    applyParameters();
}

void Envelope::setParameters (const Parameters& newParameters)
{
    if (parameters == newParameters)
        return;

    parameters = newParameters;

    // Updating a running juce::ADSR can jump the envelope level (especially a
    // sustain change). Apply changes only between notes.
    if (! adsr.isActive())
        applyParameters();
}
