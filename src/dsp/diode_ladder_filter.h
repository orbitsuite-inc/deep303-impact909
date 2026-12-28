#pragma once

#include <cstddef>

namespace deep303 {

// Zero-delay-feedback (TPT, Zavalishin style) 18 dB/oct diode-ladder resonant
// low-pass filter. Four cascaded trapezoidal one-pole stages share a global
// feedback path that is resolved without delay by a Newton solve on the
// instantaneous loop. Each stage carries a tanh nonlinearity that models
// diode-pair saturation, which bounds self-oscillation into a smooth limit
// cycle. An envelope-driven squelch term briefly lowers cutoff and resonance
// on loud peaks, giving the characteristic acid squelch decay.
// Real-time safe: no heap allocation, no locks, no exceptions.
class DiodeLadderFilter {
public:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr double kMaxSampleRate = 768000.0;
    static constexpr double kMinCutoffHz = 5.0;
    static constexpr double kMaxCutoffRatio = 0.45;
    static constexpr double kDefaultCutoffHz = 800.0;
    static constexpr double kMaxFeedback = 4.2;
    static constexpr double kMaxModOctaves = 8.0;
    static constexpr double kMaxInputDrive = 8.0;
    static constexpr std::size_t kStages = 4;
    static constexpr int kNewtonIterations = 4;

    explicit DiodeLadderFilter(double sampleRate = kDefaultSampleRate) noexcept;

    void setSampleRate(double sampleRate) noexcept;
    void reset() noexcept;

    // Base cutoff in Hz (clamped to 5 Hz .. 0.45 * sample rate).
    void setCutoffHz(double hz) noexcept;
    double cutoffHz() const noexcept;

    // Normalized resonance 0..1, mapped to feedback 0..kMaxFeedback.
    void setResonance(double amount) noexcept;
    double resonance() const noexcept;

    // Acid squelch amount 0..1.
    void setSquelch(double amount) noexcept;
    double squelch() const noexcept;

    // Linear input drive gain 0..kMaxInputDrive.
    void setInputDrive(double linearGain) noexcept;
    double inputDrive() const noexcept;

    // Processes one sample with no cutoff modulation.
    double process(double input) noexcept;

    // Per-sample cutoff modulation entry point. cutoffOctaves offsets the base
    // cutoff exponentially: fc = cutoffHz * 2^cutoffOctaves (clamped to +/- 8).
    double processModulated(double input, double cutoffOctaves) noexcept;

    void processBlock(const double* input, double* output, std::size_t frames) noexcept;
    void processBlockModulated(const double* input, const double* cutoffOctaves,
                               double* output, std::size_t frames) noexcept;

private:
    // Evaluates the four-stage ladder for stage-0 input u using the current
    // states. Returns the final stage output, the derivative of that output
    // with respect to u, and optionally the per-stage outputs.
    double evaluate(double u, double& dOut, double* stageOut) const noexcept;
    void refreshCoefficients(double hz) noexcept;
    void zeroStates() noexcept;

    double sampleRate_;
    double cutoffHz_;
    double resonance_;
    double squelch_;
    double drive_;
    double bigG_;
    double appliedCutoffHz_;
    double state_[kStages];
    double lastOutput_;
    double envelope_;
    double attackCoef_;
    double releaseCoef_;
};

}  // namespace deep303
