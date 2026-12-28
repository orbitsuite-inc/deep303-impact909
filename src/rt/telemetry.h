#pragma once

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace deep303 {

// Plain snapshot of the metering values produced by Telemetry.
struct MeterReading {
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
};

// Atomic telemetry shared between the audio thread (writer) and the GUI
// thread (reader). All operations are lock-free on x64 and never allocate.
//
// Peaks are held as a maximum since the last takeMeters() call so that short
// transients are not lost between GUI refreshes. RMS values are overwritten
// by the audio thread each block. Non-finite inputs are treated as zero.
class Telemetry {
public:
    static constexpr bool kLockFreeFloat = std::atomic<float>::is_always_lock_free;

    Telemetry() noexcept = default;
    Telemetry(const Telemetry&) = delete;
    Telemetry& operator=(const Telemetry&) = delete;
    Telemetry(Telemetry&&) = delete;
    Telemetry& operator=(Telemetry&&) = delete;
    ~Telemetry() = default;

    // Audio thread: offer an absolute sample magnitude for a channel (0 = left,
    // 1 = right). The stored peak becomes the maximum of offered values.
    void offerPeak(std::size_t channel, float magnitude) noexcept {
        if (channel > 1) {
            return;
        }
        const float m = sanitizeLevel(magnitude);
        mergeMax((channel == 0) ? peakLeft_ : peakRight_, m);
    }

    // Audio thread: publish the RMS level of the most recent block.
    void publishRms(float left, float right) noexcept {
        rmsLeft_.store(sanitizeLevel(left), std::memory_order_relaxed);
        rmsRight_.store(sanitizeLevel(right), std::memory_order_relaxed);
    }

    // GUI thread: read the meters and reset the held peaks.
    MeterReading takeMeters() noexcept {
        MeterReading r;
        r.peakLeft = peakLeft_.exchange(0.0f, std::memory_order_acq_rel);
        r.peakRight = peakRight_.exchange(0.0f, std::memory_order_acq_rel);
        r.rmsLeft = rmsLeft_.load(std::memory_order_acquire);
        r.rmsRight = rmsRight_.load(std::memory_order_acquire);
        return r;
    }

    // Any thread: read the meters without resetting the held peaks.
    MeterReading peekMeters() const noexcept {
        MeterReading r;
        r.peakLeft = peakLeft_.load(std::memory_order_acquire);
        r.peakRight = peakRight_.load(std::memory_order_acquire);
        r.rmsLeft = rmsLeft_.load(std::memory_order_acquire);
        r.rmsRight = rmsRight_.load(std::memory_order_acquire);
        return r;
    }

    // Audio thread: current sequencer step index.
    void setCurrentStep(std::int32_t step) noexcept {
        currentStep_.store(step, std::memory_order_release);
    }

    // Any thread: current sequencer step index.
    std::int32_t currentStep() const noexcept {
        return currentStep_.load(std::memory_order_acquire);
    }

    // Audio thread: transport playing state.
    void setPlaying(bool playing) noexcept {
        playing_.store(playing, std::memory_order_release);
    }

    // Any thread: transport playing state.
    bool playing() const noexcept {
        return playing_.load(std::memory_order_acquire);
    }

    // Any thread: tempo shown in the GUI. Non-finite or non-positive values
    // are ignored.
    void setTempoBpm(float bpm) noexcept {
        if (std::isfinite(bpm) && bpm > 0.0f) {
            tempoBpm_.store(bpm, std::memory_order_release);
        }
    }

    float tempoBpm() const noexcept {
        return tempoBpm_.load(std::memory_order_acquire);
    }

    // Any thread: count commands or events that could not be queued.
    void countDroppedCommand() noexcept {
        droppedCommands_.fetch_add(1, std::memory_order_relaxed);
    }

    void countDroppedEvent() noexcept {
        droppedEvents_.fetch_add(1, std::memory_order_relaxed);
    }

    std::uint64_t droppedCommands() const noexcept {
        return droppedCommands_.load(std::memory_order_relaxed);
    }

    std::uint64_t droppedEvents() const noexcept {
        return droppedEvents_.load(std::memory_order_relaxed);
    }

    // Any thread: clear meters and counters. Transport and tempo are kept.
    void resetMeters() noexcept {
        peakLeft_.store(0.0f, std::memory_order_release);
        peakRight_.store(0.0f, std::memory_order_release);
        rmsLeft_.store(0.0f, std::memory_order_release);
        rmsRight_.store(0.0f, std::memory_order_release);
    }

    void resetCounters() noexcept {
        droppedCommands_.store(0, std::memory_order_relaxed);
        droppedEvents_.store(0, std::memory_order_relaxed);
    }

private:
    static float sanitizeLevel(float v) noexcept {
        if (!std::isfinite(v)) {
            return 0.0f;
        }
        return (v < 0.0f) ? -v : v;
    }

    // Lock-free maximum: retries only while the stored value is smaller.
    static void mergeMax(std::atomic<float>& target, float value) noexcept {
        float current = target.load(std::memory_order_relaxed);
        for (;;) {
            if (!(value > current)) {
                return;
            }
            if (target.compare_exchange_weak(current, value,
                                             std::memory_order_acq_rel,
                                             std::memory_order_relaxed)) {
                return;
            }
        }
    }

    std::atomic<float> peakLeft_{0.0f};
    std::atomic<float> peakRight_{0.0f};
    std::atomic<float> rmsLeft_{0.0f};
    std::atomic<float> rmsRight_{0.0f};
    std::atomic<float> tempoBpm_{120.0f};
    std::atomic<std::int32_t> currentStep_{0};
    std::atomic<bool> playing_{false};
    std::atomic<std::uint64_t> droppedCommands_{0};
    std::atomic<std::uint64_t> droppedEvents_{0};
};

static_assert(Telemetry::kLockFreeFloat);

}  // namespace deep303
