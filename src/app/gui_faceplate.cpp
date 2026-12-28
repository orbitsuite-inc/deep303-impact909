#include "gui_faceplate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace deep303::gui {

namespace {

constexpr std::int32_t kTitleHeight = 40;
constexpr std::int32_t kKnobFirstCenterX = 70;
constexpr std::int32_t kKnobSpacing = 108;
constexpr std::int32_t kKnobCellHalfWidth = 50;
constexpr std::int32_t kKnobCellTop = 48;
constexpr std::int32_t kKnobCellBottom = 172;
constexpr std::int32_t kTransportRowTop = 190;
constexpr std::int32_t kControlRowTop = 232;
constexpr std::int32_t kPageRowTop = 478;
constexpr std::int32_t kRowHeight = 30;
constexpr std::int32_t kGridLeft = 104;
constexpr std::int32_t kColumnWidth = 55;
constexpr std::int32_t kColumnInset = 2;
constexpr std::int32_t kStepNumberTop = 282;
constexpr std::int32_t kStepNumberHeight = 16;
constexpr std::int32_t kPitchTop = 302;
constexpr std::int32_t kPitchHeight = 40;
constexpr std::int32_t kOctaveTop = 348;
constexpr std::int32_t kOctaveHeight = 24;
constexpr std::int32_t kAccentTop = 380;
constexpr std::int32_t kSlideTop = 412;
constexpr std::int32_t kGateTop = 444;
constexpr std::int32_t kToggleHeight = 24;
constexpr std::int32_t kKeyLeft = 16;
constexpr std::int32_t kKeyTop = 512;
constexpr std::int32_t kKeyHeight = 88;
constexpr std::int32_t kWhiteKeyWidth = 121;
constexpr std::int32_t kBlackKeyWidth = 70;
constexpr std::int32_t kBlackKeyHeight = 54;
constexpr std::int32_t kPitchDragPixels = 10;
constexpr double kDragPixels = 200.0;
constexpr double kFineDragPixels = 2000.0;
constexpr std::int32_t kMaxMidiNote = 127;

constexpr std::array<const char*, kKnobCount> kKnobLabels = {
    "TUNING", "CUTOFF", "RESONANCE", "ENV MOD", "DECAY",
    "ACCENT", "OVERDRIVE", "DELAY MIX", "DELAY FDBK"
};

constexpr std::array<const char*, kButtonCount> kButtonLabels = {
    "PLAY/STOP", "TAP", "RANDOM", "UNDO", "CLEAR", "WAV EXPORT",
    "A1", "A2", "A3", "A4", "SAW", "SQUARE", "< PAGE", "PAGE >"
};

constexpr std::array<const char*, 12> kNoteNames = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

constexpr std::array<std::size_t, kKeyboardWhiteKeys> kWhiteKeyChroma = {0, 2, 4, 5, 7, 9, 11, 12};
constexpr std::array<std::size_t, kKeyboardBlackKeys> kBlackKeyChroma = {1, 3, 6, 8, 10};
constexpr std::array<std::size_t, kKeyboardBlackKeys> kBlackAfterWhite = {0, 1, 3, 4, 5};

constexpr Rect rectAt(std::int32_t left, std::int32_t top, std::int32_t width, std::int32_t height) noexcept {
    return Rect{left, top, left + width, top + height};
}

constexpr std::array<Rect, kButtonCount> kButtonRects = {{
    rectAt(16, kTransportRowTop, 120, kRowHeight),
    rectAt(144, kTransportRowTop, 90, kRowHeight),
    rectAt(242, kTransportRowTop, 110, kRowHeight),
    rectAt(360, kTransportRowTop, 80, kRowHeight),
    rectAt(448, kTransportRowTop, 80, kRowHeight),
    rectAt(536, kTransportRowTop, 100, kRowHeight),
    rectAt(660, kTransportRowTop, 64, kRowHeight),
    rectAt(732, kTransportRowTop, 64, kRowHeight),
    rectAt(804, kTransportRowTop, 64, kRowHeight),
    rectAt(876, kTransportRowTop, 64, kRowHeight),
    rectAt(16, kControlRowTop, 90, kRowHeight),
    rectAt(114, kControlRowTop, 90, kRowHeight),
    rectAt(104, kPageRowTop, 80, kRowHeight),
    rectAt(192, kPageRowTop, 80, kRowHeight)
}};

constexpr std::size_t idx(StepPart part) noexcept {
    return static_cast<std::size_t>(part);
}

constexpr std::size_t idx(ButtonId button) noexcept {
    return static_cast<std::size_t>(button);
}

std::size_t bankIndexBase() noexcept {
    return idx(ButtonId::BankA1);
}

}  // namespace

bool Rect::contains(std::int32_t x, std::int32_t y) const noexcept {
    return x >= left && x < right && y >= top && y < bottom;
}

std::int32_t Rect::width() const noexcept {
    return right - left;
}

std::int32_t Rect::height() const noexcept {
    return bottom - top;
}

const char* knobLabel(std::size_t index) noexcept {
    return index < kKnobCount ? kKnobLabels[index] : "";
}

const char* buttonLabel(std::size_t index) noexcept {
    return index < kButtonCount ? kButtonLabels[index] : "";
}

const char* noteName(std::uint8_t index) noexcept {
    const std::size_t i = static_cast<std::size_t>(index);
    return i < kNoteNames.size() ? kNoteNames[i] : "?";
}

std::uint8_t nextGateMode(std::uint8_t gate) noexcept {
    return static_cast<std::uint8_t>(gate >= 2u ? 0u : gate + 1u);
}

std::size_t visibleSteps(std::size_t stepCount) noexcept {
    return std::min(stepCount, kGridMaxSteps);
}

std::size_t gridPageCount(std::size_t stepCount) noexcept {
    return (visibleSteps(stepCount) + kGridColumns - 1) / kGridColumns;
}

std::size_t clampGridPage(std::size_t page, std::size_t stepCount) noexcept {
    const std::size_t pages = gridPageCount(stepCount);
    if (pages == 0) {
        return 0;
    }
    return std::min(page, pages - 1);
}

double clampUnit(double value) noexcept {
    if (!std::isfinite(value)) {
        return 0.0;
    }
    return std::clamp(value, 0.0, 1.0);
}

std::int32_t keyboardMidiNote(std::size_t keyIndex) noexcept {
    const std::int32_t note = kKeyboardBaseNote + static_cast<std::int32_t>(keyIndex);
    return std::clamp(note, static_cast<std::int32_t>(0), kMaxMidiNote);
}

std::int32_t pitchDragDelta(std::int32_t startY, std::int32_t y) noexcept {
    return (startY - y) / kPitchDragPixels;
}

FaceplateLayout buildFaceplateLayout() noexcept {
    FaceplateLayout layout{};
    layout.titleBar = rectAt(0, 0, kFaceplateWidth, kTitleHeight);

    for (std::size_t i = 0; i < kKnobCount; ++i) {
        const std::int32_t cx = kKnobFirstCenterX + static_cast<std::int32_t>(i) * kKnobSpacing;
        layout.knobs[i] = Rect{cx - kKnobCellHalfWidth, kKnobCellTop, cx + kKnobCellHalfWidth, kKnobCellBottom};
    }

    layout.buttons = kButtonRects;

    for (std::size_t c = 0; c < kGridColumns; ++c) {
        const std::int32_t left = kGridLeft + static_cast<std::int32_t>(c) * kColumnWidth + kColumnInset;
        const std::int32_t width = kColumnWidth - 2 * kColumnInset;
        const std::int32_t half = width / 2;
        layout.stepNumbers[c] = rectAt(left, kStepNumberTop, width, kStepNumberHeight);
        auto& parts = layout.stepParts[c];
        parts[idx(StepPart::Pitch)] = rectAt(left, kPitchTop, width, kPitchHeight);
        parts[idx(StepPart::OctaveDown)] = rectAt(left, kOctaveTop, half, kOctaveHeight);
        parts[idx(StepPart::OctaveUp)] = rectAt(left + half, kOctaveTop, width - half, kOctaveHeight);
        parts[idx(StepPart::Accent)] = rectAt(left, kAccentTop, width, kToggleHeight);
        parts[idx(StepPart::Slide)] = rectAt(left, kSlideTop, width, kToggleHeight);
        parts[idx(StepPart::Gate)] = rectAt(left, kGateTop, width, kToggleHeight);
    }

    layout.gridPanel = rectAt(98, 276, 892, 198);
    layout.bpmDisplay = rectAt(230, kControlRowTop, 200, kRowHeight);
    layout.swingDisplay = rectAt(446, kControlRowTop, 200, kRowHeight);
    layout.pageDisplay = rectAt(280, kPageRowTop, 200, kRowHeight);

    const std::int32_t keyboardWidth = static_cast<std::int32_t>(kKeyboardWhiteKeys) * kWhiteKeyWidth;
    layout.keyboard = rectAt(kKeyLeft, kKeyTop, keyboardWidth, kKeyHeight);

    for (std::size_t i = 0; i < kKeyboardWhiteKeys; ++i) {
        layout.whiteKeys[i] = rectAt(kKeyLeft + static_cast<std::int32_t>(i) * kWhiteKeyWidth,
                                     kKeyTop, kWhiteKeyWidth, kKeyHeight);
    }

    for (std::size_t j = 0; j < kKeyboardBlackKeys; ++j) {
        const std::int32_t after = static_cast<std::int32_t>(kBlackAfterWhite[j]);
        const std::int32_t left = kKeyLeft + (after + 1) * kWhiteKeyWidth - kBlackKeyWidth / 2;
        layout.blackKeys[j] = rectAt(left, kKeyTop, kBlackKeyWidth, kBlackKeyHeight);
    }

    return layout;
}

HitResult hitTest(const FaceplateLayout& layout, const FaceplateState& state,
                  std::int32_t x, std::int32_t y) noexcept {
    HitResult result{};

    for (std::size_t i = 0; i < kKnobCount; ++i) {
        if (layout.knobs[i].contains(x, y)) {
            result.kind = HitKind::Knob;
            result.index = i;
            return result;
        }
    }

    for (std::size_t i = 0; i < kButtonCount; ++i) {
        if (layout.buttons[i].contains(x, y)) {
            result.kind = HitKind::Button;
            result.index = i;
            return result;
        }
    }

    // Black keys sit above the white keys, so they are tested first.
    for (std::size_t j = 0; j < kKeyboardBlackKeys; ++j) {
        if (layout.blackKeys[j].contains(x, y)) {
            result.kind = HitKind::Key;
            result.index = kBlackKeyChroma[j];
            return result;
        }
    }
    for (std::size_t i = 0; i < kKeyboardWhiteKeys; ++i) {
        if (layout.whiteKeys[i].contains(x, y)) {
            result.kind = HitKind::Key;
            result.index = kWhiteKeyChroma[i];
            return result;
        }
    }

    const std::size_t count = visibleSteps(state.stepCount);
    const std::size_t page = clampGridPage(state.gridPage, count);
    for (std::size_t column = 0; column < kGridColumns; ++column) {
        const std::size_t absolute = page * kGridColumns + column;
        if (absolute >= count) {
            break;
        }
        for (std::size_t part = 0; part < kStepPartCount; ++part) {
            if (layout.stepParts[column][part].contains(x, y)) {
                result.kind = HitKind::Step;
                result.index = absolute;
                result.part = static_cast<StepPart>(part);
                return result;
            }
        }
    }

    return result;
}

void beginKnobDrag(KnobDrag& drag, std::size_t knob, std::int32_t y, double value) noexcept {
    drag.active = true;
    drag.knob = knob;
    drag.startY = y;
    drag.startValue = clampUnit(value);
}

double updateKnobDrag(const KnobDrag& drag, std::int32_t y, bool fine) noexcept {
    if (!drag.active) {
        return drag.startValue;
    }
    const double scale = fine ? kFineDragPixels : kDragPixels;
    const double delta = static_cast<double>(drag.startY - y) / scale;
    return clampUnit(drag.startValue + delta);
}

#ifdef _WIN32

namespace {

constexpr double kPiValue = 3.14159265358979323846;
constexpr double kKnobMinDeg = -135.0;
constexpr double kKnobSweepDeg = 270.0;
constexpr std::int32_t kKnobCenterY = 110;
constexpr std::int32_t kKnobRadius = 36;
constexpr std::int32_t kKnobCapRadius = 26;
constexpr std::int32_t kKnobLabelTop = 152;
constexpr std::int32_t kKnobLabelBottom = 170;

constexpr COLORREF rgbColor(std::uint32_t r, std::uint32_t g, std::uint32_t b) noexcept {
    return static_cast<COLORREF>(r | (g << 8u) | (b << 16u));
}

constexpr COLORREF kSilverTop = rgbColor(240, 240, 244);
constexpr COLORREF kSilverBottom = rgbColor(158, 160, 168);
constexpr COLORREF kPanelDark = rgbColor(34, 34, 38);
constexpr COLORREF kTitleText = rgbColor(232, 232, 236);
constexpr COLORREF kInk = rgbColor(20, 20, 22);
constexpr COLORREF kKnobBody = rgbColor(60, 60, 66);
constexpr COLORREF kKnobCap = rgbColor(88, 88, 96);
constexpr COLORREF kKnobRing = rgbColor(20, 20, 22);
constexpr COLORREF kKnobPointer = rgbColor(255, 250, 230);
constexpr COLORREF kTickColor = rgbColor(70, 70, 76);
constexpr COLORREF kButtonFace = rgbColor(74, 76, 84);
constexpr COLORREF kButtonPressed = rgbColor(30, 30, 34);
constexpr COLORREF kButtonActive = rgbColor(230, 150, 40);
constexpr COLORREF kButtonRun = rgbColor(200, 48, 40);
constexpr COLORREF kButtonText = rgbColor(246, 246, 246);
constexpr COLORREF kLcdBack = rgbColor(10, 24, 10);
constexpr COLORREF kLcdText = rgbColor(120, 255, 130);
constexpr COLORREF kCellFace = rgbColor(226, 226, 232);
constexpr COLORREF kCellRest = rgbColor(62, 62, 68);
constexpr COLORREF kCellRestText = rgbColor(140, 140, 146);
constexpr COLORREF kNumberFace = rgbColor(98, 98, 106);
constexpr COLORREF kPlayhead = rgbColor(255, 196, 64);
constexpr COLORREF kAccentOn = rgbColor(214, 44, 40);
constexpr COLORREF kSlideOn = rgbColor(54, 150, 220);
constexpr COLORREF kOctOn = rgbColor(90, 170, 230);
constexpr COLORREF kGateOn = rgbColor(60, 150, 80);
constexpr COLORREF kTieOn = rgbColor(200, 170, 50);
constexpr COLORREF kOffFace = rgbColor(70, 72, 78);
constexpr COLORREF kWhiteKey = rgbColor(246, 246, 240);
constexpr COLORREF kWhiteKeyHeld = rgbColor(255, 190, 90);
constexpr COLORREF kBlackKey = rgbColor(26, 26, 28);
constexpr COLORREF kBlackKeyHeld = rgbColor(200, 110, 30);

RECT toRect(const Rect& r) noexcept {
    RECT rc{};
    rc.left = r.left;
    rc.top = r.top;
    rc.right = r.right;
    rc.bottom = r.bottom;
    return rc;
}

COLORREF blendColor(COLORREF a, COLORREF b, std::int32_t t) noexcept {
    COLORREF out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const std::int32_t ca = static_cast<std::int32_t>((a >> shift) & 0xFFu);
        const std::int32_t cb = static_cast<std::int32_t>((b >> shift) & 0xFFu);
        const std::int32_t v = ca + ((cb - ca) * t) / 255;
        out |= static_cast<COLORREF>(v & 0xFF) << shift;
    }
    return out;
}

void fillRectColor(HDC dc, const Rect& r, COLORREF color) noexcept {
    if (r.right <= r.left || r.bottom <= r.top) {
        return;
    }
    SetDCBrushColor(dc, color);
    RECT rc = toRect(r);
    FillRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void frameRect(HDC dc, const Rect& r, COLORREF color) noexcept {
    SetDCBrushColor(dc, color);
    RECT rc = toRect(r);
    FrameRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void fillVerticalGradient(HDC dc, const Rect& r, COLORREF top, COLORREF bottom) noexcept {
    const std::int32_t h = r.bottom - r.top;
    if (h <= 0) {
        return;
    }
    for (std::int32_t row = 0; row < h; ++row) {
        const std::int32_t t = (h > 1) ? (row * 255) / (h - 1) : 0;
        const COLORREF c = blendColor(top, bottom, t);
        fillRectColor(dc, Rect{r.left, r.top + row, r.right, r.top + row + 1}, c);
    }
}

class StockShapeScope {
public:
    explicit StockShapeScope(HDC dc) noexcept
        : dc_(dc)
        , oldPen_(nullptr)
        , oldBrush_(nullptr) {
        oldPen_ = SelectObject(dc_, GetStockObject(DC_PEN));
        oldBrush_ = SelectObject(dc_, GetStockObject(DC_BRUSH));
    }
    ~StockShapeScope() {
        SelectObject(dc_, oldPen_);
        SelectObject(dc_, oldBrush_);
    }
    StockShapeScope(const StockShapeScope&) = delete;
    StockShapeScope& operator=(const StockShapeScope&) = delete;

private:
    HDC dc_;
    HGDIOBJ oldPen_;
    HGDIOBJ oldBrush_;
};

void drawRoundRect(HDC dc, const Rect& r, COLORREF face, COLORREF edge) noexcept {
    StockShapeScope scope(dc);
    SetDCBrushColor(dc, face);
    SetDCPenColor(dc, edge);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, 8, 8);
}

void drawEllipseAt(HDC dc, std::int32_t cx, std::int32_t cy, std::int32_t radius,
                   COLORREF face, COLORREF edge) noexcept {
    StockShapeScope scope(dc);
    SetDCBrushColor(dc, face);
    SetDCPenColor(dc, edge);
    Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
}

void drawLine(HDC dc, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
              COLORREF color, std::int32_t width) noexcept {
    HPEN pen = CreatePen(PS_SOLID, width, color);
    if (pen == nullptr) {
        return;
    }
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x0, y0, nullptr);
    LineTo(dc, x1, y1);
    SelectObject(dc, old);
    DeleteObject(pen);
}

void drawText(HDC dc, const Rect& r, const char* text, COLORREF color, HFONT font, UINT format) noexcept {
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    RECT rc = toRect(r);
    DrawTextA(dc, text, -1, &rc, format | DT_NOPREFIX | DT_SINGLELINE);
    SelectObject(dc, oldFont);
}

void polarPoint(std::int32_t cx, std::int32_t cy, double deg, double radius,
                std::int32_t& x, std::int32_t& y) noexcept {
    const double rad = deg * kPiValue / 180.0;
    x = cx + static_cast<std::int32_t>(std::lround(radius * std::sin(rad)));
    y = cy - static_cast<std::int32_t>(std::lround(radius * std::cos(rad)));
}

void drawKnob(HDC dc, const FaceplateLayout& layout, std::size_t index, double value, HFONT font) noexcept {
    const Rect& cell = layout.knobs[index];
    const std::int32_t cx = (cell.left + cell.right) / 2;
    const std::int32_t cy = kKnobCenterY;

    for (std::int32_t tick = 0; tick <= 10; ++tick) {
        const double deg = kKnobMinDeg + (kKnobSweepDeg * static_cast<double>(tick)) / 10.0;
        std::int32_t x0 = 0;
        std::int32_t y0 = 0;
        std::int32_t x1 = 0;
        std::int32_t y1 = 0;
        polarPoint(cx, cy, deg, 42.0, x0, y0);
        polarPoint(cx, cy, deg, 48.0, x1, y1);
        drawLine(dc, x0, y0, x1, y1, kTickColor, 2);
    }

    drawEllipseAt(dc, cx, cy, kKnobRadius, kKnobBody, kKnobRing);
    drawEllipseAt(dc, cx, cy, kKnobCapRadius, kKnobCap, kKnobRing);

    const double deg = kKnobMinDeg + kKnobSweepDeg * value;
    std::int32_t px0 = 0;
    std::int32_t py0 = 0;
    std::int32_t px1 = 0;
    std::int32_t py1 = 0;
    polarPoint(cx, cy, deg, 8.0, px0, py0);
    polarPoint(cx, cy, deg, 30.0, px1, py1);
    drawLine(dc, px0, py0, px1, py1, kKnobPointer, 3);

    drawText(dc, Rect{cell.left, kKnobLabelTop, cell.right, kKnobLabelBottom},
             knobLabel(index), kInk, font, DT_CENTER | DT_VCENTER);
}

void drawControlButton(HDC dc, const FaceplateLayout& layout, const FaceplateState& state,
                       std::size_t index, HFONT font) noexcept {
    const std::size_t bankBase = bankIndexBase();
    COLORREF face = kButtonFace;
    const char* label = buttonLabel(index);
    if (index == idx(ButtonId::PlayStop)) {
        face = state.playing ? kButtonRun : kButtonFace;
        label = state.playing ? "STOP" : "PLAY";
    } else if (index >= bankBase && index < bankBase + kBankCount) {
        if (index - bankBase == state.activeBank) {
            face = kButtonActive;
        }
    } else if (index == idx(ButtonId::Saw)) {
        if (!state.squareWave) {
            face = kButtonActive;
        }
    } else if (index == idx(ButtonId::Square)) {
        if (state.squareWave) {
            face = kButtonActive;
        }
    }
    if (state.pressedButton == static_cast<std::int32_t>(index)) {
        face = kButtonPressed;
    }
    drawRoundRect(dc, layout.buttons[index], face, kInk);
    drawText(dc, layout.buttons[index], label, kButtonText, font, DT_CENTER | DT_VCENTER);
}

void drawLcd(HDC dc, const Rect& r, const char* text, HFONT font) noexcept {
    fillRectColor(dc, r, kLcdBack);
    frameRect(dc, r, kInk);
    drawText(dc, r, text, kLcdText, font, DT_CENTER | DT_VCENTER);
}

void drawDisplays(HDC dc, const FaceplateLayout& layout, const FaceplateState& state, HFONT font) noexcept {
    char buf[48];

    const double bpm = std::isfinite(state.bpm) ? std::clamp(state.bpm, 0.0, 999.9) : 0.0;
    const unsigned int tenths = static_cast<unsigned int>(std::lround(bpm * 10.0));
    std::snprintf(buf, sizeof(buf), "BPM %u.%u", tenths / 10u, tenths % 10u);
    drawLcd(dc, layout.bpmDisplay, buf, font);

    const double swing = std::isfinite(state.swingPercent) ? std::clamp(state.swingPercent, 0.0, 100.0) : 50.0;
    const int percent = static_cast<int>(std::lround(swing));
    std::snprintf(buf, sizeof(buf), "SWING %d%%", percent);
    drawLcd(dc, layout.swingDisplay, buf, font);

    const std::size_t count = visibleSteps(state.stepCount);
    const std::size_t page = clampGridPage(state.gridPage, count);
    const unsigned int first = (count == 0) ? 0u : static_cast<unsigned int>(page * kGridColumns + 1);
    const unsigned int last = static_cast<unsigned int>(std::min(count, (page + 1) * kGridColumns));
    std::snprintf(buf, sizeof(buf), "STEPS %u-%u OF %u", first, last, static_cast<unsigned int>(count));
    drawLcd(dc, layout.pageDisplay, buf, font);
}

Rect rowLabelRect(const Rect& row) noexcept {
    return Rect{16, row.top, 88, row.bottom};
}

const Rect& partRect(const FaceplateLayout& layout, std::size_t column, StepPart part) noexcept {
    return layout.stepParts[column][idx(part)];
}

void drawStepGrid(HDC dc, const FaceplateLayout& layout, const FaceplateState& state, HFONT font) noexcept {
    fillRectColor(dc, layout.gridPanel, kPanelDark);

    drawText(dc, rowLabelRect(layout.stepNumbers[0]), "STEP", kInk, font, DT_RIGHT | DT_VCENTER);
    drawText(dc, rowLabelRect(partRect(layout, 0, StepPart::Pitch)), "NOTE", kInk, font, DT_RIGHT | DT_VCENTER);
    drawText(dc, rowLabelRect(partRect(layout, 0, StepPart::OctaveDown)), "OCT", kInk, font, DT_RIGHT | DT_VCENTER);
    drawText(dc, rowLabelRect(partRect(layout, 0, StepPart::Accent)), "ACCENT", kInk, font, DT_RIGHT | DT_VCENTER);
    drawText(dc, rowLabelRect(partRect(layout, 0, StepPart::Slide)), "SLIDE", kInk, font, DT_RIGHT | DT_VCENTER);
    drawText(dc, rowLabelRect(partRect(layout, 0, StepPart::Gate)), "GATE", kInk, font, DT_RIGHT | DT_VCENTER);

    const std::size_t count = visibleSteps(state.stepCount);
    const std::size_t page = clampGridPage(state.gridPage, count);

    for (std::size_t column = 0; column < kGridColumns; ++column) {
        const std::size_t index = page * kGridColumns + column;
        if (index >= count) {
            break;
        }
        const StepView& step = state.steps[index];
        char buf[32];

        const bool playing = state.playhead == static_cast<std::int32_t>(index);
        const Rect& numberRect = layout.stepNumbers[column];
        fillRectColor(dc, numberRect, playing ? kPlayhead : kNumberFace);
        std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned int>(index + 1));
        drawText(dc, numberRect, buf, playing ? kInk : kButtonText, font, DT_CENTER | DT_VCENTER);

        const Rect& pitchRect = partRect(layout, column, StepPart::Pitch);
        const bool rest = (step.gate == 2u);
        fillRectColor(dc, pitchRect, rest ? kCellRest : kCellFace);
        frameRect(dc, pitchRect, kInk);
        const int octaveShown = static_cast<int>(step.octave) + static_cast<int>(step.octaveOffset);
        std::snprintf(buf, sizeof(buf), "%s%d", noteName(step.note), octaveShown);
        drawText(dc, pitchRect, buf, rest ? kCellRestText : kInk, font, DT_CENTER | DT_VCENTER);

        const Rect& downRect = partRect(layout, column, StepPart::OctaveDown);
        const Rect& upRect = partRect(layout, column, StepPart::OctaveUp);
        fillRectColor(dc, downRect, step.octaveOffset < 0 ? kOctOn : kOffFace);
        fillRectColor(dc, upRect, step.octaveOffset > 0 ? kOctOn : kOffFace);
        frameRect(dc, downRect, kInk);
        frameRect(dc, upRect, kInk);
        drawText(dc, downRect, "DN", kButtonText, font, DT_CENTER | DT_VCENTER);
        drawText(dc, upRect, "UP", kButtonText, font, DT_CENTER | DT_VCENTER);

        const Rect& accentRect = partRect(layout, column, StepPart::Accent);
        fillRectColor(dc, accentRect, step.accent ? kAccentOn : kOffFace);
        frameRect(dc, accentRect, kInk);
        drawText(dc, accentRect, "ACC", kButtonText, font, DT_CENTER | DT_VCENTER);

        const Rect& slideRect = partRect(layout, column, StepPart::Slide);
        fillRectColor(dc, slideRect, step.slide ? kSlideOn : kOffFace);
        frameRect(dc, slideRect, kInk);
        drawText(dc, slideRect, "SLD", kButtonText, font, DT_CENTER | DT_VCENTER);

        const Rect& gateRect = partRect(layout, column, StepPart::Gate);
        COLORREF gateFace = kOffFace;
        const char* gateText = "REST";
        if (step.gate == 0u) {
            gateFace = kGateOn;
            gateText = "GATE";
        } else if (step.gate == 1u) {
            gateFace = kTieOn;
            gateText = "TIE";
        }
        fillRectColor(dc, gateRect, gateFace);
        frameRect(dc, gateRect, kInk);
        drawText(dc, gateRect, gateText, kButtonText, font, DT_CENTER | DT_VCENTER);
    }
}

void drawKeyboard(HDC dc, const FaceplateLayout& layout, const FaceplateState& state, HFONT font) noexcept {
    for (std::size_t i = 0; i < kKeyboardWhiteKeys; ++i) {
        const bool held = state.heldKey == static_cast<std::int32_t>(kWhiteKeyChroma[i]);
        fillRectColor(dc, layout.whiteKeys[i], held ? kWhiteKeyHeld : kWhiteKey);
        frameRect(dc, layout.whiteKeys[i], kInk);
        if (kWhiteKeyChroma[i] == 0u || kWhiteKeyChroma[i] == 12u) {
            drawText(dc, layout.whiteKeys[i], "C", kInk, font, DT_CENTER | DT_BOTTOM);
        }
    }
    for (std::size_t j = 0; j < kKeyboardBlackKeys; ++j) {
        const bool held = state.heldKey == static_cast<std::int32_t>(kBlackKeyChroma[j]);
        fillRectColor(dc, layout.blackKeys[j], held ? kBlackKeyHeld : kBlackKey);
        frameRect(dc, layout.blackKeys[j], kInk);
    }
}

void drawTitleBar(HDC dc, const Rect& bar, HFONT boldFont, HFONT smallFont) noexcept {
    fillRectColor(dc, bar, kPanelDark);
    drawText(dc, Rect{bar.left + 16, bar.top, bar.left + 480, bar.bottom},
             "DEEP 303 v1.0", kTitleText, boldFont, DT_LEFT | DT_VCENTER);
    drawText(dc, Rect{bar.right - 500, bar.top, bar.right - 16, bar.bottom},
             "TB-303 STYLE ACID BASSLINE", kTitleText, smallFont, DT_RIGHT | DT_VCENTER);
}

void drawScene(HDC dc, std::int32_t width, std::int32_t height, const FaceplateLayout& layout,
               const FaceplateState& state, HFONT boldFont, HFONT smallFont) noexcept {
    fillVerticalGradient(dc, Rect{0, 0, width, height}, kSilverTop, kSilverBottom);
    drawTitleBar(dc, layout.titleBar, boldFont, smallFont);
    frameRect(dc, Rect{8, kTitleHeight + 4, width - 8, 176}, kInk);

    for (std::size_t i = 0; i < kKnobCount; ++i) {
        drawKnob(dc, layout, i, clampUnit(state.knobs[i]), smallFont);
    }
    for (std::size_t i = 0; i < kButtonCount; ++i) {
        drawControlButton(dc, layout, state, i, boldFont);
    }
    drawDisplays(dc, layout, state, smallFont);
    drawStepGrid(dc, layout, state, smallFont);
    drawKeyboard(dc, layout, state, smallFont);
}

}  // namespace

FaceplateRenderer::FaceplateRenderer() noexcept
    : memDc_(nullptr)
    , bitmap_(nullptr)
    , oldBitmap_(nullptr)
    , boldFont_(nullptr)
    , smallFont_(nullptr)
    , bufferWidth_(0)
    , bufferHeight_(0) {
}

FaceplateRenderer::~FaceplateRenderer() {
    release();
}

bool FaceplateRenderer::ensureFonts() noexcept {
    if (boldFont_ == nullptr) {
        boldFont_ = CreateFontA(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, "Arial");
    }
    if (smallFont_ == nullptr) {
        smallFont_ = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                 DEFAULT_PITCH | FF_SWISS, "Arial");
    }
    return boldFont_ != nullptr && smallFont_ != nullptr;
}

void FaceplateRenderer::releaseBuffer() noexcept {
    if (memDc_ != nullptr) {
        if (oldBitmap_ != nullptr) {
            SelectObject(memDc_, oldBitmap_);
        }
        DeleteDC(memDc_);
    }
    if (bitmap_ != nullptr) {
        DeleteObject(bitmap_);
    }
    memDc_ = nullptr;
    bitmap_ = nullptr;
    oldBitmap_ = nullptr;
    bufferWidth_ = 0;
    bufferHeight_ = 0;
}

bool FaceplateRenderer::ensureBuffer(HDC reference, std::int32_t width, std::int32_t height) noexcept {
    if (memDc_ != nullptr && width == bufferWidth_ && height == bufferHeight_) {
        return true;
    }
    releaseBuffer();
    memDc_ = CreateCompatibleDC(reference);
    if (memDc_ == nullptr) {
        return false;
    }
    bitmap_ = CreateCompatibleBitmap(reference, width, height);
    if (bitmap_ == nullptr) {
        DeleteDC(memDc_);
        memDc_ = nullptr;
        return false;
    }
    oldBitmap_ = SelectObject(memDc_, bitmap_);
    bufferWidth_ = width;
    bufferHeight_ = height;
    return true;
}

bool FaceplateRenderer::paint(HDC target, std::int32_t x, std::int32_t y, std::int32_t width,
                              std::int32_t height, const FaceplateLayout& layout,
                              const FaceplateState& state) noexcept {
    if (target == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    if (!ensureFonts() || !ensureBuffer(target, width, height)) {
        return false;
    }
    drawScene(memDc_, width, height, layout, state, boldFont_, smallFont_);
    return BitBlt(target, x, y, width, height, memDc_, 0, 0, SRCCOPY) != FALSE;
}

void FaceplateRenderer::release() noexcept {
    releaseBuffer();
    if (boldFont_ != nullptr) {
        DeleteObject(boldFont_);
        boldFont_ = nullptr;
    }
    if (smallFont_ != nullptr) {
        DeleteObject(smallFont_);
        smallFont_ = nullptr;
    }
}

#endif  // _WIN32

}  // namespace deep303::gui
