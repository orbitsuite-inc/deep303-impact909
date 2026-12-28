#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "voices/bass_drum.hpp"
#include "voices/crash_cymbal.hpp"
#include "voices/handclap.hpp"
#include "voices/hihat.hpp"
#include "voices/ride_cymbal.hpp"
#include "voices/rimshot.hpp"
#include "voices/snare_drum.hpp"
#include "voices/tom.hpp"
#include "voices/voice_ids.hpp"
#include "voices/voice_param_registry.hpp"

namespace impact::voices {

// Owns one instance of every synthesized percussion voice, addressed by VoiceId,
// together with the numeric parameter registry that describes them.
//
// Storage is embedded in the object (no heap allocation after construction).
// Voice instances are created once, in VoiceId order, and are never reallocated.
//
// Choke groups (default table): ClosedHiHat and OpenHiHat both belong to
// ChokeGroup::HiHat. Triggering the closed hat silences a ringing open hat.
//
// Threading: the factory is not thread-safe. The owner (typically the engine
// control thread) performs all parameter writes; the audio side receives copies
// through the engine's lock-free channels.
class VoiceFactory {
public:
    VoiceFactory();

    [[nodiscard]] static constexpr std::size_t voiceCount() noexcept {
        return kVoiceCount;
    }

    // Default choke group of a voice (ChokeGroup::None for voices outside a group).
    [[nodiscard]] static ChokeGroup chokeGroupOf(VoiceId voice) noexcept;

    // Full default choke-group table indexed by VoiceId value.
    [[nodiscard]] static const std::array<ChokeGroup, kVoiceCount>& chokeGroupTable() noexcept;

    // Access to the numeric parameter registry.
    [[nodiscard]] VoiceParamRegistry& registry() noexcept { return registry_; }
    [[nodiscard]] const VoiceParamRegistry& registry() const noexcept { return registry_; }

    // Invoke visitor(voiceObject) on the instance that belongs to the given voice.
    // The visitor must accept every voice type it is called with (use a generic
    // lambda). Returns false if the voice identifier is invalid.
    template <typename Visitor>
    bool withVoice(VoiceId voice, Visitor&& visitor) {
        switch (voice) {
            case VoiceId::BassDrum:
                visitor(bassDrum_);
                return true;
            case VoiceId::SnareDrum:
                visitor(snareDrum_);
                return true;
            case VoiceId::LowTom:
                visitor(lowTom_);
                return true;
            case VoiceId::MidTom:
                visitor(midTom_);
                return true;
            case VoiceId::HighTom:
                visitor(highTom_);
                return true;
            case VoiceId::Rimshot:
                visitor(rimshot_);
                return true;
            case VoiceId::Handclap:
                visitor(handclap_);
                return true;
            case VoiceId::ClosedHiHat:
                visitor(closedHiHat_);
                return true;
            case VoiceId::OpenHiHat:
                visitor(openHiHat_);
                return true;
            case VoiceId::CrashCymbal:
                visitor(crashCymbal_);
                return true;
            case VoiceId::RideCymbal:
                visitor(rideCymbal_);
                return true;
        }
        return false;
    }

    // Parameter descriptors (static, shared with engine, GUI and MIDI mapping).
    [[nodiscard]] static std::size_t parameterCount(VoiceId voice) noexcept;
    [[nodiscard]] static const ParamDescriptor* descriptor(VoiceId voice, std::size_t index) noexcept;
    [[nodiscard]] static std::optional<VoiceParamId> findParamId(VoiceId voice, std::string_view name) noexcept;

    // Numeric set/get by identifier, forwarded to the registry.
    bool setParam(VoiceParamId id, double value) noexcept;
    [[nodiscard]] bool getParam(VoiceParamId id, double& out) const noexcept;

    // Normalized (0..1) set/get, forwarded to the registry.
    bool setParamNormalized(VoiceParamId id, double normalized) noexcept;
    [[nodiscard]] bool getParamNormalized(VoiceParamId id, double& out) const noexcept;

    // Restore descriptor defaults.
    void resetVoice(VoiceId voice) noexcept;
    void resetAll() noexcept;

private:
    VoiceParamRegistry registry_;

    BassDrumVoice bassDrum_;
    SnareDrum snareDrum_;
    TomVoice lowTom_;
    TomVoice midTom_;
    TomVoice highTom_;
    Rimshot rimshot_;
    Handclap handclap_;
    HiHat closedHiHat_;
    HiHat openHiHat_;
    CrashCymbal crashCymbal_;
    RideCymbal rideCymbal_;
};

}  // namespace impact::voices
