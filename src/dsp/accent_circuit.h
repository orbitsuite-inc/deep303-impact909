#pragma once

#include <cstddef>

namespace deep303 {

// Outputs of the 303-style accent circuit for the current accent level.
// A neutral (non-accented or zero-amount) state yields cutoffBoostOctaves = 0,
// envModScale = 1, decayScale = 1 and vcaPunchGain = 1.
struct AccentOutputs {
    double cutoffBoostOctaves;  // octaves added to the filter cutoff, >= 0
    double envModScale;         // multiplier applied to env-mod depth, >= 1
    double decayScale;          // multiplier applied to decay time, in (0, 1]
    double vcaPunchGain;        // linear VCA multiplier, >= 1
};

// Accent sweep circuit. Accented steps drive a shared accent level that
// builds on consecutive accents (saturating toward 1) and collapses when an
// unaccented step occurs. The level is smoothed with a one-pole attack
// envelope so that the four effects (cutoff boost, env-mod boost, decay
// shortening and VCA punch) move simultaneously and continuously.
// Real-time safe: no heap allocation, no locks, no exceptions.
class AccentCircuit {
public:
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr double kMaxSampleRate = 768000.0;
    static constexpr int kMaxConsecutive = 16;
    static constexpr double kBuildRate = 0.5;
    static constexpr double kLevelAttackSeconds = 0.003;
    static constexpr double kCutoffBoostOctaves = 1.5;
    static constexpr double kEnvModBoost = 0.6;
    static constexpr double kDecayShorten = 0.7;
    static constexpr double kMinDecayScale = 0.15;
    static constexpr double kVcaPunch = 0.8;

    explicit AccentCircuit(double sampleRate = kDefaultSampleRate) noexcept;

    void setSampleRate(double sampleRate) noexcept;
    double sampleRate() const noexcept { return sampleRate_; }

    // Clears the accent level, target and consecutive-accent counter.
    void reset() noexcept;

    // Registers a sequencer step. Accented steps increase the consecutive
    // count and raise the target level; any other step clears both.
    void onStep(bool accented) noexcept;

    // Advances the smoothed accent level by the given number of samples.
    void advance(std::size_t samples) noexcept;

    // Current smoothed accent level in [0, 1].
    double level() const noexcept { return level_; }

    // Target level that the smoothed level converges to.
    double target() const noexcept { return target_; }

    // Number of consecutive accented steps (0 .. kMaxConsecutive).
    int consecutiveAccents() const noexcept { return consecutive_; }

    // Computes the circuit outputs for an accent amount knob in [0, 1].
    AccentOutputs outputs(double accentAmount) const noexcept;

    // Returns the neutral (no accent) outputs.
    static AccentOutputs neutral() noexcept;

private:
    double sampleRate_;
    double smoothCoeff_;
    double level_;
    double target_;
    int consecutive_;
};

}  // namespace deep303
