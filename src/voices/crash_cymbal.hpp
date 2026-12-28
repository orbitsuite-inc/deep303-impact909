#pragma once

#include <cstddef>
#include <cstdint>

#include "voices/metallic_bank.hpp"
#include "voices/voice_ids.hpp"

namespace impact::voices {

// Parameters of the crash cymbal. setParams() clamps every field.
struct CrashCymbalParams {
    double tune = 420.0;     // 150..1200 Hz, fundamental of the inharmonic partial set
    double decay = 1600.0;   // 100..8000 ms, fundamental decay to -60 dB
    double tone = 0.6;       // 0..1, centre of the wash noise highpass
    double damping = 0.25;   // 0..1, frequency-dependent decay (higher partials decay faster)
    double bell = 0.1;       // 0..1, bell-like low partial emphasis
    double attack = 2.0;     // 0.05..20 ms, attack ramp
    double drive = 0.15;     // 0..1, waveshaping amount
};

// Original fully synthesized crash cymbal: eight inharmonic partials with
// frequency-dependent decay, plus a filtered noise wash. Not in a choke group.
class CrashCymbal {
public:
    CrashCymbal();

    void prepare(double sampleRate, std::uint32_t seed) noexcept;
    void setParams(const CrashCymbalParams& params) noexcept;
    [[nodiscard]] CrashCymbalParams params() const noexcept { return params_; }
    [[nodiscard]] ChokeGroup chokeGroup() const noexcept { return ChokeGroup::None; }

    void trigger(double velocity) noexcept;
    [[nodiscard]] double processSample() noexcept;
    void render(double* out, std::size_t frames) noexcept;
    [[nodiscard]] bool isActive() const noexcept { return bank_.isActive(); }
    void reset() noexcept;

private:
    void pushToBank() noexcept;

    CrashCymbalParams params_{};
    MetallicBank bank_{};
};

}  // namespace impact::voices
