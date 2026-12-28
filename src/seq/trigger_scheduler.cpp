#include "trigger_scheduler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace deep303 {

namespace {

double sanitizeOr(double value, double fallback) noexcept {
    return std::isfinite(value) ? value : fallback;
}

double clampMicro(double value) noexcept {
    return std::clamp(sanitizeOr(value, 0.0), -0.5, 0.5);
}

}  // namespace

void TriggerScheduler::setSampleRate(double sampleRate) noexcept {
    sampleRate_ = std::clamp(sanitizeOr(sampleRate, kDefaultSampleRate),
                             kMinSampleRate, kMaxSampleRate);
}

double TriggerScheduler::sampleRate() const noexcept {
    return sampleRate_;
}

bool TriggerScheduler::setResolution(std::uint32_t ppq) noexcept {
    if (ppq != kPpqStandard && ppq != kPpqHighResolution) {
        return false;
    }
    ppq_ = ppq;
    return true;
}

std::uint32_t TriggerScheduler::resolution() const noexcept {
    return ppq_;
}

void TriggerScheduler::setBpm(double bpm) noexcept {
    bpm_ = std::clamp(sanitizeOr(bpm, kDefaultBpm), kMinBpm, kMaxBpm);
}

double TriggerScheduler::bpm() const noexcept {
    return bpm_;
}

void TriggerScheduler::setSwing(double amount) noexcept {
    swing_ = std::clamp(sanitizeOr(amount, 0.0), 0.0, 1.0);
}

double TriggerScheduler::swing() const noexcept {
    return swing_;
}

void TriggerScheduler::setGateRatio(double ratio) noexcept {
    gateRatio_ = std::clamp(sanitizeOr(ratio, kDefaultGateRatio), kMinGateRatio, 1.0);
}

double TriggerScheduler::gateRatio() const noexcept {
    return gateRatio_;
}

void TriggerScheduler::setStepCount(std::size_t count) noexcept {
    stepCount_ = std::clamp(count, kMinSteps, kMaxSteps);
}

std::size_t TriggerScheduler::stepCount() const noexcept {
    return stepCount_;
}

void TriggerScheduler::setStep(std::size_t index, const TriggerStep& step) noexcept {
    if (index >= kMaxSteps) {
        return;
    }
    TriggerStep s = step;
    s.microtiming = clampMicro(s.microtiming);
    steps_[index] = s;
}

TriggerStep TriggerScheduler::step(std::size_t index) const noexcept {
    if (index >= kMaxSteps) {
        return TriggerStep{};
    }
    return steps_[index];
}

void TriggerScheduler::start() noexcept {
    running_ = true;
    tickIndex_ = 0u;
    nextTick_ = static_cast<double>(blockPos_);
}

void TriggerScheduler::stop() noexcept {
    running_ = false;
    stopPending_ = true;
}

void TriggerScheduler::reset() noexcept {
    stop();
    tickIndex_ = 0u;
}

bool TriggerScheduler::isRunning() const noexcept {
    return running_;
}

double TriggerScheduler::samplesPerTick() const noexcept {
    return 60.0 * sampleRate_ / (bpm_ * static_cast<double>(ppq_));
}

std::uint64_t TriggerScheduler::currentSample() const noexcept {
    return blockPos_;
}

std::uint64_t TriggerScheduler::droppedEvents() const noexcept {
    return dropped_;
}

bool TriggerScheduler::eventBefore(const PendingEvent& a, const PendingEvent& b) noexcept {
    if (a.time != b.time) {
        return a.time < b.time;
    }
    return static_cast<std::uint8_t>(a.type) < static_cast<std::uint8_t>(b.type);
}

void TriggerScheduler::pushEvent(double time, std::uint32_t stepIndex, TriggerEventType type,
                                 bool accent, bool slide) noexcept {
    if (pendingCount_ >= kPendingCapacity) {
        ++dropped_;
        return;
    }
    PendingEvent& slot = pending_[pendingCount_];
    slot.time = time;
    slot.stepIndex = stepIndex;
    slot.type = type;
    slot.accent = accent;
    slot.slide = slide;
    ++pendingCount_;
}

void TriggerScheduler::generateTick(double tickTime) noexcept {
    const std::uint64_t tick = tickIndex_;
    ++tickIndex_;
    const double spt = samplesPerTick();
    nextTick_ = tickTime + spt;

    const std::uint64_t ticksPerSixteenth = static_cast<std::uint64_t>(ppq_ / 4u);
    if (tick % ticksPerSixteenth != 0u) {
        return;
    }

    const std::uint64_t sixteenthIndex = tick / ticksPerSixteenth;
    const std::size_t idx = static_cast<std::size_t>(sixteenthIndex % stepCount_);
    const std::size_t prevIdx = (idx + stepCount_ - 1u) % stepCount_;
    const std::size_t nextIdx = (idx + 1u) % stepCount_;
    const double sixteenthSamples = spt * static_cast<double>(ticksPerSixteenth);
    const double swingDelay = ((sixteenthIndex & 1u) != 0u)
                                  ? swing_ * sixteenthSamples / 3.0
                                  : 0.0;

    const TriggerStep& cur = steps_[idx];
    const TriggerStep& prev = steps_[prevIdx];
    const TriggerStep& nxt = steps_[nextIdx];
    const double base = tickTime + swingDelay + clampMicro(cur.microtiming) * sixteenthSamples;
    const auto stepIdx = static_cast<std::uint32_t>(idx);

    const bool startsNote =
        (cur.gate == TriggerGate::Gate) ||
        (cur.gate == TriggerGate::Tie && prev.gate == TriggerGate::Rest);
    if (startsNote) {
        pushEvent(base, stepIdx, TriggerEventType::NoteOn, cur.accent, cur.slide);
    }

    if (cur.gate != TriggerGate::Rest && nxt.gate != TriggerGate::Tie) {
        const double length = (cur.gate == TriggerGate::Tie)
                                  ? sixteenthSamples
                                  : gateRatio_ * sixteenthSamples;
        pushEvent(base + length, stepIdx, TriggerEventType::NoteOff, cur.accent, cur.slide);
    }
}

std::size_t TriggerScheduler::processBlock(std::size_t numSamples, TriggerEvent* out,
                                           std::size_t maxEvents) noexcept {
    if (numSamples == 0u) {
        return 0u;
    }

    const std::size_t cap = (out != nullptr) ? maxEvents : 0u;
    std::size_t written = 0u;
    const double blockStart = static_cast<double>(blockPos_);
    const double blockEnd = blockStart + static_cast<double>(numSamples);

    if (stopPending_) {
        stopPending_ = false;
        if (sounding_ && written < cap) {
            TriggerEvent ev{};
            ev.sampleOffset = 0u;
            ev.stepIndex = soundingStep_;
            ev.type = TriggerEventType::NoteOff;
            ev.accent = soundingAccent_;
            ev.slide = soundingSlide_;
            out[written] = ev;
            ++written;
            sounding_ = false;
        }
        pendingCount_ = 0u;
    }

    if (running_) {
        while (nextTick_ < blockEnd) {
            generateTick(nextTick_);
        }
    }

    // Insertion sort keeps the pending list ordered by time (offs before ons on ties).
    for (std::size_t i = 1u; i < pendingCount_; ++i) {
        const PendingEvent key = pending_[i];
        std::size_t j = i;
        while (j > 0u && eventBefore(key, pending_[j - 1u])) {
            pending_[j] = pending_[j - 1u];
            --j;
        }
        pending_[j] = key;
    }

    const double maxOffset = static_cast<double>(numSamples - 1u);
    std::size_t consumed = 0u;
    while (consumed < pendingCount_ && written < cap && pending_[consumed].time < blockEnd) {
        const PendingEvent pe = pending_[consumed];
        const double rel = std::clamp(pe.time - blockStart, 0.0, maxOffset);

        TriggerEvent ev{};
        ev.sampleOffset = static_cast<std::uint32_t>(std::floor(rel));
        ev.stepIndex = pe.stepIndex;
        ev.type = pe.type;
        ev.accent = pe.accent;
        ev.slide = pe.slide;
        out[written] = ev;
        ++written;

        if (pe.type == TriggerEventType::NoteOn) {
            sounding_ = true;
            soundingStep_ = pe.stepIndex;
            soundingAccent_ = pe.accent;
            soundingSlide_ = pe.slide;
        } else {
            sounding_ = false;
        }
        ++consumed;
    }

    const std::size_t remaining = pendingCount_ - consumed;
    for (std::size_t i = 0u; i < remaining; ++i) {
        pending_[i] = pending_[i + consumed];
    }
    pendingCount_ = remaining;

    blockPos_ += static_cast<std::uint64_t>(numSamples);
    return written;
}

}  // namespace deep303
