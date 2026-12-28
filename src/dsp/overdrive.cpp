#include "overdrive.h"

#include <algorithm>
#include <cmath>

namespace deep303 {

namespace {

double sanitize(double v, double fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

double clampUnit(double v) noexcept {
    return std::clamp(sanitize(v, 0.0), 0.0, 1.0);
}

}  // namespace

Overdrive::Overdrive() noexcept
    : mode_(OverdriveMode::Soft)
    , drive_(0.0)
    , outputLevel_(1.0)
    , preGain_(1.0)
    , compensation_(1.0) {
    updateGains();
}

void Overdrive::setMode(OverdriveMode mode) noexcept {
    mode_ = mode;
    updateGains();
}

OverdriveMode Overdrive::mode() const noexcept {
    return mode_;
}

void Overdrive::setDrive(double amount) noexcept {
    drive_ = clampUnit(amount);
    updateGains();
}

double Overdrive::drive() const noexcept {
    return drive_;
}

void Overdrive::setOutputLevel(double level) noexcept {
    outputLevel_ = std::clamp(sanitize(level, 1.0), 0.0, kMaxOutputLevel);
}

double Overdrive::outputLevel() const noexcept {
    return outputLevel_;
}

double Overdrive::preGain() const noexcept {
    return preGain_;
}

double Overdrive::compensationGain() const noexcept {
    return compensation_;
}

void Overdrive::reset() noexcept {
    // Stateless shaper: nothing to clear. Kept for interface symmetry.
}

double Overdrive::process(double input) noexcept {
    const double x = sanitize(input, 0.0) * preGain_;
    double shaped = 0.0;
    if (mode_ == OverdriveMode::Soft) {
        shaped = std::tanh(x);
    } else {
        shaped = std::clamp(x, -1.0, 1.0);
    }
    const double y = shaped * compensation_ * outputLevel_;
    return sanitize(y, 0.0);
}

void Overdrive::updateGains() noexcept {
    const double driveDb = drive_ * kMaxDriveDb;
    preGain_ = std::pow(10.0, driveDb / 20.0);
    // Power-law loudness compensation: unity at zero drive, decreasing as the
    // pre-gain grows so the saturated output level stays controlled.
    compensation_ = 1.0 / std::sqrt(preGain_);
}

}  // namespace deep303
