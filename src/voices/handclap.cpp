#include "voices/handclap.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

using handclap_detail::flushTiny;

constexpr double kLn1000 = 6.90775527898213705205;
constexpr double kDefaultRate = 48000.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;
constexpr double kSmoothingMs = 8.0;
constexpr double kPeakHoldMs = 50.0;
constexpr double kSilence = 1.0e-5;
constexpr double kChokeMs = 3.0;
constexpr double kOutputGain = 0.6;
constexpr double kBurstMs = 6.0;
constexpr double kTailBurstMs = 22.0;
constexpr double kApGain = 0.5;
constexpr double kTailSend = 0.6;
constexpr double kTailMix = 0.7;
constexpr double kBurstLevel = 1.5;
constexpr std::uint32_t kNoiseSeed = 0x9E3779B1U;
constexpr std::array<double, Handclap::kCombCount> kCombMs{23.1, 27.9, 31.3, 36.7};
constexpr std::array<double, Handclap::kAllpassCount> kAllpassMs{5.0, 1.7};
constexpr std::array<double, Handclap::kBurstCount> kOnsetFactor{0.0, 1.0, 1.85, 2.9};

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

Handclap::Handclap() noexcept {
    setParams(HandclapParams{});
    current_ = target_;
}

void Handclap::setSampleRate(double sampleRate) noexcept {
    sampleRate_ = sanitizeRate(sampleRate);
    recomputeCoefficients();
}

void Handclap::setParams(const HandclapParams& p) noexcept {
    params_.tone = clampD(p.tone, 0.0, 1.0);
    params_.decay = clampD(p.decay, 50.0, 4000.0);
    params_.attack = clampD(p.attack, 0.05, 5.0);
    params_.spread = clampD(p.spread, 0.0, 1.0);
    params_.transient = clampD(p.transient, 0.0, 1.0);
    params_.drive = clampD(p.drive, 0.0, 1.0);

    target_[kTone] = params_.tone;
    target_[kTransient] = params_.transient;
    target_[kDrive] = params_.drive;
    if (!active_) {
        current_ = target_;
    }
    recomputeCoefficients();
}

void Handclap::recomputeCoefficients() noexcept {
    const double sr = sampleRate_;
    smoothCoeff_ = 1.0 - decayCoeff(kSmoothingMs, sr);
    peakCoeff_ = decayCoeff(kPeakHoldMs, sr);
    attackSamples_ = std::max<std::size_t>(
        1, static_cast<std::size_t>(std::llround(params_.attack * 0.001 * sr)));
    burstStep_ = 1.0 / static_cast<double>(attackSamples_);

    for (std::size_t i = 0; i < kBurstCount; ++i) {
        const double ms = (i + 1 < kBurstCount) ? kBurstMs : kTailBurstMs;
        burstCoeff_[i] = decayCoeff(ms, sr);
    }

    const double decaySamples = std::max(1.0, params_.decay * 0.001 * sr);
    const double maxDelay = static_cast<double>(kLineSize - 1);
    for (std::size_t c = 0; c < kCombCount; ++c) {
        const double d = clampD(std::round(kCombMs[c] * 0.001 * sr), 1.0, maxDelay);
        combDelay_[c] = static_cast<std::size_t>(d);
        // Feedback chosen so the comb decays by -60 dB over decaySamples.
        combGain_[c] = clampD(std::pow(10.0, -3.0 * d / decaySamples), 0.0, 0.9995);
    }
    for (std::size_t a = 0; a < kAllpassCount; ++a) {
        const double d = clampD(std::round(kAllpassMs[a] * 0.001 * sr), 1.0, maxDelay);
        apDelay_[a] = static_cast<std::size_t>(d);
    }
}

void Handclap::trigger(double velocity) noexcept {
    velocity_ = clampD(velocity, 0.0, 1.0);
    const double spacingSamples = (3.0 + 9.0 * params_.spread) * 0.001 * sampleRate_;
    for (std::size_t i = 0; i < kBurstCount; ++i) {
        onset_[i] = static_cast<std::size_t>(std::llround(kOnsetFactor[i] * spacingSamples));
        burstLevel_[i] = 0.0;
        burstRising_[i] = false;
    }
    lastOnset_ = onset_[kBurstCount - 1];
    elapsed_ = 0;
    noise_.seed(kNoiseSeed);
    bandpass_.reset();
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    choking_ = false;
    active_ = true;
}

void Handclap::choke() noexcept {
    if (!active_ || choking_) {
        return;
    }
    choking_ = true;
    fadeStep_ = fadeGain_ / std::max(1.0, kChokeMs * 0.001 * sampleRate_);
}

void Handclap::reset() noexcept {
    active_ = false;
    choking_ = false;
    for (auto& level : burstLevel_) {
        level = 0.0;
    }
    for (auto& rising : burstRising_) {
        rising = false;
    }
    for (auto& lp : combLp_) {
        lp = 0.0;
    }
    for (auto& buf : combBuf_) {
        buf.fill(0.0f);
    }
    for (auto& buf : apBuf_) {
        buf.fill(0.0f);
    }
    wr_ = 0;
    peak_ = 0.0;
    fadeGain_ = 1.0;
    fadeStep_ = 0.0;
    velocity_ = 0.0;
    elapsed_ = 0;
    bandpass_.reset();
}

double Handclap::reverb(double input) noexcept {
    double sum = 0.0;
    for (std::size_t c = 0; c < kCombCount; ++c) {
        const std::size_t rd = (wr_ + kLineSize - combDelay_[c]) & kLineMask;
        const double v = static_cast<double>(combBuf_[c][rd]);
        combLp_[c] = flushTiny(v * (1.0 - combDamp_) + combLp_[c] * combDamp_);
        combBuf_[c][wr_] = static_cast<float>(input + combLp_[c] * combGain_[c]);
        sum += v;
    }
    double y = sum * 0.25;
    for (std::size_t a = 0; a < kAllpassCount; ++a) {
        const std::size_t rd = (wr_ + kLineSize - apDelay_[a]) & kLineMask;
        const double v = static_cast<double>(apBuf_[a][rd]);
        const double in = y;
        apBuf_[a][wr_] = static_cast<float>(in + kApGain * v);
        y = -kApGain * in + v;
    }
    wr_ = (wr_ + 1) & kLineMask;
    return flushTiny(y);
}

double Handclap::processSample() noexcept {
    if (!active_) {
        return 0.0;
    }

    for (std::size_t i = 0; i < kSmoothed; ++i) {
        current_[i] += (target_[i] - current_[i]) * smoothCoeff_;
    }
    const double tone = current_[kTone];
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

    // Staggered burst envelopes: linear attack, then exponential decay.
    double sumLevel = 0.0;
    for (std::size_t i = 0; i < kBurstCount; ++i) {
        if (elapsed_ == onset_[i]) {
            burstRising_[i] = true;
            burstLevel_[i] = 0.0;
        }
        if (burstRising_[i]) {
            burstLevel_[i] += burstStep_;
            if (burstLevel_[i] >= 1.0) {
                burstLevel_[i] = 1.0;
                burstRising_[i] = false;
            }
        } else {
            burstLevel_[i] = flushTiny(burstLevel_[i] * burstCoeff_[i]);
        }
        sumLevel += burstLevel_[i];
    }

    const double white = noise_.next();
    bandpass_.design(900.0 + 2300.0 * tone, 1.4, sr);
    const double bp = bandpass_.process(white * sumLevel);

    combDamp_ = 0.2 + 0.5 * (1.0 - tone);
    const double tail = reverb(bp * kTailSend);

    const double burst = bp * transient * kBurstLevel;
    const double mixed = burst + kTailMix * tail;

    const double g = 1.0 + 3.0 * drive;
    const double sat = std::tanh(g * mixed) / std::tanh(g);
    const double shaped = mixed * (1.0 - drive) + sat * drive;

    const double out = shaped * velocity_ * fade * kOutputGain;
    peak_ = std::max(std::fabs(out), peak_ * peakCoeff_);
    ++elapsed_;
    if (elapsed_ > lastOnset_ && peak_ < kSilence) {
        active_ = false;
    }
    return out;
}

void Handclap::render(float* left, float* right, std::size_t frames) noexcept {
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
