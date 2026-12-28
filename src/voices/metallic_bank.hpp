#pragma once

#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Maximum number of inharmonic partials held by one metallic bank.
inline constexpr std::size_t kMetallicMaxPartials = 8;

// Parameters shared by every metallic voice. MetallicBank::setParams() clamps every field.
struct MetallicBankParams {
    double tuneHz = 320.0;   // 40..4000 Hz, frequency of the unity-ratio partial
    double decayMs = 80.0;   // 1..8000 ms, time for the fundamental to fall to -60 dB
    double tone = 0.5;       // 0..1, centre of the noise highpass (2 kHz .. 10 kHz)
    double damping = 0.3;    // 0..1, frequency-dependent decay: higher partials decay faster
    double bell = 0.0;       // 0..1, bell excitation (lengthened low partials and a strike tone)
    double attackMs = 0.1;   // 0.02..20 ms, linear attack ramp applied to the whole voice
    double noiseMix = 0.5;   // 0..1, level of the filtered noise excitation
    double drive = 0.0;      // 0..1, memoryless waveshaper (tanh) dry/wet amount
};

// Two-integrator zero-delay feedback (topology preserving transform) state variable
// filter. Only the highpass output is used, to shape the noise excitation. The
// structure is stable for any cutoff up to 0.45 of the sample rate.
class MetallicSvf {
public:
    void setCoefficients(double sampleRate, double cutoffHz, double q) noexcept;
    void reset() noexcept;
    [[nodiscard]] double processHighPass(double input) noexcept;

private:
    double g_ = 0.0;
    double k_ = 1.0;
    double a1_ = 0.0;
    double a2_ = 0.0;
    double a3_ = 0.0;
    double ic1_ = 0.0;
    double ic2_ = 0.0;
};

// Shared metallic oscillator bank.
//
// Signal flow (per sample):
//   partials:  sum_k amp_k * env_k(t) * sin(phi_k(t)),  f_k = tune * ratio_k, k < N <= 8
//              env_k(t) = exp(-ln(1000) * t / T_k), T_k = decay / ratio_k^(0.4 + 1.6 damping)
//              (partials above 0.45 * fs are muted, which prevents aliasing)
//   strike:    bell strike tone at ratio_1 * tune, short exponential decay (bell > 0)
//   noise:     deterministic xorshift32 white noise -> TPT highpass -> exponential decay
//   attack:    linear ramp over attackMs
//   drive:     y = (1 - d) x + d * tanh(g x) / tanh(g), g = 1 + 4 d
//   fade:      optional linear fade (choke) over a caller-supplied duration
//
// Limitations: the drive stage runs at the native rate and is not oversampled, so
// its aliasing is not suppressed by an oversampler. Partial decay coefficients are
// recomputed by setParams() immediately, so changing tune or decay while a voice
// sounds changes the remaining tail without a smoothing ramp.
//
// Real-time: no heap allocation, no locks, no I/O. Every state buffer is a fixed
// member array.
class MetallicBank {
public:
    static constexpr double kMinTuneHz = 40.0;
    static constexpr double kMaxTuneHz = 4000.0;
    static constexpr double kMinDecayMs = 1.0;
    static constexpr double kMaxDecayMs = 8000.0;

    MetallicBank() noexcept = default;

    void prepare(double sampleRate, std::uint32_t seed) noexcept;
    void setRatios(const double* ratios, std::size_t count) noexcept;
    void setParams(const MetallicBankParams& params) noexcept;
    [[nodiscard]] const MetallicBankParams& params() const noexcept { return params_; }

    void trigger(double velocity) noexcept;
    void beginFade(double fadeMs) noexcept;
    [[nodiscard]] double processSample() noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isActive() const noexcept { return active_; }

    [[nodiscard]] std::size_t partialCount() const noexcept { return ratioCount_; }
    [[nodiscard]] double partialFrequencyHz(std::size_t index) const noexcept;
    [[nodiscard]] double partialDecayMs(std::size_t index) const noexcept;
    [[nodiscard]] double partialAmplitude(std::size_t index) const noexcept;
    [[nodiscard]] double sampleRate() const noexcept { return sampleRate_; }

private:
    void rebuild() noexcept;
    [[nodiscard]] double nextUniform() noexcept;

    double sampleRate_ = 48000.0;
    std::uint32_t seed_ = 1u;
    std::uint32_t rng_ = 1u;
    std::uint32_t triggerCount_ = 0u;

    MetallicBankParams params_{};

    std::size_t ratioCount_ = 6;
    double ratios_[kMetallicMaxPartials] = {1.0, 1.4471, 1.6170, 1.9265, 2.5028, 2.6637, 1.0, 1.0};
    double freq_[kMetallicMaxPartials] = {};
    double inc_[kMetallicMaxPartials] = {};
    double amp_[kMetallicMaxPartials] = {};
    double coef_[kMetallicMaxPartials] = {};
    double decayMs_[kMetallicMaxPartials] = {};
    double phase_[kMetallicMaxPartials] = {};
    double env_[kMetallicMaxPartials] = {};
    double ampNorm_ = 0.0;

    double strikeInc_ = 0.0;
    double strikePhase_ = 0.0;
    double strikeEnv_ = 0.0;
    double strikeCoef_ = 0.0;
    double strikeLevel_ = 0.0;

    double noiseEnv_ = 0.0;
    double noiseCoef_ = 0.0;
    MetallicSvf svf_{};

    double attackSamples_ = 1.0;
    double attackPos_ = 0.0;
    double velocity_ = 1.0;

    double fadeGain_ = 1.0;
    double fadeStep_ = 0.0;
    bool fading_ = false;
    bool active_ = false;
};

}  // namespace impact::voices
