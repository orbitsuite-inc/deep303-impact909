#include "diode_ladder_filter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace deep303 {

namespace {

constexpr double kInputLimit = 16.0;
constexpr double kStateBound = 8.0;
constexpr double kUBound = 64.0;
constexpr double kDenormalFloor = 1.0e-30;
constexpr double kEnvAttackSeconds = 0.002;
constexpr double kEnvReleaseSeconds = 0.150;
constexpr double kSquelchOctaves = 0.9;
constexpr double kSquelchFeedbackDepth = 0.25;

double sanitize(double v) noexcept {
    return std::isfinite(v) ? v : 0.0;
}

double flushDenormal(double v) noexcept {
    return (std::fabs(v) < kDenormalFloor) ? 0.0 : v;
}

}  // namespace

DiodeLadderFilter::DiodeLadderFilter(double sampleRate) noexcept
    : sampleRate_(kDefaultSampleRate)
    , cutoffHz_(kDefaultCutoffHz)
    , resonance_(0.0)
    , squelch_(0.0)
    , drive_(1.0)
    , bigG_(0.0)
    , appliedCutoffHz_(-1.0)
    , state_{0.0, 0.0, 0.0, 0.0}
    , lastOutput_(0.0)
    , envelope_(0.0)
    , attackCoef_(0.0)
    , releaseCoef_(0.0) {
    setSampleRate(sampleRate);
}

void DiodeLadderFilter::setSampleRate(double sampleRate) noexcept {
    const double sr = std::isfinite(sampleRate) ? sampleRate : kDefaultSampleRate;
    sampleRate_ = std::clamp(sr, kMinSampleRate, kMaxSampleRate);
    attackCoef_ = 1.0 - std::exp(-1.0 / (kEnvAttackSeconds * sampleRate_));
    releaseCoef_ = 1.0 - std::exp(-1.0 / (kEnvReleaseSeconds * sampleRate_));
    appliedCutoffHz_ = -1.0;
    refreshCoefficients(cutoffHz_);
}

void DiodeLadderFilter::reset() noexcept {
    zeroStates();
    lastOutput_ = 0.0;
    envelope_ = 0.0;
}

void DiodeLadderFilter::zeroStates() noexcept {
    for (std::size_t i = 0; i < kStages; ++i) {
        state_[i] = 0.0;
    }
}

void DiodeLadderFilter::setCutoffHz(double hz) noexcept {
    if (!std::isfinite(hz)) {
        return;
    }
    cutoffHz_ = std::clamp(hz, kMinCutoffHz, sampleRate_ * kMaxCutoffRatio);
}

double DiodeLadderFilter::cutoffHz() const noexcept {
    return cutoffHz_;
}

void DiodeLadderFilter::setResonance(double amount) noexcept {
    if (!std::isfinite(amount)) {
        return;
    }
    resonance_ = std::clamp(amount, 0.0, 1.0);
}

double DiodeLadderFilter::resonance() const noexcept {
    return resonance_;
}

void DiodeLadderFilter::setSquelch(double amount) noexcept {
    if (!std::isfinite(amount)) {
        return;
    }
    squelch_ = std::clamp(amount, 0.0, 1.0);
}

double DiodeLadderFilter::squelch() const noexcept {
    return squelch_;
}

void DiodeLadderFilter::setInputDrive(double linearGain) noexcept {
    if (!std::isfinite(linearGain)) {
        return;
    }
    drive_ = std::clamp(linearGain, 0.0, kMaxInputDrive);
}

double DiodeLadderFilter::inputDrive() const noexcept {
    return drive_;
}

void DiodeLadderFilter::refreshCoefficients(double hz) noexcept {
    const double fc = std::clamp(hz, kMinCutoffHz, sampleRate_ * kMaxCutoffRatio);
    if (fc == appliedCutoffHz_) {
        return;
    }
    appliedCutoffHz_ = fc;
    const double g = std::tan(kPi * fc / sampleRate_);
    bigG_ = g / (1.0 + g);
}

double DiodeLadderFilter::evaluate(double u, double& dOut, double* stageOut) const noexcept {
    double in = u;
    double dIn = 1.0;
    for (std::size_t i = 0; i < kStages; ++i) {
        const double w = std::tanh(in);
        const double dw = (1.0 - w * w) * dIn;
        const double y = bigG_ * w + (1.0 - bigG_) * state_[i];
        dIn = bigG_ * dw;
        if (stageOut != nullptr) {
            stageOut[i] = y;
        }
        in = y;
    }
    dOut = dIn;
    return in;
}

double DiodeLadderFilter::processModulated(double input, double cutoffOctaves) noexcept {
    const double oct = std::isfinite(cutoffOctaves)
        ? std::clamp(cutoffOctaves, -kMaxModOctaves, kMaxModOctaves)
        : 0.0;
    const double env = std::min(envelope_, 1.0);
    const double fc = cutoffHz_ * std::exp2(oct - squelch_ * kSquelchOctaves * env);
    refreshCoefficients(fc);

    const double k = resonance_ * kMaxFeedback * (1.0 - kSquelchFeedbackDepth * squelch_ * env);
    const double x = std::clamp(sanitize(input) * drive_, -kInputLimit, kInputLimit);

    // Solve u = x - k * y3(u). The derivative of f(u) = u - x + k * y3(u) is
    // at least 1 because every stage gain is non-negative, so f is strictly
    // increasing and the Newton iteration is well behaved.
    double u = std::clamp(x - k * lastOutput_, -kUBound, kUBound);
    for (int it = 0; it < kNewtonIterations; ++it) {
        double d = 0.0;
        const double yEst = evaluate(u, d, nullptr);
        const double f = u - x + k * yEst;
        const double fp = 1.0 + k * d;
        u = std::clamp(u - f / fp, -kUBound, kUBound);
    }

    double stage[kStages] = {0.0, 0.0, 0.0, 0.0};
    double dummy = 0.0;
    double y = evaluate(u, dummy, stage);

    if (!std::isfinite(y)) {
        zeroStates();
        y = 0.0;
    } else {
        // Trapezoidal state update: s_new = 2 * y - s_old.
        for (std::size_t i = 0; i < kStages; ++i) {
            const double s = 2.0 * stage[i] - state_[i];
            state_[i] = flushDenormal(std::clamp(s, -kStateBound, kStateBound));
        }
    }

    y = std::clamp(y, -kStateBound, kStateBound);
    lastOutput_ = y;

    const double mag = std::fabs(y);
    const double coef = (mag > envelope_) ? attackCoef_ : releaseCoef_;
    envelope_ = flushDenormal(envelope_ + (mag - envelope_) * coef);
    return y;
}

double DiodeLadderFilter::process(double input) noexcept {
    return processModulated(input, 0.0);
}

void DiodeLadderFilter::processBlock(const double* input, double* output, std::size_t frames) noexcept {
    if (input == nullptr || output == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        output[i] = processModulated(input[i], 0.0);
    }
}

void DiodeLadderFilter::processBlockModulated(const double* input, const double* cutoffOctaves,
                                              double* output, std::size_t frames) noexcept {
    if (input == nullptr || output == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        const double oct = (cutoffOctaves != nullptr) ? cutoffOctaves[i] : 0.0;
        output[i] = processModulated(input[i], oct);
    }
}

}  // namespace deep303
