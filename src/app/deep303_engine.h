#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace deep303 {

inline constexpr std::size_t kEngineMinSteps = 16;
inline constexpr std::size_t kEngineMaxSteps = 64;
inline constexpr std::size_t kEnginePresetCount = 4;
inline constexpr std::size_t kEngineCommandCapacity = 256;
inline constexpr std::size_t kEngineEventCapacity = 512;
inline constexpr std::size_t kEngineHistoryDepth = 32;
inline constexpr std::uint32_t kEngineExportSampleRate = 44100u;

// Gate/Tie/Rest behaviour of one sequencer step.
enum class EngineGate : std::uint8_t {
    Gate = 0,
    Tie = 1,
    Rest = 2
};

// One sequencer step. Pitch = 12 * (octave + 1) + note + 12 * octaveOffset,
// clamped to the MIDI range. octave is 1..5 (C1..C5 base range).
struct EngineStep {
    std::uint8_t note = 0;          // 0 = C ... 11 = B
    std::uint8_t octave = 2;        // 1..5
    std::int8_t octaveOffset = 0;   // -1, 0, +1 (Octave Down / Normal / Up)
    EngineGate gate = EngineGate::Gate;
    bool accent = false;
    bool slide = false;
    double microtiming = 0.0;       // signed shift in sixteenth-note units, [-0.5, 0.5]
};

// Pattern of 16..64 steps. Only the first `length` steps are played.
struct EnginePattern {
    std::array<EngineStep, kEngineMaxSteps> steps{};
    std::size_t length = kEngineMinSteps;
};

// Continuous parameters addressable by SetParam commands and MIDI CC.
enum class EngineParam : std::uint8_t {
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
    Volume,
    PitchBend
};

// Current parameter values. Normalized parameters live in [0, 1].
struct EngineParams {
    double tuning = 0.5;
    double cutoff = 0.4;
    double resonance = 0.6;
    double envMod = 0.5;
    double decay = 0.4;
    double accent = 0.6;
    double overdrive = 0.2;
    double delayMix = 0.25;
    double delayFeedback = 0.35;
    double swing = 0.0;
    double volume = 0.8;
    double bpm = 120.0;
    bool square = false;        // Waveform: false = Saw, true = Square
    double pitchBend = 0.0;     // semitones, [-2, 2]
};

enum class EngineCommandType : std::uint8_t {
    None = 0,
    Play,
    Stop,
    SetParam,
    SetStep,
    SetLength,
    LoadPreset,
    Randomize,
    Undo,
    Redo,
    ClearPattern,
    NoteOn,
    NoteOff
};

// Message sent from GUI / MIDI side to the audio thread.
struct EngineCommand {
    EngineCommandType type = EngineCommandType::None;
    EngineParam param = EngineParam::None;
    double value = 0.0;
    std::uint32_t index = 0;     // step index, preset index
    std::uint32_t count = 0;     // new pattern length for SetLength
    std::uint64_t seed = 0;      // seed for Randomize
    EngineStep step{};           // payload for SetStep
    std::uint8_t note = 0;       // MIDI note for NoteOn / NoteOff audition
    std::uint8_t velocity = 0;
};

enum class EngineEventType : std::uint8_t {
    None = 0,
    StepFired,
    Transport
};

// Message sent from the audio thread to the GUI.
struct EngineEvent {
    EngineEventType type = EngineEventType::None;
    std::uint32_t index = 0;   // step index for StepFired
    bool flag = false;         // playing state for Transport
};

// Metering snapshot. Peaks are max-hold since the previous takeMeters().
struct EngineMeters {
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
};

// GUI-side view of the engine state.
struct EngineSnapshot {
    EnginePattern pattern;
    EngineParams params;
    bool playing = false;
    std::size_t undoDepth = 0;
    std::size_t redoDepth = 0;
};

// Top-level engine. Threading contract:
//  - renderBlock() is called only from the audio thread and never allocates.
//  - postCommand(), pollEvent(), postMidiMessage(), tapTempo(), snapshot() and
//    exportWav() are called from one GUI thread. Commands cross to the audio
//    thread through a lock-free SPSC queue; events come back through another.
//  - prepare() allocates and must be called before audio starts.
class Deep303Engine {
public:
    Deep303Engine();
    ~Deep303Engine();
    Deep303Engine(const Deep303Engine&) = delete;
    Deep303Engine& operator=(const Deep303Engine&) = delete;

    void prepare(double sampleRate);
    void syncAudio(bool enabled,uint64_t run,double phase,double bpm,double swing) noexcept;
    void renderBlock(float* left, float* right, std::size_t frames) noexcept;

    bool postCommand(const EngineCommand& command) noexcept;
    bool pollEvent(EngineEvent& event) noexcept;

    bool postMidiMessage(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept;
    static bool decodeMidiMessage(std::uint8_t status, std::uint8_t data1, std::uint8_t data2,
                                  EngineCommand& out) noexcept;

    EngineMeters takeMeters() noexcept;
    std::size_t currentStep() const noexcept;

    // Returns the resulting BPM once at least two taps are available, else 0.
    double tapTempo(double nowSeconds) noexcept;

    EngineSnapshot snapshot() const;
    double sampleRate() const noexcept;

    // Deterministic offline render of kExportLoops pattern loops plus a tail,
    // written as 44.1 kHz 16-bit stereo PCM WAV.
    bool exportWav(const std::string& path) const;

    static const char* presetName(std::size_t index) noexcept;
    static EnginePattern presetPattern(std::size_t index) noexcept;
    static EnginePattern randomPattern(std::uint64_t seed, std::size_t length) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace deep303
