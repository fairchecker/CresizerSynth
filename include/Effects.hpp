#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

// The voices currently feed a single mono bus mirrored to all output channels.
class Effects
{
public:
    struct Parameters
    {
        float rateHz = 4.0f;
        float depth = 0.0f;
        float driveDb = 12.0f;
        float distortionMix = 0.0f;
        float delayMs = 250.0f;
        float feedback = 0.35f;
        float delayMix = 0.0f;
    };

    static constexpr float maxFeedback = 0.8f;
    static constexpr float maxDelayMs = 1000.0f;

    // Only prepare allocates. The first snapshot is applied without a ramp.
    void prepare (double sampleRate, const Parameters& initial);
    void setParameters (const Parameters& parameters) noexcept;
    void clearDelay() noexcept;
    float processSample (float input) noexcept;

private:
    double sampleRate_ = 44100.0;
    double phase_ = 0.0;
    juce::SmoothedValue<float> rate_, depth_, drive_, distortionMix_, feedback_, delayMix_;
    juce::SmoothedValue<float> tapMix_;
    double activeDelay_ = 1.0, nextDelay_ = 1.0, requestedDelay_ = 1.0;
    std::vector<float> line_;
    int write_ = 0, valid_ = 0;

    float readTap (int age) const noexcept;
    float interpolate (double age) const noexcept;
};
