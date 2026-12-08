#pragma once

#include <JuceHeader.h>
#include <array>
#include <memory>

#include "Waveform.hpp"

class Oscillator {
public:
    Oscillator();

    void prepare(double sampleRate);
    void reset();
    void setFrequency(double newFrequency);
    /** Realtime-safe: switches waveform without allocation or phase reset. */
    void setWaveform(WaveformType newWaveformType);
    WaveformType getWaveform() const noexcept { return currentWaveformType_; }
    float getNextSample();

    /** Reads a waveform at the current phase without advancing (for crossfades). */
    float calculateSample (WaveformType type);
    /** Advances the phase by one sample. */
    void advancePhase() noexcept;
    /** Clears a waveform's internal state before a crossfade starts. */
    void resetWaveform (WaveformType type) noexcept;

private:
    double phase_ = 0.0;
    double sample_rate_ = 44100.0;
    double frequency_ = 440.0;
    double phase_increment_ = 0.0;

    std::array<std::unique_ptr<Waveform>, 4> waveforms_;
    WaveformType currentWaveformType_ = WaveformType::sine;

    void updatePhaseIncrement();
};
