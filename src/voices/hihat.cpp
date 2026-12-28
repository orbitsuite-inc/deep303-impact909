#include "voices/hihat.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

constexpr double kHiHatRatios[] = {1.0, 1.4471, 1.6170, 1.9265, 2.5028, 2.6637};
constexpr std::size_t kHiHatRatioCount = 6;
constexpr double kClosedDefaultDecayMs = 45.0;
constexpr double kOpenDefaultDecayMs = 320.0;
constexpr double kClosedDecayMinMs = 5.0;
constexpr double kClosedDecayMaxMs = 400.0;
constexpr double kOpenDecayMinMs = 50.0;
constexpr double kOpenDecayMaxMs = 4000.0;
constexpr double kTuneMinHz = 120.0;
constexpr double kTuneMaxHz = 1200.0;
constexpr double kClosedNoiseMix = 0.9;
constexpr double kOpenNoiseMix = 0.6;

double clampD(double value, double low, double high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

double sanitize(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace

HiHat::HiHat(HiHatKind kind) : kind_(kind) {
    params_.decay = kind_ == HiHatKind::Open ? kOpenDefaultDecayMs : kClosedDefaultDecayMs;
    bank_.setRatios(kHiHatRatios, kHiHatRatioCount);
    pushToBank();
}

void HiHat::prepare(double sampleRate, std::uint32_t seed) noexcept {
    bank_.setRatios(kHiHatRatios, kHiHatRatioCount);
    bank_.prepare(sampleRate, seed);
    pushToBank();
}

void HiHat::setParams(const HiHatParams& params) noexcept {
    const bool open = kind_ == HiHatKind::Open;
    params_.tune = clampD(sanitize(params.tune, 330.0), kTuneMinHz, kTuneMaxHz);
    if (open) {
        params_.decay = clampD(sanitize(params.decay, kOpenDefaultDecayMs), kOpenDecayMinMs, kOpenDecayMaxMs);
    } else {
        params_.decay = clampD(sanitize(params.decay, kClosedDefaultDecayMs), kClosedDecayMinMs, kClosedDecayMaxMs);
    }
    params_.tone = clampD(sanitize(params.tone, 0.6), 0.0, 1.0);
    params_.damping = clampD(sanitize(params.damping, 0.3), 0.0, 1.0);
    params_.bell = clampD(sanitize(params.bell, 0.0), 0.0, 1.0);
    params_.attack = clampD(sanitize(params.attack, 0.1), 0.02, 5.0);
    params_.drive = clampD(sanitize(params.drive, 0.1), 0.0, 1.0);
    pushToBank();
}

void HiHat::pushToBank() noexcept {
    MetallicBankParams bp;
    bp.tuneHz = params_.tune;
    bp.decayMs = params_.decay;
    bp.tone = params_.tone;
    bp.damping = params_.damping;
    bp.bell = params_.bell;
    bp.attackMs = params_.attack;
    bp.noiseMix = kind_ == HiHatKind::Open ? kOpenNoiseMix : kClosedNoiseMix;
    bp.drive = params_.drive;
    bank_.setParams(bp);
}

void HiHat::trigger(double velocity) noexcept {
    bank_.trigger(velocity);
}

bool HiHat::receiveChoke(ChokeGroup source, double fadeMs) noexcept {
    if (!isChokeable() || source != ChokeGroup::HiHat) {
        return false;
    }
    if (!bank_.isActive()) {
        return false;
    }
    bank_.beginFade(fadeMs);
    return true;
}

double HiHat::processSample() noexcept {
    return bank_.processSample();
}

void HiHat::render(double* out, std::size_t frames) noexcept {
    if (out == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        out[i] = bank_.processSample();
    }
}

void HiHat::reset() noexcept {
    bank_.reset();
}

bool dispatchHiHatTrigger(HiHat& triggered, HiHat& peer, double velocity) noexcept {
    triggered.trigger(velocity);
    if (!triggered.isChoker()) {
        return false;
    }
    return peer.receiveChoke(triggered.chokeGroup());
}

}  // namespace impact::voices
