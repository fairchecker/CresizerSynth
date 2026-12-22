#pragma once

#include <JuceHeader.h>
#include <vector>
#include <cstdint>

#include "Effects.hpp"
#include "Voice.hpp"

/** Fixed-size polyphonic synthesiser.

    Owns its voices by value: setNumVoices() may allocate, so it must be called
    from the message thread (or before playback starts), never from processBlock().
*/
class CresizerSynthesiser
{
public:
    void setNumVoices (int count);
    void prepare (double newSampleRate, const Effects::Parameters& initial = {});
    void setEffectsParameters (const Effects::Parameters& p) noexcept { effects_.setParameters (p); }
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages);

    /** allowTailOff == true lets the envelope release; false cuts the sound. */
    void stopAllNotes (bool allowTailOff = false);

    void setEnvelopeParameters (const Envelope::Parameters& newParameters);
    void setFilterParameters (const Filter::Parameters& newParameters);

    /** Realtime-safe waveform selection propagated to all voices; no allocation. */
    void setWaveform (WaveformType newWaveformType);

    /** Soft-knee ceiling at 0.95 after master gain; linear below 0.7. */
    void applySoftLimit (juce::AudioBuffer<float>& buffer);

    void startNote (int midiNoteNumber, float velocity);
    void stopNote (int midiNoteNumber, bool allowTailOff = true);

    Voice* findFreeVoice();
    Voice* findVoiceForNote (int midiNoteNumber);
    Voice* findOldestVoice();

private:
    void renderVoices (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);

    Effects effects_;
    std::vector<Voice> voices;
    double sampleRate = 44100.0;
    uint64_t noteCounter = 0;
};
