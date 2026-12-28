#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "voices/voice_ids.hpp"

namespace impact::voices {

// Maximum number of numeric parameters exposed by any single voice.
inline constexpr std::size_t kMaxParamsPerVoice = 8;

enum class ParamUnit : std::uint8_t {
    Unitless,
    Hertz,
    Milliseconds
};

// Frequency and time ranges use logarithmic scaling so that normalized controls
// (rotary knobs, MIDI controllers) move musically across the full range.
enum class ParamScale : std::uint8_t {
    Linear,
    Logarithmic
};

// Immutable description of one numeric voice parameter. Descriptors live in
// static storage and are shared by the engine, the GUI and the MIDI mapper.
struct ParamDescriptor {
    std::string_view name;   // stable identifier used by project files and MIDI maps
    std::string_view label;  // display label used by the GUI
    double minValue;         // inclusive lower bound in engineering units
    double maxValue;         // inclusive upper bound in engineering units
    double defaultValue;     // value restored by resetVoice()
    ParamUnit unit;
    ParamScale scale;
};

// Stable numeric parameter identifier.
// High byte: VoiceId (project file format value). Low byte: index into the voice's
// descriptor table. Identifiers never change once published.
using VoiceParamId = std::uint16_t;

inline constexpr VoiceParamId makeParamId(VoiceId voice, std::size_t index) noexcept {
    return static_cast<VoiceParamId>(
        (static_cast<std::uint16_t>(static_cast<std::uint8_t>(voice)) << 8u) |
        (static_cast<std::uint16_t>(index) & 0xFFu));
}

inline constexpr VoiceId paramVoice(VoiceParamId id) noexcept {
    return static_cast<VoiceId>(static_cast<std::uint8_t>(id >> 8u));
}

inline constexpr std::size_t paramIndex(VoiceParamId id) noexcept {
    return static_cast<std::size_t>(id & 0xFFu);
}

// Preallocated numeric parameter registry for all eleven voices.
//
// Storage is a fixed array embedded in the object: no heap allocation occurs at any
// point after construction. The registry is not thread-safe by itself. The owner
// (typically the UI thread) writes values, and the audio side receives copies via
// snapshot() published through a lock-free channel.
class VoiceParamRegistry {
public:
    VoiceParamRegistry() noexcept;

    // Descriptor queries (static, no state).
    [[nodiscard]] static std::size_t parameterCount(VoiceId voice) noexcept;
    [[nodiscard]] static const ParamDescriptor* descriptor(VoiceId voice, std::size_t index) noexcept;
    [[nodiscard]] static std::optional<std::size_t> findIndex(VoiceId voice, std::string_view name) noexcept;
    [[nodiscard]] static std::optional<VoiceParamId> findId(VoiceId voice, std::string_view name) noexcept;
    [[nodiscard]] static bool isValidId(VoiceParamId id) noexcept;

    // Range conversion helpers (static, no state).
    [[nodiscard]] static double clampToRange(const ParamDescriptor& descriptor, double value) noexcept;
    [[nodiscard]] static double toNormalized(const ParamDescriptor& descriptor, double value) noexcept;
    [[nodiscard]] static double fromNormalized(const ParamDescriptor& descriptor, double normalized) noexcept;

    // Numeric set/get by identifier. Values are clamped to the descriptor range.
    // set* returns false for an invalid identifier or a non-finite value and leaves
    // the stored value unchanged. get* returns false for an invalid identifier.
    bool setValue(VoiceParamId id, double value) noexcept;
    [[nodiscard]] bool getValue(VoiceParamId id, double& out) const noexcept;

    // Normalized (0..1) set/get, mapped through the descriptor scale. Intended for
    // MIDI controller mapping and knob interaction.
    bool setNormalized(VoiceParamId id, double normalized) noexcept;
    [[nodiscard]] bool getNormalized(VoiceParamId id, double& out) const noexcept;

    // Restore a voice (or every voice) to descriptor defaults.
    void resetVoice(VoiceId voice) noexcept;
    void resetAll() noexcept;

    // Copy the voice's values into out. Unused trailing slots are zeroed.
    [[nodiscard]] bool snapshot(VoiceId voice, std::array<double, kMaxParamsPerVoice>& out) const noexcept;

private:
    std::array<std::array<double, kMaxParamsPerVoice>, kVoiceCount> values_{};
};

}  // namespace impact::voices
