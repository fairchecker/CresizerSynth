#include "Voice.hpp"

namespace
{
    // Static per-voice headroom (1/sqrt(8)) so an 8-voice chord has room before
    // the output soft ceiling. Research: fixed trim beats dynamic 1/sqrt(N).
    constexpr float kVoiceHeadroom = 0.35355339f;
    constexpr float kStealFadeSeconds = 0.002f;   // 2 ms declick ramp
    constexpr double kVelocityRampSeconds = 0.005;
}

void Voice::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    oscillator.prepare (sampleRate);
    envelope.prepare (sampleRate);
    filter.prepare (sampleRate);
    velocityGain_.reset (sampleRate, kVelocityRampSeconds);
    reset();
}

void Voice::startNote (int midiNoteNumber, float newVelocity)
{
    pendingNote = -1;
    pendingVelocity = 0.0f;
    fadeSamplesRemaining = 0;
    fadeGain = 1.0f;
    fadeStep = 0.0f;

    currentNote = midiNoteNumber;
    velocityGain_.setCurrentAndTargetValue (newVelocity);
    releasing_ = false;

    oscillator.setFrequency (juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber));
    oscillator.reset();
    filter.reset();

    previousWaveformType_ = currentWaveformType_;
    hasPendingWaveform_ = false;
    waveformFadeSamplesRemaining = 0;
    waveformFadeGain = 0.0f;
    waveformFadeStep = 0.0f;

    envelope.reset();
    envelope.noteOn();
}

void Voice::retriggerNote (int midiNoteNumber, float newVelocity)
{
    // Cancelling a steal in progress keeps the old signal continuous.
    pendingNote = -1;
    pendingVelocity = 0.0f;
    fadeSamplesRemaining = 0;
    fadeGain = 1.0f;
    fadeStep = 0.0f;

    currentNote = midiNoteNumber;
    velocityGain_.setTargetValue (newVelocity);
    releasing_ = false;

    oscillator.setFrequency (juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber));
    // juce::ADSR::noteOn() re-enters attack from the current level: no jump.
    envelope.noteOn();
}

void Voice::stealNote (int midiNoteNumber, float newVelocity)
{
    if (!isVoiceActive())
    {
        startNote (midiNoteNumber, newVelocity);
        return;
    }

    pendingNote = midiNoteNumber;
    pendingVelocity = newVelocity;
    releasing_ = false;

    if (fadeSamplesRemaining == 0)
    {
        fadeSamplesRemaining = juce::jmax (1, static_cast<int> (kStealFadeSeconds * sampleRate));
        fadeGain = 1.0f;
        fadeStep = 1.0f / static_cast<float> (fadeSamplesRemaining);
    }
}

void Voice::cancelPendingNote() noexcept
{
    pendingNote = -1;
    pendingVelocity = 0.0f;
}

void Voice::stopNote (float, bool allowTailOff)
{
    releasing_ = true;

    if (! allowTailOff)
    {
        // A panic must also free a voice in the middle of a steal fade.
        reset();
    }
    else if (pendingNote >= 0)
    {
        // The queued note was released before it could start: drop it and let
        // the steal fade finish, which frees the voice.
        cancelPendingNote();
    }
    else
    {
        envelope.noteOff();
    }
}

void Voice::reset()
{
    envelope.reset();
    oscillator.reset();
    filter.reset();

    currentNote = -1;
    velocityGain_.setCurrentAndTargetValue (0.0f);
    releasing_ = false;

    previousWaveformType_ = currentWaveformType_;
    hasPendingWaveform_ = false;
    waveformFadeSamplesRemaining = 0;
    waveformFadeGain = 0.0f;
    waveformFadeStep = 0.0f;

    pendingNote = -1;
    pendingVelocity = 0.0f;
    fadeSamplesRemaining = 0;
    fadeGain = 1.0f;
    fadeStep = 0.0f;
}

void Voice::beginWaveformFade (WaveformType newWaveformType)
{
    previousWaveformType_ = currentWaveformType_;
    currentWaveformType_ = newWaveformType;
    oscillator.setWaveform (newWaveformType);
    oscillator.resetWaveform (newWaveformType);

    const auto fadeSamples = juce::jmax (1, static_cast<int> (0.003 * sampleRate));
    waveformFadeSamplesRemaining = fadeSamples;
    waveformFadeGain = 0.0f;
    waveformFadeStep = 1.0f / static_cast<float> (fadeSamples);
}

void Voice::setWaveform (WaveformType newWaveformType)
{
    if (newWaveformType == currentWaveformType_)
    {
        // Switching back to the audible waveform cancels a queued change.
        hasPendingWaveform_ = false;
        return;
    }

    if (! isVoiceActive())
    {
        currentWaveformType_ = newWaveformType;
        previousWaveformType_ = newWaveformType;
        hasPendingWaveform_ = false;
        waveformFadeSamplesRemaining = 0;
        oscillator.setWaveform (newWaveformType);
        return;
    }

    if (waveformFadeSamplesRemaining > 0)
    {
        // Finish the current crossfade first; a second jump inside 3 ms is rare.
        pendingWaveformType_ = newWaveformType;
        hasPendingWaveform_ = true;
        return;
    }

    beginWaveformFade (newWaveformType);
}

void Voice::setEnvelopeParameters (const Envelope::Parameters& newParameters)
{
    envelope.setParameters (newParameters);
}

void Voice::setFilterParameters (const Filter::Parameters& newParameters)
{
    filter.setParameters (newParameters);
}

void Voice::renderNextBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    if (!isVoiceActive())
        return;

    const auto numChannels = buffer.getNumChannels();

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const auto env = envelope.getNextSample();

        const auto newOsc = oscillator.calculateSample (currentWaveformType_);
        auto oscSample = newOsc;

        if (waveformFadeSamplesRemaining > 0)
        {
            const auto oldOsc = oscillator.calculateSample (previousWaveformType_);
            oscSample = oldOsc + (newOsc - oldOsc) * waveformFadeGain;

            waveformFadeGain = juce::jmin (1.0f, waveformFadeGain + waveformFadeStep);
            --waveformFadeSamplesRemaining;

            if (waveformFadeSamplesRemaining == 0)
            {
                previousWaveformType_ = currentWaveformType_;

                if (hasPendingWaveform_)
                {
                    const auto pending = pendingWaveformType_;
                    hasPendingWaveform_ = false;
                    beginWaveformFade (pending);
                }
            }
        }

        oscillator.advancePhase();

        const auto filtered = filter.processSample (oscSample);
        auto value = filtered * env * velocityGain_.getNextValue() * kVoiceHeadroom;

        if (fadeSamplesRemaining > 0)
        {
            value *= fadeGain;
            fadeGain = juce::jmax (0.0f, fadeGain - fadeStep);
            --fadeSamplesRemaining;

            if (fadeSamplesRemaining == 0)
            {
                const int note = pendingNote;
                const float pendingVel = pendingVelocity;
                // A cancelled steal has no note: reset() just frees the voice,
                // so the faded note cannot come back.
                reset();

                if (note >= 0)
                    startNote (note, pendingVel);
            }
        }

        for (int channel = 0; channel < numChannels; ++channel)
            buffer.addSample (channel, startSample + sample, value);
    }

    if (!envelope.isActive() && pendingNote < 0 && fadeSamplesRemaining == 0)
        currentNote = -1;
}
