#include "PluginProcessor.hpp"
#include "PluginEditor.hpp"

#include "params/ParameterIDs.hpp"

CresizerAudioProcessor::CresizerAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout()),
      bridge (apvts)
{
    for (auto& channels : hostNotes_)
        channels.store (0, std::memory_order_relaxed);

    synthesiser_.setNumVoices (8);
    keyboardState_.addListener (this);
}

CresizerAudioProcessor::~CresizerAudioProcessor()
{
    keyboardState_.removeListener (this);
}

void CresizerAudioProcessor::handleNoteOn (juce::MidiKeyboardState*, int, int, float)
{
    keyboardEventsPending.fetch_add (1, std::memory_order_release);
}

void CresizerAudioProcessor::handleNoteOff (juce::MidiKeyboardState*, int, int, float)
{
    keyboardEventsPending.fetch_add (1, std::memory_order_release);
}

void CresizerAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto params = bridge.read();
    synthesiser_.prepare (sampleRate, params.effects);

    // Reserve for dense host MIDI plus GUI keyboard events; avoids audio-thread
    // growth for reasonable blocks. (A sysex flood can still grow the buffer.)
    const auto midiCapacity = static_cast<size_t> (juce::jmax (64, samplesPerBlock)) * 8 + 4096;
    mergedMidi_.ensureSize (midiCapacity);

    masterGain.reset (sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.masterGainDb, -120.0f));
}

void CresizerAudioProcessor::releaseResources()
{
    keyboardState_.allNotesOff (0);
    synthesiser_.stopAllNotes();

    for (auto& channels : hostNotes_)
        channels.store (0, std::memory_order_relaxed);
}

void CresizerAudioProcessor::releaseGuiNotes()
{
    // noteOff() locks the keyboard state and ignores notes that are not held,
    // so no unlocked isNoteOn() probe is needed here.
    for (int note = 0; note < 128; ++note)
    {
        const auto hostChannels = hostNotes_[static_cast<size_t> (note)].load (std::memory_order_relaxed);

        for (int channel = 1; channel <= 16; ++channel)
            if ((hostChannels & (1u << (channel - 1))) == 0)
                keyboardState_.noteOff (channel, note, 0.0f);
    }
}

void CresizerAudioProcessor::trackHostNotes (const juce::MidiBuffer& midiMessages) noexcept
{
    for (const auto metadata : midiMessages)
    {
        // Channel voice messages are short, so getMessage() does not allocate.
        if (metadata.numBytes > 3)
            continue;

        const auto message = metadata.getMessage();

        if (message.isNoteOnOrOff())
        {
            auto& channels = hostNotes_[static_cast<size_t> (message.getNoteNumber())];
            const auto bit = static_cast<uint16_t> (1u << (message.getChannel() - 1));

            if (message.isNoteOn())
                channels.fetch_or (bit, std::memory_order_relaxed);
            else
                channels.fetch_and (static_cast<uint16_t> (~bit), std::memory_order_relaxed);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            const auto bit = static_cast<uint16_t> (1u << (message.getChannel() - 1));

            for (auto& channels : hostNotes_)
                channels.fetch_and (static_cast<uint16_t> (~bit), std::memory_order_relaxed);
        }
    }
}

void CresizerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // Some hosts send empty cycles; keep queued GUI events for the next block.
    if (buffer.getNumSamples() == 0)
        return;

    // Merge on-screen / QWERTY note events with MIDI arriving from the host.
    // mergedMidi_ keeps its capacity, so injecting GUI notes stays allocation-free.
    trackHostNotes (midiMessages);
    mergedMidi_.clear();
    mergedMidi_.addEvents (midiMessages, 0, -1, 0);

    // MidiKeyboardState's process call takes a short lock, so skip it on silent
    // blocks. Host MIDI still updates the on-screen keyboard state.
    const bool guiEventsPending = keyboardEventsPending.exchange (0, std::memory_order_acq_rel) > 0;
    if (guiEventsPending || ! midiMessages.isEmpty())
        keyboardState_.processNextMidiBuffer (mergedMidi_, 0, buffer.getNumSamples(), true);

    const auto params = bridge.read();

    synthesiser_.setEnvelopeParameters (params.envelope);
    synthesiser_.setFilterParameters (params.filter);
    synthesiser_.setWaveform (params.waveform);
    synthesiser_.setEffectsParameters (params.effects);
    synthesiser_.processBlock (buffer, mergedMidi_);

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (params.masterGainDb, -120.0f));
    masterGain.applyGain (buffer, buffer.getNumSamples());

    // Soft ceiling after gain; linear below 0.7, asymptotic to 0.95.
    synthesiser_.applySoftLimit (buffer);
}

juce::AudioProcessorEditor* CresizerAudioProcessor::createEditor()
{
    return new CresizerAudioProcessorEditor (*this);
}

bool CresizerAudioProcessor::hasEditor() const { return true; }
const juce::String CresizerAudioProcessor::getName() const { return JucePlugin_Name; }
bool CresizerAudioProcessor::acceptsMidi() const { return true; }
bool CresizerAudioProcessor::producesMidi() const { return false; }
double CresizerAudioProcessor::getTailLengthSeconds() const
{
    // Maximum release plus 64 one-second taps (0.8^63 < -120 dB).
    return 20.0 + 64.0 * Effects::maxDelayMs / 1000.0;
}
int CresizerAudioProcessor::getNumPrograms() { return 1; }
int CresizerAudioProcessor::getCurrentProgram() { return 0; }
void CresizerAudioProcessor::setCurrentProgram (int) {}
const juce::String CresizerAudioProcessor::getProgramName (int) { return {}; }
void CresizerAudioProcessor::changeProgramName (int, const juce::String&) {}
void CresizerAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CresizerAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto state = juce::ValueTree::fromXml (*xml);
        if (state.isValid() && state.hasType (apvts.state.getType()))
            apvts.replaceState (state);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CresizerAudioProcessor();
}
