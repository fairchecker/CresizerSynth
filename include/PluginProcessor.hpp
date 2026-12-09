#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

#include "Synthesiser.hpp"
#include "params/ParameterLayout.hpp"
#include "integration/ParameterBridge.hpp"

class CresizerAudioProcessor : public juce::AudioProcessor,
                               private juce::MidiKeyboardState::Listener
{
public:
    CresizerAudioProcessor();
    ~CresizerAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** GUI uses attachments / host-notifying edits, not DSP setters. */
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts; }

    /** Owned here so on-screen / QWERTY notes survive editor close. */
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState_; }

    /** Releases on-screen / QWERTY notes, leaving notes held by the host alone. */
    void releaseGuiNotes();

private:
    void trackHostNotes (const juce::MidiBuffer& midiMessages) noexcept;

    // Per note, one bit per MIDI channel: set while the host holds that note.
    std::array<std::atomic<uint16_t>, 128> hostNotes_;

    void handleNoteOn (juce::MidiKeyboardState* source, int midiChannel,
                       int midiNoteNumber, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState* source, int midiChannel,
                        int midiNoteNumber, float velocity) override;

    juce::AudioProcessorValueTreeState apvts;   // ОБЯЗАТЕЛЬНО объявлен раньше bridge
    ParameterBridge bridge;
    CresizerSynthesiser synthesiser_;
    juce::MidiKeyboardState keyboardState_;
    std::atomic<int> keyboardEventsPending { 0 };
    juce::MidiBuffer mergedMidi_;   // preallocated: host MIDI + GUI keyboard events
    juce::SmoothedValue<float> masterGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CresizerAudioProcessor)
};
