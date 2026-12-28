#pragma once

#include <cstddef>
#include <cstdint>

#include "voices/metallic_bank.hpp"
#include "voices/voice_ids.hpp"

namespace impact::voices {

// Closed hi-hat is a choker of ChokeGroup::HiHat. Open hi-hat is chokeable by the
// same group, so triggering the closed hat silences a ringing open hat.
enum class HiHatKind : std::uint8_t {
    Closed,
    Open
};

// Parameters of a hi-hat voice. setParams() clamps every field. The decay range
// depends on the kind: closed 5..400 ms, open 50..4000 ms.
struct HiHatParams {
    double tune = 330.0;    // 120..1200 Hz, fundamental of the metallic bank
    double decay = 45.0;    // closed 5..400 ms, open 50..4000 ms, time to -60 dB
    double tone = 0.6;      // 0..1, noise highpass centre (2 kHz .. 10 kHz)
    double damping = 0.3;   // 0..1, frequency-dependent partial damping
    double bell = 0.0;      // 0..1, bell excitation of the lowest partials
    double attack = 0.1;    // 0.02..5 ms, attack ramp
    double drive = 0.1;     // 0..1, waveshaping amount
};

// Default choke fade applied to a sounding open hat.
inline constexpr double kHiHatChokeFadeMs = 3.0;

// Original fully synthesized hi-hat built on MetallicBank: six inharmonic partials,
// band-shaped noise excitation and a choke-group interface.
class HiHat {
public:
    explicit HiHat(HiHatKind kind = HiHatKind::Closed);

    void prepare(double sampleRate, std::uint32_t seed) noexcept;
    void setParams(const HiHatParams& params) noexcept;
    [[nodiscard]] HiHatParams params() const noexcept { return params_; }
    [[nodiscard]] HiHatKind kind() const noexcept { return kind_; }

    [[nodiscard]] ChokeGroup chokeGroup() const noexcept { return ChokeGroup::HiHat; }
    [[nodiscard]] bool isChoker() const noexcept { return kind_ == HiHatKind::Closed; }
    [[nodiscard]] bool isChokeable() const noexcept { return kind_ == HiHatKind::Open; }

    void trigger(double velocity) noexcept;

    // Applies a choke from the given group. Returns true when this voice was sounding,
    // is chokeable, and the source group matches. The voice then fades out over fadeMs.
    bool receiveChoke(ChokeGroup source, double fadeMs = kHiHatChokeFadeMs) noexcept;

    [[nodiscard]] double processSample() noexcept;
    void render(double* out, std::size_t frames) noexcept;
    [[nodiscard]] bool isActive() const noexcept { return bank_.isActive(); }
    void reset() noexcept;

private:
    void pushToBank() noexcept;

    HiHatKind kind_;
    HiHatParams params_{};
    MetallicBank bank_{};
};

// Triggers a hi-hat and, if it is a choker, applies the choke to the peer voice.
// Returns true when the peer was choked. Used for closed-hat / open-hat interaction.
bool dispatchHiHatTrigger(HiHat& triggered, HiHat& peer, double velocity) noexcept;

}  // namespace impact::voices
