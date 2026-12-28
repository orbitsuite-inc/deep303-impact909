#pragma once

#include <array>
#include <cstddef>

namespace deep303 {

// Tap tempo estimator. Averages the intervals between the most recent taps
// (up to kMaxTaps timestamps) to derive a BPM value clamped to
// [kMinBpm, kMaxBpm]. If no tap arrives within the timeout window the tap
// sequence restarts. Times are caller-supplied monotonic seconds, which keeps
// the estimator deterministic and testable.
class TapTempo {
public:
    static constexpr double kMinBpm = 20.0;
    static constexpr double kMaxBpm = 300.0;
    static constexpr double kDefaultTimeoutSeconds = 2.0;
    static constexpr double kMinTimeoutSeconds = 0.1;
    static constexpr double kMaxTimeoutSeconds = 10.0;
    static constexpr double kMinTapSpacingSeconds = 0.001;
    static constexpr std::size_t kMaxTaps = 8;

    explicit TapTempo(double timeoutSeconds = kDefaultTimeoutSeconds) noexcept;

    void setTimeoutSeconds(double seconds) noexcept;
    double timeoutSeconds() const noexcept;

    // Clears all taps and the current tempo estimate.
    void reset() noexcept;

    // Registers a tap at timeSeconds and returns the current BPM estimate.
    // Returns 0.0 until at least two taps are in the active window. Non-finite
    // times are ignored; duplicate taps closer than kMinTapSpacingSeconds are
    // ignored.
    double tap(double timeSeconds) noexcept;

    // Current BPM estimate in [kMinBpm, kMaxBpm], or 0.0 if none.
    double bpm() const noexcept;

    bool hasTempo() const noexcept;
    std::size_t tapCount() const noexcept;

private:
    void recomputeBpm() noexcept;

    double timeoutSeconds_;
    std::array<double, kMaxTaps> taps_;
    std::size_t count_;
    double bpm_;
};

}  // namespace deep303
