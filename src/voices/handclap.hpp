#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Parameters of the handclap voice. setParams() clamps every field to its
// documented range. Continuous fields are smoothed per sample while rendering.
struct HandclapParams {
    double tone = 0.5;       // 0..1, bandpass centre 900 Hz .. 3.2 kHz
    double decay = 650.0;    // 50..4000 ms, reverberant tail decay to -60 dB
    double attack = 0.4;     // 0.05..5 ms, attack of each noise burst
    double spread = 0.5;     // 0..1, stagger between bursts (3 .. 12 ms)
    double transient = 0.7;  // 0..1, burst level relative to the tail
    double drive = 0.2;      // 0..1, saturation amount
};

namespace handclap_detail {

inline constexpr double kPiValue = 3.14159265358979323846;

inline double flushTiny(double value) noexcept {
    return std::fabs(value) < 1.0e-20 ? 0.0 : value;
}

// Deterministic xorshift32 white noise in [-1, 1).
class XorShift32 {
public:
    void seed(std::uint32_t value) noexcept {
        state_ = value != 0u ? value : 1u;
    }

    [[nodiscard]] double next() noexcept {
        state_ ^= state_ << 13u;
        state_ ^= state_ >> 17u;
        state_ ^= state_ << 5u;
        return static_cast<double>(state_) * (2.0 / 4294967296.0) - 1.0;
    }

private:
    std::uint32_t state_ = 1u;
};

// Topology-preserving state variable filter (Simper/Zavalishin form), bandpass output.
struct Bandpass {
    double ic1 = 0.0;
    double ic2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
    double a3 = 0.0;

    void design(double centreHz, double q, double sampleRate) noexcept {
        const double maxHz = 0.45 * sampleRate;
        const double f = centreHz < 20.0 ? 20.0 : (centreHz > maxHz ? maxHz : centreHz);
        const double g = std::tan(kPiValue * f / sampleRate);
        const double k = 1.0 / (q < 0.1 ? 0.1 : q);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    [[nodiscard]] double process(double input) noexcept {
        const double v3 = input - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushTiny(2.0 * v1 - ic1);
        ic2 = flushTiny(2.0 * v2 - ic2);
        return v1;
    }

    void reset() noexcept {
        ic1 = 0.0;
        ic2 = 0.0;
    }
};

}  // namespace handclap_detail

// Original synthesized handclap.
//
// Signal flow:
//   bursts:  four staggered noise bursts (onsets scaled by spread, each with a
//            linear attack and exponential decay; the last burst rings longer)
//   filter:  bandpass centred by tone (zero-delay feedback state variable)
//   tail:    Schroeder reverberator, four damped feedback combs and two
//            allpass diffusers, with feedback set so the tail decays to -60 dB
//            after decay milliseconds
//   output:  burst and tail mix -> saturation blended by drive -> velocity and fade
//
// Deterministic noise is reseeded on every trigger. No heap allocation occurs
// in any method; the reverberator delay lines are fixed storage sized for
// sample rates up to 192 kHz.
class Handclap {
public:
    static constexpr std::size_t kBurstCount = 4;
    static constexpr std::size_t kCombCount = 4;
    static constexpr std::size_t kAllpassCount = 2;
    static constexpr std::size_t kLineSize = 8192;
    static constexpr std::size_t kLineMask = kLineSize - 1;

    Handclap() noexcept;

    void setSampleRate(double sampleRate) noexcept;
    void setParams(const HandclapParams& params) noexcept;
    [[nodiscard]] const HandclapParams& params() const noexcept { return params_; }

    // Starts a hit. velocity is clamped to 0..1.
    void trigger(double velocity) noexcept;
    // Fades the voice out over about 3 ms (choke).
    void choke() noexcept;
    // Immediately silences the voice and clears all state, including the tail.
    void reset() noexcept;

    [[nodiscard]] bool isActive() const noexcept { return active_; }

    // Renders one mono sample.
    [[nodiscard]] double processSample() noexcept;
    // Adds the rendered voice (mono, centred) into stereo buffers.
    void render(float* left, float* right, std::size_t frames) noexcept;

private:
    static constexpr std::size_t kSmoothed = 3;
    static constexpr std::size_t kTone = 0;
    static constexpr std::size_t kTransient = 1;
    static constexpr std::size_t kDrive = 2;

    void recomputeCoefficients() noexcept;
    [[nodiscard]] double reverb(double input) noexcept;

    double sampleRate_ = 48000.0;
    HandclapParams params_{};
    std::array<double, kSmoothed> current_{};
    std::array<double, kSmoothed> target_{};
    double smoothCoeff_ = 0.0;
    double peakCoeff_ = 0.0;
    double combDamp_ = 0.3;

    double burstStep_ = 1.0;
    std::array<double, kBurstCount> burstCoeff_{};
    std::array<double, kBurstCount> burstLevel_{};
    std::array<bool, kBurstCount> burstRising_{};
    std::array<std::size_t, kBurstCount> onset_{};
    std::size_t lastOnset_ = 0;

    std::array<std::size_t, kCombCount> combDelay_{};
    std::array<double, kCombCount> combGain_{};
    std::array<double, kCombCount> combLp_{};
    std::array<std::size_t, kAllpassCount> apDelay_{};
    std::array<std::array<float, kLineSize>, kCombCount> combBuf_{};
    std::array<std::array<float, kLineSize>, kAllpassCount> apBuf_{};
    std::size_t wr_ = 0;

    double velocity_ = 0.0;
    double fadeGain_ = 1.0;
    double fadeStep_ = 0.0;
    double peak_ = 0.0;
    std::size_t elapsed_ = 0;
    std::size_t attackSamples_ = 1;
    bool active_ = false;
    bool choking_ = false;

    handclap_detail::XorShift32 noise_{};
    handclap_detail::Bandpass bandpass_{};
};

}  // namespace impact::voices
