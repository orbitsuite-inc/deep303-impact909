#pragma once

#include <cstdint>

namespace deep303 {

enum class VcoWaveform : std::uint8_t {
    Saw = 0,
    Square = 1
};

// Polyphase-free, polyBLEP anti-aliased sawtooth / square oscillator with a
// gentle 303-style waveform tilt (low-frequency sag applied to the output).
// Real-time safe: no heap allocation, no locks, no exceptions.
class Vco {
public:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kDefaultFrequencyHz = 110.0;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr double kMaxSampleRate = 768000.0;
    static constexpr double kMinFrequencyHz = 1.0;
    static constexpr double kMaxIncrement = 0.45;
    static constexpr double kTiltCutoffHz = 2.0;
    static constexpr double kTiltAmount = 0.05;
    static constexpr double kDenormalFloor = 1.0e-30;

    Vco() noexcept;

    void setSampleRate(double sampleRate) noexcept;
    void setFrequency(double hz) noexcept;
    void setWaveform(VcoWaveform waveform) noexcept;

    // Produces one sample and advances the oscillator phase.
    double process() noexcept;

    // Resets phase and tilt filter state to zero.
    void reset() noexcept;

    double sampleRate() const noexcept;
    double frequency() const noexcept;
    VcoWaveform waveform() const noexcept;
    double phase() const noexcept;

private:
    void updateIncrement() noexcept;
    void updateTilt() noexcept;
    static double polyBlep(double t, double dt) noexcept;
    static double flushTiny(double x) noexcept;

    double sampleRate_;
    double frequency_;
    double phase_;
    double increment_;
    double tiltPole_;
    double tiltXPrev_;
    double tiltYPrev_;
    VcoWaveform waveform_;
};

} // namespace deep303
