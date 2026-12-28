#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace deep303 {

// Gate behaviour of one sequencer step as seen by the scheduler.
enum class TriggerGate : std::uint8_t {
    Gate = 0,  // retriggered note with gate
    Tie = 1,   // sustained into the following step (no retrigger)
    Rest = 2   // silent step
};

enum class TriggerEventType : std::uint8_t {
    NoteOff = 0,
    NoteOn = 1
};

// Per-step timing and articulation data consumed by the scheduler.
struct TriggerStep {
    TriggerGate gate = TriggerGate::Gate;
    bool accent = false;
    bool slide = false;
    double microtiming = 0.0;  // signed shift in sixteenth-note units, clamped to [-0.5, 0.5]
};

// Event emitted at an exact sample offset inside the block being processed.
struct TriggerEvent {
    std::uint32_t sampleOffset = 0u;
    std::uint32_t stepIndex = 0u;
    TriggerEventType type = TriggerEventType::NoteOn;
    bool accent = false;
    bool slide = false;
};

// Sample-accurate trigger scheduler. Musical time is kept in ticks of either
// 96 PPQ or 960 PPQ; each tick is mapped to a fractional sample position using
// the current tempo, so tempo changes take effect at the next tick and every
// event is placed at an exact sample offset within the processed block.
// Swing delays odd sixteenth steps toward triplet feel (swing 1.0 = delay of one
// third of a sixteenth). Microtiming shifts individual steps by a signed fraction
// of a sixteenth. Ties suppress the note-off of the preceding step and sustain
// the note through the tied step.
// Real-time safe: fixed-capacity storage, no heap allocation, no locks, no
// exceptions. Setters must be called from the audio thread or while stopped.
class TriggerScheduler {
public:
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr double kMaxSampleRate = 768000.0;
    static constexpr double kDefaultBpm = 120.0;
    static constexpr double kMinBpm = 20.0;
    static constexpr double kMaxBpm = 300.0;
    static constexpr double kDefaultGateRatio = 0.5;
    static constexpr double kMinGateRatio = 0.02;
    static constexpr std::size_t kMinSteps = 16;
    static constexpr std::size_t kMaxSteps = 64;
    static constexpr std::size_t kPendingCapacity = 256;
    static constexpr std::uint32_t kPpqStandard = 96u;
    static constexpr std::uint32_t kPpqHighResolution = 960u;

    TriggerScheduler() noexcept = default;

    void setSampleRate(double sampleRate) noexcept;
    double sampleRate() const noexcept;

    // Accepts only 96 or 960. Returns false and keeps the previous value otherwise.
    bool setResolution(std::uint32_t ppq) noexcept;
    std::uint32_t resolution() const noexcept;

    void setBpm(double bpm) noexcept;
    double bpm() const noexcept;

    // Swing amount in [0, 1]; 0 = straight, 1 = full triplet feel.
    void setSwing(double amount) noexcept;
    double swing() const noexcept;

    // Fraction of a sixteenth note that a Gate step is held, in [0.02, 1].
    void setGateRatio(double ratio) noexcept;
    double gateRatio() const noexcept;

    // Number of active steps, clamped to [16, 64].
    void setStepCount(std::size_t count) noexcept;
    std::size_t stepCount() const noexcept;

    void setStep(std::size_t index, const TriggerStep& step) noexcept;
    TriggerStep step(std::size_t index) const noexcept;

    // Starts ticking from the first sample of the next processed block.
    void start() noexcept;
    // Halts ticking; the next processBlock emits a note-off for a sounding note
    // at offset 0 and discards all pending events.
    void stop() noexcept;
    // stop() and rewind the tick counter so the next start() begins at step 0.
    void reset() noexcept;
    bool isRunning() const noexcept;

    // Writes events whose time falls inside [currentSample, currentSample + numSamples)
    // into out (at most maxEvents), sorted by sample offset. Advances the timeline by
    // numSamples. Returns the number of events written.
    std::size_t processBlock(std::size_t numSamples, TriggerEvent* out, std::size_t maxEvents) noexcept;

    double samplesPerTick() const noexcept;
    std::uint64_t currentSample() const noexcept;
    std::uint64_t droppedEvents() const noexcept;

private:
    struct PendingEvent {
        double time = 0.0;
        std::uint32_t stepIndex = 0u;
        TriggerEventType type = TriggerEventType::NoteOn;
        bool accent = false;
        bool slide = false;
    };

    static bool eventBefore(const PendingEvent& a, const PendingEvent& b) noexcept;
    void generateTick(double tickTime) noexcept;
    void pushEvent(double time, std::uint32_t stepIndex, TriggerEventType type,
                   bool accent, bool slide) noexcept;

    double sampleRate_ = kDefaultSampleRate;
    double bpm_ = kDefaultBpm;
    double swing_ = 0.0;
    double gateRatio_ = kDefaultGateRatio;
    std::uint32_t ppq_ = kPpqStandard;
    std::size_t stepCount_ = kMinSteps;
    std::array<TriggerStep, kMaxSteps> steps_{};
    bool running_ = false;
    bool stopPending_ = false;
    bool sounding_ = false;
    std::uint32_t soundingStep_ = 0u;
    bool soundingAccent_ = false;
    bool soundingSlide_ = false;
    std::uint64_t blockPos_ = 0u;
    double nextTick_ = 0.0;
    std::uint64_t tickIndex_ = 0u;
    std::array<PendingEvent, kPendingCapacity> pending_{};
    std::size_t pendingCount_ = 0u;
    std::uint64_t dropped_ = 0u;
};

}  // namespace deep303
