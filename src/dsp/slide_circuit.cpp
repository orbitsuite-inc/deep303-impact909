#include "slide_circuit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace deep303 {

namespace {

double sanitizeFinite(double v, double fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

}  // namespace

SlideCircuit::SlideCircuit(double sampleRate) noexcept
    : sampleRate_(kDefaultSampleRate)
    , timeConstant_(kDefaultTimeSeconds)
    , coeff_(0.0)
    , freq_(kDefaultFrequencyHz)
    , target_(kDefaultFrequencyHz)
    , sliding_(false) {
    setSampleRate(sampleRate);
}

void SlideCircuit::setSampleRate(double sampleRate) noexcept {
    sampleRate_ = std::clamp(sanitizeFinite(sampleRate, kDefaultSampleRate),
                             kMinSampleRate, kMaxSampleRate);
    updateCoefficient();
}

void SlideCircuit::setTimeConstant(double seconds) noexcept {
    timeConstant_ = std::clamp(sanitizeFinite(seconds, kDefaultTimeSeconds),
                               kMinTimeSeconds, kMaxTimeSeconds);
    updateCoefficient();
}

void SlideCircuit::updateCoefficient() noexcept {
    coeff_ = std::exp(-1.0 / (timeConstant_ * sampleRate_));
}

void SlideCircuit::reset(double hz) noexcept {
    const double f = std::max(0.0, sanitizeFinite(hz, kDefaultFrequencyHz));
    freq_ = f;
    target_ = f;
    sliding_ = false;
}

void SlideCircuit::glideTo(double targetHz) noexcept {
    target_ = std::max(0.0, sanitizeFinite(targetHz, target_));
    sliding_ = (freq_ != target_);
}

double SlideCircuit::next() noexcept {
    if (!sliding_) {
        return freq_;
    }
    const double diff = freq_ - target_;
    freq_ = target_ + diff * coeff_;
    const double threshold = kSettleRelative * std::max(1.0, std::fabs(target_));
    if (std::fabs(freq_ - target_) <= threshold) {
        freq_ = target_;
        sliding_ = false;
    }
    return freq_;
}

void SlideCircuit::process(double* out, std::size_t n) noexcept {
    if (out == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = next();
    }
}

}  // namespace deep303
