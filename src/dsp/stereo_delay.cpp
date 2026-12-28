#include "stereo_delay.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace deep303 {

namespace {

constexpr double kDenormalFloor = 1.0e-30;
constexpr double kSampleLimit = 4.0;
constexpr double kDefaultBpm = 120.0;
constexpr double kDefaultBeats = 0.5;

double sanitize(double v, double fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

double clampUnit(double v) noexcept {
    return std::clamp(sanitize(v, 0.0), 0.0, 1.0);
}

double flushDenormal(double v) noexcept {
    return (std::fabs(v) < kDenormalFloor) ? 0.0 : v;
}

double limitSample(double v) noexcept {
    return std::clamp(sanitize(v, 0.0), -kSampleLimit, kSampleLimit);
}

}  // namespace

StereoDelay::StereoDelay()
    : sampleRate_(kDefaultSampleRate)
    , bpm_(kDefaultBpm)
    , beats_(kDefaultBeats)
    , mix_(0.0)
    , feedback_(0.0)
    , delaySamples_(1.0)
    , size_(0)
    , writeIndex_(0)
    , bufL_()
    , bufR_() {
    prepare(kDefaultSampleRate);
}

void StereoDelay::prepare(double sampleRate) {
    const double sr = std::isfinite(sampleRate) ? sampleRate : kDefaultSampleRate;
    sampleRate_ = std::clamp(sr, kMinSampleRate, kMaxSampleRate);
    size_ = static_cast<std::size_t>(std::ceil(kMaxDelaySeconds * sampleRate_)) + 2u;
    bufL_.assign(size_, 0.0);
    bufR_.assign(size_, 0.0);
    writeIndex_ = 0;
    updateDelay();
}

void StereoDelay::reset() noexcept {
    std::fill(bufL_.begin(), bufL_.end(), 0.0);
    std::fill(bufR_.begin(), bufR_.end(), 0.0);
    writeIndex_ = 0;
}

void StereoDelay::setTempo(double bpm) noexcept {
    bpm_ = std::clamp(sanitize(bpm, kDefaultBpm), kMinBpm, kMaxBpm);
    updateDelay();
}

void StereoDelay::setNoteDivision(double beats) noexcept {
    beats_ = std::clamp(sanitize(beats, kDefaultBeats), kMinBeats, kMaxBeats);
    updateDelay();
}

void StereoDelay::setMix(double mix) noexcept {
    mix_ = clampUnit(mix);
}

void StereoDelay::setFeedback(double feedback) noexcept {
    feedback_ = std::clamp(sanitize(feedback, 0.0), 0.0, kMaxFeedback);
}

void StereoDelay::processStereo(double inL, double inR, double& outL, double& outR) noexcept {
    const double L = sanitize(inL, 0.0);
    const double R = sanitize(inR, 0.0);
    const std::size_t n = size_;
    const double nd = static_cast<double>(n);

    // Fractional read position, always at least one sample behind the write head.
    double pos = static_cast<double>(writeIndex_) - delaySamples_;
    if (pos < 0.0) {
        pos += nd;
    }
    if (pos >= nd) {
        pos -= nd;
    }
    std::size_t i0 = static_cast<std::size_t>(pos);
    if (i0 >= n) {
        i0 = n - 1u;
    }
    const double frac = pos - static_cast<double>(i0);
    std::size_t i1 = i0 + 1u;
    if (i1 >= n) {
        i1 = 0u;
    }

    const double dL = bufL_[i0] + (bufL_[i1] - bufL_[i0]) * frac;
    const double dR = bufR_[i0] + (bufR_[i1] - bufR_[i0]) * frac;

    // Ping-pong routing: the left echo is fed into the right line and vice versa.
    const double writeL = limitSample(L + feedback_ * dR);
    const double writeR = limitSample(R + feedback_ * dL);
    bufL_[writeIndex_] = flushDenormal(writeL);
    bufR_[writeIndex_] = flushDenormal(writeR);
    writeIndex_ = (writeIndex_ + 1u) % n;

    outL = sanitize((1.0 - mix_) * L + mix_ * dL, 0.0);
    outR = sanitize((1.0 - mix_) * R + mix_ * dR, 0.0);
}

double StereoDelay::tempo() const noexcept {
    return bpm_;
}

double StereoDelay::noteDivision() const noexcept {
    return beats_;
}

double StereoDelay::mix() const noexcept {
    return mix_;
}

double StereoDelay::feedback() const noexcept {
    return feedback_;
}

double StereoDelay::sampleRate() const noexcept {
    return sampleRate_;
}

double StereoDelay::delayTimeSamples() const noexcept {
    return delaySamples_;
}

double StereoDelay::delayTimeSeconds() const noexcept {
    return delaySamples_ / sampleRate_;
}

std::size_t StereoDelay::bufferSize() const noexcept {
    return size_;
}

void StereoDelay::updateDelay() noexcept {
    const double maxDelay = static_cast<double>(size_ >= 2u ? size_ - 2u : 1u);
    const double seconds = (60.0 / bpm_) * beats_;
    delaySamples_ = std::clamp(seconds * sampleRate_, 1.0, maxDelay);
}

}  // namespace deep303
