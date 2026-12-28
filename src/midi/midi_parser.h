#pragma once

#include <cstddef>
#include <cstdint>

namespace deep303 {

// Kind of decoded MIDI message produced by MidiParser.
enum class MidiEventType : std::uint8_t {
    None = 0,
    NoteOn,
    NoteOff,
    PitchBend,
    ControlChange,
    Clock,
    Start,
    Stop,
    Continue
};

// Synth/sequencer parameter a control change is mapped to.
enum class MidiCcTarget : std::uint8_t {
    None = 0,
    Cutoff,
    Resonance,
    EnvMod,
    Decay,
    Accent,
    Drive
};

// A fully decoded MIDI message. Fields not relevant to the event type are zero.
//   NoteOn / NoteOff : channel, note (0-127), velocity (0-127)
//                      NoteOn with velocity 0 is reported as NoteOff.
//   ControlChange    : channel, controller (0-127), controllerValue (0-127),
//                      target (mapped parameter, None when unmapped)
//   PitchBend        : channel, bend (-8192 .. 8191, centre 0)
//   Clock/Start/Stop/Continue : system real-time messages, channel 0
struct MidiEvent {
    MidiEventType type = MidiEventType::None;
    std::uint8_t channel = 0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    std::uint8_t controller = 0;
    std::uint8_t controllerValue = 0;
    MidiCcTarget target = MidiCcTarget::None;
    int bend = 0;
};

// Platform-independent incremental MIDI byte-stream parser.
//
// Features:
//   - Channel voice messages: Note Off, Note On (velocity 0 = Note Off),
//     Control Change, Pitch Bend. Program Change, Channel Pressure and
//     Polyphonic Aftertouch are consumed correctly but produce no event.
//   - Running status: data bytes following a channel status byte reuse it.
//   - System real-time messages (Clock, Start, Continue, Stop) are emitted
//     immediately, may appear between any bytes, and do not disturb running
//     status or partially received messages.
//   - System common messages cancel running status. SysEx blocks are skipped
//     until their terminating 0xF7 or until any other status byte arrives.
//   - Malformed input (stray data bytes, truncated messages, unknown status)
//     is discarded without undefined behaviour and without heap allocation.
//
// Real-time safe: no heap allocation, no locks, no exceptions, no I/O.
class MidiParser {
public:
    // Default 14-bit pitch bend centre and range.
    static constexpr int kPitchBendCentre = 8192;
    static constexpr int kPitchBendMin = -8192;
    static constexpr int kPitchBendMax = 8191;

    // Controller numbers mapped to synth parameters.
    static constexpr std::uint8_t kCcCutoff = 74;
    static constexpr std::uint8_t kCcResonance = 71;
    static constexpr std::uint8_t kCcEnvMod = 75;
    static constexpr std::uint8_t kCcDecay = 76;
    static constexpr std::uint8_t kCcAccent = 77;
    static constexpr std::uint8_t kCcDrive = 78;

    MidiParser() noexcept = default;

    // Clears all parser state (running status, partial messages, SysEx).
    void reset() noexcept;

    // Feeds one byte. Returns true and fills out when this byte completes a
    // decodable event. Returns false otherwise (out is left unspecified).
    bool feedByte(std::uint8_t byte, MidiEvent& out) noexcept;

    // Parses a buffer of bytes, storing up to maxEvents decoded events into
    // out[0 .. n-1]. Returns n. Excess events are dropped. Null pointers or
    // zero sizes are tolerated and yield 0.
    std::size_t parseBuffer(const std::uint8_t* data, std::size_t size,
                            MidiEvent* out, std::size_t maxEvents) noexcept;

    // Decodes the first event produced by a byte sequence using a fresh parser
    // state. Returns true when an event was decoded into out.
    static bool decodeMessage(const std::uint8_t* data, std::size_t size,
                              MidiEvent& out) noexcept;

    // Maps a controller number to the synth parameter it controls.
    static MidiCcTarget ccTarget(std::uint8_t controller) noexcept;

    // Normalises a 7-bit controller value to [0, 1].
    static float normalizeCc(std::uint8_t value) noexcept;

    // Normalises a pitch bend value to [-1, 1).
    static float normalizePitchBend(int bend) noexcept;

    // Introspection helpers (primarily for tests and diagnostics).
    std::uint8_t runningStatus() const noexcept;
    bool inSysex() const noexcept;

private:
    static std::size_t dataBytesFor(std::uint8_t status) noexcept;
    static bool buildEvent(std::uint8_t status, const std::uint8_t* data,
                           MidiEvent& out) noexcept;

    std::uint8_t runningStatus_ = 0;
    std::uint8_t data_[2] = {0, 0};
    std::size_t dataCount_ = 0;
    bool inSysex_ = false;
};

}  // namespace deep303
