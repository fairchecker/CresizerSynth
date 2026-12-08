#include "Oscillator.hpp"

#include "Waveform.hpp"

Oscillator::Oscillator()
{
    // Precreate all four waveforms for allocation-free realtime-safe switching.
    for (int i = 0; i < static_cast<int> (waveforms_.size ()); ++i)
        waveforms_[i] = createWaveform (static_cast<WaveformType> (i));

    currentWaveformType_ = WaveformType::sine;
    updatePhaseIncrement();
}

void Oscillator::prepare(double sampleRate)
{
    sample_rate_ = sampleRate;
    updatePhaseIncrement();

    for (auto& waveform : waveforms_)
        if (waveform != nullptr)
            waveform->prepare (sampleRate);
}

void Oscillator::reset()
{
    phase_ = 0.0;

    for (auto& waveform : waveforms_)
        if (waveform != nullptr)
            waveform->reset();
}

void Oscillator::setFrequency(double frequency)
{
    frequency_ = frequency;
    updatePhaseIncrement();
}

void Oscillator::updatePhaseIncrement()
{
    phase_increment_ = sample_rate_ > 0.0 && std::isfinite (frequency_)
        ? juce::MathConstants<double>::twoPi * juce::jlimit (0.0, 0.5, frequency_ / sample_rate_)
        : 0.0;
}

void Oscillator::setWaveform(WaveformType newWaveformType)
{
    const auto index = static_cast<int> (newWaveformType);
    if (index >= 0 && index < static_cast<int> (waveforms_.size ()) && waveforms_[index] != nullptr)
        currentWaveformType_ = newWaveformType;
}

float Oscillator::calculateSample (WaveformType type)
{
    const auto index = static_cast<int> (type);
    if (index >= 0 && index < static_cast<int> (waveforms_.size ()) && waveforms_[index] != nullptr)
        return static_cast<float> (waveforms_[index]->calculate (phase_, phase_increment_));

    return 0.0f;
}

void Oscillator::advancePhase() noexcept
{
    phase_ += phase_increment_;
    if (phase_ >= juce::MathConstants<double>::twoPi)
        phase_ -= juce::MathConstants<double>::twoPi;
}

void Oscillator::resetWaveform (WaveformType type) noexcept
{
    const auto index = static_cast<int> (type);
    if (index >= 0 && index < static_cast<int> (waveforms_.size ()) && waveforms_[index] != nullptr)
        waveforms_[index]->reset();
}

float Oscillator::getNextSample()
{
    const auto value = calculateSample (currentWaveformType_);
    advancePhase();
    return value;
}
