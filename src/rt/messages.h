#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace deep303 {

// Queue capacities used between the GUI/MIDI threads and the audio thread.
inline constexpr std::size_t kCommandQueueCapacity = 256;
inline constexpr std::size_t kEventQueueCapacity = 512;

// Identifies a continuous synth/sequencer parameter carried by SetParameter.
enum class ParamId : std::uint8_t {
    None = 0,
    Tuning,
    Cutoff,
    Resonance,
    EnvMod,
    Decay,
    Accent,
    Overdrive,
    DelayMix,
    DelayFeedback,
    Waveform,
    Swing,
    Bpm,
    Volume
};

// Commands sent from GUI / MIDI threads to the audio thread.
enum class CommandType : std::uint8_t {
    None = 0,
    Transport,       // flag: true = play, false = stop
    NoteOn,          // note, velocity, accent, slide (live audition / MIDI)
    NoteOff,         // note
    AllNotesOff,     // silence all live audition voices
    SetParameter,    // param, value
    SetPattern,      // index: preset bank index 0..3
    SetStep,         // index: step, note, accent, slide, flag: gate active
    ClearSteps       // clear all steps of the active pattern
};

// Fixed-size, trivially copyable command record.
struct Command {
    CommandType type = CommandType::None;
    ParamId param = ParamId::None;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    std::int32_t index = 0;
    float value = 0.0f;
    bool flag = false;
    bool accent = false;
    bool slide = false;
};

static_assert(std::is_trivially_copyable_v<Command>);

inline constexpr Command makeTransportCommand(bool play) noexcept {
    Command c{};
    c.type = CommandType::Transport;
    c.flag = play;
    return c;
}

inline constexpr Command makeNoteOnCommand(std::uint8_t note,
                                           std::uint8_t velocity,
                                           bool accent,
                                           bool slide) noexcept {
    Command c{};
    c.type = CommandType::NoteOn;
    c.note = note;
    c.velocity = velocity;
    c.accent = accent;
    c.slide = slide;
    return c;
}

inline constexpr Command makeNoteOffCommand(std::uint8_t note) noexcept {
    Command c{};
    c.type = CommandType::NoteOff;
    c.note = note;
    return c;
}

inline constexpr Command makeParameterCommand(ParamId param, float value) noexcept {
    Command c{};
    c.type = CommandType::SetParameter;
    c.param = param;
    c.value = value;
    return c;
}

inline constexpr Command makePatternCommand(std::int32_t bankIndex) noexcept {
    Command c{};
    c.type = CommandType::SetPattern;
    c.index = bankIndex;
    return c;
}

// Notifications sent from the audio thread back to GUI / MIDI threads.
enum class EventType : std::uint8_t {
    None = 0,
    StepAdvanced,      // step: new current step index
    PlayStateChanged,  // playing: new transport state
    PatternLoaded,     // pattern: index of the loaded pattern
    ParameterApplied,  // param, value: echo of an applied parameter
    NoteStarted,       // note, accent, slide: sequencer or live note began
    NoteStopped,       // note: note released
    Underrun           // audio callback produced silence due to missing data
};

// Fixed-size, trivially copyable event record.
struct Event {
    EventType type = EventType::None;
    ParamId param = ParamId::None;
    std::uint8_t note = 0;
    bool playing = false;
    bool accent = false;
    bool slide = false;
    std::int32_t step = 0;
    std::int32_t pattern = 0;
    float value = 0.0f;
    std::uint64_t sampleTime = 0;
};

static_assert(std::is_trivially_copyable_v<Event>);

}  // namespace deep303
