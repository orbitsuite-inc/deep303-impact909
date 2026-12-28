#pragma once

#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Parameters of the bass drum voice. setParams() clamps every field to its
// documented range. Continuous fields are smoothed per sample while rendering.
struct BassDrumParams {
    double tuningHz = 52.0;    // 20..200 Hz, pitch reached at the end of the sweep
    double decayMs = 450.0;    // 20..4000 ms, amplitude decay time to -60 dB
    double attackMs = 0.5;     // 0.05..20 ms, linear attack ramp
    double pitchSweep = 0.55;  // 0..1, start pitch = tuning * (1 + 4 * sweep)
    double transient = 0.45;   // 0..1, level of the high-passed noise click
    double tone = 0.5;         // 0..1, click high-pass cutoff (800 Hz .. 6.8 kHz)
    double drive = 0.35;       // 0..1, dry/wet of the 4x oversampled tanh saturator
    double damping = 0.0;      // 0..1, blend toward an 800 Hz one-pole low-pass body
    double level = 0.9;        // 0..1, output gain
};

// Original synthesized bass drum:
//   body        sine oscillator with an exponential pitch sweep (resonant fundamental)
//   amplitude   linear attack ramp followed by an exponential decay
//   excitation  white noise high-passed at the tone cutoff, exponentially decaying
//   nonlinearity 4x oversampled (49-tap windowed-sinc up/down) tanh saturation
// The output is mono and is written additively to both channels.
class BassDrumVoice {
public:
    // Group delay of the oversampled nonlinear stage (upsampler plus decimator), in frames.
    static constexpr std::uint32_t kLatencyFrames = 12;

    BassDrumVoice() noexcept;

    void prepare(double sampleRate) noexcept;
    void setParams(const BassDrumParams& params) noexcept;
    [[nodiscard]] BassDrumParams params() const noexcept { return params_; }

    void trigger(double velocity) noexcept;
    void stop() noexcept;
    void reset() noexcept;

    // Adds the voice output to left and right. Real-time safe: no allocation, no locks.
    void render(float* left, float* right, std::size_t frames) noexcept;

    [[nodiscard]] bool isActive() const noexcept { return active_; }
    [[nodiscard]] double sampleRate() const noexcept { return sampleRate_; }

private:
    static constexpr std::size_t kOversampleFactor = 4;
    static constexpr std::size_t kFirTaps = 49;
    static constexpr std::size_t kRingLength = 64;

    struct SmoothedValue {
        double value = 0.0;
        double target = 0.0;
        double coef = 0.0;
        void configure(double sampleRate, double ms) noexcept;
        void snap(double v) noexcept;
        double next() noexcept;
    };

    class Oversampler4x {
    public:
        void prepare() noexcept;
        void reset() noexcept;
        double process(double x, double drive) noexcept;

    private:
        double up_[kFirTaps] {};
        double down_[kFirTaps] {};
        double upRing_[kRingLength] {};
        double downRing_[kRingLength] {};
        std::size_t upIndex_ = 0;
        std::size_t downIndex_ = 0;
    };

    BassDrumParams params_{};
    SmoothedValue tuning_{};
    SmoothedValue decay_{};
    SmoothedValue attack_{};
    SmoothedValue sweep_{};
    SmoothedValue transient_{};
    SmoothedValue tone_{};
    SmoothedValue drive_{};
    SmoothedValue damping_{};
    SmoothedValue level_{};
    double sampleRate_ = 48000.0;
    double pitchCoef_ = 0.0;
    double transientCoef_ = 0.0;
    double bodyLpCoef_ = 0.0;
    double phase_ = 0.0;
    double pitchEnv_ = 0.0;
    double ampEnv_ = 0.0;
    double attackPos_ = 0.0;
    double transientEnv_ = 0.0;
    double noiseLp_ = 0.0;
    double bodyLp_ = 0.0;
    double velocity_ = 0.0;
    std::uint32_t rng_ = 0;
    bool active_ = false;
    Oversampler4x os_{};
};

}  // namespace impact::voices
