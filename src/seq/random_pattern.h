#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "pattern.h"

namespace deep303 {

// SplitMix64 pseudo-random generator (Steele, Lea, Flood). Fully deterministic:
// the same seed always yields the same sequence on every platform.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) noexcept;

    // Next 64-bit output.
    std::uint64_t next() noexcept;

    // Uniform double in [0, 1).
    double nextUnit() noexcept;

    // Uniform integer in [0, bound). Returns 0 when bound is 0.
    std::uint32_t nextBelow(std::uint32_t bound) noexcept;

    std::uint64_t state() const noexcept;

private:
    std::uint64_t state_;
};

// Fills out[0 .. count-1] with a deterministic acid pattern derived from seed.
// count is clamped to [kPatternMinSteps, kPatternMaxSteps]; entries beyond count
// are reset to default steps. Notes are drawn from a dark acid scale in octaves
// 2-3 with occasional octave up/down, and steps receive gate, tie, rest, accent
// and slide decisions. Every produced step is valid (MIDI within C1..C5).
// Returns the effective step count.
std::size_t generateRandomAcidPattern(std::uint64_t seed, std::size_t stepCount,
                                      std::array<Step, kPatternMaxSteps>& out) noexcept;

}  // namespace deep303
