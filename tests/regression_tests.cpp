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
    void filterModes()
    {
        auto response = [] (FilterType type, double hz)
        {
            Filter f;
            f.prepare (48000.0);
            f.setParameters ({ 1000.0f, 0.4f, type });
            f.reset();
            double energy = 0.0;
            for (int i = 0; i < 9600; ++i)
            {
                const auto tone = std::sin (juce::MathConstants<double>::twoPi * hz * i / 48000.0);
                const auto sample = f.processSample (static_cast<float> (tone));
                if (i >= 4800)
                    energy += sample * sample;
            }
            return std::sqrt (energy / 2400.0);
        };
        CHECK (std::abs (response (FilterType::bandpass, 1000) - 1.0) < 0.001);
        CHECK (response (FilterType::notch, 1000) < 0.001);
        for (double hz : { 100.0, 10000.0 })
        {
            CHECK (response (FilterType::bandpass, hz) < 0.03);
            CHECK (response (FilterType::notch, hz) > 0.99);
        }

        CresizerAudioProcessor p;
        ParameterBridge bridge (p.getAPVTS());
        p.getAPVTS().getParameter (ParamID::filterType)->setValueNotifyingHost (1.0f);
        CHECK (bridge.read().filter.type == FilterType::highpass);
        set (p, ParamID::filterMode, 1);
        CHECK (bridge.read().filter.type == FilterType::bandpass);
        set (p, ParamID::filterMode, 2);
        CHECK (bridge.read().filter.type == FilterType::notch);
        set (p, ParamID::filterMode, 0);
        CHECK (bridge.read().filter.type == FilterType::highpass);
    }

    void tremoloAndDrive()
    {
        Effects fx;
        Effects::Parameters params;
        fx.prepare (48000, params);
        for (float x : { -1.5f, -0.3f, 0.0f, 0.1f, 1.5f })
            CHECK (fx.processSample (x) == x);

        params.depth = 1.0f;
        params.rateHz = 5.0f;
        fx.prepare (48000, params);
        for (int i = 0; i <= 9600; ++i)
        {
            const float out = fx.processSample (1.0f);
            if (i == 0 || i == 9600) CHECK (std::abs (out - 1.0f) < 1e-5f);
            if (i == 2400) CHECK (std::abs (out - 0.5f) < 1e-5f);
            if (i == 4800) CHECK (std::abs (out) < 1e-5f);
        }

        params.depth = 0.0f;
        params.driveDb = 20.0f;
        params.distortionMix = 1.0f;
        fx.prepare (48000, params);
        const float driven = fx.processSample (0.2f);
        CHECK (std::abs (driven - std::tanh (2.0f)) < 1e-5f);
        CHECK (std::abs (driven + fx.processSample (-0.2f)) < 1e-5f);
        params.distortionMix = 0.0f;
        fx.setParameters (params);
        CHECK (std::abs (fx.processSample (0.2f) - driven) < 0.003f);
        for (int i = 0; i < 480; ++i)
            fx.processSample (0.2f);
        CHECK (fx.processSample (0.2f) == 0.2f);
    }

    void delayImpulse()
    {
        Effects fx;
        Effects::Parameters p;
        p.delayMix = 1.0f;
        p.feedback = 0.5f;
        p.delayMs = 1000.0f;
        for (int rate : { 8000, 44100, 48000, 96000 })
        {
            fx.prepare (rate, p);
            float maxError = 0.0f;
            for (int i = 0; i <= 3 * rate; ++i)
            {
                const float y = fx.processSample (i == 0 ? 1.0f : 0.0f);
                const float expected = i == rate ? 1.0f : i == 2 * rate ? 0.5f : i == 3 * rate ? 0.25f : 0.0f;
                maxError = std::max (maxError, std::abs (y - expected));
            }
            CHECK (maxError < 1e-6f);
            fx.clearDelay();
            for (int i = 0; i <= rate; ++i)
                CHECK (fx.processSample (0.0f) == 0.0f);
        }

        p.delayMs = 1.5f;
        fx.prepare (11000, p);  // 16.5 samples
        for (int i = 0; i < 32; ++i)
        {
            const float out = fx.processSample (i == 0 ? 1.0f : 0.0f);
            CHECK (out == (i == 16 || i == 17 ? 0.5f : 0.0f));
        }
    }

    void delayAutomation()
    {
        Effects fx;
        Effects::Parameters p;
        p.delayMs = 1.0f;
        p.feedback = 0.0f;
        p.delayMix = 1.0f;
        fx.prepare (48000, p);
        auto tone = [] (int i) { return static_cast<float> (std::sin (i * juce::MathConstants<double>::twoPi / 240)); };
        float previous = 0.0f;
        for (int i = 0; i < 48000; ++i)
            previous = fx.processSample (tone (i));
        float peakStep = 0.0f;
        for (int i = 48000; i < 52000; ++i)
        {
            if (i == 48000 || i == 48100 || i == 48200)
            {
                p.delayMs = i == 48000 ? 999.0f : i == 48100 ? 7.0f : 153.0f;
                fx.setParameters (p);
            }
            const float out = fx.processSample (tone (i));
            peakStep = std::max (peakStep, std::abs (out - previous));
            if (i >= 51000)
                CHECK (std::abs (out - tone (i - 7344)) < 1e-5f);
            previous = out;
        }
        // A 200 Hz sine changes by at most 0.0262 per sample plus the crossfade.
        CHECK (peakStep < 0.03f);
    }

    void panicAndEcho()
    {
        Voice voice;
        voice.prepare (48000);
        voice.startNote (60, 1.0f);
        voice.stealNote (64, 1.0f);
        voice.stopNote (0, false);
        CHECK (! voice.isVoiceActive());

        CresizerAudioProcessor p;
        set (p, ParamID::delayTime, 10.0f);
        set (p, ParamID::delayMix, 1.0f);
        set (p, ParamID::delayFeedback, 0.75f);
        set (p, ParamID::release, 0.001f);
        p.prepareToPlay (48000, 512);
        auto midi = noteOn (69);
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 300);
        auto first = render (p, midi, 480);
        CHECK (level (first) == 0.0f);
        juce::MidiBuffer panic;
        panic.addEvent (juce::MidiMessage::allSoundOff (1), 145);
        const auto echo = render (p, panic);
        CHECK (echo.getMagnitude (0, 0, 145) > 0.001f);
        CHECK (echo.getMagnitude (0, 145, 367) == 0.0f);
        CHECK (level (render (p, {}, 1024)) == 0.0f);
    }

    void effectsState()
    {
        CresizerAudioProcessor p, restored;
        const struct { const char* id; float value; } settings[] = {
            { ParamID::filterMode, 2 }, { ParamID::lfoRate, 7.5f }, { ParamID::lfoDepth, 0.6f },
            { ParamID::distDrive, 15 }, { ParamID::distMix, 0.3f }, { ParamID::delayTime, 20 },
            { ParamID::delayFeedback, 0.65f }, { ParamID::delayMix, 0.4f }
        };
        set (p, ParamID::filterEnabled, 1);
        set (p, ParamID::filterCutoff, 440);
        // Notch removes A4 itself. Saw harmonics must survive the round-trip.
        set (p, ParamID::waveform, 1);
        set (p, ParamID::filterType, 1);
        auto legacy = p.getAPVTS().copyState();
        for (const auto& entry : settings)
        {
            legacy.removeChild (legacy.getChildWithProperty ("id", entry.id), nullptr);
            set (p, entry.id, entry.value);
        }
        juce::MemoryBlock state;
        p.getStateInformation (state);
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        for (const auto& entry : settings)
            CHECK (std::abs (restored.getAPVTS().getRawParameterValue (entry.id)->load() - entry.value) < 1e-4f);

        const auto wet = ParameterBridge (restored.getAPVTS()).read().effects;
        CHECK (std::abs (wet.rateHz - 7.5f) < 1e-4f && std::abs (wet.depth - 0.6f) < 1e-4f);
        CHECK (std::abs (wet.driveDb - 15.0f) < 1e-4f && std::abs (wet.distortionMix - 0.3f) < 1e-4f);
        CHECK (std::abs (wet.delayMs - 20.0f) < 1e-4f && std::abs (wet.feedback - 0.65f) < 1e-4f);
        CHECK (std::abs (wet.delayMix - 0.4f) < 1e-4f);

        p.prepareToPlay (48000, 4096);
        restored.prepareToPlay (48000, 128);
        const auto whole = render (p, noteOn (69), 4096);
        CHECK (level (whole) > 0.01f);
        for (int start = 0; start < 4096; start += 128)
        {
            const auto part = render (restored, start == 0 ? noteOn (69) : juce::MidiBuffer(), 128);
            CHECK (std::memcmp (part.getReadPointer (0), whole.getReadPointer (0, start), sizeof (float) * 128) == 0);
        }

        // Load a phase-4 preset into a processor previously running a wet patch.
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*legacy.createXml(), old);
        restored.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
        const auto dry = ParameterBridge (restored.getAPVTS()).read();
        CHECK (dry.filter.type == FilterType::highpass);
        CHECK (dry.effects.depth == 0 && dry.effects.distortionMix == 0 && dry.effects.delayMix == 0);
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
        { "filter-modes", filterModes },
        { "tremolo-drive", tremoloAndDrive },
        { "delay-impulse", delayImpulse },
        { "delay-automation", delayAutomation },
        { "panic-echo", panicAndEcho },
        { "effects-state", effectsState },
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
