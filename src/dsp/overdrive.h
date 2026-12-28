#pragma once

#include <cstdint>

namespace deep303 {

// Shaping curve used by the overdrive stage.
// Soft: tanh saturation (smooth, tube-like).
// Hard: symmetric hard clipping (aggressive, distortion-like).
enum class OverdriveMode : std::uint8_t {
    Soft = 0,
    Hard = 1
};

// Acid overdrive / distortion with a drive amount and output compensation.
// Drive is a normalized amount in [0, 1] mapped to a pre-gain of up to
// kMaxDriveDb decibels. The shaped signal is scaled by a compensation gain
// (1 / sqrt(preGain)) so that perceived loudness does not explode with drive,
// followed by a user output level. The output magnitude is always bounded by
// kMaxOutputLevel and non-finite inputs are replaced with zero.
// Real-time safe: no heap allocation, no locks, no exceptions.
class Overdrive {
public:
    static constexpr double kMaxDriveDb = 40.0;
    static constexpr double kMaxOutputLevel = 2.0;

    Overdrive() noexcept;

    void setMode(OverdriveMode mode) noexcept;
    OverdriveMode mode() const noexcept;

    void setDrive(double amount) noexcept;
    double drive() const noexcept;

    void setOutputLevel(double level) noexcept;
    double outputLevel() const noexcept;

    double preGain() const noexcept;
    double compensationGain() const noexcept;

    void reset() noexcept;
    double process(double input) noexcept;

private:
    void updateGains() noexcept;

    OverdriveMode mode_;
    double drive_;
    double outputLevel_;
    double preGain_;
    double compensation_;
};

}  // namespace deep303
