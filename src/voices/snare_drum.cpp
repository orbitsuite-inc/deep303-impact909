#include "voices/snare_drum.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

using snare_detail::flushTiny;

constexpr double kTwoPi = 2.0 * snare_detail::kPiValue;
constexpr double kLn1000 = 6.90775527898213705205;
constexpr double kDefaultRate = 48000.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;
constexpr double kSmoothingMs = 8.0;
constexpr double kPeakHoldMs = 50.0;
constexpr double kSilence = 1.0e-5;
constexpr double kDcCutoffHz = 25.0;
constexpr double kChokeMs = 3.0;
constexpr double kSweepMs = 12.0;
constexpr double kSweepDepth = 0.10;
constexpr double kShellRatio = 1.59;
constexpr double kSecondModeScale = 0.45;
constexpr double kNoiseBaseMs = 60.0;
constexpr double kNoiseDecayScale = 0.3;
constexpr double kClickHz = 2200.0;
constexpr double kClickDecayMs = 1.5;
constexpr double kOutputGain = 0.8;
constexpr std::uint32_t kNoiseSeed = 0x5EED5A1DU;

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

// Per-sample multiplier that brings an exponential envelope to -60 dB after ms.
double decayCoeff(double ms, double sampleRate) noexcept {
    const double samples = std::max(1.0, ms * 0.001 * sampleRate);
    return std::exp(-kLn1000 / samples);
}

}  // namespace

SnareDrum::SnareDrum() noexcept {
    setParams(SnareDrumParams{});
    current_ = target_;
}

void SnareDrum::setSampleRate(double sampleRate) noexcept {
    sampleRate_ = sanitizeRate(sampleRate);
    recomputeCoefficients();
}

void SnareDrum::setParams(const SnareDrumParams& p) noexcept {
    params_.tune = clampD(p.tune, 100.0, 400.0);
    params_.tone = clampD(p.tone, 0.0, 1.0);
    params_.snappy = clampD(p.snappy, 0.0, 1.0);
    params_.decay = clampD(p.decay, 30.0, 1500.0);
    params_.attack = clampD(p.attack, 0.05, 10.0);
    params_.transient = clampD(p.transient, 0.0, 1.0);
    params_.drive = clampD(p.drive, 0.0, 1.0);

    target_[kTune] = params_.tune;
    target_[kTone] = params_.tone;
    target_[kSnappy] = params_.snappy;
    target_[kTransient] = params_.transient;
    target_[kDrive] = params_.drive;
    if (!active_) {
        current_ = target_;
    }
    recomputeCoefficients();
}

void SnareDrum::recomputeCoefficients() noexcept {
    const double sr = sampleRate_;
    smoothCoeff_ = 1.0 - decayCoeff(kSmoothingMs, sr);
    bodyCoeff1_ = decayCoeff(params_.decay, sr);
    bodyCoeff2_ = decayCoeff(params_.decay * kSecondModeScale, sr);
    noiseCoeff_ = decayCoeff(kNoiseBaseMs + kNoiseDecayScale * params_.decay, sr);
    clickCoeff_ = decayCoeff(kClickDecayMs, sr);
    sweepCoeff_ = decayCoeff(kSweepMs, sr);
    peakCoeff_ = decayCoeff(kPeakHoldMs, sr);
    dcR_ = std::exp(-kTwoPi * kDcCutoffHz / sr);
    attackSamples_ = std::max<std::size_t>(
        1, static_cast<std::size_t>(std::llround(params_.attack * 0.001 * sr)));
}

void SnareDrum::trigger(double velocity) noexcept {
    velocity_ = clampD(velocity, 0.0, 1.0);
    env1_ = 1.0;
    env2_ = 0.5;
    noiseEnv_ = 1.0;
    clickEnv_ = 1.0;
    sweep_ = 1.0;
    phase1_ = 0.0;
    phase2_ = 0.0;
    clickPhase_ = 0.0;
    elapsed_ = 0;
    noise_.seed(kNoiseSeed);
    bandpass_.reset();
    dcX_ = 0.0;
    dcY_ = 0.0;
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    choking_ = false;
    active_ = true;
}

void SnareDrum::choke() noexcept {
    if (!active_ || choking_) {
        return;
    }
    choking_ = true;
    fadeStep_ = fadeGain_ / std::max(1.0, kChokeMs * 0.001 * sampleRate_);
}

void SnareDrum::reset() noexcept {
    active_ = false;
    choking_ = false;
    env1_ = 0.0;
    env2_ = 0.0;
    noiseEnv_ = 0.0;
    clickEnv_ = 0.0;
    sweep_ = 0.0;
    phase1_ = 0.0;
    phase2_ = 0.0;
    clickPhase_ = 0.0;
    dcX_ = 0.0;
    dcY_ = 0.0;
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    velocity_ = 0.0;
    elapsed_ = 0;
    bandpass_.reset();
}

double SnareDrum::processSample() noexcept {
    if (!active_) {
        return 0.0;
    }

    for (std::size_t i = 0; i < kSmoothed; ++i) {
        current_[i] += (target_[i] - current_[i]) * smoothCoeff_;
    }
    const double tune = current_[kTune];
    const double tone = current_[kTone];
    const double snappy = current_[kSnappy];
    const double transient = current_[kTransient];
    const double drive = current_[kDrive];
    const double sr = sampleRate_;

    double fade = fadeGain_;
    if (choking_) {
        fadeGain_ -= fadeStep_;
        if (fadeGain_ <= 0.0) {
            reset();
            return 0.0;
        }
        fade = fadeGain_;
    }

    const double ramp = std::min(1.0, static_cast<double>(elapsed_ + 1) /
                                          static_cast<double>(attackSamples_));

    // Body: two tuned shell modes, fundamental with a small downward sweep.
    const double sweep = 1.0 + kSweepDepth * sweep_;
    sweep_ *= sweepCoeff_;
    const double f1 = tune * sweep;
    const double f2 = f1 * kShellRatio;
    phase1_ += kTwoPi * f1 / sr;
    if (phase1_ >= kTwoPi) {
        phase1_ -= kTwoPi;
    }
    phase2_ += kTwoPi * f2 / sr;
    if (phase2_ >= kTwoPi) {
        phase2_ -= kTwoPi;
    }
    const double body = ramp * (0.7 * std::sin(phase1_) * env1_ + 0.3 * std::sin(phase2_) * env2_);
    env1_ = flushTiny(env1_ * bodyCoeff1_);
    env2_ = flushTiny(env2_ * bodyCoeff2_);

    // Wires: bandpassed white noise on an independent envelope.
    const double white = noise_.next();
    bandpass_.design(2500.0 + 5500.0 * tone, 1.1, sr);
    const double wire = bandpass_.process(white) * 1.8;
    const double wires = ramp * snappy * wire * noiseEnv_ * 2.0;
    noiseEnv_ = flushTiny(noiseEnv_ * noiseCoeff_);

    // Transient: short sine plus noise burst at the stick contact.
    clickPhase_ += kTwoPi * kClickHz / sr;
    if (clickPhase_ >= kTwoPi) {
        clickPhase_ -= kTwoPi;
    }
    const double click = (0.5 * std::sin(clickPhase_) + 0.5 * white) * clickEnv_ * transient * 0.9;
    clickEnv_ = flushTiny(clickEnv_ * clickCoeff_);

    const double x = body + wires + click;

    // Saturation blended by drive; unity slope at drive 0.
    const double g = 1.0 + 4.0 * drive;
    const double sat = std::tanh(g * x) / std::tanh(g);
    const double shaped = x * (1.0 - drive) + sat * drive;

    // DC blocker.
    const double dcOut = shaped - dcX_ + dcR_ * dcY_;
    dcX_ = shaped;
    dcY_ = flushTiny(dcOut);

    const double out = dcOut * velocity_ * fade * kOutputGain;
    peak_ = std::max(std::fabs(out), peak_ * peakCoeff_);
    ++elapsed_;
    if (peak_ < kSilence && elapsed_ > attackSamples_) {
        active_ = false;
    }
    return out;
}

void SnareDrum::render(float* left, float* right, std::size_t frames) noexcept {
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
