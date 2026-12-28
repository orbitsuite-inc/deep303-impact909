#include "accent_circuit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace deep303 {

namespace {

constexpr double kDenormalFloor = 1.0e-30;
constexpr double kSettleEpsilon = 1.0e-12;

double sanitizeFinite(double v, double fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

double clamp01(double v) noexcept {
    return std::clamp(sanitizeFinite(v, 0.0), 0.0, 1.0);
}

}  // namespace

AccentCircuit::AccentCircuit(double sampleRate) noexcept
    : sampleRate_(kDefaultSampleRate)
    , smoothCoeff_(0.0)
    , level_(0.0)
    , target_(0.0)
    , consecutive_(0) {
    setSampleRate(sampleRate);
}

void AccentCircuit::setSampleRate(double sampleRate) noexcept {
    const double sr = std::clamp(sanitizeFinite(sampleRate, kDefaultSampleRate),
                                 kMinSampleRate, kMaxSampleRate);
    sampleRate_ = sr;
    smoothCoeff_ = std::exp(-1.0 / (kLevelAttackSeconds * sampleRate_));
}

void AccentCircuit::reset() noexcept {
    level_ = 0.0;
    target_ = 0.0;
    consecutive_ = 0;
}

void AccentCircuit::onStep(bool accented) noexcept {
    if (accented) {
        consecutive_ = std::min(consecutive_ + 1, kMaxConsecutive);
        target_ = 1.0 - std::exp(-kBuildRate * static_cast<double>(consecutive_));
    } else {
        consecutive_ = 0;
        target_ = 0.0;
    }
}

void AccentCircuit::advance(std::size_t samples) noexcept {
    if (samples == 0) {
        return;
    }
    const double decay = std::pow(smoothCoeff_, static_cast<double>(samples));
    level_ = target_ + (level_ - target_) * decay;
    if (std::fabs(level_ - target_) < kSettleEpsilon) {
        level_ = target_;
    }
    if (std::fabs(level_) < kDenormalFloor) {
        level_ = 0.0;
    }
}

AccentOutputs AccentCircuit::outputs(double accentAmount) const noexcept {
    const double amount = clamp01(accentAmount);
    const double lv = clamp01(level_) * amount;

    AccentOutputs out{};
    out.cutoffBoostOctaves = kCutoffBoostOctaves * lv;
    out.envModScale = 1.0 + kEnvModBoost * lv;
    out.decayScale = std::max(kMinDecayScale, 1.0 - kDecayShorten * lv);
    out.vcaPunchGain = 1.0 + kVcaPunch * lv;
    return out;
}

AccentOutputs AccentCircuit::neutral() noexcept {
    AccentOutputs out{};
    out.cutoffBoostOctaves = 0.0;
    out.envModScale = 1.0;
    out.decayScale = 1.0;
    out.vcaPunchGain = 1.0;
    return out;
}

}  // namespace deep303
