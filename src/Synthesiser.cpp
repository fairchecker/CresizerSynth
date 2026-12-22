#include "Synthesiser.hpp"

#include <cmath>

namespace
{
    constexpr float kSoftKnee = 0.7f;
    constexpr float kSoftCeiling = 0.95f;

    /** Linear below the knee, tanh-shaped above it, asymptotic to the ceiling. */
    float softClipSample (float value) noexcept
    {
        const float magnitude = std::abs (value);

        if (magnitude <= kSoftKnee)
            return value;

        const float range = kSoftCeiling - kSoftKnee;
        const float shaped = kSoftKnee + range * std::tanh ((magnitude - kSoftKnee) / range);
        return value < 0.0f ? -shaped : shaped;
    }
}

void CresizerSynthesiser::setNumVoices (int count)
{
    voices.clear();
    voices.resize (static_cast<size_t> (juce::jmax (0, count)));

    for (auto& voice : voices)
        voice.prepare (sampleRate);
}

void CresizerSynthesiser::prepare (double newSampleRate, const Effects::Parameters& initial)
{
    sampleRate = newSampleRate;
    effects_.prepare (sampleRate, initial);

    for (auto& voice : voices)
        voice.prepare (sampleRate);
}

void CresizerSynthesiser::setEnvelopeParameters (const Envelope::Parameters& newParameters)
{
    for (auto& voice : voices)
        voice.setEnvelopeParameters (newParameters);
}

void CresizerSynthesiser::setFilterParameters (const Filter::Parameters& newParameters)
{
    for (auto& voice : voices)
        voice.setFilterParameters (newParameters);
}

void CresizerSynthesiser::setWaveform (WaveformType newWaveformType)
{
    for (auto& voice : voices)
        voice.setWaveform (newWaveformType);
}

void CresizerSynthesiser::startNote (int midiNoteNumber, float velocity)
{
    // Same pitch: re-attack without cutting the running waveform.
    if (auto* existing = findVoiceForNote (midiNoteNumber))
    {
        // Still queued behind a steal fade: only refresh the queued velocity.
        if (existing->getCurrentNote() != midiNoteNumber)
            existing->stealNote (midiNoteNumber, velocity);
        else
            existing->retriggerNote (midiNoteNumber, velocity);

        existing->setStartOrder (++noteCounter);
        return;
    }

    if (auto* voice = findFreeVoice())
    {
        // findFreeVoice() falls back to the oldest active voice: fade it out first.
        if (voice->isVoiceActive())
            voice->stealNote (midiNoteNumber, velocity);
        else
            voice->startNote (midiNoteNumber, velocity);

        voice->setStartOrder (++noteCounter);
    }
}

void CresizerSynthesiser::stopNote (int midiNoteNumber, bool allowTailOff)
{
    if (auto* voice = findVoiceForNote (midiNoteNumber))
        voice->stopNote (0.0f, allowTailOff);
}

void CresizerSynthesiser::stopAllNotes (bool allowTailOff)
{
    if (! allowTailOff)
        effects_.clearDelay();

    for (auto& voice : voices)
        if (voice.isVoiceActive())
        {
            voice.cancelPendingNote();
            voice.stopNote (0.0f, allowTailOff);
        }
}

Voice* CresizerSynthesiser::findFreeVoice()
{
    for (auto& voice : voices)
        if (!voice.isVoiceActive())
            return &voice;

    if (voices.empty())
        return nullptr;

    // Voice stealing: prefer the oldest released voice over any held note.
    Voice* released = nullptr;

    for (auto& voice : voices)
        if (voice.isReleasing() && (released == nullptr || voice.getStartOrder() < released->getStartOrder()))
            released = &voice;

    return released != nullptr ? released : findOldestVoice();
}

Voice* CresizerSynthesiser::findVoiceForNote (int midiNoteNumber)
{
    for (auto& voice : voices)
        if (voice.isVoiceActive() && voice.getAssignedNote() == midiNoteNumber)
            return &voice;

    return nullptr;
}

Voice* CresizerSynthesiser::findOldestVoice()
{
    // Steal the oldest sounding voice (lowest startOrder = longest playing).
    Voice* oldest = nullptr;

    for (auto& voice : voices)
    {
        if (voice.isVoiceActive() && (oldest == nullptr || voice.getStartOrder() < oldest->getStartOrder()))
        {
            oldest = &voice;
        }
    }

    // If no active voice, steal the first one (it's already inactive).
    return oldest != nullptr ? oldest : (voices.empty() ? nullptr : &voices.front());
}

void CresizerSynthesiser::renderVoices (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    for (auto& voice : voices)
        voice.renderNextBlock (buffer, startSample, numSamples);

    // Process each MIDI-delimited span, including silence after note-off.
    // CC120 can therefore flush echoes at its exact sample offset.
    if (buffer.getNumChannels() == 0)
        return;

    auto* mono = buffer.getWritePointer (0, startSample);
    for (int i = 0; i < numSamples; ++i)
        mono[i] = effects_.processSample (mono[i]);
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, startSample, mono, numSamples);
}

void CresizerSynthesiser::applySoftLimit (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto* data = buffer.getWritePointer (channel);

        for (int sample = 0; sample < numSamples; ++sample)
            data[sample] = softClipSample (data[sample]);
    }
}

void CresizerSynthesiser::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    buffer.clear();

    int currentSample = 0;

    for (const auto metadata : midiMessages)
    {
        const auto eventPosition = juce::jlimit (0, buffer.getNumSamples(), metadata.samplePosition);

        if (eventPosition > currentSample)
        {
            renderVoices (buffer, currentSample, eventPosition - currentSample);
            currentSample = eventPosition;
        }

        // Long SysEx messages are irrelevant here and getMessage() may allocate.
        if (metadata.numBytes > 3)
            continue;
        const auto message = metadata.getMessage();

        if (message.isNoteOn())
            startNote (message.getNoteNumber(), message.getFloatVelocity());
        else if (message.isNoteOff())
            stopNote (message.getNoteNumber(), true);
        else if (message.isAllSoundOff())
            stopAllNotes (false);
        else if (message.isAllNotesOff())
            stopAllNotes (true);
    }

    if (currentSample < buffer.getNumSamples())
        renderVoices (buffer, currentSample, buffer.getNumSamples() - currentSample);
}
