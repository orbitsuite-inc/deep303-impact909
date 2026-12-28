#pragma once

#include <cstddef>
#include <cstdint>

#include "voices/metallic_bank.hpp"
#include "voices/voice_ids.hpp"

namespace impact::voices {

// Parameters of the ride cymbal. setParams() clamps every field.
struct RideCymbalParams {
    double tune = 340.0;     // 100..1000 Hz, fundamental of the resonator set
    double decay = 2600.0;   // 200..8000 ms, fundamental decay to -60 dB
    double tone = 0.55;      // 0..1, centre of the stick noise highpass
    double damping = 0.1;    // 0..1, frequency-dependent decay
    double bell = 0.55;      // 0..1, bell excitation (strike tone at the second resonator)
    double attack = 0.8;     // 0.05..10 ms, attack ramp
    double drive = 0.1;      // 0..1, waveshaping amount
};

// Original fully synthesized ride cymbal: seven inharmonic resonators, a bell
// strike excitation and a sustained metallic decay. Not in a choke group.
class RideCymbal {
public:
    RideCymbal();

    void prepare(double sampleRate, std::uint32_t seed) noexcept;
    void setParams(const RideCymbalParams& params) noexcept;
    [[nodiscard]] RideCymbalParams params() const noexcept { return params_; }
    [[nodiscard]] ChokeGroup chokeGroup() const noexcept { return ChokeGroup::None; }

    void trigger(double velocity) noexcept;
    [[nodiscard]] double processSample() noexcept;
    void render(double* out, std::size_t frames) noexcept;
    [[nodiscard]] bool isActive() const noexcept { return bank_.isActive(); }
    void reset() noexcept;

private:
    void pushToBank() noexcept;

    RideCymbalParams params_{};
    MetallicBank bank_{};
};

}  // namespace impact::voices
