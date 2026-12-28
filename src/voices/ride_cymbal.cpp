#include "voices/ride_cymbal.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

constexpr double kRideRatios[] = {1.0, 1.7, 2.46, 2.92, 3.67, 5.04, 6.29};
constexpr std::size_t kRideRatioCount = 7;
constexpr double kRideNoiseMix = 0.25;
constexpr double kTuneMinHz = 100.0;
constexpr double kTuneMaxHz = 1000.0;
constexpr double kDecayMinMs = 200.0;
constexpr double kDecayMaxMs = 8000.0;
constexpr double kAttackMinMs = 0.05;
constexpr double kAttackMaxMs = 10.0;

double clampD(double value, double low, double high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

double sanitize(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace

RideCymbal::RideCymbal() {
    bank_.setRatios(kRideRatios, kRideRatioCount);
    pushToBank();
}

void RideCymbal::prepare(double sampleRate, std::uint32_t seed) noexcept {
    bank_.setRatios(kRideRatios, kRideRatioCount);
    bank_.prepare(sampleRate, seed);
    pushToBank();
}

void RideCymbal::setParams(const RideCymbalParams& params) noexcept {
    params_.tune = clampD(sanitize(params.tune, 340.0), kTuneMinHz, kTuneMaxHz);
    params_.decay = clampD(sanitize(params.decay, 2600.0), kDecayMinMs, kDecayMaxMs);
    params_.tone = clampD(sanitize(params.tone, 0.55), 0.0, 1.0);
    params_.damping = clampD(sanitize(params.damping, 0.1), 0.0, 1.0);
    params_.bell = clampD(sanitize(params.bell, 0.55), 0.0, 1.0);
    params_.attack = clampD(sanitize(params.attack, 0.8), kAttackMinMs, kAttackMaxMs);
    params_.drive = clampD(sanitize(params.drive, 0.1), 0.0, 1.0);
    pushToBank();
}

void RideCymbal::pushToBank() noexcept {
    MetallicBankParams bp;
    bp.tuneHz = params_.tune;
    bp.decayMs = params_.decay;
    bp.tone = params_.tone;
    bp.damping = params_.damping;
    bp.bell = params_.bell;
    bp.attackMs = params_.attack;
    bp.noiseMix = kRideNoiseMix;
    bp.drive = params_.drive;
    bank_.setParams(bp);
}

void RideCymbal::trigger(double velocity) noexcept {
    bank_.trigger(velocity);
}

double RideCymbal::processSample() noexcept {
    return bank_.processSample();
}

void RideCymbal::render(double* out, std::size_t frames) noexcept {
    if (out == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        out[i] = bank_.processSample();
    }
}

void RideCymbal::reset() noexcept {
    bank_.reset();
}

}  // namespace impact::voices
