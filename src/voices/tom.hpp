#pragma once

#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Tom size selector. Each variant supplies its own default tuning and decay.
enum class TomVariant : std::uint8_t {
    Low,
    Mid,
    High
};

// Parameters of a tom voice. setParams() clamps every field to its documented
// range. Continuous fields are smoothed per sample while rendering.
struct TomParams {
    double tuningHz = 110.0;   // 40..400 Hz, pitch reached at the end of the sweep
    double decayMs = 550.0;    // 20..4000 ms, amplitude decay time to -60 dB
    double attackMs = 0.5;     // 0.05..20 ms, linear attack ramp
    double pitchSweep = 0.6;   // 0..1, start pitch = tuning * (1 + 1.5 * sweep)
    double transient = 0.35;   // 0..1, level of the stick noise click
    double tone = 0.5;         // 0..1, level of the inharmonic second mode
    double drive = 0.2;        // 0..1, dry/wet of the 4x oversampled tanh saturator
    double damping = 0.1;      // 0..1, shortens decay and darkens the body
    double level = 0.8;        // 0..1, output gain
};

// Original synthesized tom. Each instance owns independent oscillators,
// envelopes, noise state and oversampler, so low, mid and high toms can
// sound simultaneously without shared state.
//   mode 1      sine oscillator with exponential pitch sweep (fundamental)
//   mode 2      inharmonic sine at 1.59x with a shorter decay, weighted by tone
//   amplitude   linear attack ramp followed by an exponential decay
//   damping     shortens the decay and blends toward a 1.2 kHz one-pole low-pass body
//   nonlinearity 4x oversampled (49-tap windowed-sinc up/down) tanh saturation
// The output is mono and is written additively to both channels.
class TomVoice {
public:
    // Group delay of the oversampled nonlinear stage (upsampler plus decimator), in frames.
    static constexpr std::uint32_t kLatencyFrames = 12;

    static TomParams defaultParams(TomVariant variant) noexcept;

    explicit TomVoice(TomVariant variant = TomVariant::Mid) noexcept;

    void setVariant(TomVariant variant) noexcept;
    [[nodiscard]] TomVariant variant() const noexcept { return variant_; }

    void prepare(double sampleRate) noexcept;
    void setParams(const TomParams& params) noexcept;
    [[nodiscard]] TomParams params() const noexcept { return params_; }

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

    TomVariant variant_ = TomVariant::Mid;
    TomParams params_{};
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
    double clickCoef_ = 0.0;
    double clickHpCoef_ = 0.0;
    double bodyLpCoef_ = 0.0;
    double phase1_ = 0.0;
    double phase2_ = 0.0;
    double pitchEnv_ = 0.0;
    double amp1_ = 0.0;
    double amp2_ = 0.0;
    double attackPos_ = 0.0;
    double clickEnv_ = 0.0;
    double noiseLp_ = 0.0;
    double bodyLp_ = 0.0;
    double velocity_ = 0.0;
    std::uint32_t rng_ = 0;
    bool active_ = false;
    Oversampler4x os_{};
};

}  // namespace impact::voices
