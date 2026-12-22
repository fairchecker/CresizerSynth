#include "Effects.hpp"
#include <algorithm>
#include <cmath>

void Effects::prepare (double sampleRate, const Parameters& initial)
{
    sampleRate_ = std::max (1.0, sampleRate);
    phase_ = 0.0;
    line_.resize (static_cast<size_t> (std::ceil (sampleRate_ * maxDelayMs / 1000.0)) + 2);
    clearDelay();

    setParameters (initial);
    // reset() snaps each smoother to its target before starting playback.
    for (auto* control : { &rate_, &depth_, &drive_, &distortionMix_, &feedback_, &delayMix_ })
        control->reset (sampleRate_, 0.01);
    tapMix_.reset (sampleRate_, 0.02);
    activeDelay_ = nextDelay_ = requestedDelay_;
}

void Effects::setParameters (const Parameters& p) noexcept
{
    rate_.setTargetValue (std::clamp (p.rateHz, 0.05f, 20.0f));
    depth_.setTargetValue (std::clamp (p.depth, 0.0f, 1.0f));
    drive_.setTargetValue (juce::Decibels::decibelsToGain (std::clamp (p.driveDb, 0.0f, 30.0f)));
    distortionMix_.setTargetValue (std::clamp (p.distortionMix, 0.0f, 1.0f));
    requestedDelay_ = std::max (1.0, sampleRate_ * std::clamp (p.delayMs, 1.0f, maxDelayMs) / 1000.0);
    feedback_.setTargetValue (std::clamp (p.feedback, 0.0f, maxFeedback));
    delayMix_.setTargetValue (std::clamp (p.delayMix, 0.0f, 1.0f));
}

void Effects::clearDelay() noexcept
{
    // Invalidate history in O(1), including for a mid-block MIDI panic.
    write_ = valid_ = 0;
    activeDelay_ = nextDelay_ = requestedDelay_;
    tapMix_.setCurrentAndTargetValue (1.0f);
}

float Effects::readTap (int age) const noexcept
{
    if (age > valid_)
        return 0.0f;
    const int index = write_ - age;
    return line_[static_cast<size_t> (index < 0 ? index + static_cast<int> (line_.size()) : index)];
}

float Effects::interpolate (double delay) const noexcept
{
    const int age = static_cast<int> (delay);
    const float first = readTap (age);
    return first + static_cast<float> (delay - age) * (readTap (age + 1) - first);
}

float Effects::processSample (float input) noexcept
{
    // Free-running unipolar sine: begin at unity and never boost the dry bus.
    const float depth = depth_.getNextValue();
    if (depth > 0.0f)
        input *= 1.0f - depth * 0.5f * (1.0f - static_cast<float> (std::cos (phase_ * juce::MathConstants<double>::twoPi)));
    phase_ += rate_.getNextValue() / sampleRate_;
    phase_ -= std::floor (phase_);

    const float drive = drive_.getNextValue();
    const float distortion = distortionMix_.getNextValue();
    if (distortion > 0.0f)
        input += distortion * (std::tanh (drive * input) - input);

    const float mix = delayMix_.getNextValue();
    const float feedback = feedback_.getNextValue();
    if (mix == 0.0f || line_.empty())
    {
        if (valid_ != 0 || activeDelay_ != requestedDelay_)
            clearDelay();
        return input;
    }

    // Crossfade fixed taps instead of sweeping the read head across the buffer.
    // While fading, coalesce rapid automation to the latest requested time.
    if (! tapMix_.isSmoothing() && activeDelay_ != requestedDelay_)
    {
        nextDelay_ = requestedDelay_;
        tapMix_.setCurrentAndTargetValue (0.0f);
        tapMix_.setTargetValue (1.0f);
        if (! tapMix_.isSmoothing())
            activeDelay_ = nextDelay_;
    }

    float echo = interpolate (activeDelay_);
    if (tapMix_.isSmoothing())
    {
        echo += tapMix_.getNextValue() * (interpolate (nextDelay_) - echo);
        if (! tapMix_.isSmoothing())
            activeDelay_ = nextDelay_;
    }
    line_[static_cast<size_t> (write_)] = input + feedback * echo;
    if (++write_ == static_cast<int> (line_.size()))
        write_ = 0;
    valid_ = std::min (valid_ + 1, static_cast<int> (line_.size()));
    return (1.0f - mix) * input + mix * echo;
}
