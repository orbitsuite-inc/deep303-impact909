#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace deep303 {

enum class AcidWaveform : std::uint8_t {
    Saw = 0,
    Square = 1
};

// Monophonic TB-303 style voice. Signal path:
//   VCO (polyBLEP saw / square) -> zero-delay-style diode ladder low-pass
//   (four TPT stages, tanh diode saturation, resonance feedback) -> VCA with
//   accent punch -> soft overdrive -> DC blocker.
// Envelopes: a gate envelope (fast attack, short release) drives the VCA, a
// decay envelope drives the filter env-mod. The accent circuit raises cutoff,
// env-mod depth and VCA level and shortens the decay. Slide glides the pitch
// exponentially into the next note without retriggering the envelopes.
// All parameter setters take normalized values in [0, 1].
// render() performs no heap allocation, no locks and no exceptions.
class AcidVoice {
public:
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 8000.0;
    static constexpr double kMaxSampleRate = 192000.0;
    static constexpr int kMinNote = 0;
    static constexpr int kMaxNote = 127;

    AcidVoice() noexcept;

    void setSampleRate(double sampleRate) noexcept;
    double sampleRate() const noexcept;
    void reset() noexcept;

    // note is a MIDI note number (clamped to 0..127). accent and slide are the
    // step flags. A slide note glides from the held pitch when a note is
    // already gated; otherwise the pitch snaps and the envelopes retrigger.
    void noteOn(int note, bool accent, bool slide) noexcept;
    void noteOff() noexcept;

    // Parameter setters. Values are normalized to [0, 1]; non-finite values
    // are ignored.
    void setTuning(double normalized) noexcept;
    void setCutoff(double normalized) noexcept;
    void setResonance(double normalized) noexcept;
    void setEnvMod(double normalized) noexcept;
    void setDecay(double normalized) noexcept;
    void setAccent(double normalized) noexcept;
    void setDrive(double normalized) noexcept;
    void setWaveform(AcidWaveform waveform) noexcept;

    // Renders frames samples of mono voice audio, written identically to both
    // channels. Output is bounded to [-1, 1] and always finite.
    void render(float* left, float* right, std::size_t frames) noexcept;

    bool isGateOn() const noexcept;
    bool isActive() const noexcept;

private:
    double sampleRate_ = kDefaultSampleRate;
    double targetSemitone_ = 0.0;
    double pitchSemitone_ = 0.0;
    double tuningSemitones_ = 0.0;
    double glideRate_ = 1.0;
    double currentGlideRate_ = 1.0;
    double phase_ = 0.0;
    AcidWaveform waveform_ = AcidWaveform::Saw;
    bool gateOn_ = false;
    double ampEnv_ = 0.0;
    double ampAttackRate_ = 1.0;
    double ampReleaseCoef_ = 0.0;
    double filterEnv_ = 0.0;
    double accentLevel_ = 0.0;
    double accentTarget_ = 0.0;
    double accentAmount_ = 0.7;
    double accentRise_ = 1.0;
    double accentFall_ = 0.0;
    double cutoffNorm_ = 0.4;
    double resonanceNorm_ = 0.6;
    double envModNorm_ = 0.5;
    double decayNorm_ = 0.4;
    double driveNorm_ = 0.1;
    double dcCoef_ = 0.0;
    double dcPrevIn_ = 0.0;
    double dcPrevOut_ = 0.0;
    double filterFeedback_ = 0.0;
    std::array<double, 4> stages_{};
};

}  // namespace deep303
