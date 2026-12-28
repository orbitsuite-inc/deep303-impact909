#include "presets.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "pattern.h"

namespace deep303 {

namespace {

using Row = std::array<Step, kPatternMinSteps>;

constexpr GateMode kG = GateMode::Gate;
constexpr GateMode kT = GateMode::Tie;
constexpr OctaveOffset kU = OctaveOffset::Up;

constexpr std::array<const char*, kBuiltInPresetCount> kPresetNames = {
    "A1 Acid House",
    "A2 Chicago Squelch",
    "A3 Berlin 303",
    "A4 Hypnotic Arp"
};

Step st(NoteName note, std::uint8_t octave, GateMode gate, bool accent = false,
        bool slide = false, OctaveOffset offset = OctaveOffset::Normal) noexcept {
    Step s;
    s.note = note;
    s.octave = octave;
    s.gate = gate;
    s.accent = accent;
    s.slide = slide;
    s.octaveOffset = offset;
    return s;
}

Pattern makePattern(const Row& row) noexcept {
    Pattern p;
    for (std::size_t i = 0; i < row.size(); ++i) {
        p.setStep(i, row[i]);
    }
    return p;
}

// A1 Acid House: A minor riff with accents and slides.
Row acidHouseRow() noexcept {
    return Row{
        st(NoteName::A, 2, kG, true),
        st(NoteName::A, 2, kG),
        Step{},
        st(NoteName::C, 3, kG),
        st(NoteName::A, 2, kG, false, true),
        st(NoteName::D, 3, kG, true),
        Step{},
        st(NoteName::A, 2, kG),
        st(NoteName::E, 3, kG, false, true),
        st(NoteName::E, 3, kG),
        st(NoteName::G, 2, kG, true),
        Step{},
        st(NoteName::A, 2, kG),
        st(NoteName::C, 3, kG, false, true),
        st(NoteName::A, 2, kG),
        Step{}
    };
}

// A2 Chicago Squelch: F minor squelch with tied notes and slides.
Row chicagoSquelchRow() noexcept {
    return Row{
        st(NoteName::F, 2, kG, true),
        st(NoteName::F, 2, kT),
        st(NoteName::GSharp, 2, kG, false, true),
        Step{},
        st(NoteName::C, 3, kG, true),
        st(NoteName::C, 3, kG),
        st(NoteName::GSharp, 2, kG),
        st(NoteName::F, 2, kG, false, true),
        Step{},
        st(NoteName::F, 3, kG, true),
        st(NoteName::DSharp, 3, kG, false, true),
        st(NoteName::C, 3, kG),
        Step{},
        st(NoteName::F, 2, kG, true),
        st(NoteName::GSharp, 2, kG, false, true),
        st(NoteName::F, 2, kG)
    };
}

// A3 Berlin 303: E minor line using octave up/down steps and accents.
Row berlin303Row() noexcept {
    return Row{
        st(NoteName::E, 2, kG, true),
        st(NoteName::E, 2, kG),
        st(NoteName::E, 3, kG, false, false, kU),
        Step{},
        st(NoteName::D, 2, kG, false, true),
        st(NoteName::E, 2, kG, true),
        st(NoteName::G, 2, kG),
        st(NoteName::E, 2, kG, false, true),
        st(NoteName::B, 1, kG, true),
        Step{},
        st(NoteName::E, 2, kG),
        st(NoteName::E, 2, kT),
        st(NoteName::D, 3, kG, false, true),
        st(NoteName::E, 3, kG, true),
        Step{},
        st(NoteName::B, 2, kG)
    };
}

// A4 Hypnotic Arp: D minor arpeggio across two octaves.
Row hypnoticArpRow() noexcept {
    return Row{
        st(NoteName::D, 3, kG, true),
        st(NoteName::F, 3, kG),
        st(NoteName::A, 3, kG),
        st(NoteName::D, 4, kG),
        st(NoteName::A, 3, kG),
        st(NoteName::F, 3, kG, false, true),
        st(NoteName::D, 3, kG),
        Step{},
        st(NoteName::C, 3, kG, true),
        st(NoteName::E, 3, kG),
        st(NoteName::G, 3, kG),
        st(NoteName::C, 4, kG),
        st(NoteName::G, 3, kG),
        st(NoteName::E, 3, kG, false, true),
        st(NoteName::C, 3, kG),
        Step{}
    };
}

}  // namespace

const char* builtInPresetName(std::size_t index) noexcept {
    if (index >= kBuiltInPresetCount) {
        return nullptr;
    }
    return kPresetNames[index];
}

std::optional<Pattern> builtInPreset(std::size_t index) noexcept {
    switch (index) {
        case 0:
            return makePattern(acidHouseRow());
        case 1:
            return makePattern(chicagoSquelchRow());
        case 2:
            return makePattern(berlin303Row());
        case 3:
            return makePattern(hypnoticArpRow());
        default:
            return std::nullopt;
    }
}

}  // namespace deep303
