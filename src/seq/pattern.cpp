#include "pattern.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace deep303 {

int Step::midiNote() const noexcept {
    return 12 * (static_cast<int>(octave) + 1) + static_cast<int>(note) +
           12 * static_cast<int>(octaveOffset);
}

bool Step::isValid() const noexcept {
    const int noteValue = static_cast<int>(note);
    const int offsetValue = static_cast<int>(octaveOffset);
    const int gateValue = static_cast<int>(gate);
    if (noteValue < 0 || noteValue > 11) {
        return false;
    }
    if (octave < 1 || octave > 5) {
        return false;
    }
    if (offsetValue < -1 || offsetValue > 1) {
        return false;
    }
    if (gateValue < 0 || gateValue > 2) {
        return false;
    }
    const int midi = midiNote();
    return midi >= kMinMidiNote && midi <= kMaxMidiNote;
}

Pattern::Pattern() noexcept
    : steps_{}
    , length_(kPatternMinSteps) {}

std::size_t Pattern::length() const noexcept {
    return length_;
}

bool Pattern::setLength(std::size_t newLength) noexcept {
    if (!isValidLength(newLength)) {
        return false;
    }
    for (std::size_t i = length_; i < newLength; ++i) {
        steps_[i] = Step{};
    }
    length_ = newLength;
    return true;
}

const Step& Pattern::step(std::size_t index) const noexcept {
    return steps_[index % length_];
}

bool Pattern::setStep(std::size_t index, const Step& s) noexcept {
    if (index >= length_ || !s.isValid()) {
        return false;
    }
    steps_[index] = s;
    return true;
}

void Pattern::clear() noexcept {
    for (Step& s : steps_) {
        s = Step{};
    }
}

bool Pattern::isValid() const noexcept {
    if (!isValidLength(length_)) {
        return false;
    }
    for (std::size_t i = 0; i < length_; ++i) {
        if (!steps_[i].isValid()) {
            return false;
        }
    }
    return true;
}

}  // namespace deep303
