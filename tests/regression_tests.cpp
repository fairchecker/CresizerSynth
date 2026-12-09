// Regression tests for bugs found in review. Each case runs as its own CTest
// test: CresizerRegressionTests <case>.

#include "PluginProcessor.hpp"
#include "Synthesiser.hpp"
#include "Oscillator.hpp"
#include "params/ParameterIDs.hpp"

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
    int failures = 0;

    #define CHECK(condition) do { if (! (condition)) { std::fprintf (stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

    using Buffer = juce::AudioBuffer<float>;

    Buffer render (CresizerAudioProcessor& processor, juce::MidiBuffer midi = {}, int numSamples = 512)
    {
        Buffer buffer (1, numSamples);
        buffer.clear();
        processor.processBlock (buffer, midi);
        return buffer;
    }

    float level (const Buffer& b) { return b.getMagnitude (0, b.getNumSamples()); }

    juce::MidiBuffer noteOn (int note, float velocity = 1.0f)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, velocity), 0);
        return midi;
    }

    juce::MidiBuffer noteOff (int note)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        return midi;
    }

    void set (CresizerAudioProcessor& processor, const char* id, float value)
    {
        auto* parameter = processor.getAPVTS().getParameter (id);
        CHECK (parameter != nullptr);

        if (parameter != nullptr)
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }

    float maxStep (const Buffer& b, float previous)
    {
        float result = 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float sample = b.getSample (0, i);
            result = std::max (result, std::abs (sample - previous));
            previous = sample;
        }
        return result;
    }

    float last (const Buffer& b) { return b.getSample (0, b.getNumSamples() - 1); }

    // A note released while still queued behind a steal fade must not hang.
    void stuckNote()
    {
        CresizerAudioProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        for (int note = 60; note < 68; ++note)
            render (processor, noteOn (note));

        auto midi = noteOn (80);
        midi.addEvent (juce::MidiMessage::noteOff (1, 80), 20);
        render (processor, midi);

        for (int note = 60; note < 68; ++note)
            render (processor, noteOff (note));
        for (int i = 0; i < 200; ++i)
            render (processor);

        CHECK (level (render (processor)) < 1.0e-4f);
    }

    // After a cancelled steal the faded note stays silent and the voice is freed.
    void cancelledSteal()
    {
        CresizerSynthesiser synth;
        synth.setNumVoices (1);
        synth.prepare (48000.0);
        Buffer buffer (1, 4800);
        juce::MidiBuffer empty;

        synth.startNote (60, 1.0f);
        synth.processBlock (buffer, empty);
        synth.startNote (64, 1.0f);
        synth.stopNote (64);
        synth.processBlock (buffer, empty);

        CHECK (buffer.getMagnitude (0, 200, 4600) < 1.0e-6f);
        CHECK (synth.findVoiceForNote (60) == nullptr);
        CHECK (synth.findVoiceForNote (64) == nullptr);
    }

    // A released tail is stolen before an older note that is still held.
    void stealReleased()
    {
        CresizerSynthesiser synth;
        synth.setNumVoices (3);
        synth.prepare (48000.0);
        synth.setEnvelopeParameters ({ 0.01f, 0.1f, 0.8f, 5.0f });
        Buffer buffer (1, 4800);
        juce::MidiBuffer empty;

        for (int note : { 36, 60, 64 })
            synth.startNote (note, 1.0f);
        synth.processBlock (buffer, empty);
        synth.stopNote (60);
        synth.startNote (67, 1.0f);
        synth.processBlock (buffer, empty);

        CHECK (synth.findVoiceForNote (36) != nullptr);
        CHECK (synth.findVoiceForNote (60) == nullptr);
        CHECK (synth.findVoiceForNote (67) != nullptr);
    }

    // Closing the editor releases GUI notes only.
    void hostNotes()
    {
        CresizerAudioProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        render (processor, noteOn (60));
        processor.getKeyboardState().noteOn (1, 72, 1.0f);
        render (processor);

        processor.releaseGuiNotes();
        render (processor);

        CHECK (processor.getKeyboardState().isNoteOn (1, 60));
        CHECK (! processor.getKeyboardState().isNoteOn (1, 72));

        Buffer held;
        for (int i = 0; i < 100; ++i)
            held = render (processor);
        CHECK (level (held) > 0.05f);
    }

    // Automating the envelope must not cut a release tail when sustain is zero.
    void releaseAutomation()
    {
        CresizerAudioProcessor processor;
        set (processor, ParamID::sustain, 0.0f);
        set (processor, ParamID::decay, 5.0f);
        set (processor, ParamID::release, 5.0f);
        processor.prepareToPlay (48000.0, 512);

        render (processor, noteOn (60), 4800);
        const float before = level (render (processor, noteOff (60)));
        set (processor, ParamID::attack, 0.5f);
        render (processor);

        CHECK (level (render (processor)) > before * 0.5f);
    }

    // Shared by the click tests: hold a note, apply a change, measure the step.
    template <typename Change>
    void checkNoClick (Change change)
    {
        CresizerAudioProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        render (processor, noteOn (60, 0.3f), 9600);
        const auto before = render (processor);
        const float steady = maxStep (before, before.getSample (0, 0));

        const auto midi = change (processor);
        const auto after = render (processor, midi, 2048);

        // The new sound may be steeper than the old one, so compare with both.
        const auto settled = render (processor);
        const float newSteady = maxStep (settled, settled.getSample (0, 0));
        const float step = maxStep (after, last (before));

        std::printf ("steady %f, new steady %f, at change %f\n", steady, newSteady, step);
        CHECK (step < std::max (steady, newSteady) * 1.5f + 0.003f);
    }

    void retriggerVelocity()
    {
        checkNoClick ([] (CresizerAudioProcessor&) { return noteOn (60, 1.0f); });
    }

    void sustainAutomation()
    {
        checkNoClick ([] (CresizerAudioProcessor& p) { set (p, ParamID::sustain, 0.1f); return juce::MidiBuffer(); });
    }

    // Retriggering during release with sustain 0 must re-attack from the tail,
    // not reset the envelope to silence first.
    void retriggerDuringRelease()
    {
        CresizerAudioProcessor processor;
        set (processor, ParamID::attack, 1.0f);
        set (processor, ParamID::decay, 0.01f);
        set (processor, ParamID::sustain, 0.0f);
        set (processor, ParamID::release, 5.0f);
        processor.prepareToPlay (48000.0, 512);

        render (processor, noteOn (60), 2400);
        const auto tail = render (processor, noteOff (60));
        const float before = last (tail);
        const auto retriggered = render (processor, noteOn (60));

        const float step = std::abs (retriggered.getSample (0, 0) - before);
        std::printf ("tail %f, retrigger step %f\n", before, step);
        CHECK (step < 0.002f);
    }

    // Returning to triangle must not reuse stale integrator state.
    void triangleReturn()
    {
        constexpr double sampleRate = 48000.0;
        constexpr double frequency = 110.0;
        Oscillator oscillator;
        oscillator.prepare (sampleRate);
        oscillator.setFrequency (frequency);
        oscillator.setWaveform (WaveformType::triangle);

        const int beforeSwitch = 48100;
        for (int i = 0; i < beforeSwitch; ++i)
            oscillator.getNextSample();
        oscillator.setWaveform (WaveformType::sine);
        const int offSamples = 377;
        for (int i = 0; i < offSamples; ++i)
            oscillator.getNextSample();

        // Reconstruct the phase the oscillator must be at.
        const double increment = juce::MathConstants<double>::twoPi * frequency / sampleRate;
        const double phase = std::fmod ((beforeSwitch + offSamples) * increment,
                                        juce::MathConstants<double>::twoPi);
        const double expected = 4.0 * std::abs (phase / juce::MathConstants<double>::twoPi - 0.5) - 1.0;

        // Voice resets the target waveform before crossfading back to it.
        oscillator.resetWaveform (WaveformType::triangle);
        const float first = oscillator.calculateSample (WaveformType::triangle);
        CHECK (std::abs (first - expected) < 1.0e-5);

        float peak = 0.0f;
        for (int i = 0; i < 4800; ++i)
        {
            const float sample = oscillator.getNextSample();
            CHECK (std::isfinite (sample));
            peak = std::max (peak, std::abs (sample));
        }

        CHECK (peak <= 1.0f + 1.0e-5f);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    const struct { const char* name; void (*run)(); } cases[] = {
        { "stuck-note", stuckNote },
        { "cancelled-steal", cancelledSteal },
        { "steal-released", stealReleased },
        { "host-notes", hostNotes },
        { "release-automation", releaseAutomation },
        { "retrigger-velocity", retriggerVelocity },
        { "sustain-automation", sustainAutomation },
        { "retrigger-during-release", retriggerDuringRelease },
        { "triangle-return", triangleReturn },
    };

    for (const auto& test : cases)
        if (argc == 2 && std::strcmp (argv[1], test.name) == 0)
        {
            test.run();
            return failures == 0 ? 0 : 1;
        }

    std::fprintf (stderr, "usage: %s <case>\n", argv[0]);
    return 2;
}
