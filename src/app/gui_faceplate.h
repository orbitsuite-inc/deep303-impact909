#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace deep303::gui {

// Design size of the faceplate in device pixels.
inline constexpr std::int32_t kFaceplateWidth = 1000;
inline constexpr std::int32_t kFaceplateHeight = 620;

inline constexpr std::size_t kKnobCount = 9;
inline constexpr std::size_t kButtonCount = 14;
inline constexpr std::size_t kStepPartCount = 6;
inline constexpr std::size_t kGridColumns = 16;
inline constexpr std::size_t kGridMaxSteps = 64;
inline constexpr std::size_t kKeyboardWhiteKeys = 8;
inline constexpr std::size_t kKeyboardBlackKeys = 5;
inline constexpr std::size_t kKeyboardKeys = 13;
inline constexpr std::size_t kBankCount = 4;
inline constexpr int kKeyboardBaseNote = 48;

// Axis-aligned rectangle. Right and bottom edges are exclusive.
struct Rect {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t right = 0;
    std::int32_t bottom = 0;

    bool contains(std::int32_t x, std::int32_t y) const noexcept;
    std::int32_t width() const noexcept;
    std::int32_t height() const noexcept;
};

// Continuous controls drawn as rotary knobs (order matches the faceplate).
enum class KnobId : std::uint8_t {
    Tuning = 0,
    Cutoff,
    Resonance,
    EnvMod,
    Decay,
    Accent,
    Overdrive,
    DelayMix,
    DelayFeedback
};

// Push buttons on the faceplate.
enum class ButtonId : std::uint8_t {
    PlayStop = 0,
    Tap,
    Random,
    Undo,
    Clear,
    Export,
    BankA1,
    BankA2,
    BankA3,
    BankA4,
    Saw,
    Square,
    PagePrev,
    PageNext
};

// Editable parts of one 16-step grid column.
enum class StepPart : std::uint8_t {
    Pitch = 0,
    OctaveDown,
    OctaveUp,
    Accent,
    Slide,
    Gate
};

enum class HitKind : std::uint8_t {
    None = 0,
    Knob,
    Button,
    Step,
    Key
};

// Result of a hit test. For Knob the index is a KnobId, for Button a ButtonId,
// for Step the absolute step index (page offset included) with part set, and
// for Key the chromatic key offset 0..12 from kKeyboardBaseNote.
struct HitResult {
    HitKind kind = HitKind::None;
    std::size_t index = 0;
    StepPart part = StepPart::Pitch;
};

// Display data for one sequencer step. note is 0 (C) .. 11 (B), octave is the
// base octave 1..5, octaveOffset is -1, 0 or +1, gate is 0 Gate, 1 Tie, 2 Rest.
struct StepView {
    std::uint8_t note = 0;
    std::uint8_t octave = 2;
    std::int8_t octaveOffset = 0;
    bool accent = false;
    bool slide = false;
    std::uint8_t gate = 0;
};

// Everything the faceplate needs to draw itself. All knob values are normalized
// to [0, 1].
struct FaceplateState {
    std::array<double, kKnobCount> knobs{};
    std::array<StepView, kGridMaxSteps> steps{};
    std::size_t stepCount = 16;
    std::size_t gridPage = 0;
    std::int32_t playhead = -1;
    bool playing = false;
    std::size_t activeBank = 0;
    bool squareWave = false;
    double bpm = 120.0;
    double swingPercent = 50.0;
    std::int32_t heldKey = -1;
    std::int32_t pressedButton = -1;
};

// Precomputed rectangles of every faceplate element.
struct FaceplateLayout {
    Rect titleBar{};
    std::array<Rect, kKnobCount> knobs{};
    std::array<Rect, kButtonCount> buttons{};
    std::array<Rect, kGridColumns> stepNumbers{};
    std::array<std::array<Rect, kStepPartCount>, kGridColumns> stepParts{};
    std::array<Rect, kKeyboardWhiteKeys> whiteKeys{};
    std::array<Rect, kKeyboardBlackKeys> blackKeys{};
    Rect keyboard{};
    Rect gridPanel{};
    Rect bpmDisplay{};
    Rect swingDisplay{};
    Rect pageDisplay{};
};

// Drag state for a rotary knob. Created by beginKnobDrag and updated while the
// mouse button is held.
struct KnobDrag {
    bool active = false;
    std::size_t knob = 0;
    std::int32_t startY = 0;
    double startValue = 0.0;
};

// Label text (7-bit ASCII) for a knob or button index.
const char* knobLabel(std::size_t index) noexcept;
const char* buttonLabel(std::size_t index) noexcept;

// Note name (C, C#, ... B) for a pitch class 0..11. Returns "?" when out of range.
const char* noteName(std::uint8_t index) noexcept;

// Gate cycle: Gate -> Tie -> Rest -> Gate.
std::uint8_t nextGateMode(std::uint8_t gate) noexcept;

// Number of visible 16-step pages for a pattern length.
std::size_t gridPageCount(std::size_t stepCount) noexcept;

// Clamps a page index to the valid range for the pattern length.
std::size_t clampGridPage(std::size_t page, std::size_t stepCount) noexcept;

// Pattern length clamped to the supported maximum.
std::size_t visibleSteps(std::size_t stepCount) noexcept;

// Clamps a value to [0, 1]; non-finite values map to 0.
double clampUnit(double value) noexcept;

// MIDI note for a keyboard strip key (chromatic offset 0..12).
std::int32_t keyboardMidiNote(std::size_t keyIndex) noexcept;

// Whole semitones moved by a vertical pitch drag (dragging up raises pitch).
std::int32_t pitchDragDelta(std::int32_t startY, std::int32_t y) noexcept;

// Builds the fixed faceplate layout in design coordinates.
FaceplateLayout buildFaceplateLayout() noexcept;

// Resolves a pixel position to the faceplate element under it.
HitResult hitTest(const FaceplateLayout& layout, const FaceplateState& state,
                  std::int32_t x, std::int32_t y) noexcept;

// Starts a knob drag at the given pixel row with the current normalized value.
void beginKnobDrag(KnobDrag& drag, std::size_t knob, std::int32_t y, double value) noexcept;

// Returns the normalized knob value for the current pointer row. Holding fine
// (for example Shift) gives ten times finer resolution.
double updateKnobDrag(const KnobDrag& drag, std::int32_t y, bool fine) noexcept;

#ifdef _WIN32

// Double-buffered GDI renderer. All drawing goes into an offscreen memory DC
// which is then copied to the target DC with BitBlt. GDI resources are owned by
// the object and released in release() or the destructor.
class FaceplateRenderer {
public:
    FaceplateRenderer() noexcept;
    ~FaceplateRenderer();

    FaceplateRenderer(const FaceplateRenderer&) = delete;
    FaceplateRenderer& operator=(const FaceplateRenderer&) = delete;

    // Renders the faceplate at its current size and blits it to target at (x, y).
    bool paint(HDC target, std::int32_t x, std::int32_t y, std::int32_t width,
               std::int32_t height, const FaceplateLayout& layout,
               const FaceplateState& state) noexcept;

    // Frees all offscreen bitmaps and fonts. Safe to call repeatedly.
    void release() noexcept;

private:
    bool ensureBuffer(HDC reference, std::int32_t width, std::int32_t height) noexcept;
    bool ensureFonts() noexcept;
    void releaseBuffer() noexcept;

    HDC memDc_;
    HBITMAP bitmap_;
    HGDIOBJ oldBitmap_;
    HFONT boldFont_;
    HFONT smallFont_;
    std::int32_t bufferWidth_;
    std::int32_t bufferHeight_;
};

#endif  // _WIN32

}  // namespace deep303::gui
