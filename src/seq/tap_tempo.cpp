#include "tap_tempo.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace deep303 {

TapTempo::TapTempo(double timeoutSeconds) noexcept
    : timeoutSeconds_(kDefaultTimeoutSeconds)
    , taps_{}
    , count_(0)
    , bpm_(0.0) {
    setTimeoutSeconds(timeoutSeconds);
}

void TapTempo::setTimeoutSeconds(double seconds) noexcept {
    if (!std::isfinite(seconds)) {
        timeoutSeconds_ = kDefaultTimeoutSeconds;
        return;
    }
    timeoutSeconds_ = std::clamp(seconds, kMinTimeoutSeconds, kMaxTimeoutSeconds);
}

double TapTempo::timeoutSeconds() const noexcept {
    return timeoutSeconds_;
}

void TapTempo::reset() noexcept {
    count_ = 0;
    bpm_ = 0.0;
}

double TapTempo::tap(double timeSeconds) noexcept {
    if (!std::isfinite(timeSeconds)) {
        return bpm_;
    }

    if (count_ > 0) {
        const double last = taps_[count_ - 1];
        const double delta = timeSeconds - last;
        if (delta < 0.0 || delta > timeoutSeconds_) {
            // Timed out (or time went backwards): start a fresh tap sequence.
            reset();
        } else if (delta < kMinTapSpacingSeconds) {
            // Duplicate / bounce tap: ignore.
            return bpm_;
        }
    }

    if (count_ == kMaxTaps) {
        std::copy(taps_.begin() + 1, taps_.end(), taps_.begin());
        --count_;
    }
    taps_[count_] = timeSeconds;
    ++count_;

    recomputeBpm();
    return bpm_;
}

double TapTempo::bpm() const noexcept {
    return bpm_;
}

bool TapTempo::hasTempo() const noexcept {
    return bpm_ > 0.0;
}

std::size_t TapTempo::tapCount() const noexcept {
    return count_;
}

void TapTempo::recomputeBpm() noexcept {
    if (count_ < 2) {
        bpm_ = 0.0;
        return;
    }
    const double span = taps_[count_ - 1] - taps_[0];
    const double averageInterval = span / static_cast<double>(count_ - 1);
    if (!std::isfinite(averageInterval) || averageInterval <= 0.0) {
        bpm_ = 0.0;
        return;
    }
    bpm_ = std::clamp(60.0 / averageInterval, kMinBpm, kMaxBpm);
}

}  // namespace deep303
