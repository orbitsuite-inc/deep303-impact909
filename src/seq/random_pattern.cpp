#include "random_pattern.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "pattern.h"

namespace deep303 {

namespace {

constexpr std::uint64_t kGoldenGamma = 0x9E3779B97F4A7C15ULL;
constexpr std::uint64_t kMixMul1 = 0xBF58476D1CE4E5B9ULL;
constexpr std::uint64_t kMixMul2 = 0x94D049BB133111EBULL;
constexpr double kTwoToMinus53 = 1.0 / 9007199254740992.0;

constexpr std::array<NoteName, 6> kAcidScale = {
    NoteName::C,
    NoteName::DSharp,
    NoteName::F,
    NoteName::FSharp,
    NoteName::G,
    NoteName::ASharp
};

}  // namespace

SplitMix64::SplitMix64(std::uint64_t seed) noexcept
    : state_(seed) {
}

std::uint64_t SplitMix64::next() noexcept {
    state_ += kGoldenGamma;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30u)) * kMixMul1;
    z = (z ^ (z >> 27u)) * kMixMul2;
    return z ^ (z >> 31u);
}

double SplitMix64::nextUnit() noexcept {
    return static_cast<double>(next() >> 11u) * kTwoToMinus53;
}

std::uint32_t SplitMix64::nextBelow(std::uint32_t bound) noexcept {
    if (bound == 0u) {
        return 0u;
    }
    const std::uint64_t hi = next() >> 32u;
    return static_cast<std::uint32_t>((hi * static_cast<std::uint64_t>(bound)) >> 32u);
}

std::uint64_t SplitMix64::state() const noexcept {
    return state_;
}

std::size_t generateRandomAcidPattern(std::uint64_t seed, std::size_t stepCount,
                                      std::array<Step, kPatternMaxSteps>& out) noexcept {
    const std::size_t count = std::clamp(stepCount, kPatternMinSteps, kPatternMaxSteps);
    SplitMix64 rng(seed);

    for (std::size_t i = 0u; i < kPatternMaxSteps; ++i) {
        if (i >= count) {
            out[i] = Step{};
            continue;
        }

        Step s{};
        s.note = kAcidScale[rng.nextBelow(static_cast<std::uint32_t>(kAcidScale.size()))];
        s.octave = (rng.nextBelow(2u) == 0u) ? static_cast<std::uint8_t>(2u)
                                             : static_cast<std::uint8_t>(3u);

        const std::uint32_t offsetRoll = rng.nextBelow(4u);
        if (offsetRoll == 0u) {
            s.octaveOffset = OctaveOffset::Down;
        } else if (offsetRoll == 3u) {
            s.octaveOffset = OctaveOffset::Up;
        } else {
            s.octaveOffset = OctaveOffset::Normal;
        }

        const double gateRoll = rng.nextUnit();
        if (i == 0u || gateRoll < 0.72) {
            s.gate = GateMode::Gate;
        } else if (gateRoll < 0.86) {
            s.gate = GateMode::Tie;
        } else {
            s.gate = GateMode::Rest;
        }

        const double accentRoll = rng.nextUnit();
        const double slideRoll = rng.nextUnit();
        s.accent = (s.gate != GateMode::Rest) && (accentRoll < 0.30);
        s.slide = (s.gate == GateMode::Gate) && (slideRoll < 0.25);

        out[i] = s;
    }

    return count;
}

}  // namespace deep303
