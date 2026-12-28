#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Parameters of the rimshot voice. setParams() clamps every field to its
// documented range. Continuous fields are smoothed per sample while rendering.
struct RimshotParams {
    double tune = 760.0;     // 300..1400 Hz, fundamental of the modal set
    double tone = 0.5;       // 0..1, level of the upper modes
    double decay = 35.0;     // 5..400 ms, decay time of the fundamental mode
    double attack = 0.05;    // 0.02..3 ms, stick contact duration
    double transient = 0.7;  // 0..1, excitation force
    double drive = 0.4;      // 0..1, oversampled saturation amount
};

namespace rimshot_detail {

inline constexpr double kPiValue = 3.14159265358979323846;
inline constexpr std::size_t kModeCount = 4;
inline constexpr std::size_t kOversampleFactor = 4;
inline constexpr std::size_t kFirTaps = 97;
inline constexpr std::size_t kFirCentre = 48;
inline constexpr std::size_t kFirHistory = 128;
inline constexpr std::size_t kFirHistoryMask = kFirHistory - 1;
// Group delay of the up/down chain in base-rate frames.
inline constexpr std::size_t kLatencyFrames = 2 * (kFirCentre / kOversampleFactor);

inline double flushTiny(double value) noexcept {
    return std::fabs(value) < 1.0e-20 ? 0.0 : value;
}

// Two-pole modal resonator: y = b0 x + a1 y1 + a2 y2.
struct Resonator {
    double b0 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
    double y1 = 0.0;
    double y2 = 0.0;

    [[nodiscard]] double process(double input) noexcept {
        const double y = b0 * input + a1 * y1 + a2 * y2;
        y2 = y1;
        y1 = flushTiny(y);
        return y;
    }

    void reset() noexcept {
        y1 = 0.0;
        y2 = 0.0;
    }
};

// Windowed-sinc (Blackman) 4x oversampler. The interpolator and decimator share
// one 97-tap linear-phase FIR with a cutoff of 0.105 of the oversampled rate,
// so the group delay is exactly 24 base-rate frames.
struct Oversampler4 {
    std::array<double, kFirTaps> h{};
    std::array<double, kFirHistory> hist{};
    std::size_t wp = 0;

    void design() noexcept {
        constexpr double kCutoff = 0.105;
        const double denom = static_cast<double>(kFirTaps - 1);
        double sum = 0.0;
        for (std::size_t n = 0; n < kFirTaps; ++n) {
            const double m = static_cast<double>(n) - static_cast<double>(kFirCentre);
            const double x = 2.0 * kCutoff * m;
            const double sinc = std::fabs(x) < 1.0e-12 ? 1.0 : std::sin(kPiValue * x) / (kPiValue * x);
            const double phase = 2.0 * kPiValue * static_cast<double>(n) / denom;
            const double window = 0.42 - 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
            h[n] = 2.0 * kCutoff * sinc * window;
            sum += h[n];
        }
        for (std::size_t n = 0; n < kFirTaps; ++n) {
            h[n] /= sum;
        }
    }

    void reset() noexcept {
        hist.fill(0.0);
        wp = 0;
    }

    [[nodiscard]] double filter(double input) noexcept {
        hist[wp] = input;
        double acc = 0.0;
        for (std::size_t k = 0; k < kFirTaps; ++k) {
            acc += h[k] * hist[(wp - k) & kFirHistoryMask];
        }
        wp = (wp + 1) & kFirHistoryMask;
        return flushTiny(acc);
    }

    void upsample(double input, std::array<double, kOversampleFactor>& out) noexcept {
        out[0] = filter(input * static_cast<double>(kOversampleFactor));
        for (std::size_t j = 1; j < kOversampleFactor; ++j) {
            out[j] = filter(0.0);
        }
    }

    [[nodiscard]] double downsample(const std::array<double, kOversampleFactor>& in) noexcept {
        const double first = filter(in[0]);
        for (std::size_t j = 1; j < kOversampleFactor; ++j) {
            (void)filter(in[j]);
        }
        return first;
    }
};

}  // namespace rimshot_detail

// Original synthesized rimshot.
//
// Signal flow:
//   stick excitation: raised-cosine contact pulse passed through a polynomial
//                     (nonlinear) force law
//   modes:            four two-pole resonators at tune * {1, 2.36, 3.82, 5.61}
//                     with independent decays
//   nonlinear stage:  4x oversampled asymmetric tanh saturation (drive), then
//                     decimated back to the base rate
//   DC blocker -> velocity and fade
//
// The oversampled chain has a fixed group delay of rimshot_detail::kLatencyFrames
// base-rate frames, exposed through latencyFrames() for mixer compensation.
// No heap allocation occurs in any method.
class Rimshot {
public:
    Rimshot() noexcept;

    void setSampleRate(double sampleRate) noexcept;
    void setParams(const RimshotParams& params) noexcept;
    [[nodiscard]] const RimshotParams& params() const noexcept { return params_; }

    // Starts a hit. velocity is clamped to 0..1.
    void trigger(double velocity) noexcept;
    // Fades the voice out over about 3 ms (choke).
    void choke() noexcept;
    // Immediately silences the voice and clears all state.
    void reset() noexcept;

    [[nodiscard]] bool isActive() const noexcept { return active_; }
    [[nodiscard]] std::size_t latencyFrames() const noexcept { return rimshot_detail::kLatencyFrames; }

    // Renders one mono sample.
    [[nodiscard]] double processSample() noexcept;
    // Adds the rendered voice (mono, centred) into stereo buffers.
    void render(float* left, float* right, std::size_t frames) noexcept;

private:
    static constexpr std::size_t kSmoothed = 4;
    static constexpr std::size_t kTune = 0;
    static constexpr std::size_t kTone = 1;
    static constexpr std::size_t kTransient = 2;
    static constexpr std::size_t kDrive = 3;

    void recomputeCoefficients() noexcept;
    void designModes(double tune, double tone) noexcept;

    double sampleRate_ = 48000.0;
    RimshotParams params_{};
    std::array<double, kSmoothed> current_{};
    std::array<double, kSmoothed> target_{};
    double smoothCoeff_ = 0.0;
    double peakCoeff_ = 0.0;
    double dcR_ = 0.0;

    std::array<rimshot_detail::Resonator, rimshot_detail::kModeCount> modes_{};
    rimshot_detail::Oversampler4 oversampler_{};

    double dcX_ = 0.0;
    double dcY_ = 0.0;
    double peak_ = 0.0;
    double velocity_ = 0.0;
    double fadeGain_ = 1.0;
    double fadeStep_ = 0.0;

    std::size_t pulseSamples_ = 2;
    std::size_t elapsed_ = 0;
    std::size_t designCountdown_ = 0;
    bool active_ = false;
    bool choking_ = false;
};

}  // namespace impact::voices
