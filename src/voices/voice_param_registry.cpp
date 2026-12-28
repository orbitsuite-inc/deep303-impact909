#include "voices/voice_param_registry.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace impact::voices {

namespace {

struct DescriptorTable {
    const ParamDescriptor* data;
    std::size_t count;
};

// ---------------------------------------------------------------------------
// Bass drum
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kBassDrumDescriptors[] = {
    {"tuning", "Tuning", 20.0, 200.0, 52.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 20.0, 4000.0, 450.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 20.0, 0.5, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"pitch_sweep", "Pitch Sweep", 0.0, 1.0, 0.55, ParamUnit::Unitless, ParamScale::Linear},
    {"transient", "Transient", 0.0, 1.0, 0.45, ParamUnit::Unitless, ParamScale::Linear},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.35, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Snare drum
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kSnareDescriptors[] = {
    {"tuning", "Tuning", 100.0, 400.0, 185.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"snappy", "Snappy", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"decay", "Decay", 30.0, 1500.0, 180.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 10.0, 0.3, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"transient", "Transient", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.25, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Toms (low, mid, high share the same ranges and differ in defaults)
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kLowTomDescriptors[] = {
    {"tuning", "Tuning", 40.0, 400.0, 110.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 20.0, 4000.0, 550.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 20.0, 0.5, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"pitch_sweep", "Pitch Sweep", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"transient", "Transient", 0.0, 1.0, 0.35, ParamUnit::Unitless, ParamScale::Linear},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.3, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.2, ParamUnit::Unitless, ParamScale::Linear},
};

constexpr ParamDescriptor kMidTomDescriptors[] = {
    {"tuning", "Tuning", 40.0, 400.0, 160.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 20.0, 4000.0, 380.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 20.0, 0.5, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"pitch_sweep", "Pitch Sweep", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"transient", "Transient", 0.0, 1.0, 0.35, ParamUnit::Unitless, ParamScale::Linear},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.3, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.2, ParamUnit::Unitless, ParamScale::Linear},
};

constexpr ParamDescriptor kHighTomDescriptors[] = {
    {"tuning", "Tuning", 40.0, 400.0, 220.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 20.0, 4000.0, 260.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 20.0, 0.5, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"pitch_sweep", "Pitch Sweep", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"transient", "Transient", 0.0, 1.0, 0.35, ParamUnit::Unitless, ParamScale::Linear},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.3, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.2, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Rimshot
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kRimshotDescriptors[] = {
    {"tuning", "Tuning", 300.0, 1400.0, 760.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"decay", "Decay", 5.0, 400.0, 35.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.02, 3.0, 0.05, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"transient", "Transient", 0.0, 1.0, 0.7, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.4, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Handclap
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kHandclapDescriptors[] = {
    {"tone", "Tone", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"decay", "Decay", 50.0, 4000.0, 650.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"attack", "Attack", 0.05, 5.0, 0.4, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"spread", "Spread", 0.0, 1.0, 0.5, ParamUnit::Unitless, ParamScale::Linear},
    {"transient", "Transient", 0.0, 1.0, 0.7, ParamUnit::Unitless, ParamScale::Linear},
    {"drive", "Drive", 0.0, 1.0, 0.2, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Closed and open hi-hat
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kClosedHatDescriptors[] = {
    {"tuning", "Tuning", 120.0, 1200.0, 330.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 5.0, 400.0, 45.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.3, ParamUnit::Unitless, ParamScale::Linear},
    {"attack", "Attack", 0.05, 5.0, 0.1, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"drive", "Drive", 0.0, 1.0, 0.1, ParamUnit::Unitless, ParamScale::Linear},
};

constexpr ParamDescriptor kOpenHatDescriptors[] = {
    {"tuning", "Tuning", 120.0, 1200.0, 330.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 50.0, 4000.0, 320.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.3, ParamUnit::Unitless, ParamScale::Linear},
    {"attack", "Attack", 0.05, 5.0, 0.1, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"drive", "Drive", 0.0, 1.0, 0.1, ParamUnit::Unitless, ParamScale::Linear},
};

// ---------------------------------------------------------------------------
// Crash and ride cymbals
// ---------------------------------------------------------------------------
constexpr ParamDescriptor kCrashDescriptors[] = {
    {"tuning", "Tuning", 150.0, 1200.0, 420.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 100.0, 8000.0, 1600.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.6, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.25, ParamUnit::Unitless, ParamScale::Linear},
    {"bell", "Bell", 0.0, 1.0, 0.1, ParamUnit::Unitless, ParamScale::Linear},
    {"attack", "Attack", 0.05, 20.0, 2.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"drive", "Drive", 0.0, 1.0, 0.15, ParamUnit::Unitless, ParamScale::Linear},
};

constexpr ParamDescriptor kRideDescriptors[] = {
    {"tuning", "Tuning", 100.0, 1000.0, 340.0, ParamUnit::Hertz, ParamScale::Logarithmic},
    {"decay", "Decay", 200.0, 8000.0, 2600.0, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"tone", "Tone", 0.0, 1.0, 0.55, ParamUnit::Unitless, ParamScale::Linear},
    {"damping", "Damping", 0.0, 1.0, 0.1, ParamUnit::Unitless, ParamScale::Linear},
    {"bell", "Bell", 0.0, 1.0, 0.55, ParamUnit::Unitless, ParamScale::Linear},
    {"attack", "Attack", 0.05, 10.0, 0.8, ParamUnit::Milliseconds, ParamScale::Logarithmic},
    {"drive", "Drive", 0.0, 1.0, 0.1, ParamUnit::Unitless, ParamScale::Linear},
};

// Indexed by VoiceId value. Order must match voice_ids.hpp.
constexpr DescriptorTable kTables[] = {
    {kBassDrumDescriptors, std::size(kBassDrumDescriptors)},    // BassDrum
    {kSnareDescriptors, std::size(kSnareDescriptors)},          // SnareDrum
    {kLowTomDescriptors, std::size(kLowTomDescriptors)},        // LowTom
    {kMidTomDescriptors, std::size(kMidTomDescriptors)},        // MidTom
    {kHighTomDescriptors, std::size(kHighTomDescriptors)},      // HighTom
    {kRimshotDescriptors, std::size(kRimshotDescriptors)},      // Rimshot
    {kHandclapDescriptors, std::size(kHandclapDescriptors)},    // Handclap
    {kClosedHatDescriptors, std::size(kClosedHatDescriptors)},  // ClosedHiHat
    {kOpenHatDescriptors, std::size(kOpenHatDescriptors)},      // OpenHiHat
    {kCrashDescriptors, std::size(kCrashDescriptors)},          // CrashCymbal
    {kRideDescriptors, std::size(kRideDescriptors)},            // RideCymbal
};

static_assert(std::size(kTables) == kVoiceCount, "descriptor table per voice");
static_assert(std::size(kLowTomDescriptors) <= kMaxParamsPerVoice, "tom table fits storage");

const DescriptorTable& tableFor(VoiceId voice) noexcept {
    return kTables[static_cast<std::size_t>(voice)];
}

bool voiceIsValid(VoiceId voice) noexcept {
    return static_cast<std::size_t>(voice) < kVoiceCount;
}

}  // namespace

VoiceParamRegistry::VoiceParamRegistry() noexcept {
    resetAll();
}

std::size_t VoiceParamRegistry::parameterCount(VoiceId voice) noexcept {
    return voiceIsValid(voice) ? tableFor(voice).count : 0;
}

const ParamDescriptor* VoiceParamRegistry::descriptor(VoiceId voice, std::size_t index) noexcept {
    if (!voiceIsValid(voice) || index >= parameterCount(voice)) {
        return nullptr;
    }
    return &tableFor(voice).data[index];
}

std::optional<std::size_t> VoiceParamRegistry::findIndex(VoiceId voice, std::string_view name) noexcept {
    const std::size_t count = parameterCount(voice);
    for (std::size_t i = 0; i < count; ++i) {
        if (tableFor(voice).data[i].name == name) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<VoiceParamId> VoiceParamRegistry::findId(VoiceId voice, std::string_view name) noexcept {
    const std::optional<std::size_t> index = findIndex(voice, name);
    if (!index.has_value()) {
        return std::nullopt;
    }
    return makeParamId(voice, *index);
}

bool VoiceParamRegistry::isValidId(VoiceParamId id) noexcept {
    const VoiceId voice = paramVoice(id);
    return voiceIsValid(voice) && paramIndex(id) < parameterCount(voice);
}

double VoiceParamRegistry::clampToRange(const ParamDescriptor& descriptor, double value) noexcept {
    if (!std::isfinite(value)) {
        return descriptor.defaultValue;
    }
    return std::clamp(value, descriptor.minValue, descriptor.maxValue);
}

double VoiceParamRegistry::toNormalized(const ParamDescriptor& descriptor, double value) noexcept {
    if (descriptor.maxValue <= descriptor.minValue) {
        return 0.0;
    }
    const double v = clampToRange(descriptor, value);
    double n = 0.0;
    if (descriptor.scale == ParamScale::Logarithmic && descriptor.minValue > 0.0) {
        n = std::log(v / descriptor.minValue) / std::log(descriptor.maxValue / descriptor.minValue);
    } else {
        n = (v - descriptor.minValue) / (descriptor.maxValue - descriptor.minValue);
    }
    return std::isfinite(n) ? std::clamp(n, 0.0, 1.0) : 0.0;
}

double VoiceParamRegistry::fromNormalized(const ParamDescriptor& descriptor, double normalized) noexcept {
    const double n = std::isfinite(normalized) ? std::clamp(normalized, 0.0, 1.0) : 0.0;
    double v = descriptor.minValue;
    if (descriptor.scale == ParamScale::Logarithmic && descriptor.minValue > 0.0 &&
        descriptor.maxValue > descriptor.minValue) {
        v = descriptor.minValue * std::pow(descriptor.maxValue / descriptor.minValue, n);
    } else {
        v = descriptor.minValue + n * (descriptor.maxValue - descriptor.minValue);
    }
    return clampToRange(descriptor, v);
}

bool VoiceParamRegistry::setValue(VoiceParamId id, double value) noexcept {
    if (!isValidId(id) || !std::isfinite(value)) {
        return false;
    }
    const VoiceId voice = paramVoice(id);
    const std::size_t index = paramIndex(id);
    const ParamDescriptor& d = tableFor(voice).data[index];
    values_[static_cast<std::size_t>(voice)][index] = clampToRange(d, value);
    return true;
}

bool VoiceParamRegistry::getValue(VoiceParamId id, double& out) const noexcept {
    if (!isValidId(id)) {
        return false;
    }
    out = values_[static_cast<std::size_t>(paramVoice(id))][paramIndex(id)];
    return true;
}

bool VoiceParamRegistry::setNormalized(VoiceParamId id, double normalized) noexcept {
    if (!isValidId(id) || !std::isfinite(normalized)) {
        return false;
    }
    const VoiceId voice = paramVoice(id);
    const std::size_t index = paramIndex(id);
    const ParamDescriptor& d = tableFor(voice).data[index];
    values_[static_cast<std::size_t>(voice)][index] = fromNormalized(d, normalized);
    return true;
}

bool VoiceParamRegistry::getNormalized(VoiceParamId id, double& out) const noexcept {
    if (!isValidId(id)) {
        return false;
    }
    const VoiceId voice = paramVoice(id);
    const std::size_t index = paramIndex(id);
    out = toNormalized(tableFor(voice).data[index], values_[static_cast<std::size_t>(voice)][index]);
    return true;
}

void VoiceParamRegistry::resetVoice(VoiceId voice) noexcept {
    if (!voiceIsValid(voice)) {
        return;
    }
    const std::size_t v = static_cast<std::size_t>(voice);
    const DescriptorTable& table = tableFor(voice);
    values_[v].fill(0.0);
    for (std::size_t i = 0; i < table.count; ++i) {
        values_[v][i] = table.data[i].defaultValue;
    }
}

void VoiceParamRegistry::resetAll() noexcept {
    for (std::size_t v = 0; v < kVoiceCount; ++v) {
        resetVoice(static_cast<VoiceId>(v));
    }
}

bool VoiceParamRegistry::snapshot(VoiceId voice, std::array<double, kMaxParamsPerVoice>& out) const noexcept {
    if (!voiceIsValid(voice)) {
        return false;
    }
    out.fill(0.0);
    const std::size_t v = static_cast<std::size_t>(voice);
    const std::size_t count = parameterCount(voice);
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = values_[v][i];
    }
    return true;
}

}  // namespace impact::voices
