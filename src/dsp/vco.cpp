#include "vco.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace deep303 {

Vco::Vco() noexcept
    : sampleRate_(kDefaultSampleRate)
    , frequency_(kDefaultFrequencyHz)
    , phase_(0.0)
    , increment_(0.0)
    , tiltPole_(0.0)
    , tiltXPrev_(0.0)
    , tiltYPrev_(0.0)
    , waveform_(VcoWaveform::Saw) {
    updateIncrement();
    updateTilt();
}

void Vco::setSampleRate(double sampleRate) noexcept {
    double sr = sampleRate;
    if (!std::isfinite(sr)) {
        sr = kDefaultSampleRate;
    }
    sampleRate_ = std::clamp(sr, kMinSampleRate, kMaxSampleRate);
    updateIncrement();
    updateTilt();
}

void Vco::setFrequency(double hz) noexcept {
    if (!std::isfinite(hz)) {
        return;
    }
    const double maxHz = sampleRate_ * kMaxIncrement;
    frequency_ = std::clamp(hz, kMinFrequencyHz, maxHz);
    updateIncrement();
}

void Vco::setWaveform(VcoWaveform waveform) noexcept {
    waveform_ = waveform;
}

double Vco::process() noexcept {
    const double t = phase_;
    const double dt = increment_;
    double raw = 0.0;

    if (waveform_ == VcoWaveform::Saw) {
        raw = 2.0 * t - 1.0 - polyBlep(t, dt);
    } else {
        double t2 = t + 0.5;
        if (t2 >= 1.0) {
            t2 -= 1.0;
        }
        raw = (t < 0.5 ? 1.0 : -1.0) + polyBlep(t, dt) - polyBlep(t2, dt);
    }

    // 303-style tilt: one-pole high-pass of the raw wave mixed back in,
    // producing a slight sag across each cycle.
    double hp = raw - tiltXPrev_ + tiltPole_ * tiltYPrev_;
    hp = flushTiny(hp);
    tiltXPrev_ = raw;
    tiltYPrev_ = hp;

    const double out = raw + kTiltAmount * hp;

    phase_ += dt;
    if (phase_ >= 1.0) {
        phase_ -= 1.0;
    }
    if (phase_ < 0.0) {
        phase_ = 0.0;
    }

    return out;
}

void Vco::reset() noexcept {
    phase_ = 0.0;
    tiltXPrev_ = 0.0;
    tiltYPrev_ = 0.0;
}

double Vco::sampleRate() const noexcept {
    return sampleRate_;
}

double Vco::frequency() const noexcept {
    return frequency_;
}

VcoWaveform Vco::waveform() const noexcept {
    return waveform_;
}

double Vco::phase() const noexcept {
    return phase_;
}

void Vco::updateIncrement() noexcept {
    double inc = frequency_ / sampleRate_;
    if (!std::isfinite(inc) || inc < 0.0) {
        inc = 0.0;
    }
    increment_ = std::min(inc, kMaxIncrement);
}

void Vco::updateTilt() noexcept {
    tiltPole_ = std::exp(-2.0 * kPi * kTiltCutoffHz / sampleRate_);
}

double Vco::polyBlep(double t, double dt) noexcept {
    if (dt <= 0.0) {
        return 0.0;
    }
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

double Vco::flushTiny(double x) noexcept {
    return (std::fabs(x) < kDenormalFloor) ? 0.0 : x;
}

} // namespace deep303
