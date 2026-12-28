#include "voices/crash_cymbal.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

constexpr double kCrashRatios[] = {1.0, 1.5, 2.07, 2.73, 3.38, 4.61, 5.92, 7.13};
constexpr std::size_t kCrashRatioCount = 8;
constexpr double kCrashNoiseMix = 0.5;
constexpr double kTuneMinHz = 150.0;
constexpr double kTuneMaxHz = 1200.0;
constexpr double kDecayMinMs = 100.0;
constexpr double kDecayMaxMs = 8000.0;
constexpr double kAttackMinMs = 0.05;
constexpr double kAttackMaxMs = 20.0;

double clampD(double value, double low, double high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

double sanitize(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace

CrashCymbal::CrashCymbal() {
    bank_.setRatios(kCrashRatios, kCrashRatioCount);
    pushToBank();
}

void CrashCymbal::prepare(double sampleRate, std::uint32_t seed) noexcept {
    bank_.setRatios(kCrashRatios, kCrashRatioCount);
    bank_.prepare(sampleRate, seed);
    pushToBank();
}

void CrashCymbal::setParams(const CrashCymbalParams& params) noexcept {
    params_.tune = clampD(sanitize(params.tune, 420.0), kTuneMinHz, kTuneMaxHz);
    params_.decay = clampD(sanitize(params.decay, 1600.0), kDecayMinMs, kDecayMaxMs);
    params_.tone = clampD(sanitize(params.tone, 0.6), 0.0, 1.0);
    params_.damping = clampD(sanitize(params.damping, 0.25), 0.0, 1.0);
    params_.bell = clampD(sanitize(params.bell, 0.1), 0.0, 1.0);
    params_.attack = clampD(sanitize(params.attack, 2.0), kAttackMinMs, kAttackMaxMs);
    params_.drive = clampD(sanitize(params.drive, 0.15), 0.0, 1.0);
    pushToBank();
}

void CrashCymbal::pushToBank() noexcept {
    MetallicBankParams bp;
    bp.tuneHz = params_.tune;
    bp.decayMs = params_.decay;
    bp.tone = params_.tone;
    bp.damping = params_.damping;
    bp.bell = params_.bell;
    bp.attackMs = params_.attack;
    bp.noiseMix = kCrashNoiseMix;
    bp.drive = params_.drive;
    bank_.setParams(bp);
}

void CrashCymbal::trigger(double velocity) noexcept {
    bank_.trigger(velocity);
}

double CrashCymbal::processSample() noexcept {
    return bank_.processSample();
}

void CrashCymbal::render(double* out, std::size_t frames) noexcept {
    if (out == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        out[i] = bank_.processSample();
    }
}

void CrashCymbal::reset() noexcept {
    bank_.reset();
}

}  // namespace impact::voices
