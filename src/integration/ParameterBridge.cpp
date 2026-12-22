#include "integration/ParameterBridge.hpp"

#include "params/ParameterIDs.hpp"

ParameterBridge::ParameterBridge (juce::AudioProcessorValueTreeState& stateToUse)
    : state (stateToUse)
{
    attack   = state.getRawParameterValue (ParamID::attack);
    decay    = state.getRawParameterValue (ParamID::decay);
    sustain  = state.getRawParameterValue (ParamID::sustain);
    release  = state.getRawParameterValue (ParamID::release);
    waveform = state.getRawParameterValue (ParamID::waveform);
    gain     = state.getRawParameterValue (ParamID::gain);
    filterCutoff    = state.getRawParameterValue (ParamID::filterCutoff);
    filterResonance = state.getRawParameterValue (ParamID::filterResonance);
    filterType      = state.getRawParameterValue (ParamID::filterType);
    filterEnabled   = state.getRawParameterValue (ParamID::filterEnabled);
    filterMode = state.getRawParameterValue (ParamID::filterMode);
    lfoRate = state.getRawParameterValue (ParamID::lfoRate);
    lfoDepth = state.getRawParameterValue (ParamID::lfoDepth);
    distDrive = state.getRawParameterValue (ParamID::distDrive);
    distMix = state.getRawParameterValue (ParamID::distMix);
    delayTime = state.getRawParameterValue (ParamID::delayTime);
    delayFeedback = state.getRawParameterValue (ParamID::delayFeedback);
    delayMix = state.getRawParameterValue (ParamID::delayMix);

    jassert (attack != nullptr && decay != nullptr && sustain != nullptr
             && release != nullptr && waveform != nullptr && gain != nullptr
             && filterCutoff != nullptr && filterResonance != nullptr && filterType != nullptr
             && filterEnabled != nullptr && filterMode && lfoRate && lfoDepth
             && distDrive && distMix && delayTime && delayFeedback && delayMix);
}

SynthParameters ParameterBridge::read() const
{
    SynthParameters p;

    p.envelope.attack  = attack->load (std::memory_order_relaxed);
    p.envelope.decay   = decay->load (std::memory_order_relaxed);
    p.envelope.sustain = sustain->load (std::memory_order_relaxed);
    p.envelope.release = release->load (std::memory_order_relaxed);

    p.waveform = static_cast<WaveformType> (juce::roundToInt (waveform->load (std::memory_order_relaxed)));
    p.masterGainDb = gain->load (std::memory_order_relaxed);

    p.filter.cutoffHz = filterCutoff->load (std::memory_order_relaxed);
    p.filter.resonance = filterResonance->load (std::memory_order_relaxed);
    p.filter.type = static_cast<FilterType> (juce::roundToInt (filterType->load (std::memory_order_relaxed)));
    p.filter.enabled = filterEnabled->load (std::memory_order_relaxed) > 0.5f;

    // Preserve filter.type's original two normalized host values.
    switch (juce::roundToInt (filterMode->load (std::memory_order_relaxed)))
    {
        case 1: p.filter.type = FilterType::bandpass; break;
        case 2: p.filter.type = FilterType::notch; break;
        default: break;
    }

    p.effects.rateHz = lfoRate->load (std::memory_order_relaxed);
    p.effects.depth = lfoDepth->load (std::memory_order_relaxed);
    p.effects.driveDb = distDrive->load (std::memory_order_relaxed);
    p.effects.distortionMix = distMix->load (std::memory_order_relaxed);
    p.effects.delayMs = delayTime->load (std::memory_order_relaxed);
    p.effects.feedback = delayFeedback->load (std::memory_order_relaxed);
    p.effects.delayMix = delayMix->load (std::memory_order_relaxed);
    return p;
}
