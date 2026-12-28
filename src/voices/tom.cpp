#include "voices/tom.hpp"

#include <algorithm>
#include <cmath>

namespace impact::voices {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kLn1000 = 6.90775527898213705205;
constexpr double kDefaultRate = 48000.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;
constexpr double kSmoothingMs = 10.0;
constexpr double kPitchSweepTauMs = 25.0;
constexpr double kMaxSweepRatio = 2.5;
constexpr double kSecondModeRatio = 1.59;
constexpr double kSecondModeDecay = 0.3;
constexpr double kDampingCutoffHz = 1200.0;
constexpr double kClickHpCutoffHz = 2500.0;
constexpr double kClickDecayMs = 2.5;
constexpr double kClickGain = 0.5;
constexpr double kSilence = 1.0e-5;
constexpr std::uint32_t kNoiseSeed = 0x6A09E667u;

double clampD(double value, double low, double high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

double finiteOr(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

double flushDenormal(double value) noexcept {
    return std::fabs(value) < 1.0e-30 ? 0.0 : value;
}

// One-pole multiplier whose response falls to -60 dB after timeSeconds.
double decayCoefficient(double timeSeconds, double sampleRate) noexcept {
    const double samples = std::max(1.0, timeSeconds * sampleRate);
    return std::exp(-kLn1000 / samples);
}

// One-pole smoothing coefficient of a low-pass with the given cutoff.
double lowPassCoefficient(double cutoffHz, double sampleRate) noexcept {
    return 1.0 - std::exp(-kTwoPi * cutoffHz / sampleRate);
}

// Deterministic xorshift32 white noise in [-1, 1).
double nextNoise(std::uint32_t& state) noexcept {
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return static_cast<double>(static_cast<std::int32_t>(state)) * (1.0 / 2147483648.0);
}

}  // namespace

void TomVoice::SmoothedValue::configure(double sampleRate, double ms) noexcept {
    const double samples = std::max(1.0, ms * 0.001 * sampleRate);
    coef = std::exp(-1.0 / samples);
}

void TomVoice::SmoothedValue::snap(double v) noexcept {
    value = v;
    target = v;
}

double TomVoice::SmoothedValue::next() noexcept {
    value = flushDenormal(target + (value - target) * coef);
    return value;
}

// Zero-stuffed linear-phase FIR interpolation, nonlinear shaping at the 4x rate,
// then linear-phase FIR decimation. Blackman-windowed sinc, cutoff 0.9 of base Nyquist.
void TomVoice::Oversampler4x::prepare() noexcept {
    constexpr std::size_t center = (kFirTaps - 1) / 2;
    const double cutoff = 0.9 * kPi / static_cast<double>(kOversampleFactor);
    double kernel[kFirTaps] {};
    double sum = 0.0;
    for (std::size_t j = 0; j < kFirTaps; ++j) {
        const double t = static_cast<double>(j) - static_cast<double>(center);
        const double ideal = (t == 0.0) ? cutoff / kPi : std::sin(cutoff * t) / (kPi * t);
        const double phase = static_cast<double>(j) / static_cast<double>(kFirTaps - 1);
        const double window = 0.42 - 0.5 * std::cos(kTwoPi * phase) + 0.08 * std::cos(2.0 * kTwoPi * phase);
        kernel[j] = ideal * window;
        sum += kernel[j];
    }
    for (std::size_t j = 0; j < kFirTaps; ++j) {
        down_[j] = kernel[j] / sum;
        up_[j] = down_[j] * static_cast<double>(kOversampleFactor);
    }
    reset();
}

void TomVoice::Oversampler4x::reset() noexcept {
    for (std::size_t i = 0; i < kRingLength; ++i) {
        upRing_[i] = 0.0;
        downRing_[i] = 0.0;
    }
    upIndex_ = 0;
    downIndex_ = 0;
}

double TomVoice::Oversampler4x::process(double x, double drive) noexcept {
    constexpr std::size_t mask = kRingLength - 1;
    const double a = 1.0 + 3.0 * drive;
    const double norm = 1.0 / std::tanh(a);
    for (std::size_t k = 0; k < kOversampleFactor; ++k) {
        upRing_[upIndex_] = (k == 0) ? x * static_cast<double>(kOversampleFactor) : 0.0;
        double up = 0.0;
        for (std::size_t j = 0; j < kFirTaps; ++j) {
            up += up_[j] * upRing_[(upIndex_ - j) & mask];
        }
        upIndex_ = (upIndex_ + 1) & mask;

        const double shaped = (1.0 - drive) * up + drive * std::tanh(a * up) * norm;
        downRing_[downIndex_] = shaped;
        downIndex_ = (downIndex_ + 1) & mask;
    }
    double y = 0.0;
    for (std::size_t j = 0; j < kFirTaps; ++j) {
        y += down_[j] * downRing_[(downIndex_ - 1 - j) & mask];
    }
    return flushDenormal(y);
}

TomParams TomVoice::defaultParams(TomVariant variant) noexcept {
    TomParams p;
    switch (variant) {
        case TomVariant::Low:
            p.tuningHz = 80.0;
            p.decayMs = 700.0;
            break;
        case TomVariant::Mid:
            p.tuningHz = 110.0;
            p.decayMs = 550.0;
            break;
        case TomVariant::High:
            p.tuningHz = 160.0;
            p.decayMs = 420.0;
            break;
    }
    return p;
}

TomVoice::TomVoice(TomVariant variant) noexcept {
    variant_ = variant;
    params_ = defaultParams(variant);
    prepare(kDefaultRate);
}

void TomVoice::setVariant(TomVariant variant) noexcept {
    variant_ = variant;
    setParams(defaultParams(variant));
}

void TomVoice::prepare(double sampleRate) noexcept {
    sampleRate_ = clampD(finiteOr(sampleRate, kDefaultRate), kMinRate, kMaxRate);
    const double sr = sampleRate_;

    tuning_.configure(sr, kSmoothingMs);
    decay_.configure(sr, kSmoothingMs);
    attack_.configure(sr, kSmoothingMs);
    sweep_.configure(sr, kSmoothingMs);
    transient_.configure(sr, kSmoothingMs);
    tone_.configure(sr, kSmoothingMs);
    drive_.configure(sr, kSmoothingMs);
    damping_.configure(sr, kSmoothingMs);
    level_.configure(sr, kSmoothingMs);

    tuning_.snap(params_.tuningHz);
    decay_.snap(params_.decayMs);
    attack_.snap(params_.attackMs);
    sweep_.snap(params_.pitchSweep);
    transient_.snap(params_.transient);
    tone_.snap(params_.tone);
    drive_.snap(params_.drive);
    damping_.snap(params_.damping);
    level_.snap(params_.level);

    pitchCoef_ = std::exp(-1.0 / std::max(1.0, kPitchSweepTauMs * 0.001 * sr));
    clickCoef_ = decayCoefficient(kClickDecayMs * 0.001, sr);
    clickHpCoef_ = lowPassCoefficient(kClickHpCutoffHz, sr);
    bodyLpCoef_ = lowPassCoefficient(kDampingCutoffHz, sr);
    os_.prepare();
    reset();
}

void TomVoice::setParams(const TomParams& p) noexcept {
    params_.tuningHz = clampD(finiteOr(p.tuningHz, 110.0), 40.0, 400.0);
    params_.decayMs = clampD(finiteOr(p.decayMs, 550.0), 20.0, 4000.0);
    params_.attackMs = clampD(finiteOr(p.attackMs, 0.5), 0.05, 20.0);
    params_.pitchSweep = clampD(finiteOr(p.pitchSweep, 0.6), 0.0, 1.0);
    params_.transient = clampD(finiteOr(p.transient, 0.35), 0.0, 1.0);
    params_.tone = clampD(finiteOr(p.tone, 0.5), 0.0, 1.0);
    params_.drive = clampD(finiteOr(p.drive, 0.2), 0.0, 1.0);
    params_.damping = clampD(finiteOr(p.damping, 0.1), 0.0, 1.0);
    params_.level = clampD(finiteOr(p.level, 0.8), 0.0, 1.0);

    tuning_.target = params_.tuningHz;
    decay_.target = params_.decayMs;
    attack_.target = params_.attackMs;
    sweep_.target = params_.pitchSweep;
    transient_.target = params_.transient;
    tone_.target = params_.tone;
    drive_.target = params_.drive;
    damping_.target = params_.damping;
    level_.target = params_.level;
}

void TomVoice::trigger(double velocity) noexcept {
    velocity_ = clampD(finiteOr(velocity, 0.0), 0.0, 1.0);
    phase1_ = 0.0;
    phase2_ = 0.0;
    pitchEnv_ = 1.0;
    amp1_ = 1.0;
    amp2_ = 1.0;
    attackPos_ = 0.0;
    clickEnv_ = 1.0;
    noiseLp_ = 0.0;
    rng_ = kNoiseSeed;
    active_ = velocity_ > 0.0;
}

void TomVoice::stop() noexcept {
    reset();
}

void TomVoice::reset() noexcept {
    phase1_ = 0.0;
    phase2_ = 0.0;
    pitchEnv_ = 0.0;
    amp1_ = 0.0;
    amp2_ = 0.0;
    attackPos_ = 0.0;
    clickEnv_ = 0.0;
    noiseLp_ = 0.0;
    bodyLp_ = 0.0;
    velocity_ = 0.0;
    rng_ = kNoiseSeed;
    active_ = false;
    os_.reset();
}

void TomVoice::render(float* left, float* right, std::size_t frames) noexcept {
    if (!active_ || left == nullptr || right == nullptr) {
        return;
    }
    const double sr = sampleRate_;
    for (std::size_t i = 0; i < frames; ++i) {
        const double tuning = tuning_.next();
        const double decayMs = decay_.next();
        const double attackMs = attack_.next();
        const double sweep = sweep_.next();
        const double transient = transient_.next();
        const double tone = tone_.next();
        const double drive = drive_.next();
        const double damping = damping_.next();
        const double level = level_.next();

        // Exponential pitch sweep shared by both modes.
        const double ratio = 1.0 + (kMaxSweepRatio - 1.0) * sweep;
        const double freq = tuning * (1.0 + (ratio - 1.0) * pitchEnv_);
        pitchEnv_ = flushDenormal(pitchEnv_ * pitchCoef_);
        phase1_ += freq / sr;
        if (phase1_ >= 1.0) {
            phase1_ -= 1.0;
        }
        phase2_ += freq * kSecondModeRatio / sr;
        if (phase2_ >= 1.0) {
            phase2_ -= 1.0;
        }

        // Linear attack ramp applied to the whole body.
        const double attackSamples = std::max(1.0, attackMs * 0.001 * sr);
        if (attackPos_ < attackSamples) {
            attackPos_ += 1.0;
        }
        const double attackGain = std::min(1.0, attackPos_ / attackSamples);

        // Damping shortens both modes. The second mode decays faster and is weighted by tone.
        const double effectiveDecay = decayMs / (1.0 + 3.0 * damping);
        const double mode1 = std::sin(kTwoPi * phase1_) * amp1_;
        const double mode2 = std::sin(kTwoPi * phase2_) * amp2_ * (0.5 * tone);
        const double body0 = (mode1 + mode2) * attackGain;
        amp1_ = flushDenormal(amp1_ * decayCoefficient(effectiveDecay * 0.001, sr));
        amp2_ = flushDenormal(amp2_ * decayCoefficient(effectiveDecay * kSecondModeDecay * 0.001, sr));

        // Damping: blend toward a one-pole low-passed body.
        bodyLp_ = flushDenormal(bodyLp_ + bodyLpCoef_ * (body0 - bodyLp_));
        const double body = (1.0 - damping) * body0 + damping * bodyLp_;

        // Stick click: high-passed white noise with a very short decay.
        const double noise = nextNoise(rng_);
        noiseLp_ = flushDenormal(noiseLp_ + clickHpCoef_ * (noise - noiseLp_));
        const double click = (noise - noiseLp_) * transient * kClickGain * clickEnv_;
        clickEnv_ = flushDenormal(clickEnv_ * clickCoef_);

        const double sat = os_.process(body + click, drive);
        const double out = clampD(sat * velocity_ * level, -1.0, 1.0);
        left[i] += static_cast<float>(out);
        right[i] += static_cast<float>(out);
    }
    if (amp1_ < kSilence && clickEnv_ < kSilence) {
        active_ = false;
    }
}

}  // namespace impact::voices
