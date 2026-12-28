#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "dsp/dsp_common.hpp"
#include "voices/voice_ids.hpp"

namespace impact::voices {

// ---------------------------------------------------------------------------
// Buffer and sample-rate configuration shared by every synthesized voice.
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kMinBufferFrames = 64;
inline constexpr std::uint32_t kMaxBufferFrames = 2048;
inline constexpr std::uint32_t kDefaultBufferFrames = 512;

inline constexpr double kSupportedSampleRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 192000.0};
inline constexpr std::size_t kSupportedSampleRateCount = 5;

// Fade length applied when a voice is silenced by a choke.
inline constexpr double kChokeFadeMs = 1.0;

// Maximum number of per-trigger parameter locks (sequencer step overrides).
inline constexpr std::size_t kMaxParamOverrides = 8;

// Oversampling applied to nonlinear stages. The internal rate is
// sampleRate * factor and must not exceed dsp::kMaxSampleRate.
enum class OversamplingFactor : std::uint8_t {
    X1 = 1,
    X2 = 2,
    X4 = 4
};

[[nodiscard]] constexpr std::uint32_t oversamplingValue(OversamplingFactor factor) noexcept {
    return static_cast<std::uint32_t>(factor);
}

[[nodiscard]] inline bool isSupportedSampleRate(double sampleRate) noexcept {
    if (!std::isfinite(sampleRate)) {
        return false;
    }
    for (std::size_t i = 0; i < kSupportedSampleRateCount; ++i) {
        if (std::fabs(sampleRate - kSupportedSampleRates[i]) < 0.5) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] constexpr bool isValidBufferFrames(std::uint32_t frames) noexcept {
    return frames >= kMinBufferFrames && frames <= kMaxBufferFrames;
}

struct SampleRateConfig {
    double sampleRate = dsp::kDefaultSampleRate;
    OversamplingFactor oversampling = OversamplingFactor::X1;
    std::uint32_t maxBlockFrames = kDefaultBufferFrames;

    [[nodiscard]] double internalRate() const noexcept {
        return sampleRate * static_cast<double>(oversamplingValue(oversampling));
    }

    [[nodiscard]] bool isValid() const noexcept {
        return isSupportedSampleRate(sampleRate) &&
               isValidBufferFrames(maxBlockFrames) &&
               internalRate() <= dsp::kMaxSampleRate;
    }
};

// ---------------------------------------------------------------------------
// Parameter descriptors.
// ---------------------------------------------------------------------------

// skew = 1.0 gives a linear mapping. skew > 1 concentrates resolution near the
// minimum, skew < 1 concentrates it near the maximum.
//   value      = min + (max - min) * n^skew          (n in [0, 1])
//   n          = ((value - min) / (max - min))^(1/skew)
struct ParamDescriptor {
    std::uint32_t id;
    const char* name;
    double minValue;
    double maxValue;
    double defaultValue;
    const char* unit;
    double skew;
};

struct ParamTable {
    const ParamDescriptor* entries = nullptr;
    std::size_t count = 0;

    [[nodiscard]] const ParamDescriptor* find(std::uint32_t id) const noexcept {
        if (entries == nullptr) {
            return nullptr;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (entries[i].id == id) {
                return &entries[i];
            }
        }
        return nullptr;
    }
};

[[nodiscard]] inline bool isValidDescriptor(const ParamDescriptor& d) noexcept {
    if (d.name == nullptr || d.unit == nullptr) {
        return false;
    }
    if (!std::isfinite(d.minValue) || !std::isfinite(d.maxValue) ||
        !std::isfinite(d.defaultValue) || !std::isfinite(d.skew)) {
        return false;
    }
    if (!(d.minValue < d.maxValue)) {
        return false;
    }
    if (d.defaultValue < d.minValue || d.defaultValue > d.maxValue) {
        return false;
    }
    return d.skew > 0.0;
}

[[nodiscard]] inline bool isValidParamTable(const ParamTable& table) noexcept {
    if (table.entries == nullptr || table.count == 0) {
        return false;
    }
    for (std::size_t i = 0; i < table.count; ++i) {
        if (!isValidDescriptor(table.entries[i])) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (table.entries[j].id == table.entries[i].id) {
                return false;
            }
        }
    }
    return true;
}

[[nodiscard]] inline double clampToDescriptor(const ParamDescriptor& d, double value) noexcept {
    if (!std::isfinite(value)) {
        return d.defaultValue;
    }
    return dsp::clampValue(value, d.minValue, d.maxValue);
}

[[nodiscard]] inline double normalizedToValue(const ParamDescriptor& d, double normalized) noexcept {
    const double n = dsp::clampValue(std::isfinite(normalized) ? normalized : 0.0, 0.0, 1.0);
    return d.minValue + (d.maxValue - d.minValue) * std::pow(n, d.skew);
}

[[nodiscard]] inline double valueToNormalized(const ParamDescriptor& d, double value) noexcept {
    const double v = clampToDescriptor(d, value);
    const double t = (v - d.minValue) / (d.maxValue - d.minValue);
    return std::pow(dsp::clampValue(t, 0.0, 1.0), 1.0 / d.skew);
}

// Parameters shared by every voice. Voice-specific parameter ids must be
// allocated at or above kVoiceSpecificParamBase.
enum class CommonParam : std::uint32_t {
    Level = 0,
    Pan = 1,
    Tune = 2,
    Decay = 3,
    Attack = 4,
    Tone = 5,
    Drive = 6,
    Damping = 7
};

inline constexpr std::uint32_t kVoiceSpecificParamBase = 256;
inline constexpr std::size_t kCommonParamCount = 8;

inline constexpr ParamDescriptor kCommonParams[kCommonParamCount] = {
    {0, "Level", -60.0, 6.0, 0.0, "dB", 1.0},
    {1, "Pan", -1.0, 1.0, 0.0, "", 1.0},
    {2, "Tune", -24.0, 24.0, 0.0, "st", 1.0},
    {3, "Decay", 1.0, 5000.0, 300.0, "ms", 2.0},
    {4, "Attack", 0.0, 100.0, 1.0, "ms", 2.0},
    {5, "Tone", 0.0, 100.0, 50.0, "%", 1.0},
    {6, "Drive", 0.0, 100.0, 0.0, "%", 1.0},
    {7, "Damping", 0.0, 100.0, 0.0, "%", 1.0}
};

inline constexpr ParamTable kCommonParamTable{kCommonParams, kCommonParamCount};

[[nodiscard]] inline const ParamDescriptor* findCommonParam(CommonParam param) noexcept {
    return kCommonParamTable.find(static_cast<std::uint32_t>(param));
}

// ---------------------------------------------------------------------------
// Trigger description.
// ---------------------------------------------------------------------------

struct ParamOverride {
    std::uint32_t paramId = 0;
    double value = 0.0;
};

[[nodiscard]] inline double sanitizeUnit(double value) noexcept {
    if (!std::isfinite(value)) {
        return 0.0;
    }
    return dsp::clampValue(value, 0.0, 1.0);
}

// Fixed-capacity trigger record. Contains no heap-allocated members, so it can
// be copied into a real-time event queue.
struct VoiceTrigger {
    // Position of the event within the current audio block, in frames.
    std::uint32_t frameOffset = 0;
    // Velocity override in [0, 1].
    double velocity = 1.0;
    // Accent amount in [0, 1]. Zero means unaccented.
    double accent = 0.0;
    // Per-step parameter locks. Only the first overrideCount entries are valid.
    std::size_t overrideCount = 0;
    ParamOverride overrides[kMaxParamOverrides]{};

    // Returns false when the lock table is full. The lock is then dropped.
    bool addOverride(std::uint32_t paramId, double value) noexcept {
        if (overrideCount >= kMaxParamOverrides) {
            return false;
        }
        overrides[overrideCount].paramId = paramId;
        overrides[overrideCount].value = value;
        ++overrideCount;
        return true;
    }
};

// ---------------------------------------------------------------------------
// Voice interface.
// ---------------------------------------------------------------------------

// Common interface implemented by every synthesized percussion voice.
//
// Threading:
//   prepare() and reset() are not real-time safe and must run on a non-audio
//   thread or while the audio thread is stopped.
//   setParam(), trigger(), choke() and renderStereo() are called on the audio
//   thread. They must not allocate, lock, access the filesystem or log.
//
// Rendering:
//   renderStereo() writes `frames` samples to left and right. Output is added
//   to the existing contents of both buffers (callers zero them first). The
//   method must be denormal safe and must never write NaN or infinity.
//
// Choke:
//   choke(frameOffset) starts a fade of kChokeFadeMs from the current level to
//   silence. The voice becomes inactive when the fade completes.
class IVoice {
public:
    IVoice() = default;
    IVoice(const IVoice&) = delete;
    IVoice& operator=(const IVoice&) = delete;
    IVoice(IVoice&&) = delete;
    IVoice& operator=(IVoice&&) = delete;
    virtual ~IVoice() = default;

    [[nodiscard]] virtual VoiceId id() const noexcept = 0;

    // Non-real-time. Configures sample rate, oversampling and maximum block size.
    virtual void prepare(const SampleRateConfig& config) = 0;

    // Non-real-time. Returns the voice to its idle state.
    virtual void reset() noexcept = 0;

    // Sets a parameter from its descriptor id. Values are clamped to the
    // descriptor range. Unknown ids are ignored.
    virtual void setParam(std::uint32_t paramId, double value) noexcept = 0;

    // Starts the voice at trigger.frameOffset with the given velocity, accent
    // and parameter-lock overrides. Retriggering restarts the envelopes.
    virtual void trigger(const VoiceTrigger& trigger) noexcept = 0;

    // Silences the voice with a short fade starting at frameOffset.
    virtual void choke(std::uint32_t frameOffset) noexcept = 0;

    // Renders `frames` stereo samples and adds them to left and right.
    virtual void renderStereo(float* left, float* right, std::size_t frames) noexcept = 0;

    // True while the voice is producing or may still produce output.
    [[nodiscard]] virtual bool isActive() const noexcept = 0;
};

}  // namespace impact::voices
