#include "voices/metallic_bank.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

constexpr double kTwoPiD = 6.283185307179586476925287;
constexpr double kLn1000 = 6.90775527898213705205;
constexpr double kDefaultRate = 48000.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;
constexpr double kNyquistGuard = 0.45;
constexpr double kSilence = 1.0e-6;
constexpr double kFlushTiny = 1.0e-20;
constexpr double kStrikeMs = 12.0;
constexpr double kStrikeLevel = 0.6;
constexpr double kNoiseMinMs = 2.0;
constexpr double kNoiseMaxMs = 60.0;
constexpr double kNoiseCentreMinHz = 2000.0;
constexpr double kNoiseCentreSpanHz = 8000.0;
constexpr double kNoiseQ = 0.8;
constexpr double kNoiseScale = 0.7;
constexpr double kDriveGain = 4.0;
constexpr double kDefaultAttackMs = 0.1;
constexpr double kDefaultDecayMs = 80.0;
constexpr double kDefaultTuneHz = 320.0;
constexpr double kMinAttackMs = 0.02;
constexpr double kMaxAttackMs = 20.0;
constexpr std::uint32_t kSeedMix = 0x9E3779B9u;

double clampD(double value, double low, double high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

double sanitize(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

double clampSampleRate(double sampleRate) noexcept {
    return clampD(sanitize(sampleRate, kDefaultRate), kMinRate, kMaxRate);
}

double flushTiny(double value) noexcept {
    return std::fabs(value) < kFlushTiny ? 0.0 : value;
}

double wrapPhase(double phase) noexcept {
    return phase >= kTwoPiD ? std::fmod(phase, kTwoPiD) : phase;
}

}  // namespace

void MetallicSvf::setCoefficients(double sampleRate, double cutoffHz, double q) noexcept {
    const double sr = clampSampleRate(sampleRate);
    const double fc = clampD(sanitize(cutoffHz, 1000.0), 20.0, kNyquistGuard * sr);
    const double qq = clampD(sanitize(q, 0.7), 0.1, 20.0);
    g_ = std::tan(3.14159265358979323846 * fc / sr);
    k_ = 1.0 / qq;
    a1_ = 1.0 / (1.0 + g_ * (g_ + k_));
    a2_ = g_ * a1_;
    a3_ = g_ * a2_;
}

void MetallicSvf::reset() noexcept {
    ic1_ = 0.0;
    ic2_ = 0.0;
}

double MetallicSvf::processHighPass(double input) noexcept {
    const double v3 = input - ic2_;
    const double v1 = a1_ * ic1_ + a2_ * v3;
    const double v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
    ic1_ = flushTiny(2.0 * v1 - ic1_);
    ic2_ = flushTiny(2.0 * v2 - ic2_);
    return input - k_ * v1 - v2;
}

void MetallicBank::prepare(double sampleRate, std::uint32_t seed) noexcept {
    sampleRate_ = clampSampleRate(sampleRate);
    seed_ = seed == 0u ? 1u : seed;
    rng_ = seed_;
    triggerCount_ = 0u;
    rebuild();
    reset();
}

void MetallicBank::setRatios(const double* ratios, std::size_t count) noexcept {
    if (ratios == nullptr || count == 0) {
        return;
    }
    ratioCount_ = std::min(count, kMetallicMaxPartials);
    for (std::size_t k = 0; k < ratioCount_; ++k) {
        const double r = sanitize(ratios[k], 1.0);
        ratios_[k] = r > 0.0 ? r : 1.0;
    }
    rebuild();
}

void MetallicBank::setParams(const MetallicBankParams& params) noexcept {
    params_.tuneHz = clampD(sanitize(params.tuneHz, kDefaultTuneHz), kMinTuneHz, kMaxTuneHz);
    params_.decayMs = clampD(sanitize(params.decayMs, kDefaultDecayMs), kMinDecayMs, kMaxDecayMs);
    params_.tone = clampD(sanitize(params.tone, 0.5), 0.0, 1.0);
    params_.damping = clampD(sanitize(params.damping, 0.3), 0.0, 1.0);
    params_.bell = clampD(sanitize(params.bell, 0.0), 0.0, 1.0);
    params_.attackMs = clampD(sanitize(params.attackMs, kDefaultAttackMs), kMinAttackMs, kMaxAttackMs);
    params_.noiseMix = clampD(sanitize(params.noiseMix, 0.5), 0.0, 1.0);
    params_.drive = clampD(sanitize(params.drive, 0.0), 0.0, 1.0);
    rebuild();
}

void MetallicBank::rebuild() noexcept {
    const double sr = sampleRate_;
    const double bell = params_.bell;
    const double damping = params_.damping;
    const double expo = 0.4 + 1.6 * damping;
    const double limit = kNyquistGuard * sr;

    double sumAmp = 0.0;
    for (std::size_t k = 0; k < ratioCount_; ++k) {
        const double ratio = ratios_[k];
        const double f = params_.tuneHz * ratio;
        freq_[k] = f;
        inc_[k] = kTwoPiD * f / sr;

        double tMs = params_.decayMs / std::pow(ratio, expo);
        if (k < 3) {
            tMs *= 1.0 + 0.5 * bell;
        }
        decayMs_[k] = tMs;
        const double samples = std::max(1.0, tMs * 0.001 * sr);
        coef_[k] = std::exp(-kLn1000 / samples);

        double base = 1.0 / (1.0 + 0.45 * static_cast<double>(k));
        if (k < 3) {
            base *= 1.0 + 2.0 * bell;
        }
        amp_[k] = f < limit ? base : 0.0;
        sumAmp += amp_[k];
    }
    ampNorm_ = sumAmp > 0.0 ? 1.0 / sumAmp : 0.0;

    attackSamples_ = std::max(1.0, params_.attackMs * 0.001 * sr);

    const double toneHz = kNoiseCentreMinHz + kNoiseCentreSpanHz * params_.tone;
    svf_.setCoefficients(sr, toneHz, kNoiseQ);
    const double noiseMs = clampD(params_.decayMs * 0.25, kNoiseMinMs, kNoiseMaxMs) * (1.0 - 0.5 * damping);
    noiseCoef_ = std::exp(-kLn1000 / std::max(1.0, noiseMs * 0.001 * sr));

    const double strikeFreq = (ratioCount_ > 1 ? ratios_[1] : 2.0) * params_.tuneHz;
    strikeInc_ = kTwoPiD * strikeFreq / sr;
    strikeLevel_ = strikeFreq < limit ? params_.bell * kStrikeLevel : 0.0;
    strikeCoef_ = std::exp(-kLn1000 / std::max(1.0, kStrikeMs * 0.001 * sr));
}

double MetallicBank::nextUniform() noexcept {
    std::uint32_t x = rng_;
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    rng_ = x;
    return static_cast<double>(x) * (2.0 / 4294967296.0) - 1.0;
}

void MetallicBank::trigger(double velocity) noexcept {
    velocity_ = clampD(sanitize(velocity, 1.0), 0.0, 1.0);
    ++triggerCount_;
    rng_ = (seed_ ^ (triggerCount_ * kSeedMix)) | 1u;

    for (std::size_t k = 0; k < ratioCount_; ++k) {
        phase_[k] = 0.0;
        env_[k] = amp_[k] > 0.0 ? 1.0 : 0.0;
    }
    strikePhase_ = 0.0;
    strikeEnv_ = strikeLevel_ > 0.0 ? 1.0 : 0.0;
    noiseEnv_ = 1.0;
    attackPos_ = 0.0;
    svf_.reset();
    fading_ = false;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    active_ = true;
}

void MetallicBank::beginFade(double fadeMs) noexcept {
    if (!active_ || fading_) {
        return;
    }
    const double samples = std::max(1.0, sanitize(fadeMs, 3.0) * 0.001 * sampleRate_);
    fadeStep_ = fadeGain_ / samples;
    fading_ = true;
}

double MetallicBank::processSample() noexcept {
    if (!active_) {
        return 0.0;
    }

    bool sounding = false;

    double partialSum = 0.0;
    for (std::size_t k = 0; k < ratioCount_; ++k) {
        double e = env_[k];
        if (e <= 0.0) {
            continue;
        }
        partialSum += amp_[k] * e * std::sin(phase_[k]);
        phase_[k] = wrapPhase(phase_[k] + inc_[k]);
        e *= coef_[k];
        if (e < kSilence) {
            e = 0.0;
        }
        env_[k] = e;
        sounding = sounding || e > 0.0;
    }

    double strike = 0.0;
    if (strikeEnv_ > 0.0) {
        strike = strikeLevel_ * strikeEnv_ * std::sin(strikePhase_);
        strikePhase_ = wrapPhase(strikePhase_ + strikeInc_);
        strikeEnv_ *= strikeCoef_;
        if (strikeEnv_ < kSilence) {
            strikeEnv_ = 0.0;
        }
        sounding = sounding || strikeEnv_ > 0.0;
    }

    double noise = 0.0;
    if (noiseEnv_ > 0.0) {
        const double hp = svf_.processHighPass(nextUniform());
        noise = hp * noiseEnv_;
        noiseEnv_ *= noiseCoef_;
        if (noiseEnv_ < kSilence) {
            noiseEnv_ = 0.0;
        }
        sounding = sounding || noiseEnv_ > 0.0;
    }

    double attack = 1.0;
    if (attackPos_ < attackSamples_) {
        attackPos_ += 1.0;
        attack = attackPos_ / attackSamples_;
    }

    double x = (partialSum * ampNorm_ + strike + noise * params_.noiseMix * kNoiseScale) * velocity_ * attack;

    if (fading_) {
        fadeGain_ = std::max(0.0, fadeGain_ - fadeStep_);
        x *= fadeGain_;
        if (fadeGain_ <= 0.0) {
            active_ = false;
            return 0.0;
        }
    }

    if (!sounding) {
        active_ = false;
    }

    double y = x;
    if (params_.drive > 0.0) {
        const double g = 1.0 + kDriveGain * params_.drive;
        const double shaped = std::tanh(g * x) / std::tanh(g);
        y = (1.0 - params_.drive) * x + params_.drive * shaped;
    }
    return std::isfinite(y) ? y : 0.0;
}

void MetallicBank::reset() noexcept {
    for (std::size_t k = 0; k < kMetallicMaxPartials; ++k) {
        phase_[k] = 0.0;
        env_[k] = 0.0;
    }
    strikePhase_ = 0.0;
    strikeEnv_ = 0.0;
    noiseEnv_ = 0.0;
    attackPos_ = 0.0;
    svf_.reset();
    fading_ = false;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    active_ = false;
}

double MetallicBank::partialFrequencyHz(std::size_t index) const noexcept {
    return index < ratioCount_ ? freq_[index] : 0.0;
}

double MetallicBank::partialDecayMs(std::size_t index) const noexcept {
    return index < ratioCount_ ? decayMs_[index] : 0.0;
}

double MetallicBank::partialAmplitude(std::size_t index) const noexcept {
    return index < ratioCount_ ? amp_[index] * ampNorm_ : 0.0;
}

}  // namespace impact::voices
