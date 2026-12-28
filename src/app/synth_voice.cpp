#include "synth_voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "../dsp/denormal_guard.h"

namespace deep303 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBaseCutoffHz = 80.0;
constexpr double kCutoffOctaveRange = 6.0;
constexpr double kEnvModOctaveRange = 4.5;
constexpr double kAccentCutoffOctaves = 1.2;
constexpr double kAccentEnvModBoost = 0.8;
constexpr double kAccentDecayShorten = 0.55;
constexpr double kAccentPunch = 0.35;
constexpr double kMaxResonanceFeedback = 3.9;
constexpr double kDecayMinSeconds = 0.04;
constexpr double kDecaySpanSeconds = 1.1;
constexpr double kAttackSeconds = 0.002;
constexpr double kReleaseSeconds = 0.03;
constexpr double kGlideSeconds = 0.06;
constexpr double kAccentRiseSeconds = 0.003;
constexpr double kAccentFallSeconds = 0.12;
constexpr double kDcCutoffHz = 20.0;
constexpr double kOutputGain = 0.8;
constexpr double kMaxIncrement = 0.45;
constexpr double kTuningSpanSemitones = 24.0;
constexpr double kReferenceNote = 69.0;
constexpr double kReferenceHz = 440.0;
constexpr double kDenormalFloor = 1.0e-30;
constexpr double kAmpSilence = 1.0e-9;
constexpr double kMaxFilterFraction = 0.45;
constexpr double kOverdriveGainSpan = 11.0;

double clampUnit(double v) noexcept {
    return std::clamp(v, 0.0, 1.0);
}

double flushDenormal(double v) noexcept {
    return (std::fabs(v) < kDenormalFloor) ? 0.0 : v;
}

double rateFromSeconds(double seconds, double sampleRate) noexcept {
    return 1.0 - std::exp(-1.0 / (seconds * sampleRate));
}

double coefFromSeconds(double seconds, double sampleRate) noexcept {
    return std::exp(-1.0 / (seconds * sampleRate));
}

// polyBLEP residual used to smooth discontinuities of width dt.
double polyBlep(double t, double dt) noexcept {
    if (dt <= 0.0) {
        return 0.0;
    }
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

double sawSample(double t, double dt) noexcept {
    return 2.0 * t - 1.0 - polyBlep(t, dt);
}

double squareSample(double t, double dt) noexcept {
    double v = (t < 0.5) ? 1.0 : -1.0;
    v += polyBlep(t, dt);
    double shifted = t + 0.5;
    if (shifted >= 1.0) {
        shifted -= 1.0;
    }
    v -= polyBlep(shifted, dt);
    return v;
}

}  // namespace

AcidVoice::AcidVoice() noexcept {
    setSampleRate(kDefaultSampleRate);
}

void AcidVoice::setSampleRate(double sampleRate) noexcept {
    const double requested = std::isfinite(sampleRate) ? sampleRate : kDefaultSampleRate;
    sampleRate_ = std::clamp(requested, kMinSampleRate, kMaxSampleRate);
    glideRate_ = rateFromSeconds(kGlideSeconds, sampleRate_);
    ampAttackRate_ = rateFromSeconds(kAttackSeconds, sampleRate_);
    ampReleaseCoef_ = coefFromSeconds(kReleaseSeconds, sampleRate_);
    accentRise_ = rateFromSeconds(kAccentRiseSeconds, sampleRate_);
    accentFall_ = rateFromSeconds(kAccentFallSeconds, sampleRate_);
    dcCoef_ = std::exp(-2.0 * kPi * kDcCutoffHz / sampleRate_);
}

double AcidVoice::sampleRate() const noexcept {
    return sampleRate_;
}

void AcidVoice::reset() noexcept {
    pitchSemitone_ = targetSemitone_;
    currentGlideRate_ = 1.0;
    phase_ = 0.0;
    gateOn_ = false;
    ampEnv_ = 0.0;
    filterEnv_ = 0.0;
    accentLevel_ = 0.0;
    accentTarget_ = 0.0;
    stages_.fill(0.0);
    filterFeedback_ = 0.0;
    dcPrevIn_ = 0.0;
    dcPrevOut_ = 0.0;
}

void AcidVoice::noteOn(int note, bool accent, bool slide) noexcept {
    const int clamped = std::clamp(note, kMinNote, kMaxNote);
    targetSemitone_ = static_cast<double>(clamped) - kReferenceNote;
    if (slide && gateOn_) {
        // Legato slide: glide without retriggering the envelopes.
        currentGlideRate_ = glideRate_;
    } else {
        currentGlideRate_ = 1.0;
        filterEnv_ = 1.0;
    }
    gateOn_ = true;
    accentTarget_ = accent ? accentAmount_ : 0.0;
}

void AcidVoice::noteOff() noexcept {
    gateOn_ = false;
    accentTarget_ = 0.0;
}

void AcidVoice::setTuning(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    tuningSemitones_ = (clampUnit(normalized) - 0.5) * kTuningSpanSemitones;
}

void AcidVoice::setCutoff(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    cutoffNorm_ = clampUnit(normalized);
}

void AcidVoice::setResonance(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    resonanceNorm_ = clampUnit(normalized);
}

void AcidVoice::setEnvMod(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    envModNorm_ = clampUnit(normalized);
}

void AcidVoice::setDecay(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    decayNorm_ = clampUnit(normalized);
}

void AcidVoice::setAccent(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    accentAmount_ = clampUnit(normalized);
}

void AcidVoice::setDrive(double normalized) noexcept {
    if (!std::isfinite(normalized)) {
        return;
    }
    driveNorm_ = clampUnit(normalized);
}

void AcidVoice::setWaveform(AcidWaveform waveform) noexcept {
    waveform_ = waveform;
}

bool AcidVoice::isGateOn() const noexcept {
    return gateOn_;
}

bool AcidVoice::isActive() const noexcept {
    return gateOn_ || ampEnv_ > kAmpSilence;
}

void AcidVoice::render(float* left, float* right, std::size_t frames) noexcept {
    DenormalGuard guard;
    if (left == nullptr || right == nullptr) {
        return;
    }

    const double sr = sampleRate_;
    const double kMaxFc = kMaxFilterFraction * sr;

    for (std::size_t n = 0; n < frames; ++n) {
        // Pitch: exponential glide toward the target note.
        pitchSemitone_ += (targetSemitone_ - pitchSemitone_) * currentGlideRate_;

        // Accent circuit: fast rise, slow fall.
        const double accentRate = (accentTarget_ > accentLevel_) ? accentRise_ : accentFall_;
        accentLevel_ += (accentTarget_ - accentLevel_) * accentRate;
        accentLevel_ = flushDenormal(accentLevel_);

        // Filter envelope: decay time shortened by accent.
        const double decayTau = (kDecayMinSeconds + kDecaySpanSeconds * decayNorm_) *
                                (1.0 - kAccentDecayShorten * accentLevel_);
        filterEnv_ *= coefFromSeconds(decayTau, sr);
        filterEnv_ = flushDenormal(filterEnv_);

        // Amp (gate) envelope.
        if (gateOn_) {
            ampEnv_ += (1.0 - ampEnv_) * ampAttackRate_;
        } else {
            ampEnv_ *= ampReleaseCoef_;
        }
        if (ampEnv_ < kAmpSilence) {
            ampEnv_ = 0.0;
        }

        // VCO.
        const double freq = kReferenceHz *
                            std::exp2((pitchSemitone_ + tuningSemitones_) / 12.0);
        const double inc = std::clamp(freq / sr, 0.0, kMaxIncrement);
        phase_ += inc;
        if (phase_ >= 1.0) {
            phase_ -= 1.0;
        }
        const double osc = (waveform_ == AcidWaveform::Saw)
                               ? sawSample(phase_, inc)
                               : squareSample(phase_, inc);

        // Diode ladder filter with accent-boosted cutoff and env-mod.
        const double envOct = envModNorm_ * kEnvModOctaveRange * filterEnv_ *
                              (1.0 + kAccentEnvModBoost * accentLevel_);
        const double oct = cutoffNorm_ * kCutoffOctaveRange +
                           kAccentCutoffOctaves * accentLevel_ + envOct;
        const double fc = std::min(kBaseCutoffHz * std::exp2(oct), kMaxFc);
        const double g = std::tan(kPi * fc / sr);
        const double G = g / (1.0 + g);
        const double k = kMaxResonanceFeedback * resonanceNorm_;

        double in = std::tanh(osc - k * filterFeedback_);
        double y = 0.0;
        for (double& s : stages_) {
            const double v = (in - s) * G;
            y = v + s;
            s = flushDenormal(y + v);
            in = std::tanh(y);
        }
        filterFeedback_ = flushDenormal(y);

        // VCA with accent punch and output level.
        const double punch = 1.0 + kAccentPunch * accentLevel_;
        double sig = y * ampEnv_ * punch * kOutputGain;

        // Overdrive: blend toward a normalized tanh shaper.
        const double d = driveNorm_;
        if (d > 0.0) {
            const double gain = 1.0 + kOverdriveGainSpan * d;
            const double shaped = std::tanh(gain * sig) / std::tanh(gain);
            sig = (1.0 - d) * sig + d * shaped;
        }

        // DC blocker.
        double out = sig - dcPrevIn_ + dcCoef_ * dcPrevOut_;
        dcPrevIn_ = sig;
        dcPrevOut_ = flushDenormal(out);

        if (!std::isfinite(out)) {
            out = 0.0;
            dcPrevIn_ = 0.0;
            dcPrevOut_ = 0.0;
            filterFeedback_ = 0.0;
            stages_.fill(0.0);
        }
        out = std::clamp(out, -1.0, 1.0);

        const float sample = static_cast<float>(out);
        left[n] = sample;
        right[n] = sample;
    }
}

}  // namespace deep303
