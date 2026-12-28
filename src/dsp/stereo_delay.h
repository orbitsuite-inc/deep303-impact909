#pragma once

#include <cstddef>
#include <vector>

namespace deep303 {

// Tempo-synced stereo ping-pong delay with mix and feedback.
// The delay time is derived from the tempo (BPM) and a note division expressed
// in quarter-note beats (1.0 = quarter, 0.5 = eighth, 0.75 = dotted eighth):
//   delaySeconds = 60 / bpm * beats
// Each channel uses a fixed circular buffer allocated in prepare(), which must
// be called off the audio thread. processStereo() performs no allocation.
// Fractional delay times are read with linear interpolation. Feedback is
// clamped below kMaxFeedback and stored samples are limited, so the loop
// remains bounded for any finite input.
class StereoDelay {
public:
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 8000.0;
    static constexpr double kMaxSampleRate = 192000.0;
    static constexpr double kMaxDelaySeconds = 2.0;
    static constexpr double kMinBpm = 20.0;
    static constexpr double kMaxBpm = 300.0;
    static constexpr double kMinBeats = 0.0625;
    static constexpr double kMaxBeats = 16.0;
    static constexpr double kMaxFeedback = 0.95;

    StereoDelay();

    // Allocates the delay buffers for the given sample rate. Not real-time safe.
    void prepare(double sampleRate);

    // Clears the delay lines without allocating.
    void reset() noexcept;

    void setTempo(double bpm) noexcept;
    void setNoteDivision(double beats) noexcept;
    void setMix(double mix) noexcept;
    void setFeedback(double feedback) noexcept;

    // Processes one stereo sample frame.
    void processStereo(double inL, double inR, double& outL, double& outR) noexcept;

    double tempo() const noexcept;
    double noteDivision() const noexcept;
    double mix() const noexcept;
    double feedback() const noexcept;
    double sampleRate() const noexcept;
    double delayTimeSamples() const noexcept;
    double delayTimeSeconds() const noexcept;
    std::size_t bufferSize() const noexcept;

private:
    void updateDelay() noexcept;

    double sampleRate_;
    double bpm_;
    double beats_;
    double mix_;
    double feedback_;
    double delaySamples_;
    std::size_t size_;
    std::size_t writeIndex_;
    std::vector<double> bufL_;
    std::vector<double> bufR_;
};

}  // namespace deep303
