#pragma once

#include <cstddef>

namespace deep303 {

// Exponential slide / portamento circuit. The frequency follows a single-pole
// RC response toward a target frequency:
//   f[n] = target + (f[n-1] - target) * exp(-1 / (tau * fs))
// so the remaining distance to the target decays exponentially with time
// constant tau and the trajectory is strictly monotonic toward the target.
// When the remaining distance falls below a relative settle threshold the
// frequency snaps exactly onto the target to avoid denormal tails.
// Real-time safe: no heap allocation, no locks, no exceptions.
class SlideCircuit {
public:
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr double kMaxSampleRate = 768000.0;
    static constexpr double kMinTimeSeconds = 0.0005;
    static constexpr double kMaxTimeSeconds = 2.0;
    static constexpr double kDefaultTimeSeconds = 0.06;
    static constexpr double kDefaultFrequencyHz = 110.0;
    static constexpr double kSettleRelative = 1.0e-9;

    explicit SlideCircuit(double sampleRate = kDefaultSampleRate) noexcept;

    void setSampleRate(double sampleRate) noexcept;
    double sampleRate() const noexcept { return sampleRate_; }

    // Sets the RC time constant in seconds (clamped to the supported range).
    void setTimeConstant(double seconds) noexcept;
    double timeConstant() const noexcept { return timeConstant_; }

    // Per-sample decay factor exp(-1 / (tau * fs)), in (0, 1).
    double coefficient() const noexcept { return coeff_; }

    // Immediately sets current frequency and target to hz without gliding.
    void reset(double hz) noexcept;

    // Sets a new glide target. The current frequency glides toward it.
    void glideTo(double targetHz) noexcept;

    double target() const noexcept { return target_; }
    double frequency() const noexcept { return freq_; }
    bool isSliding() const noexcept { return sliding_; }

    // Advances one sample and returns the new frequency in Hz.
    double next() noexcept;

    // Fills out[0..n) with successive frequency values. A null out is ignored.
    void process(double* out, std::size_t n) noexcept;

private:
    void updateCoefficient() noexcept;

    double sampleRate_;
    double timeConstant_;
    double coeff_;
    double freq_;
    double target_;
    bool sliding_;
};

}  // namespace deep303
