#pragma once

#include <cmath>

namespace deep303 {

// One-pole DC blocking high-pass filter:
//   y[n] = x[n] - x[n-1] + R * y[n-1]
// where R = exp(-2 * pi * fc / fs). A constant (DC) input decays to zero.
// Non-finite inputs are replaced with zero and tiny state values are flushed
// to zero to avoid denormal slowdowns and NaN propagation.
class DcBlocker {
public:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kDenormalFloor = 1.0e-30;
    static constexpr double kMinCutoffHz = 0.001;

    explicit DcBlocker(double sampleRate = 44100.0, double cutoffHz = 20.0) noexcept
        : sampleRate_(44100.0)
        , cutoffHz_(20.0)
        , pole_(0.0)
        , xPrev_(0.0)
        , yPrev_(0.0) {
        setSampleRate(sampleRate);
        setCutoffHz(cutoffHz);
    }

    void setSampleRate(double sampleRate) noexcept {
        sampleRate_ = (std::isfinite(sampleRate) && sampleRate > 1.0) ? sampleRate : 1.0;
        setCutoffHz(cutoffHz_);
    }

    void setCutoffHz(double cutoffHz) noexcept {
        const double maxHz = sampleRate_ * 0.25;
        double hz = std::isfinite(cutoffHz) ? cutoffHz : kMinCutoffHz;
        if (hz < kMinCutoffHz) {
            hz = kMinCutoffHz;
        }
        if (hz > maxHz) {
            hz = maxHz;
        }
        cutoffHz_ = hz;
        pole_ = std::exp(-2.0 * kPi * cutoffHz_ / sampleRate_);
    }

    void reset() noexcept {
        xPrev_ = 0.0;
        yPrev_ = 0.0;
    }

    double process(double x) noexcept {
        if (!std::isfinite(x)) {
            x = 0.0;
        }
        double y = x - xPrev_ + pole_ * yPrev_;
        xPrev_ = x;
        if (std::fabs(y) < kDenormalFloor) {
            y = 0.0;
        }
        yPrev_ = y;
        return y;
    }

    float process(float x) noexcept {
        return static_cast<float>(process(static_cast<double>(x)));
    }

    double sampleRate() const noexcept {
        return sampleRate_;
    }

    double cutoffHz() const noexcept {
        return cutoffHz_;
    }

    double pole() const noexcept {
        return pole_;
    }

private:
    double sampleRate_;
    double cutoffHz_;
    double pole_;
    double xPrev_;
    double yPrev_;
};

} // namespace deep303
