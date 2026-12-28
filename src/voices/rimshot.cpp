#include "voices/rimshot.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

using rimshot_detail::flushTiny;

constexpr double kTwoPi = 2.0 * rimshot_detail::kPiValue;
constexpr double kLn1000 = 6.90775527898213705205;
constexpr double kDefaultRate = 48000.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;
constexpr double kSmoothingMs = 6.0;
constexpr double kPeakHoldMs = 50.0;
constexpr double kSilence = 1.0e-5;
constexpr double kDcCutoffHz = 25.0;
constexpr double kChokeMs = 3.0;
constexpr double kOutputGain = 0.7;
constexpr std::size_t kDesignInterval = 32;
constexpr std::array<double, rimshot_detail::kModeCount> kRatios{1.0, 2.36, 3.82, 5.61};
constexpr std::array<double, rimshot_detail::kModeCount> kDecayScale{1.0, 0.6, 0.38, 0.22};

double clampD(double value, double low, double high) noexcept {
    if (!std::isfinite(value)) {
        return low;
    }
    return value < low ? low : (value > high ? high : value);
}

double sanitizeRate(double sampleRate) noexcept {
    if (!std::isfinite(sampleRate)) {
        return kDefaultRate;
    }
    return clampD(sampleRate, kMinRate, kMaxRate);
}

double decayCoeff(double ms, double sampleRate) noexcept {
    const double samples = std::max(1.0, ms * 0.001 * sampleRate);
    return std::exp(-kLn1000 / samples);
}

}  // namespace

Rimshot::Rimshot() noexcept {
    oversampler_.design();
    setParams(RimshotParams{});
    current_ = target_;
}

void Rimshot::setSampleRate(double sampleRate) noexcept {
    sampleRate_ = sanitizeRate(sampleRate);
    designCountdown_ = 0;
    recomputeCoefficients();
}

void Rimshot::setParams(const RimshotParams& p) noexcept {
    params_.tune = clampD(p.tune, 300.0, 1400.0);
    params_.tone = clampD(p.tone, 0.0, 1.0);
    params_.decay = clampD(p.decay, 5.0, 400.0);
    params_.attack = clampD(p.attack, 0.02, 3.0);
    params_.transient = clampD(p.transient, 0.0, 1.0);
    params_.drive = clampD(p.drive, 0.0, 1.0);

    target_[kTune] = params_.tune;
    target_[kTone] = params_.tone;
    target_[kTransient] = params_.transient;
    target_[kDrive] = params_.drive;
    if (!active_) {
        current_ = target_;
    }
    designCountdown_ = 0;
    recomputeCoefficients();
}

void Rimshot::recomputeCoefficients() noexcept {
    const double sr = sampleRate_;
    smoothCoeff_ = 1.0 - decayCoeff(kSmoothingMs, sr);
    peakCoeff_ = decayCoeff(kPeakHoldMs, sr);
    dcR_ = std::exp(-kTwoPi * kDcCutoffHz / sr);
    pulseSamples_ = std::max<std::size_t>(
        2, static_cast<std::size_t>(std::llround(params_.attack * 0.001 * sr)));
}

void Rimshot::designModes(double tune, double tone) noexcept {
    const double sr = sampleRate_;
    const double maxHz = 0.45 * sr;
    const std::array<double, rimshot_detail::kModeCount> amps{
        1.0, 0.4 + 0.4 * tone, 0.25 + 0.35 * tone, 0.15 + 0.4 * tone};
    for (std::size_t i = 0; i < rimshot_detail::kModeCount; ++i) {
        const double f = clampD(tune * kRatios[i], 20.0, maxHz);
        const double w = kTwoPi * f / sr;
        const double samples = std::max(1.0, params_.decay * kDecayScale[i] * 0.001 * sr);
        const double r = std::exp(-kLn1000 / samples);
        modes_[i].a1 = 2.0 * r * std::cos(w);
        modes_[i].a2 = -r * r;
        modes_[i].b0 = (1.0 - r) * amps[i];
    }
}

void Rimshot::trigger(double velocity) noexcept {
    velocity_ = clampD(velocity, 0.0, 1.0);
    elapsed_ = 0;
    for (auto& mode : modes_) {
        mode.reset();
    }
    oversampler_.reset();
    dcX_ = 0.0;
    dcY_ = 0.0;
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    choking_ = false;
    designCountdown_ = 0;
    active_ = true;
}

void Rimshot::choke() noexcept {
    if (!active_ || choking_) {
        return;
    }
    choking_ = true;
    fadeStep_ = fadeGain_ / std::max(1.0, kChokeMs * 0.001 * sampleRate_);
}

void Rimshot::reset() noexcept {
    active_ = false;
    choking_ = false;
    for (auto& mode : modes_) {
        mode.reset();
    }
    oversampler_.reset();
    dcX_ = 0.0;
    dcY_ = 0.0;
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    velocity_ = 0.0;
    elapsed_ = 0;
}

double Rimshot::processSample() noexcept {
    if (!active_) {
        return 0.0;
    }

    for (std::size_t i = 0; i < kSmoothed; ++i) {
        current_[i] += (target_[i] - current_[i]) * smoothCoeff_;
    }
    const double tune = current_[kTune];
    const double tone = current_[kTone];
    const double transient = current_[kTransient];
    const double drive = current_[kDrive];

    double fade = fadeGain_;
    if (choking_) {
        fadeGain_ -= fadeStep_;
        if (fadeGain_ <= 0.0) {
            reset();
            return 0.0;
        }
        fade = fadeGain_;
    }

    if (designCountdown_ == 0) {
        designModes(tune, tone);
        designCountdown_ = kDesignInterval;
    }
    --designCountdown_;

    // Nonlinear stick excitation: raised-cosine contact pulse through a
    // polynomial force law, which adds even and odd contact harmonics.
    double excitation = 0.0;
    if (elapsed_ < pulseSamples_) {
        const double pos = (static_cast<double>(elapsed_) + 0.5) / static_cast<double>(pulseSamples_);
        const double x = 0.5 * (1.0 - std::cos(kTwoPi * pos));
        excitation = transient * 2.5 * x * x * (1.0 - 0.35 * x);
    }
    ++elapsed_;

    double modal = 0.0;
    for (auto& mode : modes_) {
        modal += mode.process(excitation);
    }

    // 4x oversampled nonlinear stage.
    std::array<double, rimshot_detail::kOversampleFactor> hi{};
    oversampler_.upsample(modal, hi);
    const double g = 1.0 + 4.0 * drive;
    const double norm = std::tanh(g);
    for (auto& s : hi) {
        const double biased = s + 0.18 * s * s;
        s = std::tanh(g * biased) / norm;
    }
    const double shaped = oversampler_.downsample(hi);

    // DC blocker removes the offset introduced by the asymmetric term.
    const double dcOut = shaped - dcX_ + dcR_ * dcY_;
    dcX_ = shaped;
    dcY_ = flushTiny(dcOut);

    const double out = dcOut * velocity_ * fade * kOutputGain;
    peak_ = std::max(std::fabs(out), peak_ * peakCoeff_);
    if (elapsed_ > pulseSamples_ && peak_ < kSilence) {
        active_ = false;
    }
    return out;
}

void Rimshot::render(float* left, float* right, std::size_t frames) noexcept {
    if (!active_ || left == nullptr || right == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < frames; ++i) {
        if (!active_) {
            break;
        }
        const float y = static_cast<float>(processSample());
        left[i] += y;
        right[i] += y;
    }
}

}  // namespace impact::voices
