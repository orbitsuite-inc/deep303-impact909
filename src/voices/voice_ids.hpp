#pragma once

#include <cstddef>
#include <cstdint>

namespace impact::voices {

// Identifiers of the eleven percussion voices. The numeric values are part of
// the project file format and must not be reordered or reused.
enum class VoiceId : std::uint8_t {
    BassDrum = 0,
    SnareDrum = 1,
    LowTom = 2,
    MidTom = 3,
    HighTom = 4,
    Rimshot = 5,
    Handclap = 6,
    ClosedHiHat = 7,
    OpenHiHat = 8,
    CrashCymbal = 9,
    RideCymbal = 10
};

inline constexpr std::size_t kVoiceCount = 11;

// Choke groups. Voices that share a group interact through choke semantics.
enum class ChokeGroup : std::uint8_t {
    None = 0,
    HiHat = 1
};

// Role of a voice inside its choke group.
//   Choker:    triggering this voice silences every active Chokeable voice of the same group.
//   Chokeable: is silenced when a Choker of the same group is triggered.
// A Chokeable voice never silences a Choker, and a voice never chokes itself through
// this relation (a self-retrigger is handled by the voice's own trigger logic).
enum class ChokeRole : std::uint8_t {
    None = 0,
    Choker = 1,
    Chokeable = 2
};

struct VoiceInfo {
    VoiceId id;
    const char* name;
    const char* shortLabel;
    ChokeGroup chokeGroup;
    ChokeRole chokeRole;
};

// Static table indexed by static_cast<std::size_t>(VoiceId).
inline constexpr VoiceInfo kVoiceInfo[kVoiceCount] = {
    {VoiceId::BassDrum, "Bass Drum", "BD", ChokeGroup::None, ChokeRole::None},
    {VoiceId::SnareDrum, "Snare Drum", "SD", ChokeGroup::None, ChokeRole::None},
    {VoiceId::LowTom, "Low Tom", "LT", ChokeGroup::None, ChokeRole::None},
    {VoiceId::MidTom, "Mid Tom", "MT", ChokeGroup::None, ChokeRole::None},
    {VoiceId::HighTom, "High Tom", "HT", ChokeGroup::None, ChokeRole::None},
    {VoiceId::Rimshot, "Rimshot", "RS", ChokeGroup::None, ChokeRole::None},
    {VoiceId::Handclap, "Handclap", "CP", ChokeGroup::None, ChokeRole::None},
    {VoiceId::ClosedHiHat, "Closed Hi-Hat", "CH", ChokeGroup::HiHat, ChokeRole::Choker},
    {VoiceId::OpenHiHat, "Open Hi-Hat", "OH", ChokeGroup::HiHat, ChokeRole::Chokeable},
    {VoiceId::CrashCymbal, "Crash Cymbal", "CR", ChokeGroup::None, ChokeRole::None},
    {VoiceId::RideCymbal, "Ride Cymbal", "RD", ChokeGroup::None, ChokeRole::None}
};

namespace voice_ids_detail {

constexpr bool tableMatchesIds() noexcept {
    for (std::size_t i = 0; i < kVoiceCount; ++i) {
        if (static_cast<std::size_t>(kVoiceInfo[i].id) != i) {
            return false;
        }
    }
    return true;
}

}  // namespace voice_ids_detail

static_assert(voice_ids_detail::tableMatchesIds(), "kVoiceInfo must be ordered by VoiceId");

[[nodiscard]] constexpr bool isValidVoiceIndex(std::size_t index) noexcept {
    return index < kVoiceCount;
}

[[nodiscard]] constexpr bool isValidVoiceRaw(std::uint8_t raw) noexcept {
    return static_cast<std::size_t>(raw) < kVoiceCount;
}

[[nodiscard]] constexpr std::size_t voiceIndex(VoiceId id) noexcept {
    return static_cast<std::size_t>(id);
}

// Precondition: id is a valid VoiceId (see isValidVoiceRaw).
[[nodiscard]] constexpr const VoiceInfo& voiceInfo(VoiceId id) noexcept {
    return kVoiceInfo[voiceIndex(id)];
}

// Returns nullptr when the raw value is not a valid voice.
[[nodiscard]] constexpr const char* voiceName(std::uint8_t raw) noexcept {
    return isValidVoiceRaw(raw) ? kVoiceInfo[raw].name : nullptr;
}

// True when a trigger of `trigger` silences an active voice `target`.
[[nodiscard]] constexpr bool chokesVoice(VoiceId trigger, VoiceId target) noexcept {
    if (trigger == target) {
        return false;
    }
    const VoiceInfo& t = voiceInfo(trigger);
    const VoiceInfo& g = voiceInfo(target);
    return t.chokeRole == ChokeRole::Choker &&
           g.chokeRole == ChokeRole::Chokeable &&
           t.chokeGroup != ChokeGroup::None &&
           t.chokeGroup == g.chokeGroup;
}

}  // namespace impact::voices
