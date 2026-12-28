#pragma once

#include <array>
#include <span>
#include <cstddef>
#include <cstdint>

namespace deep303 {

// MIDI note range covered by the sequencer: C1 (24) to C5 (72).
inline constexpr int kMinMidiNote = 24;
inline constexpr int kMaxMidiNote = 72;

inline constexpr std::size_t kPatternMinSteps = 16;
inline constexpr std::size_t kPatternMaxSteps = 64;

// Chromatic pitch class within an octave (C = 0 ... B = 11).
enum class NoteName : std::uint8_t {
    C = 0,
    CSharp,
    D,
    DSharp,
    E,
    F,
    FSharp,
    G,
    GSharp,
    A,
    ASharp,
    B
};

// Per-step octave modifier applied on top of the base octave.
enum class OctaveOffset : std::int8_t {
    Down = -1,
    Normal = 0,
    Up = 1
};

// Gate/Tie/Rest behaviour of a step.
//   Gate: note triggers with a new envelope and gate.
//   Tie:  note sustains into the previous note without retriggering.
//   Rest: no sound for this step.
enum class GateMode : std::uint8_t {
    Gate = 0,
    Tie = 1,
    Rest = 2
};

struct Step {
    NoteName note = NoteName::C;
    std::uint8_t octave = 2;  // scientific octave number, valid range 1..5 (C1..C5)
    OctaveOffset octaveOffset = OctaveOffset::Normal;
    bool accent = false;
    bool slide = false;
    GateMode gate = GateMode::Rest;

    // MIDI note number (C4 = 60), including the octave offset.
    // midi = 12 * (octave + 1) + semitone + 12 * offset
    int midiNote() const noexcept;

    // True when all fields are within their documented ranges and the
    // resulting MIDI note lies within [kMinMidiNote, kMaxMidiNote].
    bool isValid() const noexcept;

    bool operator==(const Step&) const noexcept = default;
};

// Fixed-capacity step pattern. Storage is embedded, so no heap allocation
// ever occurs. Valid lengths are 16..64 steps.
class Pattern {
public:
    static constexpr bool isValidLength(std::size_t length) noexcept {
        return length >= kPatternMinSteps && length <= kPatternMaxSteps;
    }

    // Creates an empty pattern of kPatternMinSteps rest steps.
    Pattern() noexcept;
    std::span<Step> steps() noexcept { return {steps_.data(),length_}; }
    std::span<const Step> steps() const noexcept { return {steps_.data(),length_}; }

    std::size_t length() const noexcept;

    // Changes the active length. Returns false (and leaves the pattern
    // unchanged) when newLength is outside 16..64. Steps added by growing
    // the pattern are reset to rest steps.
    bool setLength(std::size_t newLength) noexcept;

    // Returns the step at index. Indices at or beyond the length wrap modulo
    // the active length, so the call is always safe.
    const Step& step(std::size_t index) const noexcept;

    // Stores a valid step at index. Returns false when index is outside the
    // active length or the step is invalid.
    bool setStep(std::size_t index, const Step& s) noexcept;

    // Resets every step to a rest step; the length is preserved.
    void clear() noexcept;

    // True when the length is valid and every active step is valid.
    bool isValid() const noexcept;

    bool operator==(const Pattern&) const noexcept = default;

private:
    std::array<Step, kPatternMaxSteps> steps_;
    std::size_t length_;
};

}  // namespace deep303
