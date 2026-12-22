#pragma once

#include "Effects.hpp"
#include "Envelope.hpp"
#include "Filter.hpp"
#include "Waveform.hpp"

struct SynthParameters
{
    Envelope::Parameters envelope;
    Filter::Parameters filter;
    Effects::Parameters effects;
    WaveformType waveform = WaveformType::sine;
    float masterGainDb = -6.0f;
};