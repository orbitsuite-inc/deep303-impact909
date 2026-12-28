#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace impact::dsp {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kLn1000 = 6.90775527898213705205;
inline constexpr double kDefaultSampleRate = 48000.0;
inline constexpr double kMinSampleRate = 8000.0;
inline constexpr double kMaxSampleRate = 384000.0;

// Residual level (-60 dB, 0.1 percent) that defines the settle time of an
// exponential stage or smoother. The RC time constant is settle / ln(1000).
inline constexpr double kSettleLevel = 0.001;

template <typename T>
constexpr T clampValue(T value, T low, T high) noexcept {
    return value < low ? low : (value > high ? high : value);
}

template <typename T>
constexpr T lerpValue(T a, T b, T t) noexcept {
    return a + (b - a) * t;
}

// Clamps a sample rate into the supported range. NaN maps to the minimum.
inline double clampSampleRate(double sampleRate) noexcept {
    if (!(sampleRate >= kMinSampleRate)) {
        return kMinSampleRate;
    }
    return sampleRate > kMaxSampleRate ? kMaxSampleRate : sampleRate;
}

inline double dbToGain(double db) noexcept {
    return std::pow(10.0, db / 20.0);
}

inline double gainToDb(double gain) noexcept {
    return gain > 1e-12 ? 20.0 * std::log10(gain) : -240.0;
}

inline double midiNoteToHz(double note) noexcept {
    return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
}

// Converts a duration to an integer sample count, rounded to nearest.
// Durations below one sample map to one sample so that every stage
// has a well defined, non-zero length.
inline std::size_t msToSamples(double ms, double sampleRate) noexcept {
    const double samples = ms * sampleRate * 0.001;
    if (!(samples > 1.0)) {
        return 1;
    }
    return static_cast<std::size_t>(samples + 0.5);
}

inline double finiteOr(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace impact::dsp
